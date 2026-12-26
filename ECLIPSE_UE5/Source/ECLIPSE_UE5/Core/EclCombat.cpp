#include "EclCombat.h"

#include <algorithm>
#include <cmath>

namespace Eclipse
{
	const char* ToString(WalkerState S)
	{
		static const char* const Names[] = {"NOTICE", "WALK", "AIM", "SWIPE", "RECOVER", "DEAD"};
		return Names[int(S)];
	}

	const char* ToString(StrikeResult R)
	{
		static const char* const Names[] = {"HIT", "TRACKING_LOST", "GAP_HOLD", "ATTACKER_DEAD", "PLAYER_DEAD",
			"INVULNERABLE", "EVADING", "OUT_OF_RANGE", "BAD_ANGLE", "OUT_OF_VIEW", "OCCLUDED"};
		return Names[int(R)];
	}

	// ---------------------------------------------------------------- 규칙

	bool CanStartAim(const StrikeContext& C, const WalkerConfig& W)
	{
		return C.Distance <= W.AimDistance && std::fabs(C.AngleError) <= W.StrikeAngle && C.InView && !C.Occluded
			&& C.TrackingValid && !C.GapHeld && C.AttackerAlive && C.PlayerAlive;
	}

	bool ShouldCancelAim(const StrikeContext& C, const WalkerConfig& W)
	{
		return C.Distance >= W.CancelDistance || !C.InView || C.Occluded || !C.TrackingValid || C.GapHeld || !C.PlayerAlive;
	}

	StrikeResult EvaluateStrike(const StrikeContext& C, const WalkerConfig& W)
	{
		if (!C.TrackingValid) return StrikeResult::TrackingLost;
		if (C.GapHeld) return StrikeResult::GapHold;
		if (!C.AttackerAlive) return StrikeResult::AttackerDead;
		if (!C.PlayerAlive) return StrikeResult::PlayerDead;
		if (C.Invulnerable) return StrikeResult::Invulnerable;
		if (C.Evading) return StrikeResult::Evading;
		// NaN이 들어와도 명중이 되지 않도록 통과 조건을 부정한다.
		if (!(C.Distance <= W.StrikeDistance)) return StrikeResult::OutOfRange;
		if (!(std::fabs(C.AngleError) <= W.StrikeAngle)) return StrikeResult::BadAngle;
		if (!C.InView) return StrikeResult::OutOfView;
		if (C.Occluded) return StrikeResult::Occluded;
		return StrikeResult::Hit;
	}

	// ---------------------------------------------------------------- 필터

	void PoseFilter::Reset(Vec2 At)
	{
		Value = LastRaw = Candidate = At;
		Settled = 0;
		Pending = false;
	}

	Vec2 PoseFilter::Step(Vec2 Raw, const SessionConfig& C)
	{
		const bool Jumped = Length(Raw - LastRaw) > C.JumpDistance;
		LastRaw = Raw;
		if (Jumped)
		{
			Pending = true;
			Settled = 0;
		}
		else if (Pending && ++Settled >= C.JumpSettleSteps)
		{
			Pending = false;
		}
		// 잠깐 튀었다가 원래 자리로 돌아온 경우는 바로 받아들인다.
		if (Pending && Length(Raw - Value) <= C.JumpDistance)
		{
			Pending = false;
		}
		if (!Pending)
		{
			Value = Value + (Raw - Value) * (1.f - std::exp(-StepSeconds / C.FilterTau));
		}
		return Value;
	}

	// ---------------------------------------------------------------- 세션

	CombatSession::CombatSession(SessionConfig Config)
		: Settings(Config)
	{
		Health = Settings.Player.Health;
	}

	void CombatSession::Restart(const std::vector<WalkerSpawn>& Spawns, const std::vector<BoxObstacle>& Obstacles)
	{
		Health = Settings.Player.Health;
		BuildWorld(Spawns, Obstacles);
	}

	void CombatSession::StartWave(const std::vector<WalkerSpawn>& Spawns, const std::vector<BoxObstacle>& Obstacles)
	{
		BuildWorld(Spawns, Obstacles);
	}

	void CombatSession::BuildWorld(const std::vector<WalkerSpawn>& Spawns, const std::vector<BoxObstacle>& Obstacles)
	{
		World.reset();
		World = std::make_unique<PhysicsWorld>(StepSeconds);
		Enemies.clear();
		for (const BoxObstacle& O : Obstacles)
		{
			World->AddBox(O.Center, O.HalfExtents, O.Yaw);
		}
		PlayerBody = World->AddCapsule(Phone, Settings.Player.Shape);
		for (const WalkerSpawn& S : Spawns)
		{
			Walker W;
			W.Id = NextWalkerId++;
			W.Config = S.Config;
			W.Body = World->AddCapsule(S.At, S.Config.Shape);
			W.Health = S.Config.Health;
			W.Yaw = S.Yaw;
			Enemies.push_back(W);
		}
		Resync();
		if (!World->Ok())
		{
			CurrentPhase = SessionPhase::Failed;
		}
		else if (CurrentPhase == SessionPhase::Failed)
		{
			CurrentPhase = SessionPhase::NoFloor;
			Started = false;
		}
	}

	/** 속도, 밀린 시간, 진행 중인 공격을 지우고 겹치지 않는 위치에서 다시 맞춘다. */
	void CombatSession::Resync()
	{
		Accumulator = 0.f;
		OverSteps = UnderSteps = HeldSteps = 0;
		Filter.Reset(Phone);
		const BodyShape& Shape = Settings.Player.Shape;

		for (Walker& W : Enemies)
		{
			if (W.State == WalkerState::Dead)
			{
				continue;
			}
			Vec2 At = Ground(World->State(W.Body).Center);
			// 사용자가 선 자리를 차지한 적은 물려서 사용자 위치를 비운다.
			if (Length(At - Phone) < Shape.Radius + W.Config.Shape.Radius)
			{
				const Vec2 Away = At - Phone;
				const float Base = Length(Away) > 1e-3f ? std::atan2(Away.Z, Away.X) : W.Yaw + KPi;
				for (int I = 0; I < 16; ++I)
				{
					const float Offset = float((I + 1) / 2) * (KPi / 8.f) * (I % 2 ? 1.f : -1.f);
					const Vec2 Try = Phone + FromYaw(Base + Offset) * W.Config.CancelDistance;
					if (World->IsFree(Try, W.Config.Shape, W.Body))
					{
						At = Try;
						break;
					}
				}
			}
			World->Teleport(W.Body, At, W.Config.Shape);
			if (W.State == WalkerState::Aim || W.State == WalkerState::Swipe)
			{
				Enter(W, WalkerState::Recover);
			}
		}

		if (World->IsFree(Phone, Shape, PlayerBody))
		{
			World->Teleport(PlayerBody, Phone, Shape);
			GapIsHeld = false;
		}
		else
		{
			World->Teleport(PlayerBody, Ground(World->State(PlayerBody).Center), Shape);
			GapIsHeld = true;
		}
		ReadBodies();
		for (Walker& W : Enemies)
		{
			W.PreviousPosition = W.Position;
		}
	}

	void CombatSession::Interrupt(SessionPhase Next)
	{
		Accumulator = 0.f;
		CurrentPhase = Next;
	}

	void CombatSession::Suspend()
	{
		Accumulator = 0.f;
		if (CurrentPhase == SessionPhase::Running)
		{
			Interrupt(SessionPhase::TrackingLost);
		}
	}

	bool CombatSession::Confirm()
	{
		if (!World || (CurrentPhase != SessionPhase::AwaitConfirm && CurrentPhase != SessionPhase::AwaitReconfirm))
		{
			return false;
		}
		Resync();
		Started = true;
		CurrentPhase = World->Ok() ? SessionPhase::Running : SessionPhase::Failed;
		return CurrentPhase == SessionPhase::Running;
	}

	int CombatSession::Frame(float DeltaSeconds, const ArInput& Input)
	{
		if (CurrentPhase == SessionPhase::Failed)
		{
			return 0;
		}
		if (!Input.FloorConfirmed)
		{
			Interrupt(SessionPhase::NoFloor);
			return 0;
		}
		if (!Input.PositionTracked || !Input.ScaleValid)
		{
			Interrupt(Started ? SessionPhase::TrackingLost : SessionPhase::NoFloor);
			return 0;
		}
		Phone = Ground(Input.CameraPosition);
		if (CurrentPhase != SessionPhase::Running)
		{
			CurrentPhase = Started ? SessionPhase::AwaitReconfirm : SessionPhase::AwaitConfirm;
			return 0;
		}

		Accumulator += std::max(DeltaSeconds, 0.f);
		int Steps = 0;
		// 부동소수점 오차로 60Hz 프레임이 0스텝과 2스텝을 오가지 않게 한다.
		constexpr float Slop = 1e-5f;
		while (Accumulator + Slop >= StepSeconds && Steps < Settings.MaxStepsPerFrame)
		{
			Accumulator = std::max(0.f, Accumulator - StepSeconds);
			StepOnce(Input);
			++Steps;
			if (!World->Ok())
			{
				Interrupt(SessionPhase::Failed);
				return Steps;
			}
		}
		if (Accumulator >= StepSeconds)
		{
			Accumulator = 0.f; // 긴 멈춤 뒤 공격이 몰리지 않게 버린다
		}
		return Steps;
	}

	void CombatSession::StepOnce(const ArInput& Input)
	{
		++StepCount;
		// ① 보정된 휴대폰 바닥 위치
		const Vec2 Target = Filter.Step(Phone, Settings);

		// ②③ 직전 스텝 위치로 의도를 정하고 같은 월드에 임펄스를 준다
		const PlayerConfig& P = Settings.Player;
		const Vec2 Error = Target - PlayerPos;
		const float Distance = Length(Error);
		Vec2 Wanted;
		if (Distance > 1e-4f)
		{
			// 감속 한도 안에서 멈출 수 있는 속도로 제한해 목표를 지나치지 않게 한다.
			const float Speed = std::min({Distance * P.FollowGain, P.MaxSpeed, std::sqrt(2.f * P.MaxAccel * Distance)});
			Wanted = Error * (Speed / Distance);
		}
		World->Drive(PlayerBody, Wanted, P.MaxAccel);
		for (Walker& W : Enemies)
		{
			if (W.State != WalkerState::Dead)
			{
				World->Drive(W.Body, Pursue(W), W.Config.MaxAccel);
			}
		}
		World->Step();

		// ④
		ReadBodies();
		UpdateGap(!Filter.JumpPending());

		// ⑤ 최신 위치로 판정
		for (Walker& W : Enemies)
		{
			if (W.State != WalkerState::Dead)
			{
				Sense(W, Input);
				AdvanceAttack(W);
			}
		}
		if (OnStep)
		{
			OnStep(*this);
		}
	}

	void CombatSession::ReadBodies()
	{
		const BodyState S = World->State(PlayerBody);
		PlayerCenter = S.Center;
		PlayerPos = Ground(S.Center);
		PlayerVel = Ground(S.Velocity);
		CurrentGap = Length(Phone - PlayerPos);
		for (Walker& W : Enemies)
		{
			W.PreviousPosition = W.Position;
			if (W.State == WalkerState::Dead)
			{
				continue;
			}
			const BodyState B = World->State(W.Body);
			W.Position = Ground(B.Center);
			W.Velocity = Ground(B.Velocity);
			W.PlayerContact = World->ContactBetween(PlayerBody, W.Body);
		}
	}

	void CombatSession::UpdateGap(bool FilterStable)
	{
		const SessionConfig& C = Settings;
		if (!GapIsHeld)
		{
			OverSteps = CurrentGap > C.GapHold ? OverSteps + 1 : 0;
			if (OverSteps >= C.GapHoldSteps || !FilterStable)
			{
				GapIsHeld = true;
				UnderSteps = HeldSteps = 0;
			}
			return;
		}
		++HeldSteps;
		const BodyShape& Shape = C.Player.Shape;
		const bool PhoneFree = World->IsFree(Phone, Shape, PlayerBody);
		if (HeldSteps >= C.GapResyncSteps && FilterStable && PhoneFree && CurrentGap >= C.GapRelease)
		{
			World->Teleport(PlayerBody, Phone, Shape);
			Filter.Reset(Phone);
			ReadBodies();
			HeldSteps = 0;
		}
		const bool Good = FilterStable && PhoneFree && CurrentGap < C.GapRelease && World->IsFree(PlayerPos, Shape, PlayerBody);
		UnderSteps = Good ? UnderSteps + 1 : 0;
		if (UnderSteps >= C.GapReleaseSteps)
		{
			GapIsHeld = false;
			OverSteps = 0;
		}
	}

	/** 희망 속도만 정한다. 위치는 Rapier가 결정한다. */
	Vec2 CombatSession::Pursue(Walker& W)
	{
		if (W.State == WalkerState::Notice || W.State == WalkerState::Swipe || W.State == WalkerState::Recover)
		{
			return {}; // 휘두르는 동안 방향을 고정해 옆으로 피할 수 있게 한다
		}
		const Vec2 To = PlayerPos - W.Position;
		const float Distance = Length(To);
		if (Distance < 1e-4f)
		{
			return {};
		}
		Vec2 Heading = To * (1.f / Distance);
		const bool InReach = Distance <= W.Config.AimDistance && !W.Sense.Occluded;
		if (W.State == WalkerState::Walk && !InReach)
		{
			Heading = Steer(W, Heading, Distance);
		}
		const float MaxTurn = W.Config.TurnRate * StepSeconds;
		const float Turn = WrapAngle(std::atan2(Heading.Z, Heading.X) - W.Yaw);
		W.Yaw = WrapAngle(W.Yaw + std::clamp(Turn, -MaxTurn, MaxTurn));
		if (W.State != WalkerState::Walk || InReach)
		{
			return {};
		}
		const Vec2 Forward = FromYaw(W.Yaw);
		return Forward * (W.Config.WalkSpeed * std::max(0.f, Dot(Forward, Heading)));
	}

	/** 막힌 방향이면 좌우로 각도를 벌려 첫 번째 빈 방향을 고르고, 다른 적과는 간격을 둔다. */
	Vec2 CombatSession::Steer(Walker& W, Vec2 Direction, float Distance)
	{
		constexpr float LookAhead = 0.9f;
		constexpr float SeparationRadius = 0.9f;
		Vec2 Away;
		for (const Walker& Other : Enemies)
		{
			const Vec2 D = W.Position - Other.Position;
			const float L = Length(D);
			if (Other.Id != W.Id && Other.State != WalkerState::Dead && L > 1e-3f && L < SeparationRadius)
			{
				Away = Away + D * ((SeparationRadius - L) / (SeparationRadius * L));
			}
		}
		Vec2 Wish = Direction + Away * 0.8f;
		const float WishLength = Length(Wish);
		Wish = WishLength > 1e-3f ? Wish * (1.f / WishLength) : Direction;

		const float Need = std::min(LookAhead, Distance);
		if (World->Sweep(W.Position, W.Config.Shape, Wish, Need) >= Need)
		{
			// 목표까지 완전히 트였을 때만 우회 방향을 잊는다. 모서리에서 좌우로 떨지 않게 한다.
			if (World->Sweep(W.Position, W.Config.Shape, Direction, Distance) >= Distance)
			{
				W.DetourSide = 0;
			}
			return Wish;
		}
		const float Base = std::atan2(Wish.Z, Wish.X);
		for (int I = 1; I <= 9; ++I)
		{
			for (int Pass = 0; Pass < 2; ++Pass)
			{
				const int Side = (Pass == 0) == (W.DetourSide >= 0) ? 1 : -1;
				if (W.DetourSide != 0 && Side != W.DetourSide)
				{
					continue;
				}
				const Vec2 Try = FromYaw(Base + float(Side * I) * (KPi / 12.f));
				if (World->Sweep(W.Position, W.Config.Shape, Try, Need) >= Need)
				{
					W.DetourSide = Side;
					return Try;
				}
			}
		}
		W.DetourSide = -W.DetourSide; // 이쪽은 막혔다. 다음 스텝에 반대쪽을 본다
		return Wish;
	}

	bool CombatSession::InView(const Walker& W, const ArInput& Input)
	{
		// 머리, 가슴, 골반 중 하나라도 시야 안에 있고 장애물에 가리지 않으면 보이는 것으로 본다.
		for (const float Ratio : {0.92f, 0.70f, 0.50f})
		{
			const Vec3 Point{W.Position.X, W.Config.Shape.Height * Ratio, W.Position.Z};
			const Vec3 D = Point - Input.CameraPosition;
			const float F = Dot(D, Input.CameraForward);
			if (F > 0.f && std::fabs(std::atan2(Dot(D, Input.CameraRight), F)) <= Settings.HalfFovH
				&& std::fabs(std::atan2(Dot(D, Input.CameraUp), F)) <= Settings.HalfFovV
				&& !World->SegmentBlocked(Input.CameraPosition, Point))
			{
				return true;
			}
		}
		return false;
	}

	void CombatSession::Sense(Walker& W, const ArInput& Input)
	{
		W.Stride += Length(W.Position - W.PreviousPosition);
		const Vec2 To = PlayerPos - W.Position;
		const float ChestA = W.Config.Shape.Height * 0.7f;
		const float ChestB = Settings.Player.Shape.Height * 0.7f;
		StrikeContext& C = W.Sense;
		C.Distance = Length(To);
		C.AngleError = WrapAngle(std::atan2(To.Z, To.X) - W.Yaw);
		C.InView = InView(W, Input);
		C.Occluded = World->SegmentBlocked({W.Position.X, ChestA, W.Position.Z}, {PlayerPos.X, ChestB, PlayerPos.Z});
		C.TrackingValid = Input.PositionTracked && Input.ScaleValid;
		C.GapHeld = GapIsHeld;
		C.AttackerAlive = W.Health > 0;
		C.PlayerAlive = Health > 0;
		C.Invulnerable = Input.Invulnerable;
		C.Evading = Input.Evading;
	}

	void CombatSession::Enter(Walker& W, WalkerState S)
	{
		W.State = S;
		W.StateSteps = 0;
		if (S == WalkerState::Aim)
		{
			W.AttackId = NextAttackId++;
			W.AttackSpent = false;
		}
		else if (S != WalkerState::Swipe)
		{
			W.AttackId = 0;
		}
	}

	void CombatSession::AdvanceAttack(Walker& W)
	{
		const WalkerConfig& C = W.Config;
		++W.StateSteps;
		switch (W.State)
		{
		case WalkerState::Notice:
			if (W.StateSteps >= C.NoticeSteps) Enter(W, WalkerState::Walk);
			break;
		case WalkerState::Walk:
			if (CanStartAim(W.Sense, C)) Enter(W, WalkerState::Aim);
			break;
		case WalkerState::Aim:
			if (ShouldCancelAim(W.Sense, C)) Enter(W, WalkerState::Walk);
			else if (W.StateSteps >= C.AimSteps) Enter(W, WalkerState::Swipe);
			break;
		case WalkerState::Swipe:
			if (W.StateSteps == C.StrikeStep && !W.AttackSpent)
			{
				W.AttackSpent = true; // 결과와 상관없이 판정 기회를 쓴다
				const StrikeResult Result = EvaluateStrike(W.Sense, C);
				if (Result == StrikeResult::Hit)
				{
					Health = std::max(0, Health - C.Damage);
				}
				if (OnStrike)
				{
					OnStrike({StepCount, W.Id, W.AttackId, Result, W.Sense.Distance, W.Sense.AngleError, Health});
				}
			}
			if (W.StateSteps >= C.SwipeSteps) Enter(W, WalkerState::Recover);
			break;
		case WalkerState::Recover:
			if (W.StateSteps >= C.RecoverSteps) Enter(W, WalkerState::Walk);
			break;
		case WalkerState::Dead:
			break;
		}
	}

	bool CombatSession::CanFire() const
	{
		return CurrentPhase == SessionPhase::Running && !GapIsHeld && Health > 0;
	}

	bool CombatSession::DamageWalker(uint32_t WalkerId, int Amount)
	{
		if (!CanFire() || Amount <= 0)
		{
			return false;
		}
		for (Walker& W : Enemies)
		{
			if (W.Id == WalkerId && W.State != WalkerState::Dead)
			{
				W.Health = std::max(0, W.Health - Amount);
				if (W.Health == 0)
				{
					Enter(W, WalkerState::Dead);
					World->Remove(W.Body);
					W.Body = 0;
					W.Velocity = {};
					W.PlayerContact = {};
				}
				return true;
			}
		}
		return false;
	}
}

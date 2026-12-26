// 워커 전투 코어. UE 헤더에 의존하지 않아 에디터 없이도 같은 소스를 시험할 수 있다.
// 거리 m, 시간은 1/60초 스텝, 각도 rad.
#pragma once

#include "EclWorld.h"
#include <functional>
#include <memory>
#include <vector>

namespace Eclipse
{
	constexpr int StepsPerSecond = 60;
	constexpr float StepSeconds = 1.f / StepsPerSecond;

	// ---------------------------------------------------------------- 설정

	/** 적 유형별 값. 워커 수치를 다른 적에게 그대로 쓰지 않는다. */
	struct WalkerConfig
	{
		BodyShape Shape;
		// 지시서 6장에서 정한 값
		float WalkSpeed = 0.72f;
		float AimDistance = 1.02f;
		float CancelDistance = 1.50f;
		float StrikeDistance = 1.20f;
		float StrikeAngle = 0.78f;
		int AimSteps = 36;    // 0.60초
		int StrikeStep = 12;  // 휘두른 뒤 0.20초
		int Damage = 20;
		// 원본 소스가 없어 정한 후보값. 실기기에서 튜닝한다.
		int NoticeSteps = 30;
		int SwipeSteps = 30;
		int RecoverSteps = 54;
		float TurnRate = 3.5f;
		float MaxAccel = 4.f;
		int Health = 100;
	};

	struct PlayerConfig
	{
		BodyShape Shape;
		int Health = 100;
		float FollowGain = 8.f;  // 걷기 0.6 m/s에서 간격이 참고 GIF와 비슷한 약 0.07 m
		float MaxSpeed = 2.5f;
		float MaxAccel = 8.f;
	};

	struct SessionConfig
	{
		PlayerConfig Player;
		// 포즈 필터
		float FilterTau = 0.04f;
		float JumpDistance = 0.35f;    // 한 스텝에 이보다 움직이면(21 m/s) 추적 점프로 본다
		int JumpSettleSteps = 15;
		// 간격 보호. WebAR 19-8.2 검토 기록의 후보값
		float GapHold = 0.48f;
		int GapHoldSteps = 15;         // 0.25초
		float GapRelease = 0.14f;
		int GapReleaseSteps = 9;       // 0.15초
		int GapResyncSteps = 60;       // 보류가 1초 이어지면 빈 위치로 재동기화
		// 카메라 시야 (반각)
		float HalfFovH = 0.58f;
		float HalfFovV = 0.80f;
		int MaxStepsPerFrame = 5;      // 넘친 시간은 버린다
	};

	// ---------------------------------------------------------------- 판정 규칙 (순수 함수)

	enum class WalkerState : uint8_t { Notice, Walk, Aim, Swipe, Recover, Dead };

	enum class StrikeResult : uint8_t
	{
		Hit, TrackingLost, GapHold, AttackerDead, PlayerDead, Invulnerable, Evading,
		OutOfRange, BadAngle, OutOfView, Occluded
	};

	const char* ToString(WalkerState S);
	const char* ToString(StrikeResult R);

	struct StrikeContext
	{
		float Distance = 0.f;
		float AngleError = 0.f;
		bool InView = true;
		bool Occluded = false;
		bool TrackingValid = true;
		bool GapHeld = false;
		bool AttackerAlive = true;
		bool PlayerAlive = true;
		bool Invulnerable = false;
		bool Evading = false;
	};

	bool CanStartAim(const StrikeContext& C, const WalkerConfig& W);
	bool ShouldCancelAim(const StrikeContext& C, const WalkerConfig& W);
	StrikeResult EvaluateStrike(const StrikeContext& C, const WalkerConfig& W);

	// ---------------------------------------------------------------- 입력

	struct ArInput
	{
		bool FloorConfirmed = false;
		/** 위치까지 추적 중일 때만 true. 회전 전용 추적은 false로 넣는다. */
		bool PositionTracked = false;
		bool ScaleValid = false;
		/** 앵커 로컬 좌표 (m). */
		Vec3 CameraPosition;
		Vec3 CameraForward{1.f, 0.f, 0.f};
		Vec3 CameraRight{0.f, 0.f, 1.f};
		Vec3 CameraUp{0.f, 1.f, 0.f};
		bool Invulnerable = false;
		bool Evading = false;
	};

	/** 손 떨림을 줄이고, 순간 점프는 새 위치에서 안정될 때까지 받아들이지 않는다. */
	class PoseFilter
	{
	public:
		void Reset(Vec2 At);
		Vec2 Step(Vec2 Raw, const SessionConfig& C);
		bool JumpPending() const { return Pending; }

	private:
		Vec2 Value, LastRaw, Candidate;
		int Settled = 0;
		bool Pending = false;
	};

	// ---------------------------------------------------------------- 전투

	enum class SessionPhase : uint8_t { NoFloor, AwaitConfirm, Running, TrackingLost, AwaitReconfirm, Failed };

	struct WalkerSpawn
	{
		Vec2 At;
		float Yaw = 0.f;
		WalkerConfig Config;
	};

	struct BoxObstacle
	{
		Vec3 Center;
		Vec3 HalfExtents;
		float Yaw = 0.f;
	};

	struct Walker
	{
		uint32_t Id = 0;
		WalkerConfig Config;
		BodyId Body = 0;
		WalkerState State = WalkerState::Notice;
		int StateSteps = 0;
		int Health = 0;
		float Yaw = 0.f;
		uint32_t AttackId = 0;      // 0이면 진행 중인 공격이 없다
		bool AttackSpent = false;
		int DetourSide = 0;
		float Stride = 0.f;         // 충돌 후 실제로 이동한 수평 거리. 보폭 연출용
		Vec2 Position, PreviousPosition, Velocity;
		Contact PlayerContact;
		StrikeContext Sense;        // 직전 스텝의 거리, 각도, 시야, 가림
	};

	struct StrikeEvent
	{
		uint64_t Step = 0;
		uint32_t WalkerId = 0;
		uint32_t AttackId = 0;
		StrikeResult Result = StrikeResult::OutOfRange;
		float Distance = 0.f;
		float AngleError = 0.f;
		int HealthAfter = 0;
	};

	class CombatSession
	{
	public:
		explicit CombatSession(SessionConfig Config = {});

		/** 플레이어 체력까지 되돌리고 처음부터 시작한다. 바닥 확인이 다시 필요하지는 않다. */
		void Restart(const std::vector<WalkerSpawn>& Spawns, const std::vector<BoxObstacle>& Obstacles = {});
		/** 체력을 유지한 채 적과 장애물을 바꾼다. 이전 물리 월드는 모두 해제된다. */
		void StartWave(const std::vector<WalkerSpawn>& Spawns, const std::vector<BoxObstacle>& Obstacles = {});

		/** 최초 시작 또는 추적 복구 뒤의 사용자 확인. */
		bool Confirm();

		/** 렌더 프레임마다 한 번. 진행한 물리 스텝 수를 돌려준다. */
		int Frame(float DeltaSeconds, const ArInput& Input);

		/** 앱 일시정지와 복귀. 밀린 시간을 버리고 복귀 뒤 확인을 받는다. */
		void Suspend();

		bool DamageWalker(uint32_t WalkerId, int Amount);
		bool CanFire() const;

		SessionPhase Phase() const { return CurrentPhase; }
		int PlayerHealth() const { return Health; }
		bool GapHeld() const { return GapIsHeld; }
		/** 휴대폰 바닥 투영과 플레이어 몸 사이 수평 거리. */
		float Gap() const { return CurrentGap; }
		uint64_t StepNumber() const { return StepCount; }
		Vec2 PhonePosition() const { return Phone; }
		Vec2 PlayerPosition() const { return PlayerPos; }
		Vec2 PlayerVelocity() const { return PlayerVel; }
		Vec3 PlayerBodyCenter() const { return PlayerCenter; }
		const std::vector<Walker>& Walkers() const { return Enemies; }
		const SessionConfig& Config() const { return Settings; }
		int32_t PhysicsError() const { return World ? World->Error() : 0; }
		/** 화면 보간용 0..1. 판정에는 쓰지 않는다. */
		float RenderAlpha() const { return Accumulator / StepSeconds; }

		/** 물리 스텝과 판정이 끝날 때마다 불린다. 기록 전용. */
		std::function<void(const CombatSession&)> OnStep;
		std::function<void(const StrikeEvent&)> OnStrike;

	private:
		void BuildWorld(const std::vector<WalkerSpawn>& Spawns, const std::vector<BoxObstacle>& Obstacles);
		void Interrupt(SessionPhase Next);
		void Resync();
		void StepOnce(const ArInput& Input);
		void UpdateGap(bool FilterStable);
		Vec2 Pursue(Walker& W);
		Vec2 Steer(Walker& W, Vec2 Direction, float Distance);
		void ReadBodies();
		void Sense(Walker& W, const ArInput& Input);
		void AdvanceAttack(Walker& W);
		void Enter(Walker& W, WalkerState S);
		bool InView(const Walker& W, const ArInput& Input);

		SessionConfig Settings;
		std::unique_ptr<PhysicsWorld> World;
		std::vector<Walker> Enemies;
		PoseFilter Filter;
		BodyId PlayerBody = 0;
		SessionPhase CurrentPhase = SessionPhase::NoFloor;
		bool Started = false;
		bool GapIsHeld = false;
		int Health = 0;
		int OverSteps = 0, UnderSteps = 0, HeldSteps = 0;
		float CurrentGap = 0.f;
		float Accumulator = 0.f;
		uint64_t StepCount = 0;
		uint32_t NextWalkerId = 1, NextAttackId = 1;
		Vec2 Phone, PlayerPos, PlayerVel;
		Vec3 PlayerCenter;
	};
}

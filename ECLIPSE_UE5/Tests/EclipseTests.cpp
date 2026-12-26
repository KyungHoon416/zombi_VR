// 전투 코어와 실제 Rapier 라이브러리를 함께 링크해 돌리는 검증 프로그램.
// 입력은 모두 모의 값이다. PIE나 실기기 결과가 아니다.
// 사용법: EclipseTests <로그 폴더>
#include "EclCombat.h"
#include "eclipse_rapier.h"

#include <cstdio>
#include <cstring>
#include <limits>
#include <string>

using namespace Eclipse;

static int Passed = 0, Failed = 0;
static bool SectionOk = true;

static void Check(bool Ok, const char* Expr, int Line)
{
	if (Ok)
	{
		++Passed;
	}
	else
	{
		++Failed;
		SectionOk = false;
		std::printf("    실패 %d행: %s\n", Line, Expr);
	}
}
#define CHECK(E) Check(bool(E), #E, __LINE__)
static bool Near(double A, double B, double T) { return std::fabs(A - B) <= T; }

// ---------------------------------------------------------------- 모의 입력

static ArInput Look(Vec2 Phone, Vec2 At, float CameraHeight = 1.45f)
{
	ArInput I;
	I.FloorConfirmed = I.PositionTracked = I.ScaleValid = true;
	I.CameraPosition = {Phone.X, CameraHeight, Phone.Z};
	const Vec2 D = At - Phone;
	const float Yaw = std::atan2(D.Z, D.X);
	I.CameraForward = {std::cos(Yaw), 0.f, std::sin(Yaw)};
	I.CameraRight = {-std::sin(Yaw), 0.f, std::cos(Yaw)};
	return I;
}

static ArInput LookYaw(Vec2 Phone, float Yaw) { return Look(Phone, Phone + FromYaw(Yaw)); }

/** 카메라를 위로 기울인다. */
static void Pitch(ArInput& I, float Up)
{
	const Vec3 F = I.CameraForward;
	I.CameraForward = {F.X * std::cos(Up), std::sin(Up), F.Z * std::cos(Up)};
	I.CameraUp = {-F.X * std::sin(Up), std::cos(Up), -F.Z * std::sin(Up)};
}

static WalkerSpawn Spawn(float X, float Z, float Yaw = KPi)
{
	WalkerSpawn S;
	S.At = {X, Z};
	S.Yaw = Yaw;
	return S;
}

static WalkerSpawn Frozen(float X, float Z, float Yaw = KPi)
{
	WalkerSpawn S = Spawn(X, Z, Yaw);
	S.Config.NoticeSteps = std::numeric_limits<int>::max();
	return S;
}

static void Begin(CombatSession& S, const ArInput& I)
{
	S.Frame(StepSeconds, I);
	S.Confirm();
}

static const Walker& W0(const CombatSession& S) { return S.Walkers()[0]; }

// ---------------------------------------------------------------- 좌표

static void TestSpace()
{
	AnchorSpace A;
	const Vec3 L = A.PointToLocal({100, 200, 300});
	CHECK(Near(L.X, 1, 1e-6) && Near(L.Y, 3, 1e-6) && Near(L.Z, 2, 1e-6));
	const Vec3 Up = A.DirToLocal({0, 0, 1});
	CHECK(Up.Y == 1.f); // 방향에는 배율이 없다
	CHECK(A.DirToLocal({1, 0, 0}).X == 1.f && A.DirToLocal({0, 1, 0}).Z == 1.f);

	// 기울고 돌아간 앵커와 다른 배율에서도 왕복한다
	const double H = 0.5 * 0.9;
	A.Position = {120, -40, -95};
	A.Rotation = {0, 0, std::sin(H), std::cos(H)};
	A.UnitsPerMeter = 50;
	const UeVec P{-33, 271, 18};
	const UeVec R = A.PointToWorld(A.PointToLocal(P));
	CHECK(Near(R.X, P.X, 1e-3) && Near(R.Y, P.Y, 1e-3) && Near(R.Z, P.Z, 1e-3));

	// 회전: q' 로 돌린 결과가 B R B^-1 과 같은지 여러 축에서 확인
	const double S45 = std::sqrt(0.5);
	const UeQuat Qs[] = {{0, 0, 0, 1}, {0, 0, S45, S45}, {S45, 0, 0, S45}, {0, S45, 0, S45}, {0.5, 0.5, 0.5, 0.5}};
	const UeVec Vs[] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
	auto Swap = [](UeVec V) { return UeVec{V.X, V.Z, V.Y}; };
	for (const UeQuat& Q : Qs)
	{
		for (const UeVec& V : Vs)
		{
			const UeVec Want = Swap(Rotate(Q, Swap(V)));
			const UeVec Got = Rotate(SwapQuatBasis(Q), V);
			CHECK(Near(Want.X, Got.X, 1e-9) && Near(Want.Y, Got.Y, 1e-9) && Near(Want.Z, Got.Z, 1e-9));
		}
		const UeQuat Back = SwapQuatBasis(SwapQuatBasis(Q));
		CHECK(Back.X == Q.X && Back.Y == Q.Y && Back.Z == Q.Z && Back.W == Q.W);
	}
	AnchorSpace Bad;
	Bad.UnitsPerMeter = 0;
	CHECK(!Bad.ScaleValid());
}

static void TestFloorCorrection()
{
	// 바닥 +15cm 보정: 발과 캡슐 하단이 함께 한 번만 오른다
	AnchorSpace A;
	A.Position = {0, 0, -120};
	CombatSession S;
	S.Restart({Frozen(3, 0)});
	Begin(S, LookYaw({0, 0}, 0));
	S.Frame(StepSeconds, LookYaw({0, 0}, 0));
	const Walker& W = W0(S);
	auto FootZ = [&] { return A.PointToWorld({W.Position.X, 0, W.Position.Z}).Z; };
	auto CapsuleBottomZ = [&] {
		Vec3 C = S.PlayerBodyCenter();
		C.Y -= S.Config().Player.Shape.Height * 0.5f;
		return A.PointToWorld(C).Z;
	};
	const double F0 = FootZ(), C0 = CapsuleBottomZ();
	CHECK(Near(F0, C0, 1.0));
	A.Position.Z += 15;
	for (int I = 0; I < 30; ++I) S.Frame(StepSeconds, LookYaw({0, 0}, 0));
	CHECK(Near(FootZ() - F0, 15, 0.1));
	CHECK(Near(CapsuleBottomZ() - C0, 15, 0.5));
}

// ---------------------------------------------------------------- 경계값

static void TestBoundaries()
{
	const WalkerConfig W;
	auto Lo = [](float V) { return std::nextafter(V, 0.f); };
	auto Hi = [](float V) { return std::nextafter(V, 10.f); };
	auto At = [](float D, float A = 0) { StrikeContext C; C.Distance = D; C.AngleError = A; return C; };

	CHECK(CanStartAim(At(Lo(1.02f)), W) && CanStartAim(At(1.02f), W) && !CanStartAim(At(Hi(1.02f)), W));
	CHECK(!ShouldCancelAim(At(Lo(1.50f)), W) && ShouldCancelAim(At(1.50f), W) && ShouldCancelAim(At(Hi(1.50f)), W));
	CHECK(EvaluateStrike(At(Lo(1.20f)), W) == StrikeResult::Hit);
	CHECK(EvaluateStrike(At(1.20f), W) == StrikeResult::Hit);
	CHECK(EvaluateStrike(At(Hi(1.20f)), W) == StrikeResult::OutOfRange);
	for (const float Sign : {1.f, -1.f})
	{
		CHECK(EvaluateStrike(At(1, Sign * Lo(0.78f)), W) == StrikeResult::Hit);
		CHECK(EvaluateStrike(At(1, Sign * 0.78f), W) == StrikeResult::Hit);
		CHECK(EvaluateStrike(At(1, Sign * Hi(0.78f)), W) == StrikeResult::BadAngle);
	}

	// 차단 조건은 각자 혼자서도 피해를 막는다
	auto Only = [&](void (*Set)(StrikeContext&)) { StrikeContext C = At(1); Set(C); return EvaluateStrike(C, W); };
	CHECK(Only([](StrikeContext& C) { C.TrackingValid = false; }) == StrikeResult::TrackingLost);
	CHECK(Only([](StrikeContext& C) { C.GapHeld = true; }) == StrikeResult::GapHold);
	CHECK(Only([](StrikeContext& C) { C.Occluded = true; }) == StrikeResult::Occluded);
	CHECK(Only([](StrikeContext& C) { C.InView = false; }) == StrikeResult::OutOfView);
	CHECK(Only([](StrikeContext& C) { C.Invulnerable = true; }) == StrikeResult::Invulnerable);
	CHECK(Only([](StrikeContext& C) { C.Evading = true; }) == StrikeResult::Evading);
	CHECK(Only([](StrikeContext& C) { C.PlayerAlive = false; }) == StrikeResult::PlayerDead);
	CHECK(Only([](StrikeContext& C) { C.AttackerAlive = false; }) == StrikeResult::AttackerDead);
	CHECK(EvaluateStrike(At(std::nanf("")), W) != StrikeResult::Hit);
	CHECK(EvaluateStrike(At(1, std::nanf("")), W) != StrikeResult::Hit);
}

// ---------------------------------------------------------------- 세션 동작

static void TestFloorGate()
{
	CombatSession S;
	S.Restart({Spawn(0.9f, 0)});
	ArInput I = LookYaw({0, 0}, 0);
	I.FloorConfirmed = false;
	for (int K = 0; K < 600; ++K) S.Frame(StepSeconds, I);
	CHECK(S.StepNumber() == 0 && S.PlayerHealth() == 100 && !S.Confirm());

	// 회전 전용이거나 축척이 무효하면 시작하지 않는다
	I = LookYaw({0, 0}, 0);
	I.PositionTracked = false;
	S.Frame(StepSeconds, I);
	CHECK(!S.Confirm());
	I.PositionTracked = true;
	I.ScaleValid = false;
	S.Frame(StepSeconds, I);
	CHECK(!S.Confirm());
	I.ScaleValid = true;
	S.Frame(StepSeconds, I);
	CHECK(S.Phase() == SessionPhase::AwaitConfirm && S.Confirm());
}

static void TestRotationAndWalk()
{
	// 회전만 하면 거리 300cm 유지, 100cm 전진하면 200cm
	CombatSession S;
	S.Restart({Frozen(3, 0)});
	Begin(S, LookYaw({0, 0}, 0));
	bool Seen = false, Hidden = false;
	const uint32_t Id = W0(S).Id;
	for (int K = 0; K < 360; ++K)
	{
		S.Frame(StepSeconds, LookYaw({0, 0}, float(K) * KPi / 180.f));
		Seen |= W0(S).Sense.InView;
		Hidden |= !W0(S).Sense.InView;
		if (!Near(W0(S).Sense.Distance, 3.0, 0.002)) { CHECK(!"회전 중 거리 변화"); break; }
	}
	CHECK(Seen && Hidden && W0(S).Id == Id);
	for (int K = 1; K <= 100; ++K) S.Frame(StepSeconds, LookYaw({K * 0.01f, 0}, 0));
	for (int K = 0; K < 90; ++K) S.Frame(StepSeconds, LookYaw({1, 0}, 0));
	CHECK(Near(W0(S).Sense.Distance, 2.0, 0.01));

	// 카메라를 위아래로 기울여도 몸 위치와 높이는 그대로다
	for (const float P : {-1.2f, 1.2f})
	{
		ArInput I = LookYaw({1, 0}, 0);
		Pitch(I, P);
		for (int K = 0; K < 30; ++K) S.Frame(StepSeconds, I);
		CHECK(Near(W0(S).Sense.Distance, 2.0, 0.01) && Near(S.PlayerBodyCenter().Y, 0.85, 0.005));
		CHECK(!W0(S).Sense.InView);
	}
}

static void TestOffscreenPursuitAndSpeed()
{
	CombatSession S;
	S.Restart({Spawn(4, 0)});
	Begin(S, LookYaw({0, 0}, KPi));
	const uint32_t Id = W0(S).Id;
	for (int K = 0; K < 90; ++K) S.Frame(StepSeconds, LookYaw({0, 0}, KPi));
	const float X0 = W0(S).Position.X;
	for (int K = 0; K < 60; ++K) S.Frame(StepSeconds, LookYaw({0, 0}, KPi));
	CHECK(Near(X0 - W0(S).Position.X, 0.72, 0.005)); // 등 뒤에서도 0.72 m/s로 걷는다
	for (int K = 0; K < 400; ++K) S.Frame(StepSeconds, LookYaw({0, 0}, KPi));
	CHECK(S.PlayerHealth() == 100 && W0(S).State == WalkerState::Walk); // 안 보이면 공격을 준비하지 않는다
	CHECK(W0(S).Sense.Distance > 0.9f && W0(S).Id == Id);
}

static void TestTimingAndSingleHit()
{
	CombatSession S;
	std::vector<StrikeEvent> Strikes;
	S.OnStrike = [&](const StrikeEvent& E) { Strikes.push_back(E); };
	S.Restart({Spawn(0.95f, 0)});
	const ArInput I = LookYaw({0, 0}, 0);
	Begin(S, I);
	uint64_t AimAt = 0, SwipeAt = 0;
	while (Strikes.empty() && S.StepNumber() < 600)
	{
		S.Frame(StepSeconds, I);
		if (!AimAt && W0(S).State == WalkerState::Aim) AimAt = S.StepNumber();
		if (!SwipeAt && W0(S).State == WalkerState::Swipe) SwipeAt = S.StepNumber();
	}
	CHECK(SwipeAt - AimAt == 36);
	CHECK(Strikes.size() == 1 && Strikes[0].Step - SwipeAt == 12);
	CHECK(Strikes[0].Result == StrikeResult::Hit && S.PlayerHealth() == 80);
	while (W0(S).State != WalkerState::Walk) S.Frame(StepSeconds, I);
	CHECK(Strikes.size() == 1 && S.PlayerHealth() == 80); // 같은 공격은 한 번만
	for (int K = 0; K < 1200; ++K) S.Frame(StepSeconds, I);
	for (size_t K = 1; K < Strikes.size(); ++K) CHECK(Strikes[K].AttackId > Strikes[K - 1].AttackId);
	CHECK(S.PlayerHealth() == 0 && W0(S).State == WalkerState::Walk); // 0에서 멈추고 더 공격하지 않는다
}

/** 준비 도중 지정한 거리로 물러난다. 결과로 타격 이벤트와 준비 취소 여부를 돌려준다. */
static std::vector<StrikeEvent> Retreat(int StartAimStep, float Speed, float Limit, bool ComeBack, bool& Canceled, CombatSession& S)
{
	std::vector<StrikeEvent> Strikes;
	S.OnStrike = [&](const StrikeEvent& E) { Strikes.push_back(E); };
	S.Restart({Spawn(1.0f, 0)});
	float X = 0;
	Begin(S, LookYaw({0, 0}, 0));
	Canceled = false;
	bool Moving = false;
	WalkerState Last = WalkerState::Notice;
	for (int K = 0; K < 150; ++K)
	{
		const Walker& W = W0(S);
		if (W.State == WalkerState::Aim && W.StateSteps >= StartAimStep) Moving = true;
		if (Moving && !(ComeBack && !Strikes.empty())) X = std::max(-Limit, X - Speed * StepSeconds);
		if (ComeBack && !Strikes.empty()) X = std::min(0.f, X + Speed * StepSeconds);
		S.Frame(StepSeconds, LookYaw({X, 0}, 0));
		Canceled |= Last == WalkerState::Aim && W0(S).State == WalkerState::Walk;
		Last = W0(S).State;
		if (Canceled) break;
	}
	S.OnStrike = nullptr;
	return Strikes;
}

static void TestCancelMissEvade()
{
	bool Canceled = false;
	{
		CombatSession S;
		CHECK(Retreat(2, 1.6f, 2.f, false, Canceled, S).empty()); // 1.50m 이상으로 벌어져 취소
		CHECK(Canceled && S.PlayerHealth() == 100 && W0(S).AttackId == 0);
	}
	{
		CombatSession S;
		const auto Hits = Retreat(22, 1.2f, 0.45f, true, Canceled, S); // 취소 없이 1.20m 밖에서 빗나감
		CHECK(!Canceled && Hits.size() == 1 && Hits[0].Result == StrikeResult::OutOfRange);
		CHECK(Hits[0].Distance > 1.20f && Hits[0].Distance < 1.50f);
		CHECK(S.PlayerHealth() == 100); // 뒤이어 사거리 안으로 돌아와도 다시 판정하지 않는다
	}
	// 실제 세션에서 단독 차단: 무적, 회피, 시야 이탈, 장애물
	for (int Case = 0; Case < 3; ++Case)
	{
		CombatSession S;
		std::vector<StrikeEvent> Strikes;
		S.OnStrike = [&](const StrikeEvent& E) { Strikes.push_back(E); };
		S.Restart({Spawn(0.95f, 0)});
		Begin(S, LookYaw({0, 0}, 0));
		for (int K = 0; K < 200 && Strikes.empty(); ++K)
		{
			const bool Swiping = W0(S).State == WalkerState::Swipe;
			ArInput I = LookYaw({0, 0}, Case == 2 && Swiping ? KPi : 0.f);
			I.Invulnerable = Case == 0;
			I.Evading = Case == 1;
			S.Frame(StepSeconds, I);
		}
		const StrikeResult Want[] = {StrikeResult::Invulnerable, StrikeResult::Evading, StrikeResult::OutOfView};
		CHECK(Strikes.size() == 1 && Strikes[0].Result == Want[Case] && S.PlayerHealth() == 100);
	}
}

static void TestObstacles()
{
	{
		// 얇은 벽을 사이에 두고 사거리 안에 있어도 공격하지 못한다. 벽은 우회할 수 없게 길다
		CombatSession S;
		S.Restart({Spawn(0.95f, 0)}, {{{0.47f, 1.f, 0}, {0.02f, 1.f, 30.f}, 0}});
		Begin(S, LookYaw({0, 0}, 0));
		bool Aimed = false;
		for (int K = 0; K < 600; ++K)
		{
			S.Frame(StepSeconds, LookYaw({0, 0}, 0));
			Aimed |= W0(S).State == WalkerState::Aim;
		}
		CHECK(!Aimed && S.PlayerHealth() == 100 && W0(S).Position.X > 0.47f + 0.28f);
	}
	{
		// 상자를 돌아서 도착한다
		CombatSession S;
		S.Restart({Spawn(3.5f, 0)}, {{{1.8f, 0.6f, 0.1f}, {0.2f, 0.6f, 0.7f}, 0.3f}});
		Begin(S, LookYaw({0, 0}, 0));
		float Side = 0;
		for (int K = 0; K < 900 && S.PlayerHealth() == 100; ++K)
		{
			S.Frame(StepSeconds, Look({0, 0}, W0(S).Position));
			Side = std::max(Side, std::fabs(W0(S).Position.Z));
		}
		CHECK(S.PlayerHealth() == 80 && Side > 0.6f);
	}
}

static void TestTrackingLoss()
{
	CombatSession S;
	int Strikes = 0;
	S.OnStrike = [&](const StrikeEvent&) { ++Strikes; };
	S.Restart({Spawn(0.95f, 0)});
	const ArInput Good = LookYaw({0, 0}, 0);
	ArInput Lost = Good;
	Lost.PositionTracked = false;
	Begin(S, Good);
	while (W0(S).State != WalkerState::Swipe) S.Frame(StepSeconds, Good);
	const uint64_t Frozen = S.StepNumber();
	const Vec2 At = W0(S).Position;
	for (int K = 0; K < 600; ++K) S.Frame(StepSeconds, Lost);
	CHECK(S.StepNumber() == Frozen && S.Phase() == SessionPhase::TrackingLost && !S.CanFire());
	CHECK(!S.DamageWalker(W0(S).Id, 10));
	for (int K = 0; K < 60; ++K) S.Frame(StepSeconds, Good);
	CHECK(S.StepNumber() == Frozen && S.Phase() == SessionPhase::AwaitReconfirm); // 확인 전에는 멈춰 있다
	CHECK(S.Confirm() && W0(S).State == WalkerState::Recover);
	for (int K = 0; K < 30; ++K) S.Frame(StepSeconds, Good);
	CHECK(Strikes == 0 && S.PlayerHealth() == 100); // 끊긴 공격이 재개 직후 들어오지 않는다
	CHECK(Length(W0(S).Position - At) < 0.02f && Length(W0(S).Velocity) < 0.05f);

	// 추적이 끊긴 사이 좀비가 있던 자리로 이동했다면 겹치지 않게 떼어 놓는다
	S.Frame(StepSeconds, Lost);
	const ArInput Moved = LookYaw(W0(S).Position, 0);
	S.Frame(StepSeconds, Moved);
	CHECK(S.Confirm() && W0(S).Sense.Distance >= 0.f);
	S.Frame(StepSeconds, Moved);
	CHECK(W0(S).Sense.Distance > 0.56f && S.Gap() < 0.02f && !S.GapHeld());

	// 앱 복귀: 밀린 시간은 버린다
	CHECK(S.Frame(30.f, Moved) <= S.Config().MaxStepsPerFrame);
	CHECK(S.Frame(0.f, Moved) == 0);
	S.Suspend();
	CHECK(S.Frame(5.f, Moved) == 0 && S.Phase() == SessionPhase::AwaitReconfirm);
}

static void TestGapGuard()
{
	// 벽이 몸을 막고 휴대폰만 앞으로 나간 상황
	CombatSession S;
	S.Restart({Frozen(6, 0)}, {{{1.0f, 1.f, 0}, {0.05f, 1.f, 3.f}, 0}});
	Begin(S, LookYaw({0, 0}, 0));
	float X = 0;
	int Over = 0, HeldAt = -1;
	for (int K = 0; K < 200 && HeldAt < 0; ++K)
	{
		X = std::min(X + 0.02f, 1.2f);
		S.Frame(StepSeconds, LookYaw({X, 0}, 0));
		Over = S.Gap() > 0.48f ? Over + 1 : 0;
		if (S.GapHeld()) HeldAt = Over;
	}
	CHECK(HeldAt == 15 && !S.CanFire());
	CHECK(S.PlayerPosition().X < 1.0f - 0.05f - 0.27f);
	// 되돌아오면 간격이 0.14m 미만으로 0.15초 유지된 뒤 풀린다
	int Under = 0;
	for (int K = 0; K < 300 && S.GapHeld(); ++K)
	{
		X = std::max(X - 0.02f, 0.3f);
		S.Frame(StepSeconds, LookYaw({X, 0}, 0));
		// 휴대폰 위치가 벽과 겹치는 동안(X >= 0.68)은 간격이 작아도 풀리면 안 된다
		Under = S.Gap() < 0.14f && X < 0.68f ? Under + 1 : 0;
	}
	CHECK(!S.GapHeld() && Under >= 9 && Under <= 10);

	// 한 프레임 위치 점프는 몸을 끌고 가지 않는다
	CombatSession J;
	J.Restart({Frozen(6, 3)});
	Begin(J, LookYaw({0, 0}, 0));
	J.Frame(StepSeconds, LookYaw({3, 0}, 0));
	CHECK(J.GapHeld());
	for (int K = 0; K < 30; ++K) J.Frame(StepSeconds, LookYaw({0, 0}, 0));
	CHECK(!J.GapHeld() && Length(J.PlayerPosition()) < 0.01f);
	// 새 위치에 머물면 받아들인다
	for (int K = 0; K < 150; ++K) J.Frame(StepSeconds, LookYaw({3, 0}, 0));
	CHECK(!J.GapHeld() && Near(J.PlayerPosition().X, 3, 0.01));
}

static void TestContactIsNotDamage()
{
	// 휘두르지 않는 워커에게 계속 걸어 들어간다: 밀리지만 체력은 그대로
	CombatSession S;
	S.Restart({Frozen(1.5f, 0)});
	Begin(S, LookYaw({0, 0}, 0));
	bool Touched = false;
	float MinDistance = 9;
	for (int K = 0; K < 240; ++K)
	{
		S.Frame(StepSeconds, LookYaw({std::min(K * 0.01f, 1.6f), 0}, 0));
		Touched |= W0(S).PlayerContact.Touching;
		MinDistance = std::min(MinDistance, W0(S).Sense.Distance);
	}
	CHECK(Touched && S.PlayerHealth() == 100);
	CHECK(W0(S).Position.X > 1.9f);        // 적이 밀렸다
	CHECK(MinDistance > 0.54f);            // 서로 뚫고 들어가지 않는다
}

static void TestCrowdAndRestart()
{
	CombatSession S;
	std::vector<WalkerSpawn> Many;
	for (int K = 0; K < 6; ++K)
	{
		const float A = float(K) * KPi / 3.f;
		Many.push_back(Spawn(2.f * std::cos(A), 2.f * std::sin(A), A + KPi));
	}
	S.Restart(Many);
	Begin(S, LookYaw({0, 0}, 0));
	float Closest = 9;
	for (int K = 0; K < 600; ++K)
	{
		S.Frame(StepSeconds, LookYaw({0, 0}, 0));
		for (const Walker& A : S.Walkers())
		{
			Closest = std::min(Closest, A.Sense.Distance);
			for (const Walker& B : S.Walkers())
				if (A.Id < B.Id) Closest = std::min(Closest, Length(A.Position - B.Position));
		}
	}
	CHECK(Closest > 0.54f && S.PlayerHealth() < 100 && S.PhysicsError() == 0);

	// 사망한 적의 충돌체는 사라지고 피해는 한 번만 적용된다
	const uint32_t Id = W0(S).Id;
	S.Restart({Frozen(1, 0)});
	const uint32_t NewId = W0(S).Id;
	CHECK(NewId != Id && S.PlayerHealth() == 100 && !S.DamageWalker(Id, 10));
	CHECK(S.DamageWalker(NewId, 100) && W0(S).State == WalkerState::Dead && !S.DamageWalker(NewId, 100));
	for (int K = 0; K < 200; ++K) S.Frame(StepSeconds, LookYaw({std::min(K * 0.01f, 1.f), 0}, 0));
	CHECK(Near(S.PlayerPosition().X, 1, 0.01));

	// 웨이브 전환: 체력은 유지되고 이전 월드는 남지 않는다
	const uint32_t Worlds = ecl_world_count();
	for (int K = 0; K < 50; ++K) S.StartWave(Many);
	CHECK(ecl_world_count() == Worlds && S.Walkers().size() == 6 && Length(W0(S).Velocity) == 0.f);
}

// ---------------------------------------------------------------- 검증 A

static std::string ScenarioA(const std::string& Path)
{
	std::string Csv = "step,t,phase,px,pz,pvx,pvz,phx,phz,camyaw,zx,zz,zvx,zvz,zyaw,dist,gap,state,attack,inview,occluded,touch,cx,cz,hp,event\n";
	// UE 월드 좌표에서 입력을 만들어 앵커 변환까지 함께 거친다
	AnchorSpace Anchor;
	Anchor.Position = {120, -40, -95};
	Anchor.Rotation = {0, 0, std::sin(0.35), std::cos(0.35)};

	CombatSession S;
	std::string Event;
	std::vector<StrikeEvent> Strikes;
	float SpeedAtStrike = 9;
	S.OnStrike = [&](const StrikeEvent& E) {
		Strikes.push_back(E);
		SpeedAtStrike = Length(S.PlayerVelocity());
		Event = std::string(ToString(E.Result)) + "#" + std::to_string(E.AttackId);
	};
	Vec2 Phone;
	float CamYaw = 0;
	int Phase = 0;
	S.OnStep = [&](const CombatSession& C) {
		const Walker& W = C.Walkers()[0];
		char Row[512];
		std::snprintf(Row, sizeof Row, "%llu,%.4f,%d,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%s,%u,%d,%d,%d,%.5f,%.5f,%d,%s\n",
			(unsigned long long)C.StepNumber(), C.StepNumber() / 60.0, Phase, C.PlayerPosition().X, C.PlayerPosition().Z,
			C.PlayerVelocity().X, C.PlayerVelocity().Z, C.PhonePosition().X, C.PhonePosition().Z, CamYaw, W.Position.X, W.Position.Z,
			W.Velocity.X, W.Velocity.Z, W.Yaw, W.Sense.Distance, C.Gap(), ToString(W.State), W.AttackId, W.Sense.InView,
			W.Sense.Occluded, W.PlayerContact.Touching, W.PlayerContact.Point.X, W.PlayerContact.Point.Z, C.PlayerHealth(), Event.c_str());
		Csv += Row;
		Event.clear();
	};

	auto Input = [&] {
		const UeVec World = Anchor.PointToWorld({Phone.X, 1.45f, Phone.Z});
		ArInput I = LookYaw({0, 0}, 0);
		I.CameraPosition = Anchor.PointToLocal(World);
		I.CameraForward = Anchor.DirToLocal(Anchor.DirToWorld({std::cos(CamYaw), 0, std::sin(CamYaw)}));
		I.CameraRight = Anchor.DirToLocal(Anchor.DirToWorld({-std::sin(CamYaw), 0, std::cos(CamYaw)}));
		return I;
	};
	S.Restart({Spawn(3.05f, 0)});
	Begin(S, Input());

	float Moved = 0;
	int Hold = 0;
	float RotationGap = 0;
	bool Turned = false, AimedWhileMoving = false;
	for (int K = 0; K < 1800 && Phase < 7; ++K)
	{
		const Walker& W = W0(S);
		const Vec2 To = W.Position - Phone;
		const float Aim = std::atan2(To.Z, To.X);
		const float Dt = StepSeconds;
		auto Walk = [&](Vec2 Dir, float Speed) { Phone = Phone + Dir * (Speed * Dt); Moved += Speed * Dt; };
		auto Next = [&] { ++Phase; Moved = 0; Hold = 0; };
		CamYaw = Aim;
		switch (Phase)
		{
		case 0:
			CamYaw = Aim + 0.45f * std::sin(float(++Hold) * 2.f * KPi / 72.f);
			RotationGap = std::max(RotationGap, Length(S.PlayerPosition()));
			if (Hold >= 72) Next();
			break;
		case 1:
			if (Moved < 1.1f) Walk({0, -1}, 0.6f);
			Turned |= std::fabs(WrapAngle(W.Yaw - KPi)) > 0.4f;
			if (W.State == WalkerState::Aim && W.StateSteps >= 20) Next();
			break;
		case 2:
			if (Moved < 0.45f) Walk(To * (-1.f / Length(To)), 1.2f);
			if (!Strikes.empty()) Next();
			break;
		case 3:
			if (++Hold >= 9) Next();
			break;
		case 4:
			Walk({0, 1}, 1.2f); // 멈춘 뒤에야 두 번째 공격 준비가 시작되도록 충분히 벌린다
			AimedWhileMoving |= W.State == WalkerState::Aim;
			if (Moved >= 2.0f) Next();
			break;
		case 5:
			if (Strikes.size() >= 2) Next();
			break;
		case 6:
			if (++Hold >= 72) ++Phase;
			break;
		}
		S.Frame(StepSeconds, Input());
	}
	CHECK(Phase == 7);
	CHECK(RotationGap < 0.001f); // 회전만으로 몸이 움직이지 않는다
	CHECK(Turned);
	CHECK(!AimedWhileMoving && SpeedAtStrike < 0.01f); // 두 번째 공격은 멈춘 상태에서 받는다
	CHECK(Strikes.size() == 2);
	if (Strikes.size() == 2)
	{
		CHECK(Strikes[0].Result == StrikeResult::OutOfRange && Strikes[0].HealthAfter == 100);
		CHECK(Strikes[1].Result == StrikeResult::Hit && Strikes[1].HealthAfter == 80);
		std::printf("    첫 공격 %.3f m %s, 두 번째 %.3f m %s, HP %d\n", Strikes[0].Distance, ToString(Strikes[0].Result),
			Strikes[1].Distance, ToString(Strikes[1].Result), S.PlayerHealth());
	}
	if (!Path.empty())
	{
		if (FILE* F = std::fopen(Path.c_str(), "wb"))
		{
			std::fwrite(Csv.data(), 1, Csv.size(), F);
			std::fclose(F);
		}
		else CHECK(!"로그 저장 실패");
	}
	return Csv;
}

static void TestScenarioA(const std::string& Dir)
{
	const std::string First = ScenarioA(Dir + "/chase.csv");
	CHECK(First == ScenarioA("")); // 같은 입력은 같은 로그를 만든다
}

// ---------------------------------------------------------------- 검증 B (충돌 전용 시험 모드. AI와 피해 없음)

struct ContactOutcome
{
	float HumanSide = 0, ZombieSide = 0, ZombiePush = 0, MinDistance = 9;
	float HumanDrop = 0, HumanSlide = 0, ZombieSlide = 0;
	bool Touched = false, Separated = false;
};

static ContactOutcome RunContact(float Offset, std::string& Csv, const char* Name)
{
	constexpr float Speed = 1.05f, Accel = 8.f;
	const BodyShape Shape;
	PhysicsWorld World(StepSeconds);
	const float Z = Offset * 0.5f;
	const BodyId Human = World.AddCapsule({-1.5f, -Z}, Shape);
	const BodyId Zombie = World.AddCapsule({1.5f, Z}, Shape);
	ContactOutcome Out;
	for (int Step = 1; Step <= 210; ++Step)
	{
		const float HumanX = World.State(Human).Center.X;
		World.Drive(Human, {HumanX < 0.8f ? Speed : 0.f, 0}, Accel);
		if (!Out.Touched)
		{
			World.Drive(Zombie, {-Speed, 0}, Accel); // 접촉한 뒤에는 전진 입력을 푼다
		}
		World.Step();
		const BodyState H = World.State(Human), E = World.State(Zombie);
		const Contact C = World.ContactBetween(Human, Zombie);
		const float D = Length(Ground(H.Center) - Ground(E.Center));
		if (C.Impulse > 0.f && !Out.Touched) // 실제로 힘을 주고받은 첫 스텝
		{
			Out.Touched = true;
			Out.HumanDrop = Speed - H.Velocity.X;
			Out.HumanSlide = H.Velocity.Z;
			Out.ZombieSlide = E.Velocity.Z;
			std::printf("    %s 첫 접촉 %.3f초, 거리 %.3f m, 충격량 %.1f N·s, 사람 (%.2f, %.2f) 좀비 (%.2f, %.2f) m/s\n", Name,
				Step / 60.0, D, C.Impulse, H.Velocity.X, H.Velocity.Z, E.Velocity.X, E.Velocity.Z);
		}
		Out.Separated = Out.Touched && !C.Touching;
		Out.MinDistance = std::min(Out.MinDistance, D);
		Out.HumanSide = std::max(Out.HumanSide, std::fabs(H.Center.Z + Z));
		Out.ZombieSide = std::max(Out.ZombieSide, std::fabs(E.Center.Z - Z));
		Out.ZombiePush = std::max(Out.ZombiePush, E.Velocity.X);
		char Row[320];
		std::snprintf(Row, sizeof Row, "%s,%d,%.4f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%d,%.5f,%.5f,%.3f\n", Name, Step, Step / 60.0,
			H.Center.X, H.Center.Z, H.Velocity.X, H.Velocity.Z, E.Center.X, E.Center.Z, E.Velocity.X, E.Velocity.Z, D,
			C.Touching, C.Point.X, C.Point.Z, C.Impulse);
		Csv += Row;
	}
	CHECK(World.Ok());
	return Out;
}

static void TestScenarioB(const std::string& Dir)
{
	std::string Csv = "case,step,t,px,pz,pvx,pvz,zx,zz,zvx,zvz,dist,touch,cx,cz,impulse\n";
	const ContactOutcome Front = RunContact(0.f, Csv, "front");
	const ContactOutcome Oblique = RunContact(0.45f, Csv, "oblique");
	CHECK(Front.Touched && Oblique.Touched && Front.Separated && Oblique.Separated);
	CHECK(Front.HumanDrop > 0.3f);                                   // 사람 속도도 바뀐다
	CHECK(Front.ZombiePush > 0.5f);                                  // 정면에서는 밀린다
	CHECK(Front.HumanSide < 0.01f && Front.ZombieSide < 0.01f);      // 정면은 옆으로 새지 않는다
	CHECK(Oblique.HumanSlide < -0.3f && Oblique.ZombieSlide > 0.3f); // 비스듬하면 서로 반대쪽으로 갈라진다
	CHECK(Oblique.HumanSide > 0.02f && Oblique.ZombieSide > 0.2f);   // 사람은 이동 제어가 옆 속도를 곧 줄인다
	CHECK(Front.MinDistance > 0.54f && Oblique.MinDistance > 0.54f);
	if (FILE* F = std::fopen((Dir + "/contact.csv").c_str(), "wb"))
	{
		std::fwrite(Csv.data(), 1, Csv.size(), F);
		std::fclose(F);
	}
	else CHECK(!"로그 저장 실패");
}

int main(int Argc, char** Argv)
{
	const std::string Dir = Argc > 1 ? Argv[1] : ".";
	auto Run = [](const char* Name, auto&& Body) {
		SectionOk = true;
		std::printf("%s\n", Name);
		Body();
		std::printf("  => %s\n", SectionOk ? "성공" : "실패");
	};
	Run("좌표와 회전 변환", TestSpace);
	Run("바닥 +15cm 보정", TestFloorCorrection);
	Run("판정 경계값과 단독 차단", TestBoundaries);
	Run("바닥 미확정, 회전 전용, 무효 축척", TestFloorGate);
	Run("360도 회전, 전진, 상하 기울임", TestRotationAndWalk);
	Run("화면 밖 추격과 걸음 속도", TestOffscreenPursuitAndSpeed);
	Run("준비 36스텝, 타격 12스텝, 1회 판정", TestTimingAndSingleHit);
	Run("준비 취소, 빗나감, 회피", TestCancelMissEvade);
	Run("장애물 차단과 우회", TestObstacles);
	Run("추적 손실과 재개, 앱 복귀", TestTrackingLoss);
	Run("간격 보호와 위치 점프", TestGapGuard);
	Run("단순 접촉은 피해가 아님", TestContactIsNotDamage);
	Run("다수 좀비, 사망, 재시작", TestCrowdAndRestart);
	Run("검증 A 추격과 공격", [&] { TestScenarioA(Dir); });
	Run("검증 B 정면과 비스듬한 충돌", [&] { TestScenarioB(Dir); });
	CHECK(ecl_world_count() == 0);
	std::printf("합계: 성공 %d, 실패 %d, 남은 월드 %u\n", Passed, Failed, ecl_world_count());
	return Failed == 0 ? 0 : 1;
}

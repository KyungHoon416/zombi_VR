#include "EclWorld.h"
#include "eclipse_rapier.h"

namespace Eclipse
{
	namespace
	{
		/** 맞닿은 몸을 겹침으로 보지 않기 위한 검사용 여유. */
		constexpr float QuerySkin = 0.01f;

		EclVec3 ToAbi(Vec3 V) { return {V.X, V.Y, V.Z}; }
		Vec3 FromAbi(EclVec3 V) { return {V.x, V.y, V.z}; }
		Vec3 CenterAt(Vec2 At, const BodyShape& Shape) { return {At.X, Shape.CenterY(), At.Z}; }
	}

	PhysicsWorld::PhysicsWorld(float StepSeconds)
	{
		if (ecl_abi_version() != ECL_ABI_VERSION)
		{
			LastError = -1;
			return;
		}
		Note(ecl_world_create(StepSeconds, &Handle));
	}

	PhysicsWorld::~PhysicsWorld()
	{
		if (Handle != 0)
		{
			ecl_world_destroy(Handle);
		}
	}

	void PhysicsWorld::Note(int32_t Code)
	{
		// 최초 오류를 남긴다.
		if (Code != ECL_OK && LastError == 0)
		{
			LastError = Code;
		}
	}

	BodyId PhysicsWorld::AddCapsule(Vec2 At, const BodyShape& Shape)
	{
		const EclCapsuleDesc Desc{ToAbi(CenterAt(At, Shape)), Shape.Radius, Shape.HalfCylinder(), Shape.Mass, Shape.LinearDamping};
		BodyId Body = 0;
		Note(ecl_capsule_add(Handle, &Desc, &Body));
		return Body;
	}

	BodyId PhysicsWorld::AddBox(Vec3 Center, Vec3 HalfExtents, float Yaw)
	{
		BodyId Body = 0;
		Note(ecl_box_add(Handle, ToAbi(Center), ToAbi(HalfExtents), Yaw, &Body));
		return Body;
	}

	void PhysicsWorld::Remove(BodyId Body) { Note(ecl_body_remove(Handle, Body)); }

	void PhysicsWorld::Drive(BodyId Body, Vec2 TargetVelocity, float MaxAccel)
	{
		Note(ecl_capsule_drive(Handle, Body, TargetVelocity.X, TargetVelocity.Z, MaxAccel));
	}

	void PhysicsWorld::Teleport(BodyId Body, Vec2 At, const BodyShape& Shape)
	{
		Note(ecl_capsule_teleport(Handle, Body, ToAbi(CenterAt(At, Shape))));
	}

	void PhysicsWorld::Step() { Note(ecl_world_step(Handle)); }

	BodyState PhysicsWorld::State(BodyId Body)
	{
		EclBodyState S{};
		Note(ecl_capsule_state(Handle, Body, &S));
		return {FromAbi(S.center), FromAbi(S.velocity)};
	}

	Contact PhysicsWorld::ContactBetween(BodyId A, BodyId B)
	{
		EclContact C{};
		Note(ecl_contact(Handle, A, B, &C));
		return {C.touching != 0, FromAbi(C.point), C.impulse};
	}

	bool PhysicsWorld::SegmentBlocked(Vec3 From, Vec3 To)
	{
		// 조회에 실패하면 막힌 것으로 본다. 잘못된 피해를 주지 않는 쪽이다.
		int32_t Blocked = 1;
		Note(ecl_segment_blocked(Handle, ToAbi(From), ToAbi(To), &Blocked));
		return Blocked != 0;
	}

	float PhysicsWorld::Sweep(Vec2 From, const BodyShape& Shape, Vec2 Direction, float MaxDistance)
	{
		float Distance = 0.f;
		Note(ecl_capsule_sweep(Handle, ToAbi(CenterAt(From, Shape)), Shape.Radius - QuerySkin, Shape.HalfCylinder(),
			Direction.X, Direction.Z, MaxDistance, &Distance));
		return Distance;
	}

	bool PhysicsWorld::IsFree(Vec2 At, const BodyShape& Shape, BodyId Ignore)
	{
		int32_t Free = 0;
		Note(ecl_capsule_free(Handle, ToAbi(CenterAt(At, Shape)), Shape.Radius - QuerySkin, Shape.HalfCylinder(), Ignore, &Free));
		return Free != 0;
	}
}

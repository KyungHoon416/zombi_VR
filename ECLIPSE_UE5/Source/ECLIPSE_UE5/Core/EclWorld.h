// Rapier C ABI의 소유권 래퍼. 월드 하나를 소유하고 소멸할 때 해제한다.
#pragma once

#include "EclSpace.h"
#include <cstdint>

namespace Eclipse
{
	using BodyId = uint64_t;

	struct BodyShape
	{
		float Radius = 0.28f;
		float Height = 1.70f;
		float Mass = 75.f;
		/** 구동 입력이 없을 때의 수평 감속 (1/s). */
		float LinearDamping = 1.2f;

		float HalfCylinder() const { return Height * 0.5f - Radius; }
		float CenterY() const { return Height * 0.5f; }
	};

	struct BodyState
	{
		Vec3 Center;
		Vec3 Velocity;
	};

	struct Contact
	{
		bool Touching = false;
		Vec3 Point;
		float Impulse = 0.f;
	};

	class PhysicsWorld
	{
	public:
		explicit PhysicsWorld(float StepSeconds);
		~PhysicsWorld();
		PhysicsWorld(const PhysicsWorld&) = delete;
		PhysicsWorld& operator=(const PhysicsWorld&) = delete;

		/** 생성에 실패했거나 호출 중 오류가 났으면 false. 이때 전투를 진행하지 않는다. */
		bool Ok() const { return Handle != 0 && LastError == 0; }
		int32_t Error() const { return LastError; }

		BodyId AddCapsule(Vec2 At, const BodyShape& Shape);
		BodyId AddBox(Vec3 Center, Vec3 HalfExtents, float Yaw);
		void Remove(BodyId Body);

		void Drive(BodyId Body, Vec2 TargetVelocity, float MaxAccel);
		void Teleport(BodyId Body, Vec2 At, const BodyShape& Shape);
		void Step();

		BodyState State(BodyId Body);
		Contact ContactBetween(BodyId A, BodyId B);
		bool SegmentBlocked(Vec3 From, Vec3 To);
		float Sweep(Vec2 From, const BodyShape& Shape, Vec2 Direction, float MaxDistance);
		bool IsFree(Vec2 At, const BodyShape& Shape, BodyId Ignore);

	private:
		void Note(int32_t Code);
		uint64_t Handle = 0;
		int32_t LastError = 0;
	};
}

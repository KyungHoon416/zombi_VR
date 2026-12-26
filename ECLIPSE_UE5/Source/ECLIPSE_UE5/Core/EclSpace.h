// UE 월드(cm, Z 위) ↔ 앵커 로컬 Rapier(m, Y 위) 변환. 좌표와 단위 변환은 이 파일에서만 한다.
#pragma once

#include <cmath>

namespace Eclipse
{
	struct Vec3
	{
		float X = 0.f, Y = 0.f, Z = 0.f;
	};

	/** 지면 위 2차원 벡터. Rapier의 X와 Z. */
	struct Vec2
	{
		float X = 0.f, Z = 0.f;
	};

	inline Vec2 operator+(Vec2 A, Vec2 B) { return {A.X + B.X, A.Z + B.Z}; }
	inline Vec2 operator-(Vec2 A, Vec2 B) { return {A.X - B.X, A.Z - B.Z}; }
	inline Vec2 operator*(Vec2 A, float S) { return {A.X * S, A.Z * S}; }
	inline float Dot(Vec2 A, Vec2 B) { return A.X * B.X + A.Z * B.Z; }
	inline float Length(Vec2 A) { return std::sqrt(Dot(A, A)); }
	inline Vec2 Ground(Vec3 V) { return {V.X, V.Z}; }
	inline Vec2 FromYaw(float Yaw) { return {std::cos(Yaw), std::sin(Yaw)}; }

	inline Vec3 operator-(Vec3 A, Vec3 B) { return {A.X - B.X, A.Y - B.Y, A.Z - B.Z}; }
	inline float Dot(Vec3 A, Vec3 B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }

	constexpr float KPi = 3.14159265358979f;

	/** 각도를 -π..π로 접는다. */
	inline float WrapAngle(float A) { return std::remainder(A, 2.f * KPi); }

	/** UE 공간의 값. FVector/FQuat과 성분 순서가 같다. */
	struct UeVec
	{
		double X = 0, Y = 0, Z = 0;
	};
	struct UeQuat
	{
		double X = 0, Y = 0, Z = 0, W = 1;
	};

	UeVec Rotate(const UeQuat& Q, const UeVec& V);

	/**
	 * 바닥 앵커. 지면은 로컬에서 항상 Y=0이므로 바닥 보정은 Position만 바꾼다.
	 * 모델, 캡슐, 공격 범위가 이 변환 하나를 공유해 높이가 두 번 더해지지 않는다.
	 */
	struct AnchorSpace
	{
		UeVec Position;
		UeQuat Rotation;
		double UnitsPerMeter = 100.0;

		bool ScaleValid() const { return std::isfinite(UnitsPerMeter) && UnitsPerMeter > 0.0; }

		Vec3 PointToLocal(const UeVec& World) const;
		UeVec PointToWorld(const Vec3& Local) const;
		/** 방향에는 거리 배율을 적용하지 않는다. */
		Vec3 DirToLocal(const UeVec& World) const;
		UeVec DirToWorld(const Vec3& Local) const;
	};

	/** 회전의 축 변환 B R B^-1. B는 Y와 Z를 맞바꾸는 반사라서 벡터부의 부호가 뒤집힌다. 역변환도 같은 식이다. */
	UeQuat SwapQuatBasis(const UeQuat& Q);
}

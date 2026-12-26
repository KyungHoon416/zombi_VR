#include "EclSpace.h"

namespace Eclipse
{
	UeVec Rotate(const UeQuat& Q, const UeVec& V)
	{
		const UeVec T{
			2.0 * (Q.Y * V.Z - Q.Z * V.Y),
			2.0 * (Q.Z * V.X - Q.X * V.Z),
			2.0 * (Q.X * V.Y - Q.Y * V.X)};
		return {
			V.X + Q.W * T.X + (Q.Y * T.Z - Q.Z * T.Y),
			V.Y + Q.W * T.Y + (Q.Z * T.X - Q.X * T.Z),
			V.Z + Q.W * T.Z + (Q.X * T.Y - Q.Y * T.X)};
	}

	Vec3 AnchorSpace::DirToLocal(const UeVec& World) const
	{
		const UeVec L = Rotate({-Rotation.X, -Rotation.Y, -Rotation.Z, Rotation.W}, World);
		return {float(L.X), float(L.Z), float(L.Y)};
	}

	UeVec AnchorSpace::DirToWorld(const Vec3& Local) const
	{
		return Rotate(Rotation, {Local.X, Local.Z, Local.Y});
	}

	Vec3 AnchorSpace::PointToLocal(const UeVec& World) const
	{
		const double S = 1.0 / UnitsPerMeter;
		return DirToLocal({(World.X - Position.X) * S, (World.Y - Position.Y) * S, (World.Z - Position.Z) * S});
	}

	UeVec AnchorSpace::PointToWorld(const Vec3& Local) const
	{
		const UeVec D = DirToWorld(Local);
		return {
			Position.X + D.X * UnitsPerMeter,
			Position.Y + D.Y * UnitsPerMeter,
			Position.Z + D.Z * UnitsPerMeter};
	}

	UeQuat SwapQuatBasis(const UeQuat& Q)
	{
		return {-Q.X, -Q.Z, -Q.Y, Q.W};
	}
}

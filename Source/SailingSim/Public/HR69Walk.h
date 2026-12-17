#pragma once

#include "CoreMinimal.h"

namespace HR69Walk
{
	// The sole is level from the owner's cabin to the forward berth. The camera stays
	// in local space while the hull rolls, pitches and passes world origin shifts.
	inline FVector2D Entrance() { return FVector2D(-1.75, -0.67); }

	inline bool Clear(FVector2D P)
	{
		constexpr double Radius = 0.16;
		struct FFootprint { double Aft, Forward, Port, Starboard; };
		static constexpr FFootprint Layout[] = {
#define HR69(Kind, A, B, C, D) { A, B, C, D },
#include "HR69Layout.inl"
#undef HR69
		};
		// Inside face of the lined hull, allowing for the turn of the bilge.
		const double U = (P.X + 4.0) / 14.0;
		const double Limit = FMath::Min(2.33, 2.68 - (U < 0 ? 3.0 : 2.90) * U * U);
		if (P.X < -8.52 || P.X > 6.60 || FMath::Abs(P.Y) + Radius > Limit) return false;
		for (const FFootprint& R : Layout)
		{
			if (P.X > R.Aft - Radius && P.X < R.Forward + Radius &&
				P.Y > R.Port - Radius && P.Y < R.Starboard + Radius) return false;
		}
		return true;
	}

	inline FVector2D Move(FVector2D P, FVector2D Delta)
	{
		// Substep hitches so even the thinnest partition stops the viewer. Slide along each axis.
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Delta.Size() / 0.06));
		Delta /= Steps;
		for (int32 I = 0; I < Steps; ++I)
		{
			if (Clear(FVector2D(P.X + Delta.X, P.Y))) P.X += Delta.X;
			if (Clear(FVector2D(P.X, P.Y + Delta.Y))) P.Y += Delta.Y;
		}
		return P;
	}
}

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

	// Aft of the coachroof, facing down the starboard boarding ladder.
	constexpr double LadderY = 1.2135;
	constexpr double TopX = -10.72;
	constexpr double BottomX = -11.59;
	inline FVector2D DeckEntrance() { return FVector2D(-8.79, LadderY); }

	inline bool OnStern(FVector2D P, bool bLowered)
	{
		if (P.X >= TopX)
		{
			// Stay inboard of cleats, backstays and the two gate braces.
			if (P.X > -8.64 || FMath::Abs(P.Y) > (P.X > -10.05 ? 2.17 : 1.66)) return false;
			if (P.X < -10.55 && FMath::Abs(P.Y) < .83) return false;
			return P.X > -10.38 || FMath::Abs(FMath::Abs(P.Y) - .826) > .17;
		}
		if (!bLowered || P.X < -11.775 || FMath::Abs(P.Y) > 1.48) return false;
		// Pass between the two rails until the bottom step. The outer strip
		// connects the foot of the ladder to the clear teak on the port side.
		return FMath::Abs(P.Y - LadderY) <= .125 || P.X <= BottomX ||
			(P.X <= -11.10 && P.Y <= .78);
	}

	inline double DeckHeight(FVector2D P)
	{
		if (P.X < TopX && P.Y <= .78) return .45;
		const double T = FMath::Clamp((TopX - P.X) / (TopX - BottomX), 0., 1.);
		// Round off the two landings while following the slope of the treads.
		return 1.92 - 1.47 * (.55 * T + .45 * T * T * (3. - 2. * T));
	}

	inline FVector2D MoveOnStern(FVector2D P, FVector2D Delta, bool bLowered)
	{
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(Delta.Size() / .025));
		Delta /= Steps;
		for (int32 I = 0; I < Steps; ++I)
		{
			const bool bClimbing = P.X < TopX && P.X > BottomX && P.Y > .78;
			const double X = P.X + Delta.X * (bClimbing ? .36 : 1.);
			if (OnStern({X, P.Y}, bLowered)) P.X = X;
			if (OnStern({P.X, P.Y + Delta.Y}, bLowered)) P.Y += Delta.Y;
		}
		return P;
	}
}

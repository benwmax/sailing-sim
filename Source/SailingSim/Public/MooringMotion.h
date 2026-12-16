#pragma once

#include "CoreMinimal.h"

/** Visual response inside a sheltered berth. Metres for the wave sample, cm in boat space.
 * Absolute render time makes the same pose independent of frame rate and camera cuts. */
namespace MooringMotion
{
	struct FResponse
	{
		FTransform Offset;
		double Swing, Strength, Phase;
	};

	inline FResponse Sample(double Time, double Seed, double WindMs, double Height, double VerticalSpeed,
		double AlongSlope, double AcrossSlope, bool bCruiser, double Fade)
	{
		const double Mass = bCruiser ? 0.68 : 1.0;
		const double Drive = FMath::Clamp(0.13 * WindMs + 1.8 * FMath::Abs(Height) + 0.25 * FMath::Abs(VerticalSpeed), 0., 1.);
		const double A = Fade * Mass * Drive;
		const double Phase = Time * (1.86 + 0.23 * FMath::Cos(Seed)) * FMath::Sqrt(Mass) + Seed;
		const double Long = Time * 0.94 + Seed * 2.7;
		const double Heel = 2.05 * A * FMath::Sin(Phase) + Fade * Mass * FMath::Clamp(17. * AcrossSlope, -1.2, 1.2);
		const double Trim = 0.65 * A * FMath::Sin(Phase * 0.81) + Fade * Mass * FMath::Clamp(12. * AlongSlope, -0.6, 0.6);
		const double Lift = Fade * FMath::Clamp(70. * Height, -9., 9.) + 3.4 * A * FMath::Cos(Phase + 0.3);
		const FVector Shift(4.5 * A * FMath::Sin(Long), 6. * A * FMath::Cos(Long * 0.82), Lift);
		return {FTransform(FRotator(Trim, 0.85 * A * FMath::Sin(Long - 0.4), Heel), Shift),
			A * 8. * FMath::Sin(Phase - 0.55), A, Phase};
	}

	// Parabolic sag: spare arc length is approximately 8*sag^2 / (3*span).
	inline double Sag(double SlackCm, double RestCm, double SpanCm)
	{
		const double Excess = 8. * SlackCm * SlackCm / (3. * RestCm) + RestCm - SpanCm;
		return FMath::Sqrt(FMath::Clamp(0.375 * SpanCm * Excess, 0., 4. * SlackCm * SlackCm));
	}
}

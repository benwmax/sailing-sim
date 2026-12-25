#pragma once

#include "CoreMinimal.h"
#include "MarinaActor.h"

// Centimetres in the resting boat frame. Visual constraints only, evaluated
// from this frame's waves, wind and cleat poses without integration history.
namespace BerthContact
{
	inline double Face(const FBerthedBoat& Plan, const FVector& Eye)
	{
		// PierY is the cleat, inset 12 cm. Fingers have a 60 cm deck
		// and a 6 cm rub strip on each side (MarinaActor::RubStrips).
		if (Plan.PierY != 0.f)
			return Plan.PierY * Eye.Y > 0. ? 100. * FMath::Abs(Plan.PierY) - 12. : 0.;
		const double Root = 50. * Plan.FingerLength + 40.;
		if (!Plan.HasFinger(Eye.Y) || Eye.X < Root - 100. * Plan.FingerLength || Eye.X > Root - 10.) return 0.;
		return 50. * Plan.SlipWidth - 36.;
	}

	// Only a taut line pulls. Use the same spare arc length as MooringMotion::Sag.
	inline FVector Pull(const FVector& ToCleat, double Length, double Slack)
	{
		if (Length <= 0.) return FVector::ZeroVector;
		const double Span = ToCleat.Size();
		const double Stretch = Span - Length - 8. * Slack * Slack / (3. * Length);
		if (Stretch <= 0.) return FVector::ZeroVector;
		return FVector(ToCleat.X, ToCleat.Y, 0.) * (Stretch / Span);
	}

	// Rail stations sampled from build_berthed.py (half_beam and deck_z)
	// just ahead of the aft fender. The bearing point stays on the hull.
	inline FVector SpringLead(const FVector& Rail, const FVector& Lead, bool bJ22)
	{
		if (Rail.X >= 0. || Lead.X < -Rail.X * 0.75 || Rail.Y * Lead.Y <= 0.) return FVector::ZeroVector;
		const double Side = FMath::Sign(Rail.Y);
		return bJ22 ? FVector(-66.6, Side * 122.34, 70.8) : FVector(-53.38, Side * 116.7, 70.6);
	}

	// Use the actual rib / fabric envelope from build_berthed.py.
	inline double Radius(bool bCruiser, bool bCovered)
	{
		return (bCruiser ? 10.8 : 8.25) * (bCovered ? 1.06 : 1.03);
	}

	inline double Limit(double Overlap, double R)
	{
		// Rubber progressively stiffens over the last 15% of its diameter.
		const double Travel = 0.3 * R;
		return Overlap <= 0. ? 0. : Overlap * Overlap / (Travel + Overlap);
	}

	inline FTransform Fender(const FVector& Eye, double Swing, double Gap, double RadiusCm,
		double Slide, double Vertical, double Depth, double Detail)
	{
		const double Side = FMath::Sign(Eye.Y);
		const double Touch = Detail * (1. - FMath::SmoothStep(0., 4., Gap));
		const double Crush = Detail * FMath::Clamp(-Gap / (2. * RadiusCm), 0., 0.15);
		// Grip resists pendulum motion and rolls the barrel along the strip.
		// Keep the upper eye on its lanyard. Tilt the centre in half the
		// compression distance so the two contact faces share the deflection.
		const double Roll = -Side * FMath::Clamp(Slide / RadiusCm, -0.55, 0.55) * Touch;
		const double Tilt = FMath::RadiansToDegrees(FMath::Atan2(Crush * RadiusCm, Depth));
		const double Drag = FMath::Clamp(Slide * 0.55, -5., 5.);
		const FRotator Rot(FMath::Lerp(Swing, Drag, Touch), FMath::RadiansToDegrees(Roll),
			Side * (Tilt - 0.48 * FMath::Abs(Swing) * (1. - Touch)));
		const double Axial = 1. + 0.14 * Crush - Touch * FMath::Clamp(Vertical * 0.002, -0.012, 0.012);
		return FTransform(Rot, Eye, FVector(1. + 0.65 * Crush, 1. - Crush, Axial));
	}
}

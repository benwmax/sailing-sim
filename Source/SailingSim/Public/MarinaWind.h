#pragma once

#include "CoreMinimal.h"

namespace MarinaWind
{
	// Downwind vector and bounded load. The shelter on a porch is greatest when the
	// wind reaches it through the building, least when it blows in from the lake.
	inline FVector Load(const FVector& Velocity, double Exposure = 1.)
	{
		const double Speed = Velocity.Size2D();
		return Velocity.GetSafeNormal2D() * FMath::SmoothStep(0., 8., Speed * Exposure);
	}

	inline double Shelter(const FVector& Velocity, const FVector& Out)
	{
		return 0.80 - 0.42 * FMath::SmoothStep(-0.2, 0.8, Velocity.GetSafeNormal2D().Dot(Out));
	}

	// Integrate a unit tangent down the flag. Keeping the length of each segment fixed
	// lets the fly fall under gravity as the gust passes without stretching the fabric.
	inline FVector Tangent(const FVector& LoadVector, double Along, double Phase)
	{
		const double Power = LoadVector.Size();
		const FVector Forward = LoadVector.GetSafeNormal();
		const FVector Across(-Forward.Y, Forward.X, 0.);
		const double Wave = FMath::Sin(Phase-9.*Along) + 0.32*FMath::Sin(1.62*Phase-18.*Along);
		return (LoadVector * 1.65 + Across * (Power * (0.25 + 0.8*Along) * Wave)
			+ FVector::UpVector * (-1. + 0.91*Power + 0.2*Power*Along*Wave)).GetSafeNormal();
	}
}

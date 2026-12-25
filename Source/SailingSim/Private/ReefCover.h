#pragma once
#include "CoreMinimal.h"

namespace BiminiScenery
{
	// Illustrative patch reefs. Both the coarse water tint and the bed use map metres.
	inline float ReefCover(double X, double Y, double Depth)
	{
		if (Depth <= 1.6 || Depth >= 10) return 0;
		const float Bed = FMath::SmoothStep(1.6f, 3.f, float(Depth)) * (1 - FMath::SmoothStep(6.f, 10.f, float(Depth)));
		const float Field = FMath::PerlinNoise2D(FVector2D((X + Y * 0.46) / 380, (Y - X * 0.46) / 185));
		return Bed * FMath::SmoothStep(-0.14f, 0.33f, Field);
	}
}

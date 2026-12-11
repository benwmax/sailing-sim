#pragma once

#include "CoreMinimal.h"

/**
 * docs/storm-underside/ (Dec 11 2026 rework): the storm's textured underside, the "whale's mouth" behind the shelf's lip.
 *
 * The look lives in M_CloudLayers (CLOUD_CODE's //@STORM_UNDERSIDE@ blocks in scripts/make_materials.py) and every value
 * of it is a run-time number: three vector parameters CloudUnderA/B/C, so one material rebuild carries a whole look search.
 *   A: x dark depth (sky light cut in the pouches, 0..1), y pale gain (emission x SunLum on the faces), z lump share
 *      (0 all rolls behind the lip, 1 all lumps), w slope gain (how strongly the pale follows the rolls' forward slopes)
 *   B: x roll wavelength (m), y the clear slot's reach behind the lip (m), z warp (m the coarse shape bends the rolls),
 *      w debug mode (0 off; 1 field paint; 2 flat pale emission; 3 sky light off; 4 albedo halved; base only)
 *   C: x the pouches' albedo share of the dark cut, y the sky cache's ambient lift on the pale faces, z the field paint's
 *      strength, w how far over the storm's base the block reaches (m)
 * -SailingUnder=<n1,n2,...> overrides them in that order (A.xyzw, B.xyzw, C.xyzw; a shorter list overrides the first ones,
 * quote it: CSV args with commas must be quoted); -SailingUnderDebug=<0..4> sets the debug mode alone.
 *
 * Plain logic so SailingSim.Visual.StormUnderside can hold it.
 */
namespace SailingStormUnderside
{
	inline constexpr int32 kNumbers = 12;
	/** The defaults (keep in step with UNDER in scripts/make_materials.py: Tools/clouds/check_sky_churn.py checks them). */
	inline constexpr float kUnderDefaults[12] = { 0.35f, 0.012f, 0.35f, 1.0f, 900.0f, 2500.0f, 350.0f, 0.0f, 0.5f, 0.25f, 2.0f, 400.0f };
	inline constexpr int32 kDebugIndex = 7;   // B.w
	inline constexpr int32 kDebugModes = 4;

	/** The defaults, then the first numbers of List (comma, space or semicolon separated) over them, then Debug (>= 0) as
	 *  the debug mode (clamped to 0..kDebugModes). Returns how many numbers List set. */
	inline int32 Resolve(const FString& List, int32 Debug, float Out[12])
	{
		for (int32 i = 0; i < kNumbers; ++i) Out[i] = kUnderDefaults[i];
		TArray<FString> Parts;
		List.Replace(TEXT(";"), TEXT(",")).Replace(TEXT(" "), TEXT(",")).ParseIntoArray(Parts, TEXT(","), true);
		int32 Set = 0;
		for (const FString& Part : Parts)
		{
			if (Set >= kNumbers) break;
			const FString T = Part.TrimStartAndEnd().TrimQuotes();
			if (T.IsEmpty() || !T.IsNumeric()) continue;
			Out[Set++] = FCString::Atof(*T);
		}
		if (Debug >= 0) Out[kDebugIndex] = float(Debug);
		Out[kDebugIndex] = float(FMath::Clamp(FMath::RoundToInt(Out[kDebugIndex]), 0, kDebugModes));
		return Set;
	}

	inline FLinearColor Vector(const float N[12], int32 Which)
	{
		const int32 B = 4 * FMath::Clamp(Which, 0, 2);
		return FLinearColor(N[B], N[B + 1], N[B + 2], N[B + 3]);
	}
}

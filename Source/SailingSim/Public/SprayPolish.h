// Spray polish (Christmas V1, Bean Dec 16): near the camera the bow-crash sheets grew to about 1.3 m quads, and M_Spray's
// sheet strands (grain 0.6) stop hard at the quad's ends, so a close sheet read as hard sticks and crosses (the J/22 chop
// stills, bench xcap1). This step runs after AWaterSurface::SprayQuadFor on the CPU draw path only: SprayQuadFor itself is
// unchanged (GpuWaterTests holds the GPU route's SP_QuadFor to it). Near quads are capped in size and aspect, sheets drawn a
// third softer, and the opacity set to keep each quad's ink (cover x area), so the spray does not thin out.
// -SailingClassicSprayPolish or sailing.SprayPolish 0 compares.

#pragma once

#include "CoreMinimal.h"

namespace SailingSprayPolish
{
	/** sailing.SprayPolish (1 on, the default) and not -SailingClassicSprayPolish. */
	SAILINGSIM_API bool On();

	inline constexpr float kNearM = 6.f;          // full polish inside this distance from the camera (m)
	inline constexpr float kFarM = 15.f;          // none past it
	inline constexpr float kSheetCapM = 0.8f;     // a near sheet's longest side (m); classic grows to about 1.3
	inline constexpr float kDropsCapM = 0.35f;    // a near clump of drops' longest side (m)
	inline constexpr float kMaxAspect = 2.5f;     // a near quad's length over its width at most
	inline constexpr float kSheetGrain = 0.4f;    // a sheet's grain (classic 0.6): a third of the way to M_Spray's soft veil

	/** 1 inside kNearM, 0 past kFarM, smooth between. */
	inline float NearWeight(float DistM)
	{
		const float T = FMath::Clamp((DistM - kNearM) / (kFarM - kNearM), 0.f, 1.f);
		return 1.f - T * T * (3.f - 2.f * T);
	}

	/** The polished quad. bSheet / bDrops pick the kind (mist and spume pass unchanged). InkPerAlpha is
	 *  AWaterSurface::SprayInkPerAlpha (passed in so this header stays free of the actor). Opacity is set to keep
	 *  Alpha x InkPerAlpha(Grain) x Length x Width, up to 1. */
	inline void Polish(bool bSheet, bool bDrops, float DistM, float (*InkPerAlpha)(float),
		float& Length, float& Width, float& Alpha, float& Grain)
	{
		if (!(bSheet || bDrops) || Length <= 0.f || Width <= 0.f) return;
		const float W = NearWeight(DistM);
		const float Ink0 = Alpha * InkPerAlpha(Grain) * Length * Width;
		const float Cap = bSheet ? kSheetCapM : kDropsCapM;
		float L = FMath::Lerp(Length, FMath::Min(Length, Cap), W);
		float Wd = FMath::Lerp(Width, FMath::Min(Width, Cap), W);
		if (L > kMaxAspect * Wd) L = FMath::Lerp(L, kMaxAspect * Wd, W);
		const float G = bSheet ? FMath::Min(Grain, kSheetGrain) : Grain;
		const float Per = InkPerAlpha(G) * L * Wd;
		const float A = Per > 0.f ? FMath::Min(1.f, Ink0 / Per) : Alpha;   // up or down: a softer grain inks more per alpha
		Length = L; Width = Wd; Alpha = A; Grain = G;
	}
}

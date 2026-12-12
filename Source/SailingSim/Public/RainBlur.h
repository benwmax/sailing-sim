#pragma once

#include "CoreMinimal.h"

/**
 * No motion blur while rain falls (docs/rain-blur/, Dec 18 release). Kept apart from ASailingEnvironment so
 * SailingSim.Visual.RainBlur can check it, as RainV2.h is.
 *
 * Why: the rain streaks are translucent and write no velocity of their own, so the engine's motion blur smears each
 * streak by the velocity of whatever is behind it. Over the boat (still to the chase camera) and the sky that is about
 * zero; over the water streaming past it is not, and on some real-time frames a bright thin streak is smeared sideways
 * into a short, wide, upright block with the blur's own dither as its fill: the "bright bars on the water" (Mac stills 1 s
 * apart, main 69b4042b4: Ultra 9 of 120, High 3 of 60, Medium 2 of 60; PC Ultra 3 of 60; 0 with the blur amount at 0).
 *
 * What: a rain term, 1 with no rain and 0 once streaks are drawn round the camera, multiplies the motion blur amount on
 * both paths:
 * - the player's and chase view: ASailingEnvironment::ApplyCameraLook's 0.25 (Medium and up; Low's engine default 0.5
 *   only if the player turned the Motion blur row on there);
 * - the capture and film camera: 0.5 with -SailingFilm. An explicit -SailingMotionBlur=<a> still wins on that camera
 *   (it is a measuring switch: whoever passes it asks for exactly that blur, bars and all).
 * The term follows the same rain value that draws the streaks (the rain at the camera, which shows the layers above
 * VisibleRain), reaching 0 by FullRain, and moves at most 1 per second (FadePerSecond) so the blur never pops. A new
 * environment (a load, the cast-off reload) starts at its target.
 *
 * The player's Motion blur row keeps working: Off sets r.MotionBlurQuality 0 (no blur in any weather); On means "on,
 * except in rain". -SailingClassicRainBlur restores the old behaviour (the blur in rain too) for comparison;
 * -SailingDebugRain logs the applied amounts once a sim second.
 *
 * Given up: the game's light motion blur (amount 0.25, at most 2 percent of the width) is absent while it rains; the
 * streaks already carry the sense of motion.
 *
 * The late route (docs/rain-late/, off by default until its checks pass): the rain layers and the near drops drawn in the
 * after-motion-blur translucency pass (M_RainLate, M_RainDropsLate), so the blur has already happened when a streak is
 * drawn and cannot smear it. That pass has no depth test, so both materials fade each streak out where the scene is nearer
 * than it (scene depth against its own, over LateFadeCm). The route is live only when every streak the tier draws is late
 * (LateRouteLive); then the term stays 1 and the world keeps its blur in rain. -SailingRainLate opts in, -SailingRainEarly
 * forces this file's first rule (the streaks in the normal pass, the blur off in rain).
 */
namespace SailingRainBlur
{
	/** UpdateRain draws the layers when the rain at the camera is over this (its bRaining). */
	inline constexpr float VisibleRain = 0.01f;
	/** The blur is fully off from this much rain (the Light rain card, 1.5 mm/h, is about 0.17). */
	inline constexpr float FullRain = 0.05f;
	/** The term moves at most this much per second: a whole swing in one second. */
	inline constexpr float FadePerSecond = 1.f;
	/** ApplyCameraLook's amount (a 90 degree shutter) and the engine's own default (Low, where no override is set). */
	inline constexpr float LookAmount = 0.25f;
	inline constexpr float EngineAmount = 0.5f;

	/** The late route's default (on since the PC's W942 to W942I checks, Dec 12 2026: a late cut is this one line). */
	inline constexpr bool LateByDefault = true;
	/** The late materials' soft edge where the scene is nearer than a streak (cm): wider than the depth picture's jitter. */
	inline constexpr float LateFadeCm = 75.f;

	/** The late route draws the fine far streaks the normal pass's temporal upscaler erased (storm thread, step A: about five
	 *  times the streaks on matched crops, all fine short far ones). Per-layer strength for the look ladder, near to far:
	 *  -SailingRainLateGain="g0,g1,g2,g3" (missing entries stay 1, each held to 0..2). */
	inline constexpr int32 LateGainLayers = 4;
	inline void ParseLateGains(const FString& Text, float (&Out)[LateGainLayers])
	{
		for (float& G : Out) G = 1.f;
		TArray<FString> Parts;
		Text.ParseIntoArray(Parts, TEXT(","), false);
		for (int32 I = 0; I < Parts.Num() && I < LateGainLayers; ++I)
		{
			const FString P = Parts[I].TrimStartAndEnd();
			if (!P.IsEmpty() && P.IsNumeric()) Out[I] = FMath::Clamp(FCString::Atof(*P), 0.f, 2.f);
		}
	}

	/** Each tier's late look (storm thread's picks on the PC, Dec 12 2026, docs/rain-late/): drawn late, the thin streaks and
	 *  near drops the normal pass's temporal AA used to fade read heavier, most on TAA tiers (Medium at 67%, High native),
	 *  so their far layers and near drops are drawn lighter until the rain's ink matches the normal pass's (0.85 to 1.2 of
	 *  it in the chase and at the helm). Ultra (TSR at native) matched at full strength. Low draws Medium's two layers and
	 *  no drops. -SailingRainLateGain / -SailingRainLateDropGain replace these. */
	struct FLateLook
	{
		float Layers[LateGainLayers];
		float Drops;
	};
	inline FLateLook LateLookFor(int32 QualityTier)   // ESailingQuality: 0 Low, 1 Medium, 2 High, 3 Ultra
	{
		switch (QualityTier)
		{
		case 0:
		case 1: return { { 1.f, 0.2f, 1.f, 1.f }, 0.2f };     // W942I rung MB
		case 2: return { { 1.f, 0.3f, 0.3f, 1.f }, 0.15f };   // W942I rung HC
		default: return { { 1.f, 1.f, 1.f, 1.f }, 1.f };      // W942: matched at full
		}
	}

	/** Is the late route asked for: -SailingRainEarly wins, then -SailingRainLate, then the default; never with the classic
	 *  rain (its two old cylinders have no late material). */
	inline bool LateRouteWanted(bool bArgLate, bool bArgEarly, bool bClassicRain)
	{
		if (bClassicRain || bArgEarly) return false;
		return bArgLate || LateByDefault;
	}

	/** Is it live: wanted, the layers took M_RainLate, and the drop box either took M_RainDropsLate or draws no drops. A
	 *  half-late rain keeps the blur off: one streak left in the normal pass is enough to draw a bar. */
	inline bool LateRouteLive(bool bWanted, bool bLayersLate, int32 Drops, bool bDropsLate)
	{
		return bWanted && bLayersLate && (Drops == 0 || bDropsLate);
	}

	/** Where the term is heading: 1 with no streaks drawn (or every streak drawn after the blur), falling to 0 as the rain
	 *  at the camera reaches FullRain. */
	inline float Target(float RainHere, bool bStreaksDrawn, bool bLateLive = false)
	{
		if (bLateLive || !bStreaksDrawn || RainHere <= VisibleRain) return 1.f;
		return 1.f - FMath::SmoothStep(VisibleRain, FullRain, RainHere);
	}

	/** One frame's move toward the target (bSnap: a new environment starts where it should be). */
	inline float Step(float Current, float TargetValue, float DeltaSeconds, bool bSnap)
	{
		if (bSnap) return TargetValue;
		return FMath::FInterpConstantTo(Current, TargetValue, FMath::Max(DeltaSeconds, 0.f), FadePerSecond);
	}

	/** The player's view: the look's amount scaled by the term (-SailingClassicRainBlur: the term ignored). */
	inline float ViewAmount(float BaseAmount, float Term, bool bClassic)
	{
		return bClassic ? BaseAmount : BaseAmount * FMath::Clamp(Term, 0.f, 1.f);
	}

	/** The capture and film camera: an explicit -SailingMotionBlur=<a> wins; otherwise as the player's view. */
	inline float CaptureAmount(float CaptureBlur, bool bExplicit, float Term, bool bClassic)
	{
		return bExplicit ? CaptureBlur : ViewAmount(CaptureBlur, Term, bClassic);
	}

	/** What the player sees: the Motion blur row's Off (0) wins whatever the amount; Auto (-1) and On (1) keep it. */
	inline float ShownAmount(int32 MotionBlurRow, float Amount)
	{
		return MotionBlurRow == 0 ? 0.f : Amount;
	}
}

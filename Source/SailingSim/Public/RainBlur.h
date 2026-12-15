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
 * The player's Motion blur row keeps working: Off (the default from the Dec 22 release) sets r.MotionBlurQuality 0 (no
 * blur in any weather); On means "on, except in rain". -SailingClassicRainBlur restores the old behaviour (the blur in rain too) for comparison;
 * -SailingDebugRain logs the applied amounts once a sim second.
 *
 * Given up: the game's light motion blur (amount 0.25, at most 2 percent of the width) is absent while it rains; the
 * streaks already carry the sense of motion. The proper fix (Jan 15) draws the rain after motion blur, a material change.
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

	/** Where the term is heading: 1 with no streaks drawn, falling to 0 as the rain at the camera reaches FullRain. */
	inline float Target(float RainHere, bool bStreaksDrawn)
	{
		if (!bStreaksDrawn || RainHere <= VisibleRain) return 1.f;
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

	/** What the player sees, by USailingSettings::BlurRow: Off (0) wins whatever the amount; the tier's look (-1, benches)
	 *  and On (1) keep it. */
	inline float ShownAmount(int32 MotionBlurRow, float Amount)
	{
		return MotionBlurRow == 0 ? 0.f : Amount;
	}
}

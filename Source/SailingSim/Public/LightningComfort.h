#pragma once

#include "CoreMinimal.h"

/**
 * Lightning comfort (docs/lightning-comfort/, Bean Dec 4 2026, before the Dec 11 release): how the flash of a strike
 * lights the scene, kept apart from ASailingEnvironment so SailingSim.Visual.LightningComfort can check it.
 *
 * Photosensitivity guidance (WCAG 2.3.1, Ofcom/ITU-R BT.1702) allows at most three general flashes a second. The flash
 * light is a directional light over the whole frame, so every pulse is a general flash. The old flash flickered at about
 * 15 Hz (0.6 + 0.4 |sin 47 t|, four dips a strike) and the bolt's point light blinked at 8 Hz; now a strike is one pulse,
 * and a new strike lights the scene again only 0.4 s after the last one did (thunder still sounds for every strike).
 * Settings > Accessibility > Reduce lightning flashes dims the flash to a third, fades it in and out slowly, allows one a
 * second and leaves the bolt's own light off. -SailingClassicLightning keeps the old flicker and fog glow, for stills compared.
 */
namespace SailingLightning
{
	/** Shortest time between two flashes (s): 2.5 a second at most, a margin under the guidance's three. */
	inline constexpr float MinFlashGap = 0.4f;
	/** Reduced: one flash a second at most. */
	inline constexpr float ReducedMinFlashGap = 1.f;
	/** Reduced: the flash's peak (and the cloud's glow) is a third of the full flash. */
	inline constexpr float ReducedPeak = 0.33f;
	/** How fast a flash fades (per second of its 0..1 envelope): about 0.3 s from full. */
	inline constexpr float FadePerSecond = 3.5f;
	/** Reduced: about 0.8 s from its (lower) peak, a soft swell rather than a pop, gone before the next may start. */
	inline constexpr float ReducedFadePerSecond = 0.4f;
	/** Reduced: the flash takes this long to rise to its peak (s), so the change in brightness is gradual. */
	inline constexpr float ReducedRiseSeconds = 0.15f;
	/** The bolt (a cloud-to-ground strike) shows once, this long (s), instead of three blinks. */
	inline constexpr float BoltSeconds = 0.25f;
	/** Reduced: the bolt's light on the scene (none: it would switch on and off in a frame; the flash light, which
	 *  fades, lights the scene instead) and its own glow. */
	inline constexpr float ReducedBoltLight = 0.f;
	inline constexpr float ReducedBoltGlow = 0.5f;

	/** The cloud's own glow around a strike (M_CloudLayers' Flash.w, emission linear in it): at the flash's full level it
	 *  whited the frame out (PC, Dec 4: mean luma 106 -> 235 from the glow alone; the flash light and bolt hardly showed).
	 *  The glow is held to this share of it: 0.06 lifts the storm frame about 40% (luma 147) and keeps its contrast
	 *  (docs/lightning-comfort/, the PC's sweep 0.03-0.2). -SailingCloudFlash=<share> overrides, for stills. */
	inline constexpr float CloudGlowShare = 0.06f;

	/** The flash light's share of the fog (VolumetricScatteringIntensity): none, or it whites out the frame in rain. */
	inline constexpr float FlashFogScattering = 0.f;

	/** A strike at Now may light the scene: no flash yet, or the last one started at least the gap before. */
	inline bool MayFlash(double Now, double LastFlashStart, bool bReduce)
	{
		return LastFlashStart < 0.0 || Now - LastFlashStart >= double(bReduce ? ReducedMinFlashGap : MinFlashGap);
	}

	/** The flash's strength (0..1) for a strike that lights the scene at Strength (0.35 far .. 1 near). */
	inline float Peak(float Strength, bool bReduce)
	{
		return FMath::Clamp(Strength, 0.f, 1.f) * (bReduce ? ReducedPeak : 1.f);
	}

	/** The flash's level Age seconds after it started, for a peak: one pulse (no flicker), rising over ReducedRiseSeconds
	 *  when reduced, then fading linearly. 0 once it has faded. */
	inline float Level(float PeakLevel, float Age, bool bReduce)
	{
		if (Age < 0.f || PeakLevel <= 0.f) return 0.f;
		const float Rise = bReduce ? ReducedRiseSeconds : 0.f;
		if (Age < Rise) return PeakLevel * Age / Rise;
		const float Fade = bReduce ? ReducedFadePerSecond : FadePerSecond;
		return FMath::Max(0.f, PeakLevel - (Age - Rise) * Fade);
	}

	/** The old flash's flicker (-SailingClassicLightning): about 15 Hz. */
	inline float ClassicFlicker(float WorldSeconds)
	{
		return 0.6f + 0.4f * FMath::Abs(FMath::Sin(WorldSeconds * 47.f));   // as main had it (float world seconds)
	}

	/** The bolt is drawn at BoltAge (s since the strike): once, for BoltSeconds; the classic look blinks three times. */
	inline bool BoltVisible(float BoltAge, bool bClassic)
	{
		if (BoltAge < 0.f) return false;
		if (bClassic) return BoltAge < 0.35f && FMath::Fmod(BoltAge, 0.12f) < 0.08f;
		return BoltAge < BoltSeconds;
	}
}

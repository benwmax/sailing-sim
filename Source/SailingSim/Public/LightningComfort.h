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

	/**
	 * Rain takes the light (docs/lightning-comfort/rain-light.md): M_Rain is unlit, its glow the vector RainColor, which
	 * nothing set, so the streaks were the same grey in any light and glowed against a dark sky at dusk and at night.
	 * Its glow now follows the scene's ambient (the sky light's share of a clear day, SceneAmbient), held to today's grey
	 * from a storm deck's daylight up (the look it was tuned in) and dimming below it, plus a cool share of the flash.
	 * The flash share is the comfort-limited Flash itself times a fixed gain: no pulse of its own, the reduced curve when
	 * flashes are reduced, and never more than RainFlashGain of the base grey's brightest channel.
	 */
	inline const FLinearColor RainBaseColor(0.55f, 0.58f, 0.62f, 1.f);   // M_Rain's RainColor default (make_materials.py)
	inline const FLinearColor RainFlashTint(0.78f, 0.84f, 1.f, 0.f);
	/** The scene's ambient under a storm deck in daylight (kDeckSkyLight 0.25 x the darkness' 1 - 0.6 x 0.85): the rain keeps
	 *  its grey from here up and dims below it. */
	inline constexpr float RainRefAmbient = 0.12f;
	/** The dimmest the rain's own glow goes (dusk and night under cloud): a trace, so rain still reads in front of a lit
	 *  shore or a flash. 0.04 since docs/rain-dusk/ (was 0.08): the storm research thread's pick from the Mac's dusk and
	 *  night ladder (Dec 11): at 0.08 the streaks over the water stayed brighter than the sky at dusk, at 0.02 the rain
	 *  nearly vanished, at 0 it read as stopped. */
	inline constexpr float RainAmbientFloor = 0.04f;
	/** The floor before docs/rain-dusk/ (-SailingClassicRainDusk keeps it with the old light). */
	inline constexpr float RainAmbientFloorClassic = 0.08f;
	/** The flash adds at most this share of the base grey's brightest channel (a near strike makes the rain glint, it
	 *  doesn't turn the frame white). */
	inline constexpr float RainFlashGain = 0.6f;

	/** The rain's RainColor for the scene's ambient (0..1 of a clear day) and the flash's current level (0..1, limited).
	 *  Floor: the dimmest glow (RainAmbientFloor; -SailingRainFloor= for the Mac's dusk and night stills). */
	inline FLinearColor RainGlow(float SceneAmbient, float FlashLevel, float Floor = RainAmbientFloor)
	{
		const float Light = FMath::Clamp(SceneAmbient / RainRefAmbient, FMath::Clamp(Floor, 0.f, 1.f), 1.f);
		const float F = FMath::Clamp(FlashLevel, 0.f, 1.f) * RainFlashGain * RainBaseColor.B;
		return FLinearColor(RainBaseColor.R * Light + RainFlashTint.R * F, RainBaseColor.G * Light + RainFlashTint.G * F,
			RainBaseColor.B * Light + RainFlashTint.B * F, 1.f);
	}

	/**
	 * Rain at dusk (docs/rain-dusk/, Dec 11 2026). SceneAmbient's only time-of-day term is the night ramp, which starts 2
	 * degrees below the horizon: written for a clear sky, which stays bright through civil twilight. Under a storm deck
	 * the scene loses its light well before that, but the rain kept most of its day glow at hour 17.67 (sun 5 degrees
	 * down on Dec 10: the night ramp left it 0.78) while the exposure opened 3 stops for the dark scene, so every streak drew full white against black water.
	 * The rain's light is now also scaled by RainDuskLight: the sky's light at this sun (the game's own illuminance model,
	 * SceneIlluminanceLux with no direct beam: the diffuse sky and twilight, the light under a deck) over the same sky's
	 * at RainDuskRefElevationDeg, held to 1 above it. From that elevation up nothing changes (the gate's storm view is at
	 * about +13 degrees). The sky light itself is not changed. -SailingClassicRainDusk compares.
	 */
	inline constexpr float RainDuskRefElevationDeg = 10.f;

	/** The rain's share of its day light at a low sun: the sky's light now over its light at RainDuskRefElevationDeg (lux,
	 *  any units), raised to Power (1: in step with the light; for fitting to stills), 0..1. */
	inline float RainDuskLight(double SkyLux, double RefSkyLux, float Power = 1.f)
	{
		const double Ratio = FMath::Clamp(SkyLux / FMath::Max(RefSkyLux, 1e-6), 0.0, 1.0);
		return float(FMath::Pow(Ratio, double(FMath::Max(Power, 0.f))));
	}

	/** RainGlow with the dusk term: the ambient scaled by RainDuskLight, then the floor and the flash exactly as RainGlow. */
	inline FLinearColor RainGlowAtDusk(float SceneAmbient, float DuskLight, float FlashLevel, float Floor = RainAmbientFloor)
	{
		return RainGlow(SceneAmbient * FMath::Clamp(DuskLight, 0.f, 1.f), FlashLevel, Floor);
	}

	/** The bolt is drawn at BoltAge (s since the strike): once, for BoltSeconds; the classic look blinks three times. */
	inline bool BoltVisible(float BoltAge, bool bClassic)
	{
		if (BoltAge < 0.f) return false;
		if (bClassic) return BoltAge < 0.35f && FMath::Fmod(BoltAge, 0.12f) < 0.08f;
		return BoltAge < BoltSeconds;
	}
	/** Night flash (docs/lightning-comfort/night-flash.md, Dec 6): at night (Hour 22, storm, chase camera) a near strike's
	 *  first frame clipped 8.7% of the pixels, the sails and hull white; the next frame (the flash about 6% down) clipped
	 *  none, so the clip is a cliff just past the peak. The exposure can't close in time (eye adaptation moves about 1 EV
	 *  a second), so the flash light itself is scaled down with the night (ASailingEnvironment::NightAmount, from the
	 *  sun's elevation): unchanged by day, this scale at full night. The cloud glow and bolt are unchanged. The Mac's
	 *  sweep (same strike, first frame clipped): 1 8.6%, 0.75 5.1%, 0.6 2.3%, 0.5 0.7%, 0.4 0.04%; the frame's mean luma
	 *  hardly moves (140 -> 139), only the sails and hull keep their shading.
	 *  -SailingNightFlash=<scale> overrides it, for the Mac's sweep. */
	inline constexpr float NightFlashLightScale = 0.5f;

	/** The flash light's scale for the night amount (0 day .. 1 night). */
	inline float FlashLightScale(float NightAmount, float NightScale = NightFlashLightScale)
	{
		return FMath::Lerp(1.f, FMath::Clamp(NightScale, 0.f, 1.f), FMath::Clamp(NightAmount, 0.f, 1.f));
	}

}

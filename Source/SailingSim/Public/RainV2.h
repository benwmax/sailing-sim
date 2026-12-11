#pragma once

#include "CoreMinimal.h"

/**
 * Rain v2 (docs/rain-v2/, storm plan item 1, Dec 18 release): layered, lit rain that sweeps in sheets with each gust.
 * Kept apart from ASailingEnvironment so SailingSim.Visual.RainV2 can check it, as LightningComfort.h is.
 *
 * Before: two cylinders round the camera (4 m and 14 m out) drew the same 180 columns of thin streaks at one density, the
 * far one scrolling at about 29 m/s (three times a raindrop's speed) to keep up with the near one. In stills it read as a
 * few thin, even lines.
 *
 * Now:
 * - Layers. Each tier draws a set of rain cylinders (Medium 2, High 3, Ultra 4: the deep dive's tier table), each with
 *   its own streak spacing, streak length and opacity: near rain long, bright and sparse, far rain short, fine and faint,
 *   the outermost a soft mist. Every layer falls at a raindrop's real speed (FallMs), so the scroll in the material is
 *   worked out from the layer's height (Speed = FallMs x Stretch / HeightM): parallax gives the depth.
 * - Gust sheets. The wind field is sampled round the camera in eight compass sectors (SectorBearingDeg) at SheetSampleM;
 *   each sector's gust (its speed over the mean) thickens or thins the rain on that side (SheetFactor). A gust coming
 *   down the lake thickens the upwind side first, then all round as it lands, then thins as it passes. The material adds a
 *   slow band pattern travelling downwind at the wind's speed (SheetLengthM), so the thickening moves across the view.
 * - Light. RainColor is RainGlow (LightningComfort.h: the scene's ambient plus the limited flash), unchanged. A steady
 *   forward-scatter glint (SunGlint) makes rain between you and a low, visible sun go silver; it has no flash in it, so
 *   the comfort limits hold as they are.
 * - No smear. A streak is drawn at least MinStreakPx pixels wide (the material widens it from the screen-space
 *   derivative, keeping its ink), so thin far streaks don't flicker and smear under TAA.
 *
 * - Drop box (High and Ultra). A box of real drops round the camera (DropBoxM across): one instanced quad per drop, placed
 *   by M_RainDrops from its three seeds and the sim clock (DropShift: the fall and drift so far, wrapped by the CPU so
 *   the material's numbers stay small), stretched along its motion, never under MinStreakPx wide. No CPU work per drop.
 *
 * Every motion is on the sim clock (the sheets' bands, the drops), so -SailingWeatherTime gives the same frame each run and
 * photo mode's held world holds them; only the cylinders' streak scroll keeps M_Rain's own material time, as before.
 *
 * -SailingClassicRain keeps the two old cylinders and M_Rain's old look (the material's defaults are the old formula).
 * -SailingRainLayers=<n> draws n layers (measuring the cost per layer), -SailingNoRainGust the sheets off,
 * -SailingNoRainDrops the drop box off, -SailingRainDrops=<n> n drops whatever the tier (measuring).
 */
namespace SailingRain
{
	/** A raindrop's fall (m/s): a heavy shower's 2-3 mm drops fall at about 7-8 m/s (Gunn and Kinzer 1949). */
	inline constexpr float NearFallMs = 7.5f;
	/** Fine far drops: the far layers' rain reads as finer, slower drizzle. */
	inline constexpr float FarFallMs = 6.0f;
	/** The fewest pixels a streak is drawn across (the deep dive: "at least about a pixel and a half wide"). */
	inline constexpr float MinStreakPx = 1.5f;
	/**
	 * Streaks add light (make_materials.py RAIN_EMIT_CODE, the storm thread's Dec 6 read of the failed eye check): each drop is
	 * a small wide-angle lens that shows the bright sky, so a streak reads as a light line on anything darker (hull, shore,
	 * dark water, cloud base) and fades into bright sky. The old wiring (emissive = colour x streak, opacity = streak) went
	 * through the translucent blend's second multiply by the opacity and drew a slightly darker line. Now a streak adds
	 * RainColor x StreakLift x its coverage and dims what is behind it by StreakVeil x its coverage. Starting values for the
	 * Mac's eye check (-SailingRainLift=, -SailingRainVeil= sweep them; -SailingRainOldBlend is the old wiring on v2).
	 */
	inline constexpr float StreakLift = 2.f;
	inline constexpr float StreakVeil = 0.3f;

	/** One rain cylinder. */
	struct FLayer
	{
		float RadiusM = 4.f;
		float HeightM = 16.f;
		float LiftM = 2.f;        // the cylinder's centre above the camera
		float Columns = 180.f;    // streak columns round the cylinder
		float Stretch = 3.f;      // streak cycles along its height
		float FallMs = NearFallMs;
		float StreakM = 0.48f;    // a streak's length (m): the drop's motion blur
		float Fill = 0.65f;       // share of columns that carry a streak at the mean wind
		float Opacity = 0.35f;    // the layer's ink at full rain (M_Rain's Rain = rain x Opacity)
		float Jitter = 0.6f;      // streaks wander across their column (0: centred, as before)

		/** The material's scroll (cycles per second) for the layer's real fall speed. */
		float Speed() const { return FallMs * Stretch / FMath::Max(HeightM, 1.f); }
		/** The streak's tail as a share of one cycle (M_Rain's Tail). */
		float Tail() const { return FMath::Clamp(StreakM * Stretch / FMath::Max(HeightM, 1.f), 0.02f, 0.5f); }
		/** Column spacing on the cylinder (m). */
		float SpacingM() const { return 2.f * UE_PI * RadiusM / FMath::Max(Columns, 1.f); }
	};

	/** The four layers, near to far; a tier draws the first LayerCount of them. */
	inline FLayer LayerAt(int32 Index, bool bBoldNear = false)
	{
		FLayer L;
		switch (Index)
		{
		case 0: // the near rain: long, thin, faint lines past your face, sparse
			L.RadiusM = 4.f; L.HeightM = 16.f; L.LiftM = 2.f; L.Columns = 150.f; L.Stretch = 3.f; L.FallMs = NearFallMs;
			L.StreakM = 0.9f; L.Fill = 0.5f; L.Opacity = 0.32f; L.Jitter = 0.6f;
			// Softened after the first eye check (Dec 6; storm research thread from real footage: the drops nearest the lens
			// are the faintest, half-seen grey lines; thick white near streaks are game rain's tell): two thirds as wide
			// (1.5x the columns, two thirds the fill, so as many streaks) and two thirds of the light, length unchanged.
			// -SailingRainBoldNear keeps the first look.
			if (!bBoldNear)
			{
				L.Columns = 225.f; L.Fill = 0.5f / 1.5f; L.Opacity = 0.32f * 2.f / 3.f;
			}
			break;
		case 1: // the body of the shower
			L.RadiusM = 12.f; L.HeightM = 36.f; L.LiftM = 6.f; L.Columns = 420.f; L.Stretch = 6.f; L.FallMs = NearFallMs;
			L.StreakM = 0.7f; L.Fill = 0.6f; L.Opacity = 0.26f; L.Jitter = 0.7f;
			break;
		case 2: // the far rain: short, fine, faint
			L.RadiusM = 30.f; L.HeightM = 60.f; L.LiftM = 10.f; L.Columns = 900.f; L.Stretch = 8.f; L.FallMs = FarFallMs;
			L.StreakM = 0.6f; L.Fill = 0.7f; L.Opacity = 0.2f; L.Jitter = 0.8f;
			break;
		default: // the mist at 60 m: streaks so fine and short they read as grey air, thickening in the gusts
			L.RadiusM = 60.f; L.HeightM = 90.f; L.LiftM = 15.f; L.Columns = 1400.f; L.Stretch = 10.f; L.FallMs = FarFallMs;
			L.StreakM = 0.5f; L.Fill = 0.85f; L.Opacity = 0.14f; L.Jitter = 0.9f;
			break;
		}
		return L;
	}

	inline constexpr int32 MaxLayers = 4;

	/**
	 * The lean the layers are sized for (deg from upright): a drop falling at 7 m/s through 35 kn leans about 69 deg, 45 kn 73.
	 * A leaned cylinder centred on the camera meets a level sight line along the wind at R x tan(lean) along its axis: past
	 * its half height (less EdgeFade's faded ends) the line leaves through the end and sees no rain (the storm research
	 * thread's read, Dec 6). So v2 draws each layer tall enough for this lean (DrawnLayer); its streaks keep their size and
	 * fall speed in metres, so only the cylinder and its streak count along the height change, and seen level the frame's
	 * cover is unchanged.
	 */
	inline constexpr float SizedLeanDeg = 72.f;
	/** M_Rain's EdgeFade fades 12% at each end (RAIN_CODE): the share of the height that draws at full strength. */
	inline constexpr float EdgeFadeKeep = 0.76f;

	/** The height a layer needs (m) for a level sight line at SizedLeanDeg to meet its wall before its faded end. */
	inline float SizedHeightM(const FLayer& L)
	{
		const float Reach = L.RadiusM * FMath::Tan(FMath::DegreesToRadians(SizedLeanDeg)) + FMath::Abs(L.LiftM);
		return FMath::Max(L.HeightM, 2.f * Reach / EdgeFadeKeep);
	}

	/** The layer as v2 draws it: sized for the lean, with as many streak cycles per metre (Stretch) as designed, so the
		material's scroll (Speed) and streak length (Tail) are unchanged. */
	inline FLayer DrawnLayer(const FLayer& L)
	{
		FLayer D = L;
		D.HeightM = SizedHeightM(L);
		D.Stretch = L.Stretch * D.HeightM / FMath::Max(L.HeightM, 1.f);
		return D;
	}

	/** Layers per quality tier (0 Low, 1 Medium, 2 High, 3 Ultra): Low and Medium 2, High 3, Ultra 4. Measured on the
		Mac's storm view (Dec 6): High's third layer costs nothing over two (20.66 vs 20.77 ms), and on Medium one layer
		costs the same as two. -SailingRainLayers=<n> runs any other count. */
	inline int32 LayerCount(int32 QualityTier)
	{
		return QualityTier >= 3 ? 4 : QualityTier == 2 ? 3 : 2;
	}

	/** -SailingRainLayers=<n> (0: none given) over the tier's count, held to 1..MaxLayers. */
	inline int32 LayerCountFor(int32 QualityTier, int32 Override)
	{
		return Override > 0 ? FMath::Clamp(Override, 1, MaxLayers) : LayerCount(QualityTier);
	}

	/** The old pair (-SailingClassicRain): 4 m and 14 m, 180 columns, the material's defaults for everything else. */
	inline FLayer ClassicLayer(int32 Index)
	{
		FLayer L;
		L.RadiusM = Index == 0 ? 4.f : 14.f;
		L.HeightM = Index == 0 ? 16.f : 40.f;
		L.LiftM = Index == 0 ? 2.f : 6.f;
		return L;
	}

	/** Gust sheets: the wind is sampled this far out in each of SectorCount compass sectors. */
	inline constexpr int32 SectorCount = 8;
	inline constexpr float SheetSampleM = 40.f;
	/** How hard a gust thickens the rain: density x (1 + SheetGain (speed / mean - 1)), held to [SheetMin, SheetMax].
		Dec 8 (storm research thread): +-45% by sector was under what the eye picks out in falling rain; real gust sheets
		change the density several times over. Gain 3 makes a 20% gust against a 15% lull about 3 to 1 (was 1.6). */
	inline constexpr float SheetGain = 3.f;
	inline constexpr float SheetMin = 0.35f;
	inline constexpr float SheetMax = 2.2f;
	/** The travelling band pattern's wavelength along the wind (m) and its depth (0: none): 0.5 is 3 to 1 between the
		thickest and thinnest bands (was 0.35, about 2 to 1). -SailingDebugRainSheets draws the bands alone, deep. */
	inline constexpr float SheetLengthM = 55.f;
	inline constexpr float SheetBandDepth = 0.5f;
	inline constexpr float SheetDebugDepth = 0.95f;

	/** The bands' two wavelengths (55 m and 2.7 x it, 148.5 m) repeat together every 1485 m (27 x 55): the phase the material
	 *  reads is wrapped to that, so it stays a small number however long the session. */
	inline constexpr double SheetRepeatM = 1485.0;

	/** The bands' phase (m along the wind they have travelled) at SimSeconds for a wind of WindMs, wrapped to SheetRepeatM. */
	inline double SheetPhase(double SimSeconds, double WindMs)
	{
		const double P = FMath::Fmod(SimSeconds * WindMs, SheetRepeatM);
		return P < 0.0 ? P + SheetRepeatM : P;
	}

	/** Compass bearing of sector K's centre (deg, 0 = map north +X, 90 = east +Y): the material's atan2(east, north). */
	inline float SectorBearingDeg(int32 K) { return 360.f * float(K) / float(SectorCount); }

	/** The density multiplier for a gust ratio (speed at the place / the mean wind). 1 at the mean. */
	inline float SheetFactor(float GustRatio)
	{
		return FMath::Clamp(1.f + SheetGain * (GustRatio - 1.f), SheetMin, SheetMax);
	}

	/**
	 * The eight sector factors, from a sampler giving the wind speed (m/s) at a point (map metres, +X north, +Y east), round
	 * the camera at (CamX, CamY), against the mean wind MeanMs. A light mean (under 1 m/s) has no sheets.
	 */
	template <typename SpeedAtFn>
	void SectorFactors(double CamX, double CamY, float MeanMs, SpeedAtFn&& SpeedAt, float Out[SectorCount])
	{
		for (int32 K = 0; K < SectorCount; ++K)
		{
			if (MeanMs < 1.f) { Out[K] = 1.f; continue; }
			const double B = double(SectorBearingDeg(K)) * UE_DOUBLE_PI / 180.0;
			const double X = CamX + SheetSampleM * FMath::Cos(B), Y = CamY + SheetSampleM * FMath::Sin(B);
			Out[K] = SheetFactor(float(SpeedAt(X, Y)) / MeanMs);
		}
	}

	/** The material's reading of the sectors at a bearing (deg): linear between the two nearest centres, wrapping. */
	inline float SectorAt(const float Factors[SectorCount], float BearingDeg)
	{
		const float S = FMath::Fmod(FMath::Fmod(BearingDeg, 360.f) + 360.f, 360.f) / (360.f / SectorCount);
		const int32 K0 = FMath::FloorToInt(S) % SectorCount;
		const int32 K1 = (K0 + 1) % SectorCount;
		const float A = S - FMath::FloorToFloat(S);
		return FMath::Lerp(Factors[K0], Factors[K1], A);
	}

	/** Forward-scatter glint: the most it adds (times SunGlintTint) looking straight at a clear sun, its tightness, and
	 *  the sun height (deg) over which it fades in. */
	inline constexpr float SunGlintGain = 0.7f;
	inline constexpr float SunGlintPower = 8.f;
	inline constexpr float SunGlintFadeDeg = 4.f;
	inline const FLinearColor SunGlintTint(1.f, 0.95f, 0.86f, 0.f);

	/** The glint's strength (0..SunGlintGain) for the sun's visibility through the clouds (0..1) and its height (deg). */
	inline float SunGlint(float SunVisibility, float SunElevationDeg)
	{
		return SunGlintGain * FMath::Clamp(SunVisibility, 0.f, 1.f) * FMath::Clamp(SunElevationDeg / SunGlintFadeDeg, 0.f, 1.f);
	}

	/** The drop box (Ultra 6,000 drops; none below): a cube DropBoxM across centred on the camera. Look pass (Dec 8, the
		storm research thread from real footage): a drop by the lens is a thin, bright, long line (it bends the sky's light
		to the eye), seen against dark things and hardly against bright sky; the few closest carry the effect. So the box is
		8 m (was 12: the count sits within 1-4 m), each drop is drawn DropNearPx wide inside 2 m down to the DropFarPx floor
		by 4 m at full ink (was: its real 3 mm with the ink lowered to match, which left it unseen), gone by 6 m. On High
		1,000 and 2,000 of the old drops cost about 0.04 ms (Mac, Dec 6, fixed build), but they were unseen. With this look
		(Mac, Dec 8, #917) they read as rain close to the boat in a panning clip, 1,000 more natural than 2,000, and cost
		nothing measurable on the storm view (High 20.57 vs 20.47 ms main): High draws HighDrops by default (the storm
		research thread's bar: seen in motion, cost measured visible). Medium draws the same 1,000 (storm view, main vs
		head x3: 16.19 vs 16.24 ms, noise; Mac Dec 8). Ultra draws 2,000: in the panning clip 1,000 and 2,000 read as heavy
		wind-driven rain, 6,000 as a wall of parallel white streaks that hides the boat (MaxDrops stays the switch's cap). */
	inline constexpr float DropBoxM = 8.f;
	inline constexpr int32 MaxDrops = 6000;
	inline constexpr int32 UltraDrops = 2000;
	inline constexpr int32 HighDrops = 1000;
	inline constexpr int32 MediumDrops = 1000;
	inline int32 DropCount(int32 QualityTier)
	{
		return QualityTier >= 3 ? UltraDrops : QualityTier == 2 ? HighDrops : QualityTier == 1 ? MediumDrops : 0;
	}
	/** -SailingRainDrops=<n> (negative: none given) over the tier's count, held to 0..MaxDrops. */
	inline int32 DropCountFor(int32 QualityTier, int32 Override)
	{
		return Override >= 0 ? FMath::Min(Override, MaxDrops) : DropCount(QualityTier);
	}
	/** A drop's drawn length (cm): its motion over a 60 Hz frame (7.5 m/s: 12.5 cm) plus the drop. */
	inline constexpr float DropLengthCm = 18.f;
	/** A drop's real width (cm); one pixel's angle at 1440 lines over a 90 deg field (rad); pixels across near and far. */
	inline constexpr float DropWidthCm = 0.3f;
	inline constexpr float DropPixelAngle = 0.0014f;
	inline constexpr float DropNearPx = 2.5f;
	inline constexpr float DropFarPx = 1.5f;
	/** The drop box's ink at full rain (M_RainDrops' Rain = rain x DropOpacity). */
	inline constexpr float DropOpacity = 0.5f;

	/** Pixels across a drop at DistanceCm (RAIN_DROPS_WPO): DropNearPx inside 2 m, DropFarPx from 4 m. */
	inline float DropPixelsAt(float DistanceCm)
	{
		const float T = FMath::SmoothStep(200.f, 400.f, DistanceCm);
		return FMath::Lerp(DropNearPx, DropFarPx, T);
	}
	/** A drop's drawn width (cm) at DistanceCm from the camera. */
	inline float DropDrawnWidthCm(float DistanceCm) { return FMath::Max(DropWidthCm, DistanceCm * DropPixelAngle * DropPixelsAt(DistanceCm)); }
	/** A drop's ink at DistanceCm (RAIN_DROPS_CODE): none at the lens, full from 0.8 m, gone by 6 m. */
	inline float DropInkAt(float DistanceCm)
	{
		return FMath::SmoothStep(30.f, 80.f, DistanceCm) * (1.f - FMath::SmoothStep(400.f, 600.f, DistanceCm));
	}

	/** The drops' shift (cm) at SimSeconds for their velocity (m/s, map frame), each axis wrapped into [0, box): the
	 *  material adds it to each drop's seed position, and its own wrap round the camera hides the jump. */
	inline void DropShift(double SimSeconds, double VX, double VY, double VZ, double Out[3])
	{
		const double Box = double(DropBoxM) * 100.0;
		const double V[3] = { VX, VY, VZ };
		for (int32 K = 0; K < 3; ++K)
		{
			const double P = FMath::Fmod(SimSeconds * V[K] * 100.0, Box);
			Out[K] = P < 0.0 ? P + Box : P;
		}
	}

	/** The material's placement of a drop (cm, relative to the camera) from its seeds (0..1), the shift and the camera (cm):
	 *  the copy of the drop's lattice point nearest the camera, inside the box. Mirrors RAIN_DROPS_WPO. */
	inline void DropRelative(const float Seed[3], const double Shift[3], const double Cam[3], double Out[3])
	{
		const double Box = double(DropBoxM) * 100.0;
		for (int32 K = 0; K < 3; ++K)
		{
			const double X = (double(Seed[K]) * Box + Shift[K] - Cam[K]) / Box + 0.5;
			Out[K] = (X - FMath::FloorToDouble(X) - 0.5) * Box;
		}
	}

	/** What the glint adds looking at a pixel CosToSun (cos of its angle from the sun) away, as the material does. */
	inline float GlintAt(float Strength, float CosToSun)
	{
		return Strength * FMath::Pow(FMath::Clamp(CosToSun, 0.f, 1.f), SunGlintPower);
	}
}

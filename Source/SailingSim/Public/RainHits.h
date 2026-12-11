#pragma once

#include "CoreMinimal.h"

/**
 * Rain hits on the water (docs/rain-hits/, Bean Dec 8 2026: "visible raindrop hits on the water surface, especially when
 * the weather is rainy but not stormy"). The numbers M_WaterV4's RAIN_HITS_CODE draws from, kept apart from AWaterSurface
 * so SailingSim.Visual.RainHits can hold them; Tools/rain/check_rain_hits.py holds the shader's text to the same numbers.
 *
 * Before: one size of ring in 40 cm cells out to 80 m, lit by the rain's 0-1 amount (about 3 rings per square metre per
 * second in a sprinkle, 14 in the Rain preset: real rain lands hundreds to thousands of drops there), flattened by the
 * glassy calm's smoothing (so a mirror, where rings show best, showed them least), the same in a calm and a gale, and a flat
 * grey tint by the amount far off.
 *
 * Now, counted from the rain's rate with Marshall and Palmer's drop sizes (HitsPerM2S):
 * - Rings: every drop over about 2 mm (RingDropMm) leaves a ring of capillary waves spreading for about a second. Two or
 *   three sizes of cell (RingCellM), a ring in a new place each life, as many cells lit as the rate asks (RingCellChance).
 *   They fade with the local wind (Quiet: full on a calm, half at 7 kn, a fifth at 14) and go on after the calm's smoothing.
 * - Stipple: every drop over about 1 mm (StippleDropMm) throws up a speck for 70 ms and leaves a pock, in 6 cm cells
 *   (StippleCellChance). The fizz of steady rain; it shows in a breeze too.
 * - Far: past where a pixel resolves a speck, a pale veil by the count (FarVeil); unresolved rings become roughness.
 *
 * Tiers (TierFor): Medium two ring sizes to 12 m and one stipple layer to 30 m; High three to 15 m and two to 40 m; Ultra
 * three to 20 m and two to 60 m. Low keeps M_Water. Nothing runs in dry weather (the shader branches on Rain).
 *
 * -SailingClassicRainHits keeps the old rings (the material's defaults: RainHits.x 0), -SailingRainHits=<gain> scales the
 * new ones (1: true to life), -SailingDebugRainHits draws them without the wind and footprint fades and logs the counts.
 */
namespace SailingRainHits
{
	/** The smallest drop that leaves a ring worth drawing (mm), and that throws up a visible speck. */
	inline constexpr double RingDropMm = 2.0;
	inline constexpr double StippleDropMm = 1.0;
	/** A stipple cell (m) and a speck's life (s): RAIN_HITS_CODE's 0.06 and 0.07. */
	inline constexpr double StippleCellM = 0.06;
	inline constexpr double StippleLifeS = 0.07;
	/** The wind (kn) at which the rings are at half strength. */
	inline constexpr double QuietHalfKn = 7.0;

	/** The rain's rate (mm/h) from its 0-1 amount (FStormRain::Amount is sqrt(rate / 50)). */
	inline double MmPerHour(double RainAmount)
	{
		return 50.0 * FMath::Square(FMath::Clamp(RainAmount, 0.0, 1.0));
	}

	/**
	 * Drops wider than MinDropMm landing on a square metre each second at a rain rate (mm/h): Marshall and Palmer (1948),
	 * N(D) = 8000 exp(-L D) per m3 per mm with L = 4.1 R^-0.21 per mm, falling at Atlas's fit to Gunn and Kinzer,
	 * v = 9.65 - 10.3 exp(-0.6 D) m/s; the integral from MinDropMm up in closed form. 1 mm/h: 153 over 1 mm, 4 over 2 mm;
	 * 5 mm/h: 728 and 56; 18 mm/h: 1,989 and 295; 50 mm/h: 3,953 and 882.
	 */
	inline double HitsPerM2S(double MmH, double MinDropMm)
	{
		if (MmH <= 0.0) return 0.0;
		const double L = 4.1 * FMath::Pow(MmH, -0.21);
		return FMath::Max(8000.0 * (9.65 * FMath::Exp(-L * MinDropMm) / L - 10.3 * FMath::Exp(-(L + 0.6) * MinDropMm) / (L + 0.6)), 0.0);
	}

	/** The rings' strength against a calm's by the local wind (kn): chop hides them. */
	inline double Quiet(double WindKn)
	{
		return 1.0 / (1.0 + FMath::Square(WindKn / QuietHalfKn));
	}

	/** A tier's plan: M_WaterV4's RainHitsP. */
	struct FTier
	{
		int32 RingSizes = 2;
		float RingReachM = 12.f;
		int32 StippleLayers = 1;
		float StippleReachM = 30.f;
	};

	/** Quality tier 0 Low (M_Water: never read), 1 Medium, 2 High, 3 Ultra. */
	inline FTier TierFor(int32 QualityTier)
	{
		FTier T;
		if (QualityTier >= 3) { T.RingSizes = 3; T.RingReachM = 20.f; T.StippleLayers = 2; T.StippleReachM = 60.f; }
		else if (QualityTier == 2) { T.RingSizes = 3; T.RingReachM = 15.f; T.StippleLayers = 2; T.StippleReachM = 40.f; }
		return T;
	}

	/** Ring size I of Sizes: the shader's rk. */
	inline double RingK(int32 Sizes, int32 I) { return double(I) / FMath::Max(double(Sizes) - 1.0, 1.0); }
	/** Its cell (m), a ring's life in it (s), and its share of the ring drops. */
	inline double RingCellM(int32 Sizes, int32 I) { const double K = RingK(Sizes, I); return K < 0.25 ? 0.35 : K < 0.75 ? 0.6 : 1.0; }
	inline double RingLifeS(int32 Sizes, int32 I) { const double K = RingK(Sizes, I); return K < 0.25 ? 0.8 : K < 0.75 ? 1.1 : 1.4; }
	inline double RingShare(int32 Sizes, int32 I)
	{
		const double K = RingK(Sizes, I);
		return Sizes < 3 ? (K < 0.5 ? 0.6 : 0.4) : (K < 0.25 ? 0.5 : K < 0.75 ? 0.3 : 0.2);
	}
	/** The chance a cell of size I carries a ring through one life, at RingHits ring drops per m2 per s. */
	inline double RingCellChance(double RingHits, int32 Sizes, int32 I)
	{
		return FMath::Clamp(RingShare(Sizes, I) * RingHits * FMath::Square(RingCellM(Sizes, I)) * RingLifeS(Sizes, I), 0.0, 1.0);
	}
	/** Rings drawn per m2 per s over the sizes: the real count until the cells fill (a ring a cell a life at most). */
	inline double RingsDrawnPerM2S(double RingHits, int32 Sizes)
	{
		double Sum = 0.0;
		for (int32 I = 0; I < Sizes; ++I) Sum += RingCellChance(RingHits, Sizes, I) / (FMath::Square(RingCellM(Sizes, I)) * RingLifeS(Sizes, I));
		return Sum;
	}
	/** The chance a stipple cell of one layer carries a speck through one life. */
	inline double StippleCellChance(double StippleHits, int32 Layers)
	{
		return FMath::Clamp(StippleHits * StippleCellM * StippleCellM * StippleLifeS / FMath::Max(double(Layers), 1.0), 0.0, 1.0);
	}
	/** Specks drawn per m2 per s over the layers. */
	inline double SpecksDrawnPerM2S(double StippleHits, int32 Layers)
	{
		return Layers * StippleCellChance(StippleHits, Layers) / (StippleCellM * StippleCellM * StippleLifeS);
	}
	/** The far veil: the share of the surface the specks whiten where no pixel resolves them. */
	inline double FarVeil(double StippleHits)
	{
		return FMath::Min(StippleHits * 4.0e-5, 0.12);
	}

	/** M_WaterV4's RainHits: gain (0: the old rings), ring hits and stipple hits per m2 per s, debug. */
	inline FLinearColor Params(double RainAmount, bool bClassic, float Gain, bool bDebug)
	{
		const double MmH = MmPerHour(RainAmount);
		return FLinearColor(bClassic ? 0.f : FMath::Max(Gain, 0.f), float(HitsPerM2S(MmH, RingDropMm)), float(HitsPerM2S(MmH, StippleDropMm)), bDebug ? 1.f : 0.f);
	}
	inline FLinearColor TierParams(int32 QualityTier)
	{
		const FTier T = TierFor(QualityTier);
		return FLinearColor(float(T.RingSizes), T.RingReachM, float(T.StippleLayers), T.StippleReachM);
	}
}

#pragma once

#include "CoreMinimal.h"
#include "SailingSettings.h"
#include "SailingMath.h"
#include "Weather.h"
#include "CloudSky.h"

/**
 * docs/sky-churn/: a storm sky that moves (storm plan rank 2, "living sky").
 *
 * Churn: the storm cloud's own texture rises slowly up the shelf's face and over it, and the underside's lumps drift with
 * the outflow under it, inside the march M_CloudLayers already runs (CLOUD_CODE's //@STORM_CHURN@ blocks). Both are rigid
 * shifts of the noise, never a warp, so nothing stretches however long a session runs, and both are capped hard: the
 * noise is filtered at the march's footprint (110 m or more), and a shift of a few millimetres a frame against that is
 * nothing the cloud renderer's frame-to-frame reuse can turn into grain. The churn stops before the sky cache takes over
 * (kChurnFarM, under kSkyCacheSplitM's 4.5 km): the far panorama is marched a strip at a time over four seconds and has no
 * time term, so a moving far sky would disagree strip to strip.
 *
 * Scud: ragged low cloud racing under the deck (fractus), drawn as lit see-through cards (M_Scud) that face the camera,
 * Medium 12, High 24, Ultra 40. Each card belongs to a cell of a grid that drifts with the low wind, so a card keeps its
 * size and seed while it crosses the sky, and cards come and go only at the edge of the ring, faded out.
 *
 * Plain logic (no UObjects) so SailingSim.Visual.SkyChurn and SailingSim.Visual.ScudCards can hold it.
 */
namespace SailingStormSky
{
	// ---- churn (keep kChurnNearM, kChurnFarM in step with CHURN in scripts/make_materials.py)
	/** The hardest the churn may move the storm cloud's texture (m/s), whatever the storm or a launch argument asks.
	 *  Real shelf clouds roll at a few metres a second where you can see it; 8 is the top of that. */
	inline constexpr double kChurnMaxSpeedMs = 8.0;
	/** The underside's drift cap (m/s): the outflow under the shelf, slowed to what reads as boiling, not racing. */
	inline constexpr double kUnderMaxSpeedMs = 12.0;
	/** Full churn within this distance of the camera (m), none past kChurnFarM (where the sky cache's panorama begins). */
	inline constexpr double kChurnNearM = 2500.0;
	inline constexpr double kChurnFarM = 4500.0;
	/** The smallest noise footprint the cloud march samples (m): CLOUD_CODE's FootFloor default (Ultra may set its own,
	 *  never under 50 m: docs/near-cloud-grain). */
	inline constexpr double kFootFloorM = 110.0;

	/** The share of the finest noise footprint the churn moves the texture in one frame at MinFps. The hard cap keeps this
	 *  far under 1% (0.24% at 30 fps): grain needs a shift comparable to the footprint between frames. */
	inline double ShiftPerFrameShare(double SpeedMs, double MinFps, double FootM = kFootFloorM)
	{
		return FMath::Min(FMath::Abs(SpeedMs), kChurnMaxSpeedMs) / FMath::Max(MinFps, 1.0) / FMath::Max(FootM, 1.0);
	}

	/** How much churn the storm cloud gets (0..1): a thunderstorm's outflow is under its shelf and core; a squall line (the
	 *  gale's) has no storm layer for it to move. */
	inline double ChurnAmount(const Sailing::FWeatherState& W)
	{
		if (!W.Front.bActive || W.bSquall) return 0.0;
		return FMath::Clamp(W.Sky[Sailing::ECloudLayer::Storm].Coverage * 1.5, 0.0, 1.0);
	}

	/** The rise's speed (m/s) for a storm whose outflow blows OutflowMs: a quarter of it, between 2 and the cap. */
	inline double RiseSpeedFor(double OutflowMs) { return FMath::Clamp(0.25 * OutflowMs, 2.0, kChurnMaxSpeedMs); }

	/** The churn's clock: how far the texture has risen (m) and the underside drifted (m, map frame). Only ever steps
	 *  forward by a capped speed times a capped step, so a hitch or a held world can't jump it. */
	struct FChurnClock
	{
		double Rise = 0.0;
		double UnderX = 0.0, UnderY = 0.0;

		void Advance(double Dt, double RiseMs, double UnderVX, double UnderVY)
		{
			const double Step = FMath::Clamp(Dt, 0.0, 0.25);
			Rise += Step * FMath::Clamp(RiseMs, 0.0, kChurnMaxSpeedMs);
			const double V = FMath::Sqrt(UnderVX * UnderVX + UnderVY * UnderVY);
			const double K = V > kUnderMaxSpeedMs ? kUnderMaxSpeedMs / V : 1.0;
			UnderX += Step * UnderVX * K;
			UnderY += Step * UnderVY * K;
			// Held in float on the GPU. The underside's drift wraps every 400 km, 200 of its billow field's 2 km tiles, so the
			// wrap lands on the same texture. The rise runs on a slanted axis that no wrap would land on whole tiles, so it
			// isn't wrapped: a float is still within 0.25 m of it after 3,000 km (100 hours at the cap), against 110 m texels.
			constexpr double Wrap = 400000.0;
			UnderX = FMath::Fmod(UnderX, Wrap);
			UnderY = FMath::Fmod(UnderY, Wrap);
		}
	};

	// ---- scud
	/** Cards per tier (the plan's tier table): none on Low. */
	inline int32 ScudCardsFor(ESailingQuality Q)
	{
		switch (Q)
		{
		case ESailingQuality::Low: return 0;
		case ESailingQuality::Medium: return 8;   // Medium has 0.8 ms spare in the lake storm (docs/storm-budget/)
		case ESailingQuality::High: return 24;
		default: return 40;
		}
	}
	/** The ring the cards live in (m from the camera); they fade out over its outer quarter. */
	inline constexpr double kScudRingM = 6000.0;
	/** The fastest a card may cross the sky (m/s). Cards have no march, so this is about looks: past 25 m/s at 300 m up
	 *  they streak by faster than real scud does under a storm. */
	inline constexpr double kScudMaxSpeedMs = 25.0;
	/** The wind at the scud's height over the 10 m wind: about 1.3 (a log profile over water from 10 to 300 m). */
	inline constexpr double kScudWindFactor = 1.3;

	/** A grid cell size that puts about N cells inside the ring (so the nearest N cover it without a cut showing). */
	inline double ScudCellM(int32 Cards) { return Cards > 0 ? kScudRingM * FMath::Sqrt(UE_DOUBLE_PI / double(Cards)) : 1e9; }

	/** How much scud a gale or a squall line puts everywhere under its deck (0..1): from 22 kn under a dark deck, full at 32. */
	inline double GaleScud(const Sailing::FWeatherState& W)
	{
		const double Wind = FMath::SmoothStep(22.0, 32.0, W.Wind.SpeedKnots);
		return FMath::Clamp(Wind * FMath::SmoothStep(0.3, 0.7, W.CloudDarkness), 0.0, 1.0);
	}

	/** A thunderstorm's scud at a point D metres ahead of its outflow (FGustFront::DistanceAhead): none ahead of the shelf's
	 *  lip, full from 300 m behind it, through the rain core, thinning out 15 km behind (the storm's back). */
	inline double StormScudAt(double DistanceAheadM)
	{
		return (1.0 - FMath::SmoothStep(-300.0, Sailing::FStormShape::ShelfLeadM, DistanceAheadM))
			* FMath::SmoothStep(-Sailing::FStormShape::CoreBehindM - 15000.0, -Sailing::FStormShape::CoreBehindM - 9000.0, DistanceAheadM);
	}

	/** The height of the scud (m above the water) under a deck whose base is BaseM: half to four fifths of the way up. */
	inline double ScudHeightM(double BaseM, double Seed) { return FMath::Max(BaseM, 200.0) * FMath::Lerp(0.5, 0.8, Seed); }

	struct FScudCard
	{
		double X = 0.0, Y = 0.0, Z = 0.0;   // centre, map frame (m)
		double Width = 0.0, Height = 0.0;   // m
		double Seed = 0.0;                  // 0..1, fixed for the card's cell
		double Amount = 0.0;                // 0..1, its opacity's scale (the weather there and the ring's edge fade)
		int64 CellI = 0, CellJ = 0;
	};

	/**
	 * The cards round the camera (CamX, CamY, map m) for this frame. The grid lies in a frame that has drifted (OffsetX,
	 * OffsetY) m with the low wind, so a cell's card moves with the wind; AmountAt(X, Y) is the weather's scud at a point
	 * (0..1); BaseM the deck's base. Up to Cards cards, nearest first (the caller draws them farthest first: an ISM's
	 * translucent instances blend in index order); cards with no amount are left out.
	 */
	inline void PlanScud(double CamX, double CamY, double OffsetX, double OffsetY, int32 Cards, double BaseM,
		TFunctionRef<double(double, double)> AmountAt, TArray<FScudCard>& Out)
	{
		Out.Reset();
		if (Cards <= 0) return;
		const double Cell = ScudCellM(Cards);
		const double Fx = CamX - OffsetX, Fy = CamY - OffsetY;   // the camera in the drifting frame
		const int64 I0 = int64(FMath::FloorToDouble(Fx / Cell)), J0 = int64(FMath::FloorToDouble(Fy / Cell));
		const int32 R = int32(FMath::CeilToDouble(kScudRingM / Cell)) + 1;
		TArray<TPair<double, FScudCard>> Near;
		for (int32 DI = -R; DI <= R; ++DI)
		{
			for (int32 DJ = -R; DJ <= R; ++DJ)
			{
				const int64 I = I0 + DI, J = J0 + DJ;
				// The cell's hash, salted once per use so the seed, the jitter and the size are independent of each other.
				const uint32 H = HashCombine(GetTypeHash(I * 92821), GetTypeHash(J * 68917 + 7));
				auto U = [H](uint32 Salt, uint32 N) { return double(HashCombine(H, Salt) % N) / double(N); };
				FScudCard C;
				C.CellI = I; C.CellJ = J;
				C.Seed = U(1u, 1000u);
				const double Jx = U(2u, 1000u) - 0.5, Jy = U(3u, 1000u) - 0.5;
				C.X = (double(I) + 0.5 + 0.8 * Jx) * Cell + OffsetX;
				C.Y = (double(J) + 0.5 + 0.8 * Jy) * Cell + OffsetY;
				const double D = FMath::Sqrt(FMath::Square(C.X - CamX) + FMath::Square(C.Y - CamY));
				if (D > kScudRingM) continue;
				C.Z = ScudHeightM(BaseM, C.Seed);
				// Ragged, wider than tall: 350-900 m by 120-300 m (from the seed's other digits).
				C.Width = FMath::Lerp(350.0, 900.0, U(4u, 997u));
				C.Height = FMath::Lerp(120.0, 300.0, U(5u, 991u));
				C.Amount = FMath::Clamp(AmountAt(C.X, C.Y), 0.0, 1.0) * (1.0 - FMath::SmoothStep(0.75 * kScudRingM, kScudRingM, D));
				if (C.Amount < 0.01) continue;
				Near.Add({ D, C });
			}
		}
		Near.Sort([](const TPair<double, FScudCard>& A, const TPair<double, FScudCard>& B) { return A.Key < B.Key; });
		for (int32 K = 0; K < FMath::Min(Cards, Near.Num()); ++K) Out.Add(Near[K].Value);
	}

	/** The scud's velocity (m/s, map frame): the 10 m wind scaled to its height, capped. FromDegrees is where it blows from. */
	inline FVector2D ScudVelocity(double SpeedKnots, double FromDegrees)
	{
		const double From = FMath::DegreesToRadians(FromDegrees);
		const double V = FMath::Min(SpeedKnots * Sailing::kKnot * kScudWindFactor, kScudMaxSpeedMs);
		return FVector2D(-FMath::Cos(From) * V, -FMath::Sin(From) * V);
	}
}

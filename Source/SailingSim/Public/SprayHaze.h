#pragma once

#include "CoreMinimal.h"

/**
 * Spray haze (docs/ocean-gale/, storm visuals plan item O3, for the Dec 11 2026 release): in a gale at sea the wind tears
 * spray and spume off the crests and the air over the water goes white, so the horizon softens and then goes. The WMO's
 * Beaufort table says spray "may affect visibility" at Force 9 (41-47 kn) and visibility is "affected" at Force 10; sailors'
 * accounts put a white haze on the sea from a full gale (Force 8, 34-40 kn). Ours kept a clear horizon at 35 to 40 kn.
 *
 * One number: the visibility the spray allows at a mean wind, which the game mode puts under the weather's own
 * (FWeatherState::VisibilityKm, so the fog, the far lights and the HUD agree), on open-sea worlds only (a lake's short chop
 * throws far less spray, and the lake storm keeps its look and cost). The thicker of rain and spray wins (a minimum, never
 * a sum: extinctions would add, but the rain's number already stands for the whole storm air). The mean wind, not the gusts:
 * the haze is the sea's, built over minutes, not a gust's.
 *
 * Starting numbers, to be tuned against stills (not measured): nothing below 30 kn, about 10 km at 33, 4 km at 35 (marks and
 * boats a mile off stay in sight), 2 km at 40, 1 km at Force 10 (48 kn), 300 m at hurricane force. Between the points the
 * log of the visibility is linear in the wind (extinction grows smoothly). -SailingClassicSprayHaze turns it off.
 */
namespace SailingSprayHaze
{
	/** Below this mean wind (kn) the spray takes nothing from the visibility. */
	inline constexpr double OnsetKnots = 30.0;
	/** What VisibilityKm returns below the onset: no limit (larger than any visibility the weather gives). */
	inline constexpr double NoLimitKm = 1.0e6;

	/** The visibility (km) the spray allows at a mean wind (kn) over the open sea. */
	inline double VisibilityKm(double MeanWindKnots)
	{
		struct FPoint { double Knots, Km; };
		static constexpr FPoint Curve[] = { { 30.0, 60.0 }, { 33.0, 10.0 }, { 35.0, 4.0 }, { 40.0, 2.0 }, { 48.0, 1.0 }, { 64.0, 0.3 } };
		constexpr int32 N = int32(UE_ARRAY_COUNT(Curve));
		if (!(MeanWindKnots >= OnsetKnots)) return NoLimitKm;   // also NaN
		if (MeanWindKnots >= Curve[N - 1].Knots) return Curve[N - 1].Km;
		for (int32 I = 1; I < N; ++I)
		{
			if (MeanWindKnots <= Curve[I].Knots)
			{
				const double T = (MeanWindKnots - Curve[I - 1].Knots) / (Curve[I].Knots - Curve[I - 1].Knots);
				return FMath::Exp(FMath::Lerp(FMath::Loge(Curve[I - 1].Km), FMath::Loge(Curve[I].Km), T));
			}
		}
		return Curve[N - 1].Km;
	}

	/** The weather's visibility (km) with the spray's limit under it: on open sea only, unless the classic look is asked for. */
	inline double Apply(double WeatherKm, double MeanWindKnots, bool bOpenSea, bool bClassic)
	{
		if (!bOpenSea || bClassic) return WeatherKm;
		return FMath::Min(WeatherKm, VisibilityKm(MeanWindKnots));
	}
}

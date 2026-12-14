#pragma once

#include "CoreMinimal.h"

/**
 * The rain line (docs/rain-hits/, step 2): where a storm's or a squall's rain begins on the water. The water material
 * had one rain amount, the boat's, so the whole lake was rained on or dry together and a shower never arrived across the
 * water. The rain's amount is sampled along the front's direction of travel through the camera and fitted with one soft
 * step (FitRainLine): its place along that direction, its half width and the rain on each side. M_WaterV4's
 * RAIN_LINE_CODE reads it back with the same smoothstep (Amount below mirrors it; Tools/rain/check_rain_hits.py holds
 * the text), so the rings, specks, fizz, matte water and far veil stop at the rain's edge.
 * The camera's side of the edge keeps the boat's own rain once the camera is clear of the edge, so near the boat nothing
 * changes from step 1. Plain header: no engine types beyond the math.
 */
namespace SailingRainLine
{
	struct FLine
	{
		bool bOn = false;
		double EdgeS = 0.0;       // the edge's place along the direction (m, the map frame's dot with it)
		double HalfWidthM = 0.0;  // the soft step runs from EdgeS - HalfWidthM to EdgeS + HalfWidthM
		double RainA = 0.0;       // the rain's amount (0..1) on the side before the edge (smaller S)
		double RainB = 0.0;       // ... and past it (larger S)
	};

	inline constexpr double MinStep = 0.03;        // a smaller change of the amount along the line is no rain line
	inline constexpr double MinHalfWidthM = 15.0;

	inline double SmoothStep01(double X)
	{
		X = FMath::Clamp(X, 0.0, 1.0);
		return X * X * (3.0 - 2.0 * X);
	}

	/** The rain's amount at S along the direction: what RAIN_LINE_CODE computes (Fallback where there is no line). */
	inline double Amount(const FLine& L, double S, double Fallback)
	{
		if (!L.bOn) return Fallback;
		return FMath::Lerp(L.RainA, L.RainB, SmoothStep01((S - L.EdgeS + L.HalfWidthM) / (2.0 * FMath::Max(L.HalfWidthM, 1.0))));
	}

	/**
	 * Fits the line to Count samples of the rain's amount at S0 - SpanM .. S0 + SpanM (S0: the camera's place along the
	 * direction; RainAtS(S) the amount there). The steepest step between neighbours picks the edge; the rain on each side
	 * is the amount where that rise or fall ends; the edge sits where the amount crosses halfway, the width from its 10%
	 * and 90% crossings (a smoothstep goes from 10% to 90% over 1.22 half widths).
	 */
	template <typename FRainAt>
	FLine FitRainLine(FRainAt&& RainAtS, double S0, double SpanM, int32 Count = 121)
	{
		FLine L;
		Count = FMath::Clamp(Count, 5, 512);
		TArray<double, TInlineAllocator<128>> R;
		R.SetNumUninitialized(Count);
		const double Step = 2.0 * SpanM / double(Count - 1);
		for (int32 I = 0; I < Count; ++I) R[I] = RainAtS(S0 - SpanM + I * Step);
		int32 Steepest = 0;
		double Most = 0.0;
		for (int32 I = 0; I + 1 < Count; ++I)
		{
			const double D = FMath::Abs(R[I + 1] - R[I]);
			if (D > Most) { Most = D; Steepest = I; }
		}
		if (Most < 1e-4) return L;
		const double Sign = R[Steepest + 1] > R[Steepest] ? 1.0 : -1.0;
		int32 Lo = Steepest, Hi = Steepest + 1;
		while (Lo > 0 && (R[Lo] - R[Lo - 1]) * Sign > 1e-4) --Lo;
		while (Hi + 1 < Count && (R[Hi + 1] - R[Hi]) * Sign > 1e-4) ++Hi;
		const double A = R[Lo], B = R[Hi];
		if (FMath::Abs(B - A) < MinStep) return L;
		// Where the amount crosses a share of the way from A to B, between Lo and Hi (monotone there).
		auto Crossing = [&](double Share)
		{
			const double Want = A + (B - A) * Share;
			for (int32 I = Lo; I < Hi; ++I)
			{
				const double U = R[I], V = R[I + 1];
				if ((U - Want) * (V - Want) <= 0.0 && U != V) return S0 - SpanM + (I + (Want - U) / (V - U)) * Step;
			}
			return S0 - SpanM + 0.5 * (Lo + Hi) * Step;
		};
		L.bOn = true;
		L.EdgeS = Crossing(0.5);
		L.HalfWidthM = FMath::Max(FMath::Abs(Crossing(0.9) - Crossing(0.1)) / 1.22, MinHalfWidthM);
		L.RainA = A;
		L.RainB = B;
		// The camera's side, clear of the edge, is the camera's own rain (step 1's look near the boat; the fitted side is
		// only the peak just inside a storm's edge, and the rain eases behind it).
		const double Here = RainAtS(S0);
		if (S0 < L.EdgeS - L.HalfWidthM) L.RainA = Here;
		else if (S0 > L.EdgeS + L.HalfWidthM) L.RainB = Here;
		if (FMath::Abs(L.RainB - L.RainA) < MinStep) L.bOn = false;
		return L;
	}
}

#include "Misc/AutomationTest.h"
#include "FoamMemory.h"
#include <cmath>
#include <vector>

#if WITH_DEV_AUTOMATION_TESTS

// Foam memory (docs/foam-memory/; storm deep dive rank 5, O2, O4): Sailing::FFoamMemory, the foam a sea's breakers leave,
// remembered 20-40 s round the camera. Plain checks only (no world, no engine maths), so the same file runs standalone in
// the offline harness the docs describe.

using namespace Sailing;

namespace
{
	constexpr EAutomationTestFlags FoamMemoryFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** A made-up sea's caps: discs of CapR m on a hashed lattice of Spacing m, each breaking for a share of every Period s,
	 *  so the cover is about Cover. Deterministic. */
	struct FTestCaps
	{
		double Cover = 0.05, Spacing = 6.0, CapR = 1.2, Period = 4.0, T = 0.0;
		float operator()(double X, double Y) const
		{
			const int IX = int(std::floor(X / Spacing)), IY = int(std::floor(Y / Spacing));
			const uint32_t H = FFoamMemory::Hash(uint32_t(IX), uint32_t(IY), 99u);
			const double CX = (IX + 0.2 + 0.6 * ((H & 0xFF) / 255.0)) * Spacing, CY = (IY + 0.2 + 0.6 * (((H >> 8) & 0xFF) / 255.0)) * Spacing;
			const double Disc = 3.14159265358979 * CapR * CapR / (Spacing * Spacing);
			const double Duty = std::min(Cover / Disc, 1.0);
			const double Phase = std::fmod(T / Period + ((H >> 16) & 0xFF) / 255.0, 1.0);
			if (Phase > Duty) return 0.f;
			return (X - CX) * (X - CX) + (Y - CY) * (Y - CY) < CapR * CapR ? 1.f : 0.f;
		}
	};
	auto NoCaps = [](double, double) { return 0.f; };

	double Sum(const std::vector<float>& V)
	{
		double S = 0.0;
		for (float X : V) S += X;
		return S;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingStreakCoverTest, "SailingSim.Visual.StreakCover", FoamMemoryFlags)
bool FSailingStreakCoverTest::RunTest(const FString& Parameters)
{
	// O2: whitecap cover levels off near 45 kn, streak cover keeps climbing to almost all white near 80 kn (Holthuijsen,
	// Powell and Pietrzak 2012). The storm doc's marks: veins at 35, dense bands at 45, mostly white from 55.
	TestTrue(TEXT("No streaks below a gale (25 kn)"), FFoamMemory::StreakCover(25.0) == 0.0);
	double Prev = 0.0;
	bool bRises = true, bUnderOne = true;
	for (double Kn = 26.5; Kn <= 100.0; Kn += 0.5)
	{
		const double C = FFoamMemory::StreakCover(Kn);
		bRises = bRises && C > Prev;
		bUnderOne = bUnderOne && C < 1.0;
		Prev = C;
	}
	TestTrue(TEXT("Rises with the wind all the way to 100 kn"), bRises);
	TestTrue(TEXT("Never reaches 1"), bUnderOne);
	const struct { double Kn, Want; } Marks[] = { { 35.0, 0.10 }, { 45.0, 0.29 }, { 55.0, 0.59 }, { 80.0, 0.97 } };
	for (const auto& M : Marks)
		TestTrue(*FString::Printf(TEXT("%.0f kn: cover %.3f, want %.2f"), M.Kn, FFoamMemory::StreakCover(M.Kn), M.Want),
			std::abs(FFoamMemory::StreakCover(M.Kn) - M.Want) < 0.02);
	// The far gale rows: as before up to 32 kn, where the two curves meet (M_WaterV4's 0.402 / 0.0758), then by the cover.
	TestTrue(TEXT("The shader's StreakCover(32) constant"), std::abs(FFoamMemory::StreakCover(32.0) - 0.0758) < 0.0002);
	TestTrue(TEXT("Rows meet the classic density at 32 kn"), std::abs(FFoamMemory::GaleRowDensity(32.0, false) - FFoamMemory::GaleRowDensity(32.0, true)) < 0.002);
	TestTrue(TEXT("Rows as before under 32 kn"), FFoamMemory::GaleRowDensity(28.0, false) == FFoamMemory::GaleRowDensity(28.0, true));
	TestTrue(TEXT("Classic rows stop growing at 40 kn"), FFoamMemory::GaleRowDensity(50.0, true) == FFoamMemory::GaleRowDensity(40.0, true));
	TestTrue(TEXT("New rows all drawn by 45 kn"), FFoamMemory::GaleRowDensity(45.0, false) == 1.0);
	// The layer's life and target.
	TestTrue(TEXT("Foam lasts 20 s in a breeze"), FFoamMemory::FoamLifeSeconds(20.0) == 20.0);
	TestTrue(TEXT("... about 30 s at 35 kn"), std::abs(FFoamMemory::FoamLifeSeconds(35.0) - 30.0) < 0.5);
	TestTrue(TEXT("... 40 s from 45 kn"), FFoamMemory::FoamLifeSeconds(60.0) == 40.0);
	TestTrue(TEXT("Below a gale the target is a faint trail of the caps"), std::abs(FFoamMemory::TargetCover(20.0, 0.004) - 0.008) < 1e-9);
	TestTrue(TEXT("... held to TrailMax"), FFoamMemory::TargetCover(26.0, 0.05) <= FFoamMemory::TrailMax + 1e-9);
	TestTrue(TEXT("In a gale the streak cover"), FFoamMemory::TargetCover(45.0, 0.01) == FFoamMemory::StreakCover(45.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingFoamMemoryMotionTest, "SailingSim.Visual.FoamMemory.Motion", FoamMemoryFlags)
bool FSailingFoamMemoryMotionTest::RunTest(const FString& Parameters)
{
	// A patch laid once and left: it fades on FoamLifeSeconds, drifts downwind at the drift, is drawn out along the wind and
	// not across, and the total never grows without a feed.
	FFoamMemoryParams P;
	P.WindMs = 15.0;                  // 29 kn: FoamLifeSeconds 22.6 s
	P.DownwindX = 1.0;                // the wind blows north
	P.DownwindY = 0.0;
	P.DriftX = 0.035 * P.WindMs;      // W4's surface drift
	P.CapTarget = 0.02;
	FFoamMemory M;
	M.Init(128);
	// One step to place it, then a disc of foam 6 m across at (0, 0), laid as the boats' wash.
	M.Step(0.1, 0.0, 0.0, P, NoCaps);
	M.Step(0.1, 0.0, 0.0, P, NoCaps, [](double X, double Y) { return X * X + Y * Y < 9.0 ? 1.f : 0.f; });
	auto Moments = [&M](double& OutMass, double& OutX, double& OutY, double& OutVarX, double& OutVarY)
	{
		const int N = M.Size();
		double S = 0.0, SX = 0.0, SY = 0.0, SXX = 0.0, SYY = 0.0;
		for (int R = 0; R < N; ++R)
			for (int C = 0; C < N; ++C)
			{
				const double V = M.Foam()[size_t(R) * N + C];
				const double X = M.OriginX() + R + 0.5, Y = M.OriginY() + C + 0.5;
				S += V; SX += V * X; SY += V * Y; SXX += V * X * X; SYY += V * Y * Y;
			}
		OutMass = S;
		OutX = SX / S;
		OutY = SY / S;
		OutVarX = SXX / S - OutX * OutX;
		OutVarY = SYY / S - OutY * OutY;
	};
	double M0, X0, Y0, VX0, VY0;
	Moments(M0, X0, Y0, VX0, VY0);
	const double Seconds = 20.0;
	bool bNeverGrows = true;
	double Last = Sum(M.Foam());
	for (int I = 0; I < int(Seconds / 0.1); ++I)
	{
		M.Step(0.1, 0.0, 0.0, P, NoCaps);
		const double Now = Sum(M.Foam());
		bNeverGrows = bNeverGrows && Now <= Last * (1.0 + 1e-5);
		Last = Now;
	}
	double M1, X1, Y1, VX1, VY1;
	Moments(M1, X1, Y1, VX1, VY1);
	const double WantKeep = std::exp(-Seconds / FFoamMemory::FoamLifeSeconds(FFoamMemory::Knots(P.WindMs)));
	TestTrue(*FString::Printf(TEXT("Fades on its life: kept %.3f, want %.3f"), M1 / M0, WantKeep), std::abs(M1 / M0 - WantKeep) < 0.02);
	TestTrue(TEXT("The total never grows without a feed"), bNeverGrows);
	TestTrue(*FString::Printf(TEXT("Drifts downwind at the drift: %.2f m, want %.2f"), X1 - X0, P.DriftX * Seconds), std::abs((X1 - X0) - P.DriftX * Seconds) < 1.0);
	TestTrue(*FString::Printf(TEXT("Not across the wind: %.2f m"), Y1 - Y0), std::abs(Y1 - Y0) < 1.0);
	TestTrue(*FString::Printf(TEXT("Drawn out along the wind: variance %.1f -> %.1f m^2"), VX0, VX1), VX1 > VX0 + 2.0);
	TestTrue(*FString::Printf(TEXT("Not spread across it: variance %.1f -> %.1f m^2"), VY0, VY1), VY1 < VY0 + 1.0);
	// The foam stays put in the world when the grid recentres on a camera that has moved.
	const float Before = M.FoamAt(X1, 0.0);
	M.Step(1e-6, 40.0, 0.0, P, NoCaps);
	TestTrue(*FString::Printf(TEXT("Recentring keeps the foam where it was: %.3f -> %.3f"), Before, M.FoamAt(X1, 0.0)), std::abs(M.FoamAt(X1, 0.0) - Before) < 0.01 && Before > 0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingFoamMemoryCoverTest, "SailingSim.Visual.FoamMemory.Cover", FoamMemoryFlags)
bool FSailingFoamMemoryCoverTest::RunTest(const FString& Parameters)
{
	// Fed by a made-up sea's caps, the layer settles at TargetCover; in a gale the foam lies in lines along the wind; the
	// freshness follows the caps and fades in 8 s once they stop.
	for (const double Kn : { 20.0, 35.0, 45.0 })
	{
		FFoamMemoryParams P;
		P.WindMs = Kn * 0.514444;
		P.DownwindX = 0.6;   // the wind blows to the north-east, off the grid's axes
		P.DownwindY = 0.8;
		P.DriftX = 0.035 * P.WindMs * 0.6;
		P.DriftY = 0.035 * P.WindMs * 0.8;
		FTestCaps Caps;
		Caps.Cover = Kn < 30.0 ? 0.004 : 0.04;
		P.CapTarget = Caps.Cover;
		FFoamMemory M;
		M.Init(160);
		for (int I = 0; I < 1200; ++I)
		{
			Caps.T = I * 0.1;
			M.Step(0.1, 0.0, 0.0, P, Caps);
		}
		const double Want = FFoamMemory::TargetCover(Kn, P.CapTarget);
		TestTrue(*FString::Printf(TEXT("%.0f kn: settles at the target cover: %.3f, want %.3f"), Kn, M.MeanFoam(), Want), std::abs(M.MeanFoam() - Want) < 0.15 * Want + 0.002);
		if (Kn >= 35.0)
		{
			// Lines along the wind: the foam changes more from metre to metre across the wind than along it.
			double Across = 0.0, Along = 0.0;
			int Count = 0;
			for (double S = -40.0; S <= 40.0; S += 0.7)
				for (double T = -40.0; T <= 40.0; T += 0.7)
				{
					const double X = 0.6 * S - 0.8 * T, Y = 0.8 * S + 0.6 * T;   // S along the wind, T across it
					Along += std::abs(M.FoamAt(X + 0.6, Y + 0.8) - M.FoamAt(X, Y));
					Across += std::abs(M.FoamAt(X - 0.8, Y + 0.6) - M.FoamAt(X, Y));
					++Count;
				}
			TestTrue(*FString::Printf(TEXT("%.0f kn: streaks along the wind (change per metre across %.4f, along %.4f)"), Kn, Across / Count, Along / Count),
				Across > 1.5 * Along);
			// Freshness: high under the caps, gone some 25 s after they stop.
			const double FreshFed = M.MeanFresh();
			for (int I = 0; I < 250; ++I) M.Step(0.1, 0.0, 0.0, P, NoCaps);
			TestTrue(*FString::Printf(TEXT("%.0f kn: fresh %.3f while breaking, %.4f 25 s after"), Kn, FreshFed, M.MeanFresh()),
				FreshFed > 0.05 && M.MeanFresh() < 0.05 * FreshFed);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingFoamMemoryBubbleTest, "SailingSim.Visual.FoamMemory.BubbleColour", FoamMemoryFlags)
bool FSailingFoamMemoryBubbleTest::RunTest(const FString& Parameters)
{
	// O4: the water where it has just broken, as M_WaterV4's BUBBLE_GLOW draws it. The open sea's body (M_WaterV4's
	// WaterAlbedoSea, WaterExtinctionSea defaults) turns pale turquoise; the lake's silty body (WaterAlbedo,
	// WaterExtinction defaults) a paler khaki, not blue.
	const float SeaA[3] = { 0.08f, 0.16f, 0.13f }, SeaE[3] = { 0.62f, 0.32f, 0.42f };
	const float LakeA[3] = { 0.16f, 0.18f, 0.11f }, LakeE[3] = { 2.6f, 2.4f, 3.2f };
	float Sea[3], Lake[3];
	FFoamMemory::BubbleAlbedo(SeaA, SeaE, Sea);
	FFoamMemory::BubbleAlbedo(LakeA, LakeE, Lake);
	TestTrue(*FString::Printf(TEXT("Sea: pale turquoise (%.2f %.2f %.2f): green over blue over red"), Sea[0], Sea[1], Sea[2]), Sea[1] > Sea[2] && Sea[2] > Sea[0] + 0.05f);
	TestTrue(TEXT("Sea: three times as bright as the body or more"), Sea[1] > 3.f * SeaA[1]);
	TestTrue(*FString::Printf(TEXT("Lake: paler khaki (%.2f %.2f %.2f), blue lowest"), Lake[0], Lake[1], Lake[2]), Lake[2] < Lake[0] && Lake[2] < Lake[1] && Lake[1] > LakeA[1]);
	for (int I = 0; I < 3; ++I) TestTrue(TEXT("Never past 0.9"), Sea[I] <= 0.9f && Lake[I] <= 0.9f);
	TestTrue(TEXT("No glow on old water"), FFoamMemory::BubbleMix(0.f) == 0.f);
	TestTrue(TEXT("Three quarters of the way on fresh water"), FFoamMemory::BubbleMix(1.f) == 0.75f);
	return true;
}

#endif

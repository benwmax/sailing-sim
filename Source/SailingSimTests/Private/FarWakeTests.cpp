// Far wake lanes (docs/far-wake/, vessel water V2): FFarWakeMap's lanes against the reference targets (as wide as her
// stern, about 1.5 beams later; white for her first length, then edges; gone after her life), the window moving with the
// camera, and two lanes crossing.

#include "Misc/AutomationTest.h"
#include "FarWake.h"
#include "SailingSim.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

namespace
{
	constexpr EAutomationTestFlags FarWakeFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** A ship (beam 32 m, 5 m/s north along y = 100) and a J/22 (beam 2.5 m, 2.5 m/s east along x = 200) for 300 s. */
	double RunTwo(FFarWakeMap& M)
	{
		M.Recentre(0.0, 0.0);
		double T = 0.0;
		for (int32 I = 0; I < 4 * 300; ++I)
		{
			T = I * 0.25;
			FFarWakeSource S;
			S.Id = 1; S.SternX = -1000.0 + 5.0 * T; S.SternY = 100.0; S.Beam = 32.0; S.Slick = 0.9; S.White = 1.0;
			M.Stamp(S, T);
			FFarWakeSource J;
			J.Id = 2; J.SternX = 200.0; J.SternY = -300.0 + 2.5 * T; J.Heading = 0.5 * kPi; J.Beam = 2.5; J.Slick = 0.6; J.White = 0.3;
			M.Stamp(J, T);
			M.EndFrame();
		}
		return T;
	}

	/** The lane's width (m) across y at x, where the smoothing is over half its most. */
	double WidthAt(const FFarWakeMap& M, double X, double Now, double& OutSlick, double& OutWhite)
	{
		double Most = 0.0, MostW = 0.0;
		for (double Y = 0.0; Y <= 200.0; Y += 0.25)
		{
			FFarWakeCell C;
			double S = 0.0, W = 0.0;
			if (M.Sample(X, Y, C)) FFarWakeMap::Look(C, Now, 0.3, S, W);
			Most = FMath::Max(Most, S);
			MostW = FMath::Max(MostW, W);
		}
		double Width = 0.0;
		for (double Y = 0.0; Y <= 200.0; Y += 0.25)
		{
			FFarWakeCell C;
			double S = 0.0, W = 0.0;
			if (M.Sample(X, Y, C)) FFarWakeMap::Look(C, Now, 0.3, S, W);
			if (S > 0.5 * Most) Width += 0.25;
		}
		OutSlick = Most;
		OutWhite = MostW;
		return Width;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFarWakeLaneTest, "SailingSim.Visual.FarWake.Lane", FarWakeFlags)
bool FFarWakeLaneTest::RunTest(const FString&)
{
	FFarWakeMap M;
	const double Now = RunTwo(M);
	// Her stern is at x = 499. 10 s astern (x 450): as wide as she is and white; 100 s (x 0): about 1.5 beams, no white
	// core, smoothing still; past her life (300 s: x -1000) gone.
	double S1, W1, S2, W2, S3, W3;
	const double Near = WidthAt(M, 450.0, Now, S1, W1);
	const double Mid = WidthAt(M, 0.0, Now, S2, W2);
	WidthAt(M, -995.0, Now, S3, W3);
	AddInfo(FString::Printf(TEXT("10 s astern: width %.1f m, smoothing %.2f, white %.2f; 100 s: %.1f m, %.2f, %.2f; 300 s: %.2f"), Near, S1, W1, Mid, S2, W2, S3));
	TestTrue(TEXT("Fresh lane about her beam wide"), Near > 0.8 * 32.0 && Near < 1.25 * 32.0);
	TestTrue(TEXT("Fresh lane white"), W1 > 0.9);
	TestTrue(TEXT("Older lane about 1.5 beams wide"), Mid > 1.3 * 32.0 && Mid < 1.7 * 32.0);
	TestTrue(TEXT("Older lane still smooth, its white only thin edges"), S2 > 0.5 && W2 < 0.65);
	TestTrue(TEXT("Gone after her life"), S3 < 0.05);
	// The J/22's: narrower than a cell and still drawn (about a beam wide, 10 s astern), gone in a minute.
	double Js = 0.0, Jw = 0.0, Jo = 0.0;
	int32 JCells = 0;
	for (double X = 190.0; X <= 210.0; X += 0.1)
	{
		FFarWakeCell C;
		double S = 0.0, W = 0.0, S2b = 0.0, W2b = 0.0;
		if (M.Sample(X, 424.0, C)) FFarWakeMap::Look(C, Now, 0.1, S, W);
		if (M.Sample(X, 300.0, C)) FFarWakeMap::Look(C, Now, 0.1, S2b, W2b);
		Js = FMath::Max(Js, S);
		JCells += S > 0.3 ? 1 : 0;
		Jo = FMath::Max(Jo, S2b);
		Jw = FMath::Max(Jw, W);
	}
	AddInfo(FString::Printf(TEXT("J/22 10 s astern: smoothing %.2f over %.1f m, white %.2f; 60 s: %.2f"), Js, JCells * 0.1, Jw, Jo));
	TestTrue(TEXT("A small boat's lane is drawn, about her beam wide"), Js > 0.4 && JCells * 0.1 > 1.5 && JCells * 0.1 < 5.0);
	TestTrue(TEXT("A small boat's lane lasts under a minute"), Jo < 0.05);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFarWakeWindowTest, "SailingSim.Visual.FarWake.Window", FarWakeFlags)
bool FFarWakeWindowTest::RunTest(const FString&)
{
	FFarWakeMap M;
	RunTwo(M);
	std::vector<FFarWakeRect> Blocks;
	M.TakeDirty(Blocks);
	TestEqual(TEXT("The first upload is the whole map"), int32(Blocks.size()), 1);
	M.TakeDirty(Blocks);
	TestEqual(TEXT("Nothing more until something changes"), int32(Blocks.size()), 0);
	// The camera moves 1.5 km north: the lane 900 m south of the start leaves the window (its cells now stand for water
	// to the north, empty), the lane near the ship's stern stays.
	M.Recentre(1500.0, 0.0);
	M.TakeDirty(Blocks);
	int64 Cells = 0;
	for (const FFarWakeRect& B : Blocks) Cells += int64(B.Rows) * B.Cols;
	FFarWakeCell C;
	TestFalse(TEXT("Lane out of the window is gone"), M.Sample(-900.0, 100.0, C));
	TestTrue(TEXT("Lane still in the window is kept"), M.Sample(450.0, 100.0, C));
	TestFalse(TEXT("The water that entered the window is empty"), M.Sample(3400.0, 100.0, C));
	TestEqual(TEXT("Only the rows that entered are uploaded"), Cells, int64(375) * FFarWakeMap::Res);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFarWakeCrossingTest, "SailingSim.Visual.FarWake.Crossing", FarWakeFlags)
bool FFarWakeCrossingTest::RunTest(const FString&)
{
	// A boat crossing a ship's fresh lane: her margin never covers the ship's lane, and a lane narrower than a cell (hers)
	// doesn't cut a wide one (the ship's churned water hides her track); past it her lane goes on.
	FFarWakeMap M;
	M.Recentre(0.0, 0.0);
	for (int32 I = 0; I < 4 * 60; ++I)
	{
		const double T = I * 0.25;
		FFarWakeSource S;
		S.Id = 1; S.SternX = -300.0 + 5.0 * T; S.SternY = 0.0; S.Beam = 32.0; S.Slick = 0.9; S.White = 1.0;
		M.Stamp(S, T);
		if (T > 40.0)
		{
			FFarWakeSource J;
			J.Id = 2; J.SternX = -100.0; J.SternY = -60.0 + 6.0 * (T - 40.0); J.Heading = 0.5 * kPi; J.Beam = 2.5; J.Slick = 0.6; J.White = 0.3;
			M.Stamp(J, T);
		}
		M.EndFrame();
	}
	// 8 m off her track beside the crossing (inside the ship's lane, in the boat's margin): still the ship's.
	FFarWakeCell C;
	TestTrue(TEXT("Ship's lane sampled beside the crossing"), M.Sample(-90.0, 8.0, C));
	TestTrue(TEXT("It is the ship's"), FMath::Abs(C.Beam - 32.f) < 1.f);
	TestTrue(TEXT("Her narrow lane doesn't cut the ship's"), M.Sample(-100.0, 0.0, C) && FMath::Abs(C.Beam - 32.f) < 1.f);
	TestTrue(TEXT("Past the ship's lane hers goes on"), M.Sample(-100.0, 40.0, C) && FMath::Abs(C.Beam - 2.5f) < 0.5f);
	return true;
}

#endif

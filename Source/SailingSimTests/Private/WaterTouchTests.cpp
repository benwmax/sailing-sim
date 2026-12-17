#include "Misc/AutomationTest.h"
#include "WakeGrid.h"
#include "WaterTouch.h"
#include <cmath>

#if WITH_DEV_AUTOMATION_TESTS

// Water touches (docs/water-touches/): the animals' splashes and rings on the water. The ring profile, the packed table
// M_WaterV4 reads (TOUCH_RINGS mirrors TouchRingProfileSlope; the HLSL-as-C++ check in the README held it to 2e-4), the blows
// and spray by kind, and a pelican's plunge on the wake grid.
namespace WaterTouchTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	Sailing::FWaterSplash SplashOf(Sailing::ESplashKind Kind, float SizeM, float Strength = 1.f)
	{
		Sailing::FWaterSplash S;
		S.Kind = Kind;
		S.SizeM = SizeM;
		S.Strength = Strength;
		return S;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterTouchRingsTest, "SailingSim.Visual.TouchRings", WaterTouchTestsLocal::Flags)
bool FWaterTouchRingsTest::RunTest(const FString&)
{
	using namespace Sailing;
	// The profile's slope is its derivative, the leading crest is the highest, and nothing reaches past ReachWidths.
	double MaxSlope = 0.0, Worst = 0.0;
	for (double X = -3.4; X <= 3.4; X += 0.01)
	{
		const double H = 1e-5;
		const double Numeric = (TouchRingProfile(X + H) - TouchRingProfile(X - H)) / (2.0 * H);
		Worst = FMath::Max(Worst, FMath::Abs(Numeric - TouchRingProfileSlope(X)));
		MaxSlope = FMath::Max(MaxSlope, FMath::Abs(TouchRingProfileSlope(X)));
		if (X < -0.6) TestTrue(FString::Printf(TEXT("the leading crest is the highest (x %.2f)"), X), TouchRingProfile(X) < TouchRingProfile(0.0));
	}
	TestTrue(FString::Printf(TEXT("slope is the profile's derivative (worst %.2e)"), Worst), Worst < 1e-4);
	TestEqual(TEXT("nothing past the reach"), TouchRingProfile(FTouchRingTable::ReachWidths + 0.01), 0.0);
	// A full-strength crest leans at most about a quarter (a rain ring's 0.35 is the sharpest ring the water draws).
	TestTrue(FString::Printf(TEXT("steepest crest %.3f in 0.15..0.3"), MaxSlope * kTouchRingSlope), MaxSlope * kTouchRingSlope > 0.15 && MaxSlope * kTouchRingSlope < 0.3);
	TestEqual(TEXT("no strength, no slope"), TouchRingSlope(1.0, 1.0, 0.05, 0.0), 0.0);

	// The table: a ring is listed in the cells its train reaches and read back as packed; rings off the grid are skipped; a cell
	// keeps the first PerCell (the nearest in view: FWaterLife's order).
	std::vector<FWaterRing> Rings;
	for (int32 I = 0; I < 6; ++I)
	{
		FWaterRing R;
		R.North = 1000.0 + 0.1 * I;
		R.East = -500.0;
		R.RadiusM = 0.4f + 0.1f * I;
		R.WidthM = 0.05f;
		R.Alpha = 0.8f;
		Rings.push_back(R);
	}
	FWaterRing Far;
	Far.North = 5000.0;
	Far.East = 0.0;
	Rings.push_back(Far);
	FTouchRingTable T;
	T.Build(Rings, 1010.0, -490.0);
	TestEqual(TEXT("packed"), T.Packed(), 6);
	TestEqual(TEXT("off the grid"), T.Skipped(), 1);
	TestTrue(TEXT("a crowded cell drops the later rings"), T.Crowded() > 0);
	const std::vector<int> Here = T.RingsAt(1000.0, -500.0);
	TestEqual(TEXT("a cell lists PerCell"), int32(Here.size()), FTouchRingTable::PerCell);
	TestEqual(TEXT("the first ring first"), Here.empty() ? -1 : Here[0], 0);
	double N, E, Radius, Width, Strength;
	T.RingOf(2, N, E, Radius, Width, Strength);
	TestTrue(TEXT("read back"), FMath::IsNearlyEqual(N, 1000.2, 1e-3) && FMath::IsNearlyEqual(E, -500.0, 1e-3) && FMath::IsNearlyEqual(Radius, 0.6, 1e-5)
		&& FMath::IsNearlyEqual(Width, 0.05, 1e-6) && FMath::IsNearlyEqual(Strength, 0.8, 1e-6));
	TestTrue(TEXT("corner on whole cells"), FMath::IsNearlyEqual(FMath::Fmod(T.CornerNorth(), FTouchRingTable::CellM), 0.0, 1e-9));
	TestEqual(TEXT("texture size"), int32(T.Pixels().size()), FTouchRingTable::Cells * FTouchRingTable::Rows * 4);
	TestTrue(TEXT("a far cell is empty"), T.RingsAt(1100.0, -400.0).empty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterTouchSplashesTest, "SailingSim.Visual.TouchSplashes", WaterTouchTestsLocal::Flags)
bool FWaterTouchSplashesTest::RunTest(const FString&)
{
	using namespace Sailing;
	using WaterTouchTestsLocal::SplashOf;
	for (int32 K = 0; K < int32(ESplashKind::Count); ++K)
	{
		for (float Size : { 0.05f, 0.4f, 1.2f, 2.5f })
		{
			const FTouchKick Kick = TouchKickFor(SplashOf(ESplashKind(K), Size));
			TestTrue(TEXT("push within the cap"), FMath::Abs(Kick.Down) <= kTouchMaxDown + 1e-9);
			TestTrue(TEXT("foam and calm 0..1"), Kick.Foam >= 0.0 && Kick.Foam <= 1.0 && Kick.Calm >= 0.0 && Kick.Calm <= 1.0);
			const FTouchSpray Spray = TouchSprayFor(SplashOf(ESplashKind(K), Size), 2.5);
			for (int32 P = 0; P < Spray.NumParts; ++P) TestTrue(TEXT("at most 24 quads a part"), Spray.Parts[P].Count <= 24);
		}
	}
	const FTouchKick Pelican = TouchKickFor(SplashOf(ESplashKind::Plunge, 2.2f));
	const FTouchKick Tern = TouchKickFor(SplashOf(ESplashKind::Plunge, 0.8f));
	const FTouchKick Gull = TouchKickFor(SplashOf(ESplashKind::Landing, 1.2f, 0.4f));
	const FTouchKick Mullet = TouchKickFor(SplashOf(ESplashKind::Flop, 0.4f));
	TestTrue(TEXT("a pelican's plunge pushes harder than a tern's"), Pelican.Down > Tern.Down && Pelican.Radius > Tern.Radius);
	TestTrue(TEXT("a plunge harder than a landing"), Tern.Down > Gull.Down);
	TestTrue(TEXT("a mullet's flop marks white"), Mullet.bKick && Mullet.Foam > 0.15);
	TestFalse(TEXT("bait flickers leave the grid alone"), TouchKickFor(SplashOf(ESplashKind::Flicker, 0.1f)).bKick);
	const FTouchKick Boil = TouchKickFor(SplashOf(ESplashKind::Swirl, 0.8f));
	TestTrue(TEXT("a swirl wells up smooth, no white"), Boil.Down < 0.0 && Boil.Calm > 0.2 && Boil.Foam == 0.0);
	TestEqual(TEXT("a swirl throws no spray"), TouchSprayFor(SplashOf(ESplashKind::Swirl, 0.8f), 1.0).Total(), 0);
	TestTrue(TEXT("a pelican throws more than a mullet's exit"), TouchSprayFor(SplashOf(ESplashKind::Plunge, 2.2f), 1.0).Total() > 3 * TouchSprayFor(SplashOf(ESplashKind::Exit, 0.4f), 1.0).Total());
	TestTrue(TEXT("Ultra's pool throws more"), TouchSprayFor(SplashOf(ESplashKind::Flop, 0.4f), 2.5).Total() > TouchSprayFor(SplashOf(ESplashKind::Flop, 0.4f), 1.0).Total());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterTouchGridTest, "SailingSim.Visual.TouchOnWakeGrid", WaterTouchTestsLocal::Flags)
bool FWaterTouchGridTest::RunTest(const FString&)
{
	using namespace Sailing;
	// A pelican's plunge on High's grid (256 cells of 0.25 m), no hulls: a ring of waves that spreads out (deep-water waves a
	// little longer than the hole, about 1 m/s), millimetres high, white where it hit.
	FWakeGrid Grid;
	Grid.Init(256, 0.25f);
	const FVector2D At(100.f, 200.f);
	Grid.Follow(At);
	const FTouchKick K = TouchKickFor(WaterTouchTestsLocal::SplashOf(ESplashKind::Plunge, 2.2f));
	FWakeGrid::FKick Kick;
	Kick.At = At;
	Kick.Radius = float(K.Radius);
	Kick.Down = float(K.Down);
	Kick.Foam = float(K.Foam);
	TArray<FWakeGrid::FKick> Kicks;
	Kicks.Add(Kick);
	const TArray<FWakeGrid::FHull> NoHulls;
	auto Edge = [&Grid, &At](float& OutMax)
	{
		// The farthest the ring reaches (|height| over a tenth of its highest), along four rays.
		OutMax = 0.f;
		for (float R = 0.f; R < 12.f; R += 0.05f)
			for (const FVector2D& D : { FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1) })
				OutMax = FMath::Max(OutMax, FMath::Abs(Grid.HeightAt(At + R * D)));
		float Reach = 0.f;
		for (float R = 0.f; R < 12.f; R += 0.05f)
			for (const FVector2D& D : { FVector2D(1, 0), FVector2D(-1, 0), FVector2D(0, 1), FVector2D(0, -1) })
				if (FMath::Abs(Grid.HeightAt(At + R * D)) > 0.1f * OutMax) Reach = FMath::Max(Reach, R);
		return Reach;
	};
	Grid.Step(FWakeGrid::kStepSeconds, NoHulls, Kicks);
	TestTrue(FString::Printf(TEXT("white where it hit (%.2f)"), Grid.FoamAt(At)), Grid.FoamAt(At) > 0.3f);
	for (int32 I = 0; I < 14; ++I) Grid.Step(FWakeGrid::kStepSeconds, NoHulls);
	float MaxEarly = 0.f;
	const float ReachEarly = Edge(MaxEarly);
	for (int32 I = 0; I < 30; ++I) Grid.Step(FWakeGrid::kStepSeconds, NoHulls);
	float MaxLate = 0.f;
	const float ReachLate = Edge(MaxLate);
	AddInfo(FString::Printf(TEXT("0.5 s: reach %.2f m, highest %.1f mm; 1.5 s: reach %.2f m, highest %.1f mm"), ReachEarly, 1000.f * MaxEarly, ReachLate, 1000.f * MaxLate));
	TestTrue(TEXT("the ring spreads"), ReachLate > ReachEarly + 0.5f);
	TestTrue(TEXT("millimetres, not a wall"), MaxEarly > 0.0005f && MaxEarly < 0.03f);
	TestTrue(TEXT("lower as it spreads"), MaxLate < MaxEarly);
	return true;
}

#endif

#if WITH_DEV_AUTOMATION_TESTS
/**
 * Christmas water (docs/xmas-water/): with bFoamSpread the white water opens out as it ages: after two seconds the patch a
 * kick leaves reaches wider than without it, its peak is lower, and the spread loses no white (it moves foam, it makes
 * none): the total is at least what it was, and no more than its longer life (FoamSpreadLife against 4 s) allows.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWakeFoamSpreadTest, "SailingSim.Visual.WakeFoamSpread", WaterTouchTestsLocal::Flags)
bool FWakeFoamSpreadTest::RunTest(const FString&)
{
	using namespace Sailing;
	const FVector2D At(100.f, 200.f);
	auto Run = [&At](bool bSpread, float& OutPeak, float& OutReach, double& OutSum)
	{
		FWakeGrid Grid;
		Grid.Init(256, 0.25f);
		Grid.bFoamSpread = bSpread;
		Grid.Follow(At);
		FWakeGrid::FKick Kick;
		Kick.At = At;
		Kick.Radius = 0.4f;
		Kick.Down = 0.f;
		Kick.Foam = 1.f;
		TArray<FWakeGrid::FKick> Kicks;
		Kicks.Add(Kick);
		const TArray<FWakeGrid::FHull> NoHulls;
		Grid.Step(FWakeGrid::kStepSeconds, NoHulls, Kicks);
		for (int32 I = 0; I < 60; ++I) Grid.Step(FWakeGrid::kStepSeconds, NoHulls);
		OutPeak = Grid.FoamAt(At);
		OutReach = 0.f;
		for (float R = 0.f; R < 6.f; R += 0.05f)
			if (Grid.FoamAt(At + FVector2D(R, 0.f)) > 0.02f) OutReach = R;
		OutSum = 0.0;
		for (float F : Grid.Foam()) OutSum += F;
	};
	float PeakOff = 0.f, ReachOff = 0.f, PeakOn = 0.f, ReachOn = 0.f;
	double SumOff = 0.0, SumOn = 0.0;
	Run(false, PeakOff, ReachOff, SumOff);
	Run(true, PeakOn, ReachOn, SumOn);
	AddInfo(FString::Printf(TEXT("off: peak %.3f reach %.2f m sum %.1f; on: peak %.3f reach %.2f m sum %.1f"), PeakOff, ReachOff, SumOff, PeakOn, ReachOn, SumOn));
	TestTrue(TEXT("Something to spread"), SumOff > 0.5);
	TestTrue(TEXT("Spread reaches wider"), ReachOn > ReachOff + 0.2f);
	TestTrue(TEXT("Spread peak is lower"), PeakOn < PeakOff);
	const double Steps = 61.0 * FWakeGrid::kStepSeconds;
	const double LifeGain = FMath::Exp(Steps * (1.0 / 4.0 - 1.0 / double(FWakeGrid().FoamSpreadLife)));
	TestTrue(TEXT("No white lost to the spread"), SumOn >= 0.97 * SumOff);
	TestTrue(*FString::Printf(TEXT("No more white than the longer life gives (x%.2f)"), LifeGain), SumOn <= 1.03 * LifeGain * SumOff);
	return true;
}
#endif

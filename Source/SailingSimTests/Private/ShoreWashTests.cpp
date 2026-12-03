#include "Misc/AutomationTest.h"
#include "LakeData.h"
#include "LakeTerrain.h"
#include "Marina.h"
#include "ShoreWash.h"
#include "WaterSurface.h"
#include <vector>

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

namespace
{
	constexpr EAutomationTestFlags ShoreFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingShoreTravelTest, "SailingSim.Visual.ShoreTravel", ShoreFlags)
bool FSailingShoreTravelTest::RunTest(const FString& Parameters)
{
	// docs/shore-wash/: the time a wave takes to the waterline, and the way it travels, on a bank of 1 in 10.
	constexpr int Res = 128;
	constexpr float Cell = 1.f;
	constexpr float Beta = 0.1f;
	std::vector<float> Depth(Res * Res), Time, DirRow, DirCol;
	for (int R = 0; R < Res; ++R)
		for (int C = 0; C < Res; ++C) Depth[R * Res + C] = R > 40 ? Beta * float(R - 40) : 0.f;
	FShoreTravel::Build(Depth, Res, Cell, Time, DirRow, DirCol);
	TestEqual(TEXT("Land reads no time"), Time[20 * Res + 64], 0.f);
	TestEqual(TEXT("Land has no wave direction"), DirRow[20 * Res + 64], 0.f);
	for (const int Row : { 41, 45, 60, 120 })
	{
		double Want = 0.0;
		for (int K = 41; K <= Row; ++K) Want += (K == 41 ? 0.5 : 1.0) * Cell / FShoreTravel::SpeedAt(Beta * float(K - 40));
		TestTrue(*FString::Printf(TEXT("Row %d: the time to the waterline is the sum of its cells' crossing times (%.3f s, want %.3f)"), Row, Time[Row * Res + 64], Want),
			FMath::IsNearlyEqual(double(Time[Row * Res + 64]), Want, 0.02 * Want + 0.01));
		TestTrue(*FString::Printf(TEXT("Row %d: the wave travels straight at the bank"), Row), DirRow[Row * Res + 64] < -0.99f && FMath::Abs(DirCol[Row * Res + 64]) < 0.05f);
	}
	// Time only grows away from the bank, so crests (lines of equal time) never cross.
	bool bGrows = true;
	for (int R = 42; R < Res; ++R) bGrows &= Time[R * Res + 30] > Time[(R - 1) * Res + 30];
	TestTrue(TEXT("The time grows steadily away from the bank"), bGrows);

	// A rock standing off the bank: waves reach it from every side, and the water behind it still reads a finite time.
	for (int R = 0; R < Res; ++R)
		for (int C = 0; C < Res; ++C)
			if ((R - 70) * (R - 70) + (C - 64) * (C - 64) < 16) Depth[R * Res + C] = 0.f;
	FShoreTravel::Build(Depth, Res, Cell, Time, DirRow, DirCol);
	TestTrue(TEXT("Off the rock's far side the wave travels in toward it"), DirRow[76 * Res + 64] < -0.9f);
	TestTrue(TEXT("Between the rock and the bank, beside the rock, the wave travels out to it"), DirRow[65 * Res + 64] > 0.9f);
	TestTrue(TEXT("Next to the rock the time is short"), Time[76 * Res + 64] < 1.5f);
	bool bFinite = true;
	for (const float T : Time) bFinite &= FMath::IsFinite(T) && T >= 0.f && T <= FShoreTravel::FarSeconds;
	TestTrue(TEXT("Every cell holds a time between 0 and the far value"), bFinite);

	// No waterline in the map: nothing to travel to.
	std::vector<float> Open(Res * Res, 3.f);
	FShoreTravel::Build(Open, Res, Cell, Time, DirRow, DirCol);
	TestEqual(TEXT("Open water reads the far value"), Time[60 * Res + 60], FShoreTravel::FarSeconds);
	TestEqual(TEXT("Open water has no wave direction"), DirRow[60 * Res + 60], 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingShoreWashTest, "SailingSim.Visual.ShoreWash", ShoreFlags)
bool FSailingShoreWashTest::RunTest(const FString& Parameters)
{
	// docs/shore-wash/: the run-up for the lake's chop and for an ocean swell, from the same formula.
	const FShoreWash Lake = FShoreWash::For(0.25, 2.2, 0.1);
	TestTrue(*FString::Printf(TEXT("A fresh breeze on the lake runs about 13 cm up a 1 in 10 bank (%.3f m)"), Lake.R2), FMath::IsNearlyEqual(Lake.R2, 0.127, 0.005));
	const FShoreWash Light = FShoreWash::For(0.08, 1.4, 0.1);
	TestTrue(*FString::Printf(TEXT("A light breeze runs under 6 cm up (%.3f m)"), Light.R2), Light.R2 > 0.03 && Light.R2 < 0.06);
	const FShoreWash Swell = FShoreWash::For(1.0, 8.0, 0.05);
	TestTrue(*FString::Printf(TEXT("A 1 m swell at 8 s runs about 0.6 m up a 1 in 20 beach (%.3f m)"), Swell.R2), FMath::IsNearlyEqual(Swell.R2, 0.597, 0.01));
	TestEqual(TEXT("No waves, no run-up"), FShoreWash::For(0.0, 2.0, 0.1).R2, 0.0);
	TestTrue(TEXT("A bank steeper than the limit runs up as the limit does"), FShoreWash::For(0.25, 2.2, 2.0).R2 == FShoreWash::For(0.25, 2.2, FShoreWash::MaxSlope).R2);
	// One wave's cycle: in fast, out slowly, back where it began.
	TestTrue(TEXT("The stroke starts at rest"), FMath::IsNearlyZero(FShoreWash::Stroke(0.0), 1e-9));
	TestTrue(TEXT("The stroke tops out at the end of the rise"), FMath::IsNearlyEqual(FShoreWash::Stroke(FShoreWash::RiseShare), 1.0, 1e-6));
	TestTrue(TEXT("The stroke is back down at the end of the cycle"), FShoreWash::Stroke(0.9999) < 0.001);
	bool bUp = true, bDown = true;
	for (double F = 0.01; F < FShoreWash::RiseShare; F += 0.01) bUp &= FShoreWash::Stroke(F) > FShoreWash::Stroke(F - 0.01);
	for (double F = FShoreWash::RiseShare + 0.01; F < 1.0; F += 0.01) bDown &= FShoreWash::Stroke(F) < FShoreWash::Stroke(F - 0.01);
	TestTrue(TEXT("The water only rises through the rise"), bUp);
	TestTrue(TEXT("The water only falls through the drain"), bDown);
	TestTrue(TEXT("The biggest wave tops out under the 2% run-up"), Lake.Level(FShoreWash::RiseShare, FShoreWash::SizeFor(1.0)) < Lake.R2);
	TestTrue(TEXT("Between waves the water stands a little over the calm line (the set-up)"), Lake.Level(0.0, 1.0) > 0.0 && Lake.Level(0.0, 1.0) < Lake.Setup);
	TestTrue(*FString::Printf(TEXT("The lake's fresh-breeze chop breaks in about 0.4 m of water (%.3f m)"), FShoreWash::BreakDepth(0.25, 2.2)),
		FMath::IsNearlyEqual(FShoreWash::BreakDepth(0.25, 2.2), 0.418, 0.01));
	TestTrue(TEXT("A wave never breaks deeper than where it first feels the bed"), FShoreWash::BreakDepth(2.5, 1.0) < 9.81 / (6.283185307179586 * 6.283185307179586));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingShoreFieldTest, "SailingSim.Lake.ShoreField", ShoreFlags)
bool FSailingShoreFieldTest::RunTest(const FString& Parameters)
{
	// docs/shore-wash/: the shore map as the game uploads it, round the club's launch ramp. The first channel is still
	// the depth M_WaterV4 has always read; the others hold a time and a direction wherever there is shallow water.
	FLakeData Lake;
	if (!TestTrue(TEXT("Lake data loads"), Lake.Load(FLakeData::DefaultDirectory(), TEXT("RayHubbard")))) return false;
	if (!TestEqual(TEXT("One launch ramp"), Lake.Marina.Ramps.Num(), 1)) return false;
	const FVector2D Head = 0.5 * (Lake.Marina.Ramps[0].In + Lake.Marina.Ramps[0].Out);
	constexpr int32 Res = 256;
	constexpr float Cell = 1.f;
	const FVector2D Origin(FMath::GridSnap(Head.X - 0.5 * Res * Cell, 16.0), FMath::GridSnap(Head.Y - 0.5 * Res * Cell, 16.0));
	TArray<float> Depth, Pixels;
	AWaterSurface::BuildShoreDepth(Lake, Lake.Terrain, Origin, Res, Cell, Depth);
	AWaterSurface::BuildShoreField(Depth, Res, Cell, Pixels);
	if (!TestEqual(TEXT("Four floats a cell"), Pixels.Num(), Res * Res * 4)) return false;
	int32 Land = 0, Shallow = 0, Aimed = 0, Bad = 0;
	bool bDepthKept = true;
	for (int32 I = 0; I < Res * Res; ++I)
	{
		const float D = Pixels[4 * I], T = Pixels[4 * I + 1], DirLen = FMath::Sqrt(FMath::Square(Pixels[4 * I + 2]) + FMath::Square(Pixels[4 * I + 3]));
		bDepthKept &= D == Depth[I];
		if (!FMath::IsFinite(T) || T < 0.f || T > FShoreTravel::FarSeconds || DirLen > 1.001f) ++Bad;
		if (D <= 0.f) { ++Land; if (T != 0.f) ++Bad; continue; }
		if (D < 1.f) { ++Shallow; if (DirLen > 0.99f) ++Aimed; }
	}
	AddInfo(FString::Printf(TEXT("Shore field at the ramp: %d land cells, %d under 1 m deep, %d of those with a direction"), Land, Shallow, Aimed));
	TestTrue(TEXT("The first channel is the depth, untouched"), bDepthKept);
	TestEqual(TEXT("No cell holds a bad time or direction"), Bad, 0);
	TestTrue(TEXT("The map has both land and shallows"), Land > 100 && Shallow > 100);
	TestTrue(TEXT("Nearly all the shallows know which way their waves travel"), Aimed > Shallow * 9 / 10);
	return true;
}

#endif

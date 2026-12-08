#include "Misc/AutomationTest.h"
#include "WetWorld.h"
#include "ShorePlants.h"

#if WITH_DEV_AUTOMATION_TESTS

// Wet world (docs/wet-world/, storm plan item 4). Tools/envloop/wet-world/check_wet_world.py runs the same timeline in
// Python from WetWorld.h's constants and holds the shader text to the numbers below.

namespace
{
	constexpr EAutomationTestFlags WetFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	Sailing::FGroundWetness RunWetness(Sailing::FGroundWetness W, double Seconds, double Rain, double WindMs = 5.0, double Daylight = 1.0)
	{
		const double Dt = 1.0 / 30.0;
		for (double T = 0.0; T < Seconds; T += Dt) W.Step(Dt, Rain, WindMs, Daylight);
		return W;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWetWorldTest, "SailingSim.Visual.WetWorld", WetFlags)
bool FSailingWetWorldTest::RunTest(const FString& Parameters)
{
	using Sailing::FGroundWetness;
	// A session that starts dry stays dry; one that starts in rain starts wet (no minute of dry land under a downpour).
	FGroundWetness Dry;
	Dry = RunWetness(Dry, 600.0, 0.0);
	TestEqual(TEXT("Dry stays dry"), Dry.Wet + Dry.Sheen + Dry.Soak, 0.0);
	FGroundWetness StartWet;
	StartWet.Step(1.0 / 30.0, 1.0, 5.0, 0.5);
	TestTrue(TEXT("A session that starts in a downpour starts soaked"), StartWet.Wet > 0.99 && StartWet.Sheen > 0.99 && StartWet.Soak > 0.99);

	// A shower arrives over dry ground: glossy within seconds, dark within a minute or so, puddles only after minutes.
	FGroundWetness W;
	W.Step(0.0, 0.0, 5.0, 1.0);
	W = RunWetness(W, 20.0, 1.0);
	TestTrue(TEXT("20 s of downpour: glossy"), W.Sheen > 0.75);
	TestTrue(TEXT("20 s of downpour: no puddles yet"), W.Soak < 0.01);
	W = RunWetness(W, 60.0, 1.0);
	TestTrue(TEXT("80 s of downpour: dark"), W.Wet > 0.75);
	W = RunWetness(W, 600.0, 1.0);
	TestTrue(TEXT("11 minutes of downpour: puddles"), W.Soak > 0.9);
	// Rain stops on a breezy afternoon: the gloss goes first, the dark next, the puddles last.
	const FGroundWetness After2 = RunWetness(W, 120.0, 0.0, 5.0, 1.0);
	TestTrue(TEXT("2 min after: the gloss is gone"), After2.Sheen < 0.1);
	TestTrue(TEXT("2 min after: still dark"), After2.Wet > 0.5);
	TestTrue(TEXT("2 min after: puddles still there"), After2.Soak > 0.5);
	TestTrue(TEXT("The ground is never less wet than its puddles"), After2.Wet >= After2.Soak);
	const FGroundWetness After20 = RunWetness(W, 1200.0, 0.0, 5.0, 1.0);
	TestTrue(TEXT("20 min after in sun and a breeze: dry again"), After20.Wet < 0.1 && After20.Soak < 0.3);
	// At night in still air it takes longer.
	const FGroundWetness Night20 = RunWetness(W, 1200.0, 0.0, 0.0, 0.0);
	TestTrue(TEXT("Drying is slower at night in still air"), Night20.Wet > After20.Wet + 0.2);
	// A drizzle wets but never pools.
	FGroundWetness Drizzle;
	Drizzle.Step(0.0, 0.0, 5.0, 1.0);
	Drizzle = RunWetness(Drizzle, 1800.0, FGroundWetness::PuddleRain * 0.6);
	TestTrue(TEXT("A long drizzle soaks the ground"), Drizzle.Wet > 0.9);
	TestEqual(TEXT("A drizzle never makes puddles"), Drizzle.Soak, 0.0);
	// Held (photo mode's world hold passes Dt 0): nothing changes.
	const FGroundWetness Held = RunWetness(W, 0.0, 0.0);
	TestEqual(TEXT("A held world holds its wetness"), Held.Wet, W.Wet);
	// Everything stays in 0..1 whatever it is fed.
	FGroundWetness Wild;
	Wild.Step(0.0, 5.0, 100.0, 3.0);
	Wild = RunWetness(Wild, 30.0, -2.0, -5.0, -1.0);
	TestTrue(TEXT("Wetness stays in range"), Wild.Wet >= 0.0 && Wild.Wet <= 1.0 && Wild.Sheen >= 0.0 && Wild.Sheen <= 1.0 && Wild.Soak >= 0.0 && Wild.Soak <= 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingBlownLeavesTest, "SailingSim.Visual.BlownLeaves", WetFlags)
bool FSailingBlownLeavesTest::RunTest(const FString& Parameters)
{
	using Sailing::FBlownLeaf;
	TestEqual(TEXT("No leaves below about 25 kn"), Sailing::BlownLeafShare(12.0), 0.0);
	TestTrue(TEXT("All of the budget by about 40 kn"), Sailing::BlownLeafShare(20.5) > 0.99);
	// A leaf torn off a tree 6 m up over the water in a 35 kn gale: it is carried downwind at nearly the wind's speed and
	// lands on the water within about 80 m to 200 m, then floats at a few percent of the wind and sinks.
	const double Wind = 18.0;
	const double Air[2] = { Wind, 0.0 };
	FBlownLeaf L;
	L.bAlive = true;
	L.Pos[2] = 6.0;
	L.SpinRate[1] = 4.0;
	const double Dt = 1.0 / 60.0;
	double MaxSpeed = 0.0, MaxZ = 0.0;
	int32 Steps = 0;
	while (L.bAlive && L.OnWater < 0.0 && Steps++ < 60 * 60)
	{
		L.Step(Dt, Air, Wind, 0.0, true);
		MaxSpeed = FMath::Max(MaxSpeed, L.Vel[0]);
		MaxZ = FMath::Max(MaxZ, L.Pos[2]);
		if (L.Pos[2] < -1e-9) { AddError(TEXT("A leaf went under the water's surface in the air")); break; }
	}
	TestTrue(TEXT("The leaf lands on the water"), L.OnWater >= 0.0);
	TestTrue(TEXT("It flies at nearly the wind's speed"), MaxSpeed > 0.9 * Wind && MaxSpeed <= Wind + 1e-6);
	TestTrue(TEXT("It lands 40 to 250 m downwind"), L.Pos[0] > 40.0 && L.Pos[0] < 250.0);
	TestTrue(TEXT("Gusts lift it but not far"), MaxZ < 15.0);
	const double Landed = L.Pos[0];
	for (int32 I = 0; I < 60 * 10; ++I) L.Step(Dt, Air, Wind, 0.0, true);
	TestTrue(TEXT("Afloat it drifts slowly downwind"), L.Pos[0] - Landed > 0.5 * FBlownLeaf::WaterDrift * Wind * 10.0 && L.Pos[0] - Landed < 2.0 * FBlownLeaf::WaterDrift * Wind * 10.0);
	TestEqual(TEXT("Afloat it lies on the water"), L.Pos[2], 0.0);
	TestEqual(TEXT("Afloat it is still drawn full size"), L.Scale(), 1.0);
	for (int32 I = 0; I < 60 * 30 && L.bAlive; ++I) L.Step(Dt, Air, Wind, 0.0, true);
	TestFalse(TEXT("It sinks after a while"), L.bAlive);
	TestEqual(TEXT("A sunk leaf is not drawn"), L.Scale(), 0.0);
	// Over land it skitters and is never pushed under the ground.
	FBlownLeaf G;
	G.bAlive = true;
	G.Pos[2] = 3.0;
	bool bUnder = false;
	for (int32 I = 0; I < 60 * 20 && G.bAlive; ++I) { G.Step(Dt, Air, Wind, 2.0, false); bUnder |= G.Pos[2] < 2.0 - 1e-9; }
	TestFalse(TEXT("Over land a leaf stays on or above the ground"), bUnder);
	TestTrue(TEXT("Over land it never counts as afloat"), G.OnWater < 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingGustTravelTest, "SailingSim.Visual.GustTravel", WetFlags)
bool FSailingGustTravelTest::RunTest(const FString& Parameters)
{
	using Sailing::FGustTravel;
	// The run grows at 0.8 U + 1 m/s and wraps inside [0, WrapM).
	FGustTravel G;
	G.Step(10.0, 10.0);
	TestTrue(TEXT("10 s at 10 m/s runs 90 m"), FMath::Abs(G.M - 90.0) < 1e-9);
	G.Step(10.0, 10.0);
	TestTrue(TEXT("the run wraps at 140 m"), FMath::Abs(G.M - 40.0) < 1e-9);
	// A change of wind changes how fast the waves run, not where they are: no jump at the change, even hours in.
	FGustTravel H;
	const double Dt = 1.0 / 60.0;
	for (int I = 0; I < 60 * 3600; ++I) H.Step(Dt, 8.0);
	const double Before = H.M;
	H.Step(Dt, 20.0);
	double Moved = H.M - Before;
	if (Moved < 0.0) Moved += FGustTravel::WrapM;
	TestTrue(TEXT("a puff an hour in moves the waves one frame's run, not a jump"), Moved > 0.0 && Moved < 0.5);
	TestTrue(TEXT("the run stays inside its wrap"), H.M >= 0.0 && H.M < FGustTravel::WrapM);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingShorePlantTwinsTest, "SailingSim.Visual.ShorePlantTwins", WetFlags)
bool FSailingShorePlantTwinsTest::RunTest(const FString& Parameters)
{
	// The names make_materials.py's build_shore_plants writes; keep them in step.
	TestEqual(TEXT("Reed twin"), SailingPlants::WindTwinPath(TEXT("MI_World_Reed")), FString(TEXT("/Game/World/MI_PlantWind_Reed.MI_PlantWind_Reed")));
	TestEqual(TEXT("Reed head twin"), SailingPlants::WindTwinPath(TEXT("MI_World_ReedHead")), FString(TEXT("/Game/World/MI_PlantWind_ReedHead.MI_PlantWind_ReedHead")));
	TestEqual(TEXT("Club grass twin"), SailingPlants::WindTwinPath(TEXT("MI_Shore_GrassMedium01")), FString(TEXT("/Game/World/Shore/MI_ShoreWind_GrassMedium01.MI_ShoreWind_GrassMedium01")));
	TestTrue(TEXT("Nothing else has a twin"), SailingPlants::WindTwinPath(TEXT("MI_World_Rock")).IsEmpty() && SailingPlants::WindTwinPath(TEXT("M_FarWeed")).IsEmpty());
	return true;
}

#endif

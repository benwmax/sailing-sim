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
	// Blown leaves, second design (docs/wet-world/blown-leaves.md): a gust's burst off the trees upwind, in a box round the camera.
	using Sailing::FLeafLook;
	using Sailing::FLeafPiece;
	const FLeafLook Def;
	TestEqual(TEXT("80 pieces at full burst by default (the storm thread's pick, W939L4 G4)"), Def.Count, 80);
	TestEqual(TEXT("24 cm by default"), Def.SizeCm, 24.0);
	// The ladder's one argument: any prefix, empty fields keep, values held to sane ranges.
	const FLeafLook L = FLeafLook::Parse("40,,12,20", Def);
	TestEqual(TEXT("count from the argument"), L.Count, 40);
	TestEqual(TEXT("an empty field keeps the box"), L.BoxM, Def.BoxM);
	TestEqual(TEXT("height from the argument"), L.HeightM, 12.0);
	TestEqual(TEXT("size from the argument"), L.SizeCm, 20.0);
	TestEqual(TEXT("unnamed fields keep their defaults"), L.SpeedShare, Def.SpeedShare);
	TestEqual(TEXT("a wild count is held to 1000"), FLeafLook::Parse("99999", Def).Count, 1000);
	TestTrue(TEXT("full wind stays above the gate"), FLeafLook::Parse("10,,,,,,,15,12", Def).WindFullMs > 15.0);

	// The burst: nothing in light air, nothing without trees upwind, a trickle between gusts, all of it in a gust's core.
	FLeafLook B = Def;
	B.Count = 80;
	TestEqual(TEXT("no burst below the wind's gate (18 kn)"), Sailing::LeafBurst(B.WindFromMs - 0.1, 50.0, 1.0, B), 0.0);
	TestEqual(TEXT("no burst with no trees within 200 m upwind"), Sailing::LeafBurst(20.0, B.TreeFarM + 1.0, 1.0, B), 0.0);
	TestTrue(TEXT("a full burst in a gust's core by trees in 25 kn"), Sailing::LeafBurst(B.WindFullMs, 80.0, 1.0, B) > 0.999);
	TestTrue(TEXT("a trickle between gusts"), FMath::Abs(Sailing::LeafBurst(B.WindFullMs, 80.0, 0.0, B) - B.Between) < 1e-9);
	TestTrue(TEXT("fades between 150 and 200 m from the trees"), Sailing::LeafBurst(B.WindFullMs, 175.0, 1.0, B) > 0.3 && Sailing::LeafBurst(B.WindFullMs, 175.0, 1.0, B) < 0.7);

	// The gust wave is the crowns' (wet_world.TREE_FLIP's flG, 70 m): in 0..1 and carried downwind by the run.
	double WMin = 1.0, WMax = 0.0;
	for (int32 I = 0; I < 200; ++I)
	{
		const double W = Sailing::LeafGustWave(I * 0.7, I * 0.3, 0.6, 0.8, 12.0);
		WMin = FMath::Min(WMin, W);
		WMax = FMath::Max(WMax, W);
	}
	TestTrue(TEXT("the wave spans 0..1"), WMin < 0.01 && WMax > 0.99 && WMin >= 0.0 && WMax <= 1.0);
	TestTrue(TEXT("the wave travels with the gusts' run"), FMath::Abs(Sailing::LeafGustWave(10.0 + 0.6 * 5.0, 4.0 + 0.8 * 5.0, 0.6, 0.8, 17.0) - Sailing::LeafGustWave(10.0, 4.0, 0.6, 0.8, 12.0)) < 1e-9);

	// A piece in 40 kn: it settles to about half the wind's speed, falls 1 to 2 m/s, flutters, and flashes as it turns.
	const double Wind = 20.0;
	const double Air[2] = { Wind, 0.0 };
	FLeafPiece P;
	P.bAlive = true;
	P.Pos[2] = 10.0;
	P.TurnRate = 6.2831853 * 4.5;
	const double Dt = 1.0 / 60.0;
	for (int32 I = 0; I < 120; ++I) P.Step(Dt, Air, 0.5);
	double SumVx = 0.0, MaxVy = 0.0;
	const double Z0 = P.Pos[2];
	int32 Flashes = 0;
	bool bPale = P.Pale() > 0.5;
	for (int32 I = 0; I < 120; ++I)
	{
		P.Step(Dt, Air, 0.5);
		SumVx += P.Vel[0];
		MaxVy = FMath::Max(MaxVy, FMath::Abs(P.Vel[1]));
		const bool bNow = P.Pale() > 0.5;
		Flashes += bNow != bPale ? 1 : 0;
		bPale = bNow;
	}
	const double MeanVx = SumVx / 120.0;
	TestTrue(TEXT("it flies at about half the wind's speed"), MeanVx > 0.45 * Wind && MeanVx < 0.55 * Wind);
	TestTrue(TEXT("it flutters across the wind"), MaxVy > 0.2 && MaxVy < 0.2 * Wind);
	const double FallRate = (Z0 - P.Pos[2]) / 2.0;
	TestTrue(TEXT("it falls about 1 to 2 m/s"), FallRate > 0.5 && FallRate < 2.5);
	TestTrue(TEXT("it flashes pale and dark twice a turn (4.5 turns a second)"), Flashes >= 14 && Flashes <= 22);
	TestTrue(TEXT("edge-on it is thin, never nothing"), P.Width() >= 0.3 && P.Width() <= 1.0);
	FLeafPiece Dead;
	Dead.Step(Dt, Air, 0.5);
	TestEqual(TEXT("a waiting slot does not move"), Dead.Pos[0], 0.0);

	// Drawn size: the real size near, the pixel floor far, then a fade; nothing in the lens.
	double S = 0.0, F = 0.0;
	const double Px = 0.001;   // 1 mrad: a 1920-wide view at about 90 deg
	Sailing::LeafDrawSize(0.16, 10.0, Px, 3.0, S, F);
	TestTrue(TEXT("16 cm at 10 m draws at its size, fully"), FMath::Abs(S - 0.16) < 1e-9 && F > 0.999);
	Sailing::LeafDrawSize(0.16, 80.0, Px, 3.0, S, F);
	TestTrue(TEXT("at 80 m the 3-pixel floor holds it and it fades"), FMath::Abs(S - 0.24) < 1e-9 && F > 0.4 && F < 0.6);
	Sailing::LeafDrawSize(0.16, 120.0, Px, 3.0, S, F);
	TestEqual(TEXT("gone by twice its size in the floor"), F, 0.0);
	Sailing::LeafDrawSize(0.16, 0.5, Px, 3.0, S, F);
	TestEqual(TEXT("nothing flaps in the lens"), F, 0.0);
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

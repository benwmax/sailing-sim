#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "LakeData.h"
#include "WaterLife.h"
#include "Wildlife.h"
#include <cmath>
#include <set>
#include <unordered_map>

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

// Wildlife Phase 2 (docs/wildlife-2/README.md): water life's logic, on the worlds' tables and a made-up round lake.
// scripts/wildlife-check.sh runs the same beside the birds on every world's real terrain.
namespace WaterLifeTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
	constexpr double LakeR = 3000.0;

	/** The birds' tests' round lake: 3 km across the middle, 7 m deep there, shoaling to 0.3 m at the shore. */
	FWildlifeWorld RoundLake()
	{
		FWildlifeWorld W;
		W.HeightAt = [](double N, double E)
		{
			const double R = FMath::Sqrt(N * N + E * E);
			return R < LakeR ? -(0.3 + 6.7 * (1.0 - R / LakeR)) : (R - LakeR) * 0.2;
		};
		return W;
	}

	FString TableJson(const TArray<FString>& Rows)
	{
		return FString::Printf(TEXT("{\"world\": \"Test\", \"water\": \"salt\", \"box\": [-95.0, 29.3, -94.8, 29.5], \"species\": [%s]}"),
			*FString::Join(Rows, TEXT(",")));
	}
	/** A water-life row in build_tables.py's shape, about all year. */
	FString Animal(const TCHAR* Id, const TCHAR* Kind, const TCHAR* Style, double SizeM, const TCHAR* Habitats, const TCHAR* Water = TEXT("salt"),
		const TCHAR* Months = TEXT("1,1,1,1,1,1,1,1,1,1,1,1"))
	{
		return FString::Printf(TEXT("{\"id\": \"%s\", \"name\": \"%s\", \"kind\": \"%s\", \"style\": \"%s\", \"size_m\": %g, ")
			TEXT("\"months\": [%s], \"habitats\": [%s], \"activity\": \"day\", \"group\": {\"typical\": 1, \"p90\": 1}, \"water\": \"%s\"}"),
			Id, Id, Kind, Style, SizeM, Months, Habitats, Water);
	}
	FString Gull()
	{
		return TEXT("{\"id\": \"gull\", \"name\": \"gull\", \"kind\": \"bird\", \"style\": \"flap_hang\", \"size_m\": 1.2, ")
			TEXT("\"months\": [1,1,1,1,1,1,1,1,1,1,1,1], \"habitats\": [\"open_water\"], \"activity\": \"day\", ")
			TEXT("\"group\": {\"typical\": 6, \"p90\": 20}, \"water\": \"any\"}");
	}
	bool LoadTable(const FString& Json, FWildlifeTable& Out, FAutomationTestBase& Test)
	{
		std::string Err;
		const bool bOk = Out.LoadText(TCHAR_TO_UTF8(*Json), &Err);
		if (!bOk) Test.AddError(FString::Printf(TEXT("table: %s"), UTF8_TO_TCHAR(Err.c_str())));
		return bOk;
	}
	FWildlifeConditions Morning(int32 Month = 7)
	{
		FWildlifeConditions C;
		C.Month = Month;
		C.LocalHour = 9.0;
		C.SunElevationDeg = 35.0;
		C.WindKn = 6.0;
		return C;
	}
	FBirdObservers At(double N, double E, double HeadingRad = 0.0, double SpeedMs = 0.0)
	{
		FBirdObservers O;
		O.CamNorth = N; O.CamEast = E; O.CamUp = 3.0;
		FBirdObservers::FBoat B;
		B.North = N; B.East = E; B.HeadingRad = HeadingRad; B.SpeedMs = SpeedMs; B.bPlayer = true;
		O.Boats.push_back(B);
		return O;
	}
	double LakeHeight(double N, double E) { return RoundLake().HeightAt(N, E); }
}

// Every world's table gives water life its rows: fish, turtles, sharks and rays with styles the logic knows, fresh water only
// on the lake, and a profile with a rate and a seeing range for each.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterLifeTablesTest, "SailingSim.Wildlife.WaterTables", WaterLifeTestsLocal::Flags)
bool FSailingWaterLifeTablesTest::RunTest(const FString&)
{
	for (const TCHAR* World : { TEXT("RayHubbard"), TEXT("GalvestonBay"), TEXT("GulfPassage"), TEXT("Marseille"), TEXT("TexasCoast") })
	{
		FString Text;
		if (!TestTrue(FString::Printf(TEXT("%s.wildlife.json is staged"), World),
			FFileHelper::LoadFileToString(Text, *(FLakeData::DefaultDirectory() / FString(World) + TEXT(".wildlife.json"))))) continue;
		FWildlifeTable T;
		if (!WaterLifeTestsLocal::LoadTable(Text, T, *this)) continue;
		TestTrue(FString::Printf(TEXT("%s has water life"), World), T.WaterLife.size() >= 3);
		TestTrue(FString::Printf(TEXT("%s: dolphins and whales wait for Phases 3 and 4"), World), T.OtherAnimals >= int(T.WaterLife.size()));
		bool bTurtle = false;
		for (const FWaterAnimal& A : T.WaterLife)
		{
			const FString Id = UTF8_TO_TCHAR(A.Id.c_str());
			TestTrue(FString::Printf(TEXT("%s %s is a fish, turtle, shark or ray"), World, *Id),
				A.Kind == "fish" || A.Kind == "turtle" || A.Kind == "shark" || A.Kind == "ray");
			double Sum = 0.0;
			for (double M : A.Months) Sum += M;
			TestTrue(FString::Printf(TEXT("%s %s is about some months"), World, *Id), Sum > 0.0);
			const FWaterProfile P = WaterProfileFor(A);
			TestTrue(FString::Printf(TEXT("%s %s has a rate and a range"), World, *Id), P.EventsPerKm2Hour > 0.0 && P.SeeM >= 200.0 && P.SeeM <= FWaterLife::FarM);
			bTurtle |= A.Style == EWaterStyle::Head;
			if (FString(World) == TEXT("RayHubbard"))
			{
				TestTrue(FString::Printf(TEXT("only fresh-water life on the lake (%s)"), *Id), A.Water == "fresh");
				TestTrue(FString::Printf(TEXT("no shark or ray on the lake (%s)"), *Id), A.Kind != "shark" && A.Kind != "ray");
			}
			if (A.Kind == "shark" || A.Kind == "ray") TestTrue(FString::Printf(TEXT("%s %s is rare and slow to show"), World, *Id), A.bRare && P.EventsPerKm2Hour < 1.0);
		}
		TestTrue(FString::Printf(TEXT("%s has turtles"), World), bTurtle);
	}
	EWaterStyle S;
	TestFalse(TEXT("pods are Phase 3's"), WaterStyleFromKey("pod", S));
	TestFalse(TEXT("whales are Phase 4's"), WaterStyleFromKey("whale", S));
	TestTrue(TEXT("jumper"), WaterStyleFromKey("jumper", S) && S == EWaterStyle::Jumper);
	const FWaterLifeBudget Low = WaterLifeBudgetForTier(0), Ultra = WaterLifeBudgetForTier(3);
	TestTrue(TEXT("Ultra draws more than Low"), Ultra.Bodies > Low.Bodies && Ultra.Rings > Low.Rings && Low.Bodies > 0);
	return true;
}

// Mullet jump at the table's rate, two or three times in a row, rise no higher than a metre, land in the water, and leave an
// exit and an entry splash with rings; a jump keeps its key from leaving the water to going back in.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterLifeJumpsTest, "SailingSim.Wildlife.WaterJumps", WaterLifeTestsLocal::Flags)
bool FSailingWaterLifeJumpsTest::RunTest(const FString&)
{
	using namespace WaterLifeTestsLocal;
	FWildlifeTable T;
	if (!LoadTable(TableJson({ Animal(TEXT("striped_mullet"), TEXT("fish"), TEXT("jumper"), 0.4, TEXT("\"shallows\", \"open_water\"")) }), T, *this)) return false;
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	FWaterLife W;
	W.Reset(T, 3);
	W.SetBudget(WaterLifeBudgetForTier(3));
	W.SetHeightAt(&LakeHeight);
	const FWildlifeConditions C = Morning();
	const FBirdObservers Obs = At(LakeR - 1500.0, 0.0);
	const double PerHour = W.ExpectedPerHour(0, C, Map, Obs.CamNorth, Obs.CamEast);
	TestTrue(FString::Printf(TEXT("mullet are about on a summer morning (%.0f runs an hour)"), PerHour), PerHour > 100.0);
	const double Dt = 1.0 / 30.0;
	const int32 Frames = 30 * 60 * 10;
	double MaxUp = 0.0;
	int32 Exits = 0, Entries = 0, Ashore = 0, Bodies = 0, KeysChanged = 0;
	std::unordered_map<uint64_t, double> LastUp;
	for (int32 K = 0; K < Frames; ++K)
	{
		W.Update(Dt, C, Obs, Map);
		for (const FWaterSplash& S : W.Splashes())
		{
			Exits += S.Kind == ESplashKind::Exit;
			Entries += S.Kind == ESplashKind::Entry || S.Kind == ESplashKind::Flop;
			Ashore += LakeHeight(S.North, S.East) > 0.0;
		}
		for (const FWaterLifeDraw& D : W.Draw())
		{
			++Bodies;
			MaxUp = FMath::Max(MaxUp, D.Up);
			TestTrue(TEXT("a jumping mullet is a fish in the air"), D.Shape == EWaterShape::Fish);
			// the body's height follows one parabola per key: a key never jumps from near the water to high up between frames
			auto It = LastUp.find(D.Key);
			if (It != LastUp.end() && FMath::Abs(D.Up - It->second) > 0.3) ++KeysChanged;
			LastUp[D.Key] = D.Up;
		}
	}
	const FWaterLife::FStats& St = W.Stats();
	const double Want = PerHour * Frames * Dt / 3600.0;
	TestTrue(FString::Printf(TEXT("runs follow the rate (%d, expected %.0f)"), St.Started, Want), FMath::Abs(St.Started - Want) <= FMath::Max(4.0 * FMath::Sqrt(Want) + 2.0, 0.35 * Want));
	TestTrue(FString::Printf(TEXT("one to three jumps a run (%d jumps in %d runs)"), St.Jumps, St.Started), St.Jumps >= St.Started && St.Jumps <= 3 * St.Started);
	TestTrue(FString::Printf(TEXT("no higher than a metre (%.2f m)"), MaxUp), MaxUp <= 1.0 + 1e-6 && MaxUp > 0.2);
	TestTrue(TEXT("every jump leaves the water and goes back in"), FMath::Abs(Exits - Entries) <= 3 && Exits > 0);
	TestEqual(TEXT("no splash on dry land"), Ashore, 0);
	TestTrue(TEXT("jumps were drawn"), Bodies > 0);
	TestEqual(TEXT("a key is one fish's jump"), KeysChanged, 0);
	return true;
}

// Out of season, at night or in a breeze there is little to see; the same seed gives the same water.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterLifeWhenTest, "SailingSim.Wildlife.WaterWhen", WaterLifeTestsLocal::Flags)
bool FSailingWaterLifeWhenTest::RunTest(const FString&)
{
	using namespace WaterLifeTestsLocal;
	FWildlifeTable T;
	if (!LoadTable(TableJson({ Animal(TEXT("striped_mullet"), TEXT("fish"), TEXT("jumper"), 0.4, TEXT("\"open_water\"")),
		Animal(TEXT("summer_school"), TEXT("fish"), TEXT("school"), 0.15, TEXT("\"open_water\""), TEXT("salt"), TEXT("0,0,0,0,0,1,1,1,0,0,0,0")) }), T, *this)) return false;
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	FWaterLife W;
	W.Reset(T, 5);
	const FBirdObservers Obs = At(0.0, 0.0);
	const FWildlifeConditions Day = Morning(7);
	FWildlifeConditions Winter = Day;
	Winter.Month = 1;
	TestTrue(TEXT("a summer school in summer"), W.ExpectedPerHour(1, Day, Map, 0.0, 0.0) > 1.0);
	TestEqual(TEXT("and none in January"), W.ExpectedPerHour(1, Winter, Map, 0.0, 0.0), 0.0);
	FWildlifeConditions Night = Day;
	Night.LocalHour = 2.0;
	Night.SunElevationDeg = -40.0;
	TestTrue(TEXT("hardly any jumps seen at night"), W.ExpectedPerHour(0, Night, Map, 0.0, 0.0) < 0.05 * W.ExpectedPerHour(0, Day, Map, 0.0, 0.0));
	FWildlifeConditions Dusk = Day;
	Dusk.LocalHour = 19.5;
	Dusk.SunElevationDeg = 4.0;
	TestTrue(TEXT("more at dusk than mid-morning"), W.ExpectedPerHour(0, Dusk, Map, 0.0, 0.0) > W.ExpectedPerHour(0, Day, Map, 0.0, 0.0));
	FWildlifeConditions Breeze = Day;
	Breeze.WindKn = 22.0;
	TestTrue(TEXT("a 22 kn chop hides the jumps"), W.ExpectedPerHour(0, Breeze, Map, 0.0, 0.0) < 0.1 * W.ExpectedPerHour(0, Day, Map, 0.0, 0.0));
	TestTrue(TEXT("a boil still shows in it (its birds do)"), W.ExpectedPerHour(1, Breeze, Map, 0.0, 0.0) >= 0.15 * W.ExpectedPerHour(1, Day, Map, 0.0, 0.0));
	FWildlifeConditions Rain = Day;
	Rain.RainMmH = 6.0;
	TestTrue(TEXT("rain hides most"), W.ExpectedPerHour(0, Rain, Map, 0.0, 0.0) < 0.4 * W.ExpectedPerHour(0, Day, Map, 0.0, 0.0));
	// the same seed, the same splashes
	FWaterLife A, B;
	A.Reset(T, 9);
	B.Reset(T, 9);
	bool bSame = true;
	for (int32 K = 0; K < 30 * 120; ++K)
	{
		A.Update(1.0 / 30.0, Day, Obs, Map);
		B.Update(1.0 / 30.0, Day, Obs, Map);
		if (A.Splashes().size() != B.Splashes().size()) { bSame = false; break; }
		for (size_t I = 0; I < A.Splashes().size(); ++I)
			bSame &= A.Splashes()[I].North == B.Splashes()[I].North && A.Splashes()[I].East == B.Splashes()[I].East;
	}
	TestTrue(TEXT("repeatable"), bSame && A.Stats().Started > 0);
	return true;
}

// A boat run through a boil scatters it (a last flurry away from her, then gone), fins and turtles go down for a boat, and
// bait scatters off the bow in the shallows.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterLifeReactionsTest, "SailingSim.Wildlife.WaterReactions", WaterLifeTestsLocal::Flags)
bool FSailingWaterLifeReactionsTest::RunTest(const FString&)
{
	using namespace WaterLifeTestsLocal;
	FWildlifeTable T;
	if (!LoadTable(TableJson({ Animal(TEXT("menhaden_anchovy"), TEXT("fish"), TEXT("school"), 0.15, TEXT("\"open_water\", \"shallows\"")),
		Animal(TEXT("sea_turtles"), TEXT("turtle"), TEXT("head"), 0.8, TEXT("\"open_water\"")),
		Animal(TEXT("gulf_sharks"), TEXT("shark"), TEXT("fin"), 1.6, TEXT("\"open_water\"")) }), T, *this)) return false;
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	FWaterLife W;
	W.Reset(T, 21);
	W.SetDensityScale(200.0);   // plenty of everything round a moored camera
	W.SetHeightAt(&LakeHeight);
	const FWildlifeConditions C = Morning();
	const double Dt = 1.0 / 30.0;
	FBirdObservers Obs = At(0.0, 0.0);
	Obs.Boats.clear();
	int32 Fins = 0, Heads = 0, Shells = 0, MaxFeeds = 0;
	for (int32 K = 0; K < 30 * 300; ++K)
	{
		W.Update(Dt, C, Obs, Map);
		MaxFeeds = FMath::Max(MaxFeeds, int32(W.Feeds().size()));
		for (const FWaterLifeDraw& D : W.Draw())
		{
			Fins += D.Shape == EWaterShape::Fin;
			Heads += D.Shape == EWaterShape::Head;
			Shells += D.Shape == EWaterShape::Shell;
			if (D.Shape == EWaterShape::Fin) TestTrue(TEXT("a blacktip's fin stands no more than 0.3 m"), D.Up <= 0.3);
		}
	}
	TestTrue(TEXT("fins were drawn"), Fins > 0);
	TestTrue(TEXT("a sea turtle shows its shell with its head"), Heads > 0 && Shells > 0);
	TestTrue(TEXT("nervous water draws birds (feeding spots)"), MaxFeeds > 0);
	// now a boat at 3 m/s criss-crossing the lake's middle
	FBirdObservers Sail = At(0.0, 0.0, 0.3, 3.0);
	for (int32 K = 0; K < 30 * 600; ++K)
	{
		FBirdObservers::FBoat& B = Sail.Boats[0];
		B.North += B.SpeedMs * FMath::Cos(B.HeadingRad) * Dt;
		B.East += B.SpeedMs * FMath::Sin(B.HeadingRad) * Dt;
		if (FMath::Sqrt(B.North * B.North + B.East * B.East) > 1000.0) B.HeadingRad += 2.5;
		Sail.CamNorth = B.North; Sail.CamEast = B.East;
		W.Update(Dt, C, Sail, Map);
		for (const FWaterLifeDraw& D : W.Draw())
		{
			const double Off = FMath::Sqrt(FMath::Square(D.North - B.North) + FMath::Square(D.East - B.East));
			if (D.Shape == EWaterShape::Head) TestTrue(TEXT("no turtle head stays up within 15 m of a moving boat"), Off > 15.0 || D.Up < 0.12);
		}
	}
	// Whether the criss-cross passes close to a fin, a head or a boil is chance (the Windows build's last-bit sin and cos put
	// a different sea on her track), so she is then steered at one of each in turn: put 5 m short of it, coming straight on
	// at 3 m/s. A fin or head on its way down already, or a boil already scattered, is passed over for the next.
	enum ETarget : int32 { TargetFin, TargetHead, TargetBoil, TargetCount };
	const TCHAR* Went[TargetCount] = { TEXT("a fin went down for her"), TEXT("a turtle's head went down for her"),
		TEXT("a boil scattered for her") };
	FBirdObservers Steer = At(0.0, 0.0, 0.0, 0.0);
	for (int32 Target = 0; Target < TargetCount; ++Target)
	{
		bool bWent = false;
		for (int32 K = 0; K < 30 * 600 && !bWent; ++K)
		{
			bool bFound = false;
			double TN = 0.0, TE = 0.0;
			if (Target == TargetBoil)
			{
				if (!W.Feeds().empty())
				{
					const FFeedingSpot& S = W.Feeds().front();
					TN = S.North; TE = S.East; bFound = true;
				}
			}
			else
			{
				const EWaterShape Want = Target == TargetFin ? EWaterShape::Fin : EWaterShape::Head;
				for (const FWaterLifeDraw& D : W.Draw())
					if (D.Shape == Want) { TN = D.North; TE = D.East; bFound = true; break; }
			}
			FBirdObservers::FBoat& B = Steer.Boats[0];
			if (bFound) { B.North = TN - 5.0; B.East = TE; B.HeadingRad = 0.0; B.SpeedMs = 3.0; }
			else B.SpeedMs = 0.0;   // lying still where she was until one shows
			Steer.CamNorth = B.North; Steer.CamEast = B.East;
			const FWaterLife::FStats Before = W.Stats();
			W.Update(Dt, C, Steer, Map);
			const FWaterLife::FStats& After = W.Stats();
			bWent = bFound && (Target == TargetFin ? After.FinsDived > Before.FinsDived
				: Target == TargetHead ? After.HeadsDived > Before.HeadsDived : After.Scattered > Before.Scattered);
		}
		TestTrue(Went[Target], bWent);
	}
	return true;
}

// Feeding fish pull passing gulls in: they go to the boil, wheel low over it and dip into it, and leave when it goes down.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterLifeFeedsTest, "SailingSim.Wildlife.WaterFeeds", WaterLifeTestsLocal::Flags)
bool FSailingWaterLifeFeedsTest::RunTest(const FString&)
{
	using namespace WaterLifeTestsLocal;
	FWildlifeTable T;
	if (!LoadTable(TableJson({ Gull() }), T, *this)) return false;
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	FBirdFlocks Flocks;
	Flocks.Reset(T, 13);
	Flocks.SetDensityScale(3.0);
	const FWildlifeConditions C = Morning();
	FBirdObservers Obs = At(0.0, 0.0);
	Obs.Boats.clear();
	FFeedingSpot Spot;
	Spot.North = 300.0; Spot.East = 200.0; Spot.RadiusM = 15.0; Spot.Intensity = 1.0; Spot.Id = 77;
	const std::vector<FFeedingSpot> Spots = { Spot };
	const double Dt = 1.0 / 30.0;
	int32 MaxFeeding = 0, Plunges = 0, NearSpot = 0;
	for (int32 K = 0; K < 30 * 300; ++K)
	{
		Flocks.SetFeedingSpots(Spots);
		Flocks.Update(Dt, C, Obs, Map);
		MaxFeeding = FMath::Max(MaxFeeding, Flocks.Stats().Feeding);
		for (const FBirdSplash& S : Flocks.Splashes()) Plunges += S.bPlunge && FMath::Sqrt(FMath::Square(S.North - Spot.North) + FMath::Square(S.East - Spot.East)) < 80.0;
		if (K == 30 * 299)
			for (const FBirdDraw& D : Flocks.Draw())
				NearSpot += FMath::Sqrt(FMath::Square(D.North - Spot.North) + FMath::Square(D.East - Spot.East)) < 80.0;
	}
	TestTrue(FString::Printf(TEXT("gulls went to the fish (%d joins)"), Flocks.Stats().FeedJoins), Flocks.Stats().FeedJoins > 0);
	TestTrue(TEXT("and wheeled over them"), MaxFeeding > 0 && NearSpot > 0);
	TestTrue(FString::Printf(TEXT("and dipped into them (%d)"), Plunges), Plunges > 0);
	// a boat sails up and lies to on the fish (#867's boats, Bean Dec 2: birds flew through the sails): the wheeling flocks
	// break off for her and leave those fish to her, and no bird flies through her
	{
		const int32 TurnsBefore = Flocks.Stats().BoatTurns;
		int32 Inside = 0, LatePlunges = 0, LateAround = 0, FeedingLate = 0;
		for (int32 K = 0; K < 30 * 150; ++K)
		{
			const double Time = K * Dt;
			const double Run = FMath::Min(Time * 3.0, 300.0);   // from 300 m south at 3 m/s, there at 100 s
			const FBirdObservers B = At(Spot.North - 300.0 + Run, Spot.East, 0.0, Run < 300.0 ? 3.0 : 0.0);
			const FBirdObservers::FBoat& Boat = B.Boats[0];
			Flocks.SetFeedingSpots(Spots);
			Flocks.Update(Dt, C, B, Map);
			for (const FBirdDraw& D : Flocks.Draw())
			{
				double ON = 0.0, OE = 0.0;
				const double Side = BoatSideClearance(Boat, D.North, D.East, ON, OE);
				Inside += D.Up < Boat.TopM && Side < 0.0;
				if (Time > 120.0) LateAround += Side < 60.0;
			}
			if (Time > 120.0)
			{
				FeedingLate = FMath::Max(FeedingLate, Flocks.Stats().Feeding);
				for (const FBirdSplash& S : Flocks.Splashes()) LatePlunges += S.bPlunge && FMath::Sqrt(FMath::Square(S.North - Boat.North) + FMath::Square(S.East - Boat.East)) < 15.0;
			}
		}
		const int32 Turns = Flocks.Stats().BoatTurns - TurnsBefore;
		AddInfo(FString::Printf(TEXT("boat on the fish: %d turns, %d inside; last 30 s: %d bird frames within 60 m of her, %d dives by her, %d flocks feeding"),
			Turns, Inside, LateAround, LatePlunges, FeedingLate));
		TestTrue(FString::Printf(TEXT("a boat sailing into the wheeling gulls breaks them up (%d turns)"), Turns), Turns > 0);
		TestEqual(TEXT("no gull flies through her"), Inside, 0);
		TestEqual(TEXT("lying on the fish, no gull dives beside her"), LatePlunges, 0);
		// (they used to wheel straight back to the fish and break off again, round and round her: thousands of bird frames)
		TestTrue(FString::Printf(TEXT("they leave those fish to her (%d bird frames within 60 m in her last 30 s)"), LateAround), LateAround < 1000);
	}
	// the fish go down: the gulls move on
	for (int32 K = 0; K < 30 * 60; ++K)
	{
		Flocks.SetFeedingSpots({});
		Flocks.Update(Dt, C, Obs, Map);
	}
	TestEqual(TEXT("none left feeding once the fish went down"), Flocks.Stats().Feeding, 0);
	return true;
}

// Bodies and rings stay inside the tier's budget, the ones in view first; rings spread and fade.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterLifeBudgetTest, "SailingSim.Wildlife.WaterBudget", WaterLifeTestsLocal::Flags)
bool FSailingWaterLifeBudgetTest::RunTest(const FString&)
{
	using namespace WaterLifeTestsLocal;
	FWildlifeTable T;
	if (!LoadTable(TableJson({ Animal(TEXT("striped_mullet"), TEXT("fish"), TEXT("jumper"), 0.4, TEXT("\"open_water\"")),
		Animal(TEXT("jack_mackerel"), TEXT("fish"), TEXT("school"), 0.6, TEXT("\"open_water\"")) }), T, *this)) return false;
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	const FWaterLifeBudget Budget = WaterLifeBudgetForTier(0);
	FWaterLife W;
	W.Reset(T, 31);
	W.SetBudget(Budget);
	W.SetDensityScale(20.0);
	FBirdObservers Obs = At(0.0, 0.0);
	Obs.bHasView = true;
	Obs.ViewNorth = 1.0; Obs.ViewEast = 0.0; Obs.ViewUp = 0.0;
	Obs.ViewCosHalf = FMath::Cos(FMath::DegreesToRadians(50.0));
	const FWildlifeConditions C = Morning();
	int32 Over = 0, OutOfViewFirst = 0;
	double LastR = 0.0;
	uint64 Followed = 0;
	bool bGrew = true;
	for (int32 K = 0; K < 30 * 180; ++K)
	{
		W.Update(1.0 / 30.0, C, Obs, Map);
		Over += int32(W.Draw().size()) > Budget.Bodies || int32(W.Rings().size()) > Budget.Rings;
		// in view first: out of view a body ranks as if ViewOutsideWeight times farther, nearest first
		float LastRank = 0.0f;
		for (const FWaterLifeDraw& D : W.Draw())
		{
			const float Rank = D.DistanceM * float(D.bInView ? 1.0 : FWaterLife::ViewOutsideWeight);
			if (Rank < LastRank) { ++OutOfViewFirst; break; }
			LastRank = Rank;
		}
		// follow one ring: it spreads
		bool bFound = false;
		for (const FWaterRing& R : W.Rings())
		{
			if (Followed == 0) { Followed = R.Key; LastR = R.RadiusM; bFound = true; break; }
			if (R.Key == Followed) { bGrew &= R.RadiusM >= LastR; LastR = R.RadiusM; bFound = true; break; }
		}
		if (!bFound) Followed = 0;
	}
	TestEqual(TEXT("within the budget every frame"), Over, 0);
	TestEqual(TEXT("in view first"), OutOfViewFirst, 0);
	TestTrue(TEXT("a ring spreads"), bGrew);
	// a 25 kn chop: no rings
	FWildlifeConditions Windy = C;
	Windy.WindKn = 25.0;
	FWaterLife Wind;
	Wind.Reset(T, 31);
	Wind.SetDensityScale(20.0);
	int32 Rings = 0;
	for (int32 K = 0; K < 30 * 60; ++K) { Wind.Update(1.0 / 30.0, Windy, Obs, Map); Rings += int32(Wind.Rings().size()); }
	TestEqual(TEXT("no rings in a 25 kn chop"), Rings, 0);
	return true;
}

#endif

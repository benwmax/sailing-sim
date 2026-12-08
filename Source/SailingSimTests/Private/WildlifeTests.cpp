#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "LakeData.h"
#include "Wildlife.h"
#include <cmath>
#include <unordered_map>
#include <utility>

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

// Wildlife Phase 1 (docs/wildlife-1/README.md): the distant birds' logic, on the worlds' tables and a made-up round lake.
// scripts/wildlife-check.sh runs the same on every world's real terrain.
namespace WildlifeTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
	constexpr double LakeR = 3000.0;   // the made-up lake's shore

	/** A round lake of radius 3 km round the origin: 7 m deep in the middle, shoaling to the shore, land climbing 0.2 m a metre. */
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

	/** A table in build_tables.py's shape with the given bird rows (JSON objects). */
	FString TableJson(const TArray<FString>& Rows)
	{
		return FString::Printf(TEXT("{\"world\": \"Test\", \"water\": \"fresh\", \"box\": [-96.6, 32.8, -96.5, 32.9], \"species\": [%s]}"),
			*FString::Join(Rows, TEXT(",")));
	}
	FString Bird(const TCHAR* Id, const TCHAR* Style, const TCHAR* Habitats, int32 Typical, int32 P90, double FlushM = 0.0)
	{
		return FString::Printf(TEXT("{\"id\": \"%s\", \"name\": \"%s\", \"kind\": \"bird\", \"style\": \"%s\", \"size_m\": 1.2, \"flush_m\": %g, ")
			TEXT("\"months\": [1,1,1,1,1,1,1,1,1,1,1,1], \"habitats\": [%s], \"activity\": \"day\", \"group\": {\"typical\": %d, \"p90\": %d}, ")
			TEXT("\"water\": \"any\"}"), Id, Id, Style, FlushM, Habitats, Typical, P90);
	}
	bool LoadTable(const FString& Json, FWildlifeTable& Out, FAutomationTestBase& Test)
	{
		std::string Err;
		const bool bOk = Out.LoadText(TCHAR_TO_UTF8(*Json), &Err);
		if (!bOk) Test.AddError(FString::Printf(TEXT("table: %s"), UTF8_TO_TCHAR(Err.c_str())));
		return bOk;
	}
	FWildlifeConditions Noon(int32 Month = 6)
	{
		FWildlifeConditions C;
		C.Month = Month;
		C.LocalHour = 12.0;
		C.SunElevationDeg = 60.0;
		C.WindKn = 8.0;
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
	bool Airborne(const FBirdDraw& D)
	{
		return D.State != EBirdState::OnWater && D.State != EBirdState::Standing && D.State != EBirdState::Diving &&
			D.State != EBirdState::Landing && D.State != EBirdState::TakingOff;
	}
}

// Every world's table loads, has birds with seasons and groups, and keeps sea birds off the lake.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifeTablesTest, "SailingSim.Wildlife.Tables", WildlifeTestsLocal::Flags)
bool FSailingWildlifeTablesTest::RunTest(const FString&)
{
	for (const TCHAR* World : { TEXT("RayHubbard"), TEXT("GalvestonBay"), TEXT("GulfPassage"), TEXT("Marseille"), TEXT("TexasCoast") })
	{
		FString Text;
		if (!TestTrue(FString::Printf(TEXT("%s.wildlife.json is staged"), World),
			FFileHelper::LoadFileToString(Text, *(FLakeData::DefaultDirectory() / FString(World) + TEXT(".wildlife.json"))))) continue;
		FWildlifeTable T;
		if (!WildlifeTestsLocal::LoadTable(Text, T, *this)) continue;
		TestTrue(FString::Printf(TEXT("%s has birds"), World), T.Birds.size() >= 5);
		TestTrue(FString::Printf(TEXT("%s has other animals for later phases"), World), T.OtherAnimals > 0);
		for (const FWildBird& B : T.Birds)
		{
			double Sum = 0.0;
			for (double M : B.Months) Sum += M;
			TestTrue(FString::Printf(TEXT("%s %s is about some months"), World, UTF8_TO_TCHAR(B.Id.c_str())), Sum > 0.0);
			TestTrue(FString::Printf(TEXT("%s %s has a group size"), World, UTF8_TO_TCHAR(B.Id.c_str())), B.GroupTypical >= 1 && B.GroupP90 >= B.GroupTypical);
			TestTrue(FString::Printf(TEXT("%s %s has a wingspan"), World, UTF8_TO_TCHAR(B.Id.c_str())), B.SizeM > 0.1 && B.SizeM < 3.0);
			bool bListed = false;
			BirdLookFor(B.Id, B.Style, &bListed);
			TestTrue(FString::Printf(TEXT("%s %s has its own plumage (BirdLookFor)"), World, UTF8_TO_TCHAR(B.Id.c_str())), bListed);
			if (FString(World) == TEXT("RayHubbard"))
				TestFalse(FString::Printf(TEXT("no salt-water bird on the lake (%s)"), UTF8_TO_TCHAR(B.Id.c_str())), B.Water == "salt");
		}
	}
	return true;
}

// The habitat map tells open water, the channel, offshore water, shallows, the shore and cliffs apart.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifeHabitatsTest, "SailingSim.Wildlife.Habitats", WildlifeTestsLocal::Flags)
bool FSailingWildlifeHabitatsTest::RunTest(const FString&)
{
	using namespace WildlifeTestsLocal;
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0, 4000.0, 50.0);
	TestTrue(TEXT("built"), Map.IsBuilt());
	const uint32 Middle = Map.BitsAt(0.0, 0.0);
	TestTrue(TEXT("the middle is open water, deep enough for the channel, and offshore"),
		(Middle & HabOpenWater) && (Middle & HabChannel) && (Middle & HabOffshore));
	const uint32 Edge = Map.BitsAt(LakeR - 60.0, 0.0);
	TestTrue(TEXT("just inside the shore: shallows on the shore"), (Edge & HabShallows) && (Edge & HabShore) && !(Edge & HabOffshore));
	const uint32 Bank = Map.BitsAt(0.0, LakeR + 100.0);
	TestTrue(TEXT("the bank is shore, not water"), (Bank & HabShore) && !(Bank & (HabOpenWater | HabShallows)));
	TestTrue(TEXT("the bank 200 m back, 40 m up, is a cliff"), (Map.BitsAt(0.0, -(LakeR + 200.0)) & HabCliffs) != 0);
	TestTrue(TEXT("far inland is neither shore nor cliff"), (Map.BitsAt(LakeR + 800.0, 0.0) & (HabShore | HabCliffs)) == 0);
	TestTrue(TEXT("the sky is everywhere"), (Map.BitsAt(LakeR + 800.0, 0.0) & HabSky) != 0);
	TestTrue(TEXT("flight clears the land: the cell's top is at least its ground"), Map.TopAt(LakeR + 500.0, 0.0) >= Map.HeightAt(LakeR + 500.0, 0.0));
	const double Area = Map.AreaKm2(HabOpenWater, 0.0, 0.0, 2000.0);
	TestTrue(TEXT("a 2 km disc in the middle is all open water (12.6 km^2)"), FMath::Abs(Area - 12.566) < 0.4);
	std::vector<std::pair<uint32_t, double>> H;
	Map.Histogram(0.0, 0.0, 2000.0, H);
	TestTrue(TEXT("the histogram's areas add up the same"), FMath::Abs(FWildlifeHabitatMap::AreaOf(HabOpenWater, H) - Area) < 1e-6);
	TestEqual(TEXT("no habitat words: open water"), HabitatBits({}), uint32(HabOpenWater));
	TestEqual(TEXT("habitat words"), HabitatBits({ "beach", "marina", "cliffs", "unknown" }), uint32(HabShore | HabHarbour | HabCliffs));
	return true;
}

// When the birds are about: none at night for day birds, thermals only round midday, rain and gales thin them out.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifeDayTest, "SailingSim.Wildlife.Day", WildlifeTestsLocal::Flags)
bool FSailingWildlifeDayTest::RunTest(const FString&)
{
	TestTrue(TEXT("day birds at noon"), ActivityAt("day", 12.0, 60.0) > 0.95);
	TestTrue(TEXT("day birds at night"), ActivityAt("day", 2.0, -30.0) < 0.05);
	TestTrue(TEXT("dawn and dusk birds busiest at dusk"), ActivityAt("dawn_dusk", 19.5, 3.0) > ActivityAt("dawn_dusk", 12.0, 60.0));
	TestTrue(TEXT("no thermals at 8 am"), ActivityAt("midday_soaring", 8.0, 25.0) < 0.2);
	TestTrue(TEXT("thermals at 2 pm"), ActivityAt("midday_soaring", 14.0, 55.0) > 0.9);
	FWildlifeConditions C = WildlifeTestsLocal::Noon();
	TestTrue(TEXT("fair weather"), FMath::IsNearlyEqual(WeatherFactor(EBirdStyle::FlapHang, C), 1.0));
	C.RainMmH = 6.0;
	TestTrue(TEXT("heavy rain thins the gulls"), WeatherFactor(EBirdStyle::FlapHang, C) <= 0.25);
	TestTrue(TEXT("no soaring in rain"), WeatherFactor(EBirdStyle::Soaring, C) < 0.1);
	C.RainMmH = 0.0;
	C.WindKn = 30.0;
	TestTrue(TEXT("a gale thins them"), WeatherFactor(EBirdStyle::HeavyGlider, C) < 0.5);
	TestTrue(TEXT("no soaring in a gale"), WeatherFactor(EBirdStyle::Soaring, C) < 0.1);
	const FBirdBudget Low = BirdBudgetForTier(0), Ultra = BirdBudgetForTier(3);
	// (Low keeps a few birds inside 400 m, drawn as quads: with none a bird coming close would vanish.)
	TestTrue(TEXT("Low draws the fewest"), Low.Far > 0 && Low.Mid > 0 && Low.Mid <= 20 && Low.Near <= 4);
	TestTrue(TEXT("Ultra draws the most"), Ultra.Far > Low.Far && Ultra.Mid > Low.Mid && Ultra.Near > Low.Near);
	return true;
}

// Each bird keeps about the number of flocks its table expects, the drawn birds stay in the tier's budget, and flying
// birds stay over the ground.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifeCountsTest, "SailingSim.Wildlife.Counts", WildlifeTestsLocal::Flags)
bool FSailingWildlifeCountsTest::RunTest(const FString&)
{
	using namespace WildlifeTestsLocal;
	FWildlifeTable T;
	if (!LoadTable(TableJson({ Bird(TEXT("gull"), TEXT("flap_hang"), TEXT("\"open_water\""), 6, 30),
		Bird(TEXT("pelican"), TEXT("heavy_glider"), TEXT("\"open_water\""), 12, 60),
		Bird(TEXT("heron"), TEXT("wading"), TEXT("\"shallows\", \"shore\""), 1, 2),
		Bird(TEXT("vulture"), TEXT("soaring"), TEXT("\"over_shore\""), 3, 8),
		Bird(TEXT("cormorant"), TEXT("fast_low"), TEXT("\"open_water\""), 5, 20) }), T, *this)) return false;
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	for (const int32 Tier : { 0, 2 })
	{
		const FBirdBudget Budget = BirdBudgetForTier(Tier);
		FBirdFlocks Flocks;
		Flocks.Reset(T, 7);
		Flocks.SetBudget(Budget);
		Flocks.SetDensityScale(5.0);   // (Dec 5: the start densities were cut to about half; busy spells and lulls stay on)
		// near the shore, so the shore birds and the open-water birds both have room
		const FBirdObservers Obs = At(LakeR - 1200.0, 0.0);
		const FWildlifeConditions C = Noon();
		TArray<double> Have, Want;
		Have.Init(0.0, Flocks.TableBirds());
		Want.Init(0.0, Flocks.TableBirds());
		int32 Samples = 0, OverBudget = 0, Under = 0;
		const double Dt = 1.0 / 30.0;
		for (int32 K = 0; K < 30 * 60 * 12; ++K)
		{
			Flocks.Update(Dt, C, Obs, Map);
			const FBirdFlocks::FStats& St = Flocks.Stats();
			OverBudget += St.Far > Budget.Far || St.Mid > Budget.Mid || St.Near > Budget.Near;
			for (const FBirdDraw& D : Flocks.Draw()) Under += Airborne(D) && D.Up < Map.TopAt(D.North, D.East) - 1.0;
			if (K < 30 * 60 * 2 || K % 30) continue;
			++Samples;
			for (int32 B = 0; B < Flocks.TableBirds(); ++B) { Have[B] += Flocks.FlockCountOf(B); Want[B] += Flocks.ExpectedNow(B); }
		}
		TestEqual(FString::Printf(TEXT("tier %d: every frame within the budget"), Tier), OverBudget, 0);
		TestEqual(FString::Printf(TEXT("tier %d: no flying bird under the ground"), Tier), Under, 0);
		for (int32 B = 0; B < Flocks.TableBirds(); ++B)
		{
			const double H = Have[B] / Samples, W = Want[B] / Samples;
			TestTrue(FString::Printf(TEXT("tier %d: %s expected somewhere"), Tier, UTF8_TO_TCHAR(Flocks.TableBird(B).Id.c_str())), W > 0.2);
			TestTrue(FString::Printf(TEXT("tier %d: %s keeps its count (%.1f flocks, expected %.1f)"), Tier,
				UTF8_TO_TCHAR(Flocks.TableBird(B).Id.c_str()), H, W), FMath::Abs(H - W) <= FMath::Max(1.5, 0.4 * W));
		}
		{
			// bodies only inside 400 m and within their budgets; every other bird drawn is a quad within Far
			int32 Bodies = 0, FarBodies = 0;
			for (const FBirdDraw& D : Flocks.Draw()) { Bodies += D.bBody; FarBodies += D.bBody && D.DistanceM >= FBirdFlocks::MidM; }
			TestTrue(FString::Printf(TEXT("tier %d: bodies within their budgets"), Tier), Bodies <= Budget.Mid + Budget.Near);
			TestEqual(FString::Printf(TEXT("tier %d: no body past 400 m"), Tier), FarBodies, 0);
			TestTrue(FString::Printf(TEXT("tier %d: everything drawn within the budget"), Tier),
				int32(Flocks.Draw().size()) <= Budget.Far + Budget.Mid + Budget.Near);
		}
		// nothing when it's out of season or night
		FWildlifeConditions Night = C;
		Night.LocalHour = 2.0;
		Night.SunElevationDeg = -40.0;
		double NightWant = 0.0;
		for (int32 B = 0; B < Flocks.TableBirds(); ++B) NightWant += Flocks.ExpectedFlocks(B, Night, Map, Obs.CamNorth, Obs.CamEast);
		double DayWant = 0.0;
		for (int32 B = 0; B < Flocks.TableBirds(); ++B) DayWant += Flocks.ExpectedFlocks(B, C, Map, Obs.CamNorth, Obs.CamEast);
		TestTrue(TEXT("hardly any at night"), NightWant < 0.05 * DayWant);
	}
	return true;
}

// Birds on the water lift when a boat comes inside their flush distance, nearest first, away from her, and not before.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifeFlushTest, "SailingSim.Wildlife.Flush", WildlifeTestsLocal::Flags)
bool FSailingWildlifeFlushTest::RunTest(const FString&)
{
	using namespace WildlifeTestsLocal;
	FWildlifeTable T;
	if (!LoadTable(TableJson({ Bird(TEXT("ducks"), TEXT("raft"), TEXT("\"open_water\""), 20, 40, 60.0) }), T, *this)) return false;
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	FBirdFlocks Flocks;
	Flocks.Reset(T, 11);
	Flocks.SetDensityScale(4.0);
	const FWildlifeConditions C = Noon();
	FBirdObservers Obs = At(0.0, 0.0);
	Obs.Boats.clear();   // the camera alone first, so nothing is flushed while the rafts settle
	const double Dt = 1.0 / 30.0;
	for (int32 K = 0; K < 30 * 5; ++K) Flocks.Update(Dt, C, Obs, Map);
	auto SittingWithin = [&](double N0, double E0, double R)
	{
		int32 N = 0;
		for (const FBirdDraw& D : Flocks.Draw()) N += D.State == EBirdState::OnWater && FMath::Sqrt(FMath::Square(D.North - N0) + FMath::Square(D.East - E0)) < R;
		return N;
	};
	// the nearest raft of five or more sitting on the water 300 m or more out, and still sitting two seconds on (not one
	// taking off on its own)
	double RN = 0.0, RE = 0.0, Best = 1e9;
	int32 Count = 0;
	for (const FBirdDraw& D : Flocks.Draw())
	{
		if (D.State != EBirdState::OnWater || D.DistanceM < 300.0 || D.DistanceM > Best) continue;
		const int32 N = SittingWithin(D.North, D.East, 40.0);
		if (N >= 5) { RN = D.North; RE = D.East; Best = D.DistanceM; Count = N; }
	}
	if (!TestTrue(TEXT("a raft sits on the water"), Count >= 5)) return false;
	for (int32 K = 0; K < 30 * 2; ++K) Flocks.Update(Dt, C, Obs, Map);
	if (!TestEqual(TEXT("and stays there"), SittingWithin(RN, RE, 40.0), Count)) return false;
	auto SittingNear = [&]() { return SittingWithin(RN, RE, 120.0); };
	// a boat lying 250 m off for half a minute: nobody moves
	const double Bearing = FMath::Atan2(RE - 0.0, RN - 0.0);
	FBirdObservers Off = At(RN - 250.0 * FMath::Cos(Bearing), RE - 250.0 * FMath::Sin(Bearing), Bearing, 0.0);
	const int32 FlushesBefore = Flocks.Stats().Flushes;
	for (int32 K = 0; K < 30 * 30; ++K) Flocks.Update(Dt, C, Off, Map);
	TestEqual(TEXT("no flush from 250 m"), Flocks.Stats().Flushes, FlushesBefore);
	const int32 Sat = SittingNear();
	TestTrue(TEXT("still sitting"), Sat > 0);
	// she sails at them at 3 m/s
	double BN = Off.Boats[0].North, BE = Off.Boats[0].East;
	double MinGap = 1e9;
	for (int32 K = 0; K < 30 * 80; ++K)
	{
		BN += 3.0 * FMath::Cos(Bearing) * Dt;
		BE += 3.0 * FMath::Sin(Bearing) * Dt;
		const FBirdObservers Sail = At(BN, BE, Bearing, 3.0);
		Flocks.Update(Dt, C, Sail, Map);
		if (Flocks.Stats().Flushes > FlushesBefore) break;
		for (const FBirdDraw& D : Flocks.Draw())
			if (D.State == EBirdState::OnWater) MinGap = FMath::Min(MinGap, FMath::Sqrt(FMath::Square(D.North - BN) + FMath::Square(D.East - BE)));
	}
	TestTrue(TEXT("they flush as she comes"), Flocks.Stats().Flushes > FlushesBefore);
	TestTrue(TEXT("not before she is inside 60 m"), MinGap > 55.0);
	// ten seconds on they are up and further from her than they sat
	for (int32 K = 0; K < 30 * 10; ++K) Flocks.Update(Dt, C, At(BN, BE, Bearing, 0.0), Map);
	int32 Up = 0, Away = 0;
	for (const FBirdDraw& D : Flocks.Draw())
	{
		if (FMath::Sqrt(FMath::Square(D.North - RN) + FMath::Square(D.East - RE)) > 400.0) continue;
		if (D.State == EBirdState::OnWater) continue;
		++Up;
		Away += FMath::Sqrt(FMath::Square(D.North - BN) + FMath::Square(D.East - BE)) > 60.0;
	}
	TestTrue(TEXT("the raft is flying"), Up > 0);
	TestTrue(TEXT("away from the boat"), Away >= Up * 3 / 4);
	TestTrue(TEXT("fewer sitting where they were"), SittingNear() < Sat);
	return true;
}

// The same seed and the same inputs give the same birds.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifeRepeatableTest, "SailingSim.Wildlife.Repeatable", WildlifeTestsLocal::Flags)
bool FSailingWildlifeRepeatableTest::RunTest(const FString&)
{
	using namespace WildlifeTestsLocal;
	FWildlifeTable T;
	if (!LoadTable(TableJson({ Bird(TEXT("gull"), TEXT("flap_hang"), TEXT("\"open_water\""), 6, 30),
		Bird(TEXT("tern"), TEXT("hover_plunge"), TEXT("\"open_water\""), 3, 12) }), T, *this)) return false;
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	FBirdFlocks A, B;
	A.Reset(T, 99);
	B.Reset(T, 99);
	const FWildlifeConditions C = Noon();
	for (int32 K = 0; K < 30 * 120; ++K)
	{
		const FBirdObservers Obs = At(0.1 * K, 0.0, 0.0, 3.0);
		A.Update(1.0 / 30.0, C, Obs, Map);
		B.Update(1.0 / 30.0, C, Obs, Map);
	}
	if (!TestEqual(TEXT("same birds drawn"), int32(A.Draw().size()), int32(B.Draw().size()))) return false;
	bool bSame = true;
	for (size_t I = 0; I < A.Draw().size(); ++I)
		bSame &= A.Draw()[I].North == B.Draw()[I].North && A.Draw()[I].East == B.Draw()[I].East && A.Draw()[I].Up == B.Draw()[I].Up;
	TestTrue(TEXT("in the same places"), bSame);
	TestTrue(TEXT("some birds about"), A.Draw().size() > 0);
	return true;
}

// Every drawn bird carries its own key (FBirdDraw::Key) for as long as it lives, so the renderer can keep it on one
// instance and its motion vectors are its own: no two drawn birds share one, and a key drawn on consecutive frames is the
// same bird (it moved a frame's flight, not across the flock). No bird flies to its slot faster than its flock can
// (kCloseInSpeed): opening out of a circle or joining after a take-off, gulls and pelicans crossed at 40 to 160 m/s.
// (A flock just taken into the drawing budget catches up up to four frames' steps at once, so a bird counts from its
// third frame drawn.)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifeKeysTest, "SailingSim.Wildlife.Keys", WildlifeTestsLocal::Flags)
bool FSailingWildlifeKeysTest::RunTest(const FString&)
{
	using namespace WildlifeTestsLocal;
	FWildlifeTable T;
	if (!LoadTable(TableJson({ Bird(TEXT("gull"), TEXT("flap_hang"), TEXT("\"open_water\""), 6, 30),
		Bird(TEXT("tern"), TEXT("hover_plunge"), TEXT("\"open_water\""), 3, 12),
		Bird(TEXT("pelican"), TEXT("heavy_glider"), TEXT("\"open_water\""), 12, 40, 150.0) }), T, *this)) return false;
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	FBirdFlocks F;
	F.Reset(T, 7);
	const FWildlifeConditions C = Noon();
	constexpr double Dt = 1.0 / 30.0;
	struct FAt { double N, E, Up; };
	std::unordered_map<uint64_t, FAt> Was2, Was, Now;
	int32 Repeats = 0, Continued = 0, Jumps = 0, Zero = 0, Frames = 0;
	double Fastest = 0.0;
	for (int32 K = 0; K < 30 * 240; ++K)
	{
		// sailing across the lake at 3 m/s, so flocks come, flush, pass and go
		F.Update(Dt, C, At(-1500.0 + 3.0 * Dt * K, 200.0, 0.0, 3.0), Map);
		Now.clear();
		for (const FBirdDraw& D : F.Draw())
		{
			Zero += D.Key == 0 ? 1 : 0;
			if (!Now.emplace(D.Key, FAt{ D.North, D.East, D.Up }).second) { ++Repeats; continue; }
			const auto Before = Was.find(D.Key);
			if (Before != Was.end() && Was2.count(D.Key))
			{
				++Continued;
				const FAt& B = Before->second;
				const double Speed = std::sqrt((D.North - B.N) * (D.North - B.N) + (D.East - B.E) * (D.East - B.E) + (D.Up - B.Up) * (D.Up - B.Up)) / Dt;
				Fastest = FMath::Max(Fastest, Speed);
				Jumps += Speed > 40.0 ? 1 : 0;
			}
		}
		Frames += F.Draw().empty() ? 0 : 1;
		std::swap(Was2, Was);
		std::swap(Was, Now);
	}
	AddInfo(FString::Printf(TEXT("%d frames with birds, %d bird-frames carried on, fastest %.1f m/s"), Frames, Continued, Fastest));
	TestTrue(TEXT("birds drawn most of the run"), Frames > 30 * 200);
	TestEqual(TEXT("no bird without a key"), Zero, 0);
	TestEqual(TEXT("no two drawn birds share a key in a frame"), Repeats, 0);
	TestTrue(TEXT("birds carried on frame to frame"), Continued > 30 * 200 * 10);
	TestEqual(TEXT("a key kept frame to frame is the same bird (under 40 m/s)"), Jumps, 0);
	return true;
}

// With the camera's view, the birds on screen take the budget first; a near flock past the bodies' budget is drawn on as
// quads, not cut off.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifeViewTest, "SailingSim.Wildlife.View", WildlifeTestsLocal::Flags)
bool FSailingWildlifeViewTest::RunTest(const FString&)
{
	using namespace WildlifeTestsLocal;
	FWildlifeTable T;
	if (!LoadTable(TableJson({ Bird(TEXT("gull"), TEXT("flap_hang"), TEXT("\"open_water\""), 6, 30),
		Bird(TEXT("coot"), TEXT("raft"), TEXT("\"open_water\""), 20, 80) }), T, *this)) return false;
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	FBirdBudget Small;
	Small.Far = 40; Small.Mid = 6; Small.Near = 2;
	FBirdFlocks Blind, Seeing;
	Blind.Reset(T, 21);
	Seeing.Reset(T, 21);
	Blind.SetBudget(Small);
	Seeing.SetBudget(Small);
	Blind.SetDensityScale(4.0);
	Seeing.SetDensityScale(4.0);
	const FWildlifeConditions C = Noon(1);
	FBirdObservers Plain = At(0.0, 0.0);
	FBirdObservers View = Plain;
	View.bHasView = true;                       // looking east and level, a cone 35 deg round
	View.ViewNorth = 0.0; View.ViewEast = 1.0; View.ViewUp = 0.0;
	View.ViewCosHalf = 0.8191520443;            // cos 35 deg
	auto InCone = [&](const FBirdDraw& D)
	{
		const double DN = D.North - View.CamNorth, DE = D.East - View.CamEast, DU = D.Up - View.CamUp;
		const double L = FMath::Sqrt(DN * DN + DE * DE + DU * DU);
		return L < 1e-3 || DN * View.ViewNorth + DE * View.ViewEast + DU * View.ViewUp >= View.ViewCosHalf * L;
	};
	int32 BlindInView = 0, SeeingInView = 0;
	int32 Frames = 0, Fewer = 0, Overflow = 0, OverflowEarly = 0, Mislabelled = 0;
	for (int32 K = 0; K < 30 * 60 * 3; ++K)
	{
		Blind.Update(1.0 / 30.0, C, Plain, Map);
		Seeing.Update(1.0 / 30.0, C, View, Map);
		if (K % 15) continue;
		++Frames;
		int32 B = 0, S = 0, Flagged = 0;
		for (const FBirdDraw& D : Blind.Draw()) B += InCone(D);
		for (const FBirdDraw& D : Seeing.Draw())
		{
			S += InCone(D);
			Flagged += D.bInView;
			Mislabelled += D.bInView != InCone(D);
			if (!D.bBody && D.DistanceM < FBirdFlocks::MidM)
			{
				++Overflow;
				OverflowEarly += Seeing.Stats().Mid < Small.Mid;   // a quad inside 400 m only once the mid bodies are spent
			}
		}
		BlindInView += B;
		SeeingInView += S;
		Fewer += S < B;
		TestEqual(TEXT("the stats count the birds in view"), Seeing.Stats().InView, Flagged);
	}
	TestEqual(TEXT("each bird's in-view flag is its place in the cone"), Mislabelled, 0);
	TestEqual(TEXT("never fewer birds on screen with the view than without"), Fewer, 0);
	TestTrue(FString::Printf(TEXT("more birds on screen with the view (%d against %d over %d frames)"), SeeingInView, BlindInView, Frames),
		SeeingInView > BlindInView + Frames);
	TestTrue(TEXT("a flock close by past the bodies' budget is drawn on as quads"), Overflow > 0);
	TestEqual(TEXT("and only once the mid bodies are spent"), OverflowEarly, 0);
	return true;
}

// Some flocks come by the boat, but not every few minutes (Bean Dec 5: "flocks flying by the ship ... every few minutes"):
// passes are rarer, at irregular gaps no shorter than kPassGapMinS; and far birds are drawn bigger than life by the
// screen's coarse pixels, never shrinking as they near.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifePassesTest, "SailingSim.Wildlife.Passes", WildlifeTestsLocal::Flags)
bool FSailingWildlifePassesTest::RunTest(const FString&)
{
	using namespace WildlifeTestsLocal;
	FWildlifeTable T;
	if (!LoadTable(TableJson({ Bird(TEXT("gull"), TEXT("flap_hang"), TEXT("\"open_water\""), 6, 30),
		Bird(TEXT("cormorant"), TEXT("fast_low"), TEXT("\"open_water\""), 5, 20) }), T, *this)) return false;
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	const FBirdObservers Obs = At(0.0, 0.0);
	int32 Runs = 0, Passes = 0, RunsWithOne = 0;
	double MinGap = 1e9, MaxGap = 0.0;
	for (const int32 Seed : { 3, 4, 5, 6, 7, 8 })
	{
		FBirdFlocks Flocks;
		Flocks.Reset(T, static_cast<uint64_t>(Seed));
		Flocks.SetBudget(BirdBudgetForTier(2));
		bool bAway = false;
		int32 RunPasses = 0, Sent = 0;
		double LastSent = -1.0;
		const double Dt = 1.0 / 30.0;
		for (int32 K = 0; K < 30 * 60 * 20; ++K)
		{
			FWildlifeConditions C = Noon();
			C.LocalHour = 10.0 + K * Dt / 3600.0;   // the clock runs (the busy spells follow it)
			Flocks.Update(Dt, C, Obs, Map);
			if (Flocks.Stats().PassesSent != Sent)
			{
				Sent = Flocks.Stats().PassesSent;
				if (LastSent >= 0.0) { MinGap = FMath::Min(MinGap, K * Dt - LastSent); MaxGap = FMath::Max(MaxGap, K * Dt - LastSent); }
				LastSent = K * Dt;
			}
			if (K % 15) continue;
			double Nearest = 1e9;
			for (const FBirdDraw& D : Flocks.Draw()) if (Airborne(D)) Nearest = FMath::Min(Nearest, double(D.DistanceM));
			if (Nearest > 250.0) bAway = true;
			if (Nearest < 150.0 && bAway) { ++RunPasses; bAway = false; }
		}
		++Runs;
		Passes += RunPasses;
		RunsWithOne += RunPasses > 0;
		AddInfo(FString::Printf(TEXT("seed %d: %d sent, %d passes"), Seed, Sent, RunPasses));
	}
	TestTrue(FString::Printf(TEXT("birds still come by now and then (%d of %d runs of 20 min, %d passes)"), RunsWithOne, Runs, Passes),
		RunsWithOne * 2 >= Runs);
	TestTrue(FString::Printf(TEXT("but not every few minutes (%d passes in %d runs of 20 min: one every %.1f min)"), Passes, Runs,
		20.0 * Runs / FMath::Max(1, Passes)), Passes <= Runs * 4);
	TestTrue(FString::Printf(TEXT("flocks sent her way at irregular gaps, never close together (%.0f to %.0f s)"), MinGap, MaxGap),
		MinGap >= 119.0 && MaxGap >= 2.0 * MinGap);

	const double Pixels[] = { 1.0 / 720.0, 1.0 / 960.0, 1.0 / 1920.0 };
	TestEqual(TEXT("life size close by"), BirdSeenScale(50.0, 1.0 / 960.0), 1.0);
	TestEqual(TEXT("twice far off"), BirdSeenScale(2000.0, 1.0 / 960.0), 2.0);
	TestTrue(TEXT("less on a finer screen"), BirdSeenScale(400.0, 1.0 / 1920.0) < BirdSeenScale(400.0, 1.0 / 960.0));
	int32 Shrinks = 0;
	for (const double Px : Pixels)
	{
		double Last = 0.0;
		for (double D = 3000.0; D >= 10.0; D -= 5.0)
		{
			const double OnScreen = BirdSeenScale(D, Px) / D;   // (a bird's size on screen goes as this)
			Shrinks += OnScreen <= Last;
			Last = OnScreen;
		}
	}
	TestEqual(TEXT("a bird's size on screen never shrinks as it comes closer"), Shrinks, 0);
	return true;
}

// Busy spells and quiet stretches (Bean Dec 5: "randomize it more, make it more natural"): each bird's expected flocks
// rise and fall with a slow tide on the local clock, about 1 on average, part shared by every bird; the flocks follow
// it down into lulls with next to nothing about.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifeSpellsTest, "SailingSim.Wildlife.Spells", WildlifeTestsLocal::Flags)
bool FSailingWildlifeSpellsTest::RunTest(const FString&)
{
	using namespace WildlifeTestsLocal;
	FWildlifeTable T;
	if (!LoadTable(TableJson({ Bird(TEXT("gull"), TEXT("flap_hang"), TEXT("\"open_water\""), 6, 30),
		Bird(TEXT("cormorant"), TEXT("fast_low"), TEXT("\"open_water\""), 5, 20),
		Bird(TEXT("pelican"), TEXT("heavy_glider"), TEXT("\"open_water\""), 8, 30) }), T, *this)) return false;
	// the tide itself, over a day's light for twelve runs
	double Sum = 0.0, Corr = 0.0, VarA = 0.0, VarB = 0.0;
	int32 N = 0, Low = 0, High = 0, Differ = 0;
	for (int32 Seed = 1; Seed <= 12; ++Seed)
	{
		FBirdFlocks F;
		F.Reset(T, static_cast<uint64_t>(Seed));
		for (double Hour = 7.0; Hour < 19.0; Hour += 1.0 / 120.0)
		{
			FWildlifeConditions C = Noon();
			C.LocalHour = Hour;
			const double A = F.Tide(0, C), B = F.Tide(1, C);
			Sum += A;
			Low += A < 0.3;
			High += A > 1.5;
			Differ += FMath::Abs(A - B) > 0.05;
			Corr += (A - 1.0) * (B - 1.0); VarA += FMath::Square(A - 1.0); VarB += FMath::Square(B - 1.0);
			++N;
		}
		F.SetBusySpells(false);
		TestTrue(TEXT("off, the tide is 1"), F.Tide(0, Noon()) == 1.0);
	}
	const double R = Corr / FMath::Sqrt(FMath::Max(1e-9, VarA * VarB));
	TestTrue(FString::Printf(TEXT("about 1 on average (%.2f)"), Sum / N), FMath::Abs(Sum / N - 1.0) < 0.15);
	TestTrue(FString::Printf(TEXT("quiet stretches: under 0.3 for %.0f%% of the day"), 100.0 * Low / N), Low * 20 >= N && Low * 4 <= N);
	TestTrue(FString::Printf(TEXT("busy spells: over 1.5 for %.0f%% of the day"), 100.0 * High / N), High * 20 >= N);
	TestTrue(FString::Printf(TEXT("each bird's own, but the sky's partly shared (differ %.0f%% of the time, correlation %.2f)"),
		100.0 * Differ / N, R), Differ * 2 >= N && R > 0.3 && R < 0.95);

	// the flocks follow it: over two hours the count in the quietest quarter of the time is well under the busiest's
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	const FBirdObservers Obs = At(0.0, 0.0);
	FBirdFlocks Flocks;
	Flocks.Reset(T, 5);
	Flocks.SetBudget(BirdBudgetForTier(2));
	Flocks.SetDensityScale(3.0);
	TArray<TPair<double, double>> TideAndCount;
	const double Dt = 1.0 / 10.0;
	for (int32 K = 0; K < int32(2 * 3600 / Dt); ++K)
	{
		FWildlifeConditions C = Noon();
		C.LocalHour = 9.0 + K * Dt / 3600.0;
		Flocks.Update(Dt, C, Obs, Map);
		if (K % 100) continue;
		double Want = 0.0, Have = 0.0;
		for (int32 B = 0; B < Flocks.TableBirds(); ++B) { Want += Flocks.ExpectedNow(B); Have += Flocks.FlockCountOf(B); }
		TideAndCount.Add(TPair<double, double>(Want, Have));
	}
	TideAndCount.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Key < B.Key; });
	const int32 Q = TideAndCount.Num() / 4;
	double Quiet = 0.0, Busy = 0.0;
	for (int32 I = 0; I < Q; ++I) { Quiet += TideAndCount[I].Value; Busy += TideAndCount[TideAndCount.Num() - 1 - I].Value; }
	TestTrue(FString::Printf(TEXT("the flocks follow: %.1f flocks in the quietest quarter, %.1f in the busiest"), Quiet / Q, Busy / Q),
		Quiet * 2.0 < Busy);
	TestTrue(TEXT("and some flocks left early in a lull"), Flocks.Stats().Drained > 0);
	return true;
}

// A raft a boat is sailing at waits for her and lifts as she arrives (Nov 26 reel rehearsal: at 2.5 kn a raft 400 m off often
// left on its own first), and a placed raft (-SailingBirdRaft) sits where it was put until a boat flushes it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifeRaftWaitsTest, "SailingSim.Wildlife.RaftWaits", WildlifeTestsLocal::Flags)
bool FSailingWildlifeRaftWaitsTest::RunTest(const FString&)
{
	using namespace WildlifeTestsLocal;
	FWildlifeTable T;
	if (!LoadTable(TableJson({ Bird(TEXT("ducks"), TEXT("raft"), TEXT("\"open_water\""), 20, 40, 60.0) }), T, *this)) return false;
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	FWildlifeConditions C = Noon();
	C.WindKn = 0.0;   // rafts sit still: she steers at where they sat
	const double Dt = 1.0 / 30.0;
	const double Speed = 1.3;   // the J/22 running in 6 kn
	auto SittingWithin = [](const FBirdFlocks& F, double N0, double E0, double R)
	{
		int32 N = 0;
		for (const FBirdDraw& D : F.Draw()) N += D.State == EBirdState::OnWater && FMath::Sqrt(FMath::Square(D.North - N0) + FMath::Square(D.East - E0)) < R;
		return N;
	};
	// Sailing at the nearest raft 300-500 m out, every time she gets there before it leaves (seeds 1-24).
	int32 Runs = 0, Flushed = 0;
	for (int32 Seed = 1; Seed <= 24; ++Seed)
	{
		FBirdFlocks Flocks;
		Flocks.Reset(T, static_cast<uint64_t>(Seed));
		Flocks.SetDensityScale(5.3);   // the density before Dec 5's cut, without the lulls
		Flocks.SetBusySpells(false);
		FBirdObservers Cam = At(0.0, 0.0);
		Cam.Boats.clear();
		for (int32 K = 0; K < 30 * 5; ++K) Flocks.Update(Dt, C, Cam, Map);
		double RN = 0.0, RE = 0.0, Best = 1e9;
		for (const FBirdDraw& D : Flocks.Draw())
		{
			if (D.State != EBirdState::OnWater || D.DistanceM < 300.0 || D.DistanceM > 500.0 || D.DistanceM > Best) continue;
			if (SittingWithin(Flocks, D.North, D.East, 40.0) >= 5) { RN = D.North; RE = D.East; Best = D.DistanceM; }
		}
		if (Best > 1e8) continue;
		++Runs;
		const double Bearing = FMath::Atan2(RE, RN);
		const int32 Before = Flocks.Stats().Flushes;
		double BN = 0.0, BE = 0.0;
		for (int32 K = 0; K < int32((Best + 50.0) / Speed / Dt); ++K)
		{
			BN += Speed * FMath::Cos(Bearing) * Dt;
			BE += Speed * FMath::Sin(Bearing) * Dt;
			Flocks.Update(Dt, C, At(BN, BE, Bearing, Speed), Map);
			if (Flocks.Stats().Flushes > Before)
			{
				// hers: she is at the raft, not passing another
				Flushed += FMath::Sqrt(FMath::Square(BN - RN) + FMath::Square(BE - RE)) < 120.0;
				break;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d of %d rafts sailed at flushed as she arrived"), Flushed, Runs));
	TestTrue(TEXT("rafts to sail at"), Runs >= 12);
	TestEqual(TEXT("every raft she sailed at waited for her"), Flushed, Runs);

	// A placed raft: there from the first update, sitting half an hour with nobody near, then flushed by a boat.
	{
		FBirdFlocks Flocks;
		Flocks.Reset(T, 5);
		Flocks.SetDensityScale(0.0);   // nothing else on the lake
		TestFalse(TEXT("no such bird"), Flocks.PlaceRaft("swans", 300.0, 0.0));
		TestTrue(TEXT("placed"), Flocks.PlaceRaft("ducks", 300.0, 0.0, 12));
		TestTrue(TEXT("and one on land"), Flocks.PlaceRaft("ducks", 3500.0, 0.0));
		FBirdObservers Cam = At(0.0, 0.0);
		Cam.Boats.clear();
		Flocks.Update(Dt, C, Cam, Map);
		TestEqual(TEXT("two places asked"), int32(Flocks.PlacedRafts().size()), 2);
		if (Flocks.PlacedRafts().size() == 2)
		{
			TestEqual(TEXT("the lake one sits"), Flocks.PlacedRafts()[0].State, 1);
			TestEqual(TEXT("the land one can't"), Flocks.PlacedRafts()[1].State, -1);
		}
		TestEqual(TEXT("12 on the water at the spot from the first update"), SittingWithin(Flocks, 300.0, 0.0, 40.0), 12);
		for (int32 K = 0; K < 5 * 60 * 30; ++K) Flocks.Update(0.2, C, Cam, Map);
		TestEqual(TEXT("all 12 still there half an hour on"), SittingWithin(Flocks, 300.0, 0.0, 40.0), 12);
		double BN = 0.0;
		for (int32 K = 0; K < int32(300.0 / Speed / Dt) && Flocks.Stats().Flushes == 0; ++K)
		{
			BN += Speed * Dt;
			Flocks.Update(Dt, C, At(BN, 0.0, 0.0, Speed), Map);
		}
		TestEqual(TEXT("flushed by her"), Flocks.Stats().Flushes, 1);
		TestTrue(TEXT("as she arrived"), BN > 300.0 - 60.0 - 40.0 && BN < 300.0);
	}
	return true;
}

namespace WildlifeTestsLocal
{
	/** A bird row of a given wingspan (Bird's are 1.2 m). */
	FString BirdOfSpan(const TCHAR* Id, const TCHAR* Style, double SpanM, int32 Typical, int32 P90)
	{
		return FString::Printf(TEXT("{\"id\": \"%s\", \"name\": \"%s\", \"kind\": \"bird\", \"style\": \"%s\", \"size_m\": %g, ")
			TEXT("\"months\": [1,1,1,1,1,1,1,1,1,1,1,1], \"habitats\": [\"open_water\"], \"activity\": \"day\", ")
			TEXT("\"group\": {\"typical\": %d, \"p90\": %d}, \"water\": \"any\"}"), Id, Id, Style, SpanM, Typical, P90);
	}
	double WrapHalf(double X) { return X - FMath::FloorToDouble(X + 0.5); }
}

// Wingbeats (Bean Dec 2: birds just over the water glided too far; flapping looked robotic and in step). A low bird glides
// only as far as its height allows, a bout eases in and out (no snap between a full beat and held wings), the downstroke
// is the slower half, each bird beats at its own rate (two birds' beats drift apart), and bouts vary in length.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifeWingBeatsTest, "SailingSim.Wildlife.WingBeats", WildlifeTestsLocal::Flags)
bool FSailingWildlifeWingBeatsTest::RunTest(const FString&)
{
	using namespace WildlifeTestsLocal;
	// the stroke: up at 0.25, down at 0.75, the downstroke over DownShare of the beat, always forward
	TestTrue(TEXT("a beat starts at the top of the stroke"), FMath::Abs(StrokePhase(0.0, 0.58) - 0.25) < 1e-9);
	TestTrue(TEXT("the downstroke ends at DownShare"), FMath::Abs(StrokePhase(0.58, 0.58) - 0.75) < 1e-9);
	TestTrue(TEXT("and the beat ends at the top again"), FMath::Abs(StrokePhase(0.999999, 0.58) - 0.25) < 1e-5);
	double Back = 0.0;
	for (int32 I = 1; I <= 1000; ++I) Back = FMath::Max(Back, -WrapHalf(StrokePhase(I / 1000.0, 0.58) - StrokePhase((I - 1) / 1000.0, 0.58)));
	TestTrue(TEXT("the drawn phase never runs backward"), Back <= 0.0);
	// rates by span: as span^-1/2 within the style, clamped
	TestTrue(TEXT("a style's rate at its reference span"), FMath::Abs(BirdBeatHz(EBirdStyle::HeavyGlider, BirdStyleParams(EBirdStyle::HeavyGlider).RefSpanM) -
		BirdStyleParams(EBirdStyle::HeavyGlider).BeatHz) < 1e-9);
	TestTrue(TEXT("bigger birds of a style beat slower (span^-1/2)"), FMath::Abs(BirdBeatHz(EBirdStyle::FlapHang, 1.1 * 4.0) -
		BirdStyleParams(EBirdStyle::FlapHang).BeatHz * 0.7) < 1e-9 && FMath::Abs(BirdBeatHz(EBirdStyle::FlapHang, 1.1 * 1.21) -
		BirdStyleParams(EBirdStyle::FlapHang).BeatHz / 1.1) < 1e-9);

	FWildlifeTable T;
	if (!LoadTable(TableJson({ BirdOfSpan(TEXT("pelican"), TEXT("heavy_glider"), 2.7, 10, 30), BirdOfSpan(TEXT("gull"), TEXT("flap_hang"), 1.2, 6, 20),
		BirdOfSpan(TEXT("cormorant"), TEXT("fast_low"), 1.25, 6, 20) }), T, *this)) return false;
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	FBirdFlocks Flocks;
	Flocks.Reset(T, 77);
	FBirdBudget All;
	All.Far = 4000; All.Mid = 4000; All.Near = 4000;
	Flocks.SetBudget(All);
	Flocks.SetDensityScale(5.0);
	const FWildlifeConditions C = Noon(1);
	const FBirdObservers O = At(0.0, 0.0);
	const double Dt = 1.0 / 30.0;
	struct FSeen { int64 Frame = -10; float Amp = 0.f, Phase = 0.f; bool bGlide = false; double GlideS = 0.0, GlideUp = 0.0, BoutS = 0.0; };
	std::unordered_map<uint64, FSeen> Seen;
	double WorstSnap = 0.0, LowGlide = 0.0;
	int32 LowGlides = 0;
	TArray<double> GullBouts;
	// relative wing phase of the first two birds of each cormorant flock (steady flappers), 8 s apart
	std::unordered_map<uint64, std::pair<int64, double>> PairAt;
	double Drift = 0.0;
	int32 Pairs = 0;
	const int64 Frames = int64(6 * 60 / Dt);
	for (int64 K = 0; K < Frames; ++K)
	{
		Flocks.Update(Dt, C, O, Map);
		std::unordered_map<uint64, TArray<const FBirdDraw*>> Corms;
		for (const FBirdDraw& D : Flocks.Draw())
		{
			FSeen& S = Seen[D.Key];
			const bool bAir = Airborne(D);
			const bool bLast = S.Frame == K - 1;
			if (bAir && bLast && S.Amp > 0.f)
			{
				// the most a beat's depth may change in a step: kAmpEasePerBeat (2.5) of the bird's fastest beat (its own rate
				// 6% up, a take-off's 15%, a beat's 4%)
				const double Ease = 2.5 * BirdBeatHz(D.Style, D.SizeM) * 1.06 * 1.15 * 1.04 * Dt;
				WorstSnap = FMath::Max(WorstSnap, FMath::Abs(double(D.WingAmp - S.Amp)) / Ease);
			}
			const bool bGlide = bAir && D.WingAmp < 0.02f;
			if (bGlide && !(S.bGlide && bLast)) { S.GlideS = 0.0; S.GlideUp = D.Up; }
			if (bGlide && S.bGlide && bLast) S.GlideS += Dt;
			if (!bGlide && S.bGlide && bLast && S.GlideUp < 3.0 && D.Style != EBirdStyle::FastLow)
			{
				++LowGlides;
				LowGlide = FMath::Max(LowGlide, S.GlideS);
			}
			// a gull's bouts: from a glide's end to the next glide
			if (D.Style == EBirdStyle::FlapHang && bAir && bLast)
			{
				if (!bGlide && S.bGlide) S.BoutS = 0.0;
				else if (!bGlide) S.BoutS += Dt;
				else if (!S.bGlide && S.BoutS > 0.0 && D.State != EBirdState::Circling) { GullBouts.Add(S.BoutS); S.BoutS = 0.0; }
			}
			if (!bAir) S.BoutS = 0.0;
			S.bGlide = bGlide;
			S.Amp = D.WingAmp;
			S.Phase = D.WingPhase;
			S.Frame = K;
			if (D.Style == EBirdStyle::FastLow && bAir && D.WingAmp > 0.5f) Corms[D.Key >> 8].Add(&D);
		}
		for (auto& [Flock, V] : Corms)
		{
			if (V.Num() < 2) continue;
			// the flock's first two birds by key (the same two from step to step)
			const FBirdDraw* A = nullptr;
			const FBirdDraw* B = nullptr;
			for (const FBirdDraw* D : V)
			{
				if (!A || D->Key < A->Key) { B = A; A = D; }
				else if (!B || D->Key < B->Key) B = D;
			}
			const double Rel = WrapHalf(double(B->WingPhase) - double(A->WingPhase));
			auto It = PairAt.find(Flock);
			if (It == PairAt.end() || K - It->second.first > int64(8.5 / Dt)) { PairAt[Flock] = { K, Rel }; continue; }
			if (K - It->second.first >= int64(8.0 / Dt))
			{
				Drift += FMath::Abs(WrapHalf(Rel - It->second.second));
				++Pairs;
				PairAt.erase(It);
			}
		}
	}
	TestTrue(FString::Printf(TEXT("no snap into or out of a glide (worst step %.2f of the easing allowed)"), WorstSnap), WorstSnap <= 1.0 + 1e-6);
	TestTrue(FString::Printf(TEXT("birds glide from under 3 m (%d glides)"), LowGlides), LowGlides > 20);
	TestTrue(FString::Printf(TEXT("but not far: the longest glide from under 3 m is %.1f s"), LowGlide), LowGlide <= 3.0);
	TestTrue(FString::Printf(TEXT("cormorants in a flock beat at their own rates (%d pairs)"), Pairs), Pairs >= 10);
	TestTrue(FString::Printf(TEXT("so two birds' beats drift apart (by %.2f of a beat in 8 s on average)"), Pairs ? Drift / Pairs : 0.0),
		Pairs > 0 && Drift / Pairs > 0.1);
	double Mean = 0.0, Var = 0.0;
	for (double B : GullBouts) Mean += B / FMath::Max(1, GullBouts.Num());
	for (double B : GullBouts) Var += (B - Mean) * (B - Mean) / FMath::Max(1, GullBouts.Num());
	TestTrue(FString::Printf(TEXT("gulls flap in bouts (%d)"), GullBouts.Num()), GullBouts.Num() > 20);
	TestTrue(FString::Printf(TEXT("of varying length (mean %.1f s, spread %.2f of it)"), Mean, Mean > 0.0 ? FMath::Sqrt(Var) / Mean : 0.0),
		Mean > 0.0 && FMath::Sqrt(Var) / Mean > 0.15);
	return true;
}

// Circling flocks don't circle for ever (Bean Dec 2): after a spell (CircleMinS to CircleMaxS) the flock breaks off and
// flies on together, the front bird leading and the rest falling in behind it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifeCircleBreakOffTest, "SailingSim.Wildlife.CircleBreakOff", WildlifeTestsLocal::Flags)
bool FSailingWildlifeCircleBreakOffTest::RunTest(const FString&)
{
	using namespace WildlifeTestsLocal;
	FWildlifeTable T;
	if (!LoadTable(TableJson({ BirdOfSpan(TEXT("pelican"), TEXT("heavy_glider"), 2.7, 12, 40), BirdOfSpan(TEXT("vulture"), TEXT("soaring"), 1.7, 5, 15) }),
		T, *this)) return false;
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	FBirdFlocks Flocks;
	Flocks.Reset(T, 5);
	FBirdBudget All;
	All.Far = 4000; All.Mid = 4000; All.Near = 4000;
	Flocks.SetBudget(All);
	Flocks.SetDensityScale(12.0);   // the density before Dec 5's cut, without the lulls
	Flocks.SetBusySpells(false);
	const FWildlifeConditions C = Noon(1);
	const FBirdObservers O = At(0.0, 0.0);
	const double Dt = 1.0 / 20.0;
	struct FSpell { double Start = -1.0; bool bWas = false; int64 Frame = -10; EBirdStyle Style = EBirdStyle::HeavyGlider; double OffAt = -1.0; };
	std::unordered_map<uint64, FSpell> Spells;
	double Over = 0.0;   // the longest spell past its style's longest
	int32 Ended = 0, Checked = 0, Together = 0;
	const int64 Frames = int64(20 * 60 / Dt);
	for (int64 K = 0; K < Frames; ++K)
	{
		Flocks.Update(Dt, C, O, Map);
		const double Now = K * Dt;
		std::unordered_map<uint64, TArray<const FBirdDraw*>> ByFlock;
		for (const FBirdDraw& D : Flocks.Draw()) ByFlock[D.Key >> 8].Add(&D);
		for (auto& [Flock, V] : ByFlock)
		{
			FSpell& S = Spells[Flock];
			bool bCircling = false;
			for (const FBirdDraw* D : V) bCircling |= D->State == EBirdState::Circling;
			const bool bSeen = S.Frame == K - 1;
			S.Style = V[0]->Style;
			if (bCircling && !(S.bWas && bSeen)) S.Start = bSeen ? Now : -1.0;   // a spell seen from its start (not from the first fill)
			if (bCircling && S.Start >= 0.0 && K > 0)
				Over = FMath::Max(Over, Now - S.Start - BirdStyleParams(S.Style).CircleMaxS);
			if (!bCircling && S.bWas && bSeen) { S.OffAt = Now; ++Ended; }
			// 25 s after breaking off: flying on as one flock, all on about the same heading
			if (S.OffAt >= 0.0 && !bCircling && Now - S.OffAt >= 25.0)
			{
				double SN = 0.0, SE = 0.0;
				int32 N = 0;
				for (const FBirdDraw* D : V) if (Airborne(*D)) { SN += FMath::Cos(D->HeadingRad); SE += FMath::Sin(D->HeadingRad); ++N; }
				if (N >= 3) { ++Checked; Together += FMath::Sqrt(SN * SN + SE * SE) / N > 0.85; }
				S.OffAt = -1.0;
			}
			if (bCircling) S.OffAt = -1.0;
			S.bWas = bCircling;
			S.Frame = K;
		}
	}
	TestTrue(FString::Printf(TEXT("no spell runs past its style's longest (worst by %.1f s)"), Over), Over <= 0.5);
	TestTrue(FString::Printf(TEXT("circling flocks break off and fly on (%d break-offs, %d spells seen ending)"), Flocks.Stats().BreakOffs, Ended),
		Flocks.Stats().BreakOffs >= 5 && Ended >= 5);
	TestTrue(FString::Printf(TEXT("together: %d of %d flocks on one heading 25 s after breaking off"), Together, Checked),
		Checked >= 3 && Together >= Checked * 8 / 10);
	return true;
}

// Phase 2c (Bean Dec 2: "do animal behaviors change seasonally and with storms? and time of day"): the birds' day, season
// and weather beyond how many there are.
namespace WildlifeTestsLocal
{
	/** A bird row with its own months, activity, habitats and span. */
	FString BirdRow(const TCHAR* Id, const TCHAR* Style, const TCHAR* Habitats, const TCHAR* Months, const TCHAR* Activity, int32 Typical,
		int32 P90, double SpanM = 1.2)
	{
		return FString::Printf(TEXT("{\"id\": \"%s\", \"name\": \"%s\", \"kind\": \"bird\", \"style\": \"%s\", \"size_m\": %g, ")
			TEXT("\"months\": [%s], \"habitats\": [%s], \"activity\": \"%s\", \"group\": {\"typical\": %d, \"p90\": %d}, \"water\": \"any\"}"),
			Id, Id, Style, SpanM, Months, Habitats, Activity, Typical, P90);
	}
	/** Within Within (rad) of a heading. */
	bool Heads(double HeadingRad, double Want, double Within) { return FMath::Abs(FMath::FindDeltaAngleRadians(Want, HeadingRad)) <= Within; }
	int32 IndexOf(const FWildlifeTable& T, const char* Id)
	{
		for (int32 I = 0; I < int32(T.Birds.size()); ++I) if (T.Birds[size_t(I)].Id == Id) return I;
		return -1;
	}
}

// Roost flights: at dusk most cormorant and gull flocks are on their way to the roost (one bearing a world, the same every
// day), at dawn on their way out, at noon going nowhere in particular; ospreys keep to themselves; some evening gull flights
// come down on the water on their way.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifeRoostFlightsTest, "SailingSim.Wildlife.RoostFlights", WildlifeTestsLocal::Flags)
bool FSailingWildlifeRoostFlightsTest::RunTest(const FString&)
{
	using namespace WildlifeTestsLocal;
	const TCHAR* All = TEXT("1,1,1,1,1,1,1,1,1,1,1,1");
	FWildlifeTable T;
	if (!LoadTable(TableJson({ BirdRow(TEXT("cormorant"), TEXT("fast_low"), TEXT("\"open_water\""), All, TEXT("day_roost_dusk"), 4, 30),
		BirdRow(TEXT("gull"), TEXT("flap_hang"), TEXT("\"open_water\""), All, TEXT("day"), 15, 120),
		BirdRow(TEXT("osprey"), TEXT("hover_plunge"), TEXT("\"open_water\""), All, TEXT("day"), 1, 1) }), T, *this)) return false;
	const int32 Corm = IndexOf(T, "cormorant"), Gull = IndexOf(T, "gull"), Osprey = IndexOf(T, "osprey");
	TestTrue(TEXT("cormorants and gulls commute, ospreys don't"),
		CommutesToRoost(T.Birds[size_t(Corm)]) && CommutesToRoost(T.Birds[size_t(Gull)]) && !CommutesToRoost(T.Birds[size_t(Osprey)]));
	TestTrue(TEXT("the commute: in at dusk, out at dawn, none at noon"),
		RoostCommuteAt(17.8, 2.0) > 0.9 && RoostCommuteAt(7.0, 2.0) < -0.9 && RoostCommuteAt(12.0, 60.0) == 0.0 && RoostCommuteAt(22.0, -20.0) == 0.0);
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	{
		FBirdFlocks A, B;
		A.Reset(T, 1);
		B.Reset(T, 99);
		TestTrue(TEXT("a roost is a place: the same bearing whatever the run"), A.RoostBearingOf(Corm) == B.RoostBearingOf(Corm));
	}
	FBirdBudget Budget;
	Budget.Far = 4000; Budget.Mid = 4000; Budget.Near = 4000;
	const FBirdObservers O = At(0.0, 0.0);
	struct FRun { int32 Aligned = 0, Airborne = 0, Flights = 0, Landed = 0; };
	auto Run = [&](double Hour, double Elev, double Toward)
	{
		FBirdFlocks Flocks;
		Flocks.Reset(T, 7);
		Flocks.SetBudget(Budget);
		Flocks.SetDensityScale(6.0);
		FWildlifeConditions C = Noon(1);
		C.LocalHour = Hour;
		C.SunElevationDeg = Elev;
		const double Bearing = Flocks.RoostBearingOf(Corm) + Toward;
		std::unordered_map<uint64, int32> GullAligned;   // gull flocks seen flying the roost's way (frames)
		FRun R;
		const double Dt = 0.1;
		for (int32 K = 0; K < int32(8 * 60 / Dt); ++K)
		{
			Flocks.Update(Dt, C, O, Map);
			if (K % 10) continue;
			for (const FBirdDraw& D : Flocks.Draw())
			{
				if (int32(D.Bird) == Corm && Airborne(D) && D.State != EBirdState::Circling)
				{
					++R.Airborne;
					R.Aligned += Heads(D.HeadingRad, Bearing, PI / 4.0);
				}
				if (int32(D.Bird) != Gull) continue;
				int32& Seen = GullAligned[D.Key >> 8];
				if (Airborne(D) && Heads(D.HeadingRad, Flocks.RoostBearingOf(Gull) + Toward, PI / 4.0)) ++Seen;
				// came down on the water after flying the roost's way for 20 s or more
				if ((D.State == EBirdState::Landing || D.State == EBirdState::OnWater) && Seen >= 20) { ++R.Landed; Seen = -1000000; }
			}
		}
		R.Flights = Flocks.Stats().RoostFlights;
		return R;
	};
	const FRun Dusk = Run(17.8, 2.0, 0.0), Dawn = Run(7.0, 2.0, PI), Noon12 = Run(12.0, 60.0, 0.0);
	auto Share = [](const FRun& R) { return R.Airborne > 0 ? double(R.Aligned) / R.Airborne : 0.0; };
	TestTrue(FString::Printf(TEXT("dusk: cormorants fly to the roost (%.0f%% of %d airborne within 45 deg, %d roost flights)"), 100.0 * Share(Dusk),
		Dusk.Airborne, Dusk.Flights), Dusk.Airborne > 200 && Share(Dusk) > 0.6 && Dusk.Flights >= 5);
	TestTrue(FString::Printf(TEXT("dawn: out from it (%.0f%% of %d)"), 100.0 * Share(Dawn), Dawn.Airborne), Dawn.Airborne > 200 && Share(Dawn) > 0.6);
	TestTrue(FString::Printf(TEXT("noon: any way (%.0f%% of %d, %d roost flights)"), 100.0 * Share(Noon12), Noon12.Airborne, Noon12.Flights),
		Share(Noon12) < 0.45 && Noon12.Flights == 0);
	TestTrue(FString::Printf(TEXT("evening gulls come down on the water on their way (%d flocks)"), Dusk.Landed), Dusk.Landed >= 1);
	return true;
}

// Ahead of a storm front: the thermals end and the soaring birds go first, most flying flocks head low for the shore, the
// swallows come out low just ahead of it, the ducks on the water sit it out; the birds come back once its rain has gone by.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifeStormShelterTest, "SailingSim.Wildlife.StormShelter", WildlifeTestsLocal::Flags)
bool FSailingWildlifeStormShelterTest::RunTest(const FString&)
{
	using namespace WildlifeTestsLocal;
	const TCHAR* All = TEXT("1,1,1,1,1,1,1,1,1,1,1,1");
	FWildlifeTable T;
	if (!LoadTable(TableJson({ BirdRow(TEXT("gull"), TEXT("flap_hang"), TEXT("\"open_water\""), All, TEXT("day"), 6, 20),
		BirdRow(TEXT("vulture"), TEXT("soaring"), TEXT("\"open_water\""), All, TEXT("day"), 3, 10, 1.7),
		BirdRow(TEXT("swallow"), TEXT("insect"), TEXT("\"open_water\""), All, TEXT("day"), 4, 20, 0.33),
		BirdRow(TEXT("duck"), TEXT("raft"), TEXT("\"open_water\""), All, TEXT("day"), 10, 40, 0.7) }), T, *this)) return false;
	const int32 Gull = IndexOf(T, "gull"), Vulture = IndexOf(T, "vulture"), Swallow = IndexOf(T, "swallow"), Duck = IndexOf(T, "duck");
	FWildlifeConditions C = Noon(6);
	C.FrontSpeedMs = 12.0;
	C.FrontMoveDeg = 90.0;
	C.FrontAheadM = 1e9;
	TestTrue(TEXT("no front, no warning"), StormWarning(C) == 0.0);
	C.FrontAheadM = 12.0 * 1500.0;
	TestTrue(TEXT("25 minutes off: none yet"), StormWarning(C) == 0.0);
	C.FrontAheadM = 12.0 * 200.0;
	TestTrue(TEXT("3 minutes off: full"), StormWarning(C) == 1.0);
	C.FrontAheadM = -8000.0;
	TestTrue(TEXT("8 km behind: over"), StormWarning(C) == 0.0);
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	FBirdFlocks Flocks;
	Flocks.Reset(T, 3);
	FBirdBudget Budget;
	Budget.Far = 4000; Budget.Mid = 4000; Budget.Near = 4000;
	Flocks.SetBudget(Budget);
	Flocks.SetDensityScale(6.0);
	const FBirdObservers O = At(0.0, 0.0);
	// the front 25 minutes off at the start, by the camera at 25 minutes, 16 km past it at the end
	const double Dt = 0.1, StartAhead = 12.0 * 1500.0, End = 2850.0;
	struct FWindow { double Sum[4] = {}; double Duck = 0.0, GullFlocks = 0.0, GullExpected = 0.0; int32 N = 0; };
	FWindow Before, Close, After;
	int32 TurnsBefore = -1;
	for (int32 K = 0; K < int32(End / Dt); ++K)
	{
		const double Now = K * Dt;
		C.FrontAheadM = StartAhead - 12.0 * Now;
		Flocks.Update(Dt, C, O, Map);
		if (K % 10) continue;
		FWindow* W = Now > 120.0 && Now < 300.0 ? &Before : (Now > 1320.0 && Now < 1500.0 ? &Close : (Now > 2550.0 ? &After : nullptr));
		if (Now >= 300.0 && TurnsBefore < 0) TurnsBefore = Flocks.Stats().ShelterTurns;
		if (!W) continue;
		++W->N;
		W->GullFlocks += Flocks.FlockCountOf(Gull);
		W->GullExpected += Flocks.ExpectedNow(Gull);
		for (const FBirdDraw& D : Flocks.Draw())
		{
			if (Airborne(D) && D.Bird < 4) W->Sum[D.Bird] += 1.0;
			if (int32(D.Bird) == Duck && D.State == EBirdState::OnWater) W->Duck += 1.0;
		}
	}
	auto Mean = [](const FWindow& W, int32 I) { return W.N ? W.Sum[I] / W.N : 0.0; };
	TestTrue(FString::Printf(TEXT("nobody turns while it is 20 minutes off (%d)"), TurnsBefore), TurnsBefore == 0);
	TestTrue(FString::Printf(TEXT("flocks turn for shelter ahead of it (%d)"), Flocks.Stats().ShelterTurns), Flocks.Stats().ShelterTurns >= 5);
	TestTrue(FString::Printf(TEXT("gulls in the air: %.0f before, %.0f in its last 3 minutes"), Mean(Before, Gull), Mean(Close, Gull)),
		Mean(Before, Gull) > 20.0 && Mean(Close, Gull) < 0.4 * Mean(Before, Gull));
	TestTrue(FString::Printf(TEXT("soaring birds gone well before it: %.1f before, %.2f in its last 3 minutes"), Mean(Before, Vulture),
		Mean(Close, Vulture)), Mean(Before, Vulture) > 3.0 && Mean(Close, Vulture) < 0.05 * Mean(Before, Vulture));
	TestTrue(FString::Printf(TEXT("swallows out low ahead of it: %.0f before, %.0f in its last 3 minutes"), Mean(Before, Swallow),
		Mean(Close, Swallow)), Mean(Close, Swallow) > 1.1 * Mean(Before, Swallow));
	// (fewer arrive, and rafts leave when their stay is up, but none is sent off by the storm)
	TestTrue(FString::Printf(TEXT("ducks on the water sit it out: %.0f before, %.0f in its last 3 minutes"), Before.N ? Before.Duck / Before.N : 0.0,
		Close.N ? Close.Duck / Close.N : 0.0), Close.N && Before.N && Close.Duck / Close.N > 0.3 * Before.Duck / Before.N);
	// (the first fill's flocks keep more gulls in the air for the first minutes: compare flocks against those expected)
	TestTrue(FString::Printf(TEXT("the gulls come back once its rain has gone by: %.0f flocks for %.0f expected (%.0f before)"),
		After.N ? After.GullFlocks / After.N : 0.0, After.N ? After.GullExpected / After.N : 0.0, Before.N ? Before.GullExpected / Before.N : 0.0),
		After.N && Before.N && After.GullFlocks > 0.85 * After.GullExpected && After.GullExpected > 0.99 * Before.GullExpected);
	return true;
}

// Migrant passes: in a bird's first and last months it passes high in big flocks, north in spring and south in fall, the
// pelicans kettling up in thermals first; Franklin's gulls (sky only) are all passing; none out of season.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifeMigrantPassesTest, "SailingSim.Wildlife.MigrantPasses", WildlifeTestsLocal::Flags)
bool FSailingWildlifeMigrantPassesTest::RunTest(const FString&)
{
	using namespace WildlifeTestsLocal;
	FWildlifeTable T;
	if (!LoadTable(TableJson({ BirdRow(TEXT("pelican"), TEXT("heavy_glider"), TEXT("\"open_water\""), TEXT("1,1,1,1,0.05,0.05,0.05,0.05,0.05,1,1,1"),
			TEXT("day"), 24, 150, 2.7),
		BirdRow(TEXT("franklins"), TEXT("flap_hang"), TEXT("\"sky\""), TEXT("0,0,0,0.3,0.3,0,0,0,0,0.3,0.3,0"), TEXT("day"), 8, 30, 0.9),
		BirdRow(TEXT("heron"), TEXT("wading"), TEXT("\"shallows\",\"shore\""), TEXT("1,1,1,1,1,1,1,1,1,1,1,1"), TEXT("day"), 1, 2, 1.8) }),
		T, *this)) return false;
	const int32 Pelican = IndexOf(T, "pelican"), Franklins = IndexOf(T, "franklins"), Heron = IndexOf(T, "heron");
	const FWildBird& P = T.Birds[size_t(Pelican)];
	TestTrue(TEXT("pelicans pass north in April and south in October, not in January or June"),
		MigrationPassage(P, 4) == 1 && MigrationPassage(P, 10) == -1 && MigrationPassage(P, 1) == 0 && MigrationPassage(P, 6) == 0);
	TestTrue(TEXT("Franklin's gulls pass in every month they are here"),
		MigrationPassage(T.Birds[size_t(Franklins)], 4) == 1 && MigrationPassage(T.Birds[size_t(Franklins)], 5) == 1 &&
		MigrationPassage(T.Birds[size_t(Franklins)], 11) == -1 && MigrationPassage(T.Birds[size_t(Franklins)], 7) == 0);
	TestTrue(TEXT("year-round herons never pass"), MigrationPassage(T.Birds[size_t(Heron)], 4) == 0 && MigrationPassage(T.Birds[size_t(Heron)], 10) == 0);
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	FBirdBudget Budget;
	Budget.Far = 4000; Budget.Mid = 4000; Budget.Near = 4000;
	const FBirdObservers O = At(0.0, 0.0);
	struct FRun { int32 Passes = 0, PelicanPasses = 0, Seen = 0, OnWay = 0, High = 0, Kettling = 0, Franklins = 0, FranklinsOnWay = 0; double Bearing = 0.0; };
	auto Run = [&](int32 Month, double Minutes)
	{
		FBirdFlocks Flocks;
		Flocks.Reset(T, 11);
		Flocks.SetBudget(Budget);
		Flocks.SetDensityScale(8.0);
		const FWildlifeConditions C = Noon(Month);
		FRun R;
		R.Bearing = Flocks.MigrationBearing(Month < 7 ? 1 : -1, Month);
		std::unordered_map<uint64, int32> PelicanFlocks;
		const double Dt = 0.1;
		for (int32 K = 0; K < int32(Minutes * 60.0 / Dt); ++K)
		{
			Flocks.Update(Dt, C, O, Map);
			if (K % 10) continue;
			for (const FBirdDraw& D : Flocks.Draw())
			{
				if (int32(D.Bird) == Pelican && (D.Key >> 8) >= FBirdFlocks::MigrantFlockIds) ++PelicanFlocks[D.Key >> 8];
				if (!Airborne(D)) continue;
				if (int32(D.Bird) == Franklins)
				{
					++R.Franklins;
					R.FranklinsOnWay += Heads(D.HeadingRad, R.Bearing, PI / 3.0) && D.Up > 30.0;
				}
				if (int32(D.Bird) != Pelican || (D.Key >> 8) < FBirdFlocks::MigrantFlockIds) continue;
				++R.Seen;
				R.High += D.Up > 60.0;
				if (D.State == EBirdState::Circling) ++R.Kettling;
				else R.OnWay += Heads(D.HeadingRad, R.Bearing, PI / 3.0);
			}
		}
		R.Passes = Flocks.Stats().MigrantPasses;
		R.PelicanPasses = int32(PelicanFlocks.size());
		return R;
	};
	const FRun April = Run(4, 25.0), October = Run(10, 25.0), July = Run(7, 10.0);
	TestTrue(FString::Printf(TEXT("April's passage heads north (%.0f deg), October's south (%.0f deg)"), FMath::RadiansToDegrees(April.Bearing),
		FMath::RadiansToDegrees(October.Bearing)), Heads(April.Bearing, 0.0, PI / 5.0) && Heads(October.Bearing, PI, PI / 5.0));
	for (const FRun* R : { &April, &October })
	{
		const TCHAR* Name = R == &April ? TEXT("April") : TEXT("October");
		TestTrue(FString::Printf(TEXT("%s: migrant passes (%d), pelicans among them (%d flocks, %d bird frames)"), Name, R->Passes, R->PelicanPasses,
			R->Seen), R->PelicanPasses >= 2 && R->Seen > 100);
		TestTrue(FString::Printf(TEXT("%s: the pelicans pass high (%d of %d over 60 m)"), Name, R->High, R->Seen), R->High > R->Seen * 8 / 10);
		TestTrue(FString::Printf(TEXT("%s: on the season's heading once out of the kettle (%d of %d)"), Name, R->OnWay, R->Seen - R->Kettling),
			R->Seen - R->Kettling > 50 && R->OnWay > (R->Seen - R->Kettling) * 8 / 10);
		TestTrue(FString::Printf(TEXT("%s: Franklin's gulls all passing (%d of %d high on the heading)"), Name, R->FranklinsOnWay, R->Franklins),
			R->Franklins > 100 && R->FranklinsOnWay > R->Franklins * 8 / 10);
	}
	TestTrue(FString::Printf(TEXT("pelicans kettle up first (%d bird frames circling in April and October)"), April.Kettling + October.Kettling),
		April.Kettling + October.Kettling > 0);
	TestTrue(FString::Printf(TEXT("none out of season (%d in July)"), July.Passes), July.Passes == 0);
	return true;
}

// Birds on the water ride the waves and paddle a little (Bean Dec 2: "birds on the water do not bob but they should a
// bit. they look fixed in place"): up and down with the surface, tilted with its slope, each bird moving on its own time
// and never far from its place; birds in the air are left alone, landing birds ride it over their last metre and a half.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifeFloatOnWaterTest, "SailingSim.Wildlife.FloatOnWater", WildlifeTestsLocal::Flags)
bool FSailingWildlifeFloatOnWaterTest::RunTest(const FString&)
{
	FBirdDraw Sit;
	Sit.State = EBirdState::OnWater;
	Sit.SizeM = 0.7f;
	Sit.North = 100.0; Sit.East = 200.0; Sit.Up = 0.0;
	Sit.HeadingRad = 0.0f;
	Sit.Key = (uint64(17) << 8) | 3u;
	{
		FBirdDraw D = Sit;
		FloatOnWater(D, 0.3, 0.0, 0.0, 12.0);
		TestTrue(FString::Printf(TEXT("on a 0.3 m crest it sits on the crest (%.3f m)"), D.Up), FMath::Abs(D.Up - 0.3) < 0.02);
		FBirdDraw Ahead = Sit, Right = Sit;
		FloatOnWater(Ahead, 0.0, 0.2, 0.0, 0.0);   // the surface rising to the north, the way it faces (near enough)
		FloatOnWater(Right, 0.0, 0.0, 0.2, 0.0);   // rising to the east, its right
		TestTrue(FString::Printf(TEXT("rising ahead: nose up (%.1f deg)"), FMath::RadiansToDegrees(Ahead.PitchRad)), Ahead.PitchRad > 0.08f);
		TestTrue(FString::Printf(TEXT("rising to its right: right wing up (bank %.1f deg)"), FMath::RadiansToDegrees(Right.BankRad)), Right.BankRad < -0.08f);
	}
	{
		FBirdDraw Fly = Sit;
		Fly.State = EBirdState::Flying;
		Fly.Up = 0.5;
		FloatOnWater(Fly, 0.3, 0.2, 0.2, 5.0);
		TestTrue(TEXT("a bird in the air is left alone"), Fly.Up == 0.5 && Fly.North == Sit.North && Fly.PitchRad == 0.0f && Fly.BankRad == 0.0f);
		FBirdDraw Land = Sit;
		Land.State = EBirdState::Landing;
		Land.Up = 0.75;
		FloatOnWater(Land, 0.3, 0.0, 0.0, 5.0);
		TestTrue(FString::Printf(TEXT("a bird landing 0.75 m up rides half of it (%.3f m)"), Land.Up), FMath::Abs(Land.Up - 0.9) < 1e-6);
	}
	// over two minutes on flat water: it moves, a little, and not in step with the bird beside it
	double MinN = 1e9, MaxN = -1e9, MinH = 1e9, MaxH = -1e9, MinUp = 1e9, MaxUp = -1e9, Apart = 0.0;
	FBirdDraw Other = Sit;
	Other.Key = (uint64(17) << 8) | 4u;
	for (int32 K = 0; K <= 1200; ++K)
	{
		const double T = 100.0 + 0.1 * K;
		FBirdDraw A = Sit, B = Other;
		FloatOnWater(A, 0.0, 0.0, 0.0, T);
		FloatOnWater(B, 0.0, 0.0, 0.0, T);
		MinN = FMath::Min(MinN, A.North); MaxN = FMath::Max(MaxN, A.North);
		MinH = FMath::Min(MinH, double(A.HeadingRad)); MaxH = FMath::Max(MaxH, double(A.HeadingRad));
		MinUp = FMath::Min(MinUp, A.Up); MaxUp = FMath::Max(MaxUp, A.Up);
		Apart = FMath::Max(Apart, FMath::Abs((A.North - Sit.North) - (B.North - Other.North)) + FMath::Abs(double(A.HeadingRad - B.HeadingRad)));
	}
	TestTrue(FString::Printf(TEXT("it paddles round its place (%.2f m), never far (a quarter of its span each way)"), MaxN - MinN),
		MaxN - MinN > 0.1 * Sit.SizeM && MaxN - MinN <= 0.5 * Sit.SizeM + 1e-9);
	TestTrue(FString::Printf(TEXT("and turns a little either way (%.0f deg)"), FMath::RadiansToDegrees(MaxH - MinH)),
		MaxH - MinH > FMath::DegreesToRadians(10.0) && MaxH - MinH < FMath::DegreesToRadians(32.0));
	TestTrue(FString::Printf(TEXT("a small bob of its own (%.1f cm)"), 100.0 * (MaxUp - MinUp)), MaxUp - MinUp > 0.005 && MaxUp - MinUp < 0.05);
	TestTrue(FString::Printf(TEXT("not in step with its neighbour (%.2f)"), Apart), Apart > 0.1);
	return true;
}

// Birds keep clear of boats (Bean Dec 2: "when birds flying low come near a boat they should behave realistically, reacting
// to the boat and veering off. i've seen them fly right through the sails several times"): with low flyers of every kind
// about and four boats moving (the player's J/22 on a circle, another J/22 back and forth, a powerboat, a ship), no bird
// is ever inside a boat's keep-out below her top, flocks turn away for them, and birds still come by close.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWildlifeBoatAvoidanceTest, "SailingSim.Wildlife.BoatAvoidance", WildlifeTestsLocal::Flags)
bool FSailingWildlifeBoatAvoidanceTest::RunTest(const FString&)
{
	using namespace WildlifeTestsLocal;
	// the keep-out itself
	{
		FBirdObservers::FBoat J22;
		J22.North = 100.0; J22.East = 50.0; J22.HeadingRad = 0.5 * PI; J22.LengthM = 6.86; J22.SideM = 2.97; J22.TopM = 9.25;
		double ON = 0.0, OE = 0.0;
		const double R = BoatKeepOutRadius(J22);
		TestEqual(TEXT("a J/22's keep-out reaches as far as her boom eased out"), R, 2.97);
		TestTrue(TEXT("inside amidships"), BoatSideClearance(J22, 100.5, 50.0, ON, OE) < 0.0);
		TestTrue(TEXT("out along her beam there"), ON > 0.99);
		TestTrue(TEXT("clear well abeam"), BoatSideClearance(J22, 110.0, 50.0, ON, OE) > 0.0);
		TestTrue(TEXT("clear well ahead of the bow"), BoatSideClearance(J22, 100.0, 50.0 + 3.43 + R + 0.5, ON, OE) > 0.0);
		TestTrue(TEXT("inside just off the bow"), BoatSideClearance(J22, 100.0, 50.0 + 3.43 + R - 0.5, ON, OE) < 0.0);
	}

	FWildlifeTable T;
	if (!LoadTable(TableJson({ BirdOfSpan(TEXT("gull"), TEXT("flap_hang"), 1.2, 6, 30), BirdOfSpan(TEXT("pelican"), TEXT("heavy_glider"), 2.4, 8, 30),
		BirdOfSpan(TEXT("cormorant"), TEXT("fast_low"), 1.2, 5, 20), BirdOfSpan(TEXT("tern"), TEXT("hover_plunge"), 0.8, 3, 12),
		BirdOfSpan(TEXT("swallow"), TEXT("insect"), 0.35, 6, 30), BirdOfSpan(TEXT("duck"), TEXT("raft"), 0.9, 8, 30) }), T, *this)) return false;
	FWildlifeHabitatMap Map;
	Map.Build(RoundLake(), 0.0, 0.0);
	const FWildlifeConditions C = Noon(6);
	const double Dt = 1.0 / 30.0;
	int32 InsideFrames = 0, Close = 0, Turns = 0, Nudges = 0;
	int64 BirdFrames = 0;
	std::unordered_map<uint64, int32> InsideBirds;
	double Worst = 0.0;
	FString WorstWhat;
	for (const int32 Seed : { 11, 12 })
	{
		FBirdFlocks Flocks;
		Flocks.Reset(T, static_cast<uint64_t>(Seed));
		FBirdBudget All;
		All.Far = 4000; All.Mid = 4000; All.Near = 4000;
		Flocks.SetBudget(All);
		Flocks.SetDensityScale(7.0);   // the density before Dec 5's cut (and more flocks met: fewer come by her), without the lulls
		Flocks.SetBusySpells(false);
		std::unordered_map<uint64, bool> Near;
		const int64 Frames = int64(8 * 60 / Dt);
		for (int64 K = 0; K < Frames; ++K)
		{
			const double Time = K * Dt;
			FBirdObservers O;
			FBirdObservers::FBoat Player, Other, Power, Ship;
			// the player's J/22 on a 250 m circle at 3 m/s (turning to port), the camera 15 m astern and 5 m up
			const double A = Time * 3.0 / 250.0;
			Player.North = 250.0 * FMath::Cos(A); Player.East = 250.0 * FMath::Sin(A); Player.HeadingRad = A + 0.5 * PI; Player.SpeedMs = 3.0;
			Player.LengthM = 6.86; Player.SideM = 2.97; Player.TopM = 9.25; Player.bPlayer = true;
			// another J/22 back and forth 150 m east at 2.5 m/s
			const double Leg = FMath::Fmod(Time * 2.5, 2400.0);
			Other = Player; Other.bPlayer = false; Other.East = 150.0; Other.SpeedMs = 2.5;
			Other.North = Leg < 1200.0 ? -600.0 + Leg : 1800.0 - Leg; Other.HeadingRad = Leg < 1200.0 ? 0.0 : PI;
			// a powerboat on a 400 m circle at 9 m/s, and a ship coming up the lake at 5 m/s
			const double B = -Time * 9.0 / 400.0;
			Power.North = 400.0 * FMath::Cos(B); Power.East = 400.0 * FMath::Sin(B); Power.HeadingRad = B - 0.5 * PI; Power.SpeedMs = 9.0;
			Power.LengthM = 6.4; Power.SideM = 1.2; Power.TopM = 3.0;
			Ship.North = -1200.0 + 5.0 * Time; Ship.East = -400.0; Ship.HeadingRad = 0.0; Ship.SpeedMs = 5.0;
			Ship.LengthM = 230.0; Ship.SideM = 16.0; Ship.TopM = 45.0;
			O.Boats = { Player, Other, Power, Ship };
			O.CamNorth = Player.North - 15.0 * FMath::Cos(Player.HeadingRad);
			O.CamEast = Player.East - 15.0 * FMath::Sin(Player.HeadingRad);
			O.CamUp = 5.0;
			Flocks.Update(Dt, C, O, Map);
			BirdFrames += Flocks.Draw().size();
			for (const FBirdDraw& D : Flocks.Draw())
			{
				for (const FBirdObservers::FBoat& Boat : O.Boats)
				{
					double ON = 0.0, OE = 0.0;
					const double Side = BoatSideClearance(Boat, D.North, D.East, ON, OE);
					if (D.Up < Boat.TopM && Side < 0.0)
					{
						++InsideFrames;
						++InsideBirds[D.Key];
						if (-Side > Worst)
						{
							Worst = -Side;
							WorstWhat = FString::Printf(TEXT("%s state %d %.1f m up, %.1f m inside a boat %.0f m long at %.0f s"),
								UTF8_TO_TCHAR(T.Birds[D.Bird].Id.c_str()), int32(D.State), D.Up, -Side, Boat.LengthM, Time);
						}
					}
					if (Airborne(D) && D.Up < Boat.TopM + 5.0 && Side < 25.0 && !Near[D.Key]) { Near[D.Key] = true; ++Close; }
				}
			}
		}
		Turns += Flocks.Stats().BoatTurns;
		Nudges += Flocks.Stats().BoatNudges;
	}
	TestTrue(FString::Printf(TEXT("no bird inside a boat's keep-out under her top (%d frames, %d birds; worst %s)"), InsideFrames,
		int32(InsideBirds.size()), WorstWhat.IsEmpty() ? TEXT("none") : *WorstWhat), InsideFrames == 0);
	TestTrue(FString::Printf(TEXT("flocks turn away for boats (%d turns), and hardly a bird is set back out of one's room (%d of %lld bird steps)"),
		Turns, Nudges, (long long)BirdFrames), Turns >= 20 && Nudges * 2000 < BirdFrames);
	TestTrue(FString::Printf(TEXT("and birds still come by within 25 m of one (%d birds)"), Close), Close >= 50);
	return true;
}

#endif

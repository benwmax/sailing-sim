#include "Misc/AutomationTest.h"
#include "LakeData.h"
#include "SailingGameMode.h"
#include "Navigation.h"
#include "VoyageForecast.h"
#include "Chart.h"
#include "LakeTerrainActor.h"
#include "AutoTrim.h"
#include "Drills.h"
#include "FixedStepper.h"
#include "LakeTerrain.h"
#include "Ocean.h"
#include "SeaState.h"
#include "SailboatPawn.h"
#include "SailingFrame.h"
#include "WaterSurface.h"
#include "WorldKit.h"
#include "CoastMarinasActor.h"
#include "MarinaActor.h"
#include "WorldStream.h"
#include "Traffic.h"
#include "Waves.h"
#include "Wind.h"
#include "WorldStreaming.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"

#include <algorithm>

#if WITH_DEV_AUTOMATION_TESTS

namespace WorldStreamingTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** A world's lat/lon to its map frame. */
	FVector2D MapOf(const FLakeData& Lake, double LatDeg, double LonDeg)
	{
		const Sailing::FMapPoint P = Lake.Anchor.ToMap({ LatDeg, LonDeg });
		return FVector2D(P.North, P.East);
	}

	/** A whole-grid world's terrain on its own (no json, no houses). */
	bool LoadGrid(const FString& Name, Sailing::FLakeTerrain& Out)
	{
		TArray<uint8> Bytes;
		return FFileHelper::LoadFileToArray(Bytes, *(FLakeData::DefaultDirectory() / (Name + TEXT(".height")))) && Out.LoadHeight(Bytes.GetData(), Bytes.Num());
	}
}

/**
 * World streaming (docs/world-streaming): the rules, without a world. The render origin moves on its 19.2 km lattice once the
 * boat is 20 km from it; the streaming plan loads nearest first and drops only past the keep radius; an index over a whole
 * grid covers it; a window shares its terrain's heights.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWorldStreamingRulesTest, "SailingSim.World.Streaming.Rules", WorldStreamingTestsLocal::Flags)
bool FSailingWorldStreamingRulesTest::RunTest(const FString&)
{
	using namespace Sailing;
	double NX = 0.0, NY = 0.0;
	TestFalse(TEXT("No re-centre within 20 km"), NeedsRecentre(0.0, 0.0, 14000.0, 14000.0, NX, NY));
	TestTrue(TEXT("A re-centre past it"), NeedsRecentre(0.0, 0.0, -20990.0, 24210.0, NX, NY));
	TestEqual(TEXT("... to the lattice point nearest the boat (north)"), NX, -19200.0);
	TestEqual(TEXT("... (east)"), NY, 19200.0);
	TestTrue(TEXT("The lattice is a whole number of tiles and of the water's 480 m and 60 m detail tiles"),
		FMath::IsNearlyZero(FMath::Fmod(kRecentreLatticeM, FTileIndex::kTileM)) && FMath::IsNearlyZero(FMath::Fmod(kRecentreLatticeM, 480.0)) && FMath::IsNearlyZero(FMath::Fmod(kRecentreLatticeM, 60.0)));

	Sailing::FLakeTerrain Bay;
	if (!TestTrue(TEXT("Galveston Bay's grid loads"), WorldStreamingTestsLocal::LoadGrid(TEXT("GalvestonBay"), Bay))) return false;
	const FTileIndex Index = FTileIndex::ForGrid(Bay, FTileIndex::kTileM);
	double MinX, MinY, MaxX, MaxY;
	Index.Bounds(MinX, MinY, MaxX, MaxY);
	TestTrue(TEXT("The index over a whole grid covers it"), MinX <= Bay.GetOriginX() && MinY <= Bay.GetOriginY()
		&& MaxX >= Bay.GetOriginX() + (Bay.GetRows() - 1) * Bay.GetCell() && MaxY >= Bay.GetOriginY() + (Bay.GetCols() - 1) * Bay.GetCell());
	TestEqual(TEXT("... in tiles of 640 cells of 10 m"), Index.GetTiles()[0].Cells, 640);
	// A tile cut from the grid holds the grid's nodes.
	const FTileEntry& E = Index.GetTiles()[Index.Find(3, 2)];
	const std::shared_ptr<const FTerrainTile> Tile = Index.CutTile(E, Bay);
	double MaxErr = 0.0;
	for (int32 K = 0; K < 50; ++K)
	{
		const double X = Tile->OriginX + (K * 37 % 640) * 10.0 + 3.0, Y = Tile->OriginY + (K * 91 % 640) * 10.0 + 7.0;
		MaxErr = FMath::Max(MaxErr, FMath::Abs(Tile->HeightAt(X, Y) - Bay.HeightAt(X, Y)));
	}
	TestTrue(TEXT("A tile cut from the grid is the grid (within 1 cm)"), MaxErr < 0.01);

	// The plan: nearest first; nothing dropped inside the keep radius.
	std::set<int> Resident;
	std::vector<int> Load, Drop;
	FStreamRadii Radii;
	PlanStreaming(Index, 0.0, 0.0, Radii, Resident, -1, Load, Drop);
	TestTrue(TEXT("The plan loads something and drops nothing at the start"), Load.size() > 0 && Drop.empty());
	bool bOrdered = true;
	for (size_t K = 1; K < Load.size(); ++K) bOrdered &= Index.DistanceTo(Index.GetTiles()[Load[K - 1]], 0.0, 0.0) <= Index.DistanceTo(Index.GetTiles()[Load[K]], 0.0, 0.0);
	TestTrue(TEXT("... nearest first"), bOrdered && Index.DistanceTo(Index.GetTiles()[Load[0]], 0.0, 0.0) == 0.0);
	Resident.insert(Load.begin(), Load.end());
	PlanStreaming(Index, 0.0, 0.0, Radii, Resident, -1, Load, Drop);
	TestTrue(TEXT("... and nothing more once they are in"), Load.empty() && Drop.empty());

	// A window shares the heights and answers as the whole grid does.
	const FLakeTerrain Window = Bay.WindowAround(-5000.0, 10000.0, 6000.0);
	TestTrue(TEXT("A window is smaller than its terrain"), Window.GetRows() < Bay.GetRows() && Window.GetCols() < Bay.GetCols());
	TestEqual(TEXT("... and reads the same heights"), Window.HeightAt(-4321.0, 9876.0), Bay.HeightAt(-4321.0, 9876.0));
	const int32 R = FMath::RoundToInt32((-4000.0 - Window.GetOriginX()) / Window.GetCell()), C = FMath::RoundToInt32((11000.0 - Window.GetOriginY()) / Window.GetCell());
	TestEqual(TEXT("... its nodes are the grid's"), Window.NodeHeight(R, C), Bay.HeightAt(Window.GetOriginX() + R * Window.GetCell(), Window.GetOriginY() + C * Window.GetCell()), 1e-6);
	return true;
}

// Compare the local search to an exhaustive scan, including exact tangencies and a jump across the coast.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingStreamingLookupTest, "SailingSim.World.Streaming.Lookup", WorldStreamingTestsLocal::Flags)
bool FSailingStreamingLookupTest::RunTest(const FString&)
{
	using namespace Sailing;
	TArray<uint8> Bytes;
	FTileIndex Index;
	if (!TestTrue(TEXT("Texas index loads"), FFileHelper::LoadFileToArray(Bytes, *(FLakeData::DefaultDirectory() / TEXT("TexasCoast.tiles")))
		&& Index.Parse(Bytes.GetData(), Bytes.Num()))) return false;

	const auto& Entries = Index.GetTiles();
	FTileIndex Base = Index;
	TArray<uint8> OffshoreBytes;
	FTileIndex Pack;
	if (!TestTrue(TEXT("Offshore index loads"), FFileHelper::LoadFileToArray(OffshoreBytes, *(FLakeData::DefaultDirectory() / TEXT("TexasCoast.offshore.tiles")))
		&& Pack.Parse(OffshoreBytes.GetData(), OffshoreBytes.Num()))) return false;
	TestFalse(TEXT("Reject truncated pack"), Base.AppendOffshore(Pack, OffshoreBytes.Num() - 1));
	TestEqual(TEXT("Failed append preserves coast"), Base.GetTiles().size(), Entries.size());
	TestTrue(TEXT("Accept intact pack"), Base.AppendOffshore(Pack, OffshoreBytes.Num()));
	TestFalse(TEXT("Reject overlapping pack"), Base.AppendOffshore(Pack, OffshoreBytes.Num()));
	std::set<int> Resident;
	std::vector<int> Load, Drop;
	for (const double Radius : { 0.0, 6400.0, 26000.0, 1e7 })
	{
		for (int I = 0; I < int(Entries.size()); I += 17)
		{
			double X, Y;
			Index.Corner(Entries[I], X, Y);
			const FStreamRadii Radii{ Radius, Radius + 6000.0 };
			PlanStreaming(Index, X, Y, Radii, Resident, I, Load, Drop);
			std::vector<std::pair<double, int>> Expected;
			std::vector<int> ExpectedDrop;
			for (int K = 0; K < int(Entries.size()); ++K)
			{
				const double D = Index.DistanceTo(Entries[K], X, Y);
				if (Resident.count(K))
				{
					if (D > Radii.KeepM) ExpectedDrop.push_back(K);
				}
				else if (K != I && D <= Radius) Expected.emplace_back(D, K);
			}
			std::sort(Expected.begin(), Expected.end());
			std::vector<int> ExpectedLoad;
			for (const auto& Item : Expected) ExpectedLoad.push_back(Item.second);
			if (!TestTrue(TEXT("Ordered loads and drops match full scan"), ExpectedLoad == Load && ExpectedDrop == Drop)) return false;
			for (int K : Drop) Resident.erase(K);
			Resident.insert(Load.begin(), Load.end());
		}
	}
	return true;
}

/**
 * The Texas coast (Tools/coast/compose_world.py): Galveston Bay's heights unchanged inside its grid, the Gulf passage's
 * reprojected beyond, streamed a tile at a time. A scripted sail from Kemah out through Bolivar Roads into the Gulf and back
 * (60 km each way), forty times faster than a boat, the worker keeping up a read a frame: the tiles under her and around
 * her are always resident, the loader's game-thread side stays under 2 ms a frame, tiles are dropped behind her, and back
 * at the start what is resident is what was resident when she left (within 10%: nothing accumulates).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWorldStreamingSailTest, "SailingSim.World.Streaming.Sail", WorldStreamingTestsLocal::Flags)
bool FSailingWorldStreamingSailTest::RunTest(const FString&)
{
	using namespace WorldStreamingTestsLocal;
	FLakeData Coast;
	if (!TestTrue(TEXT("The Texas coast loads"), Coast.Load(FLakeData::DefaultDirectory(), TEXT("TexasCoast")))) return false;
	TestTrue(TEXT("... as a streamed world"), Coast.bStreamed && !Coast.IsLoaded());
	FWorldStreamer Streamer;
	if (!TestTrue(TEXT("Its tile index reads"), Streamer.Start(Coast, FLakeData::DefaultDirectory(), TEXT("TexasCoast")))) return false;
	TestTrue(TEXT("... streamed, 10 m at its finest"), Streamer.IsStreamed() && Streamer.GetIndex().GetFinestCell() == 10.0);
	const FVector2D Kemah(-310.0, 1100.0);
	const double LoadStart = FPlatformTime::Seconds();
	Streamer.LoadAround(Kemah.X, Kemah.Y, Streamer.Radii.LoadM);
	const double LoadMs = (FPlatformTime::Seconds() - LoadStart) * 1000.0;
	if (!TestTrue(TEXT("The tiles around the start are in"), Coast.IsLoaded())) return false;

	// The bay inside its grid is the bay's bake; the Gulf beyond it the passage's, reprojected.
	Sailing::FLakeTerrain Bay, Gulf;
	if (!LoadGrid(TEXT("GalvestonBay"), Bay) || !LoadGrid(TEXT("GulfPassage"), Gulf)) return false;
	double BayErr = 0.0;
	for (int32 K = 0; K < 200; ++K)
	{
		const double X = -12000.0 + (K * 7919 % 20000), Y = -4000.0 + (K * 104729 % 26000);
		BayErr = FMath::Max(BayErr, FMath::Abs(Coast.Terrain.HeightAt(X, Y) - Bay.HeightAt(X, Y)));
	}
	TestTrue(TEXT("Inside Galveston Bay's grid the heights are its own (within 1 cm)"), BayErr < 0.01);

	// The sail: Kemah, down the ship channel, out through Bolivar Roads and the jetties, then southwest along the beach to
	// San Luis Pass, and back.
	FLakeData GulfData;
	GulfData.Anchor = Sailing::FGeoAnchor(29.33, -94.69);
	const TArray<FVector2D> Out = { Kemah, FVector2D(-5490.0, 13990.0), FVector2D(-20990.0, 24210.0), MapOf(Coast, 29.315, -94.665),
		MapOf(Coast, 29.285, -94.62), MapOf(Coast, 29.10, -94.85), MapOf(Coast, 28.99, -95.06) };
	TArray<FVector2D> Legs = Out;
	for (int32 K = Out.Num() - 2; K >= 0; --K) Legs.Add(Out[K]);   // and back
	const double BayX0 = Bay.GetOriginX(), BayY0 = Bay.GetOriginY();
	const double BayX1 = BayX0 + (Bay.GetRows() - 1) * Bay.GetCell(), BayY1 = BayY0 + (Bay.GetCols() - 1) * Bay.GetCell();
	const Sailing::FTileIndex& Index = Streamer.GetIndex();
	const int64 StartBytes = Streamer.ResidentBytes();
	const int32 StartTiles = Streamer.NumResident();
	int64 MaxBytes = StartBytes;
	double Sailed = 0.0, WorstTickMs = 0.0, GulfErr = 0.0;
	int32 Frames = 0, Missing = 0, NearMissing = 0, GulfSamples = 0;
	Streamer.ResetLongest();
	double OffshoreKm = 0.0;
	for (int32 L = 1; L < Legs.Num(); ++L)
	{
		const FVector2D A = Legs[L - 1], B = Legs[L];
		const double Len = FVector2D::Distance(A, B);
		for (double S = 0.0; S < Len; S += 10.0, Sailed += 10.0, ++Frames)
		{
			const FVector2D P = A + (B - A) * (S / Len);
			Streamer.Tick(P.X, P.Y);
			WorstTickMs = FMath::Max(WorstTickMs, Streamer.LastTickMs());
			Streamer.WaitForWorker();
			MaxBytes = FMath::Max(MaxBytes, Streamer.ResidentBytes());
			// The tile under her and every tile within 2 km of her.
			for (int32 K = 0; K < int32(Index.GetTiles().size()); ++K)
			{
				const double D = Index.DistanceTo(Index.GetTiles()[K], P.X, P.Y);
				if (D == 0.0 && !Streamer.IsResident(K)) ++Missing;
				else if (D < 2000.0 && !Streamer.IsResident(K)) ++NearMissing;
			}
			// Offshore, beyond the bay's grid (and its kilometre of blend): the passage's heights, at the same lat/lon.
			const bool bOffshore = P.X < BayX0 - 1000.0 || P.X > BayX1 + 1000.0 || P.Y < BayY0 - 1000.0 || P.Y > BayY1 + 1000.0;
			if (bOffshore) OffshoreKm += 0.01;
			if (bOffshore && Frames % 50 == 0)
			{
				const Sailing::FLatLon Geo = Coast.Anchor.ToLatLon({ P.X, P.Y });
				const Sailing::FMapPoint G = GulfData.Anchor.ToMap(Geo);
				GulfErr = FMath::Max(GulfErr, FMath::Abs(Coast.Terrain.HeightAt(P.X, P.Y) - Gulf.HeightAt(G.North, G.East)));
				++GulfSamples;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("Start: %d tiles in %.0f ms (%.1f MB). Sailed %.1f km out and back (%.1f km beyond the bay's grid) in %d frames: %d loads, %d drops; back at the start %d tiles (%.1f MB; most on the way %.1f MB); worst game-thread tick %.3f ms; Gulf heights against the passage's within %.2f m (%d points)"),
		StartTiles, LoadMs, StartBytes / 1e6, Sailed / 1000.0, OffshoreKm, Frames, Streamer.NumLoads(), Streamer.NumDrops(), Streamer.NumResident(),
		Streamer.ResidentBytes() / 1e6, MaxBytes / 1e6, WorstTickMs, GulfErr, GulfSamples));
	TestTrue(TEXT("A sail of more than 30 km each way, into the Gulf beyond the bay's grid"), Sailed >= 60000.0 && OffshoreKm > 10.0);
	TestEqual(TEXT("The tile under the boat is always resident"), Missing, 0);
	TestEqual(TEXT("... and every tile within 2 km"), NearMissing, 0);
	TestTrue(TEXT("Tiles came and went on the way"), Streamer.NumLoads() > 0 && Streamer.NumDrops() > 0);
	TestTrue(TEXT("No game-thread hitch over 2 ms from the loader"), WorstTickMs < 2.0);
	// Back at the start (the reads queued on the way in finished): everything within the load radius is in, nothing past
	// the keep radius is (the tiles between the two stay from the way out: the gap that stops a tile on the edge coming and
	// going), and no more than all of that. The plan is made every tenth of a tile, hence that much slack.
	for (int32 K = 0; K < 200; ++K) { Streamer.Tick(Kemah.X, Kemah.Y); Streamer.WaitForWorker(); }
	const double Slack = 0.1 * Index.GetTileM();
	int32 Beyond = 0, Unloaded = 0;
	int64 KeepBytes = 0;
	for (int32 K = 0; K < int32(Index.GetTiles().size()); ++K)
	{
		const Sailing::FTileEntry& E = Index.GetTiles()[K];
		const double D = Index.DistanceTo(E, Kemah.X, Kemah.Y);
		if (D <= Streamer.Radii.KeepM + Slack) KeepBytes += int64(E.Cells + 1) * (E.Cells + 1) * 2;
		if (D > Streamer.Radii.KeepM + Slack && Streamer.IsResident(K)) ++Beyond;
		if (D <= Streamer.Radii.LoadM - Slack && !Streamer.IsResident(K)) ++Unloaded;
	}
	TestTrue(TEXT("Back at the start nothing beyond the keep radius is resident and everything within the load radius is"), Beyond == 0 && Unloaded == 0);
	TestTrue(TEXT("... so what is resident is bounded by the keep radius (nothing accumulates)"), Streamer.ResidentBytes() <= KeepBytes);
	TestTrue(TEXT("Offshore the heights are the Gulf passage's (within 0.5 m, resampled)"), GulfSamples > 0 && GulfErr < 0.5);
	Streamer.Stop();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingFloridaCurrentTest, "SailingSim.World.Streaming.FloridaCurrent", WorldStreamingTestsLocal::Flags)
bool FSailingFloridaCurrentTest::RunTest(const FString&)
{
	using namespace Sailing;
	FLakeData Lake;
	if (!Lake.Load(FLakeData::DefaultDirectory(), TEXT("MiamiBimini")) || Lake.LaunchSpots.Num() != 13) return false;
	FTideModel Invalid;
	const uint8_t ShortField[] = {'S', 'S', 'O', 'C'};
	TestFalse(TEXT("Reject truncated current"), Invalid.LoadOceanCurrent(ShortField, sizeof(ShortField)));
	const FTideModel& Flow = Lake.Tides;
	const Vec3 Core = Flow.CurrentAt(-9000, 35000, 0);
	TestTrue(TEXT("Core sets north at about three knots"), Core.X > 1.5 && Core.X <= 1.581 && std::abs(Core.Y) < 0.1);
	TestEqual(TEXT("Steady through tidal cycle"), Flow.CurrentAt(-9000, 35000, 21600).X, Core.X);
	for (int I : {3, 4})
	{
		const auto& Spot = Lake.LaunchSpots[I];
		const Vec3 V = Flow.CurrentAt(Spot.X, Spot.Y, 0);
		TestTrue(*Spot.Name, V.X == 0 && V.Y == 0);
	}
	TestEqual(TEXT("Outside field"), Flow.CurrentAt(1e6, 0, 0).X, 0.0);
	// A due-east six-knot boat needs a southerly component to hold its ground track.
	double Course = 0;
	const FVector2D Current(Core.X, Core.Y);
	TestTrue(TEXT("Six knots can hold track"), SailingNav::CourseThroughWater(90, 6 * kKnot, Current, Course));
	TestEqual(TEXT("Corrected north velocity"), Core.X + 6 * kKnot * std::cos(FMath::DegreesToRadians(Course)), 0.0, 1e-6);
	double Other = 0;
	TestFalse(TEXT("Cannot overcome cross current"), SailingNav::CourseThroughWater(90, 2 * kKnot, Current, Other));
	TestFalse(TEXT("Cannot stem opposing current"), SailingNav::CourseThroughWater(180, 2 * kKnot, Current, Other));
	TestTrue(TEXT("Westbound also steers south"), SailingNav::CourseThroughWater(270, 6 * kKnot, Current, Other) && Other < 270 && Other > 230);
	// Midpoint of a 400 m cell on the steep western flank.
	const double Mean = (Flow.CurrentAt(-9110, 28640, 0).X + Flow.CurrentAt(-9110, 29040, 0).X) / 2;
	TestEqual(TEXT("Interpolated velocity"), Flow.CurrentAt(-9110, 28840, 0).X, Mean, 1e-8);
	FBoatModel Boat;
	Boat.Reset(-9000, 35000, 0, 0);
	Boat.GetMutableState().Velocity = Core;
	FWindParams P;
	P.SpeedKnots = 0;
	const FWindField Calm(P);
	FBoatControls Slack;
	Slack.MainSheet = Slack.JibSheet = 1;
	for (int I = 0; I < 120 * PhysicsHz; ++I)
	{
		const Vec3 O = Boat.OriginPosition();
		Boat.SetWaterCurrent(Flow.CurrentAt(O.X, O.Y, I * PhysicsDt));
		Boat.Step(PhysicsDt, Slack, Calm);
	}
	const double Drift = Boat.OriginPosition().X + 9000;
	AddInfo(FString::Printf(TEXT("Florida Current %.2f kn, 120 s drift %.1f m north, correction at 6 kn %.1f degrees"), Core.X / kKnot, Drift, Course - 90));
	TestTrue(TEXT("Boat carried north with little way through water"), Drift > 165 && Drift < 200 && std::abs(Boat.GetTelemetry().SpeedThroughWater) < 0.3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIslandPortsTest, "SailingSim.World.Streaming.IslandPorts", WorldStreamingTestsLocal::Flags)
bool FIslandPortsTest::RunTest(const FString&)
{
	using namespace Sailing;
	ASailboatPawn::FPassageTank Tank;
	Tank.Run(0.,0.,86400.);
	TestEqual(TEXT("No burn while alongside"),Tank.Remaining,1.);
	Tank.Run(-.5,0.,6.*3600.);
	TestEqual(TEXT("Half astern for six hours"),Tank.Remaining,.75);
	Tank.Run(0.,1.,12.*3600.);
	TestEqual(TEXT("Opposing engines run tank dry"),Tank.Remaining,0.);
	TestEqual(TEXT("Refill empty tank"),Tank.Fill(),1.);
	TestEqual(TEXT("No extra fuel when full"),Tank.Fill(),0.);
	const auto Morning = ASailingGameMode::NextMorning(UnixSecondsUtc(2027,1,1,2,0), -5);
	TestTrue(TEXT("Year rollover to 07:00"), Morning == FDateTime(2027,1,1,7));
	TestTrue(TEXT("Before sunrise stays on this date"), ASailingGameMode::NextMorning(UnixSecondsUtc(2027,1,1,8,0),-5) == Morning);
	TestTrue(TEXT("Morning after spring transition"), ASailingGameMode::EasternOffset(FDateTime(2027,3,14,7)) == -4);
	TestTrue(TEXT("Morning after autumn transition"), ASailingGameMode::EasternOffset(FDateTime(2027,11,7,7)) == -5);
	FLakeData Lake;
	FWorldStreamer Streamer;
	const FString Dir = FLakeData::DefaultDirectory();
	if (!Lake.Load(Dir,TEXT("MiamiBimini")) || !Streamer.Start(Lake,Dir,Lake.FileName) || Lake.LaunchSpots.Num()!=13) return false;
	for (int I=7; I<Lake.LaunchSpots.Num(); ++I)
	{
		const auto& S = Lake.LaunchSpots[I];
		Streamer.LoadAround(S.X,S.Y,Streamer.Radii.LoadM);
		const auto* Face = Lake.NearestGuestFace({S.X,S.Y},45.);
		if (!TestTrue(*S.Name, Face && S.Name.StartsWith(Face->Name) && S.ClearM > 18. && Lake.Terrain.DepthAt(S.X,S.Y)>2.)) return false;
		FBoatModel Guest;
		Guest.SetTerrain(&Lake.Terrain);
		Guest.SetObstacles(&Lake.Obstacles);
		Guest.Reset(S.X,S.Y,S.HeadingDeg*kDegToRad,3.*kKnot);
		TestTrue(TEXT("Approach guidance"), Lake.GuestBerth(Guest)==FLakeData::EBerth::Approach);
		const auto Mid = (Face->A+Face->B)*.5;
		if (I>=10)
		{
			FString Port;
			const FVector2D Player(S.X,S.Y);
			const auto Lane = ACoastMarinasActor::ChannelLoop(Lake,Player,1250.,Port);
			if (!TestEqual(*S.Name,Lane.Num(),4)) return false;
			TestEqual(TEXT("Local tender name"),Port,Face->Name);
			const auto Along = (Face->B-Face->A).GetSafeNormal();
			const FVector2D Out(-Along.Y,Along.X);
			FTrafficSim Traffic;
			const FWindField Wind{FWindParams{}};
			Traffic.SetWorld(&Wind,nullptr,&Lake.Terrain);
			for (int K : {0,2})
			{
				const auto Start = Lane[K]*.76+Lane[K+1]*.24;
				TestTrue(TEXT("Launch separation"),(Start-Player).Size()>65.);
				std::vector<std::pair<double,double>> Legs;
				for (int J=1; J<=4; ++J)
				{
					const auto P = Lane[(K+J)%4];
					Legs.emplace_back(P.X,P.Y);
				}
				const auto D = (Lane[K+1]-Start).GetSafeNormal();
				const int Id = Traffic.AddPower(ETrafficKind::Powerboat,Start.X,Start.Y,FMath::Atan2(D.Y,D.X),std::move(Legs),"Tender");
				auto& V = *Traffic.Find(Id);
				V.WaypointRadiusM = 14.;
				V.CruiseFraction = 6./V.Power.Type.CruiseKnots;
				V.Power.Speed = V.Power.OrderedSpeed = 6.*kKnot;
				V.Power.VX = D.X*V.Power.Speed;
				V.Power.VY = D.Y*V.Power.Speed;
			}
			FString Away;
			TestTrue(TEXT("Leave the circuit behind offshore"),
				ACoastMarinasActor::ChannelLoop(Lake,Mid+Out*2000.,1550.,Away).IsEmpty());
			double Depth = 1.e6, Clearance = 1.e6, Separation = 1.e6, WakeReach = 0.;
			int Turns[2] = {};
			for (int Step=0; Step<2400; ++Step)
			{
				const auto& Boats = Traffic.GetVessels();
				const auto A = Boats[0].RouteIndex, B = Boats[1].RouteIndex;
				Traffic.Step(.1);
				Turns[0] += A!=Boats[0].RouteIndex;
				Turns[1] += B!=Boats[1].RouteIndex;
				const auto& First = Boats[0].Power;
				const auto& Second = Boats[1].Power;
				Separation = FMath::Min(Separation,FVector2D(First.X-Second.X,First.Y-Second.Y).Size());
				for (const auto& V : Boats)
				{
					const FVector2D P(V.Power.X,V.Power.Y);
					Depth = FMath::Min(Depth,Lake.Terrain.DepthAt(P.X,P.Y));
					Clearance = FMath::Min(Clearance,(P-Mid)|Out);
					// Use the initial straight runs, before the wake fades on turns.
					if (!Turns[0] && !Turns[1])
					{
						const auto Wake = FKelvinWake::SourceFor(V,Traffic.GetTime());
						WakeReach = FMath::Max(WakeReach,FKelvinWake::ReachHeight(Wake,Player.X,Player.Y));
					}
				}
			}
			AddInfo(FString::Printf(TEXT("%s tender turns %d/%d, minimum depth %.2f m, pier offset %.1f m"),*Port,Turns[0],Turns[1],Depth,Clearance));
			AddInfo(FString::Printf(TEXT("%s minimum tender separation %.1f m, peak wake reach at launch %.1f mm"),*Port,Separation,WakeReach*1000.));
			TestTrue(TEXT("Tenders maintain launch spacing"),Separation>55.);
			TestTrue(TEXT("Tender wake reaches the guest launch"),WakeReach>.001);
			TestTrue(TEXT("Both tenders complete a circuit outside the approach"),Turns[0]>=4 && Turns[1]>=4 && Depth>=1.25 && Clearance>45.);
		}
		for (double Heading : {0.,180.})
		{
			Guest.Reset(Mid.X+12., Mid.Y + (Face->B.X > Face->A.X ? 2.7 : -2.7), Heading*kDegToRad,0.);
			std::vector<FMooringLine> Lines;
			TestTrue(*FString::Printf(TEXT("%s tie-up %.0f"), *S.Name, Heading), Lake.GuestBerth(Guest,&Lines)==FLakeData::EBerth::Ready && Lines.size()==2);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVoyageTest, "SailingSim.World.Streaming.Voyage", WorldStreamingTestsLocal::Flags)
bool FVoyageTest::RunTest(const FString&)
{
	FLakeData Lake;
	FVoyage Plan;
	const FVector2D Start(0., 0.), A(1852., 0.), B(1852., 1852.);
	TestTrue(TEXT("Add first"), Plan.Append(Lake, Start, TEXT("One"), A, false));
	TestFalse(TEXT("Duplicate refused"), Plan.Append(Lake, Start, TEXT("Duplicate"), A, false));
	TestTrue(TEXT("Add second"), Plan.Append(Lake, Start, TEXT("Two"), B, false));
	TestEqual(TEXT("Two legs"), Plan.RemainingNm(Lake.Anchor,Start), 2., .001);
	TestEqual(TEXT("Overnight ETA"), Plan.Arrival(2., 23*3600+50*60), FString(TEXT("00:14 +1d")));
	TestFalse(TEXT("Out of order"), Plan.Advance(B));
	TestTrue(TEXT("First arrival"), Plan.Advance(A));
	Plan.Position = {1852.,926.};
	Plan.Heading = 90.;
	Plan.Knots = 7;
	const FString File = FPaths::CreateTempFilename(*FPaths::ProjectSavedDir(), TEXT("VoyageTest"), TEXT(".json"));
	FVoyage Copy;
	TestTrue(TEXT("Save"), Plan.Save(File, TEXT("Test")));
	TestFalse(TEXT("Reject another frame"), Copy.Load(File,TEXT("Other")));
	TestTrue(TEXT("Read from disk"), Copy.Load(File,TEXT("Test")));
	TestTrue(TEXT("Position and speed"), Copy.Position == Plan.Position && Copy.Heading == Plan.Heading && Copy.Knots == 7);
	TestEqual(TEXT("Resume on next leg"), Copy.Next, 1);
	TestEqual(TEXT("Half mile to go"), Copy.RemainingNm(Lake.Anchor,Copy.Position), .5, .001);
	TestTrue(TEXT("Undo last"), Copy.Undo());
	TestFalse(TEXT("Protect completed legs"), Copy.Undo());
	FFileHelper::SaveStringToFile(TEXT("{}"), *File);
	TestFalse(TEXT("Reject damaged save"), Copy.Load(File,TEXT("Test")));
	IFileManager::Get().Delete(*File);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVoyageTakeoverTest, "SailingSim.World.Streaming.VoyageTakeover", WorldStreamingTestsLocal::Flags)
bool FVoyageTakeoverTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game,false,TEXT("VoyagePilotTest"));
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay();
	ASailboatPawn* P = World->SpawnActor<ASailboatPawn>();
	if (TestNotNull(TEXT("Pilot boat"),P))
	{
		TestFalse(TEXT("Manual by default"),P->IsVoyagePilotOn());
		P->bVoyagePilot = true;
		P->HeldAxes.Add(TEXT("Tiller"),.01f);
		P->ApplyHeldInputs(1.f/60.f);
		TestTrue(TEXT("Ignore stick drift"),P->IsVoyagePilotOn());
		P->HeldAxes.Add(TEXT("Tiller"),-.75f);
		P->ApplyHeldInputs(1.f/60.f);
		TestFalse(TEXT("Manual input drops pilot"),P->IsVoyagePilotOn());
		TestTrue(TEXT("Player owns the rudder immediately"),P->Controls.Tiller<0.);
	}
	World->EndPlay(EEndPlayReason::Quit);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVoyageDepartureTest, "SailingSim.World.Streaming.VoyageDeparture", WorldStreamingTestsLocal::Flags)
bool FVoyageDepartureTest::RunTest(const FString&)
{
	FLakeData Lake;
	FChartData Chart;
	FVoyage Trip;
	FVoyageForecast Model;
	const FVector2D Here(0,0), End(0,9260);
	Trip.Append(Lake,Here,TEXT("East"),End,false);
	auto Open = [](FVector2D){ return 20.; };
	Model.Weather = [](double){ return FVoyage::FConditions{12.,0.,0.}; };
	auto Best = Model.BestDeparture(Trip,Here,Chart,Open,1.16,1.e20);
	TestEqual(TEXT("Fair wind favours immediate departure"),Best.WaitHours,0);
	TestEqual(TEXT("Includes sailing time"),Best.ArrivalSeconds,3600.,.1);
	Model.Tide = [](FVector2D,double T) { return T>=10000. ? .6 : 0.; };
	auto Bar = [](FVector2D P){ return P.Y>9100. ? 1.4 : 15.; };
	Best = Model.BestDeparture(Trip,Here,Chart,Bar,1.16,1.e20);
	TestEqual(TEXT("Wait until bank opens"),Best.WaitHours,2);
	TestEqual(TEXT("Includes two hours waiting"),Best.ArrivalSeconds,10800.,.1);
	// Both hourly endpoints are afloat, but low water strands the boat in between.
	Model.Tide = [](FVector2D P,double T) {
		if (P.Y<10. && T>=1500. && T<=2100.) return -.5;
		return T>=10000. ? .6 : 0.;
	};
	auto Anchorage = [Bar](FVector2D P){ return P.Y<10. ? 2. : Bar(P); };
	TestEqual(TEXT("No departure after grounding during wait"),
		Model.BestDeparture(Trip,Here,Chart,Anchorage,1.16,1.e20).WaitHours,-1);
	TestEqual(TEXT("Deeper anchorage can wait for the same bar"),
		Model.BestDeparture(Trip,Here,Chart,Bar,1.16,1.e20).WaitHours,2);
	Model.Tide = [](FVector2D,double) { return 0.; };
	TestEqual(TEXT("Closed all day"),Model.BestDeparture(Trip,Here,Chart,Bar,1.16,1.e20).WaitHours,-1);
	for (double From : {90.,270.})
	{
		Model.Weather = [From](double){ return FVoyage::FConditions{12.,From,0.}; };
		FVoyage Trial = Trip;
		if (!TestTrue(TEXT("Add a layline"),Model.SailTurns(Trial,Here,Chart,Open,1.16,1.e20,0.))) return false;
		TestEqual(TEXT("Manoeuvre name"),Trial.Marks[0].Key,From==90. ? FString(TEXT("Tack")) : FString(TEXT("Gybe")));
		const auto Preferred = Trial.Marks[0].Value;
		auto& Rock = Chart.Hazards.AddDefaulted_GetRef();
		Rock.Kind = TEXT("Rock");
		Rock.Points.Add(Preferred);
		FVoyage Opposite = Trip;
		if (!TestTrue(TEXT("Take opposite layline around charted rock"),
			Model.SailTurns(Opposite,Here,Chart,Open,1.16,1.e20,0.))) return false;
		TestTrue(TEXT("Alternate turn lies across track"),Preferred.X*Opposite.Marks[0].Value.X<0.);
		TestEqual(TEXT("Alternate passes full clearance check"),
			Model.FirstBlockedLeg(Opposite,Here,Chart,Open,1.16,1.e20),INDEX_NONE);
		auto& OtherRock = Chart.Hazards.AddDefaulted_GetRef();
		OtherRock.Points.Add(Opposite.Marks[0].Value);
		FVoyage BothBlocked = Trip;
		TestFalse(TEXT("Neither layline is open"),Model.SailTurns(BothBlocked,Here,Chart,Open,1.16,1.e20,0.));
		TestEqual(TEXT("Rejected manoeuvres leave plan intact"),BothBlocked.Marks.Num(),1);
		Chart.Hazards.Reset();
		TestTrue(TEXT("Preserve destination and undo"),Trial.Marks.Last().Value==End && Trial.Undo() && Trial.Marks.IsEmpty());
		auto Walls = [](FVector2D P){ return FMath::Abs(P.X)>100. ? -1. : 15.; };
		TestFalse(TEXT("No turn through land"),Model.SailTurns(Trip,Here,Chart,Walls,1.16,1.e20,0.));
		TestEqual(TEXT("Keep original if blocked"),Trip.Marks.Num(),1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVoyageFlowTest, "SailingSim.World.Streaming.VoyageFlow", WorldStreamingTestsLocal::Flags)
bool FVoyageFlowTest::RunTest(const FString&)
{
	using namespace Sailing;
	FVoyageForecast M;
	FVoyage Plan;
	for (int I=0; I<int(EBoatType::Count); ++I)
	{
		M.Configure(EBoatType(I),Plan);
		TestTrue(TEXT("Fleet has usable upwind, reaching and running speeds"),
			!M.Polar.IsEmpty() && M.Speed(10.,0.)>0. && M.Speed(10.,90.)>0. && M.Speed(10.,180.)>0.);
	}
	M.Configure(EBoatType::J22,Plan);
	TestEqual(TEXT("J22 10 kn reach"), M.Speed(10.,90.),6.1,.001);
	TestEqual(TEXT("Beat VMG"), M.Speed(10.,0.),3.87,.001);
	TestEqual(TEXT("Interpolate reach"), M.Speed(8.,90.),5.5,.001);
	TestEqual(TEXT("No wind"), M.Speed(0.,90.),0.);
	M.Configure(EBoatType::Sunfish,Plan);
	TestTrue(TEXT("Different boat, different speed"), M.Speed(10.,90.)<6.);
	Plan.bBoatSpeed = false;
	M.Configure(EBoatType::J22,Plan);
	TestEqual(TEXT("Manual reach override"),M.Speed(12.,90.),5.,.001);
	M.Weather = [](double) { return FVoyage::FConditions{12.,0.,0.}; };
	const FVector2D A(0,0), B(0,9260);
	FVector2D Flow(0.,kKnot);
	M.Current = [&Flow](FVector2D,double) { return Flow; };
	TestEqual(TEXT("Following current"), M.Leg(A,B,0.).Seconds,3000.,.1);
	Flow.Y = -kKnot;
	TestEqual(TEXT("Opposing current"), M.Leg(A,B,0.).Seconds,4500.,.1);
	Flow = {kKnot,0.};
	const auto Cross = M.Leg(A,B,0.);
	TestTrue(TEXT("Steer south into northward set"),Cross.Correction>10. && Cross.Correction<14. && Cross.Seconds>3600.);
	Flow = {8.,0.};
	TestTrue(TEXT("Unable to hold track"),M.Leg(A,B,0.).Seconds<0.);
	Flow = FVector2D::ZeroVector;
	FLakeData Lake;
	FChartData Chart;
	Plan.Append(Lake,A,TEXT("Bank"),B,false);
	auto Bank = [](FVector2D P) { return P.Y>9000. ? 1.4 : 6.; };
	M.Tide = [](FVector2D,double T) { return T/7200.; };
	TestTrue(TEXT("Shoal opens at estimated arrival"),Plan.RouteLast(A,Chart,Bank,1.16,1.e20,&M));
	M.Tide = [](FVector2D,double T) { return .5-T/7200.; };
	TestEqual(TEXT("Recheck finds drying leg"),M.FirstBlockedLeg(Plan,A,Chart,Bank,1.16,1.e20),0);
	TestFalse(TEXT("Shoal dries on ebb"),Plan.RouteLast(A,Chart,Bank,1.16,1.e20,&M));
	M.Tide = [](FVector2D,double T) { return T/7200.; };
	Flow.Y = 3.*kKnot;
	TestFalse(TEXT("Early arrival before rising tide"),Plan.RouteLast(A,Chart,Bank,1.16,1.e20,&M));
	M.Tide = [](FVector2D,double) { return 3.; };
	TestFalse(TEXT("High tide cannot open missing data"),Plan.RouteLast(A,Chart,[](FVector2D){return 0.;},1.16,1.e20,&M));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVoyageRouteTest, "SailingSim.World.Streaming.VoyageRouting", WorldStreamingTestsLocal::Flags)
bool FVoyageRouteTest::RunTest(const FString&)
{
	FLakeData Lake;
	FChartData Chart;
	FVoyage Trip;
	const FVector2D Start(0,0), End(0,18520);
	Trip.Append(Lake,Start,TEXT("East"),End,false);
	auto Hours = [&](double Wind,double From,double Rain)
	{
		return Trip.ForecastHours(Lake.Anchor,Start,[=](double){ return FVoyage::FConditions{Wind,From,Rain}; });
	};
	TestEqual(TEXT("Beam reach at planning speed"), Hours(12,0,0),2.,.001);
	TestTrue(TEXT("Beating takes longer"), Hours(12,90,0)>3.);
	TestTrue(TEXT("Gale and rain slow progress"), Hours(30,0,1)>2.);
	TestTrue(TEXT("Calm exceeds forecast horizon"), Hours(0,0,0)<0.);
	TestEqual(TEXT("Breeze builds after one hour"), Trip.ForecastHours(Lake.Anchor,Start,[](double T)
		{ return FVoyage::FConditions{T<3600.?6.:12.,0.,0.}; }),2.5,.001);
	auto& Reef = Chart.Hazards.AddDefaulted_GetRef();
	Reef.Points.Add({0,14000});
	Reef.Kind = TEXT("Reef");
	auto Depth = [](FVector2D P)
	{
		if (FVector2D::Distance(P,{0,3500}) < 420.) return -4.;
		if (FVector2D::Distance(P,{0,9500}) < 600.) return 1.4;
		return 18.;
	};
	if (!TestTrue(TEXT("Find a detour"),Trip.RouteLast(Start,Chart,Depth,1.16,1.e20))) return false;
	TestTrue(TEXT("Intermediate turns added"),Trip.Marks.Num()>1);
	auto Previous = Start;
	for (const auto& Mark : Trip.Marks)
	{
		for (int I=0; I<=2000; ++I)
		{
			const auto P = FMath::Lerp(Previous,Mark.Value,I/2000.);
			if (Depth(P)<1.76 || FVector2D::Distance(P,Reef.Points[0])<50.) return false;
		}
		Previous = Mark.Value;
	}
	TestTrue(TEXT("Undo entire routed group"),Trip.Undo() && Trip.Marks.IsEmpty());
	Trip.Append(Lake,Start,TEXT("Shoal"),{0,9500},false);
	TestFalse(TEXT("No unsafe destination"),Trip.RouteLast(Start,Chart,Depth,1.16,1.e20));
	TestTrue(TEXT("Shallow draft can pass"),Trip.RouteLast(Start,Chart,Depth,.5,1.e20));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBahamasThroughTest, "SailingSim.World.Streaming.BahamasThrough", WorldStreamingTestsLocal::Flags)
bool FBahamasThroughTest::RunTest(const FString&)
{
	FLakeData Lake;
	FWorldStreamer Streamer;
	const FString Dir = FLakeData::DefaultDirectory();
	if (!Lake.Load(Dir,TEXT("MiamiBimini")) || !Streamer.Start(Lake,Dir,Lake.FileName) || Lake.LaunchSpots.Num()!=13) return false;
	auto Spot = [&](int I) { return FVector2D(Lake.LaunchSpots[I].X, Lake.LaunchSpots[I].Y); };
	// Probe the planner's actual legs across the banks and the fine harbour grids.
	FVoyage Trip;
	FChartData Chart;
	if (!Chart.Load(Dir / TEXT("MiamiBimini.chart.json"))) return false;
	auto Sample = Streamer.VoyageDepth();
	// A custom destination on the opposite side of Staniel Cay, with no preset turns.
	FVoyage Custom;
	const FVector2D East(-167300.,386500.);
	const double Bank = Lake.Anchor.ToMap({25.727,-79.298}).East-6000.;
	TestTrue(TEXT("Straight line crosses Staniel Cay"),Sample({-167300.,385200.}) < 0.);
	if (!Custom.Append(Lake,Spot(11),TEXT("East of Staniel"),East,false)
		|| !TestTrue(TEXT("Find water around Staniel"),Custom.RouteLast(Spot(11),Chart,Sample,1.16,Bank))) return false;
	TestTrue(TEXT("Generated detour without preset"),Custom.Marks.Num()>1 && Custom.Marks.Last().Value == East);
	FVector2D Prior = Spot(11);
	for (const auto& Mark : Custom.Marks)
	{
		for (int J=0; J<=500; ++J)
			if (!TestTrue(TEXT("Staniel detour clears draft"),Sample(FMath::Lerp(Prior,Mark.Value,J/500.))>=1.75)) return false;
		Prior = Mark.Value;
	}
	FVector2D From = Spot(5);
	for (int I : {10, 11, 12})
	{
		if (!Trip.Append(Lake, Spot(5), Lake.LaunchSpots[I].Name, Spot(I), true)) return false;
		if (!TestTrue(*Lake.LaunchSpots[I].Name, Trip.RouteLast(From,Chart,Sample,1.16,
			Lake.Anchor.ToMap({25.727,-79.298}).East-6000.))) return false;
		From = Spot(I);
	}
	TestEqual(TEXT("Planning does not install remote tiles"), Streamer.NumResident(), 0);
	TestEqual(TEXT("Three selected stops"), Trip.Groups.Num(), 3);
	TestTrue(TEXT("Water transect including turns"), Trip.Marks.Num() >= 24);
	TestEqual(TEXT("Geographic length nm"), Trip.RemainingNm(Lake.Anchor, Spot(5)), 261., 2.);
	TArray<FVector2D> Route{Spot(5)};
	for (const auto& Mark : Trip.Marks) Route.Add(Mark.Value);
	Streamer.LoadAround(Route[0].X, Route[0].Y, Streamer.Radii.LoadM);
	int32 Peak = 0;
	for (int32 I = 1; I < Route.Num(); ++I)
	{
		const int Steps = FMath::CeilToInt(FVector2D::Distance(Route[I-1], Route[I]) / 20.);
		for (int J = 1; J <= Steps; ++J)
		{
			const auto P = FMath::Lerp(Route[I-1], Route[I], double(J)/Steps);
			if (J % 20 == 1 || J == Steps)
			{
				Streamer.Tick(P.X, P.Y);
				Streamer.WaitForWorker();
				Peak = FMath::Max(Peak, Streamer.NumResident());
			}
			const double Depth = Lake.Terrain.DepthAt(P.X, P.Y);
			if (!(Depth > 2.))
			{
				AddError(FString::Printf(TEXT("Water gap on leg %d at %.1f, %.1f (depth %.2f)"), I, P.X, P.Y, Depth));
				return false;
			}
		}
		TestTrue(TEXT("Arriving advances the active leg"), Trip.Advance(Route[I]));
	}
	TestEqual(TEXT("Finished at George Town"), Trip.Next, Trip.Marks.Num());
	TestTrue(TEXT("Streaming remains local"), Peak > 0 && Peak < 100);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBiminiShoreTest, "SailingSim.World.Streaming.BiminiShore", WorldStreamingTestsLocal::Flags)
bool FBiminiShoreTest::RunTest(const FString&)
{
	using namespace Sailing;
	FLakeData Lake;
	FWorldStreamer Streamer;
	const FString Dir = FLakeData::DefaultDirectory();
	if (!Lake.Load(Dir, TEXT("MiamiBimini")) || !Streamer.Start(Lake, Dir, TEXT("MiamiBimini")) || Lake.Passage.IsEmpty()) return false;
	const FVector2D Arrival = Lake.Passage.Last().Value;
	const FMapPoint Town = Lake.Anchor.ToMap({25.727, -79.298});
	Streamer.LoadAround(Arrival.X, Arrival.Y, Streamer.Radii.LoadM);
	FLakeData Piers;
	Piers.FileName = Lake.FileName;
	Piers.Anchor = Lake.Anchor;
	for (const FLakeDock& Dock : Lake.Docks)
		if (IsBiminiPier(Lake, Dock)) Piers.Docks.Add(Dock);
	TestTrue(TEXT("Bimini piers loaded"), Piers.Docks.Num() > 0);
	FKitGeometry Geometry;
	BuildShoreGeometry(Piers, Geometry);
	TestTrue(TEXT("Pier lamps have emissive heads and local lights"), Geometry.Lights.Num() > 10 && Geometry[EKitLook::LampGlow].V.Num() > 0);
	TSet<FColor> PortColours;
	for (const auto& Dock : Piers.Docks)
	{
		if (Dock.GuestPort.IsEmpty()) continue;
		FKitGeometry Landing;
		BuildBiminiPier(Dock,Landing);
		const auto& Detail = Landing[EKitLook::HouseWall];
		TestTrue(TEXT("Restore material after counter"),Detail.Paint == FColor::White);
		if (!Detail.V.Num()) continue;
		PortColours.Add(Detail.Col[0]);
		const auto Along = (Dock.Points[1]-Dock.Points[0]).GetSafeNormal();
		const auto Centre = (Dock.Points[1]+Dock.Points[0])*.5;
		// No raised pile caps or cleats in front of the counter.
		for (const auto Look : {EKitLook::Trim,EKitLook::Metal})
			for (const auto& V : Landing[Look].V)
			{
				const auto D = FVector2D(V)*.01-Centre;
				if (V.Z>115. && (D|FVector2D(Along.Y,-Along.X))>0. && (D|FVector2D(Along.Y,-Along.X))<1.2
					&& FMath::Abs((D|Along)-6.)<3.4)
					{ AddError(TEXT("Raised pier fitting in service aisle")); return false; }
			}
		for (const auto& V : Detail.V)
		{
			const auto Delta = FVector2D(V)*.01-Centre;
			if ((Delta|Along)<2. || (Delta|FVector2D(Along.Y,-Along.X))<.1)
				{ AddError(TEXT("Decoration obstructs access path or fairway")); return false; }
		}
	}
	TestEqual(TEXT("Distinct Nassau, Staniel Cay and George Town counters"),PortColours.Num(),3);
	if (!TestEqual(TEXT("Guest faces across seven ports"), Lake.GuestQuay.Num(), 8)) return false;
	{
		FBoatModel Guest;
		Guest.SetTerrain(&Lake.Terrain);
		Guest.SetObstacles(&Lake.Obstacles);
		const auto& Start = Lake.LaunchSpots[6];
		Guest.Reset(Start.X, Start.Y, Start.HeadingDeg*kDegToRad, 3.*kKnot);
		TestTrue(TEXT("Guest launch clear and within sight of quay"), Lake.GuestBerth(Guest) == FLakeData::EBerth::Approach
			&& Start.ClearM > 15. && Lake.Terrain.DepthAt(Start.X,Start.Y) > 8.);
		const auto& Leg = Lake.GuestQuay[1];
		const FVector2D Along = (Leg.B - Leg.A).GetSafeNormal(), Out(-Along.Y, Along.X);
		const FVector2D Mid = (Leg.A + Leg.B)*.5;
		const double H = FMath::Atan2(Along.Y, Along.X);
		auto Place = [&](double Distance, double Angle, double Speed)
		{
			const FVector2D P = Mid + Out * Distance;
			Guest.Reset(P.X,P.Y,H+Angle,Speed);
			return Lake.GuestBerth(Guest);
		};
		using E = FLakeData::EBerth;
		TestTrue(TEXT("Occupied side blocked"), Place(-3.,0.,0.) == E::Bank);
		TestTrue(TEXT("Outside reach"), Place(9.,0.,0.) == E::Approach);
		TestTrue(TEXT("Reject bow-on approach"), Place(3.,1.,0.) == E::Align);
		TestTrue(TEXT("Reject fast approach"), Place(3.,0.,2.*kKnot) == E::Slow);
		TestTrue(TEXT("Reverse heading allowed"), Place(2.7,PI,0.) == E::Ready);
		Place(2.7,0.,0.);
		auto& Lines = Guest.GetMooringLines();
		if (!TestTrue(TEXT("Secure bow and stern"), Lake.GuestBerth(Guest,&Lines) == E::Ready && Lines.size() == 2)) return false;
		TestTrue(TEXT("Distinct pier cleats"), (Lines[0].Anchor-Lines[1].Anchor).Length() > 4.);
		FBoatControls Stowed;
		Stowed.bSailsDown = true;
		const FWindField Wind{FWindParams{}};
		Guest.SetWaterCurrent(Vec3(Out.X*.6, Out.Y*.6, 0.));
		for (int I=0; I<30*PhysicsHz; ++I) Guest.Step(PhysicsDt,Stowed,Wind);
		const auto Held = Guest.OriginPosition();
		TestTrue(TEXT("Lines hold against current"), (FVector2D(Held.X,Held.Y)-Mid).Size() < 5.);
		Lines.clear();
		for (int I=0; I<30*PhysicsHz; ++I) Guest.Step(PhysicsDt,Stowed,Wind);
		TestTrue(TEXT("Cast off frees hull"), (Guest.OriginPosition()-Held).LengthXY() > 3.);
	}
	for (EKitLook Look : {EKitLook::Decking, EKitLook::Pilings, EKitLook::Metal, EKitLook::Trim, EKitLook::Floats})
		TestTrue(TEXT("Pier material section built"), Geometry[Look].T.Num() > 0);
	FKitGeometry Fingers;
	TArray<FBerthedBoat> Berths;
	ACoastMarinasActor::BuildBiminiBerths(Lake, Fingers, Berths);
	FString Port;
	const auto Lane = ACoastMarinasActor::ChannelLoop(Lake,ACoastMarinasActor::BiminiBend(Lake),1250.,Port);
	if (!TestEqual(TEXT("Channel has four navigable legs"), Lane.Num(), 4) || Berths.IsEmpty()) return false;
	{
		FTrafficSim Traffic;
		const FWindField Wind{FWindParams{}};
		Traffic.SetWorld(&Wind, nullptr, &Lake.Terrain);
		const FVector2D D = (Lane[1]-Lane[0]).GetSafeNormal();
		const int Id = Traffic.AddPower(ETrafficKind::Powerboat, Lane[0].X, Lane[0].Y, FMath::Atan2(D.Y,D.X),
			{{Lane[1].X,Lane[1].Y}, {Lane[2].X,Lane[2].Y}, {Lane[3].X,Lane[3].Y}, {Lane[0].X,Lane[0].Y}}, "Tender");
		auto& V = *Traffic.Find(Id);
		V.WaypointRadiusM = 14.;
		V.CruiseFraction = 6. / V.Power.Type.CruiseKnots;
		V.Power.Speed = V.Power.OrderedSpeed = 6. * kKnot;
		FWaveField Sea(2027);
		int Turns = 0;
		double MinDepth = 100., Motion = 0.;
		for (int Step = 0; Step < 2700; ++Step)
		{
			const auto Leg = V.RouteIndex;
			Traffic.Step(.1);
			if (Leg != V.RouteIndex) ++Turns;
			MinDepth = FMath::Min(MinDepth, Lake.Terrain.DepthAt(V.Power.X,V.Power.Y));
			if (Turns || Step % 5) continue;
			const auto Wake = FKelvinWake::SourceFor(V, Traffic.GetTime());
			const auto& B = Berths[(Step/5) % Berths.Num()];
			const FTransform Rest(FRotator(0,B.HeadingDeg,0), FVector(B.Center,0)*100., FVector(B.Scale));
			Sea.SetWakeSources(nullptr, 0);
			const auto Before = ACoastMarinasActor::BerthPose(Sea, Traffic.GetTime(), Rest);
			Sea.SetWakeSources(&Wake, 1);
			const auto After = ACoastMarinasActor::BerthPose(Sea, Traffic.GetTime(), Rest);
			Motion = FMath::Max(Motion, (After.TransformPosition(FVector(240,0,0)) - Before.TransformPosition(FVector(240,0,0))).Size());
		}
		AddInfo(FString::Printf(TEXT("Bimini tender: %d turns, %.2f m minimum depth, %.3f cm wake motion"), Turns, MinDepth, Motion));
		TestTrue(TEXT("Tender completes a circuit in clear water"), Turns >= 4 && MinDepth > 1.);
		TestTrue(TEXT("Tender wake moves a moored bow"), Motion > .05);
	}
	TestTrue(TEXT("Occupied Bimini finger docks"), Fingers[EKitLook::Floats].T.Num() > 0 && Berths.Num() > 8);
	for (int I = 0; I < Berths.Num(); ++I)
	{
		const FVector2D Centre = Berths[I].Center;
		TestTrue(TEXT("Berth clear at datum"), Lake.Terrain.GetLevelBelowPool() - Lake.Terrain.HeightAt(Centre.X, Centre.Y) > 1.35);
		for (int J = 0; J < I; ++J)
			TestTrue(TEXT("Separate moorings"), (Berths[J].Center - Centre).Size() > 4.);
	}
	TestEqual(TEXT("Florida Straits saltwater caps"), AWaterSurface::WhitecapScaleFor(5), 1.f);
	using TerrainActor = ALakeTerrainActor;
	auto SourceAt = [&](double X, double Y)
	{
		TerrainActor::FChunkSource S;
		S.Terrain = Lake.Terrain;
		S.bStraits = true;
		S.bTexturedLeaves = true;
		S.bLandscape = true;
		S.AliceTown = FVector2D(Town.North, Town.East);
		for (int Id : Streamer.GetResidentIds())
		{
			const auto Tile = Streamer.GetTile(Id);
			if (!Tile || Tile->Cell != 10) continue;
			const int R = FMath::FloorToInt((X - Tile->OriginX) / Tile->Cell);
			const int C = FMath::FloorToInt((Y - Tile->OriginY) / Tile->Cell);
			if (R < 0 || R >= Tile->Cells || C < 0 || C >= Tile->Cells) continue;
			S.Tile = Tile;
			S.TileRow0 = R / S.Cells * S.Cells;
			S.TileCol0 = C / S.Cells * S.Cells;
			S.OriginX = Tile->OriginX + S.TileRow0 * Tile->Cell;
			S.OriginY = Tile->OriginY + S.TileCol0 * Tile->Cell;
			break;
		}
		return S;
	};
	auto Island = SourceAt(Town.North, Town.East);
	auto Bank = SourceAt(Arrival.X, Arrival.Y);
	if (!TestTrue(TEXT("Coastal tiles resident"), Island.Tile && Bank.Tile)) return false;
	const auto Near = TerrainActor::BuildChunk(Island, 1, TerrainActor::StraitsBedLimit);
	auto HighWater = Island;
	HighWater.Terrain.SetLevelBelowPool(-0.6);
	const auto Reload = TerrainActor::BuildChunk(HighWater, 1, TerrainActor::StraitsBedLimit);
	const auto Far = TerrainActor::BuildChunk(Island, 4, TerrainActor::StraitsBedLimit);
	TestTrue(TEXT("Local island geometry stays at datum after a high tide reload"), Near.Vertices == Reload.Vertices && Near.Colors == Reload.Colors);
	{
		auto Bare = Island;
		Bare.bLandscape = false;
		const auto Simple = TerrainActor::BuildChunk(Bare, 1, TerrainActor::StraitsBedLimit);
		const auto Distant = TerrainActor::BuildChunk(Bare, 4, TerrainActor::StraitsBedLimit);
		TestTrue(TEXT("Parked vehicles only at close range"), !Near.CarSites.IsEmpty() && Far.CarSites.IsEmpty() && Simple.CarSites.IsEmpty());
		bool StableCars = Near.CarSites.Num() == Reload.CarSites.Num();
		for (int32 K = 0; K < Near.CarSites.Num() && StableCars; ++K)
		{
			const FVector P = Near.CarSites[K].GetLocation() * 0.01;
			StableCars = Near.CarSites[K].Equals(Reload.CarSites[K]) && Island.Terrain.HeightAt(P.X, P.Y) - Island.Terrain.GetLevelBelowPool() > 1.6;
		}
		TestTrue(TEXT("Parking stays on dry land and survives reload"), StableCars);
		int Changed = 0;
		double Largest = 0;
		for (int R = 0; R <= Island.Cells; ++R)
		for (int C = 0; C <= Island.Cells; ++C)
		{
			const double Original = Island.Tile->Node(Island.TileRow0 + R, Island.TileCol0 + C);
			const double Delta = FMath::Abs(Near.Vertices[R * (Island.Cells + 1) + C].Z * 0.01 - Original);
			if (Delta > 0.001) ++Changed;
			Largest = FMath::Max(Largest, Delta);
		}
		TestTrue(TEXT("Beach smoothing stays within the visual height limit"), Changed > 0 && Largest <= 0.641);
		AddInfo(FString::Printf(TEXT("Alice Town parking: %d vehicles, %d softened shoreline nodes"), Near.CarSites.Num(), Changed));
		TestTrue(TEXT("Gardens add detail to the waterfront"), Near.Vertices.Num() > Simple.Vertices.Num()
			&& Near.Leaves.Vertices.Num() > Simple.Leaves.Vertices.Num());
		TestTrue(TEXT("No distant landscaping cost"), Far.Vertices == Distant.Vertices);
		// All existing structures and plants must retain their positions when gardens are enabled.
		int32 Matched = 0;
		for (const FVector& Point : Near.Vertices)
			if (Matched < Simple.Vertices.Num() && Point == Simple.Vertices[Matched]) ++Matched;
		TestEqual(TEXT("Landscaping preserves existing scenery"), Matched, Simple.Vertices.Num());
	}
	const FBiminiLeafMesh& Leaves = Near.Leaves;
	TestTrue(TEXT("Leaf sprays only near shore at high detail"), !Leaves.Vertices.IsEmpty() && Far.Leaves.Vertices.IsEmpty());
	TestTrue(TEXT("Stable atlas placement"), Leaves.Vertices == Reload.Leaves.Vertices && Leaves.UV == Reload.Leaves.UV);
	TestTrue(TEXT("Leaf section buffers"), Leaves.Vertices.Num() == Leaves.Colors.Num()
		&& Leaves.Vertices.Num() == Leaves.Normals.Num() && Leaves.Vertices.Num() == Leaves.Tangents.Num()
		&& Leaves.Vertices.Num() == Leaves.UV.Num() && !Leaves.Triangles.ContainsByPredicate([&](int I) { return !Leaves.Vertices.IsValidIndex(I); }));
	TestTrue(TEXT("Canopy above the cottages"), Near.Vertices.ContainsByPredicate([](FVector V) { return V.Z > 1000; }));
	TestTrue(TEXT("Detail falls with distance"), Far.Triangles.Num() < Near.Triangles.Num());
	TestTrue(TEXT("Consistent mesh buffers"), Near.Colors.Num() == Near.Vertices.Num() && Near.UV0.Num() == Near.Vertices.Num()
		&& Near.Normals.Num() == Near.Vertices.Num() && !Near.Triangles.ContainsByPredicate([&](int I) { return !Near.Vertices.IsValidIndex(I); }));
	const auto Bed = TerrainActor::BuildChunk(Bank, 1, TerrainActor::StraitsBedLimit);
	TestTrue(TEXT("Coral clusters on the bank"), Bed.Vertices.Num() > (Bank.Cells + 1) * (Bank.Cells + 1) + 8 * Bank.Cells);
	const int32 Row = FMath::RoundToInt((Arrival.X - Bank.OriginX) / Bank.Cell);
	const int32 Col = FMath::RoundToInt((Arrival.Y - Bank.OriginY) / Bank.Cell);
	const int32 Node = Row * (Bank.Cells + 1) + Col;
	TestTrue(TEXT("Bottom rendered beneath anchorage"), Bed.Triangles.Contains(Node) && Bed.Vertices[Node].Z < -350);
	AddInfo(FString::Printf(TEXT("Alice Town chunk: %d near triangles, %d far"), (Near.Triangles.Num()+Leaves.Triangles.Num())/3, Far.Triangles.Num()/3));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingStraitsTest, "SailingSim.World.Streaming.Straits", WorldStreamingTestsLocal::Flags)
bool FSailingStraitsTest::RunTest(const FString&)
{
	using namespace Sailing;
	FLakeData Lake;
	FWorldStreamer Streamer;
	const FString Dir = FLakeData::DefaultDirectory();
	if (!TestTrue(TEXT("Miami regional chart loads"), Lake.Load(Dir, TEXT("MiamiBimini")) && Lake.bStreamed
		&& Lake.Passage.Num() == 5 && Lake.Anchor.bValid && Lake.LaunchSpots.Num() == 13)) return false;
	if (!TestTrue(TEXT("Bahamas terrain packs open"), Streamer.Start(Lake, Dir, TEXT("MiamiBimini")))) return false;
	const auto& Index = Streamer.GetIndex();
	FChartData Chart;
	TestTrue(TEXT("Bimini hazard points and outlines"), Chart.Load(Dir / TEXT("MiamiBimini.chart.json"))
		&& Chart.Hazards.ContainsByPredicate([](const auto& H) { return H.Kind == TEXT("Wreck") && H.Points.Num() == 1; })
		&& Chart.Hazards.ContainsByPredicate([](const auto& H) { return H.Kind == TEXT("Obstruction") && H.Points.Num() > 1; }));
	TestTrue(TEXT("Arrival launch in range"), Lake.InArrivalArea(FVector2D(Lake.LaunchSpots[5].X, Lake.LaunchSpots[5].Y)));
	TestFalse(TEXT("Offshore mark outside anchoring radius"), Lake.InArrivalArea(Lake.Passage[3].Value));
	const FVector2D Start = Lake.Passage[0].Value;
	Streamer.LoadAround(Start.X, Start.Y, Streamer.Radii.LoadM);
	const double Original = Lake.Terrain.DepthAt(Start.X, Start.Y);
	TestEqual(TEXT("Fowey depth from Miami grid"), Original, 51.27, 0.3);
	FPassageFrame Track;
	FMapPoint At{ Start.X, Start.Y };
	FBoatModel Boat;
	Boat.SetTerrain(&Lake.Terrain);
	Boat.SetPassageAnchor(Lake.Anchor);
	const FWindField Wind(FWindParams{});
	int Peak = 0;
	double Distance = 0.0, Deepest = 0;
	const int Last = Lake.Passage.Num() - 1;
	for (int Leg = 1; Leg <= 2 * Last; ++Leg)
	{
		const auto Goal = Lake.Passage[Leg <= Last ? Leg : 2 * Last - Leg].Value;
		for (int Step = 0; Step < 2000; ++Step)
		{
			const double DX = Goal.X - At.North, DY = Goal.Y - At.East;
			const double Remaining = std::hypot(DX, DY);
			if (Remaining < 0.001) break;
			const double M = FMath::Min(50.0, Remaining);
			At = Track.AdvanceGrid(Lake.Anchor, At, { M * DX / Remaining, M * DY / Remaining });
			Distance += M;
			Streamer.Tick(At.North, At.East);
			Streamer.WaitForWorker();
			Peak = FMath::Max(Peak, Streamer.NumResident());
			const double Depth = Lake.Terrain.DepthAt(At.North, At.East);
			Boat.Reset(At.North, At.East, std::atan2(DY, DX), 5 * kKnot);
			Boat.Step(PhysicsDt, FBoatControls{}, Wind);
			if (Depth < ((Leg == Last || Leg == Last + 1) ? 4.0 : 5.0) || Boat.GetTelemetry().bAground)
			{
				AddError(FString::Printf(TEXT("Missing water on leg %d at %.2f, %.2f (depth %.2f)"), Leg, At.North, At.East, Depth));
				return false;
			}
			Deepest = FMath::Max(Deepest, Depth);
		}
		TestTrue(TEXT("Reached mark"), std::hypot(At.North - Goal.X, At.East - Goal.Y) < 0.001);
		if (Leg == 2) TestEqual(TEXT("Mid-Straits depth"), Lake.Terrain.DepthAt(At.North, At.East), 801.32, 2.0);
		if (Leg == Last)
		{
			TestEqual(TEXT("Arrival depth"), Lake.Terrain.DepthAt(At.North, At.East), 4.4, 0.2);
			TestFalse(TEXT("Cannot drop at speed"), Lake.TrySetBowAnchor(Boat));
			Boat.Reset(At.North, At.East, 0, 0);
			if (!TestTrue(TEXT("Set bow anchor at rest"), Lake.TrySetBowAnchor(Boat))) return false;
			TestFalse(TEXT("No second anchor"), Lake.TrySetBowAnchor(Boat));
			const FMooringLine Rode = Boat.GetMooringLines().front();
			FBoatControls Stowed;
			Stowed.bSailsDown = true;
			Boat.SetWaterCurrent(Vec3(-0.6, 0, 0));
			double Swing = 0;
			for (int I = 0; I < 180 * PhysicsHz; ++I)
			{
				Boat.Step(PhysicsDt, Stowed, Wind);
				Swing = FMath::Max(Swing, (Boat.BodyToWorld(Rode.BodyPoint) - Rode.Anchor).Length());
			}
			AddInfo(FString::Printf(TEXT("Alice Town rode %.1f m, maximum loaded distance %.1f m"), Rode.Length, Swing));
			TestTrue(TEXT("Rode takes load and limits swing"), Swing >= Rode.Length && Swing < Rode.Length + 2.0 && !Boat.GetTelemetry().bAground);
			Boat.GetMooringLines().clear();
			Boat.SetWaterCurrent(Vec3());
		}
		if (Leg == Last - 1)
		{
			TestEqual(TEXT("Bimini grid wins over coarse 184 m sounding"), Lake.Terrain.DepthAt(At.North, At.East), 210.0, 2.0);
			TestFalse(TEXT("Miami dropped at Bimini"), Lake.Terrain.HasGroundAt(Start.X, Start.Y));
		}
	}
	TestTrue(TEXT("Returned to original bathymetry"), FMath::Abs(Original - Lake.Terrain.DepthAt(At.North, At.East)) < 0.01);
	TestTrue(TEXT("Local frames and resident set"), Track.Handoffs() >= 1 && Peak < int(Index.GetTiles().size()) && Streamer.NumDrops() > 0);
	AddInfo(FString::Printf(TEXT("Straits %.2f nm return, %.1f m max depth, %d handoffs, %d/%d peak tiles, %d drops"),
		Distance / 1852, Deepest, Track.Handoffs(), Peak, int(Index.GetTiles().size()), Streamer.NumDrops()));
	for (const FLaunchSpot& Spot : Lake.LaunchSpots)
	{
		if (!Streamer.Start(Lake, Dir, TEXT("MiamiBimini"))) return false;
		Streamer.LoadAround(Spot.X, Spot.Y, Streamer.Radii.LoadM);
		Boat.Reset(Spot.X, Spot.Y, FMath::DegreesToRadians(Spot.HeadingDeg));
		Boat.Step(PhysicsDt, FBoatControls{}, Wind);
		TestTrue(*Spot.Name, Lake.Terrain.HasGroundAt(Spot.X, Spot.Y) && !Boat.GetTelemetry().bAground);
		TestEqual(*FString::Printf(TEXT("Launch depth at %s"), *Spot.Name), Lake.Terrain.DepthAt(Spot.X, Spot.Y), Spot.DepthM, 1.5);
	}
	return true;
}

// Stream a 500 km transect south from the Galveston sea buoy, then retrace it.
// This accelerates the position input, not the duration of the physics simulation.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingOffshoreTest, "SailingSim.World.Streaming.Offshore", WorldStreamingTestsLocal::Flags)
bool FSailingOffshoreTest::RunTest(const FString&)
{
	using namespace Sailing;
	FLakeData Coast;
	FWorldStreamer Streamer;
	const FString Dir = FLakeData::DefaultDirectory();
	if (!Coast.Load(Dir, TEXT("TexasCoast")) || !Streamer.Start(Coast, Dir, TEXT("TexasCoast"))) return false;
	const FTileIndex& Index = Streamer.GetIndex();
	const double Start = -28722.8, East = 38798.4;
	Streamer.LoadAround(Start, East, Streamer.Radii.LoadM);
	const double StartDepth = Coast.Terrain.DepthAt(Start, East);
	FPassageFrame Track;
	const FMapPoint Departure{ Start, East };
	FMapPoint At = Departure;
	FBoatModel Probe;
	Probe.SetPassageAnchor(Coast.Anchor);
	Probe.SetTerrain(&Coast.Terrain);
	const FWindField ProbeWind(FWindParams{});
	int32 Peak = 0;
	double Deepest = 0.0;
	for (int32 Step = 0; Step <= 10000; ++Step)
	{
		if (Step) At = Track.AdvanceGrid(Coast.Anchor, At, { Step <= 5000 ? -100.0 : 100.0, 0.0 });
		const double X = At.North;
		if (FMath::Abs(At.East - East) > 0.001) { AddError(TEXT("Unexpected cross-track displacement")); return false; }
		Streamer.Tick(X, East);
		Streamer.WaitForWorker();
		Peak = FMath::Max(Peak, Streamer.NumResident());
		const double Depth = Coast.Terrain.DepthAt(X, East);
		if (!Coast.Terrain.HasGroundAt(X, East) || !(Depth > 3.0))
		{
			AddError(FString::Printf(TEXT("Missing or shallow seabed at %.1f N, %.1f E (%.2f m)"), X, East, Depth));
			return false;
		}
		// Take one fixed grounding step at each sample, independently of the previous pose.
		Probe.Reset(X, East, Step < 5000 ? 180.0 * kDegToRad : 0.0, 5.0 * kKnot);
		Probe.Step(PhysicsDt, FBoatControls{}, ProbeWind);
		if (Probe.GetTelemetry().bAground) { AddError(TEXT("Unexpected contact on offshore transect")); return false; }
		Deepest = FMath::Max(Depth, Deepest);
		if (Step == 5000)
		{
			const FLakeTerrain Window = Coast.Terrain.WindowAround(X, East, FPhysicsWindow().HalfM);
			TestTrue(TEXT("Offshore window has unobstructed fetch"), Window.FetchToward(X, East, 0.0, 15000.0) == 15000.0);
			TestTrue(TEXT("Coastal tiles evicted"), !Coast.Terrain.HasGroundAt(Start, East));
			TestTrue(TEXT("Unmapped water stays unavailable"), Coast.Terrain.HeightAt(X - 200000.0, East) > 0.0);
		}
	}
	AddInfo(FString::Printf(TEXT("%d geographic handoffs, %.6f m from start"), Track.Handoffs(), FGeoAnchor::Distance(Departure, At)));
	TestTrue(TEXT("Round trip across moving frames"), Track.Handoffs() >= 16 && FGeoAnchor::Distance(Departure, At) < 0.001);
	AddInfo(FString::Printf(TEXT("1000 km, %d loads, %d drops, peak %d tiles, deepest %.1f m"),
		Streamer.NumLoads(), Streamer.NumDrops(), Peak, Deepest));
	TestTrue(TEXT("Deep water beyond centimetre encoding range"), Deepest > 3000.0);
	TestTrue(TEXT("Resident count stays within a 12 by 12 tile box"), Peak <= 144);
	TestEqual(TEXT("Original depth restored"), Coast.Terrain.DepthAt(Start, East), StartDepth);

	// Sail through the seam in both directions with the boat's hull and keel probes active.
	const double Seam = Index.GetOriginX();
	if (!Streamer.Start(Coast, Dir, TEXT("TexasCoast"))) return false;
	Streamer.LoadAround(Seam, East, Streamer.Radii.LoadM);
	const double NodeEast = Index.GetOriginY() + 12.5 * Index.GetTileM();
	TestTrue(TEXT("Shared depth node agrees within offshore quantization"),
		FMath::Abs(Coast.Terrain.DepthAt(Seam - 0.01, NodeEast) - Coast.Terrain.DepthAt(Seam, NodeEast)) < 0.11);
	for (int Sign : { -1, 1 })
	{
		FBoatModel Boat;
		Boat.SetTerrain(&Coast.Terrain);
		Boat.SetPassageAnchor(Coast.Anchor);
		Boat.Reset(Seam - Sign * 12.0, East, Sign < 0 ? 180.0 * kDegToRad : 0.0, 5.0 * kKnot);
		FWindParams Params;
		Params.SpeedKnots = 10.0;
		Params.FromDegrees = Sign < 0 ? 270.0 : 90.0;
		const FWindField Wind(Params);
		FBoatControls Controls;
		FAutoTrim Trim;
		Trim.Settings.bHands = false;
		FAutopilot Helm;
		Helm.TargetTWADeg = 90.0;
		for (int32 I = 0; I < 15 * PhysicsHz; ++I)
		{
			Controls = Trim.Update(Boat, Controls, PhysicsDt);
			Controls.Tiller = Helm.Update(Boat);
			Boat.Step(PhysicsDt, Controls, Wind);
			if (Boat.GetTelemetry().bAground) { AddError(TEXT("False grounding at the offshore seam")); return false; }
		}
		TestTrue(TEXT("Hull clears the old edge"), (Boat.OriginPosition().X - Seam) * Sign > 5.0);
	}
	// Without the pack the same location must stay uncharted, never become implicit deep water.
	if (!Streamer.Start(Coast, Dir, TEXT("TexasCoast"), false)) return false;
	Streamer.LoadAround(Seam, East, Streamer.Radii.LoadM);
	TestFalse(TEXT("No synthetic coverage"), Coast.Terrain.HasGroundAt(Seam - 12.0, East));
	TestTrue(TEXT("Original coast remains"), Coast.Terrain.HasGroundAt(Seam + 12.0, East));
	return true;
}

/**
 * The physics' windows (the sea fetch, the ocean mask, the shelter map, marched over 48 km around the boat on a streamed
 * world) give the whole world's answers near the boat: inside the window's core every march reaches its end inside it.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWorldStreamingWindowsTest, "SailingSim.World.Streaming.Windows", WorldStreamingTestsLocal::Flags)
bool FSailingWorldStreamingWindowsTest::RunTest(const FString&)
{
	using namespace Sailing;
	FLakeData Coast;
	if (!Coast.Load(FLakeData::DefaultDirectory(), TEXT("TexasCoast"))) return false;
	FWorldStreamer Streamer;
	if (!Streamer.Start(Coast, FLakeData::DefaultDirectory(), TEXT("TexasCoast"), false)) return false;
	Streamer.LoadAround(0.0, 0.0, 1e7);   // the whole world, for the whole world's answers
	const FPhysicsWindow Window;
	const FVector2D Center(-20990.0, 24210.0);   // Bolivar Roads: the bay, the jetties and the open Gulf within the core
	const FLakeTerrain& Whole = Coast.Terrain;
	const FLakeTerrain Win = Whole.WindowAround(Center.X, Center.Y, Window.HalfM);
	TestTrue(TEXT("The window is a part of the world"), Win.GetRows() < Whole.GetRows() && Win.GetCols() < Whole.GetCols());

	const double StartFetch = FPlatformTime::Seconds();
	FSeaFetch FetchWhole, FetchWin;
	FetchWhole.Build(Whole, 100.0);
	const double WholeMs = (FPlatformTime::Seconds() - StartFetch) * 1000.0;
	const double StartWin = FPlatformTime::Seconds();
	FetchWin.Build(Win, 100.0);
	const double WinMs = (FPlatformTime::Seconds() - StartWin) * 1000.0;
	const FOcean::FMask MaskWhole = FOcean::MakeMask(Whole, 135.0 * kDegToRad, 1.2), MaskWin = FOcean::MakeMask(Win, 135.0 * kDegToRad, 1.2);
	FOcean OceanWhole, OceanWin;
	OceanWhole.SetMask(FOcean::FMask(MaskWhole));
	OceanWin.SetMask(FOcean::FMask(MaskWin));
	FShelterMap ShelterWhole, ShelterWin;
	ShelterWhole.Build(Whole, 160.0 * kDegToRad, 40.0);
	ShelterWin.Build(Win, 160.0 * kDegToRad, 40.0);

	double FetchErr = 0.0, MaskErr = 0.0, ShelterErr = 0.0;
	FString WorstMask, WorstShelter;
	int32 Points = 0;
	for (int32 K = 0; K < 400; ++K)
	{
		const double X = Center.X + ((K * 7919) % 16000) - 8000.0, Y = Center.Y + ((K * 104729) % 16000) - 8000.0;
		if (Whole.HeightAt(X, Y) > -0.5) continue;   // on the water
		++Points;
		for (int32 Bin = 0; Bin < kSeaBins; Bin += 3)
		{
			const double A = Bin * 22.5 * kDegToRad;
			const double FW = FetchWhole.FetchToward(X, Y, A), FN = FetchWin.FetchToward(X, Y, A);
			FetchErr = FMath::Max(FetchErr, FMath::Abs(FW - FN) / FMath::Max(FW, 1000.0));
		}
		const double ME = FMath::Abs(OceanWhole.MaskAt(X, Y) - OceanWin.MaskAt(X, Y));
		if (ME > MaskErr) { MaskErr = ME; WorstMask = FString::Printf(TEXT("mask at %.0f, %.0f: %.3f whole, %.3f window"), X, Y, OceanWhole.MaskAt(X, Y), OceanWin.MaskAt(X, Y)); }
		const double SE = FMath::Abs(ShelterWhole.FactorAt(X, Y) - ShelterWin.FactorAt(X, Y));
		if (SE > ShelterErr) { ShelterErr = SE; WorstShelter = FString::Printf(TEXT("shelter at %.0f, %.0f: %.3f whole (lee %.3f build %.3f), %.3f window (lee %.3f build %.3f)"), X, Y,
			ShelterWhole.FactorAt(X, Y), ShelterWhole.LeeAt(X, Y), ShelterWhole.BuildAt(X, Y), ShelterWin.FactorAt(X, Y), ShelterWin.LeeAt(X, Y), ShelterWin.BuildAt(X, Y)); }
	}
	AddInfo(FString::Printf(TEXT("Window %d x %d nodes of the world's %d x %d; sea fetch %.0f ms whole, %.0f ms windowed; over %d water points in the core: fetch within %.1f%%, ocean mask within %.3f, shelter within %.3f"),
		Win.GetRows(), Win.GetCols(), Whole.GetRows(), Whole.GetCols(), WholeMs, WinMs, Points, FetchErr * 100.0, MaskErr, ShelterErr));
	AddInfo(WorstMask + TEXT("; ") + WorstShelter);
	TestTrue(TEXT("Points on the water in the core"), Points > 50);
	// The fetch's semi-Lagrangian march interpolates across its rays, so a trace of the window's edge reaches the core
	// (2.8% at worst at Bolivar Roads); the mask and the shelter are marched ray by ray and match exactly.
	TestTrue(TEXT("The window's sea fetch is the world's (within 5%)"), FetchErr < 0.05);
	TestTrue(TEXT("... its ocean mask (within 0.01)"), MaskErr < 0.01);
	TestTrue(TEXT("... its shelter (within 0.01)"), ShelterErr < 0.01);
	TestTrue(TEXT("... and the window marches faster"), WinMs < WholeMs);
	Streamer.Stop();
	return true;
}

/**
 * The render frame's re-centre: a boat sailing in a world whose origin moves 19.2 km north and east mid-sail keeps her
 * place on the earth and her velocity (within 1 mm and 1 mm/s of the same sail without the re-centre), and her actor is
 * where her physics is, in the new frame.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWorldStreamingRecentreTest, "SailingSim.World.Streaming.Recentre", WorldStreamingTestsLocal::Flags)
bool FSailingWorldStreamingRecentreTest::RunTest(const FString&)
{
	const Sailing::FGeoAnchor Anchor(29.5446, -95.0193);   // Galveston Bay's frame (the Texas coast's)
	struct FRun { Sailing::Vec3 Position, Velocity; FVector Actor; FVector2D ActorMap; FVector Origin; };
	auto Sail = [&](bool bRecentre) -> FRun
	{
		FRun Out;
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, bRecentre ? TEXT("SailingRecentreWorld") : TEXT("SailingFixedWorld"));
		FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
		Context.SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		World->GetWorldSettings()->NotifyBeginPlay();
		World->SpawnActor<AWaterSurface>(FVector::ZeroVector, FRotator::ZeroRotator);
		ASailboatPawn* Boat = World->SpawnActor<ASailboatPawn>(FVector(1000.f, 0.f, 0.f), FRotator(0.f, 90.f, 0.f));
		if (Boat)
		{
			for (int32 Frame = 0; Frame < 240; ++Frame)
			{
				if (bRecentre && Frame == 120) World->SetNewWorldOrigin(FIntVector(1920000, 1920000, 0));
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 1.f / 60.f);
			}
			Out.Position = Boat->GetBoatModel().OriginPosition();
			Out.Velocity = Boat->GetBoatModel().GetState().Velocity;
			Out.Actor = Boat->GetActorLocation();
			Out.ActorMap = SailingFrame::ToMap(World, Out.Actor);
			Out.Origin = SailingFrame::OriginCm(World);
		}
		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return Out;
	};
	const FRun Fixed = Sail(false), Moved = Sail(true);
	const Sailing::FLatLon A = Anchor.ToLatLon({ Fixed.Position.X, Fixed.Position.Y }), B = Anchor.ToLatLon({ Moved.Position.X, Moved.Position.Y });
	const double Apart = Sailing::FGeoAnchor::Distance(Anchor.ToMap(A), Anchor.ToMap(B));
	const double DV = (Fixed.Velocity - Moved.Velocity).Length();
	AddInfo(FString::Printf(TEXT("After 4 s, the origin moved at 2 s: %.6f m apart, velocities %.6f m/s apart; the actor %.0f, %.0f cm in the frame at %.0f, %.0f cm"),
		Apart, DV, Moved.Actor.X, Moved.Actor.Y, Moved.Origin.X, Moved.Origin.Y));
	TestTrue(TEXT("The origin moved"), Moved.Origin.X == 1920000.0 && Moved.Origin.Y == 1920000.0);
	TestTrue(TEXT("Her lat/lon is the same as without the re-centre (within 1 mm)"), Apart < 0.001);
	TestTrue(TEXT("... and her velocity (within 1 mm/s)"), DV < 0.001);
	TestTrue(TEXT("Her actor is where her physics is, in the new frame (within 1 mm)"),
		FVector2D::Distance(Moved.ActorMap, FVector2D(Moved.Position.X, Moved.Position.Y)) < 0.001);
	TestTrue(TEXT("... which is 19.2 km from where it was drawn"), FMath::Abs(Moved.Actor.X - (Fixed.Actor.X - 1920000.0)) < 0.1);
	return true;
}


/** A component cloned from a template comes back to the identity (#851 3513b01a0): the copied placement is cleared even
 *  though the clone's component-to-world was never computed, so keeping it with a tide-moved actor moves it once. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingClonedPlacementTest, "SailingSim.World.Streaming.ClonedPlacement", WorldStreamingTestsLocal::Flags)
bool FSailingClonedPlacementTest::RunTest(const FString& Parameters)
{
	USceneComponent* Template = NewObject<USceneComponent>(GetTransientPackage());
	Template->SetRelativeTransform(FTransform(FRotator(0.0, 20.0, 0.0), FVector(0.0, 0.0, -30.0), FVector(2.0)));
	USceneComponent* Clone = NewObject<USceneComponent>(GetTransientPackage(), NAME_None, RF_NoFlags, Template);
	TestTrue(TEXT("The clone copies the template's offset"), Clone->GetRelativeLocation().Equals(FVector(0.0, 0.0, -30.0)));
	ALakeTerrainActor::ClearClonedPlacement(Clone);
	TestTrue(TEXT("Relative location cleared"), Clone->GetRelativeLocation().IsNearlyZero());
	TestTrue(TEXT("Relative rotation cleared"), Clone->GetRelativeRotation().IsNearlyZero());
	TestTrue(TEXT("Relative scale cleared"), Clone->GetRelativeScale3D().Equals(FVector::OneVector));
	TestTrue(TEXT("Component-to-world is the identity"), Clone->GetComponentTransform().Equals(FTransform::Identity));
	ALakeTerrainActor::ClearClonedPlacement(nullptr);   // no owner, no crash
	return true;
}

#endif

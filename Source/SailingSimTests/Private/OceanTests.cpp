#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "AutoTrim.h"
#include "BoatModel.h"
#include "FixedStepper.h"
#include "LakeData.h"
#include "Logbook.h"
#include "Ocean.h"
#include "Replay.h"
#include "SailboatPawn.h"
#include "SailingSettings.h"
#include "Traffic.h"
#include "Waves.h"
#include "Wind.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include <memory>

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

namespace
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	FOceanParams GulfSea(double SwellHs = 1.2)
	{
		FOceanParams P;
		P.WindMs = 12.0 * kKnot;
		P.WindFromRad = kPi;              // from the south
		P.SwellHs = SwellHs;
		P.SwellTp = 9.0;
		P.SwellFromRad = 135.0 * kDegToRad;
		return P;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOceanSpectrumTest, "SailingSim.Physics.OceanSpectrum", Flags)
bool FOceanSpectrumTest::RunTest(const FString& Parameters)
{
	FOcean Ocean;
	Ocean.Configure(GulfSea());
	// Fully developed wind sea for 12 kn (Pierson-Moskowitz: 0.21 U^2 / g) plus the swell, added in energy.
	const double U = 12.0 * kKnot, WindHs = 0.21 * U * U / 9.81;
	const double Expected = FMath::Sqrt(WindHs * WindHs + 1.2 * 1.2);
	AddInfo(FString::Printf(TEXT("Hs %.2f m (wind sea %.2f, swell 1.20; expected %.2f), mean period %.1f s"), Ocean.SignificantHeight(), Ocean.WindSeaHs(), Expected, Ocean.MeanPeriod()));
	TestTrue(TEXT("Spectrum carries the significant height asked for"), FMath::Abs(Ocean.SignificantHeight() - Expected) < 0.02);
	// The surface itself: 4 x its standard deviation over a wide area.
	double Sum = 0.0, Sum2 = 0.0;
	int32 N = 0;
	for (int32 I = 0; I < 300; ++I)
		for (int32 J = 0; J < 300; ++J)
		{
			const double H = Ocean.Height(I * 3.7, J * 4.1, 20.0);
			Sum += H;
			Sum2 += H * H;
			++N;
		}
	const double Measured = 4.0 * FMath::Sqrt(Sum2 / N - FMath::Square(Sum / N));
	AddInfo(FString::Printf(TEXT("Measured on the surface: Hs %.2f m"), Measured));
	TestTrue(TEXT("The surface has that height (within 12%: bilinear sampling smooths the shortest waves)"), FMath::Abs(Measured - Expected) < 0.12 * Expected);
	// Vertical velocity and slope agree with the surface's own rates of change.
	double H0, Vz, Sx, Sy;
	Ocean.Sample(37.0, 51.0, 30.0, H0, Vz, Sx, Sy);
	const double DhDt = (Ocean.Height(37.0, 51.0, 30.001) - Ocean.Height(37.0, 51.0, 29.999)) / 0.002;
	AddInfo(FString::Printf(TEXT("Vertical velocity %.4f m/s, from the surface %.4f"), Vz, DhDt));
	TestTrue(TEXT("Vertical velocity matches dh/dt"), FMath::Abs(Vz - DhDt) < 0.02 + 0.05 * FMath::Abs(DhDt));
	// Deterministic: the same time gives the same sea.
	TestEqual(TEXT("Same time, same height"), Ocean.Height(100.0, 200.0, 55.5), Ocean.Height(100.0, 200.0, 55.5));

	// The mask on the Gulf passage: open sea offshore, none inside the barrier islands.
	FLakeData Gulf;
	if (TestTrue(TEXT("Gulf passage loads"), Gulf.Load(FLakeData::DefaultDirectory(), TEXT("GulfPassage"))))
	{
		Ocean.BuildMask(Gulf.Terrain);
		const double Offshore = Ocean.MaskAt(-31000.0, -5000.0), WestBay = Ocean.MaskAt(-12000.0, -25000.0), Inside = Ocean.MaskAt(3000.0, -6000.0);
		AddInfo(FString::Printf(TEXT("Mask: offshore %.2f, inside Bolivar Roads %.2f, West Bay %.2f"), Offshore, Inside, WestBay));
		TestTrue(TEXT("Full sea offshore"), Offshore > 0.95);
		// gulf-swell: the swell reaches through the entrance by the part of its spread the gap lets in.
		TestTrue(TEXT("No swell in West Bay, a reduced one inside the entrance"), WestBay < 0.05 && Inside < 0.6);
		TestTrue(TEXT("Gulf passage is an ocean area with a passage plan"), Gulf.bOcean && Gulf.Passage.Num() >= 4);
	}
	return true;
}

// docs/frame-pacing/: the helm's look ahead (FAutopilot::TackFaceAhead) reads the ocean summed at the point, not through the
// clock's grid cache (which a look ahead used to fill with ~14 grids, 27 ms on the PC). It is the same surface.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOceanSampleExactTest, "SailingSim.Physics.OceanSampleExact", Flags)
bool FOceanSampleExactTest::RunTest(const FString& Parameters)
{
	FOcean Ocean;
	Ocean.Configure(GulfSea());
	const double Hs = Ocean.SignificantHeight();
	// On a node of both cascades' grids (7.5 m and 0.9375 m) at a grid time (30 Hz), the two agree to the grid's floats.
	double MaxNode = 0.0;
	for (int32 I = 0; I < 8; ++I)
	{
		const double X = 15.0 * I, Y = 30.0 * (I % 3), T = 20.0 + I / 30.0;
		double H, Vz, Sx, Sy, HE, VzE, SxE, SyE;
		Ocean.Sample(X, Y, T, H, Vz, Sx, Sy);
		Ocean.SampleExact(X, Y, T, HE, VzE, SxE, SyE);
		MaxNode = FMath::Max(MaxNode, FMath::Max(FMath::Abs(H - HE), FMath::Abs(Vz - VzE)));
		MaxNode = FMath::Max(MaxNode, 10.0 * FMath::Max(FMath::Abs(Sx - SxE), FMath::Abs(Sy - SyE)));
	}
	AddInfo(FString::Printf(TEXT("Hs %.2f m; largest node difference %.5f (height m, velocity m/s, slopes x10)"), Hs, MaxNode));
	TestTrue(TEXT("SampleExact equals Sample on the grid's nodes and times"), MaxNode < 1e-3);
	// Between nodes and grid times: the continuous surface against the bilinear, time-blended one.
	double SumDiff = 0.0, SumH = 0.0;
	int32 N = 0;
	for (int32 I = 0; I < 20; ++I)
		for (int32 J = 0; J < 20; ++J)
		{
			const double X = 3.3 + I * 11.7, Y = 1.9 + J * 13.1, T = 41.013 + 0.37 * I;
			double H, Vz, Sx, Sy, HE, VzE, SxE, SyE;
			Ocean.Sample(X, Y, T, H, Vz, Sx, Sy);
			Ocean.SampleExact(X, Y, T, HE, VzE, SxE, SyE);
			SumDiff += FMath::Square(H - HE);
			SumH += FMath::Square(HE);
			++N;
		}
	const double RmsDiff = FMath::Sqrt(SumDiff / N), RmsH = FMath::Sqrt(SumH / N);
	AddInfo(FString::Printf(TEXT("Off the nodes: rms height %.3f m, rms difference %.3f m"), RmsH, RmsDiff));
	TestTrue(TEXT("Off the nodes they differ only by the grid's smoothing of the shortest waves (rms under 15%)"), RmsDiff < 0.15 * RmsH);
	// The waves' sum keeps the chop the same: SampleAhead differs from Sample only in the ocean.
	FWaveField Waves;
	double H1, V1, X1, Y1, H2, V2, X2, Y2;
	Waves.Sample(12.0, 34.0, 5.0, H1, V1, X1, Y1);
	Waves.SampleAhead(12.0, 34.0, 5.0, H2, V2, X2, Y2);
	TestEqual(TEXT("Without an ocean SampleAhead is Sample"), H1, H2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGalvestonSwellTest, "SailingSim.Coast.GalvestonSwell", Flags)
bool FGalvestonSwellTest::RunTest(const FString& Parameters)
{
	// gulf-swell: the Galveston world carries the Gulf's ocean. Its mask is the open sea off the Seawall, falls through
	// Bolivar Roads into the bay (only the part of the swell's spread the jetties' gap lets in) and is nothing in Clear
	// Lake; the boat feels it only where the mask lets it in.
	FLakeData Bay;
	if (!TestTrue(TEXT("Galveston Bay loads"), Bay.Load(FLakeData::DefaultDirectory(), TEXT("GalvestonBay")))) return false;
	TestTrue(TEXT("Galveston Bay is an ocean area (the Gulf front)"), Bay.bOcean);
	FOceanParams Fair = GulfSea(0.9);   // the game's fair-weather swell (ASailingGameMode::UpdateOcean)
	std::shared_ptr<FOcean> Ocean = std::make_shared<FOcean>();
	Ocean->Configure(Fair);
	const double BuildStart = FPlatformTime::Seconds();
	Ocean->BuildMask(Bay.Terrain);
	const double BuildMs = (FPlatformTime::Seconds() - BuildStart) * 1000.0;
	struct FPoint { const TCHAR* Name; double X, Y; };
	const FPoint Seawall = { TEXT("1 km off the Seawall"), -29700.0, 23000.0 }, Pier = { TEXT("Pleasure Pier end"), -29000.0, 22350.0 },
		Mouth = { TEXT("between the jetty heads"), -24800.0, 31500.0 }, Roads = { TEXT("Bolivar Roads"), -20990.0, 24210.0 },
		Dike = { TEXT("Texas City Dike"), -16020.0, 15460.0 }, ClearLake = { TEXT("Clear Lake"), 430.0, -4410.0 };
	for (const FPoint& Pt : { Seawall, Pier, Mouth, Roads, Dike, ClearLake })
	{
		AddInfo(FString::Printf(TEXT("%s: mask %.2f"), Pt.Name, Ocean->MaskAt(Pt.X, Pt.Y)));
	}
	AddInfo(FString::Printf(TEXT("Mask built in %.0f ms"), BuildMs));
	TestTrue(TEXT("Full sea off the Seawall"), Ocean->MaskAt(Seawall.X, Seawall.Y) > 0.95);
	TestTrue(TEXT("Full sea at the Pleasure Pier"), Ocean->MaskAt(Pier.X, Pier.Y) > 0.9);
	TestTrue(TEXT("Full sea between the jetty heads"), Ocean->MaskAt(Mouth.X, Mouth.Y) > 0.9);
	TestTrue(TEXT("Falls inside Bolivar Roads (some, but well under the open sea)"), Ocean->MaskAt(Roads.X, Roads.Y) > 0.05 && Ocean->MaskAt(Roads.X, Roads.Y) < 0.6);
	TestTrue(TEXT("Next to nothing at the Texas City Dike"), Ocean->MaskAt(Dike.X, Dike.Y) < 0.1);
	TestEqual(TEXT("None in Clear Lake"), Ocean->MaskAt(ClearLake.X, ClearLake.Y), 0.0);
	// Wall clock under a loaded machine: about 50 ms on the Mac and 326 ms alone on the PC, which failed 0.5 s once under
	// load. 2 s still catches an accidental extra march (each is a few hundred ms).
	TestTrue(TEXT("Mask builds fast enough for the game thread (under 2 s)"), BuildMs < 2000.0);

	// Felt where it reaches: the sea height and the added resistance follow the mask.
	FWaveField Waves(3);
	Waves.SetOcean(Ocean);
	const double Chop = FWaveField(3).SignificantHeight();
	TestTrue(TEXT("Clear Lake's sea is the chop alone"), FMath::Abs(Waves.SignificantHeightAt(ClearLake.X, ClearLake.Y) - Chop) < 1e-9);
	TestTrue(TEXT("Off the Seawall the sea carries the swell"), Waves.SignificantHeightAt(Seawall.X, Seawall.Y) > 0.95 * Ocean->SignificantHeight());
	auto Sail = [&](const FPoint& At, bool bOcean)
	{
		FWindParams P;
		P.SpeedKnots = 12.0;
		P.FromDegrees = 140.0;   // close-hauled (TWA 50) heading east
		const FWindField Wind(P);
		FWaveField Sea(3);
		if (bOcean) Sea.SetOcean(Ocean);
		FBoatModel Boat;
		Boat.Reset(At.X, At.Y, 90.0 * kDegToRad, 3.0);
		FBoatControls C;
		FAutoTrim Trim;
		FAutopilot Pilot;
		Pilot.TargetTWADeg = 50.0;
		double Speed = 0.0;
		int32 N = 0;
		for (int32 I = 0; I < int32(90.0 * PhysicsHz); ++I)
		{
			C = Trim.Update(Boat, C, PhysicsDt);
			C.Tiller = Pilot.Update(Boat);
			Boat.Step(PhysicsDt, C, Wind, &Sea);
			if (I > int32(45.0 * PhysicsHz)) { Speed += Boat.GetTelemetry().BoatSpeed; ++N; }
		}
		return Speed / N / kKnot;
	};
	const double LakeFlat = Sail(ClearLake, false), LakeOcean = Sail(ClearLake, true);
	const double GulfFlat = Sail(Seawall, false), GulfOcean = Sail(Seawall, true);
	AddInfo(FString::Printf(TEXT("Close-hauled: Clear Lake %.2f kn without the ocean, %.2f with; off the Seawall %.2f without, %.2f with"),
		LakeFlat, LakeOcean, GulfFlat, GulfOcean));
	TestTrue(TEXT("In Clear Lake the ocean changes nothing"), FMath::Abs(LakeOcean - LakeFlat) < 1e-6);
	// A measurable slowing: 97.8% of her flat-water speed with the orbital flow (docs/surfing/; under 97% before it).
	TestTrue(TEXT("Off the Seawall the swell slows her upwind"), GulfOcean < 0.985 * GulfFlat);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOceanAddedResistanceTest, "SailingSim.Physics.AddedResistanceInWaves", Flags)
bool FOceanAddedResistanceTest::RunTest(const FString& Parameters)
{
	// A J/22 in 12 kn: flat water, then a 1.5 m Gulf sea (wind sea and swell). Upwind she pitches into it and slows
	// noticeably; reaching and running she barely notices (long waves are ridden over, not pushed through).
	auto Sail = [](double TwaDeg, bool bSea)
	{
		FWindParams P;
		P.SpeedKnots = 12.0;
		P.FromDegrees = 180.0;
		const FWindField Wind(P);
		FWaveField Waves(3);
		if (bSea)
		{
			std::shared_ptr<FOcean> Ocean = std::make_shared<FOcean>();
			Ocean->Configure(GulfSea());
			Waves.SetOcean(Ocean);
		}
		FBoatModel Boat;
		Boat.Reset(0.0, 0.0, (180.0 - TwaDeg) * kDegToRad, 3.0);
		FBoatControls C;
		FAutoTrim Trim;
		FAutopilot Pilot;
		Pilot.TargetTWADeg = TwaDeg;
		double Speed = 0.0;
		int32 N = 0;
		for (int32 I = 0; I < int32(180.0 * PhysicsHz); ++I)
		{
			C = Trim.Update(Boat, C, PhysicsDt);
			C.Tiller = Pilot.Update(Boat);
			Boat.Step(PhysicsDt, C, Wind, &Waves);
			if (I > int32(60.0 * PhysicsHz)) { Speed += Boat.GetTelemetry().BoatSpeed; ++N; }
		}
		return Speed / N / kKnot;
	};
	for (const double Twa : { 50.0, 90.0, 140.0 })
	{
		const double Flat = Sail(Twa, false), Sea = Sail(Twa, true);
		const double Loss = 1.0 - Sea / Flat;
		AddInfo(FString::Printf(TEXT("TWA %.0f: %.2f kn flat, %.2f kn in the sea (%.0f%% slower)"), Twa, Flat, Sea, Loss * 100.0));
		// A 22-footer close-hauled in a short 1.5 m sea loses a quarter to a third of her speed (Gerritsma-Beukelman added
		// resistance; since Phase 8 the rudder also carries weather helm through it).
		if (Twa < 60.0) TestTrue(TEXT("Upwind in a 1.5 m sea: 10 to 35% slower"), Loss > 0.10 && Loss < 0.35);
		else TestTrue(FString::Printf(TEXT("TWA %.0f: under 10%% slower"), Twa), Loss < 0.10);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOceanLongPassageTest, "SailingSim.Coast.LongPassageStable", Flags)
bool FOceanLongPassageTest::RunTest(const FString& Parameters)
{
	// A J/22 sets out on the Gulf passage plan (Galveston entrance, sea buoy, along the beach toward Freeport) with the
	// AI helmsman, in the open sea, for ninety minutes: she must stay upright, afloat, off the bottom and keep making
	// way down the plan, with nothing in the simulation running away (no NaN, bounded motion).
	FLakeData Gulf;
	if (!TestTrue(TEXT("Gulf passage loads"), Gulf.Load(FLakeData::DefaultDirectory(), TEXT("GulfPassage")))) return false;
	FWindParams P;
	P.SpeedKnots = 12.0;
	P.FromDegrees = 150.0;
	P.GustIntensity = 0.15;
	P.ShiftDegrees = 6.0;
	const FWindField Wind(P);
	FWaveField Waves(5);
	std::shared_ptr<FOcean> Ocean = std::make_shared<FOcean>();
	Ocean->Configure(GulfSea(1.0));
	Ocean->BuildMask(Gulf.Terrain);
	Waves.SetOcean(Ocean);
	FTrafficSim Sim;
	Sim.SetWorld(&Wind, &Waves, &Gulf.Terrain);
	std::vector<std::pair<double, double>> Route;
	for (const TPair<FString, FVector2D>& W : Gulf.Passage) Route.push_back({ W.Value.X, W.Value.Y });
	const FVector2D Start = Gulf.Passage[0].Value;
	const int32 Id = Sim.AddSailboat(EBoatType::J22, Start.X, Start.Y, FMath::Atan2(Route[1].second - Start.Y, Route[1].first - Start.X), Route, "Passage J/22");
	Sim.Find(Id)->bLoopRoute = false;
	Sim.Find(Id)->RouteIndex = 1;
	double MaxHeel = 0.0, LogNm = 0.0;
	int32 Aground = 0, Capsized = 0;
	bool bFinite = true;
	const double Minutes = 90.0;
	for (int32 Frame = 0; Frame < int32(Minutes * 60.0 * 10.0); ++Frame)
	{
		Sim.Step(0.1);
		const FTrafficVessel* V = Sim.Find(Id);
		const FBoatTelemetry& T = V->Boat->GetTelemetry();
		LogNm += FMath::Max(0.0, T.SpeedThroughWater) * 0.1 / 1852.0;
		MaxHeel = FMath::Max(MaxHeel, FMath::Abs(T.Heel));
		Aground += T.bAground;
		Capsized += T.bCapsized;
		const Vec3 Pos = V->Boat->GetState().Position;
		if (!FMath::IsFinite(Pos.X) || !FMath::IsFinite(Pos.Y) || !FMath::IsFinite(Pos.Z)) { bFinite = false; break; }
	}
	const FTrafficVessel* V = Sim.Find(Id);
	AddInfo(FString::Printf(TEXT("%.0f minutes: %.1f nm by the log, waypoint %d of %d reached, max heel %.0f deg, aground %d samples, capsized %d"),
		Minutes, LogNm, int32(V->RouteIndex), int32(Route.size()), FMath::RadiansToDegrees(MaxHeel), Aground, Capsized));
	TestTrue(TEXT("Physics stays finite"), bFinite);
	TestEqual(TEXT("Never capsized"), Capsized, 0);
	TestEqual(TEXT("Never aground"), Aground, 0);
	TestTrue(TEXT("Heel stays within a knockdown (under 50 degrees)"), MaxHeel < FMath::DegreesToRadians(50.0));
	TestTrue(TEXT("Makes her way down the plan (6 nm or more by the log)"), LogNm > 6.0);
	TestTrue(TEXT("Passes the sea buoy and on toward the next mark"), V->RouteIndex >= 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReplayTest, "SailingSim.Smoke.ReplayRecordsAndPlays", Flags)
bool FReplayTest::RunTest(const FString& Parameters)
{
	// Record a minute of sailing, then draw it back: the replayed boat is where the real one was.
	FWindParams P;
	P.SpeedKnots = 12.0;
	const FWindField Wind(P);
	FBoatModel Boat;
	Boat.Reset(0.0, 0.0, 1.2, 3.0);
	FBoatControls C;
	FAutoTrim Trim;
	FAutopilot Pilot;
	Pilot.TargetTWADeg = 70.0;
	FReplay Run;
	Run.Begin(int32(EBoatType::J22), TEXT("Test"), Boat.GetState().Time);
	FBoatState At30;
	for (int32 I = 0; I < int32(60.0 * PhysicsHz); ++I)
	{
		C = Trim.Update(Boat, C, PhysicsDt);
		C.Tiller = Pilot.Update(Boat);
		Boat.Step(PhysicsDt, C, Wind);
		Run.Record(Boat);
		if (I == int32(30.0 * PhysicsHz)) At30 = Boat.GetState();
	}
	AddInfo(FString::Printf(TEXT("%d frames over %.1f s"), Run.Frames.Num(), Run.Duration()));
	TestTrue(TEXT("Ten frames a second"), FMath::Abs(Run.Frames.Num() - 600) <= 2);
	FReplayFrame F;
	TestTrue(TEXT("A moment in the run samples"), Run.Sample(At30.Time - Run.StartTime, F));
	const double Off = (F.State.Position - At30.Position).Length();
	AddInfo(FString::Printf(TEXT("At 30 s the replay is %.3f m from where she was"), Off));
	TestTrue(TEXT("The replay is where she was (within 5 cm)"), Off < 0.05);
	FBoatModel Ghost;
	FReplay::Apply(F, Ghost);
	TestTrue(TEXT("A ghost model takes the frame"), (Ghost.GetState().Position - F.State.Position).Length() < 1e-6 && Ghost.GetTelemetry().NumMainStrips == Boat.GetTelemetry().NumMainStrips);
	TestFalse(TEXT("No frame past the end"), Run.Sample(Run.Duration() + 1.0, F));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLogbookTest, "SailingSim.Smoke.LogbookWritesEntries", Flags)
bool FLogbookTest::RunTest(const FString& Parameters)
{
	FLogbook Log;
	Log.Begin(TEXT("Test water"), TEXT("J/22"), 1792000000.0, 0.0);
	for (int32 I = 0; I < 3; ++I)
	{
		FLogEntry E;
		E.UnixTime = 1792000000.0 + I * 1800.0;
		E.Kind = I == 1 ? TEXT("Event") : TEXT("Watch");
		E.Latitude = 29.5446;
		E.Longitude = -95.0193;
		E.SpeedKnots = 5.0 + I;
		E.Remarks = I == 1 ? TEXT("Fix by bearings") : TEXT("");
		Log.Add(E);
	}
	FString Json;
	TSharedPtr<FJsonObject> Root;
	TestTrue(TEXT("The log file is written"), FFileHelper::LoadFileToString(Json, *Log.GetFilePath()) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) && Root.IsValid());
	if (Root.IsValid()) TestEqual(TEXT("All three entries saved"), Root->GetArrayField(TEXT("entries")).Num(), 3);
	TestEqual(TEXT("Best speed"), Log.MaxSpeedKnots, 7.0);
	FLogbook Archive;
	TestTrue(TEXT("Logbook can reopen a saved sail"), FLogbook::ReadArchive(Log.GetFilePath(), Archive));
	TestTrue(TEXT("Archive cannot write back to the session"), Archive.GetFilePath().IsEmpty());
	TestEqual(TEXT("Archive boat"), Archive.GetBoat(), Log.GetBoat());
	TestEqual(TEXT("Archive peak speed"), Archive.MaxSpeedKnots, Log.MaxSpeedKnots);
	TestEqual(TEXT("Archive start"), Archive.SessionStartUnix, Log.SessionStartUnix);
	if (TestEqual(TEXT("Archive entries"), Archive.GetEntries().Num(), 3))
		TestEqual(TEXT("Archive event"), Archive.GetEntries()[1].Remarks, FString(TEXT("Fix by bearings")));
	FFileHelper::SaveStringToFile(TEXT("{\"area\":\"Test water\",\"boat\":\"J/22\",\"entries\":[{}]}"), *Log.GetFilePath());
	TestFalse(TEXT("Incomplete entries are rejected"), FLogbook::ReadArchive(Log.GetFilePath(), Archive));
	const FString Pos = FLogbook::FormatPosition(29.5446, -95.0193);
	AddInfo(Pos);
	TestTrue(TEXT("Position written in degrees and minutes"), Pos.Contains(TEXT("29")) && Pos.Contains(TEXT("32.68'N")) && Pos.Contains(TEXT("01.16'W")));
	IFileManager::Get().Delete(*Log.GetFilePath());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLogbookLocalTimeTest, "SailingSim.Smoke.LogbookListsLocalTime", Flags)
bool FLogbookLocalTimeTest::RunTest(const FString& Parameters)
{
	// A checkride sailed at 14:00 on Ray Hubbard (CDT, UTC-5: 19:00 UTC on 10 Oct 2026) lists at 14:00, not 19:00.
	const double Sailed = 1791658800.0;
	TestEqual(TEXT("Stamp is the local clock"), FLogbook::LocalStamp(Sailed, -5.0), FString(TEXT("2026-10-10 1400")));
	TestEqual(TEXT("UTC with no offset"), FLogbook::LocalStamp(Sailed, 0.0), FString(TEXT("2026-10-10 1900")));
	// The local date can be the day before UTC's: 02:30 UTC on 25 Nov is 20:30 on 24 Nov in CST (UTC-6).
	TestEqual(TEXT("Local date rolls back"), FLogbook::LocalStamp(1795573800.0, -6.0), FString(TEXT("2026-11-24 2030")));
	TestEqual(TEXT("Marseille in summer (UTC+2)"), FLogbook::LocalStamp(Sailed, 2.0), FString(TEXT("2026-10-10 2100")));

	FLogbook Log;
	Log.Begin(TEXT("Lake Ray Hubbard (Rush Creek YC)"), TEXT("J/22"), Sailed, -5.0);
	const FString Base = FPaths::GetBaseFilename(Log.GetFilePath());
	AddInfo(Base);
	TestTrue(TEXT("The file is named by the local clock"), Base.StartsWith(TEXT("2026-10-10 1400 ")));
	FString When, Where;
	FLogbook::ListLabel(Base, When, Where);
	TestEqual(TEXT("The list shows the game's 14:00"), When, FString(TEXT("10 Oct 2026, 14:00")));
	TestEqual(TEXT("A sail logged under the club's old name lists the new one"), Where, FString(TEXT("Lake Ray Hubbard, Lakeside YC")));
	Log.Begin(TEXT("Lake Ray Hubbard (Lakeside YC)"), TEXT("Club Keelboat 22"), Sailed, -5.0);
	FLogbook::ListLabel(FPaths::GetBaseFilename(Log.GetFilePath()), When, Where);
	TestEqual(TEXT("The list shows the water"), Where, FString(TEXT("Lake Ray Hubbard, Lakeside YC")));
	FLogbook::ListLabel(TEXT("notes"), When, Where);
	TestEqual(TEXT("A name without a stamp is shown as it is"), When, FString(TEXT("notes")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKeyRebindTest, "SailingSim.Smoke.KeyRebinding", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FKeyRebindTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SailingKeysWorld"));
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay();
	ASailboatPawn* Boat = World->SpawnActor<ASailboatPawn>(FVector::ZeroVector, FRotator::ZeroRotator);
	USailingInputSettings* Settings = GetMutableDefault<USailingInputSettings>();
	const TArray<FSailingKeyBinding> Saved = Settings->Bindings;
	auto KeyOf = [&](FName Action, bool bNeg)
	{
		for (const FSailingKeyBinding& B : Settings->GetBindings())
			if (B.Action == Action && (B.Scale < 0.f) == bNeg && !B.Key.IsGamepadKey() && !B.Key.IsMouseButton() && !B.Key.IsAxis1D() && !B.Key.IsAxis2D()) return B.Key;
		return FKey();
	};
	if (TestNotNull(TEXT("Boat spawns"), Boat))
	{
		// Board up/down to L: L was learning mode, so learning mode takes K.
		TestTrue(TEXT("Rebind the board"), Boat->Rebind(TEXT("Board"), false, EKeys::L));
		TestEqual(TEXT("Board is on L"), KeyOf(TEXT("Board"), false), EKeys::L);
		TestEqual(TEXT("Learning mode took the board's old key (K)"), KeyOf(TEXT("ToggleLearning"), false), EKeys::K);
		// Steering to port moves to the left arrow's partner: Q (the jib sheet's ease, which swaps to A).
		TestTrue(TEXT("Rebind steering to port"), Boat->Rebind(TEXT("Tiller"), true, EKeys::Q));
		TestEqual(TEXT("Steer to port on Q"), KeyOf(TEXT("Tiller"), true), EKeys::Q);
		TestEqual(TEXT("Jib ease took A"), KeyOf(TEXT("JibSheet"), false), EKeys::A);
		TestFalse(TEXT("No such command"), Boat->Rebind(TEXT("Teleport"), false, EKeys::F1));
		// The gamepad column: the reef to RB (the jib sheet's trim gives it up: the reef had no button to swap back).
		TestTrue(TEXT("Rebind the reef to RB"), Boat->Rebind(TEXT("Reef"), false, EKeys::Gamepad_RightShoulder));
		const ASailboatPawn::FKeyRow* Reef = Boat->GetKeyRows().FindByPredicate([](const ASailboatPawn::FKeyRow& R) { return R.Action == TEXT("Reef"); });
		TestTrue(TEXT("The reef's row shows RB and keeps R"), Reef && Reef->PadKey == EKeys::Gamepad_RightShoulder && Reef->Key == EKeys::R);
		TestFalse(TEXT("A trigger isn't a button"), Boat->Rebind(TEXT("Reef"), false, EKeys::Gamepad_RightTriggerAxis));
		Boat->ResetKeys();
		TestEqual(TEXT("Reset: the board back on K"), KeyOf(TEXT("Board"), false), EKeys::K);
		const ASailboatPawn::FKeyRow* Jib = Boat->GetKeyRows().FindByPredicate([](const ASailboatPawn::FKeyRow& R) { return R.Action == TEXT("JibSheet") && R.bNegative; });
		TestTrue(TEXT("Reset: jib trim back on RB"), Jib && Jib->PadKey == EKeys::Gamepad_RightShoulder);
		Boat->Destroy();
	}
	// Leave the player's keys as they were.
	Settings->Bindings = Saved;
	Settings->SaveConfig();
	World->EndPlay(EEndPlayReason::Quit);   // before the world goes (BareTestWorld.h)
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif

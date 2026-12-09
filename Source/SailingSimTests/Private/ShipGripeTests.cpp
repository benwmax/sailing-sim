#include "Misc/AutomationTest.h"
#include "AutoTrim.h"
#include "BoatModel.h"
#include "FixedStepper.h"
#include "ShipHandling.h"
#include "ShipSailPlans.h"
#include "Waves.h"
#include "Wind.h"
#include <cmath>

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

// docs/frigate-gripe/ (sailing-feedback #39): the frigate held at TWA 70 by the demo went astern in a gusty 22 and 30 kn.
// These sail her as the demo does (the trimmer's hands bracing, the autopilot at 0.8 of the helm) in the polar's sea, at
// the game's 3 kn start, in the game's gusts (the Mann tile the module loads).
namespace ShipGripeTestsLocal
{
	constexpr EAutomationTestFlags GripeFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	struct FGripeRun
	{
		double MeanKnots = 0.0;   // forward speed, after the first two minutes
		double MinKnots = 1e9;    // the slowest one-second mean after the first two minutes
		int Eases = 0;
	};

	/** bFixed: the game's demo now (yards braced for the course at the start, the plan for the wind, the gripe ease);
	 *  otherwise as before (all plain sail, yards square). TurnAt/TurnTo: the course changed once (a bear-away). */
	FGripeRun Sail(double WindKnots, double TwaDeg, double Gust, uint32_t Seed, double StartKnots, double Seconds, bool bFixed,
		double TurnAt = -1.0, double TurnTo = 0.0)
	{
		const FBoatConfig C = FBoatConfig::Make(EBoatType::Commonwealth);
		FWindParams WindParams;
		WindParams.SpeedKnots = WindKnots;
		WindParams.GustIntensity = Gust;
		WindParams.ShiftDegrees = Gust > 0.0 ? 8.0 : 0.0;
		WindParams.Seed = Seed;
		const FWindField Wind(WindParams);
		FWaveField Waves(7);
		FWaveParams WaveParams;
		WaveParams.WindSpeedKnots = WindKnots;
		WaveParams.FetchMeters = kPolarFetchMeters;
		WaveParams.bCalibrationSea = true;
		Waves.SetWind(WaveParams);
		Waves.SnapToTarget();
		FBoatModel Boat(C);
		Boat.Reset(0.0, 0.0, -TwaDeg * kDegToRad, StartKnots * kKnot);
		FAutopilot Pilot;
		Pilot.TargetTWADeg = TwaDeg;
		Pilot.MaxTiller = 0.8;
		FAutoTrim Trim;
		FBoatControls Controls; // all plain sail, the yards square
		if (bFixed)
		{
			ApplyShipSailPlan(C, DemoShipSailPlan(WindKnots, TwaDeg, -1), Controls, false);
			BraceYardsForCourse(C, TwaDeg, Controls, Boat.GetMutableState());
		}
		FShipGripeEase Ease;
		FGripeRun Out;
		const int Steps = int(Seconds * PhysicsHz);
		const int PerSecond = int(PhysicsHz);
		double Second = 0.0, Sum = 0.0;
		int N = 0;
		for (int I = 0; I < Steps; ++I)
		{
			if (TurnAt >= 0.0 && I * PhysicsDt >= TurnAt) Pilot.TargetTWADeg = TurnTo;
			Controls = Trim.Update(Boat, Controls, PhysicsDt);
			Controls.Tiller = Pilot.Update(Boat);
			if (bFixed) Ease.Update(Boat, Pilot.TargetTWADeg, Pilot.MaxTiller, PhysicsDt, Controls);
			Boat.Step(PhysicsDt, Controls, Wind, &Waves);
			if (I < 120 * PerSecond) continue;
			const double Kn = Boat.GetTelemetry().ForwardSpeed / kKnot;
			Sum += Kn;
			++N;
			Second += Kn;
			if ((I + 1) % PerSecond == 0)
			{
				Out.MinKnots = FMath::Min(Out.MinKnots, Second / PerSecond);
				Second = 0.0;
			}
		}
		Out.MeanKnots = N > 0 ? Sum / N : 0.0;
		Out.Eases = Ease.Eases();
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingShipGripeEaseTest, "SailingSim.Physics.ShipGripeEase", ShipGripeTestsLocal::GripeFlags)
bool FSailingShipGripeEaseTest::RunTest(const FString&)
{
	using namespace ShipGripeTestsLocal;
	TestNotNull(TEXT("The Mann tile is loaded (Content/TerrainData/Wind.mann): these runs are in the game's gusts"), FTurbulenceTile::Shared());
	// Gusty 30 kn at TWA 70, as the PC saw it (before the fix seed 1 averaged -3.0 kn; seed 7 on port -2.3 kn with 317 s
	// astern, and that one needs the ease, not just the plan). Fixed: never astern after two minutes, way on.
	struct FCase { double Twa; uint32_t Seed; };
	for (const FCase& K : { FCase{ 70.0, 1u }, FCase{ -70.0, 7u } })
	{
		const FGripeRun After = Sail(30.0, K.Twa, 0.12, K.Seed, 3.0, 400.0, true);
		AddInfo(FString::Printf(TEXT("Fixed, gusty 30 kn, TWA %.0f, seed %u: %.2f kn (slowest second %.2f), %d eases"), K.Twa, K.Seed, After.MeanKnots, After.MinKnots, After.Eases));
		TestTrue(FString::Printf(TEXT("TWA %.0f seed %u: never astern after two minutes"), K.Twa, K.Seed), After.MinKnots > 0.0);
		TestTrue(FString::Printf(TEXT("TWA %.0f seed %u: way on (7 kn and up on average)"), K.Twa, K.Seed), After.MeanKnots > 7.0);
	}
	// A bear-away (70 to 130 at 200 s in a steady 16 kn) is not a gripe: the helm is hard over while she pays off.
	{
		const FGripeRun Turn = Sail(16.0, 70.0, 0.0, 1, 4.0, 300.0, true, 200.0, 130.0);
		AddInfo(FString::Printf(TEXT("Steady 16 kn, bearing away 70 to 130: %d eases"), Turn.Eases));
		TestEqual(TEXT("Bearing away: no ease"), Turn.Eases, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingShipGripeEaseSailsTest, "SailingSim.Physics.ShipGripeEaseSails", ShipGripeTestsLocal::GripeFlags)
bool FSailingShipGripeEaseSailsTest::RunTest(const FString&)
{
	// Held 30 deg inside her course with the helm hard up: eased after the course has been held 20 s and the gripe 3 s;
	// the spanker and the mizzen only; Reset sets them again.
	const FBoatConfig C = FBoatConfig::Make(EBoatType::Commonwealth);
	FBoatModel Boat(C);
	FWindParams WindParams;
	WindParams.SpeedKnots = 30.0;
	const FWindField Wind(WindParams);
	Boat.Reset(0.0, 0.0, -40.0 * kDegToRad, 0.0);
	Boat.Step(PhysicsDt, FBoatControls(), Wind);   // telemetry: TWA 40
	FShipGripeEase Ease;
	FBoatControls Controls;
	Controls.Tiller = -0.8;
	for (int I = 0; I < int(20.0 * PhysicsHz); ++I) Ease.Update(Boat, 70.0, 0.8, PhysicsDt, Controls);
	TestFalse(TEXT("20 s: the course not yet held long enough"), Ease.IsEased());
	for (int I = 0; I < int(4.0 * PhysicsHz); ++I) Ease.Update(Boat, 70.0, 0.8, PhysicsDt, Controls);
	TestTrue(TEXT("24 s: eased"), Ease.IsEased());
	TestTrue(TEXT("Eased: the spanker is down"), Controls.bMainDown);
	int Clewed = 0, Mizzen = -1;
	for (const FSquareSailDef& S : C.Square.Sails) Mizzen = FMath::Max(Mizzen, S.Mast);
	for (int I = 0; I < int(C.Square.Sails.size()); ++I)
	{
		const bool bMizzen = C.Square.Sails[I].Mast == Mizzen;
		if (bMizzen && Controls.SquareSet[I] == ESailSet::Clewed) ++Clewed;
		if (!bMizzen) TestTrue(TEXT("Eased: the fore and main sails stay set"), Controls.SquareSet[I] == ESailSet::Set);
	}
	TestTrue(TEXT("Eased: the mizzen's sails are clewed up"), Clewed > 0);
	Ease.Reset(C, Controls);
	TestFalse(TEXT("Reset: not eased"), Ease.IsEased());
	TestFalse(TEXT("Reset: the spanker set again"), Controls.bMainDown);
	for (int I = 0; I < int(C.Square.Sails.size()); ++I) TestTrue(TEXT("Reset: every square sail set again"), Controls.SquareSet[I] == ESailSet::Set);
	// A fore-and-aft boat: nothing.
	const FBoatConfig SloopConfig;
	FBoatModel J22(SloopConfig);
	J22.Reset(0.0, 0.0, -40.0 * kDegToRad, 0.0);
	J22.Step(PhysicsDt, FBoatControls(), Wind);
	FShipGripeEase Other;
	FBoatControls Sloop;
	Sloop.Tiller = -0.8;
	for (int I = 0; I < int(30.0 * PhysicsHz); ++I) Other.Update(J22, 70.0, 0.8, PhysicsDt, Sloop);
	TestFalse(TEXT("The J/22: never eased"), Other.IsEased());
	TestFalse(TEXT("The J/22: main untouched"), Sloop.bMainDown);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingDemoShipSailPlanTest, "SailingSim.Physics.DemoShipSailPlan", ShipGripeTestsLocal::GripeFlags)
bool FSailingDemoShipSailPlanTest::RunTest(const FString&)
{
	TestEqual(TEXT("12 kn close-hauled: topgallants in"), DemoShipSailPlan(12.0, 70.0, -1), 2);
	TestEqual(TEXT("22 kn close-hauled: double-reefed topsails"), DemoShipSailPlan(22.0, -70.0, -1), 4);
	TestEqual(TEXT("8 kn on the beam: all plain sail"), DemoShipSailPlan(8.0, 90.0, -1), 0);
	TestEqual(TEXT("16 kn on the beam: royals in"), DemoShipSailPlan(16.0, 90.0, -1), 1);
	TestEqual(TEXT("30 kn on the beam: double-reefed (never close-reefed)"), DemoShipSailPlan(30.0, 90.0, -1), 4);
	TestEqual(TEXT("30 kn large: all plain sail"), DemoShipSailPlan(30.0, 120.0, -1), 0);
	TestEqual(TEXT("36 kn large: topgallants in"), DemoShipSailPlan(36.0, -150.0, -1), 2);
	TestEqual(TEXT("Topgallants in at 20 kn close-hauled: kept (within 2 kn)"), DemoShipSailPlan(20.0, 70.0, 2), 2);
	TestEqual(TEXT("Topgallants in at 22 kn close-hauled: reefed"), DemoShipSailPlan(22.0, 70.0, 2), 4);
	TestEqual(TEXT("Reefed at 18 kn close-hauled: kept"), DemoShipSailPlan(18.0, 70.0, 4), 4);
	TestEqual(TEXT("Reefed at 16 kn close-hauled: shaken out"), DemoShipSailPlan(16.0, 70.0, 4), 2);
	// The demo's start: a launch pointing within 70 deg of the wind is turned off it on the same tack; others are kept.
	TestEqual(TEXT("Launch at TWA -10 (wind from north, heading 10): port close reach, heading 70"), DemoShipStartYawDeg(0.0, 10.0), 70.0);
	TestEqual(TEXT("Launch at TWA 30 (heading -30): starboard close reach, heading -70"), DemoShipStartYawDeg(0.0, -30.0), -70.0);
	TestEqual(TEXT("Launch at TWA 150: kept"), DemoShipStartYawDeg(0.0, -150.0), -150.0);
	TestEqual(TEXT("Launch at TWA 80: kept"), DemoShipStartYawDeg(90.0, 10.0), 10.0);
	TestEqual(TEXT("Across north (wind from 350, heading 0, TWA -10): heading 60 (420)"), std::fmod(DemoShipStartYawDeg(350.0, 0.0), 360.0), 60.0);
	return true;
}

#endif

#include "Misc/AutomationTest.h"
#include "AutoTrim.h"
#include "BoatModel.h"
#include "FixedStepper.h"
#include "ShipHandling.h"
#include "ShipSailPlans.h"
#include "Waves.h"
#include "Wind.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

// docs/frigate-gripe/ (sailing-feedback #39): the frigate held at TWA 70 by the demo went astern in a gusty 22 and 30 kn.
// These sail her as the demo does (the trimmer's hands bracing, the autopilot at 0.8 of the helm) in the polar's sea, from
// the game's start: 3 kn, her yards braced for the course (BraceYardsForCourse).
namespace ShipGripeTestsLocal
{
	constexpr EAutomationTestFlags GripeFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	struct FGripeRun
	{
		double MeanKnots = 0.0;   // forward speed, after the first two minutes
		double MinKnots = 1e9;    // the slowest one-second mean after the first two minutes
		int Eases = 0;
		bool bEasedAtEnd = false;
	};

	FGripeRun Sail(double WindKnots, double TwaDeg, double Gust, double StartKnots, double Seconds, bool bEase)
	{
		const FBoatConfig C = FBoatConfig::Make(EBoatType::Commonwealth);
		FWindParams WindParams;
		WindParams.SpeedKnots = WindKnots;
		WindParams.GustIntensity = Gust;
		WindParams.ShiftDegrees = Gust > 0.0 ? 8.0 : 0.0;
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
		FBoatControls Controls; // all plain sail
		BraceYardsForCourse(C, TwaDeg, Controls, Boat.GetMutableState());
		FShipGripeEase Ease;
		FGripeRun Out;
		const int Steps = int(Seconds * PhysicsHz);
		const int PerSecond = int(PhysicsHz);
		double Second = 0.0, Sum = 0.0;
		int N = 0;
		for (int I = 0; I < Steps; ++I)
		{
			Controls = Trim.Update(Boat, Controls, PhysicsDt);
			Controls.Tiller = Pilot.Update(Boat);
			if (bEase) Ease.Update(Boat, Pilot.TargetTWADeg, Pilot.MaxTiller, PhysicsDt, Controls);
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
		Out.bEasedAtEnd = Ease.IsEased();
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingShipGripeEaseTest, "SailingSim.Physics.ShipGripeEase", ShipGripeTestsLocal::GripeFlags)
bool FSailingShipGripeEaseTest::RunTest(const FString&)
{
	using namespace ShipGripeTestsLocal;
	// A steady breeze: she steers easily close-hauled, the crew never touch the after sails and nothing changes.
	{
		const FGripeRun With = Sail(22.0, 70.0, 0.0, 4.0, 240.0, true);
		const FGripeRun Without = Sail(22.0, 70.0, 0.0, 4.0, 240.0, false);
		AddInfo(FString::Printf(TEXT("Steady 22 kn, TWA 70: %.2f kn (min %.2f), %d eases; without %.2f kn"), With.MeanKnots, With.MinKnots, With.Eases, Without.MeanKnots));
		TestEqual(TEXT("Steady 22 kn: no ease"), With.Eases, 0);
		TestEqual(TEXT("Steady 22 kn: the same run as without it"), With.MeanKnots, Without.MeanKnots);
		TestTrue(TEXT("Steady 22 kn: she sails her six points"), With.MeanKnots > 7.0);
	}
	// Gusty 22 and 30 kn (the PC's -SailingHoldTWA=70 runs: -0.2 and -1.1 kn): no sternway, way on.
	for (const double Knots : { 22.0, 30.0 })
	{
		const FGripeRun With = Sail(Knots, 70.0, 0.12, 3.0, 600.0, true);
		const FGripeRun Without = Sail(Knots, 70.0, 0.12, 3.0, 600.0, false);
		AddInfo(FString::Printf(TEXT("Gusty %.0f kn, TWA 70: %.2f kn (slowest second %.2f), %d eases; without the ease %.2f kn (slowest %.2f)"),
			Knots, With.MeanKnots, With.MinKnots, With.Eases, Without.MeanKnots, Without.MinKnots));
		if (Knots >= 30.0) TestTrue(TEXT("Gusty 30 kn: the crew eased her"), With.Eases >= 1);
		TestTrue(FString::Printf(TEXT("Gusty %.0f kn: never astern after two minutes"), Knots), With.MinKnots > 0.0);
		TestTrue(FString::Printf(TEXT("Gusty %.0f kn: way on (5 kn and up on average)"), Knots), With.MeanKnots > 5.0);
	}
	// A restart sets the sails it took in again.
	{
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
		for (int I = 0; I < int(4.0 * PhysicsHz); ++I) Ease.Update(Boat, 70.0, 0.8, PhysicsDt, Controls);
		TestTrue(TEXT("40 deg off the wind steering for 70, helm hard up for 4 s: eased"), Ease.IsEased());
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
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingDemoShipSailPlanTest, "SailingSim.Physics.DemoShipSailPlan", ShipGripeTestsLocal::GripeFlags)
bool FSailingDemoShipSailPlanTest::RunTest(const FString&)
{
	TestEqual(TEXT("30 kn: all plain sail"), DemoShipSailPlan(30.0, 70.0, -1), 0);
	TestEqual(TEXT("34 kn close-hauled: double-reefed topsails"), DemoShipSailPlan(34.0, 70.0, -1), 4);
	TestEqual(TEXT("34 kn quartering: the light sails in"), DemoShipSailPlan(34.0, -120.0, -1), 2);
	TestEqual(TEXT("Reefed at 31 kn: kept"), DemoShipSailPlan(31.0, 70.0, 4), 4);
	TestEqual(TEXT("Reefed at 29 kn: all plain sail again"), DemoShipSailPlan(29.0, 70.0, 4), 0);
	TestEqual(TEXT("All plain sail at 33 kn: kept"), DemoShipSailPlan(33.0, 70.0, 0), 0);
	return true;
}

#endif

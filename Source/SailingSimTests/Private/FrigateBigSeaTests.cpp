#include "Misc/AutomationTest.h"
#include "AutoTrim.h"
#include "BoatModel.h"
#include "FixedStepper.h"
#include "Ocean.h"
#include "ShipSailPlans.h"
#include "Waves.h"
#include "Wind.h"
#include <algorithm>
#include <cmath>
#include <memory>

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

// docs/frigate-big-seas/: the frigate in the Gulf's developed 30 kn sea (the game's FOcean, 5.3 m) in a steady 30 kn. The
// waves' inertia on her keel (docs/foil-inertia/) took the keel's chord as the width of the water it carries: 12,500 t,
// six times her own mass. She was thrown sideways and over (79 to 82 deg) and slowed (10.9 kn at TWA 120 against 15.5
// in flat water). Fixed: about 30 deg and close to her flat-water speed.
namespace FrigateBigSeaTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	struct FRun { double MeanKnots = 0.0, MaxHeelDeg = 0.0; };

	FRun Sail(double TwaDeg, int Plan, double Seconds)
	{
		const FBoatConfig C = FBoatConfig::Make(EBoatType::Commonwealth);
		FWindParams WindParams;
		WindParams.SpeedKnots = 30.0;
		const FWindField Wind(WindParams);
		FWaveField Waves(7);
		FWaveParams WaveParams;
		WaveParams.WindSpeedKnots = 30.0;
		WaveParams.FetchMeters = 5000.0;
		std::shared_ptr<FOcean> Ocean = std::make_shared<FOcean>();
		FOceanParams OceanParams; // as the game's Gulf (ASailingGameMode::UpdateOcean): a developed wind sea and its swell
		OceanParams.WindMs = 30.0 * kKnot;
		OceanParams.SwellHs = 0.9;
		OceanParams.SwellTp = 9.0;
		OceanParams.SwellFromRad = 135.0 * kDegToRad;
		Ocean->Configure(OceanParams);
		Waves.SetOcean(Ocean);
		Waves.SetWind(WaveParams);
		Waves.SnapToTarget();
		FBoatModel Boat(C);
		Boat.Reset(0.0, 0.0, -TwaDeg * kDegToRad, 8.0 * kKnot);
		FAutopilot Pilot;
		Pilot.TargetTWADeg = TwaDeg;
		Pilot.MaxTiller = 0.8;
		FAutoTrim Trim;
		FBoatControls Controls;
		ApplyShipSailPlan(C, Plan, Controls, false);
		FRun Out;
		int N = 0;
		const int Settle = int(120.0 * PhysicsHz);
		for (int I = 0; I < int(Seconds * PhysicsHz); ++I)
		{
			Controls = Trim.Update(Boat, Controls, PhysicsDt);
			Controls.Tiller = Pilot.Update(Boat);
			Boat.Step(PhysicsDt, Controls, Wind, &Waves);
			Waves.Update(PhysicsDt);
			if (I < Settle) continue;
			Out.MeanKnots += Boat.GetTelemetry().ForwardSpeed / kKnot;
			Out.MaxHeelDeg = std::max(Out.MaxHeelDeg, std::fabs(Boat.GetTelemetry().Heel) * kRadToDeg);
			++N;
		}
		Out.MeanKnots /= std::max(N, 1);
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingFrigateBigSeaTest, "SailingSim.Physics.FrigateBigSea", FrigateBigSeaTestsLocal::Flags)
bool FSailingFrigateBigSeaTest::RunTest(const FString&)
{
	using namespace FrigateBigSeaTestsLocal;
	// The demo's plans at 30 kn (ShipSailPlans): double-reefed topsails on the beam (before: 11.6 kn, 82 deg; after 13.9
	// kn, 28 deg; flat water 14.1), all plain sail at TWA 120 (before: 10.9 kn, 79 deg; after 15.6 kn, 31 deg; flat 15.5).
	struct FCase { double Twa; int Plan; double MinKnots; };
	for (const FCase& K : { FCase{ 90.0, 4, 13.0 }, FCase{ 120.0, 0, 14.0 } })
	{
		const FRun R = Sail(K.Twa, K.Plan, 300.0);
		AddInfo(FString::Printf(TEXT("30 kn, developed Gulf sea, TWA %.0f, plan %d: %.2f kn, max heel %.1f deg"), K.Twa, K.Plan, R.MeanKnots, R.MaxHeelDeg));
		TestTrue(FString::Printf(TEXT("TWA %.0f: never past 45 deg of heel"), K.Twa), R.MaxHeelDeg < 45.0);
		TestTrue(FString::Printf(TEXT("TWA %.0f: keeps her way (%.1f kn and up)"), K.Twa, K.MinKnots), R.MeanKnots > K.MinKnots);
	}
	return true;
}

#endif

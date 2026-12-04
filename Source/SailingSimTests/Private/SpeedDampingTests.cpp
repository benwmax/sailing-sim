#include "Misc/AutomationTest.h"
#include "BoatModel.h"
#include "EasyAssists.h"
#include "PolarReference.h"
#include "SeaTrials.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

// docs/speed-damping/: with way on, the hull's bottom damps her heave and pitch (FBoatConfig::HeaveDampingSpeedCoef), so
// she stops copying the tilt of every short wave. Before it the J/22 seesawed through the Gulf's chop upwind, tilting
// 1.7 times as far as the water under her and a fifth of a second behind it.
namespace SpeedDampingTestsLocal
{
	constexpr EAutomationTestFlags SpeedDampingFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** The Gulf off Galveston (WavePhysicsTests' GulfSea) in 15 kn from the south: its wind sea and a 1.2 m, 9 s swell from the southeast. */
	FTrialSeaSpec GulfSea15()
	{
		FTrialSeaSpec S;
		S.WindKnots = 15.0;
		S.WindFromDeg = 180.0;
		S.FetchMeters = 1.0;
		S.bOcean = true;
		S.Ocean.WindMs = 15.0 * kKnot;
		S.Ocean.WindFromRad = kPi;
		S.Ocean.SwellHs = 1.2;
		S.Ocean.SwellTp = 9.0;
		S.Ocean.SwellFromRad = 135.0 * kDegToRad;
		return S;
	}

	FBoatConfig WithCoef(EBoatType Type, double Coef)
	{
		FBoatConfig C = FBoatConfig::Make(Type);
		C.HeaveDampingSpeedCoef = Coef;
		return C;
	}
}

/**
 * The J/22 upwind in the Gulf (TWA 45, 15 kn) with and without the speed term: with it she pitches at least a fifth less
 * and tilts no more than 1.3 times the water under her (it was 1.65), and she is no slower. On flat water it changes
 * nothing (it damps motion, it makes no drag). In the polar's sea at 15 kn, 110 deg under spinnaker she stays within 8%
 * of her speed without it: a first version damped her against each column's own chop, which lifted her whenever she sat
 * on a wave face and she surfed at 8.5 kn (+15% on the polar). In the prologue gale's sea she reaches within 10% of her
 * speed without it: a second version damped her against still water, which held her down against the 3.5 m waves. The
 * foiler (Moth), the planing dinghies and the Hobie 16 have none.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingSpeedDampingTest, "SailingSim.Physics.SpeedDamping", SpeedDampingTestsLocal::SpeedDampingFlags)
bool FSailingSpeedDampingTest::RunTest(const FString&)
{
	using namespace SpeedDampingTestsLocal;
	const double Coef = FBoatConfig::Make(EBoatType::J22).HeaveDampingSpeedCoef;
	TestTrue(TEXT("The J/22 has a speed term"), Coef > 0.0);

	// Upwind in the Gulf's chop.
	const FSeaRunResult Without = RunInSea(WithCoef(EBoatType::J22, 0.0), GulfSea15(), 45.0, 0, false, 30.0, 120.0);
	const FSeaRunResult With = RunInSea(WithCoef(EBoatType::J22, Coef), GulfSea15(), 45.0, 0, false, 30.0, 120.0);
	AddInfo(FString::Printf(TEXT("Gulf upwind without: pitch %.2f deg rms, water tilt %.2f, ratio %.2f, %.2f kn"), Without.PitchRmsDeg, Without.WaterTiltRmsDeg,
		Without.PitchPerTilt, Without.MeanKnots));
	AddInfo(FString::Printf(TEXT("Gulf upwind with %.2f: pitch %.2f deg rms, water tilt %.2f, ratio %.2f, %.2f kn"), Coef, With.PitchRmsDeg, With.WaterTiltRmsDeg,
		With.PitchPerTilt, With.MeanKnots));
	TestTrue(TEXT("Without it she overshoots the water's tilt (the toy-like seesaw this fixes)"), Without.PitchPerTilt > 1.4);
	TestTrue(FString::Printf(TEXT("She pitches at least a fifth less (%.2f vs %.2f deg)"), With.PitchRmsDeg, Without.PitchRmsDeg), With.PitchRmsDeg < 0.8 * Without.PitchRmsDeg);
	TestTrue(FString::Printf(TEXT("She tilts no more than 1.3 times the water (%.2f)"), With.PitchPerTilt), With.PitchPerTilt < 1.3);
	TestTrue(FString::Printf(TEXT("She is no slower (%.2f vs %.2f kn)"), With.MeanKnots, Without.MeanKnots), With.MeanKnots > 0.98 * Without.MeanKnots);
	TestFalse(TEXT("No capsize"), With.bCapsized || Without.bCapsized);

	// Flat water: damping only, no drag.
	FTrialSeaSpec Flat;
	Flat.WindKnots = 15.0;
	Flat.FetchMeters = 1.0;
	const FSeaRunResult FlatWithout = RunInSea(WithCoef(EBoatType::J22, 0.0), Flat, 60.0, 0, false, 30.0, 30.0);
	const FSeaRunResult FlatWith = RunInSea(WithCoef(EBoatType::J22, Coef), Flat, 60.0, 0, false, 30.0, 30.0);
	AddInfo(FString::Printf(TEXT("Flat water at 60 deg: %.3f kn without, %.3f kn with"), FlatWithout.MeanKnots, FlatWith.MeanKnots));
	TestTrue(TEXT("On flat water her speed is unchanged"), FMath::Abs(FlatWith.MeanKnots - FlatWithout.MeanKnots) < 0.03);

	// The polar's sea on the reach where a lift on the wave faces made her surf.
	FAutoTrimSettings Trim;
	Trim.bHands = false;
	const FSteadyResult ReachWithout = SailSteadyWith(15.0, 110.0, Trim, WithCoef(EBoatType::J22, 0.0), 40.0, 15.0, true);
	const FSteadyResult ReachWith = SailSteadyWith(15.0, 110.0, Trim, WithCoef(EBoatType::J22, Coef), 40.0, 15.0, true);
	AddInfo(FString::Printf(TEXT("15 kn 110 deg spinnaker in the polar's sea: %.2f kn without, %.2f kn with"), ReachWithout.BoatSpeedKnots, ReachWith.BoatSpeedKnots));
	TestTrue(TEXT("She does not lock onto the chop and surf"), ReachWith.BoatSpeedKnots < 1.08 * ReachWithout.BoatSpeedKnots);

	// The prologue gale's 3.5 m sea, reaching: she rides the long waves. Damped against still water (a second version), the
	// term held her down against them and she reached at 4.5 kn instead of 6.0.
	FBoatConfig GaleWithout = WithCoef(EBoatType::J22, 0.0), GaleWith = WithCoef(EBoatType::J22, Coef);
	FSceneLimits::For(true).ApplyTo(GaleWithout);
	FSceneLimits::For(true).ApplyTo(GaleWith);
	const FSeaRunResult GaleReachWithout = RunInSea(GaleWithout, FTrialSeaSpec::Gale(1), 100.0, 2, false, 30.0, 120.0, 0.05);
	const FSeaRunResult GaleReachWith = RunInSea(GaleWith, FTrialSeaSpec::Gale(1), 100.0, 2, false, 30.0, 120.0, 0.05);
	AddInfo(FString::Printf(TEXT("Gale reach (TWA 100, Hs 3.5 m): %.2f kn without, %.2f kn with"), GaleReachWithout.MeanKnots, GaleReachWith.MeanKnots));
	TestTrue(TEXT("In the gale she still rides the long waves (within 10% of her speed without it)"), GaleReachWith.MeanKnots > 0.9 * GaleReachWithout.MeanKnots);

	TestEqual(TEXT("The foiler's hull flies: no speed term"), FBoatConfig::Make(EBoatType::Moth).HeaveDampingSpeedCoef, 0.0);
	TestEqual(TEXT("The Sunfish planes on her own lift: no speed term"), FBoatConfig::Make(EBoatType::Sunfish).HeaveDampingSpeedCoef, 0.0);
	TestEqual(TEXT("The ILCA planes on her own lift: no speed term"), FBoatConfig::Make(EBoatType::ILCA7).HeaveDampingSpeedCoef, 0.0);
	TestEqual(TEXT("The Hobie 16's slim hulls: no speed term"), FBoatConfig::Make(EBoatType::Hobie16).HeaveDampingSpeedCoef, 0.0);
	return true;
}

#endif

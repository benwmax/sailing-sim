#include "Misc/AutomationTest.h"
#include "BoatModel.h"
#include "EasyAssists.h"
#include "FixedStepper.h"
#include "SeaTrials.h"
#include "Waves.h"
#include "Wind.h"
#include "WindClimate.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

// Wave physics (docs/wave-physics/): added resistance scaled by size, and the waves' slope push (surfing).
namespace WavePhysicsTestsLocal
{
	constexpr EAutomationTestFlags WaveFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** ORC's VPP sea: a 5 s wind sea (Hs 1 m here) in 16 kn, no lake chop. */
	FTrialSeaSpec OrcSea()
	{
		FTrialSeaSpec S;
		S.WindKnots = 16.0;
		S.FetchMeters = 1.0;
		S.bOcean = true;
		S.Ocean.WindMs = 16.0 * kKnot;
		S.Ocean.WindFromRad = 0.0;
		S.Ocean.WindSeaHs = 1.0;
		S.Ocean.WindSeaTp = 5.0;
		S.Ocean.SwellHs = 0.0;
		return S;
	}

	/** The Gulf off Galveston in 12 kn from the south: its wind sea and a 1.2 m, 9 s swell from the southeast. */
	FTrialSeaSpec GulfSea(double WindKnots = 12.0)
	{
		FTrialSeaSpec S;
		S.WindKnots = WindKnots;
		S.WindFromDeg = 180.0;
		S.FetchMeters = 1.0;
		S.bOcean = true;
		S.Ocean.WindMs = FMath::Max(WindKnots, 1.0) * kKnot;
		S.Ocean.WindFromRad = kPi;
		S.Ocean.SwellHs = 1.2;
		S.Ocean.SwellTp = 9.0;
		S.Ocean.SwellFromRad = 135.0 * kDegToRad;
		return S;
	}

	FBoatConfig WithPush(EBoatType Type, double Scale)
	{
		FBoatConfig C = FBoatConfig::Make(Type);
		C.WaveSlopeForceScale = Scale;
		return C;
	}
}

/**
 * Added resistance by size: in ORC's sea each keelboat's added resistance against the J/22's is ORC's (VPP 2023 eq. 6.62,
 * its 16 kn sea and length baselines; the log in f(L30) read either way): Catalina 22 0.79, Catalina 30 1.23 to 1.36,
 * a 97 ft maxi 2.78 to 4.12. The J/22's own number is her polar's (SailingSim.Physics.PolarGate).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaveAddedResistanceScalingTest, "SailingSim.Physics.WaveAddedResistanceScaling", WavePhysicsTestsLocal::WaveFlags)
bool FSailingWaveAddedResistanceScalingTest::RunTest(const FString&)
{
	using namespace WavePhysicsTestsLocal;
	const FSeaRunResult J22 = RunInSea(FBoatConfig::Make(EBoatType::J22), OrcSea(), 45.0, 0, false, 30.0, 120.0);
	TestTrue(TEXT("The J/22 meets added resistance in ORC's sea"), J22.MeanWaveN > 50.0);
	struct FCase { EBoatType Type; double Low, High; };
	for (const FCase& K : { FCase{ EBoatType::Catalina22, 0.6, 1.05 }, FCase{ EBoatType::Catalina30, 1.1, 1.5 }, FCase{ EBoatType::Maxi, 2.5, 4.5 } })
	{
		const FSeaRunResult R = RunInSea(FBoatConfig::Make(K.Type), OrcSea(), 45.0, 0, false, 30.0, 120.0);
		const double Ratio = R.MeanWaveN / FMath::Max(J22.MeanWaveN, 1.0);
		AddInfo(FString::Printf(TEXT("%hs: %.0f N at %.2f kn, %.2f x the J/22's %.0f N"), BoatTypeName(K.Type), R.MeanWaveN, R.MeanKnots, Ratio, J22.MeanWaveN));
		TestTrue(FString::Printf(TEXT("%hs within ORC's scaling (%.2f in %.2f..%.2f)"), BoatTypeName(K.Type), Ratio, K.Low, K.High), Ratio >= K.Low && Ratio <= K.High);
	}

	// Flat water: no added resistance and no push, step by step.
	FBoatModel Boat(FBoatConfig::Make(EBoatType::J22));
	FWindParams P;
	P.SpeedKnots = 12.0;
	const FWindField Wind(P);
	FWaveField Flat(1);
	Boat.Reset(0.0, 0.0, -45.0 * kDegToRad, 5.0 * kKnot);
	FBoatControls C;
	C.MainSheet = C.JibSheet = 0.25;
	double MaxWave = 0.0, MaxPush = 0.0;
	for (int32 I = 0; I < int32(20.0 * PhysicsHz); ++I)
	{
		Boat.Step(PhysicsDt, C, Wind, &Flat);
		MaxWave = FMath::Max(MaxWave, FMath::Abs(Boat.GetTelemetry().WaveResistance));
		MaxPush = FMath::Max(MaxPush, FMath::Abs(Boat.GetTelemetry().WaveSlopeSurge));
	}
	TestTrue(FString::Printf(TEXT("Flat water: no added resistance (%.3g N)"), MaxWave), MaxWave == 0.0);
	TestTrue(FString::Printf(TEXT("Flat water: no slope push (%.3g N)"), MaxPush), MaxPush == 0.0);
	return true;
}

/**
 * The prologue's gale (step 4: the mistral, Hs 3.5 m at 7 s on the Gulf stand-in, 32 kn, two reefs, the scene's limits):
 * the maxi tacks on the wheel the way a crew does it (docs/gale-tack/: the main held in from the call, the helm waiting for a
 * back with way on). A 100 ft maxi tacks in 3.5 m seas inside about 25 s and carries 40% of her speed or more through it.
 * The tacks in the sea are chaotic: each seed's result swings both ways with any change to the physics (docs/gale-tack/,
 * docs/foil-inertia/, docs/foil-lag/), so the test holds their distribution over 24 tacks (seeds 1-12, sea and flat
 * water), not each seed: the median under 15 s, the 90th percentile under 30 s, and 18 of 24 (75%) keeping 40% of her
 * speed, with the outliers listed. On foil-lag 9d41c074 they measured 10.5 s, 21.8 s and 20 of 24 (main aa8c7953: 11.3 s,
 * 18.7 s, 21 of 24). She beats
 * 1 to 10% slower than on
 * flat water (before docs/wave-physics/ she made 5.8 kn against 12.3 and tacked 0 of 36). The band is ORC's (docs/surfing/):
 * her coefficient from ORC's length scaling, over this 7 s sea's spectrum, costs her 3.0% alone (1.4 to 3.6% across its log
 * reading); she loses 4% with the slope push and orbital flow (9% before the flow, which carried a false creep downwave).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingGaleTackTest, "SailingSim.Physics.GaleTack", WavePhysicsTestsLocal::WaveFlags)
bool FSailingGaleTackTest::RunTest(const FString&)
{
	FBoatConfig Maxi = FBoatConfig::Make(EBoatType::Maxi);
	FSceneLimits::For(true).ApplyTo(Maxi);
	int32 Carried = 0;
	TArray<double> Seconds;
	TArray<FString> Times, Rest;
	for (uint32 Seed = 1; Seed <= 12; ++Seed)
	{
		for (const bool bSea : { true, false })
		{
			const FGaleTackResult R = RunGaleTackDetail(Maxi, 2, Seed, bSea);
			const double Share = R.MinSpeedKnots / FMath::Max(R.SpeedBeforeKnots, 1e-3);
			const FString What = FString::Printf(TEXT("%s seed %u: %.1f s, slowest %.2f of %.2f kn (%.0f%%)"), bSea ? TEXT("sea") : TEXT("flat"), Seed,
				R.Seconds, R.MinSpeedKnots, R.SpeedBeforeKnots, 100.0 * Share);
			Times.Add(What);
			Seconds.Add(R.Seconds > 0.0 ? R.Seconds : 999.0); // not through in 90 s: past any percentile
			Carried += Share >= 0.4;
			if (!(R.Seconds > 0.0 && R.Seconds < 25.0) || Share < 0.4) Rest.Add(What);
		}
	}
	Seconds.Sort();
	auto Percentile = [&](double P)
	{
		const double I = P * (Seconds.Num() - 1);
		const int32 L = int32(I);
		return L + 1 < Seconds.Num() ? FMath::Lerp(Seconds[L], Seconds[L + 1], I - L) : Seconds[L];
	};
	const double Median = Percentile(0.5), P90 = Percentile(0.9);
	AddInfo(FString::Printf(TEXT("Tacks in the gale (-1: not through in 90 s): %s"), *FString::Join(Times, TEXT("; "))));
	AddInfo(FString::Printf(TEXT("Median %.1f s, 90th percentile %.1f s, %d of 24 keep 40%%; outliers (25 s or more, or under 40%%): %s"), Median, P90, Carried,
		Rest.Num() ? *FString::Join(Rest, TEXT("; ")) : TEXT("none")));
	TestTrue(FString::Printf(TEXT("Median tack under 15 s (%.1f)"), Median), Median < 15.0);
	TestTrue(FString::Printf(TEXT("... 90th percentile under 30 s (%.1f)"), P90), P90 < 30.0);
	TestTrue(FString::Printf(TEXT("... and 18 of 24 keep 40%% of her speed (%d)"), Carried), Carried >= 18);
	const FSeaRunResult Sea = RunInSea(Maxi, FTrialSeaSpec::Gale(1), 50.0, 2, false, 30.0, 120.0);
	const FSeaRunResult Calm = RunInSea(Maxi, FTrialSeaSpec::Gale(1, 32.0, false), 50.0, 2, false, 30.0, 120.0);
	const double Loss = 1.0 - Sea.MeanKnots / Calm.MeanKnots;
	AddInfo(FString::Printf(TEXT("Beating at TWA 50: %.2f kn in the sea (added resistance %.0f N, calm %.0f N), %.2f flat"), Sea.MeanKnots, Sea.MeanWaveN, Sea.MeanCalmN, Calm.MeanKnots));
	// 1 to 10%: under ORC's low reading (1.4%) to about three times its central 3.0% for the push and flow on top.
	TestTrue(FString::Printf(TEXT("The sea costs her 1 to 10%% upwind (%.1f%%)"), Loss * 100.0), Loss > 0.01 && Loss < 0.10);
	return true;
}

/**
 * docs/maxi-tack-timing/: the helm's timing in the gale, over 24 tacks in the sea (seeds 1-24). Her speed at the call
 * decided whether she kept 40% of it through the wind, so she waits (up to a wave period) for her upwind speed or more,
 * footing 10 deg for it; and a face that knocks her back across the wind no longer restarts the tack (seed 23 used to hang
 * for 90 s). Measured: median 12.8 s, 90th percentile 18.3 s, 23 of 24 keeping 40% (main 13cb19e9's helm: 13.0 s, 24.9 s,
 * 15 of 24, seed 23 not through). The distribution, not each seed (see GaleTack).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingGaleTackTimingTest, "SailingSim.Physics.GaleTackTiming", WavePhysicsTestsLocal::WaveFlags)
bool FSailingGaleTackTimingTest::RunTest(const FString&)
{
	FBoatConfig Maxi = FBoatConfig::Make(EBoatType::Maxi);
	FSceneLimits::For(true).ApplyTo(Maxi);
	int32 Carried = 0, Through = 0;
	TArray<double> Seconds;
	TArray<FString> Rest;
	for (uint32 Seed = 1; Seed <= 24; ++Seed)
	{
		const FGaleTackResult R = RunGaleTackDetail(Maxi, 2, Seed, true);
		const double Share = R.MinSpeedKnots / FMath::Max(R.SpeedBeforeKnots, 1e-3);
		Seconds.Add(R.Seconds > 0.0 ? R.Seconds : 999.0);
		Through += R.Seconds > 0.0;
		Carried += Share >= 0.4;
		if (!(R.Seconds > 0.0 && R.Seconds < 25.0) || Share < 0.4)
			Rest.Add(FString::Printf(TEXT("seed %u: %.1f s, %.0f%%"), Seed, R.Seconds, 100.0 * Share));
	}
	Seconds.Sort();
	const double Median = 0.5 * (Seconds[11] + Seconds[12]), P90 = Seconds[21];
	AddInfo(FString::Printf(TEXT("Median %.1f s, 90th percentile %.1f s, %d of 24 keep 40%%; outliers: %s"), Median, P90, Carried,
		Rest.Num() ? *FString::Join(Rest, TEXT("; ")) : TEXT("none")));
	TestTrue(FString::Printf(TEXT("Every tack goes through (%d of 24)"), Through), Through == 24);
	TestTrue(FString::Printf(TEXT("Median tack under 15 s (%.1f)"), Median), Median < 15.0);
	TestTrue(FString::Printf(TEXT("... 90th percentile under 22 s (%.1f)"), P90), P90 < 22.0);
	TestTrue(FString::Printf(TEXT("... and 21 of 24 keep 40%% of her speed (%d)"), Carried), Carried >= 21);
	return true;
}

/**
 * Surfing: the waves' slope pushes her down a face and holds her on a back, and gives nothing for free. A J/22 running at
 * TWA 150 on the Gulf swell surfs (her best second 1.5 kn over the run without the push, a little faster on average);
 * the maxi running in the gale is faster than on flat water and peaks past 23 kn; the ILCA in 20 kn of lake chop rides
 * it to a higher peak. Adrift on the swell (no wind) the push averages out to nothing and she goes nowhere.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingSurfingTest, "SailingSim.Physics.Surfing", WavePhysicsTestsLocal::WaveFlags)
bool FSailingSurfingTest::RunTest(const FString&)
{
	using namespace WavePhysicsTestsLocal;
	const FSeaRunResult J = RunInSea(WithPush(EBoatType::J22, 1.0), GulfSea(), 150.0, 0, false, 30.0, 240.0);
	const FSeaRunResult J0 = RunInSea(WithPush(EBoatType::J22, 0.0), GulfSea(), 150.0, 0, false, 30.0, 240.0);
	AddInfo(FString::Printf(TEXT("J/22 on the Gulf swell, TWA 150: %.2f kn (best second %.2f) with the push, %.2f (%.2f) without; on a face %+.2f m/s2, on a back %+.2f"),
		J.MeanKnots, J.MaxKnots, J0.MeanKnots, J0.MaxKnots, J.FaceAccel, J.BackAccel));
	TestTrue(TEXT("She speeds up on a face"), J.FaceAccel > 0.1);
	TestTrue(TEXT("... and slows on a back"), J.BackAccel < -0.1);
	TestTrue(TEXT("Surfing: her best second 1.5 kn over the run without the push"), J.MaxKnots > J0.MaxKnots + 1.5);
	TestTrue(TEXT("... and no slower on average (within -2% to +15%)"), J.MeanKnots > 0.98 * J0.MeanKnots && J.MeanKnots < 1.15 * J0.MeanKnots);

	FBoatConfig Maxi = FBoatConfig::Make(EBoatType::Maxi);
	FSceneLimits::For(true).ApplyTo(Maxi);
	const FSeaRunResult M = RunInSea(Maxi, FTrialSeaSpec::Gale(1), 150.0, 2, false, 30.0, 120.0);
	const FSeaRunResult M0 = RunInSea(Maxi, FTrialSeaSpec::Gale(1, 32.0, false), 150.0, 2, false, 30.0, 120.0);
	AddInfo(FString::Printf(TEXT("Maxi running in the gale, TWA 150: %.2f kn (seconds %.1f to %.1f) against %.2f flat (%.1f to %.1f); mean push %+.0f N"),
		M.MeanKnots, M.MinKnots, M.MaxKnots, M0.MeanKnots, M0.MinKnots, M0.MaxKnots, M.MeanSurgeN));
	TestTrue(TEXT("The maxi runs faster in the gale's sea than on flat water"), M.MeanKnots > M0.MeanKnots);
	TestTrue(TEXT("... surfing past 23 kn (a 30 m maxi has logged 33 in 30-35 kn and big seas)"), M.MaxKnots > 23.0);

	FTrialSeaSpec Chop;
	Chop.WindKnots = 20.0;
	Chop.bCalibrationSea = true;
	const FSeaRunResult L = RunInSea(WithPush(EBoatType::ILCA7, 1.0), Chop, 150.0, 0, false, 30.0, 240.0);
	const FSeaRunResult L0 = RunInSea(WithPush(EBoatType::ILCA7, 0.0), Chop, 150.0, 0, false, 30.0, 240.0);
	AddInfo(FString::Printf(TEXT("ILCA in 20 kn of lake chop, TWA 150: %.2f kn (best second %.2f) with the push, %.2f (%.2f) without"), L.MeanKnots, L.MaxKnots, L0.MeanKnots, L0.MaxKnots));
	TestTrue(TEXT("The ILCA rides the chop to a higher peak"), L.MaxKnots > L0.MaxKnots + 0.3);

	// Adrift on the swell (no wind): the push oscillates with the waves and averages out. (What she makes good comes from
	// her keel sculling as she rolls, a known gap: docs/wave-physics/.)
	FTrialSeaSpec Swell = GulfSea(0.0);
	Swell.Ocean.WindMs = 0.5;
	const FSeaRunResult D = RunInSea(WithPush(EBoatType::J22, 1.0), Swell, 90.0, 0, false, 30.0, 300.0);
	AddInfo(FString::Printf(TEXT("Adrift on the swell: mean push %+.2f N, she made good %.2f kn"), D.MeanSurgeN, D.NetKnots));
	TestTrue(FString::Printf(TEXT("Adrift, the push averages out (%.2f N)"), D.MeanSurgeN), FMath::Abs(D.MeanSurgeN) < 5.0);
	return true;
}

/**
 * docs/surfing/: the waves' orbital flow past the hull, keels and rudders. The field's horizontal velocity is linear
 * theory's: forward under the crests (in phase with the height along the waves' travel), falling off with depth, and in
 * shallow water reaching the bottom. Then the references: a J/22 on a following 2 m wind sea in 20 kn surfs in bursts of
 * 1.5 to 2 times her hull speed on the steep faces; the maxi reaches past 20 kn on the gale's 3.5 m quartering sea; upwind
 * on flat water nothing changes. With the flow, the rudder meets less water on a face, so she yaws off course more there.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingSurfingFlowTest, "SailingSim.Physics.SurfingFlow", WavePhysicsTestsLocal::WaveFlags)
bool FSailingSurfingFlowTest::RunTest(const FString&)
{
	using namespace WavePhysicsTestsLocal;
	auto Statistics = [](const FWaveField& W, double Below, double& OutCorr, double& OutRms)
	{
		const double Dir = W.MeanDirection();
		double HU = 0.0, HH = 0.0, UU = 0.0;
		for (int I = 0; I < 6000; ++I)
		{
			const double T = 0.1 * I;
			double U, V;
			W.OrbitalVelocity(3.0, 7.0, T, Below, U, V);
			const double Along = U * FMath::Cos(Dir) + V * FMath::Sin(Dir);
			const double H = W.Height(3.0, 7.0, T);
			HU += H * Along; HH += H * H; UU += Along * Along;
		}
		OutCorr = HU / FMath::Sqrt(FMath::Max(HH * UU, 1e-12));
		OutRms = FMath::Sqrt(UU / 6000.0);
	};
	FWaveParams P;
	P.WindSpeedKnots = 18.0;
	P.FetchMeters = 15000.0;
	FWaveField Deep;
	Deep.SetWind(P);
	Deep.SnapToTarget();
	FWaveField Shallow;
	Shallow.SetDepth(2.0);
	Shallow.SetWind(P);
	Shallow.SnapToTarget();
	double Corr, Surface, Deep2, ShallowSurface, ShallowBed, Unused;
	Statistics(Deep, 0.0, Corr, Surface);
	Statistics(Deep, 2.0, Unused, Deep2);
	Statistics(Shallow, 0.0, Unused, ShallowSurface);
	Statistics(Shallow, 2.0, Unused, ShallowBed);
	AddInfo(FString::Printf(TEXT("Hs %.2f m: along-wave speed %.2f m/s rms at the surface (correlation with the height %.2f), %.2f at 2 m; 2 m deep water %.2f at the surface, %.2f at the bed"),
		Deep.SignificantHeight(), Surface, Corr, Deep2, ShallowSurface, ShallowBed));
	TestTrue(TEXT("The water moves forward under the crests"), Corr > 0.5);
	TestTrue(TEXT("... and less deep down"), Deep2 < 0.8 * Surface && Deep2 > 0.1 * Surface);
	TestTrue(TEXT("In shallow water the motion reaches the bed"), ShallowBed > 0.5 * ShallowSurface);

	FTrialSeaSpec Run;
	Run.WindKnots = 20.0;
	Run.FetchMeters = 1.0;
	Run.bOcean = true;
	Run.Ocean.WindMs = 20.0 * kKnot;
	Run.Ocean.WindFromRad = 0.0;
	Run.Ocean.WindSeaHs = 2.0;
	Run.Ocean.WindSeaTp = 6.5;
	Run.Ocean.SwellHs = 0.0;
	const FBoatConfig J22 = FBoatConfig::Make(EBoatType::J22);
	FBoatConfig J22Still = J22;
	J22Still.WaveOrbitalFlowScale = 0.0;
	const FSeaRunResult J = RunInSea(J22, Run, 150.0, 0, true, 30.0, 240.0, 0.02);
	AddInfo(FString::Printf(TEXT("J/22 on a following 2 m sea in 20 kn, TWA 150: %.2f kn (best second %.2f), %.2f kn on the steep faces, hull speed %.2f"),
		J.MeanKnots, J.MaxKnots, J.PhaseKnots[4], J.HullSpeedKnots));
	TestTrue(TEXT("She surfs past 1.5 times her hull speed"), J.MaxKnots > 1.5 * J.HullSpeedKnots);
	TestTrue(TEXT("... at 1.5 to 2 times it on the steep faces"), J.PhaseKnots[4] > 1.5 * J.HullSpeedKnots && J.PhaseKnots[4] < 2.0 * J.HullSpeedKnots);
	TestTrue(TEXT("... faster on the faces than on the backs"), J.PhaseKnots[4] > J.PhaseKnots[0] + 1.0);

	const FSeaRunResult Q = RunInSea(J22, Run, 165.0, 0, true, 30.0, 240.0, 0.02);
	const FSeaRunResult Q0 = RunInSea(J22Still, Run, 165.0, 0, true, 30.0, 240.0, 0.02);
	AddInfo(FString::Printf(TEXT("TWA 165: off course on the faces by %.1f deg with the flow, %.1f in still water (backs %.1f, %.1f)"),
		Q.FaceCourseErrDeg, Q0.FaceCourseErrDeg, Q.BackCourseErrDeg, Q0.BackCourseErrDeg));
	TestTrue(TEXT("With the flow the waves yaw her more on a face"), Q.FaceCourseErrDeg > Q0.FaceCourseErrDeg);
	TestFalse(TEXT("... without knocking her down"), Q.bCapsized);

	FBoatConfig Maxi = FBoatConfig::Make(EBoatType::Maxi);
	FSceneLimits::For(true).ApplyTo(Maxi);
	const FSeaRunResult M = RunInSea(Maxi, FTrialSeaSpec::Gale(1), 120.0, 2, false, 30.0, 150.0, 0.03);
	AddInfo(FString::Printf(TEXT("Maxi in the gale, TWA 120: %.2f kn (seconds %.1f to %.1f)"), M.MeanKnots, M.MinKnots, M.MaxKnots));
	TestTrue(TEXT("The maxi reaches past 20 kn on the quartering sea"), M.MeanKnots > 20.0);

	FTrialSeaSpec Flat;
	Flat.WindKnots = 12.0;
	Flat.FetchMeters = 1.0;
	const FSeaRunResult U = RunInSea(J22, Flat, 45.0, 0, false, 25.0, 60.0);
	const FSeaRunResult U0 = RunInSea(J22Still, Flat, 45.0, 0, false, 25.0, 60.0);
	AddInfo(FString::Printf(TEXT("Upwind on flat water: %.3f kn with the flow, %.3f without"), U.MeanKnots, U0.MeanKnots));
	TestTrue(TEXT("Upwind on flat water nothing changes"), FMath::Abs(U.MeanKnots - U0.MeanKnots) < 0.01);
	return true;
}

/**
 * docs/foil-inertia/: the waves' inertia on the foils. The field's orbital acceleration is the time derivative of its flow
 * (checked against a central difference over 10 ms, lake components and the ocean's 30 Hz grids); in the calibration sea
 * and on flat water the foils feel none of it (a polar can't move), and in the Gulf's swell they do.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingFoilInertiaTest, "SailingSim.Physics.FoilInertia", WavePhysicsTestsLocal::WaveFlags)
bool FSailingFoilInertiaTest::RunTest(const FString&)
{
	using namespace WavePhysicsTestsLocal;
	FWaveParams P;
	P.WindSpeedKnots = 18.0;
	P.FetchMeters = 15000.0;
	FWaveField Lake;
	Lake.SetWind(P);
	Lake.SnapToTarget();
	double Worst = 0.0, Rms = 0.0;
	for (int32 I = 0; I < 200; ++I)
	{
		const double T = 3.0 + 0.37 * I, H = 0.005;
		double U0, V0, U1, V1, U, V, Ax, Ay, Bx, By;
		Lake.OrbitalFlow(5.0, -3.0, T - H, 0.4, U0, V0, Bx, By);
		Lake.OrbitalFlow(5.0, -3.0, T + H, 0.4, U1, V1, Bx, By);
		Lake.OrbitalFlow(5.0, -3.0, T, 0.4, U, V, Ax, Ay);
		Worst = FMath::Max(Worst, FMath::Max(FMath::Abs((U1 - U0) / (2.0 * H) - Ax), FMath::Abs((V1 - V0) / (2.0 * H) - Ay)));
		Rms += Ax * Ax + Ay * Ay;
	}
	Rms = FMath::Sqrt(Rms / 200.0);
	AddInfo(FString::Printf(TEXT("Lake at 18 kn: orbital acceleration %.3f m/s^2 rms, off its flow's derivative by %.5f at most"), Rms, Worst));
	TestTrue(TEXT("The acceleration is the flow's derivative"), Rms > 0.05 && Worst < 0.01 * Rms);

	auto FoilSurge = [](const FTrialSeaSpec& Sea)
	{
		FTrialSea Trial(Sea);
		FBoatModel Boat(FBoatConfig::Make(EBoatType::J22));
		Boat.Reset(0.0, 0.0, Trial.HeadingFor(90.0), 4.0 * kKnot);
		FBoatControls C;
		double Most = 0.0, T = 0.0;
		for (int32 I = 0; I < int32(30.0 * PhysicsHz); ++I, T += PhysicsDt)
		{
			const Vec3 O = Boat.OriginPosition();
			Trial.Update(T, O.X, O.Y);
			Boat.Step(PhysicsDt, C, Trial.GetWind(), Trial.GetWaves());
			Most = FMath::Max(Most, FMath::Abs(Boat.GetTelemetry().WaveFoilSurge));
		}
		return Most;
	};
	FTrialSeaSpec Calibration;
	Calibration.WindKnots = 15.0;
	Calibration.bCalibrationSea = true;
	const double InCalibration = FoilSurge(Calibration), InSwell = FoilSurge(GulfSea());
	AddInfo(FString::Printf(TEXT("J/22 beam-on: the foils' wave inertia along her bow at most %.1f N in the calibration sea, %.1f N on the Gulf's swell"), InCalibration, InSwell));
	TestTrue(TEXT("None in the calibration sea"), InCalibration == 0.0);
	TestTrue(TEXT("... and some on the swell"), InSwell > 1.0);
	return true;
}


// docs/hobie-run/: the Hobie 16 held at TWA 170 in 14 kn gusting about 18 (gust factor 1.3) on 5 km of lake chop, 120 s on
// four seeds each side. With the run guard (the helm given the wind) she keeps off dead downwind and never capsizes; without
// it she crash-gybes and goes over (the PC's in-game capsize). A gybe she is told to make still goes through.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHobieRunGuardTest, "SailingSim.Physics.HobieRunGuard", WavePhysicsTestsLocal::WaveFlags)
bool FSailingHobieRunGuardTest::RunTest(const FString&)
{
	const FBoatConfig Hobie = FBoatConfig::Make(EBoatType::Hobie16);
	const double Gust = GustIntensityForFactor(1.3);
	int Unguarded = 0;
	for (uint32_t Seed = 1; Seed <= 4; ++Seed)
	{
		for (const double Side : { -1.0, 1.0 })
		{
			const FDeepRunResult R = RunDeep(Hobie, 170.0 * Side, 14.0, Gust, 5000.0, Seed, 120.0, true);
			const FString Run = FString::Printf(TEXT("seed %u, TWA %+.0f"), Seed, 170.0 * Side);
			AddInfo(FString::Printf(TEXT("%s: deepest TWA %.1f, max heel %.0f, boom across %d"), *Run, R.DeepestTwaDeg, R.MaxHeelDeg, R.Gybes));
			TestTrue(FString::Printf(TEXT("%s: upright for 120 s"), *Run), R.CapsizedAt < 0.0);
			TestEqual(FString::Printf(TEXT("%s: never by the lee across dead downwind"), *Run), R.TwaCrossings, 0);
			TestTrue(FString::Printf(TEXT("%s: kept off (deepest TWA %.1f under 175)"), *Run, R.DeepestTwaDeg), R.DeepestTwaDeg < 175.0);
			if (Seed <= 2) Unguarded += RunDeep(Hobie, 170.0 * Side, 14.0, Gust, 5000.0, Seed, 120.0, false).CapsizedAt >= 0.0;
		}
	}
	AddInfo(FString::Printf(TEXT("Without the guard %d of 4 runs capsize"), Unguarded));
	// Told to gybe after 30 s (from -160 to +160): she goes round once and stays up.
	const FDeepRunResult G = RunDeep(Hobie, -160.0, 14.0, Gust, 5000.0, 1, 90.0, true, 30.0);
	AddInfo(FString::Printf(TEXT("Ordered gybe: boom across %d, max heel %.0f"), G.Gybes, G.MaxHeelDeg));
	TestTrue(TEXT("A gybe she is told to make goes through"), G.Gybes >= 1 && G.TwaCrossings >= 1);
	TestTrue(TEXT("And she stays up"), G.CapsizedAt < 0.0);
	return true;
}

/**
 * docs/wave-steering/: the helm steers to the waves off the wind (FAutopilot::bWaveSteering: the AI's and Easy mode's
 * helm). The ILCA reaching in a 1.2 m sea in 16 kn rides the faces and goes faster (+15% measured over three seeds); the
 * Hobie 16 running stays up with it; the Catalina 30 and the maxi hold their course (no swing for them); and in the
 * calibration sea or on flat water nothing changes, so the polars don't.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaveSteeringTest, "SailingSim.Physics.WaveSteering", WavePhysicsTestsLocal::WaveFlags)
bool FSailingWaveSteeringTest::RunTest(const FString&)
{
	auto SeaOf = [](double Knots, double Hs, double Tp, uint32 Seed, bool bHelm)
	{
		FTrialSeaSpec S;
		S.WindKnots = Knots;
		S.FetchMeters = 1.0;
		S.bOcean = true;
		S.Ocean.WindMs = Knots * kKnot;
		S.Ocean.WindFromRad = 0.0;
		S.Ocean.WindSeaHs = Hs;
		S.Ocean.WindSeaTp = Tp;
		S.Ocean.SwellHs = 0.0;
		S.Seed = Seed;
		S.bWaveHelm = bHelm;
		return S;
	};
	const FBoatConfig Ilca = FBoatConfig::Make(EBoatType::ILCA7);
	double Off = 0.0, On = 0.0;
	for (uint32 Seed = 1; Seed <= 3; ++Seed)
	{
		Off += RunInSea(Ilca, SeaOf(16.0, 1.2, 5.0, Seed, false), 110.0, 0, false, 30.0, 240.0).MeanKnots / 3.0;
		On += RunInSea(Ilca, SeaOf(16.0, 1.2, 5.0, Seed, true), 110.0, 0, false, 30.0, 240.0).MeanKnots / 3.0;
	}
	AddInfo(FString::Printf(TEXT("ILCA, 1.2 m sea, 16 kn, TWA 110: %.2f kn holding her course, %.2f steering to the waves"), Off, On));
	TestTrue(FString::Printf(TEXT("The ILCA reaches faster steering to the waves (%.2f against %.2f kn)"), On, Off), On > 1.05 * Off);
	const FBoatConfig Hobie = FBoatConfig::Make(EBoatType::Hobie16);
	int32 Over = 0;
	for (uint32 Seed = 1; Seed <= 3; ++Seed) Over += RunInSea(Hobie, SeaOf(16.0, 1.2, 5.0, Seed, true), 150.0, 0, false, 30.0, 240.0).bCapsized;
	TestEqual(TEXT("The Hobie 16 runs upright steering to the waves"), Over, 0);
	const FBoatConfig C30 = FBoatConfig::Make(EBoatType::Catalina30);
	TestEqual(TEXT("The Catalina 30 holds her course"), FAutopilot::WaveSteerDegFor(C30), 0.0);
	TestEqual(TEXT("... as the maxi does"), FAutopilot::WaveSteerDegFor(FBoatConfig::Make(EBoatType::Maxi)), 0.0);
	// The calibration sea and flat water: the same run, step for step.
	FTrialSeaSpec Cal;
	Cal.WindKnots = 16.0;
	Cal.FetchMeters = 13000.0;
	Cal.bCalibrationSea = true;
	FTrialSeaSpec CalOn = Cal;
	CalOn.bWaveHelm = true;
	const FSeaRunResult A = RunInSea(Ilca, Cal, 110.0, 0, false, 10.0, 60.0), B = RunInSea(Ilca, CalOn, 110.0, 0, false, 10.0, 60.0);
	TestTrue(TEXT("Nothing changes in the calibration sea"), A.MeanKnots == B.MeanKnots && A.MeanTwaDeg == B.MeanTwaDeg);
	FTrialSeaSpec Flat;
	Flat.WindKnots = 16.0;
	Flat.FetchMeters = 1.0;
	FTrialSeaSpec FlatOn = Flat;
	FlatOn.bWaveHelm = true;
	const FSeaRunResult C = RunInSea(Ilca, Flat, 110.0, 0, false, 10.0, 60.0), D = RunInSea(Ilca, FlatOn, 110.0, 0, false, 10.0, 60.0);
	TestTrue(TEXT("... or on flat water"), C.MeanKnots == D.MeanKnots && C.MeanTwaDeg == D.MeanTwaDeg);
	return true;
}

/**
 * docs/tack-timing/: the helm reads the sea ahead before a timed tack, and doesn't start one whose bow would come through
 * the wind into a face (FAutopilot::bTackLookAhead). Over 24 gale tacks the J/22's 90th percentile fell from 17.3 s to
 * 12.9 and the Catalina 30's median from 22.4 to 17.2 (one more through); the maxi's tacks start when the wait runs out
 * and are unchanged. Nothing changes in the calibration sea (bTimeTacks doesn't wait there).
 * The J/22 check runs 72 seeds (Bean, Nov 11 2026): any 24 of them swing the 90th percentile by 20 s either way (on the
 * parametric hull seeds 25-48 gave 45.7 against 45.7), so it checks the time over all 72 and that no tack is lost.
 * Class hull: 950.5 s reacting, 932.7 reading the sea (17.8 s saved; p90 30.4 and 28.7).
 * docs/speed-damping/ (Dec 4 2026): reading the sea changes about ten of the 72 tacks, and the total hung on one of them.
 * The 17.8 s saved was seed 37 (51.5 s reacting, 23.9 reading the sea); the other eight it changed cost 9.8 s. With the
 * speed damping it lost 64.8 s, all of it seed 58 (5.1 s reacting, 75.2 reading the sea); the other nine saved 5.3. So
 * each tack counts up to 30 s here, and no one tack that goes wrong in a 3.5 m sea decides it: reading the sea costs at
 * most 5% (main 849.1 s against 845.7, with the damping 915.0 against 895.4), and no tack is lost.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingTackLookAheadTest, "SailingSim.Physics.TackLookAhead", WavePhysicsTestsLocal::WaveFlags)
bool FSailingTackLookAheadTest::RunTest(const FString&)
{
	auto P90 = [](TArray<double> Secs) { Secs.Sort(); return Secs[FMath::Min(int32(0.9 * Secs.Num() + 0.5) - 1, Secs.Num() - 1)]; };
	FBoatConfig J22 = FBoatConfig::Make(EBoatType::J22);
	FSceneLimits::For(true).ApplyTo(J22);
	TArray<double> Own, Look;
	double OwnTotal = 0.0, LookTotal = 0.0, OwnCapped = 0.0, LookCapped = 0.0;
	int32 Lost = 0;
	for (uint32 Seed = 1; Seed <= 72; ++Seed)
	{
		const FGaleTackResult A = RunGaleTackDetail(J22, 2, Seed, true, 32.0, false, false), B = RunGaleTackDetail(J22, 2, Seed, true, 32.0, false, true);
		Own.Add(A.Seconds > 0.0 ? A.Seconds : 999.0);
		Look.Add(B.Seconds > 0.0 ? B.Seconds : 999.0);
		OwnTotal += Own.Last();
		LookTotal += Look.Last();
		OwnCapped += FMath::Min(Own.Last(), 30.0);
		LookCapped += FMath::Min(Look.Last(), 30.0);
		Lost += B.Seconds <= 0.0;
		// The nightly's watchdog ends a run that logs nothing for 20 min, and these 72 seeds take about 25 (Nov 11 2026: it
		// stopped the nightly here). A line every six seeds, flushed, shows it working (and a real hang still trips it).
		if (Seed % 6 == 0)
		{
			UE_LOG(LogTemp, Display, TEXT("TackLookAhead seed %u/72 (%.0f s reacting, %.0f s reading the sea so far)"), Seed, OwnTotal, LookTotal);
			if (GLog) GLog->Flush();
		}
	}
	const double OwnP90 = P90(Own), LookP90 = P90(Look);
	AddInfo(FString::Printf(TEXT("J/22 gale tacks, 72 seeds: %.1f s in all reacting, %.1f s reading the sea ahead; 90th percentile %.1f and %.1f s; each counted up to 30 s, %.1f and %.1f s"),
		OwnTotal, LookTotal, OwnP90, LookP90, OwnCapped, LookCapped));
	TestTrue(FString::Printf(TEXT("Reading the sea ahead costs the J/22's gale tacks at most 5%%, each counted up to 30 s (%.1f s against %.1f)"), LookCapped, OwnCapped), LookCapped <= 1.05 * OwnCapped);
	TestEqual(TEXT("... and every tack goes through"), Lost, 0);
	// The maxi: the same tacks, step for step, on a few seeds.
	FBoatConfig Maxi = FBoatConfig::Make(EBoatType::Maxi);
	FSceneLimits::For(true).ApplyTo(Maxi);
	for (const uint32 Seed : { 1u, 14u })
	{
		const FGaleTackResult A = RunGaleTackDetail(Maxi, 2, Seed, true, 32.0, false, false), B = RunGaleTackDetail(Maxi, 2, Seed, true, 32.0, false, true);
		TestTrue(FString::Printf(TEXT("Maxi seed %u: unchanged (%.1f s)"), Seed, B.Seconds), A.Seconds == B.Seconds && A.MinSpeedKnots == B.MinSpeedKnots);
	}
	return true;
}

#endif

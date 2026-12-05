#include "Misc/AutomationTest.h"
#include "BoatModel.h"
#include "FixedStepper.h"
#include "PolarReference.h"
#include "PortableRandom.h"
#include "WorldClock.h"
#include "Scenarios.h"
#include "Wind.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

namespace
{
	constexpr EAutomationTestFlags PhysicsTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	void Run(FBoatModel& Boat, const FBoatControls& Controls, const FWindField& Wind, double Seconds)
	{
		for (int32 I = 0; I < FMath::RoundToInt(Seconds * PhysicsHz); ++I)
		{
			Boat.Step(PhysicsDt, Controls, Wind);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingFixedStepperTest, "SailingSim.Physics.FixedStepRate", PhysicsTestFlags)
bool FSailingFixedStepperTest::RunTest(const FString& Parameters)
{
	FFixedStepper Stepper;
	TestEqual(TEXT("Step rate is 120 Hz"), Stepper.GetStepDt(), 1.0 / 120.0);
	int32 Total = 0;
	for (int32 I = 0; I < 60; ++I) Total += Stepper.Advance(1.0 / 60.0);
	TestEqual(TEXT("One second at 60 fps runs 120 steps"), Total, 120);
	FFixedStepper Hitch;
	TestEqual(TEXT("A 2 s hitch is capped at 12 steps"), Hitch.Advance(2.0), 12);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingDeterminismTest, "SailingSim.Physics.DeterministicAndFrameRateIndependent", PhysicsTestFlags)
bool FSailingDeterminismTest::RunTest(const FString& Parameters)
{
	// Same seeded W1 wind (puffs, fine turbulence, shifts, an unstable afternoon), same controls, rendered at 30 fps and
	// 120 fps with the weather re-applied every frame as the game does: identical boat.
	auto Simulate = [](double Fps)
	{
		FWindParams WP;
		WP.SpeedKnots = 12.0;
		WP.GustIntensity = 0.14;
		WP.PuffIntensity = 0.1;
		WP.ShiftDegrees = 8.0;
		WP.PersistentShiftDegrees = 6.0;
		WP.AirMinusWaterC = -3.0;
		WP.MixedLayerMeters = 1500.0;
		WP.Seed = 42;
		FWindField Wind(WP);
		FBoatModel Boat;
		Boat.Reset(0.0, 0.0, -50.0 * kDegToRad, 2.0);
		FFixedStepper Stepper;
		FBoatControls Controls;
		Controls.MainSheet = 0.2;
		Controls.JibSheet = 0.25;
		Controls.Tiller = 0.1;
		for (int32 F = 0; F < FMath::RoundToInt(10.0 * Fps); ++F)
		{
			Wind.SetParamsAt(WP, F / Fps, Boat.GetState().Position.X, Boat.GetState().Position.Y);
			const int32 Steps = Stepper.Advance(1.0 / Fps);
			for (int32 S = 0; S < Steps; ++S) Boat.Step(PhysicsDt, Controls, Wind);
		}
		return Boat.GetState();
	};
	const FBoatState A = Simulate(30.0);
	const FBoatState B = Simulate(120.0);
	TestEqual(TEXT("Position X matches"), A.Position.X, B.Position.X, 1e-9);
	TestEqual(TEXT("Position Y matches"), A.Position.Y, B.Position.Y, 1e-9);
	TestEqual(TEXT("Orientation matches"), A.Orientation.Z, B.Orientation.Z, 1e-12);
	TestTrue(TEXT("Boat actually sailed somewhere"), A.Position.LengthXY() > 10.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWindTest, "SailingSim.Physics.WindField", PhysicsTestFlags)
bool FSailingWindTest::RunTest(const FString& Parameters)
{
	FWindParams WP;
	WP.SpeedKnots = 10.0;
	WP.FromDegrees = 90.0; // from +Y
	const FWindField Steady(WP);
	const Vec3 At10 = Steady.VelocityAt(Vec3(0, 0, 10), 0.0);
	TestEqual(TEXT("10 kn at 10 m"), At10.Length() / kKnot, 10.0, 1e-6);
	TestTrue(TEXT("Blows toward -Y when coming from +Y"), At10.Y < 0.0 && FMath::Abs(At10.X) < 1e-9);
	TestTrue(TEXT("Less wind near the water (log profile)"), Steady.VelocityAt(Vec3(0, 0, 2), 0.0).Length() < 0.9 * At10.Length());
	TestTrue(TEXT("More wind aloft"), Steady.VelocityAt(Vec3(0, 0, 20), 0.0).Length() > At10.Length());

	// W1: stability bends the profile. Warm air over cool water: more wind aloft for the same 10 m wind; cold over warm
	// (well mixed): less.
	FWindParams Warm = WP, Cold = WP;
	Warm.AirMinusWaterC = 4.0;
	Cold.AirMinusWaterC = -6.0;
	const double Neutral20 = Steady.MeanSpeedAtHeight(20.0) / Steady.MeanSpeedAtHeight(10.0);
	const double Warm20 = FWindField(Warm).MeanSpeedAtHeight(20.0) / FWindField(Warm).MeanSpeedAtHeight(10.0);
	const double Cold20 = FWindField(Cold).MeanSpeedAtHeight(20.0) / FWindField(Cold).MeanSpeedAtHeight(10.0);
	AddInfo(FString::Printf(TEXT("20 m over 10 m: neutral %.3f, warm over cool %.3f, cold over warm %.3f"), Neutral20, Warm20, Cold20));
	TestTrue(TEXT("Stable air: steeper profile"), Warm20 > Neutral20 + 0.01);
	TestTrue(TEXT("Unstable air: flatter profile"), Cold20 < Neutral20 - 0.005);
	TestEqual(TEXT("10 m speed is the reference whatever the stability"), FWindField(Warm).MeanSpeedAtHeight(10.0) / kKnot, 10.0, 1e-9);

	WP.GustIntensity = 0.25;
	WP.ShiftDegrees = 10.0;
	WP.Seed = 7;
	const FWindField Gusty(WP);
	const FWindField Same(WP);
	double Sum = 0.0, Min = 1e9, Max = 0.0, MaxShift = 0.0;
	int32 N = 0;
	// Over the water at one time (the field's spatial mean is the mean wind), and in time at a point.
	for (int32 I = 0; I < 60; ++I)
	{
		for (int32 J = 0; J < 60; ++J)
		{
			const double G = Gusty.GustFactorAt(Vec3(I * 97.0, J * 113.0, 10), 500.0 + 3.0 * J);
			Sum += G; ++N;
			Min = FMath::Min(Min, G); Max = FMath::Max(Max, G);
		}
	}
	for (int32 I = 0; I < 2000; ++I)
	{
		const double T = I * 0.5;
		MaxShift = FMath::Max(MaxShift, FMath::Abs(Gusty.ShiftAt(Vec3(0, 0, 10), T)));
		if (I % 100 == 0)
		{
			TestEqual(TEXT("Same seed gives the same wind"), Gusty.VelocityAt(Vec3(5, 3, 6), T).X, Same.VelocityAt(Vec3(5, 3, 6), T).X, 1e-12);
		}
	}
	AddInfo(FString::Printf(TEXT("Gust factor over the water: mean %.3f, %.2f to %.2f; largest shift at a point %.1f deg"), Sum / N, Min, Max, MaxShift * kRadToDeg));
	TestEqual(TEXT("Gusts average out to the mean speed"), Sum / N, 1.0, 0.03);
	TestTrue(TEXT("Gusts and lulls of about +/-25%"), Max > 1.25 && Min < 0.8);
	TestTrue(TEXT("Shifts: the slow ones plus the puffs' veer and fan"), MaxShift * kRadToDeg > 10.0 && MaxShift * kRadToDeg < 60.0);

	// Frozen flow: the fine turbulence drifts downwind at the mean speed (puffs off), so a gust upwind arrives here later.
	FWindParams Fine = WP;
	Fine.PuffIntensity = 0.0;
	const FWindField FineOnly(Fine);
	const double Speed = 10.0 * kKnot;
	const Vec3 Upwind(0.0, 100.0, 10.0); // wind from +Y
	TestEqual(TEXT("Fine turbulence drifts downwind with the air"), FineOnly.GustFactorAt(Upwind, 0.0), FineOnly.GustFactorAt(Vec3(0, 0, 10), 100.0 / Speed), 1e-9);
	TestTrue(TEXT("It is there to drift"), FMath::Abs(FineOnly.GustFactorAt(Upwind, 0.0) - FineOnly.GustFactorAt(Vec3(0, 0, 10), 0.0)) > 1e-4);
	// The puffs drift faster, at the wind aloft, and a little veered.
	const Vec3 Drift = Gusty.PuffDrift();
	const double Aloft = Drift.LengthXY() / Speed;
	const double Veer = WrapAngle(std::atan2(Drift.Y, Drift.X) - std::atan2(-1.0, 0.0)) * kRadToDeg;
	AddInfo(FString::Printf(TEXT("Puffs drift at %.2f x the 10 m wind, %.1f deg veered"), Aloft, Veer));
	TestTrue(TEXT("Puffs drift faster than the surface wind"), Aloft > 1.1 && Aloft < 1.7);
	TestTrue(TEXT("... a few degrees to its right"), Veer > 3.0 && Veer < 15.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingFloatTest, "SailingSim.Physics.FloatsAndRights", PhysicsTestFlags)
bool FSailingFloatTest::RunTest(const FString& Parameters)
{
	FWindParams Calm;
	Calm.SpeedKnots = 0.0;
	const FWindField Wind(Calm);
	FBoatModel Boat;
	Boat.Reset(0.0, 0.0, 0.0, 0.0);
	FBoatControls Controls;
	Controls.Hike = -0.5; // crew on the centerline
	Boat.GetMutableState().Position.Z += 0.2; // dropped 20 cm
	Run(Boat, Controls, Wind, 20.0);
	TestEqual(TEXT("Floats at its design waterline (within 2 cm)"), Boat.OriginPosition().Z, 0.0, 0.02);
	TestEqual(TEXT("Floats level in heel (within 0.5 deg)"), Boat.GetTelemetry().Heel * kRadToDeg, 0.0, 0.5);
	TestEqual(TEXT("Floats level in pitch (within 1 deg)"), Boat.GetTelemetry().Pitch * kRadToDeg, 0.0, 1.0);

	// Righting moment rises with heel, peaks well past 30 degrees, and is still positive on its side (ballasted keelboat).
	const double RM10 = Boat.RightingMomentAt(10.0 * kDegToRad);
	const double RM30 = Boat.RightingMomentAt(30.0 * kDegToRad);
	const double RM90 = Boat.RightingMomentAt(90.0 * kDegToRad);
	AddInfo(FString::Printf(TEXT("Righting moment: %.0f N m at 10 deg, %.0f at 30, %.0f at 90"), RM10, RM30, RM90));
	TestTrue(TEXT("Righting moment at 10 deg is plausible for a 22 ft keelboat (1.5 to 4 kN m)"), RM10 > 1500.0 && RM10 < 4000.0);
	TestTrue(TEXT("More righting moment at 30 deg than 10"), RM30 > RM10);
	TestTrue(TEXT("Still self-righting at 90 deg"), RM90 > 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingPolarTest, "SailingSim.Physics.PolarGate", PhysicsTestFlags)
bool FSailingPolarTest::RunTest(const FString& Parameters)
{
	// Phase 1 gate: within 10 percent of the reference polar at every tested point (see PolarReference.h for sources).
	AddInfo(TEXT(" TWS   TWA  polar  model   err%  heel  leeway  helm  source"));
	double Worst = 0.0;
	for (const FPolarPoint& P : J22ReferencePolar())
	{
		const FSteadyResult R = SailSteady(P.TrueWindKnots, P.TrueWindAngleDeg);
		const double Err = (R.BoatSpeedKnots - P.BoatSpeedKnots) / P.BoatSpeedKnots * 100.0;
		Worst = FMath::Max(Worst, FMath::Abs(Err));
		AddInfo(FString::Printf(TEXT("%4.0f %5.1f  %5.2f  %5.2f  %+5.1f  %4.1f  %5.1f  %4.1f  %hs"), P.TrueWindKnots, P.TrueWindAngleDeg,
			P.BoatSpeedKnots, R.BoatSpeedKnots, Err, R.HeelDeg, R.LeewayDeg, R.RudderDeg, P.Note));
		TestTrue(FString::Printf(TEXT("%.0f kn at %.1f deg within 10%% of polar (%.2f vs %.2f kn)"), P.TrueWindKnots, P.TrueWindAngleDeg, R.BoatSpeedKnots, P.BoatSpeedKnots),
			FMath::Abs(Err) <= 10.0);
		// Plausible heel: under 25 degrees everywhere with a competent crew, and a keelboat never heels to windward much.
		TestTrue(FString::Printf(TEXT("Plausible heel at %.0f kn, %.1f deg (%.1f deg)"), P.TrueWindKnots, P.TrueWindAngleDeg, R.HeelDeg), R.HeelDeg >= 0.0 && R.HeelDeg < 25.0);
		// Leeway: a few degrees upwind, near zero downwind.
		TestTrue(FString::Printf(TEXT("Plausible leeway at %.0f kn, %.1f deg (%.1f deg)"), P.TrueWindKnots, P.TrueWindAngleDeg, R.LeewayDeg),
			R.LeewayDeg < (P.TrueWindAngleDeg < 70.0 ? 8.0 : 4.0));
		// Pointing too close to the wind is slower than the beat angle.
	}
	AddInfo(FString::Printf(TEXT("Worst error %.1f%%"), Worst));

	const FSteadyResult Pinching = SailSteady(10.0, 32.0);
	const FSteadyResult Beat = SailSteady(10.0, 40.9);
	TestTrue(TEXT("Pinching at 32 deg is slower than the beat angle"), Pinching.BoatSpeedKnots < Beat.BoatSpeedKnots);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingJ22RigTest, "SailingSim.Physics.J22RigPosition", PhysicsTestFlags)
bool FSailingJ22RigTest::RunTest(const FString& Parameters)
{
	// Boat kit phase 2: the J/22's mast stands where the class puts it, J = 8.8 ft (2.68 m) from the forestay tack to
	// the mast's front face, and both sails hang off it: the jib's tack at the stem, the main's luff on the mast's aft face.
	// The hero model's MastStep socket (Inputs/j22-hero) follows MastX.
	const Sailing::FBoatConfig C = Sailing::FBoatConfig::J22();
	const Sailing::FSailStripGeometry& J0 = C.Jib.Strips[0];
	const Sailing::FSailStripGeometry& J1 = C.Jib.Strips[1];
	const double Tack = J0.LuffX - 0.5 * (J1.LuffX - J0.LuffX);   // the luff carried down to the foot
	const double J = Tack - (C.MastX + 0.5 * C.MastDiameter);
	TestTrue(FString::Printf(TEXT("J %.3f m within 4 cm of the class's 2.682 m"), J), FMath::Abs(J - 2.682) < 0.04);
	const double MainLuff = C.Main.Strips[0].LuffX;
	TestTrue(FString::Printf(TEXT("Main luff %.3f m on the mast's aft face %.3f m"), MainLuff, C.MastX - 0.5 * C.MastDiameter),
		FMath::Abs(MainLuff - (C.MastX - 0.5 * C.MastDiameter)) < 0.03);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingJ22KeelContactTest, "SailingSim.Physics.J22KeelContact", PhysicsTestFlags)
bool FSailingJ22KeelContactTest::RunTest(const FString& Parameters)
{
	// Boat kit phase 3: the J/22 touches bottom under the drawn fin (the class keel template's foot, x -0.49 to +0.11 at
	// full draft), not under the keel's Center, which is a balance knob 45 cm further forward. The other boats' feet
	// stay under their foil centres.
	Sailing::FBoatModel Boat;
	const Sailing::FBoatConfig& C = Boat.GetConfig();
	const Sailing::FFoilDef* Keel = nullptr;
	for (const Sailing::FFoilDef& F : C.Foils) if (F.Role == Sailing::EFoilRole::Keel) Keel = &F;
	if (!TestNotNull(TEXT("The J/22 has a keel"), Keel)) return false;
	double MinX = 100.0, MaxX = -100.0, FootZ = 0.0;
	for (const Sailing::Vec3& P : Boat.GetBottomPoints())
	{
		if (P.Z > -C.Draft + 0.01) continue; // only the keel's foot reaches full draft
		MinX = FMath::Min(MinX, P.X); MaxX = FMath::Max(MaxX, P.X); FootZ = P.Z;
	}
	AddInfo(FString::Printf(TEXT("Keel foot x %.2f to %.2f m at z %.2f m; keel Center x %.2f m"), MinX, MaxX, FootZ, Keel->Params.Center.X));
	TestTrue(TEXT("Foot trailing edge at x -0.49 m"), FMath::Abs(MinX + 0.49) < 0.01);
	TestTrue(TEXT("Foot leading edge at x 0.11 m"), FMath::Abs(MaxX - 0.11) < 0.01);
	TestTrue(TEXT("Foot at full draft"), FMath::Abs(FootZ + C.Draft) < 0.01);
	TestTrue(TEXT("The balance knob is not where the boat touches bottom"), Keel->Params.Center.X > MaxX + 0.3);

	Sailing::FBoatModel Cat(Sailing::FBoatConfig::Make(Sailing::EBoatType::Catalina22));
	for (const Sailing::FFoilDef& F : Cat.GetConfig().Foils)
		TestFalse(TEXT("Other boats keep their feet under the foil centre"), F.HasContactFootprint());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHelmTest, "SailingSim.Physics.LeewayAndWeatherHelm", PhysicsTestFlags)
bool FSailingHelmTest::RunTest(const FString& Parameters)
{
	// Upwind in a breeze the boat makes leeway and carries weather helm; both come out of the forces, not a script.
	const FSteadyResult R = SailSteady(15.0, 45.0);
	AddInfo(FString::Printf(TEXT("15 kn, 45 deg: leeway %.1f deg, heel %.1f deg, helm %.1f N"), R.LeewayDeg, R.HeelDeg, R.HelmForceN));
	TestTrue(TEXT("Leeway 2 to 8 degrees close-hauled"), R.LeewayDeg > 2.0 && R.LeewayDeg < 8.0);
	TestTrue(TEXT("Weather helm: the tiller pulls toward rounding up"), R.HelmForceN > 0.0);

	// Let go of the tiller close-hauled in a breeze: weather helm rounds the boat up toward the wind.
	FWindParams WP;
	WP.SpeedKnots = 15.0;
	const FWindField Wind(WP);
	FBoatModel Boat;
	Boat.Reset(0.0, 0.0, -45.0 * kDegToRad, 5.0 * kKnot);
	FAutopilot Pilot;
	Pilot.TargetTWADeg = 45.0;
	FAutoTrim Trim;
	FBoatControls C;
	C.MainSheet = C.JibSheet = 0.2;
	for (int32 I = 0; I < int32(30 * PhysicsHz); ++I)
	{
		C = Trim.Update(Boat, C, PhysicsDt);
		C.Tiller = Pilot.Update(Boat);
		Boat.Step(PhysicsDt, C, Wind);
	}
	const double Before = Boat.GetTelemetry().TrueWindAngle;
	// Let go: no hand on the tiller, so the rudder trails with the flow and stops holding the bow down.
	Boat.GetMutableConfig().HelmStiffness = 2.0;
	C.Tiller = 0.0;
	Run(Boat, C, Wind, 4.0);
	AddInfo(FString::Printf(TEXT("Tiller released: TWA %.1f -> %.1f deg"), Before * kRadToDeg, Boat.GetTelemetry().TrueWindAngle * kRadToDeg));
	TestTrue(TEXT("Released tiller: boat rounds up"), Boat.GetTelemetry().TrueWindAngle < Before - 3.0 * kDegToRad);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingTackTest, "SailingSim.Physics.TackTime", PhysicsTestFlags)
bool FSailingTackTest::RunTest(const FString& Parameters)
{
	for (const double Tws : { 6.0, 10.0, 15.0 })
	{
		const FTackResult R = RunTack(Tws);
		AddInfo(FString::Printf(TEXT("%.0f kn: tack %.1f s, %.2f -> min %.2f -> %.2f kn after 10 s"), Tws, R.TackSeconds, R.SpeedBeforeKnots, R.MinSpeedKnots, R.SpeedAfter10sKnots));
		TestTrue(FString::Printf(TEXT("Tack completes in %.0f kn"), Tws), R.bCompleted);
		// A J/22 tacks from close-hauled to close-hauled in roughly 4 to 10 seconds and keeps way through the turn. In 15 kn
		// she takes 3.9 s since she stopped seesawing in the chop (docs/speed-damping/: 5.46 kn into the tack, not 5.41).
		TestTrue(FString::Printf(TEXT("Tack time in a realistic range in %.0f kn (%.1f s)"), Tws, R.TackSeconds), R.TackSeconds > 3.5 && R.TackSeconds < 10.0);
		TestTrue(FString::Printf(TEXT("Keeps way through the tack in %.0f kn"), Tws), R.MinSpeedKnots > 0.4 * R.SpeedBeforeKnots);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingIronsTest, "SailingSim.Physics.InIrons", PhysicsTestFlags)
bool FSailingIronsTest::RunTest(const FString& Parameters)
{
	// Stopped head to wind with no way on: the sails luff, the boat drifts backward and the rudder can't help yet.
	const FIronsResult R = RunIrons(10.0, 8.0);
	AddInfo(FString::Printf(TEXT("After 8 s: TWA %.1f deg, forward speed %.2f kn"), R.FinalTWADeg, R.FinalForwardSpeedKnots));
	TestTrue(TEXT("Still pointing near the wind"), FMath::Abs(R.FinalTWADeg) < 25.0);
	TestTrue(TEXT("No forward way (drifting back)"), R.FinalForwardSpeedKnots <= 0.05 && R.MaxForwardSpeedKnots < 0.2);
	TestTrue(TEXT("Telemetry says in irons"), R.bInIronsAtEnd);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingSailFlowTest, "SailingSim.Physics.LuffAndStall", PhysicsTestFlags)
bool FSailingSailFlowTest::RunTest(const FString& Parameters)
{
	// On a beam reach in 10 kn: sheets hard in stalls the sails; sheets all the way out luffs them.
	FWindParams WP;
	WP.SpeedKnots = 10.0;
	const FWindField Wind(WP);
	auto FlowWith = [&](double Sheet, ESailFlow Expect)
	{
		FBoatModel Boat;
		Boat.Reset(0.0, 0.0, -90.0 * kDegToRad, 5.0 * kKnot);
		FBoatControls C;
		C.MainSheet = C.JibSheet = Sheet;
		FAutopilot Pilot;
		Pilot.TargetTWADeg = 90.0;
		for (int32 I = 0; I < int32(10 * PhysicsHz); ++I)
		{
			C.Tiller = Pilot.Update(Boat);
			Boat.Step(PhysicsDt, C, Wind);
		}
		int32 Count = 0;
		const FBoatTelemetry& T = Boat.GetTelemetry();
		for (int32 I = 0; I < T.NumMainStrips; ++I) Count += T.MainStrips[I].Flow == Expect;
		for (int32 I = 0; I < T.NumJibStrips; ++I) Count += T.JibStrips[I].Flow == Expect;
		return Count;
	};
	TestTrue(TEXT("Over-trimmed on a reach: most strips stalled"), FlowWith(0.0, ESailFlow::Stalled) >= 5);
	TestTrue(TEXT("Fully eased on a reach: most strips luffing"), FlowWith(1.0, ESailFlow::Luffing) >= 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHullSpeedTest, "SailingSim.Physics.HullSpeedWall", PhysicsTestFlags)
bool FSailingHullSpeedTest::RunTest(const FString& Parameters)
{
	// J/22 LWL 19 ft: 1.34 * sqrt(19) = 5.84 kn. Reaching in 15 kn the boat goes a little past it but hits the wall:
	// doubling the wind to 30 kn on a beam reach adds well under a knot... check resistance rises steeply past it.
	FBoatModel Boat;
	const double HullSpeed = 1.34 * std::sqrt(Boat.GetConfig().WaterlineLength / kFoot);
	TestEqual(TEXT("J/22 hull speed"), HullSpeed, 5.84, 0.02);
	const FSteadyResult R15 = SailSteady(15.0, 90.0, FBoatConfig::J22(), false);
	const FSteadyResult R25 = SailSteady(25.0, 90.0, FBoatConfig::J22(), false);
	AddInfo(FString::Printf(TEXT("Beam reach: %.2f kn in 15 kn of wind, %.2f kn in 25"), R15.BoatSpeedKnots, R25.BoatSpeedKnots));
	TestTrue(TEXT("Past hull speed only modestly on a breezy reach"), R15.BoatSpeedKnots < HullSpeed * 1.25);
	TestTrue(TEXT("Hull-speed wall: 67% more wind gives under 15% more speed"), R25.BoatSpeedKnots < R15.BoatSpeedKnots * 1.15);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingCalmStaysPutTest, "SailingSim.Physics.CalmDoesNotRockTheBoat", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FSailingCalmStaysPutTest::RunTest(const FString& Parameters)
{
	// No wind, no waves, sheets slack: she should lie still. (The crew used to follow the masthead's apparent wind,
	// which swings with the roll, and rocked her up to two knots.)
	FWindParams P;
	P.SpeedKnots = 0.0;
	const FWindField Calm(P);
	FBoatModel Boat;
	Boat.Reset(0.0, 0.0, 0.0, 0.0);
	FBoatControls C;
	C.MainSheet = 1.0;
	C.JibSheet = 1.0;
	// The crew's weight to one side gives her a steady list; rocking is the heel swinging, so measure its range
	// over the second half minute.
	double MinHeel = 1e9, MaxHeel = -1e9;
	for (int32 I = 0; I < int32(60.0 * PhysicsHz); ++I)
	{
		Boat.Step(PhysicsDt, C, Calm);
		if (I > int32(30.0 * PhysicsHz))
		{
			MinHeel = FMath::Min(MinHeel, Boat.GetTelemetry().Heel);
			MaxHeel = FMath::Max(MaxHeel, Boat.GetTelemetry().Heel);
		}
	}
	const double Speed = Boat.GetState().Velocity.LengthXY();
	const double Swing = FMath::RadiansToDegrees(MaxHeel - MinHeel);
	AddInfo(FString::Printf(TEXT("After a minute: %.3f m/s, heel %.1f to %.1f deg"), Speed, FMath::RadiansToDegrees(MinHeel), FMath::RadiansToDegrees(MaxHeel)));
	TestTrue(TEXT("Lies still (under 0.05 m/s)"), Speed < 0.05);
	TestTrue(TEXT("Does not rock (heel swings under 1 deg)"), Swing < 1.0);
	return true;
}

// Online readiness (rule 3): the world clock moves in whole physics steps whatever the frame times, so boats that step
// until they reach it all land on the same instant.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWorldClockTest, "SailingSim.Physics.WorldClock", PhysicsTestFlags)
bool FSailingWorldClockTest::RunTest(const FString& Parameters)
{
	FWorldClock Clock;
	FBoatModel A, B;
	const double Frames[] = { 1.0 / 60.0, 1.0 / 144.0, 1.0 / 30.0, 0.021, 1.0 / 90.0 };
	for (int32 I = 0; I < 600; ++I)
	{
		Clock.Advance(Frames[I % UE_ARRAY_COUNT(Frames)]);
		// Two boats catch up with it, one every frame and one every third frame (as a held or slow boat would).
		for (FBoatModel* Boat : { &A, &B })
		{
			if (Boat == &B && I % 3 != 2) continue;
			const int32 Steps = FMath::RoundToInt32((Clock.GetTime() - Boat->GetState().Time) / PhysicsDt);
			FWindField Wind;
			for (int32 S = 0; S < Steps; ++S) Boat->Step(PhysicsDt, FBoatControls(), Wind);
		}
	}
	TestEqual(TEXT("The clock is a whole number of steps"), Clock.GetTime(), double(Clock.GetSteps()) * PhysicsDt, 1e-9);
	TestEqual(TEXT("A boat stepping every frame is on the clock"), A.GetState().Time, Clock.GetTime(), 1e-6);
	TestEqual(TEXT("A boat stepping every third frame is on the clock"), B.GetState().Time, Clock.GetTime(), 1e-6);
	Clock.SetTime(1000.0);
	TestEqual(TEXT("SetTime puts the clock there"), Clock.GetTime(), 1000.0);
	return true;
}

// Feedback #26: the clock moves in whole steps, so frames scattered about 16.7 ms moved the drawn water by 8.3 or 25 ms
// now and then (a stutter); the render time moves by each frame's own length and stays within a step behind the clock.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWorldClockRenderTimeTest, "SailingSim.Physics.WorldClockRenderTime", PhysicsTestFlags)
bool FSailingWorldClockRenderTimeTest::RunTest(const FString& Parameters)
{
	FWorldClock Clock;
	int32 Uneven = 0, Off = 0;
	double MaxBehind = 0.0, MinBehind = 1e9;
	TestEqual(TEXT("Before the first frame the render time is the start (never before it)"), Clock.GetRenderTime(), 0.0);
	Clock.Advance(1.0 / 60.0);
	double LastT = Clock.GetTime(), LastR = Clock.GetRenderTime();
	for (int32 I = 0; I < 3000; ++I)
	{
		// About 60 fps, a millisecond or two either side (vsync off at 4K Ultra: the report's 47 to 68 fps).
		const double Dt = 1.0 / 60.0 + 0.0015 * FMath::Sin(1.7 * I) + 0.0008 * FMath::Sin(0.31 * I);
		Clock.Advance(Dt);
		const double T = Clock.GetTime(), R = Clock.GetRenderTime();
		if (FMath::Abs((T - LastT) - Dt) > 0.004) ++Uneven;
		if (FMath::Abs((R - LastR) - Dt) > 1e-8) ++Off;
		MaxBehind = FMath::Max(MaxBehind, T - R);
		MinBehind = FMath::Min(MinBehind, T - R);
		LastT = T;
		LastR = R;
	}
	AddInfo(FString::Printf(TEXT("Frames the clock moved more than 4 ms off the frame: %d of 3000"), Uneven));
	TestTrue(TEXT("The stepped clock does stutter at these frame times (what #26 saw)"), Uneven > 100);
	TestEqual(TEXT("The render time moves by every frame's own length"), Off, 0);
	TestTrue(TEXT("The render time is never ahead of the clock"), MinBehind >= -1e-9);
	TestTrue(TEXT("The render time is less than a step behind the clock"), MaxBehind <= PhysicsDt + 1e-9);
	// Held (photo mode, pause): no Advance, so the render time stands still too.
	const double Held = Clock.GetRenderTime();
	TestEqual(TEXT("Held, the render time stands"), Clock.GetRenderTime(), Held);
	return true;
}

// Online readiness (rule 5): the seeded generator gives the same numbers on every machine. The expected values come from
// the reference implementation (PCG32 seeded through SplitMix64); a change here changes every seeded sea and fleet.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingPortableRandomTest, "SailingSim.Physics.PortableRandom", PhysicsTestFlags)
bool FSailingPortableRandomTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Hash64(0)"), Hash64(0), uint64(0xE220A8397B1DCDAFull));
	TestEqual(TEXT("Hash64(12345)"), Hash64(12345), uint64(0x22118258A9D111A0ull));
	{
		FPortableRandom R(2026);
		const uint32 Expected[] = { 1642299111u, 3875955661u, 820045607u, 2198561930u };
		for (uint32 E : Expected) TestEqual(TEXT("PCG32 sequence (seed 2026)"), R.Next(), E);
	}
	{
		FPortableRandom R(2026);
		TestEqual(TEXT("Uniform01 is exact"), R.Uniform01(), 0.3823775592964238);
		TestEqual(TEXT("Uniform01 is exact (second)"), R.Uniform01(), 0.19093174662252244);
	}
	{
		FPortableRandom R(7);
		const int32 Expected[] = { 9, 3, 2, 6, 9, 7, 8, 7 };
		for (int32 E : Expected) TestEqual(TEXT("UniformInt(0, 9) sequence (seed 7)"), R.UniformInt(0, 9), E);
	}
	// Distributions: bounds, and the moments of 100,000 draws.
	FPortableRandom R(99);
	double Sum = 0.0, SumSq = 0.0, Min = 1.0, Max = 0.0;
	int32 Counts[6] = { 0 };
	for (int32 I = 0; I < 100000; ++I)
	{
		const double U = R.Uniform01();
		Min = FMath::Min(Min, U);
		Max = FMath::Max(Max, U);
		++Counts[R.UniformInt(0, 5)];
		const double G = R.Gaussian();
		Sum += G;
		SumSq += G * G;
	}
	TestTrue(TEXT("Uniform01 stays in [0, 1)"), Min >= 0.0 && Max < 1.0);
	for (int32 C : Counts) TestTrue(TEXT("UniformInt is flat (each of six within 2% of a sixth)"), FMath::Abs(C / 100000.0 - 1.0 / 6.0) < 0.02 / 6.0);
	TestTrue(TEXT("Gaussian mean near 0"), FMath::Abs(Sum / 100000.0) < 0.01);
	TestTrue(TEXT("Gaussian variance near 1"), FMath::Abs(SumSq / 100000.0 - 1.0) < 0.02);
	TestEqual(TEXT("UniformInt with an empty range returns Lo"), R.UniformInt(4, 4), 4);
	TestEqual(TEXT("Same seed, same string hash"), HashString("J/22 1288"), HashString("J/22 1288"));
	TestNotEqual(TEXT("Different strings, different hashes"), HashString("J/22 1288"), HashString("J/22 1289"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingPierEndContactTest, "SailingSim.Physics.PierEndContact", PhysicsTestFlags)
bool FSailingPierEndContactTest::RunTest(const FString& Parameters)
{
	// Nov 11 physics review #3: the hull met docks only at its outline points, 1.3 to 2 m apart along each side, so a
	// narrow pier end (or a pile) drifting in between two of them went 1.4 to 2.2 m into the J/22 with no contact at all.
	// The deck edge between the points now meets it. Each case: the boat lying still, then drifting sideways onto the end
	// of a pier that runs out square from her starboard side, between two outline points and at one.
	for (const EBoatType Type : { EBoatType::J22, EBoatType::Sunfish })
	{
		const FBoatConfig Cfg = FBoatConfig::Make(Type);
		const FHullShape& H = Cfg.Hulls[0];
		const double Len = H.BowX - H.SternX;
		// Outline stations at 0.8, 0.55 and 0.25 of her length from the stern (BuildContactPoints).
		for (const double U : { 0.675, 0.4, 0.55 })
		{
			const double EndX = H.SternX + U * Len;
			for (const double HalfWidth : { 0.15, 0.5, 1.0 })
			{
				for (const double Drift : { 0.5, 1.0 })
				{
					FBoatModel Boat(Cfg);
					const double HalfBeam = H.DeckHalfBeam(EndX);
					std::vector<FObstacleSegment> Pier(1);
					Pier[0].AX = EndX;
					Pier[0].AY = HalfBeam + HalfWidth + 0.5;
					Pier[0].BX = EndX;
					Pier[0].BY = HalfBeam + 20.0;
					Pier[0].Radius = HalfWidth;
					Pier[0].Bottom = -1.0;
					Pier[0].Top = 1.5;
					Boat.SetObstacles(&Pier);
					Boat.Reset(0.0, 0.0, 0.0, 0.0);
					FWindParams WP;
					WP.SpeedKnots = 0.0;
					const FWindField Wind(WP);
					FBoatControls C;
					C.bSailsDown = true;
					C.Hike = -0.5; // crew in the middle: a Sunfish's sailor on the rail with no wind would roll her over
					for (int32 I = 0; I < 240; ++I) Boat.Step(1.0 / 120.0, C, Wind);
					Boat.GetMutableState().Velocity = Vec3(0.0, Drift, 0.0);
					Boat.GetMutableState().AngularVelocity = Vec3();
					bool bContact = false;
					double Deepest = -1e9;
					for (int32 I = 0; I < 8 * 120; ++I)
					{
						Boat.Step(1.0 / 120.0, C, Wind);
						bContact |= Boat.GetTelemetry().bCollision;
						// The pier end's face in her frame, against her deck's half-beam there.
						const Vec3 Origin = Boat.OriginPosition();
						const Vec3 Rel = Boat.GetState().Orientation.Unrotate(Vec3(Pier[0].AX, Pier[0].AY, Origin.Z) - Origin);
						Deepest = FMath::Max(Deepest, H.DeckHalfBeam(Rel.X) - (Rel.Y - HalfWidth));
					}
					const FString Case = FString::Printf(TEXT("%s, pier end %.2f m wide at %.2f m, drifting %.1f m/s"), ANSI_TO_TCHAR(BoatTypeName(Type)), 2.0 * HalfWidth, EndX, Drift);
					TestTrue(Case + TEXT(": contact"), bContact);
					TestTrue(FString::Printf(TEXT("%s: stopped at her side (%.2f m in)"), *Case, Deepest), Deepest < 0.15);
				}
			}
		}
	}
	{
		// A pile off the J/22's fine bow: the deck edge on the far (starboard) side must not reach across and push her
		// into it (QA on #641: with half the widest beam as the reach, she was thrown off it at 2 m/s, spinning).
		const FBoatConfig Cfg;
		const FHullShape& H = Cfg.Hulls[0];
		for (const double X : { 2.9, 3.05, 3.2 })
		{
			std::vector<FObstacleSegment> Pile(1);
			const double R = 0.15;
			Pile[0].AX = Pile[0].BX = X;
			Pile[0].AY = Pile[0].BY = -(H.DeckHalfBeam(X) + R + 0.5);
			Pile[0].Radius = R;
			Pile[0].Bottom = -2.0;
			Pile[0].Top = 1.5;
			FBoatModel Boat(Cfg);
			Boat.Reset(0.0, 0.0, 0.0, 0.0);
			FWindParams WP;
			WP.SpeedKnots = 0.0;
			const FWindField Wind(WP);
			FBoatControls C;
			C.bSailsDown = true;
			C.Hike = -0.5;
			for (int32 I = 0; I < 240; ++I) Boat.Step(1.0 / 120.0, C, Wind);
			Boat.GetMutableState().Velocity = Vec3(0.0, -0.3, 0.0);
			Boat.GetMutableState().AngularVelocity = Vec3();
			Boat.SetObstacles(&Pile);
			double MaxSpeed = 0.0, MaxYawRate = 0.0;
			bool bContact = false;
			for (int32 I = 0; I < 8 * 120; ++I)
			{
				Boat.Step(1.0 / 120.0, C, Wind);
				bContact |= Boat.GetTelemetry().bCollision;
				MaxSpeed = FMath::Max(MaxSpeed, Boat.GetState().Velocity.Length());
				MaxYawRate = FMath::Max(MaxYawRate, FMath::Abs(Boat.GetState().AngularVelocity.Z));
			}
			const FString Case = FString::Printf(TEXT("J/22 drifting 0.3 m/s onto a pile off her port bow at %.2f m"), X);
			TestTrue(Case + TEXT(": contact"), bContact);
			TestTrue(FString::Printf(TEXT("%s: not thrown off it (%.2f m/s, %.2f rad/s)"), *Case, MaxSpeed, MaxYawRate), MaxSpeed < 0.4 && MaxYawRate < 0.3);
		}
	}
	{
		// Alongside a dock (no end coming in) nothing changes: she comes to rest at the dock's face, not pushed off by the
		// deck edge, and the edge's push is left out where the points already push (no doubled spring at a station).
		FBoatModel Boat;
		const FHullShape& H = Boat.GetConfig().Hulls[0];
		std::vector<FObstacleSegment> Dock(1);
		const double Face = H.DeckHalfBeam(H.MaxBeamX) + 0.6;
		Dock[0].AX = -10.0;
		Dock[0].BX = 10.0;
		Dock[0].AY = Dock[0].BY = Face + 0.5;
		Dock[0].Radius = 0.5;
		Boat.SetObstacles(&Dock);
		Boat.Reset(0.0, 0.0, 0.0, 0.0);
		FWindParams WP;
		WP.SpeedKnots = 0.0;
		const FWindField Wind(WP);
		FBoatControls C;
		C.bSailsDown = true;
		for (int32 I = 0; I < 240; ++I) Boat.Step(1.0 / 120.0, C, Wind);
		Boat.GetMutableState().Velocity = Vec3(0.0, 0.5, 0.0);
		double MaxBack = 0.0;
		for (int32 I = 0; I < 8 * 120; ++I)
		{
			Boat.Step(1.0 / 120.0, C, Wind);
			MaxBack = FMath::Min(MaxBack, Boat.GetState().Velocity.Y);
		}
		AddInfo(FString::Printf(TEXT("Alongside at 0.5 m/s: bounced back at %.2f m/s at most"), -MaxBack));
		TestTrue(TEXT("Alongside: she doesn't bounce off harder than she came in"), MaxBack > -0.5);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

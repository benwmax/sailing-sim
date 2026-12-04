// docs/lagoon-irons/: the Lagoon 42's crew get her out of irons and onto her course (FIronsGuard). Without it, from rest in
// 12 kn she rounds up into the wind within 30 s and falls back astern at about 2 kn for minutes.
#include "Misc/AutomationTest.h"
#include "AutoTrim.h"
#include "BoatModel.h"
#include "FixedStepper.h"
#include "IronsGuard.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

namespace LagoonIronsTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	struct FRun { double IronsShare = 0.0, AsternShare = 0.0, EndTwa = 0.0, EndKnots = 0.0, MeanKnots = 0.0; int32 Takeovers = 0; };

	/** From StartKnots at TWA Start, the autopilot steering for Target (tacking onto -Target at TackAt if >= 0), the trimmer
	 *  with hands, 12 kn on flat water for Seconds; shares of the time after the first 30 s (and after a tack's first 30 s). */
	FRun Sail(bool bGuard, double Start, double Target, double Seconds, double StartKnots = 0.0, double TackAt = -1.0)
	{
		FBoatConfig C = FBoatConfig::Make(EBoatType::Lagoon42);
		C.IronsGuard.bEnabled = bGuard;
		FBoatModel Boat(C);
		FWindParams WP;
		WP.SpeedKnots = 12.0;
		const FWindField Wind(WP);
		Boat.Reset(0.0, 0.0, -Start * kDegToRad, StartKnots * kKnot);
		FAutopilot Pilot;
		Pilot.TargetTWADeg = Target;
		FAutoTrim Trim;
		Trim.Settings.bHands = true;
		FIronsGuard Guard;
		FBoatControls Controls;
		Controls.MainSheet = Controls.JibSheet = Start / 180.0;
		FRun R;
		int32 N = 0, Irons = 0, Astern = 0;
		double Speed = 0.0;
		for (int32 I = 0; I < FMath::RoundToInt(Seconds * PhysicsHz); ++I)
		{
			const double T = I * PhysicsDt;
			if (TackAt >= 0.0 && I == FMath::RoundToInt(TackAt * PhysicsHz)) Pilot.TargetTWADeg = -Pilot.TargetTWADeg;
			Controls = Trim.Update(Boat, Controls, PhysicsDt);
			Controls.Tiller = Pilot.Update(Boat);
			Boat.Step(PhysicsDt, Guard.Update(Boat, Controls, Pilot.TargetTWADeg, PhysicsDt), Wind);
			const FBoatTelemetry& Tm = Boat.GetTelemetry();
			const bool bCounted = T > 30.0 && (TackAt < 0.0 || T < TackAt || T > TackAt + 30.0);
			if (bCounted)
			{
				++N;
				Irons += FMath::Abs(Tm.TrueWindAngle) * kRadToDeg < 35.0;
				Astern += Tm.ForwardSpeed < -0.3 * kKnot;
				Speed += Tm.ForwardSpeed / kKnot;
			}
		}
		R.IronsShare = double(Irons) / FMath::Max(N, 1);
		R.AsternShare = double(Astern) / FMath::Max(N, 1);
		R.MeanKnots = Speed / FMath::Max(N, 1);
		R.EndTwa = Boat.GetTelemetry().TrueWindAngle * kRadToDeg;
		R.EndKnots = Boat.GetTelemetry().ForwardSpeed / kKnot;
		R.Takeovers = Guard.Takeovers();
		return R;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingLagoonIronsGuardTest, "SailingSim.Physics.LagoonIronsGuard", LagoonIronsTestsLocal::Flags)
bool FSailingLagoonIronsGuardTest::RunTest(const FString& Parameters)
{
	using namespace LagoonIronsTestsLocal;
	TestTrue(TEXT("The Lagoon carries the guard"), FBoatConfig::Make(EBoatType::Lagoon42).IronsGuard.bEnabled);
	for (int32 T = 0; T < int32(EBoatType::Count); ++T)
	{
		if (EBoatType(T) == EBoatType::Lagoon42) continue;
		TestFalse(FString::Printf(TEXT("%hs: no guard"), BoatTypeName(EBoatType(T))), FBoatConfig::Make(EBoatType(T)).IronsGuard.bEnabled);
	}

	// Without the guard (the physics as it is): from rest she lies in irons and falls back.
	const FRun Bare = Sail(false, 90.0, 60.0, 120.0);
	AddInfo(FString::Printf(TEXT("No guard, from rest at 90 for 60: irons %.0f%%, astern %.0f%%, end TWA %.0f at %.2f kn"), 100.0 * Bare.IronsShare, 100.0 * Bare.AsternShare, Bare.EndTwa, Bare.EndKnots));
	TestTrue(TEXT("Without the guard she is in irons (the case it is for)"), Bare.IronsShare > 0.5);

	for (const double Start : { 60.0, 90.0 })
	{
		for (const double Target : { 45.0, 60.0 })
		{
			const FRun R = Sail(true, Start, Target, 180.0);
			AddInfo(FString::Printf(TEXT("From rest at %.0f, course %.0f: irons %.0f%%, astern %.0f%%, mean %.2f kn, end TWA %.0f at %.2f kn, %d takeovers"),
				Start, Target, 100.0 * R.IronsShare, 100.0 * R.AsternShare, R.MeanKnots, R.EndTwa, R.EndKnots, R.Takeovers));
			TestTrue(TEXT("Never astern after the first 30 s"), R.AsternShare == 0.0);
			TestTrue(TEXT("Not in irons"), R.IronsShare < 0.05);
			TestTrue(TEXT("Sailing at the end (3 kn or more)"), R.EndKnots > 3.0);
			TestTrue(TEXT("Near her course at the end (within 12 deg)"), FMath::Abs(R.EndTwa - Target) < 12.0);
		}
	}

	// A tack from her course at speed: through, and never astern after it.
	const FRun Tack = Sail(true, 60.0, 60.0, 200.0, 5.0, 90.0);
	AddInfo(FString::Printf(TEXT("Tack at 90 s: irons %.0f%%, astern %.0f%% (outside the tack's 30 s), end TWA %.0f at %.2f kn"), 100.0 * Tack.IronsShare, 100.0 * Tack.AsternShare, Tack.EndTwa, Tack.EndKnots));
	TestTrue(TEXT("Never astern after the tack"), Tack.AsternShare == 0.0);
	TestTrue(TEXT("On the new tack at the end"), Tack.EndTwa < -35.0 && Tack.EndKnots > 3.0);

	// Under power the guard leaves her alone; a player's tiller takes her back once she is off the wind.
	{
		FBoatModel Boat(FBoatConfig::Make(EBoatType::Lagoon42));
		Boat.Reset(0.0, 0.0, 0.0, 0.0);
		FWindParams WP;
		WP.SpeedKnots = 12.0;
		const FWindField Wind(WP);
		FIronsGuard Guard;
		FBoatControls Motoring;
		Motoring.Throttle = 0.5;
		for (int32 I = 0; I < FMath::RoundToInt(10.0 * PhysicsHz); ++I) Boat.Step(PhysicsDt, Guard.Update(Boat, Motoring, 45.0, PhysicsDt), Wind);
		TestFalse(TEXT("Motoring: no takeover"), Guard.IsActive() || Guard.Takeovers() > 0);
	}
	{
		FBoatModel J22(FBoatConfig::Make(EBoatType::J22));
		J22.Reset(0.0, 0.0, 0.0, 0.0);
		FIronsGuard Guard;
		FBoatControls In;
		In.Tiller = 0.2;
		const FBoatControls Out = Guard.Update(J22, In, 45.0, PhysicsDt);
		TestTrue(TEXT("Another boat's controls pass untouched"), Out.Tiller == In.Tiller && !Out.bBackJib && !Guard.IsActive());
	}
	return true;
}

#endif

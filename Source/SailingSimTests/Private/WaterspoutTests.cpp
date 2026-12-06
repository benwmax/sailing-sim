// Waterspouts (docs/waterspouts/, storm plan O9): the spout's air is a Burgers-Rott vortex on top of the wind, its life runs
// dark spot, spiral, spray ring, mature, decay, and it drifts with its cloud. These hold the profile, that nothing changes
// away from a spout (or with none), that the vortex is separable (boats or the water only), the spawner's rules, and that a
// J/22 crossing close to a mature spout heels hard and comes back up.
#include "Misc/AutomationTest.h"
#include "AutoTrim.h"
#include "BoatModel.h"
#include "Waterspout.h"
#include "Wind.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

namespace WaterspoutTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	FWaterspout Still()
	{
		// Mature, standing still, no wander: 8 m core, 28 m/s round it, counterclockwise.
		FWaterspout S;
		S.CoreRadius = 8.0;
		S.PeakWindMs = 28.0;
		S.LifeSeconds = 600.0;
		S.StartTime = -300.0;
		S.DriftX = 0.0;
		S.DriftY = 0.0;
		S.WanderM = 0.0;
		return S;
	}

	FWindField Breeze()
	{
		FWindParams P;
		P.SpeedKnots = 12.0;
		P.FromDegrees = 0.0;
		return FWindField(P);
	}

	struct FCrossing
	{
		double MaxHeelDeg = 0.0, ClosestM = 1e9, ClosestT = 0.0, HeelAfterDeg = -1.0;
		bool bCapsized = false;
	};

	/** A J/22 reaching at TWA 90 (12 kn from the north, heading so she sails along -Y) for 90 s; a mature spout drifting south
	 * at 6 m/s crosses her track Offset metres past where she is at 30 s (found by a dry run without it). */
	FCrossing Cross(double Offset, bool bSpout, bool bOnBoats)
	{
		const double Dt = 1.0 / 120.0;
		auto Sail = [Dt](FBoatModel& Boat, const FWindField& Wind, double Seconds, TFunctionRef<void(const FBoatModel&)> Each)
		{
			FAutopilot Pilot;
			Pilot.TargetTWADeg = 90.0;
			FAutoTrim Trim;
			FBoatControls C;
			C.MainSheet = 0.4;
			C.JibSheet = 0.4;
			for (int32 I = 0; I < int32(Seconds / Dt); ++I)
			{
				C = Trim.Update(Boat, C, Dt);
				C.Tiller = Pilot.Update(Boat);
				Boat.Step(Dt, C, Wind);
				Each(Boat);
			}
		};
		double PX = 0.0, PY = 0.0;
		{
			const FWindField Wind = Breeze();
			FBoatModel Boat;
			Boat.Reset(0.0, 0.0, 90.0 * kDegToRad, 6.0 * kKnot);
			Sail(Boat, Wind, 30.0, [](const FBoatModel&) {});
			PX = Boat.OriginPosition().X;
			PY = Boat.OriginPosition().Y;
		}
		FWindField Wind = Breeze();
		FWaterspout S = Still();
		S.LifeSeconds = 900.0;
		S.StartTime = -270.0;
		S.DriftX = -6.0;
		S.X0 = PX + 6.0 * 300.0;   // at 30 s (age 300 s) the foot is level with her
		S.Y0 = PY + Offset;
		FWaterspoutField Field;
		Field.Add(S);
		if (bSpout) Wind.SetSpouts(Field, bOnBoats);
		FBoatModel Boat;
		Boat.Reset(0.0, 0.0, 90.0 * kDegToRad, 6.0 * kKnot);
		FCrossing Out;
		TArray<double> Heels;
		Sail(Boat, Wind, 90.0, [&](const FBoatModel& B)
		{
			const Vec3 O = B.OriginPosition();
			const Vec3 Foot = S.FootAt(B.GetState().Time);
			const double D = FMath::Sqrt(FMath::Square(O.X - Foot.X) + FMath::Square(O.Y - Foot.Y));
			if (D < Out.ClosestM) { Out.ClosestM = D; Out.ClosestT = B.GetState().Time; }
			const double H = FMath::Abs(B.GetTelemetry().Heel) * kRadToDeg;
			Heels.Add(H);
			Out.MaxHeelDeg = FMath::Max(Out.MaxHeelDeg, H);
			Out.bCapsized |= B.GetTelemetry().bCapsized;
		});
		const int32 After = int32((Out.ClosestT + 30.0) / Dt);
		if (Heels.IsValidIndex(After)) Out.HeelAfterDeg = Heels[After];
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterspoutProfileTest, "SailingSim.Physics.Waterspout.Profile", WaterspoutTestsLocal::Flags)
bool FSailingWaterspoutProfileTest::RunTest(const FString&)
{
	using namespace WaterspoutTestsLocal;
	const FWaterspout S = Still();
	// Burgers-Rott: the peak is PeakWindMs at 1.12 core radii; calm at the axis; falling off outside like 1/r, gone by
	// twenty core radii. Measured at 200 m up, where the surface inflow is gone, so this is the swirl alone.
	const double Z = 200.0;
	TestTrue(TEXT("Calm at the axis"), S.AirAt(0.2, 0.0, Z, 0.0).LengthXY() < 1.5);
	const double Peak = S.AirAt(1.1209 * S.CoreRadius, 0.0, Z, 0.0).LengthXY();
	TestTrue(FString::Printf(TEXT("Peak %.2f m/s is the spout's 28 (2%%)"), Peak), FMath::Abs(Peak - 28.0) < 0.56);
	TestTrue(TEXT("Less inside the peak"), S.AirAt(0.6 * S.CoreRadius, 0.0, Z, 0.0).LengthXY() < Peak);
	TestTrue(TEXT("Less outside it"), S.AirAt(2.0 * S.CoreRadius, 0.0, Z, 0.0).LengthXY() < Peak);
	double Last = Peak;
	for (double R = 2.0; R <= 9.0; R += 1.0)
	{
		const double V = S.AirAt(R * S.CoreRadius, 0.0, Z, 0.0).LengthXY();
		TestTrue(FString::Printf(TEXT("Falls off outside (%.0f cores: %.2f m/s)"), R, V), V < Last);
		Last = V;
	}
	TestEqual(TEXT("Gone by twenty core radii"), S.AirAt(20.0 * S.CoreRadius, 0.0, Z, 0.0).LengthXY(), 0.0);
	// Counterclockwise seen from above (+X north, +Y east): north of the axis the air runs west (-Y), east of it north (+X).
	const Vec3 North = S.AirAt(2.0 * S.CoreRadius, 0.0, Z, 0.0), East = S.AirAt(0.0, 2.0 * S.CoreRadius, Z, 0.0);
	TestTrue(TEXT("Counterclockwise: north of it the air runs west"), North.Y < -5.0 && FMath::Abs(North.X) < 0.5);
	TestTrue(TEXT("... east of it north"), East.X > 5.0 && FMath::Abs(East.Y) < 0.5);
	FWaterspout C = S;
	C.Spin = -1.0;
	TestTrue(TEXT("Clockwise the other way"), C.AirAt(2.0 * S.CoreRadius, 0.0, Z, 0.0).Y > 5.0);
	// At the surface the air spirals in.
	const Vec3 Low = S.AirAt(2.0 * S.CoreRadius, 0.0, 2.0, 0.0);
	TestTrue(TEXT("Inflow at the surface"), Low.X < -1.0);
	// Weaker before it is mature and nothing before it forms or after it dies.
	TestTrue(TEXT("Weaker as a dark spot"), S.AirAt(9.0, 0.0, Z, S.StartTime + 0.04 * S.LifeSeconds).LengthXY() < 0.3 * Peak);
	TestEqual(TEXT("Nothing before it forms"), S.AirAt(9.0, 0.0, Z, S.StartTime - 1.0).LengthXY(), 0.0);
	TestEqual(TEXT("Nothing after it dies"), S.AirAt(9.0, 0.0, Z, S.StartTime + S.LifeSeconds + 1.0).LengthXY(), 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterspoutStagesTest, "SailingSim.Physics.Waterspout.Stages", WaterspoutTestsLocal::Flags)
bool FSailingWaterspoutStagesTest::RunTest(const FString&)
{
	using namespace WaterspoutTestsLocal;
	FWaterspout S = Still();
	S.StartTime = 0.0;
	int32 Prev = int32(EWaterspoutStage::None);
	for (double F = 0.0; F < 1.0; F += 0.01)
	{
		const int32 Stage = int32(S.StageAt(F * S.LifeSeconds + 1e-3));
		TestTrue(FString::Printf(TEXT("Stages run in order (%.2f of its life)"), F), Stage >= Prev);
		Prev = Stage;
	}
	TestEqual(TEXT("It ends decaying"), Prev, int32(EWaterspoutStage::Decay));
	TestEqual(TEXT("Dark spot first"), int32(S.StageAt(1.0)), int32(EWaterspoutStage::DarkSpot));
	TestEqual(TEXT("Mature by mid-life"), int32(S.StageAt(0.5 * S.LifeSeconds)), int32(EWaterspoutStage::Mature));
	TestEqual(TEXT("None after"), int32(S.StageAt(S.LifeSeconds + 1.0)), int32(EWaterspoutStage::None));
	TestTrue(TEXT("The funnel reaches down when mature"), S.FunnelReach(0.5 * S.LifeSeconds) > 0.99);
	TestTrue(TEXT("... not as a dark spot"), S.FunnelReach(0.02 * S.LifeSeconds) < 0.01);
	TestTrue(TEXT("It unravels as it dies"), S.Unravel(0.97 * S.LifeSeconds) > S.Unravel(0.5 * S.LifeSeconds));
	// It drifts with its cloud.
	S.DriftX = 5.0;
	S.DriftY = -2.0;
	const Vec3 A = S.FootAt(100.0);
	TestTrue(TEXT("Drifts along its drift"), FMath::Abs(A.X - (S.X0 + 500.0)) < 1.0 && FMath::Abs(A.Y - (S.Y0 - 200.0)) < 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterspoutLookTest, "SailingSim.Physics.Waterspout.Look", WaterspoutTestsLocal::Flags)
bool FSailingWaterspoutLookTest::RunTest(const FString&)
{
	using namespace WaterspoutTestsLocal;
	// The shape the funnel and skirt are drawn from (WaterspoutVisuals.cpp): no funnel as a dark spot, lowering from the
	// cloud, touching down when mature; a rope at the foot widening to a collar under the cloud; fading into the cloud with
	// no hard edge; a spray ring 20 to 40 m across; thin and broken as it dies.
	FWaterspout S = Still();
	S.StartTime = 0.0;
	S.Seed = 0.5;
	const double L = S.LifeSeconds;
	TestTrue(TEXT("No funnel as a dark spot"), S.FunnelTipS(0.05 * L) > 0.999 && S.FunnelOpacityAt(0.5, 0.05 * L) == 0.0);
	TestTrue(TEXT("Lowering through the spray ring stage"), S.FunnelTipS(0.2 * L) < 0.9 && S.FunnelTipS(0.2 * L) > 0.05);
	TestTrue(TEXT("Touched down when mature"), S.FunnelTipS(0.5 * L) < 0.03);
	TestTrue(TEXT("Solid mid-height when mature"), S.FunnelOpacityAt(0.5, 0.5 * L) > 0.95);
	TestTrue(TEXT("Fades into the cloud"), S.FunnelOpacityAt(0.99, 0.5 * L) < 0.4 && S.FunnelOpacityAt(0.99, 0.5 * L) > 0.1);
	TestTrue(TEXT("Visible within 25 m of the water (it meets the skirt)"), S.FunnelOpacityAt(25.0 / S.CloudBaseM, 0.5 * L) > 0.5);
	const double Foot = S.FunnelRadiusAt(0.02, 0.5 * L), Mid = S.FunnelRadiusAt(0.5, 0.5 * L), Top = S.FunnelRadiusAt(1.0, 0.5 * L);
	TestTrue(FString::Printf(TEXT("A rope at the foot (%.1f m), wider up (%.1f), a collar at the cloud (%.1f)"), Foot, Mid, Top),
		Foot < S.CoreRadius && Mid > Foot && Top > 5.0 * S.CoreRadius);
	const double Ring = 2.0 * S.SprayRingRadius(0.5 * L);
	TestTrue(FString::Printf(TEXT("Spray ring %.0f m across"), Ring), Ring >= 20.0 && Ring <= 40.0);
	TestTrue(TEXT("Its skirt stands 8 to 20 m"), S.SprayRingHeight(0.5 * L) >= 8.0 && S.SprayRingHeight(0.5 * L) <= 20.0);
	TestTrue(TEXT("No skirt before the spray stage"), S.SprayRingHeight(0.05 * L) < 0.5);
	TestTrue(TEXT("Thinner as it dies"), S.FunnelRadiusAt(0.5, 0.95 * L) < 0.6 * Mid);
	TestTrue(TEXT("Fainter as it dies"), S.FunnelOpacityAt(0.5, 0.95 * L) < 0.6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterspoutFarFieldTest, "SailingSim.Physics.Waterspout.FarField", WaterspoutTestsLocal::Flags)
bool FSailingWaterspoutFarFieldTest::RunTest(const FString&)
{
	using namespace WaterspoutTestsLocal;
	// No spout: the wind is exactly what it was (the field never set, or set empty).
	const FWindField Plain = Breeze();
	FWindField Empty = Breeze();
	Empty.SetSpouts(FWaterspoutField());
	FWindField With = Breeze();
	FWaterspoutField Field;
	Field.Add(Still());
	With.SetSpouts(Field);
	FWindField Scene = Breeze();
	Scene.SetSpouts(Field, false);
	int32 Same = 0, Differs = 0;
	for (int32 I = 0; I < 50; ++I)
	{
		const Vec3 P(-2000.0 + 83.0 * I, 1500.0 - 61.0 * I, 10.0);
		const double T = 7.0 * I;
		const Vec3 A = Plain.VelocityAt(P, T), B = Empty.VelocityAt(P, T);
		Same += A.X == B.X && A.Y == B.Y && A.Z == B.Z ? 1 : 0;
		// Away from the spout (past twenty core radii) it changes nothing either.
		if (FMath::Sqrt(P.X * P.X + P.Y * P.Y) > 20.0 * Field.Spouts[0].CoreRadius)
		{
			const Vec3 C = With.VelocityAt(P, T);
			Differs += A.X == C.X && A.Y == C.Y ? 0 : 1;
		}
	}
	TestEqual(TEXT("No spout: the wind unchanged, bit for bit"), Same, 50);
	TestEqual(TEXT("Far from a spout: unchanged"), Differs, 0);
	// Close by it does, and the vortex is separable: off the boats, still on the water's wind map.
	const Vec3 Near(15.0, 0.0, 10.0);
	const Vec3 Base = Plain.VelocityAt(Near, 0.0);
	TestTrue(TEXT("Near the spout the wind is the swirl's"), (With.VelocityAt(Near, 0.0) - Base).LengthXY() > 10.0);
	TestTrue(TEXT("Kept off the boats: VelocityAt unchanged"), (Scene.VelocityAt(Near, 0.0) - Base).LengthXY() < 1e-9);
	TestTrue(TEXT("... but the scene still draws it"), (Scene.SceneVelocityAt(Near, 0.0) - Base).LengthXY() > 10.0);
	TestTrue(TEXT("On the boats: the scene the same as the boats"), (With.SceneVelocityAt(Near, 0.0) - With.VelocityAt(Near, 0.0)).LengthXY() < 1e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterspoutSpawnerTest, "SailingSim.Physics.Waterspout.Spawner", WaterspoutTestsLocal::Flags)
bool FSailingWaterspoutSpawnerTest::RunTest(const FString&)
{
	// Two hours at six an hour: the first within a minute, never more than three at once, none born within 500 m of the
	// boat, all upwind of her (they drift down onto her waters), and the same spouts from the same seed.
	auto Run = [](uint64 Seed, TArray<FWaterspout>& Born, int32& MaxAlive)
	{
		FWaterspoutSpawner Spawner(Seed);
		FWaterspoutField Field;
		MaxAlive = 0;
		for (double T = 0.0; T < 7200.0; T += 0.5)
		{
			const int32 Before = Field.Num;
			Spawner.Update(T, 6.0, 0.0, 0.0, -1.0, 0.0, 700.0, Field);   // the air travels south
			if (Field.Num > Before) Born.Add(Field.Spouts[Field.Num - 1]);
			MaxAlive = FMath::Max(MaxAlive, Field.Num);
		}
	};
	TArray<FWaterspout> A, B;
	int32 MaxA = 0, MaxB = 0;
	Run(42, A, MaxA);
	Run(42, B, MaxB);
	TestTrue(FString::Printf(TEXT("Some formed (%d)"), A.Num()), A.Num() >= 4);
	TestTrue(TEXT("The first within a minute"), A.Num() > 0 && A[0].StartTime <= FWaterspoutSpawner::FirstWithinS);
	TestTrue(FString::Printf(TEXT("At most three at once (%d)"), MaxA), MaxA <= FWaterspoutSpawner::kMaxAlive);
	bool bFar = true, bUpwind = true, bSame = A.Num() == B.Num();
	for (int32 I = 0; I < A.Num(); ++I)
	{
		bFar &= FMath::Sqrt(A[I].X0 * A[I].X0 + A[I].Y0 * A[I].Y0) > 500.0;
		bUpwind &= A[I].X0 > 0.0 && A[I].DriftX < 0.0;
		if (bSame) bSame &= A[I].X0 == B[I].X0 && A[I].Y0 == B[I].Y0 && A[I].StartTime == B[I].StartTime;
	}
	TestTrue(TEXT("None born within 500 m"), bFar);
	TestTrue(TEXT("Born upwind, drifting downwind"), bUpwind);
	TestTrue(TEXT("Seeded: the same spouts again"), bSame);
	// None without the card (PerHour 0).
	FWaterspoutSpawner Off(42);
	FWaterspoutField None;
	for (double T = 0.0; T < 3600.0; T += 1.0) Off.Update(T, 0.0, 0.0, 0.0, -1.0, 0.0, 700.0, None);
	TestEqual(TEXT("None at zero an hour"), None.Num, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterspoutKnockdownTest, "SailingSim.Physics.Waterspout.Knockdown", WaterspoutTestsLocal::Flags)
bool FSailingWaterspoutKnockdownTest::RunTest(const FString&)
{
	using namespace WaterspoutTestsLocal;
	// Measured standalone (Dec 5 2026): without a spout she heels 8 deg; a spout's foot passing 9 m off heels her about 26 deg,
	// 30 m off about 22, and she is back to her own heel 30 s later; 270 m off changes nothing.
	const FCrossing Base = Cross(10.0, false, true);
	const FCrossing Close = Cross(10.0, true, true);
	const FCrossing Off = Cross(10.0, true, false);
	const FCrossing Far = Cross(300.0, true, true);
	AddInfo(FString::Printf(TEXT("Heel: none %.1f, close (%.1f m) %.1f, back %.1f 30 s later; vortex off the boats %.1f; far (%.0f m) %.1f"),
		Base.MaxHeelDeg, Close.ClosestM, Close.MaxHeelDeg, Close.HeelAfterDeg, Off.MaxHeelDeg, Far.ClosestM, Far.MaxHeelDeg));
	TestTrue(TEXT("She passes close (under 20 m)"), Close.ClosestM < 20.0);
	TestTrue(TEXT("Heels hard: over 20 deg and over twice her own"), Close.MaxHeelDeg > 20.0 && Close.MaxHeelDeg > 2.0 * Base.MaxHeelDeg);
	TestTrue(TEXT("Recovers within 30 s"), Close.HeelAfterDeg >= 0.0 && Close.HeelAfterDeg < Base.MaxHeelDeg + 3.0);
	TestFalse(TEXT("A keelboat is not capsized"), Close.bCapsized);
	TestTrue(TEXT("Kept off the boats: her own heel"), FMath::Abs(Off.MaxHeelDeg - Base.MaxHeelDeg) < 0.5);
	TestTrue(TEXT("Far off: her own heel"), FMath::Abs(Far.MaxHeelDeg - Base.MaxHeelDeg) < 1.0);
	return true;
}

#endif

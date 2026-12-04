// Capsize water, step 1 (docs/capsize-water/): the contacts a capsize makes with the water, the wake grid's draft for a
// hull far over or turned turtle, and the blows (kicks) the splash puts on the surface.

#include "Misc/AutomationTest.h"
#include "BoatModel.h"
#include "CapsizeWater.h"
#include "SailingSim.h"
#include "WakeGrid.h"

using namespace Sailing;

namespace
{
	constexpr EAutomationTestFlags CapsizeWaterFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** Heel (deg) over time for a scripted capsize: over in 1.5 s (easing in, as a boat goes), lying 4 s, righted over 3 s. */
	double CapsizeHeelAt(double T)
	{
		if (T < 1.5) { const double U = T / 1.5; return 95.0 * U * U * (3.0 - 2.0 * U); }
		if (T < 5.5) return 95.0;
		if (T < 8.5) { const double U = (T - 5.5) / 3.0; return 95.0 * (1.0 - U * U * (3.0 - 2.0 * U)); }
		return 0.0;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCapsizeWaterContactsTest, "SailingSim.Visual.CapsizeWater.Contacts", CapsizeWaterFlags)
bool FCapsizeWaterContactsTest::RunTest(const FString&)
{
	const FBoatModel Model(FBoatConfig::Make(EBoatType::Sunfish));
	FCapsizeWater Water;
	Water.Configure(Model.GetConfig(), Model.HullDepth());
	TestTrue(TEXT("A dinghy has points on her hull, mast, sail and board"), Water.Points().size() > 20);
	const auto Flat = [](double, double) { return 0.0; };
	const double Dt = 1.0 / 60.0;

	// Sailing upright (heeled 20 deg, rolling a little): no contacts at all.
	int32 Upright = 0;
	for (int32 F = 0; F < 5 * 60; ++F)
	{
		const double Heel = 20.0 + 5.0 * FMath::Sin(F * Dt * 2.0);
		Water.Update(Dt, Vec3(), Quat::FromAxisAngle(Vec3(1.0, 0.0, 0.0), Heel * kDegToRad), -0.4, 0.0, Flat);
		Upright += int32(Water.Events().size());
	}
	TestEqual(TEXT("Sailing upright makes no capsize water"), Upright, 0);
	TestFalse(TEXT("Not active upright"), Water.IsActive());

	// Over to port (positive heel lifts the starboard side; the boom out to port, to leeward), lying there, righted.
	int32 Entries = 0, EntriesStarboard = 0, RigEntries = 0, SailDrains = 0, DrainsWhileLying = 0, Churn = 0;
	double Strongest = 0.0;
	for (int32 F = 0; F < 9 * 60; ++F)
	{
		const double T = F * Dt;
		Water.Update(Dt, Vec3(), Quat::FromAxisAngle(Vec3(1.0, 0.0, 0.0), CapsizeHeelAt(T) * kDegToRad), -0.4, 0.0, Flat);
		for (const FWaterContactEvent& E : Water.Events())
		{
			if (E.Kind == EWaterContact::Entry && T < 1.6)
			{
				++Entries;
				if (E.At.Y > 0.05) ++EntriesStarboard;
				if (E.Part == EWaterPart::Mast || E.Part == EWaterPart::Sail || E.Part == EWaterPart::Boom) ++RigEntries;
				Strongest = FMath::Max(Strongest, E.Strength);
			}
			if (E.Kind == EWaterContact::Drain && E.Part == EWaterPart::Sail && T > 5.5) ++SailDrains;
			if (E.Kind == EWaterContact::Drain && E.Part == EWaterPart::Sail && T > 2.0 && T < 5.5) ++DrainsWhileLying;
			if (E.Kind == EWaterContact::Churn) ++Churn;
		}
	}
	AddInfo(FString::Printf(TEXT("Going over: %d entries (%d of the rig, %d to starboard), strongest %.1f; righting: %d sail drains; churn %d"),
		Entries, RigEntries, EntriesStarboard, Strongest, SailDrains, Churn));
	TestTrue(TEXT("The rig slaps the water going over"), RigEntries >= 3);
	TestEqual(TEXT("Every entry is on the side she went over to"), EntriesStarboard, 0);
	TestTrue(TEXT("A slap is a real blow"), Strongest > 1.0);
	TestTrue(TEXT("Water streams off the sail as she comes up"), SailDrains > 30);
	TestEqual(TEXT("The sail lying under carries its water (no streams while it lies there)"), DrainsWhileLying, 0);
	TestTrue(TEXT("Still active just after righting (the drain)"), Water.IsActive());

	// A jump (a reset or teleport) makes no splash.
	Water.Update(Dt, Vec3(500.0, 0.0, 0.0), Quat::FromAxisAngle(Vec3(1.0, 0.0, 0.0), 90.0 * kDegToRad), -0.4, 0.0, Flat);
	bool bJumpEntry = false;
	for (const FWaterContactEvent& E : Water.Events()) bJumpEntry |= E.Kind == EWaterContact::Entry;
	TestFalse(TEXT("A teleport makes no entry"), bJumpEntry);

	// The keelboat and the beach cat have their points too, and the splash scale grows with the boat.
	for (const EBoatType Type : { EBoatType::J22, EBoatType::Hobie16, EBoatType::Moth })
	{
		const FBoatModel Other(FBoatConfig::Make(Type));
		TestTrue(FString::Printf(TEXT("Points for type %d"), int32(Type)), FCapsizeWater::PointsFor(Other.GetConfig(), Other.HullDepth()).size() > 20);
	}
	TestTrue(TEXT("A beach cat splashes bigger than a dinghy"), CapsizeSplashScale(EBoatType::Hobie16) > CapsizeSplashScale(EBoatType::Sunfish));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCapsizeWaterDraftTest, "SailingSim.Visual.CapsizeWater.Draft", CapsizeWaterFlags)
bool FCapsizeWaterDraftTest::RunTest(const FString&)
{
	const FBoatConfig Config;
	const FBoatModel Model(Config);
	const FHullShape& Shape = Config.Hulls[0];
	FWakeGrid Grid;
	Grid.Init(64, 0.25f);
	FWakeGrid::FHull Hull;
	Hull.Shape = &Shape;
	Hull.CanoeDepth = float(Model.HullDepth());
	auto WithAttitude = [&Hull](double HeelDeg)
	{
		FWakeGrid::FHull H = Hull;
		const Quat Q = Quat::FromAxisAngle(Vec3(1.0, 0.0, 0.0), HeelDeg * kDegToRad);
		const Vec3 Ax = Q.Rotate(Vec3(1.0, 0.0, 0.0)), Ay = Q.Rotate(Vec3(0.0, 1.0, 0.0)), Az = Q.Rotate(Vec3(0.0, 0.0, 1.0));
		H.bAttitude = true;
		H.AxisX = FVector3f(float(Ax.X), float(Ax.Y), float(Ax.Z));
		H.AxisY = FVector3f(float(Ay.X), float(Ay.Y), float(Ay.Z));
		H.AxisZ = FVector3f(float(Az.X), float(Az.Y), float(Az.Z));
		H.Heel = float(HeelDeg * kDegToRad);
		return H;
	};

	// Upright, the whole-attitude draft is the heel formula's (to the 10 cm step).
	const FWakeGrid::FHull Level = WithAttitude(0.0);
	float WorstLevel = 0.f;
	for (double X = Shape.SternX + 0.1; X < Shape.BowX - 0.1; X += 0.37)
	{
		for (double Y = -1.3; Y <= 1.3; Y += 0.21)
		{
			const FVector2D P(X, Y);
			WorstLevel = FMath::Max(WorstLevel, FMath::Abs(Grid.DraftAt(Level, P) - Grid.DraftAt(Hull, P)));
		}
	}
	AddInfo(FString::Printf(TEXT("Upright: whole-attitude draft within %.3f m of the formula's"), WorstLevel));
	TestTrue(TEXT("Upright the two agree"), WorstLevel <= 0.11f);

	// On her side (90 deg): she lies in a strip about her depth wide, as deep as about her half beam; across her middle.
	auto Footprint = [&Grid](const FWakeGrid::FHull& H, float& OutDeepest)
	{
		int32 Wet = 0;
		OutDeepest = 0.f;
		for (double Y = -2.5; Y <= 2.5; Y += 0.05)
		{
			const float D = Grid.DraftAt(H, FVector2D(0.0, Y));
			if (D > 0.f) ++Wet;
			OutDeepest = FMath::Max(OutDeepest, D);
		}
		return Wet * 0.05f;
	};
	float DeepUpright = 0.f, DeepSide = 0.f, DeepTurtle = 0.f;
	const float WideUpright = Footprint(Level, DeepUpright);
	const float WideSide = Footprint(WithAttitude(90.0), DeepSide);
	const float WideTurtle = Footprint(WithAttitude(180.0), DeepTurtle);
	AddInfo(FString::Printf(TEXT("Across her middle: upright %.2f m wide %.2f deep; on her side %.2f wide %.2f deep; turtled %.2f wide %.2f deep"),
		WideUpright, DeepUpright, WideSide, DeepSide, WideTurtle, DeepTurtle));
	TestTrue(TEXT("On her side her footprint is narrower than her beam"), WideSide > 0.2f && WideSide < 0.8f * WideUpright);
	TestTrue(TEXT("On her side she lies about a half beam deep"), DeepSide > 0.6f * float(Shape.MaxHalfBeam) && DeepSide < 1.2f * float(Shape.MaxHalfBeam) + 0.1f);
	TestTrue(TEXT("Turned turtle she presses (the heel formula reads her as upright and floating)"), WideTurtle > 0.5f * WideUpright);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCapsizeWaterKickTest, "SailingSim.Visual.CapsizeWater.Kick", CapsizeWaterFlags)
bool FCapsizeWaterKickTest::RunTest(const FString&)
{
	FWakeGrid Grid;
	Grid.Init(128, 0.25f);
	const FVector2D Centre(0.0, 0.0);
	Grid.Follow(Centre);
	FWakeGrid::FKick Kick;
	Kick.At = Centre;
	Kick.Radius = 0.5f;
	Kick.Down = 1.f;
	Kick.Foam = 0.8f;
	const TArray<FWakeGrid::FHull> None;
	const float Dt = 1.f / 60.f;
	// The ring's radius: the mean distance out of the waves' energy (height squared). On deep water the short waves stay
	// near the centre while the longer ones run out ahead, so the highest point stays near the centre: it is the energy
	// that spreads (the solver's own dispersion, offline: 0.66 m at 0.5 s, 2.7 m at 1.5 s).
	auto RingRadius = [&Grid, &Centre]()
	{
		const int32 N = Grid.Size();
		const double Cell = Grid.CellSize();
		double Energy = 0.0, Moment = 0.0;
		for (int32 R = 8; R < N - 8; ++R)
		{
			for (int32 C = 8; C < N - 8; ++C)
			{
				const FVector2D P = Grid.Origin() + FVector2D((R + 0.5) * Cell, (C + 0.5) * Cell);
				const double E = FMath::Square(double(Grid.Heights()[R * N + C]));
				Energy += E;
				Moment += E * FVector2D::Distance(P, Centre);
			}
		}
		return Energy > 0.0 ? float(Moment / Energy) : 0.f;
	};
	Grid.Step(Dt, None, { Kick });
	const float FoamAtOnce = Grid.FoamAt(Centre);
	float Early = 0.f, Later = 0.f;
	for (int32 F = 1; F < 30 * 60; ++F)
	{
		Grid.Step(Dt, None);
		if (F == 30) Early = RingRadius();
		if (F == 90) Later = RingRadius();
	}
	const float FoamLate = Grid.FoamAt(Centre);
	AddInfo(FString::Printf(TEXT("Kick: foam %.2f at once, %.3f after 30 s; ring %.2f m out at 0.5 s, %.2f m at 1.5 s"), FoamAtOnce, FoamLate, Early, Later));
	TestTrue(TEXT("The blow marks the water white"), FoamAtOnce > 0.6f);
	TestTrue(TEXT("The ring travels outward"), Later > Early + 1.f);
	TestTrue(TEXT("The foam fades within half a minute"), FoamLate < 0.1f);
	return true;
}

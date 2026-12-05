// The rebuilt Lagoon 42 in the physics (slice 12, docs/lagoon42-13): her two hulls are the model's sections, her keels,
// spade rudders and saildrives are the model's, her rig and sails are the model's, and her fixed propellers drag under sail.
#include "Misc/AutomationTest.h"
#include "AutoTrim.h"
#include "BoatModel.h"
#include "FixedStepper.h"
#include "LakeTerrain.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

namespace L42PhysicsTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	FWindField WindFrom(double Knots, double FromDeg)
	{
		FWindParams P;
		P.SpeedKnots = Knots;
		P.FromDegrees = FromDeg;
		return FWindField(P);
	}

	/** Water `Depth` deep everywhere she sails (Y -100 to 100, X -20 to 380). */
	FLakeTerrain FlatLake(double Depth)
	{
		const int Rows = 200, Cols = 100;
		std::vector<float> H(Rows * Cols, float(-Depth));
		FLakeTerrain T;
		T.InitSynthetic(Rows, Cols, 2.0, -20.0, -100.0, H);
		return T;
	}

	struct FRun { double Knots = 0.0; bool bAground = false; };

	/** Sails her north at TWA for Seconds with the polars' ideal trimmer and the autopilot; the mean speed of the last half. */
	FRun Sail(const FBoatConfig& Config, double Knots, double Twa, double Seconds, const FLakeTerrain* Lake = nullptr)
	{
		FBoatModel Boat(Config);
		if (Lake) Boat.SetTerrain(Lake);
		Boat.Reset(0.0, 0.0, 0.0, 4.0 * kKnot);
		const FWindField Wind = WindFrom(Knots, Twa);
		FBoatControls C;
		FAutoTrim Trim;
		Trim.Settings.bHands = false;
		FAutopilot Helm;
		Helm.TargetTWADeg = Twa;
		FRun R;
		const int32 Steps = FMath::RoundToInt(Seconds * PhysicsHz);
		double Speed = 0.0;
		int32 N = 0;
		for (int32 I = 0; I < Steps; ++I)
		{
			C = Trim.Update(Boat, C, PhysicsDt);
			C.Tiller = Helm.Update(Boat);
			Boat.Step(PhysicsDt, C, Wind);
			const FBoatTelemetry& T = Boat.GetTelemetry();
			R.bAground |= T.bAground && T.DepthUnderKeel < -0.05;
			if (I > Steps / 2) { Speed += T.SpeedThroughWater / kKnot; ++N; }
		}
		R.Knots = Speed / FMath::Max(N, 1);
		return R;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingL42HullTest, "SailingSim.Physics.L42Hull", L42PhysicsTestsLocal::Flags)
bool FSailingL42HullTest::RunTest(const FString& Parameters)
{
	// Her hulls are the model's own sections (Lagoon42HullData.inl, physics_inl_lagoon42.py), set 2.9 m either side: the
	// size card's hull length and beam, the keels' foot at Lagoon's 1.26 m draft plus her load's 11.7 cm sink, and the
	// hulls' volume and centre of buoyancy from hull_lagoon42. She floats level on her drawn waterline.
	const FBoatConfig C = FBoatConfig::Make(EBoatType::Lagoon42);
	if (!TestEqual(TEXT("Two hulls"), int32(C.Hulls.size()), 2)) return false;
	for (const FHullShape& H : C.Hulls)
	{
		TestTrue(TEXT("Each hull is drawn by its sections"), H.HasStations());
		TestTrue(TEXT("2.9 m off the centreline"), FMath::Abs(FMath::Abs(H.CenterY) - 2.9) < 1e-6);
	}
	const FHullShape& H = C.Hulls[1];
	AddInfo(FString::Printf(TEXT("Hulls %.3f m long, beam %.3f m, %d stations; draft %.3f"), H.BowX - H.SternX, C.Beam, int32(H.Stations.size()), C.Draft));
	TestTrue(TEXT("Hull length 12.79 m"), FMath::Abs(H.BowX - H.SternX - 12.79) < 0.02);
	TestTrue(TEXT("Beam 7.68 m"), FMath::Abs(H.CenterY + H.MaxHalfBeam - 0.5 * 7.68) < 0.02);
	TestTrue(TEXT("Draft 1.26 m light, plus her load's sink"), FMath::Abs(C.Draft - (1.26 + 0.117)) < 0.01);
	const FBoatModel Boat(C);
	const Vec3 CB = Boat.DesignBuoyancyCentre();
	AddInfo(FString::Printf(TEXT("Canoe depth %.4f m, volume %.4f m^3, CB x %.3f z %.3f; mass %.0f kg"), Boat.HullDepth(), Boat.DesignDisplacedVolume(), CB.X, CB.Z, Boat.TotalMass()));
	TestTrue(TEXT("15.5 t: the light boat, her stores and four crew"), FMath::Abs(Boat.TotalMass() - 15500.0) < 5.0);
	TestTrue(TEXT("The hulls' volume is hull_lagoon42's 14.753 m^3 (2%)"), FMath::Abs(Boat.DesignDisplacedVolume() / 14.753 - 1.0) < 0.02);
	TestTrue(TEXT("Their centre of buoyancy is hull_lagoon42's (2 cm)"), FMath::Abs(CB.X + 0.193) < 0.02 && FMath::Abs(CB.Z + 0.304) < 0.02);
	TestTrue(TEXT("The canoe bodies float at the model's depth (0.856 m, 1 cm)"), FMath::Abs(Boat.HullDepth() - 0.856) < 0.01);

	FBoatModel Rest(C);
	Rest.Reset(0.0, 0.0, 0.0, 0.0);
	FBoatControls Calm;
	const FWindField Still = L42PhysicsTestsLocal::WindFrom(0.01, 0.0);
	for (int32 I = 0; I < FMath::RoundToInt(20.0 * PhysicsHz); ++I) Rest.Step(PhysicsDt, Calm, Still);
	const double Pitch = Rest.GetTelemetry().Pitch * kRadToDeg, Heel = Rest.GetTelemetry().Heel * kRadToDeg;
	AddInfo(FString::Printf(TEXT("At rest: pitch %.2f deg, heel %.2f deg"), Pitch, Heel));
	TestTrue(TEXT("She floats on her lines, not by the stern or the bow"), FMath::Abs(Pitch) < 0.3);
	TestTrue(TEXT("Upright"), FMath::Abs(Heel) < 0.3);

	// The rig (rig_lagoon42, sails_lagoon42): the mast at x -0.42, the boom on the gooseneck at 4.55 m with the main's
	// tack 15 cm above it, the square head 1.59 m wide, the self-tacker on the furler and the Code 0 on the bowsprit.
	AddInfo(FString::Printf(TEXT("Mast x %.3f, masthead %.3f; boom %.3f, main %.3f to %.3f, luff x %.3f, head %.3f; jib %.1f m^2 tacked %.3f up, Code 0 %.1f m^2"),
		C.MastX, C.MastheadZ, C.BoomZ, C.MainFootZ, C.MainHeadZ, C.MainLuffX, C.MainHeadChord, C.Jib.TotalArea, C.Jib.Strips[0].ZBottom, C.Spinnaker.TotalArea));
	TestTrue(TEXT("Mast at x -0.42"), FMath::Abs(C.MastX + 0.42) < 0.005);
	TestTrue(TEXT("Air draft 20.6 m light"), FMath::Abs(C.MastheadZ + 0.117 - 20.6) < 0.01);
	TestTrue(TEXT("The gooseneck 4.55 m up"), FMath::Abs(C.BoomZ - 4.55) < 0.005);
	TestTrue(TEXT("The main's tack on the boom, 4.70 m up"), FMath::Abs(C.MainFootZ - 4.70) < 0.005);
	TestTrue(TEXT("Its luff on the track, x -0.61"), FMath::Abs(C.MainLuffX + 0.614) < 0.005);
	TestTrue(TEXT("Its square head 1.59 m"), FMath::Abs(C.MainHeadChord - 1.592) < 0.005);
	TestTrue(TEXT("Main 59 m^2"), FMath::Abs(C.MainArea - 59.0) < 0.1);
	TestTrue(TEXT("Jib 35 m^2"), FMath::Abs(C.Jib.TotalArea - 35.0) < 0.2);
	TestTrue(TEXT("Its level foot over the roof's track (3.35 m), not through the saloon"), C.Jib.Strips[0].ZBottom > 3.35 && C.Jib.Strips[0].ZBottom < 3.6);
	TestTrue(TEXT("Code 0 78 m^2"), FMath::Abs(C.Spinnaker.TotalArea - 78.0) < 0.3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingL42AppendagesTest, "SailingSim.Physics.L42Appendages", L42PhysicsTestsLocal::Flags)
bool FSailingL42AppendagesTest::RunTest(const FString& Parameters)
{
	// The keels, rudders and saildrives where the model draws them (appendages_lagoon42): each keel 2.0 m^2 down to its
	// foot, each rudder 0.47 m^2 on its stock at x -5.35, the propellers at x -3.5, 1.09 m down. In 1.25 m of water her
	// keels touch; in 1.6 m she sails on.
	const FBoatConfig C = FBoatConfig::Make(EBoatType::Lagoon42);
	int32 Keels = 0, Rudders = 0;
	for (const FFoilDef& F : C.Foils)
	{
		const double Foot = F.Params.Center.Z - 0.5 * F.Span();
		if (F.Role == EFoilRole::Keel)
		{
			++Keels;
			TestTrue(TEXT("Keel 2.0 m^2"), FMath::Abs(F.Params.Area - 1.995) < 0.02);
			TestTrue(TEXT("Keel's foot at the draft"), FMath::Abs(Foot + C.Draft) < 0.005);
		}
		if (F.Role == EFoilRole::Rudder)
		{
			++Rudders;
			TestTrue(TEXT("Rudder 0.47 m^2"), FMath::Abs(F.Params.Area - 0.475) < 0.01);
			TestTrue(TEXT("Rudder's tip 1.12 m down"), FMath::Abs(Foot + 1.12) < 0.005);
			// RudderStockToCP is how far the centre of pressure lies aft of the stock: the stock is at CP + it.
			TestTrue(TEXT("Rudder's stock at x -5.35"), FMath::Abs(F.Params.Center.X + C.RudderStockToCP + 5.35) < 0.005);
			TestTrue(TEXT("Rudder's centre of pressure 2 to 8 cm aft of its stock (balanced spade)"), C.RudderStockToCP > 0.02 && C.RudderStockToCP < 0.08);
		}
	}
	TestEqual(TEXT("Two keels"), Keels, 2);
	TestEqual(TEXT("Two rudders"), Rudders, 2);
	TestEqual(TEXT("Two saildrives"), int32(C.Engines.size()), 2);
	for (const FEngineDef& E : C.Engines)
	{
		TestTrue(TEXT("Propeller at x -3.5, 1.09 m down"), FMath::Abs(E.Position.X + 3.5) < 0.005 && FMath::Abs(E.Position.Z + 1.087) < 0.005);
		TestTrue(TEXT("Under each hull"), FMath::Abs(FMath::Abs(E.Position.Y) - 2.9) < 1e-6);
	}

	const FLakeTerrain Shoal = L42PhysicsTestsLocal::FlatLake(1.25), Deep = L42PhysicsTestsLocal::FlatLake(1.6);
	const L42PhysicsTestsLocal::FRun OnShoal = L42PhysicsTestsLocal::Sail(C, 10.0, 90.0, 20.0, &Shoal);
	const L42PhysicsTestsLocal::FRun OnDeep = L42PhysicsTestsLocal::Sail(C, 10.0, 90.0, 20.0, &Deep);
	AddInfo(FString::Printf(TEXT("1.25 m: aground %d, %.2f kn; 1.6 m: aground %d, %.2f kn"), OnShoal.bAground, OnShoal.Knots, OnDeep.bAground, OnDeep.Knots));
	TestTrue(TEXT("Her keels touch in 1.25 m"), OnShoal.bAground);
	TestFalse(TEXT("She sails on in 1.6 m"), OnDeep.bAground);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingL42PropDragTest, "SailingSim.Physics.L42PropellerDrag", L42PhysicsTestsLocal::Flags)
bool FSailingL42PropDragTest::RunTest(const FString& Parameters)
{
	// Her fixed propellers and saildrive legs drag under sail (FEngineDef::SailingDragCdA): without them she would sail
	// 8 to 12% faster in light air; no other boat has any.
	FBoatConfig With = FBoatConfig::Make(EBoatType::Lagoon42);
	FBoatConfig Without = With;
	for (FEngineDef& E : Without.Engines) E.SailingDragCdA = 0.0;
	const double A = L42PhysicsTestsLocal::Sail(With, 8.0, 90.0, 60.0).Knots, B = L42PhysicsTestsLocal::Sail(Without, 8.0, 90.0, 60.0).Knots;
	AddInfo(FString::Printf(TEXT("8 kn beam reach: %.2f kn with the propellers' drag, %.2f kn without"), A, B));
	TestTrue(TEXT("The propellers cost her speed"), A < 0.96 * B);
	TestTrue(TEXT("But not half of it"), A > 0.8 * B);
	for (int32 T = 0; T < int32(EBoatType::Count); ++T)
	{
		if (EBoatType(T) == EBoatType::Lagoon42) continue;
		for (const FEngineDef& E : FBoatConfig::Make(EBoatType(T)).Engines)
			TestEqual(FString::Printf(TEXT("%hs: no propeller drag"), BoatTypeName(EBoatType(T))), E.SailingDragCdA, 0.0);
	}
	return true;
}

#endif

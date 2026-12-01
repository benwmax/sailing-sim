// The rebuilt Hobie 16 in the physics (slice 9, docs/hobie16-10): both hulls are the model's sections, her kick-up
// rudders turn about their pins as drawn, her rig is raked as the wires set it, and her crew move aft on a fast reach.
#include "Misc/AutomationTest.h"
#include "AutoTrim.h"
#include "BoatModel.h"
#include "FixedStepper.h"
#include "LakeTerrain.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

namespace Hobie16PhysicsTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	FWindField WindFrom(double Knots, double FromDeg)
	{
		FWindParams P;
		P.SpeedKnots = Knots;
		P.FromDegrees = FromDeg;
		return FWindField(P);
	}

	/** Water `ShallowDepth` deep for X under `DeepFromX`, 5 m from there on, flat across (Y -100 to 100). */
	FLakeTerrain StepLake(double ShallowDepth, double DeepFromX)
	{
		const int Rows = 200, Cols = 100;
		std::vector<float> H(Rows * Cols);
		for (int R = 0; R < Rows; ++R)
			for (int C = 0; C < Cols; ++C)
				H[R * Cols + C] = float(-20.0 + R * 2.0 < DeepFromX ? -ShallowDepth : -5.0);
		FLakeTerrain T;
		T.InitSynthetic(Rows, Cols, 2.0, -20.0, -100.0, H);
		return T;
	}

	struct FRun { double Knots = 0.0, PitchDeg = 0.0, CrewX = 0.0, MaxKick = 0.0, EndKick = 0.0, X = 0.0; bool bAground = false, bCapsized = false; };

	/** Sails her north at TWA for Seconds with the polars' ideal trimmer and the autopilot; means over the second half. */
	FRun Sail(const FBoatConfig& Config, double Knots, double Twa, double Seconds, const FLakeTerrain* Lake = nullptr)
	{
		FBoatModel Boat(Config);
		if (Lake) Boat.SetTerrain(Lake);
		Boat.Reset(0.0, 0.0, 0.0, 3.0 * kKnot);
		const FWindField Wind = WindFrom(Knots, Twa);
		FBoatControls C;
		FAutoTrim Trim;
		Trim.Settings.bHands = false;
		FAutopilot Helm;
		Helm.TargetTWADeg = Twa;
		FRun R;
		const int32 Steps = FMath::RoundToInt(Seconds * PhysicsHz);
		double Pitch = 0.0, Speed = 0.0, CrewX = 0.0;
		int32 N = 0;
		for (int32 I = 0; I < Steps; ++I)
		{
			C = Trim.Update(Boat, C, PhysicsDt);
			C.Tiller = Helm.Update(Boat);
			Boat.Step(PhysicsDt, C, Wind);
			const FBoatTelemetry& T = Boat.GetTelemetry();
			R.bAground |= T.bAground && T.DepthUnderKeel < -0.05;
			R.bCapsized |= T.bCapsized;
			R.MaxKick = FMath::Max(R.MaxKick, T.RudderKick);
			if (I > Steps / 2)
			{
				Pitch += T.Pitch * kRadToDeg; Speed += T.SpeedThroughWater / kKnot; CrewX += Boat.GetState().CrewOffsetX; ++N;
			}
		}
		R.PitchDeg = Pitch / FMath::Max(N, 1); R.Knots = Speed / FMath::Max(N, 1); R.CrewX = CrewX / FMath::Max(N, 1);
		R.EndKick = Boat.GetTelemetry().RudderKick;
		R.X = Boat.OriginPosition().X;
		return R;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHobie16HullTest, "SailingSim.Physics.Hobie16Hull", Hobie16PhysicsTestsLocal::Flags)
bool FSailingHobie16HullTest::RunTest(const FString& Parameters)
{
	// Both hulls are the model's own sections (Hobie16HullData.inl, export_physics_hobie16.py): the card's 16 ft 7 in, the
	// two hulls' volume and centre of buoyancy from hull_hobie16, the keel 0.33 m under her design waterline. She floats
	// level on it with her crew aboard.
	const FBoatConfig C = FBoatConfig::Make(EBoatType::Hobie16);
	if (!TestEqual(TEXT("Two hulls"), int32(C.Hulls.size()), 2)) return false;
	const FHullShape& Port = C.Hulls[0];
	const FHullShape& Stbd = C.Hulls[1];
	TestTrue(TEXT("Both hulls are drawn by their sections"), Port.HasStations() && Stbd.HasStations());
	AddInfo(FString::Printf(TEXT("Hulls %.3f m long, %d stations, centres %.4f and %.4f; draft %.3f, beam %.3f"), Port.BowX - Port.SternX,
		int32(Port.Stations.size()), Port.CenterY, Stbd.CenterY, C.Draft, C.Beam));
	TestTrue(TEXT("Length 16 ft 7 in (5.04 m)"), FMath::Abs(Port.BowX - Port.SternX - 5.04) < 0.02 && FMath::Abs(C.LengthOverall - 5.04) < 0.01);
	TestTrue(TEXT("The hulls mirror each other about the centreline"), FMath::Abs(Port.CenterY + Stbd.CenterY) < 1e-9 && Stbd.CenterY > 0.9);
	TestTrue(TEXT("Beam 7 ft 11 in (2.41 m)"), FMath::Abs(C.Beam - 2.41) < 0.01);
	TestTrue(TEXT("The draft is the rudders' tips, down"), C.Draft > 0.7 && C.Draft < 0.8);
	const FBoatModel Boat(C);
	const Vec3 CB = Boat.DesignBuoyancyCentre();
	AddInfo(FString::Printf(TEXT("Canoe depth %.4f m, volume %.4f m^3, CB x %.3f z %.3f; mass %.0f kg"), Boat.HullDepth(), Boat.DesignDisplacedVolume(), CB.X, CB.Z, Boat.TotalMass()));
	TestTrue(TEXT("320 lb of boat and two crew (295 kg)"), FMath::Abs(Boat.TotalMass() - 295.0) < 1.0);
	TestTrue(TEXT("The hulls' volume is hull_hobie16's 0.295 m^3 (2%)"), FMath::Abs(Boat.DesignDisplacedVolume() / 0.295 - 1.0) < 0.02);
	TestTrue(TEXT("Their centre of buoyancy is hull_hobie16's (2 cm)"), FMath::Abs(CB.X + 0.369) < 0.02 && FMath::Abs(CB.Z + 0.090) < 0.02);
	TestTrue(TEXT("The keels sit at the model's depth (0.3305 m, 5 mm)"), FMath::Abs(Boat.HullDepth() - 0.3305) < 0.005);

	FBoatModel Rest(C);
	Rest.Reset(0.0, 0.0, 0.0, 0.0);
	FBoatControls Calm;
	const FWindField Still = Hobie16PhysicsTestsLocal::WindFrom(0.01, 0.0);
	for (int32 I = 0; I < FMath::RoundToInt(20.0 * PhysicsHz); ++I) Rest.Step(PhysicsDt, Calm, Still);
	const double Pitch = Rest.GetTelemetry().Pitch * kRadToDeg;
	AddInfo(FString::Printf(TEXT("At rest: pitch %.2f deg"), Pitch));
	TestTrue(TEXT("She floats on her lines, not by the stern or the bow"), FMath::Abs(Pitch) < 0.3);

	// The rig: the mast raked 11.6 deg aft by its wires, the sails' corners as drawn, so the main's head stands aft of its
	// tack; the class's 13.77 and 5.12 m^2.
	const double MainTackX = C.Main.Strips[0].LuffX, MainHeadX = C.Main.Strips[C.Main.NumStrips - 1].LuffX;
	AddInfo(FString::Printf(TEXT("Main %.2f m^2, luff x %.3f at the foot to %.3f at the head, boom %.3f; jib %.2f m^2; masthead %.3f"),
		C.Main.TotalArea, MainTackX, MainHeadX, C.BoomZ, C.Jib.TotalArea, C.MastheadZ));
	TestTrue(TEXT("The main as drawn (13.77 m^2)"), FMath::Abs(C.Main.TotalArea - 13.77) < 0.05);
	TestTrue(TEXT("The jib as drawn (5.12 m^2)"), FMath::Abs(C.Jib.TotalArea - 5.12) < 0.05);
	TestTrue(TEXT("The raked luff: the main's head a metre aft of its foot"), MainTackX - MainHeadX > 0.9);
	TestTrue(TEXT("Her 26 ft 6 in mast stands 8.3 m over the water"), FMath::Abs(C.MastheadZ - 8.315) < 0.02);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHobie16KickUpRudderTest, "SailingSim.Physics.Hobie16KickUpRudder", Hobie16PhysicsTestsLocal::Flags)
bool FSailingHobie16KickUpRudderTest::RunTest(const FString& Parameters)
{
	// Her rudders kick up as drawn (85 deg about their pins, rudder_hobie16.json): 0.75 m down, nearly clear of the water
	// up. In half a metre of water the hulls float (0.33 m) and the blades touch: they kick up as far as the bottom pushes
	// them, she keeps sailing and steering, and in deep water they drop back down.
	using namespace Hobie16PhysicsTestsLocal;
	const FBoatConfig C = FBoatConfig::Make(EBoatType::Hobie16);
	int32 Rudders = 0;
	for (const FFoilDef& F : C.Foils)
	{
		if (F.Role != EFoilRole::Rudder) continue;
		++Rudders;
		TestTrue(TEXT("It kicks up"), F.KickUp.size() >= 2 && F.KickUpAngle > 80.0 * kDegToRad);
		TestTrue(TEXT("Down, its tip 0.75 m under the water"), FMath::Abs(F.KickAt(0.0).TipZ + 0.748) < 0.01);
		TestTrue(TEXT("The config's rudder is the table's down"), FMath::Abs(F.Params.Area - F.KickAt(0.0).Area) < 1e-6);
		TestTrue(TEXT("Kicked up, its tip at the surface and little of it wet"), F.KickAt(1.0).TipZ > -0.06 && F.KickAt(1.0).Area < 0.05);
	}
	TestEqual(TEXT("Two rudders"), Rudders, 2);

	const FLakeTerrain Lake = StepLake(0.5, 60.0);
	const FRun R = Sail(C, 10.0, 90.0, 40.0, &Lake);
	AddInfo(FString::Printf(TEXT("0.5 m then deep: kick up to %.2f, %.2f at the end; aground %d; %.1f m sailed, %.2f kn"), R.MaxKick, R.EndKick, R.bAground, R.X, R.Knots));
	TestTrue(TEXT("The bottom kicked the blades up"), R.MaxKick > 0.2);
	TestFalse(TEXT("The rudders don't ground her"), R.bAground);
	TestTrue(TEXT("She sailed on into deep water"), R.X > 100.0);
	TestTrue(TEXT("and the blades came back down"), R.EndKick < 0.01);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHobie16CrewAftTest, "SailingSim.Physics.Hobie16CrewAft", Hobie16PhysicsTestsLocal::Flags)
bool FSailingHobie16CrewAftTest::RunTest(const FString& Parameters)
{
	// Her drawn hulls are low and fine-bowed: on a 14 kn beam reach the sails' drive presses the bows in. Her crew slide
	// back toward the rear crossbar as she speeds up, as H16 crews do, and keep her bows out; held at their upwind place
	// she sails by the bow.
	using namespace Hobie16PhysicsTestsLocal;
	const FBoatConfig C = FBoatConfig::Make(EBoatType::Hobie16);
	FBoatConfig Forward = C;
	Forward.CrewAftRange = 0.0;
	const FRun Aft = Sail(C, 14.0, 90.0, 60.0);
	const FRun Held = Sail(Forward, 14.0, 90.0, 60.0);
	AddInfo(FString::Printf(TEXT("14 kn beam reach: crew aft %.2f m, %.2f kn, %.2f deg by the bow; held forward %.2f kn, %.2f deg"),
		-Aft.CrewX, Aft.Knots, Aft.PitchDeg, Held.Knots, Held.PitchDeg));
	TestTrue(TEXT("The crew go aft on the fast reach"), Aft.CrewX < -0.5);
	TestTrue(TEXT("and keep her within 5 deg of level"), Aft.PitchDeg < 5.0);
	TestTrue(TEXT("Held forward, she sails further by the bow"), Held.PitchDeg > Aft.PitchDeg + 2.0);
	TestFalse(TEXT("Upright throughout"), Aft.bCapsized);
	return true;
}

#endif

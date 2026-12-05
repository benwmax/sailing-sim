// The bow crash kit (docs/bow-crash/): the contact strip on every hull, the order its stations meet the sea as she buries her
// bow, quiet on flat water at speed, both hulls of a catamaran, and the blows and drops each contact makes.

#include "Misc/AutomationTest.h"
#include "BoatModel.h"
#include "BowCrash.h"
#include "SailingSim.h"

using namespace Sailing;

namespace
{
	constexpr EAutomationTestFlags BowCrashFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	void FlatSea(double, double, double& H, double& Vz) { H = 0.0; Vz = 0.0; }

	/** Drops a boat bow first onto flat water: pitched 10 deg bow down, every forward station of her first hull 5 cm clear
	 *  of the sea, falling at 1.5 m/s for 1.5 s. Each frame's contacts go to OnEvent(frame, event). */
	void DropBowFirst(const FBoatModel& Model, FBowCrash& Strip, const TFunctionRef<void(int32, const FBowCrashEvent&)>& OnEvent)
	{
		Strip.Configure(Model.GetConfig(), Model.HullDepth());
		const FHullShape& Hull = Model.GetConfig().Hulls[0];
		const Quat Q = Quat::FromAxisAngle(Vec3(0.0, 1.0, 0.0), 10.0 * kDegToRad);
		double Lowest = 1e9;
		for (const FBowCrashStation& S : Strip.Stations())
		{
			if (S.bFore && S.Hull == 0) Lowest = FMath::Min(Lowest, Q.Rotate(Vec3(S.X, Hull.CenterY, Hull.BottomZ(S.X, 0.0, Model.HullDepth()))).Z);
		}
		double Z = 0.05 - Lowest;
		const double Dt = 1.0 / 60.0;
		for (int32 F = 0; F < 90; ++F)
		{
			Strip.Update(Dt, Vec3(0.0, 0.0, Z), Q, FlatSea);
			for (const FBowCrashEvent& E : Strip.Events()) OnEvent(F, E);
			Z -= 1.5 * Dt;
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowCrashDropTest, "SailingSim.Visual.BowCrash.Drop", BowCrashFlags)
bool FBowCrashDropTest::RunTest(const FString&)
{
	const FBoatModel Model(FBoatConfig::Make(EBoatType::J22));
	FBowCrash Strip;
	TMap<int32, int32> EnteredAt;   // forward station index -> first frame
	int32 Port = 0, Starboard = 0, OutwardWrong = 0;
	double Strongest = 0.0, PulseMost = 0.0;
	DropBowFirst(Model, Strip, [&](int32 F, const FBowCrashEvent& E)
	{
		if (E.Kind != EBowCrashKind::Entry || !E.bFore) return;
		(E.Side > 0.0 ? Starboard : Port) += 1;
		if (!EnteredAt.Contains(E.Index)) EnteredAt.Add(E.Index, F);
		// Thrown away from her side: the outward direction is the side's own (+Y starboard in her frame, which is the map's here).
		if (E.Outward.Y * E.Side < 0.9) ++OutwardWrong;
		Strongest = FMath::Max(Strongest, E.Strength);
		PulseMost = FMath::Max(PulseMost, Strip.SlamPulse(0));
	});
	AddInfo(FString::Printf(TEXT("J/22 dropped bow first at 1.5 m/s: %d port and %d starboard entries, %d stations, strongest %.2f, pulse %.2f"),
		Port, Starboard, EnteredAt.Num(), Strongest, PulseMost));
	TestTrue(TEXT("At least three stations a side enter"), Port >= 3 && Starboard >= 3);
	TestEqual(TEXT("Every wing is thrown outward from its side"), OutwardWrong, 0);
	// From the forefoot (the first station in) aft, they enter one after another: the splash runs aft along the bow. (The
	// stations on her raked stem's overhang, forward of the forefoot, fill in last, as a real bow buries.)
	int32 First = MAX_int32, FirstFrame = MAX_int32;
	for (const TPair<int32, int32>& P : EnteredAt) if (P.Value < FirstFrame || (P.Value == FirstFrame && P.Key < First)) { First = P.Key; FirstFrame = P.Value; }
	int32 Prev = -1, OutOfOrder = 0, Aft = 0;
	for (int32 I = First; I < 8; ++I)
	{
		if (const int32* F = EnteredAt.Find(I)) { OutOfOrder += *F < Prev; Prev = *F; ++Aft; }
	}
	TestTrue(TEXT("Three or more stations enter aft of the first"), Aft >= 3);
	TestEqual(TEXT("They enter in order from the first one aft"), OutOfOrder, 0);
	TestTrue(TEXT("The curl jumps (slam pulse past 0.5)"), PulseMost > 0.5);
	TestTrue(TEXT("A slam at 1.5 m/s is a real blow (strength past 0.1)"), Strongest > 0.1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowCrashQuietTest, "SailingSim.Visual.BowCrash.QuietFlat", BowCrashFlags)
bool FBowCrashQuietTest::RunTest(const FString&)
{
	// 6 kn upright on flat water: no slam and no slap, on the keelboat or the catamaran.
	for (const EBoatType Type : { EBoatType::J22, EBoatType::Lagoon42, EBoatType::Hobie16 })
	{
		const FBoatModel Model(FBoatConfig::Make(Type));
		FBowCrash Strip;
		Strip.Configure(Model.GetConfig(), Model.HullDepth());
		int32 Events = 0;
		for (int32 F = 0; F < 600; ++F)
		{
			Strip.Update(1.0 / 60.0, Vec3(3.09 * F / 60.0, 0.0, 0.0), Quat(), FlatSea);
			Events += int32(Strip.Events().size());
		}
		TestEqual(FString::Printf(TEXT("No contacts at 6 kn on flat water (type %d)"), int32(Type)), Events, 0);
		TestTrue(FString::Printf(TEXT("Bow in the water (type %d)"), int32(Type)), Strip.BowInWater(0));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowCrashCatTest, "SailingSim.Visual.BowCrash.BothHulls", BowCrashFlags)
bool FBowCrashCatTest::RunTest(const FString&)
{
	// The catamaran's second hull (fix-brief E): both hulls have a strip, and both bows slam.
	for (const EBoatType Type : { EBoatType::Hobie16, EBoatType::Lagoon42 })
	{
		const FBoatModel Model(FBoatConfig::Make(Type));
		FBowCrash Strip;
		int32 Hull0 = 0, Hull1 = 0;
		DropBowFirst(Model, Strip, [&](int32, const FBowCrashEvent& E)
		{
			if (E.Kind == EBowCrashKind::Entry) (E.Hull == 0 ? Hull0 : Hull1) += 1;
		});
		AddInfo(FString::Printf(TEXT("Type %d dropped bow first: %d entries on the port hull, %d on the starboard"), int32(Type), Hull0, Hull1));
		TestTrue(FString::Printf(TEXT("Both hulls slam (type %d)"), int32(Type)), Hull0 >= 4 && Hull1 >= 4);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowCrashChopTest, "SailingSim.Visual.BowCrash.Chop", BowCrashFlags)
bool FBowCrashChopTest::RunTest(const FString&)
{
	// A J/22 at 6 kn into a 1 m head sea (3.5 s), heaving and pitching after it: slams and slaps come and go, the blows on
	// the wake grid stay under the capsize work's cap, and a frame's drops (before the per-boat cap) stay near the pool's share.
	const FBoatModel Model(FBoatConfig::Make(EBoatType::J22));
	FBowCrash Strip;
	Strip.Configure(Model.GetConfig(), Model.HullDepth());
	const double Amp = 0.5, W = 2.0 * UE_DOUBLE_PI / 3.5, K = W * W / 9.81;
	int32 Events = 0, Entries = 0, Slaps = 0, MostInFrame = 0, DropsMost = 0;
	double DownMost = 0.0;
	for (int32 F = 0; F < 60 * 60; ++F)
	{
		const double T = F / 60.0, X = 3.09 * T;
		const auto Sea = [T, Amp, W, K](double PX, double, double& H, double& Vz)
		{
			H = Amp * FMath::Cos(K * PX + W * T);
			Vz = Amp * W * FMath::Sin(K * PX + W * T);
		};
		const double Phase = W * T + K * X;
		const Quat Q = Quat::FromAxisAngle(Vec3(0.0, 1.0, 0.0), -0.8 * Amp * K * FMath::Sin(Phase - 0.5));
		Strip.Update(1.0 / 60.0, Vec3(X, 0.0, 0.8 * Amp * FMath::Cos(Phase - 0.5)), Q, Sea);
		int32 Drops = 0;
		for (const FBowCrashEvent& E : Strip.Events())
		{
			++Events;
			Entries += E.Kind == EBowCrashKind::Entry;
			Slaps += E.Kind == EBowCrashKind::Slap;
			DownMost = FMath::Max(DownMost, BowCrashKickFor(E, 1.0).Down);
			Drops += BowCrashDropCount(E, 1.0, 3.09);
		}
		MostInFrame = FMath::Max(MostInFrame, int32(Strip.Events().size()));
		DropsMost = FMath::Max(DropsMost, Drops);
	}
	AddInfo(FString::Printf(TEXT("J/22, 1 m head sea, a minute: %d contacts (%d slams, %d slaps), at most %d a frame, %d drops a frame before the cap, push %.2f m/s"),
		Events, Entries, Slaps, MostInFrame, DropsMost, DownMost));
	TestTrue(TEXT("She slams in a 1 m head sea"), Entries > 10);
	TestTrue(TEXT("Her bows and sides are slapped"), Slaps > 10);
	TestTrue(TEXT("No more contacts a frame than her stations' sides"), MostInFrame <= 2 * int32(Strip.Stations().size()));
	TestTrue(TEXT("A blow pushes no harder than the capsize work's cap"), DownMost <= kBowCrashMaxDown + 1e-9);
	TestTrue(TEXT("The pool's share for the bow stays under half"), kBowCrashPoolShare < 0.5);
	TestTrue(TEXT("A frame's drops fit the High pool's share before the per-boat cap"), DropsMost < kBowCrashPoolShare * 1200.0);
	return true;
}

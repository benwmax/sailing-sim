// Bow impact timing (docs/bow-split/, BowImpact.h): a light touch throws all of its water at the contact, a hard slam part of
// it a beat later; the beat shortens as the closing speed rises and stays inside 0.05..0.3 s; a bow back from the air throws
// more; the plunge queue releases in order, holds its cap and forgets a restart; and the contact strip carries the dry spell
// and the skin point in her body frame that the delayed plunge leaves from.

#include "Misc/AutomationTest.h"
#include "BoatModel.h"
#include "BowCrash.h"
#include "BowImpact.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace BowImpactTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	void FlatSea(double, double, double& H, double& Vz) { H = 0.0; Vz = 0.0; }

	/** Drops a J/22 bow first (pitched 10 deg) from Clear metres above flat water at 1.5 m/s; each forward entry goes to OnEntry. */
	void DropFrom(double Clear, const TFunctionRef<void(const Sailing::FBowCrashEvent&, const Sailing::Vec3& Origin, const Sailing::Quat& Q)>& OnEntry)
	{
		using namespace Sailing;
		const FBoatModel Model(FBoatConfig::Make(EBoatType::J22));
		FBowCrash Strip;
		Strip.Configure(Model.GetConfig(), Model.HullDepth());
		const FHullShape& Hull = Model.GetConfig().Hulls[0];
		const Quat Q = Quat::FromAxisAngle(Vec3(0.0, 1.0, 0.0), 10.0 * kDegToRad);
		double Lowest = 1e9;
		for (const FBowCrashStation& S : Strip.Stations())
		{
			if (S.bFore && S.Hull == 0) Lowest = FMath::Min(Lowest, Q.Rotate(Vec3(S.X, Hull.CenterY, Hull.BottomZ(S.X, 0.0, Model.HullDepth()))).Z);
		}
		double Z = Clear - Lowest;
		const double Dt = 1.0 / 60.0;
		const int32 Frames = int32((Clear + 0.6) / 1.5 / Dt) + 10;
		for (int32 F = 0; F < Frames; ++F)
		{
			const Vec3 Origin(0.0, 0.0, Z);
			Strip.Update(Dt, Origin, Q, FlatSea);
			for (const FBowCrashEvent& E : Strip.Events())
			{
				if (E.Kind == EBowCrashKind::Entry && E.bFore) OnEntry(E, Origin, Q);
			}
			Z -= 1.5 * Dt;
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowImpactShareTest, "SailingSim.Visual.BowImpact.PromptShareAndDelay", BowImpactTestsLocal::Flags)
bool FBowImpactShareTest::RunTest(const FString&)
{
	using namespace Sailing;
	TestEqual(TEXT("a light touch throws all of its water at the contact"), BowImpactPromptShare(0.6), 1.0);
	TestEqual(TEXT("a 1 m/s touch still throws all of it at once"), BowImpactPromptShare(1.0), 1.0);
	TestTrue(TEXT("a 2 m/s slam throws 45% at the contact"), FMath::IsNearlyEqual(BowImpactPromptShare(2.0), 0.45, 1e-9));
	TestTrue(TEXT("and no less past it"), FMath::IsNearlyEqual(BowImpactPromptShare(3.0), 0.45, 1e-9));
	double LastShare = 2.0, LastDelay = 1.0;
	bool bShareFalls = true, bDelayFalls = true, bDelayInRange = true;
	for (double C = 0.3; C <= 3.0; C += 0.1)
	{
		const double S = BowImpactPromptShare(C), D = BowImpactDelaySeconds(C, 0.6);
		if (S > LastShare + 1e-12) bShareFalls = false;
		if (D > LastDelay + 1e-12) bDelayFalls = false;
		if (D < 0.05 - 1e-12 || D > 0.3 + 1e-12) bDelayInRange = false;
		LastShare = S;
		LastDelay = D;
	}
	TestTrue(TEXT("the share at the contact falls as the closing speed rises"), bShareFalls);
	TestTrue(TEXT("the plunge follows sooner the harder the slam"), bDelayFalls);
	TestTrue(TEXT("the plunge follows within 0.05..0.3 s"), bDelayInRange);
	TestTrue(TEXT("a wider flare takes longer to bury"), BowImpactDelaySeconds(1.5, 1.2) > BowImpactDelaySeconds(1.5, 0.4));
	AddInfo(FString::Printf(TEXT("J/22-size flare (0.6 m): plunge %.0f ms after a 1.2 m/s slam, %.0f ms after 2.5 m/s"),
		1000.0 * BowImpactDelaySeconds(1.2, 0.6), 1000.0 * BowImpactDelaySeconds(2.5, 0.6)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowImpactReentryTest, "SailingSim.Visual.BowImpact.ReentryGain", BowImpactTestsLocal::Flags)
bool FBowImpactReentryTest::RunTest(const FString&)
{
	using namespace Sailing;
	TestEqual(TEXT("a bow that only dipped throws no more"), BowImpactReentryGain(0.0), 1.0);
	TestEqual(TEXT("nor one dry a quarter second"), BowImpactReentryGain(0.25), 1.0);
	TestTrue(TEXT("one back after a second in the air throws 1.6 times"), FMath::IsNearlyEqual(BowImpactReentryGain(1.0), 1.6, 1e-9));
	TestTrue(TEXT("and no more after longer"), FMath::IsNearlyEqual(BowImpactReentryGain(5.0), 1.6, 1e-9));
	TestTrue(TEXT("half a second dry is in between"), BowImpactReentryGain(0.5) > 1.0 && BowImpactReentryGain(0.5) < 1.6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowImpactQueueTest, "SailingSim.Visual.BowImpact.Queue", BowImpactTestsLocal::Flags)
bool FBowImpactQueueTest::RunTest(const FString&)
{
	using namespace Sailing;
	FBowPlungeQueue Q;
	auto Make = [](double Release, int Count) { FBowPlunge P; P.Release = Release; P.Count = Count; return P; };
	Q.Push(Make(1.20, 3));
	Q.Push(Make(1.05, 1));
	Q.Push(Make(1.10, 2));
	TestEqual(TEXT("nothing is due before its time"), int32(Q.TakeDue(1.0).size()), 0);
	const std::vector<FBowPlunge> Due = Q.TakeDue(1.15);
	TestEqual(TEXT("two are due at 1.15 s"), int32(Due.size()), 2);
	TestTrue(TEXT("oldest release first"), Due.size() == 2 && Due[0].Count == 1 && Due[1].Count == 2);
	TestEqual(TEXT("one still waits"), Q.Num(), 1);
	TestEqual(TEXT("a due plunge leaves once"), int32(Q.TakeDue(1.16).size()), 0);
	// A restart (time running back) forgets what was waiting.
	TestEqual(TEXT("time running back forgets the queue"), int32(Q.TakeDue(0.5).size()), 0);
	TestEqual(TEXT("and nothing waits after it"), Q.Num(), 0);
	int32 Taken = 0;
	for (int32 I = 0; I < FBowPlungeQueue::kMax + 10; ++I) Taken += Q.Push(Make(9.0, 1)) ? 1 : 0;
	TestEqual(TEXT("a full queue takes no more"), Taken, int32(FBowPlungeQueue::kMax));
	Q.Reset();
	TestEqual(TEXT("reset empties it"), Q.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowImpactStripTest, "SailingSim.Visual.BowImpact.StripCarriesDrySpell", BowImpactTestsLocal::Flags)
bool FBowImpactStripTest::RunTest(const FString&)
{
	using namespace Sailing;
	// Dropped from 5 cm: the forefoot was dry only a frame or two. From 1.5 m: it was out of the water about a second.
	double DipDry = -1.0, LeapDry = -1.0, WorstPlace = 0.0;
	int32 DipN = 0, LeapN = 0;
	BowImpactTestsLocal::DropFrom(0.05, [&](const FBowCrashEvent& E, const Vec3& O, const Quat& Q)
	{
		++DipN;
		DipDry = FMath::Max(DipDry, E.DrySeconds);
		WorstPlace = FMath::Max(WorstPlace, (O + Q.Rotate(E.Body) - E.At).Length());
	});
	BowImpactTestsLocal::DropFrom(1.5, [&](const FBowCrashEvent& E, const Vec3& O, const Quat& Q)
	{
		++LeapN;
		LeapDry = FMath::Max(LeapDry, E.DrySeconds);
		WorstPlace = FMath::Max(WorstPlace, (O + Q.Rotate(E.Body) - E.At).Length());
	});
	AddInfo(FString::Printf(TEXT("dip: %d entries, longest dry %.2f s; leap: %d entries, longest dry %.2f s; body point off by %.4f m at worst"),
		DipN, DipDry, LeapN, LeapDry, WorstPlace));
	TestTrue(TEXT("both drops make forward entries"), DipN > 0 && LeapN > 0);
	TestTrue(TEXT("a dip is not a re-entry"), DipDry >= 0.0 && DipDry < 0.25);
	TestTrue(TEXT("a bow back from the air carries its dry spell"), LeapDry > 0.75);
	TestTrue(TEXT("the body point is where the contact is"), WorstPlace < 1e-6);
	return true;
}

#endif

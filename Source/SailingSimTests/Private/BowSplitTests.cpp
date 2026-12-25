#include "Misc/AutomationTest.h"
#include "BowSplit.h"

#if WITH_DEV_AUTOMATION_TESTS

// Bow split (docs/bow-split/, BowSplit.h): the Christmas V1 bow pass's numbers. Calm and the slip stay quiet, the split grows
// with speed, a buried stem and a slam, the peel starts earlier than bow wave 4's, heel favours the lee side, the slam's
// crest reaches a station aft after its delay, and the mist needs speed and apparent wind.
namespace BowSplitTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowSplitQuietTest, "SailingSim.Visual.BowSplit.Quiet", BowSplitTestsLocal::Flags)
bool FBowSplitQuietTest::RunTest(const FString&)
{
	using namespace Sailing;
	// At rest or ghosting (hull Froude under 0.08: under 1.2 kn on a J/22), even a buried stem and a full slam pulse do nothing.
	TestEqual(TEXT("no split at rest with the stem buried and slammed"), BowSplitStrength(0.0, 0.5, 1.0, 1.0), 0.0);
	TestEqual(TEXT("no split ghosting"), BowSplitStrength(0.07, 0.0, 0.0, 1.0), 0.0);
	TestEqual(TEXT("no peel at rest with a slam"), BowSplitPeel(0.05, 0.0, 1.0), 0.0);
	TestEqual(TEXT("no mist slow"), BowMistPerSecond(0.15, 20.0, 1.0), 0.0);
	TestEqual(TEXT("no mist in light apparent wind"), BowMistPerSecond(0.5, 5.0, 1.0), 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowSplitStrengthTest, "SailingSim.Visual.BowSplit.Strength", BowSplitTestsLocal::Flags)
bool FBowSplitStrengthTest::RunTest(const FString&)
{
	using namespace Sailing;
	double Last = -1.0;
	for (int32 I = 0; I <= 10; ++I)
	{
		const double Fr = 0.05 * I;
		const double S = BowSplitStrength(Fr, 0.0, 0.0, 1.0);
		TestTrue(FString::Printf(TEXT("split grows with speed (Fr %.2f: %.3f)"), Fr, S), S >= Last && S >= 0.0 && S <= 1.0);
		Last = S;
	}
	TestTrue(TEXT("a buried stem splits more"), BowSplitStrength(0.25, 0.3, 0.0, 1.0) > BowSplitStrength(0.25, 0.0, 0.0, 1.0));
	TestTrue(TEXT("a slam splits more"), BowSplitStrength(0.25, 0.0, 1.0, 1.0) > BowSplitStrength(0.25, 0.0, 0.0, 1.0));
	// The cleft: the water climbs her stem at the stem's first rows and dips outboard, gone by the sheet's aft half.
	TestTrue(TEXT("water climbs the stem"), StemCleft(0.0, 0.0) > 0.3);
	TestTrue(TEXT("a trough outboard of the stem"), StemCleft(0.0, 0.55) < -0.2);
	TestTrue(TEXT("the cleft fades aft"), FMath::Abs(StemCleft(0.6, 0.0)) < 0.01 && FMath::Abs(StemCleft(0.6, 0.55)) < 0.01);
	// The peel: none by Fr 0.24, most of the way by 0.42 (bow wave 4's started at 0.38).
	TestEqual(TEXT("no peel by Fr 0.24 without a slam"), BowSplitPeel(0.24, 1.0, 0.0), 0.0);
	TestTrue(TEXT("peeling by Fr 0.42"), BowSplitPeel(0.42, 1.0, 0.0) > 0.7);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowSplitHeelTest, "SailingSim.Visual.BowSplit.Heel", BowSplitTestsLocal::Flags)
bool FBowSplitHeelTest::RunTest(const FString&)
{
	using namespace Sailing;
	TestEqual(TEXT("upright: both sides alike"), BowSplitSideGain(true, BowSplitHeelK(0.0)), BowSplitSideGain(false, BowSplitHeelK(0.0)));
	const double K = BowSplitHeelK(FMath::DegreesToRadians(15.0));
	TestEqual(TEXT("full heel weight at 15 deg"), K, 1.0);
	TestTrue(TEXT("the lee side throws more than upright"), BowSplitSideGain(true, K) > 1.4);
	TestTrue(TEXT("the windward side less"), BowSplitSideGain(false, K) < 0.5);
	TestEqual(TEXT("heel sign does not matter"), BowSplitHeelK(0.2), BowSplitHeelK(-0.2));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBowSplitTrailTest, "SailingSim.Visual.BowSplit.SlamTrail", BowSplitTestsLocal::Flags)
bool FBowSplitTrailTest::RunTest(const FString&)
{
	using namespace Sailing;
	FSlamTrail Trail;
	// A slam at t = 1 s (pulse 1, decaying over a third of a second), sampled at 120 Hz to 2 s.
	for (int32 I = 0; I <= 240; ++I)
	{
		const double T = I / 120.0;
		Trail.Push(T, T < 1.0 ? 0.0 : FMath::Exp(-(T - 1.0) / 0.33));
	}
	// At 4 m/s a station 2 m aft sees the crest half a second later: at t = 1.5 it reads the stem's pulse at 1.0.
	const double Delay = FSlamTrail::DelayFor(2.0, 4.0);
	TestEqual(TEXT("delay is aft over speed"), Delay, 0.5);
	TestTrue(TEXT("the crest reaches 2 m aft half a second later"), Trail.TravellingAt(1.5, 2.0, 4.0) > 0.5 * Trail.TravellingAt(1.5, 0.0, 4.0) && Trail.At(1.0) > 0.9);
	TestTrue(TEXT("before it gets there the station is quiet"), Trail.TravellingAt(1.4, 2.0, 4.0) < 0.05);
	TestTrue(TEXT("it fades as it runs aft"), Trail.TravellingAt(1.0 + FSlamTrail::DelayFor(3.0, 4.0), 3.0, 4.0) < 0.6);
	// A slow boat's crest still runs off at 1.5 m/s.
	TestEqual(TEXT("slowest run-off speed"), FSlamTrail::DelayFor(3.0, 0.2), 2.0);
	// Time running back (a restart) starts afresh.
	Trail.Push(0.1, 0.0);
	TestEqual(TEXT("restart clears the trail"), Trail.At(0.1), 0.0);
	return true;
}

#endif

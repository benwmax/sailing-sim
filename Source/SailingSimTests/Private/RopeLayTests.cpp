// docs/rope-lay/ (rope realism phase 1): the rope lay's checks (RopeLayChecks.h), the same the standalone
// scripts/rope-check.sh runs.
#include "Misc/AutomationTest.h"
#include "RopeLayChecks.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags RopeFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	bool ReportRope(FAutomationTestBase& Test, const Sailing::FRopeLayCheck& Check)
	{
		for (const std::string& Line : Check.Lines) Test.AddInfo(UTF8_TO_TCHAR(Line.c_str()));
		Test.TestTrue(UTF8_TO_TCHAR(Check.Name.c_str()), Check.bPass);
		return true;
	}
}

#define ROPE_LAY_TEST(Name) \
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRopeLay##Name##Test, "SailingSim.Visual.RopeLay." #Name, RopeFlags) \
	bool FRopeLay##Name##Test::RunTest(const FString& Parameters) { return ReportRope(*this, Sailing::RopeLayChecks::Name()); }

ROPE_LAY_TEST(FreeLine)
ROPE_LAY_TEST(DrapeOverTrunk)
ROPE_LAY_TEST(NoShimmer)
ROPE_LAY_TEST(Deterministic)
ROPE_LAY_TEST(BlockTangent)
ROPE_LAY_TEST(WinchTurns)
ROPE_LAY_TEST(ManyCases)
ROPE_LAY_TEST(OverASailor)
ROPE_LAY_TEST(OverALifeline)
ROPE_LAY_TEST(Knots)

#undef ROPE_LAY_TEST

// docs/rope-sim/ (rope physics phase A): the loose rope's solver (RopeSim.h), the same checks.
#define ROPE_SIM_TEST(Name) \
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRopeSim##Name##Test, "SailingSim.Visual.RopeSim." #Name, RopeFlags) \
	bool FRopeSim##Name##Test::RunTest(const FString& Parameters) { return ReportRope(*this, Sailing::RopeLayChecks::Sim##Name()); }

ROPE_SIM_TEST(Hang)
ROPE_SIM_TEST(Swing)
ROPE_SIM_TEST(Length)
ROPE_SIM_TEST(OverCurve)
ROPE_SIM_TEST(StaysOut)
ROPE_SIM_TEST(TightSteady)
ROPE_SIM_TEST(ComesToRest)
ROPE_SIM_TEST(Trim)
ROPE_SIM_TEST(FrameRates)
ROPE_SIM_TEST(FailSafe)
ROPE_SIM_TEST(Cost)
// The loose rope layer every boat's ropes go through (RopeLoose.h).
ROPE_SIM_TEST(EndFeed)
ROPE_SIM_TEST(Field)
ROPE_SIM_TEST(LooseTack)
ROPE_SIM_TEST(LooseCaught)
ROPE_SIM_TEST(LooseFront)
ROPE_SIM_TEST(LooseSettle)
ROPE_SIM_TEST(LooseRules)
ROPE_SIM_TEST(LooseCost)

#undef ROPE_SIM_TEST

#endif

// docs/big-seas/ (storm plan O6, January): FOcean's BigSeas layout (OceanSeas.h), checked by OceanSeasChecks.h. Nothing in
// the game turns it on yet; ClassicUnchanged holds today's sea to main's numbers.
#include "Misc/AutomationTest.h"
#include "OceanSeasChecks.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

namespace
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	bool Report(FAutomationTestBase& Test, const FLongWaveCheck& Check)
	{
		for (const std::string& Line : Check.Lines) Test.AddInfo(UTF8_TO_TCHAR(Line.c_str()));
		Test.TestTrue(UTF8_TO_TCHAR(Check.Name.c_str()), Check.bPass);
		return true;
	}
}

#define BIG_SEAS_TEST(Name) \
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBigSeas##Name##Test, "SailingSim.Physics.BigSeas." #Name, Flags) \
	bool FBigSeas##Name##Test::RunTest(const FString& Parameters) { return Report(*this, OceanSeasChecks::Name()); }

BIG_SEAS_TEST(ClassicUnchanged)
BIG_SEAS_TEST(Spectrum)
BIG_SEAS_TEST(MatchesDirectSum)
BIG_SEAS_TEST(Interpolation)
BIG_SEAS_TEST(NoRepeat)
BIG_SEAS_TEST(NoTimeRepeat)
BIG_SEAS_TEST(Groups)
BIG_SEAS_TEST(Determinism)
BIG_SEAS_TEST(Depth)
BIG_SEAS_TEST(SeaTrials)
BIG_SEAS_TEST(Cost)
BIG_SEAS_TEST(Drawn)

#undef BIG_SEAS_TEST

#endif

// docs/big-seas/ (storm plan O6): FOcean's BigSeas layout (OceanSeas.h), checked by OceanSeasChecks.h. The game draws and sails
// it by default (sailing.BigSeas 1); ClassicUnchanged holds the classic sea (sailing.BigSeas 0) to its old numbers.
#include "Misc/AutomationTest.h"
#include "OceanSeasChecks.h"
#include "SailingGameMode.h"
#include "HAL/IConsoleManager.h"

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

// The release default (Bean, Dec 15 2026): big seas on, unless a run passes -SailingBigSeas=0.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBigSeasDefaultOnTest, "SailingSim.Physics.BigSeas.DefaultOn", Flags)
bool FBigSeasDefaultOnTest::RunTest(const FString& Parameters)
{
	const IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("sailing.BigSeas"));
	if (!TestNotNull(TEXT("sailing.BigSeas exists"), Var)) return false;
	// Nothing in an automation run sets it: the value is the code's default.
	TestEqual(TEXT("sailing.BigSeas is 1"), Var->GetInt(), 1);
	int32 Arg = -1;
	if (!FParse::Value(FCommandLine::Get(), TEXT("SailingBigSeas="), Arg)) TestTrue(TEXT("BigSeasOn() with no argument"), ASailingGameMode::BigSeasOn());
	return true;
}

#endif


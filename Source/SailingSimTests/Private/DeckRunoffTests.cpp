// Deck wash and runoff (docs/deck-runoff/, DeckRunoff.h): light hits and slow speeds put no sheet aboard, a hard slam half
// a sheet; heel drains it faster and gathers it to the low rail; the runoff pours by the water aboard, more over the rail
// the more she heels.

#include "Misc/AutomationTest.h"
#include "DeckRunoff.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DeckRunoffTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDeckRunoffSlamTest, "SailingSim.Visual.DeckRunoff.SlamWash", DeckRunoffTestsLocal::Flags)
bool FDeckRunoffSlamTest::RunTest(const FString&)
{
	using namespace SailingDeckRunoff;
	TestEqual(TEXT("a light hit puts no sheet aboard"), SlamWash(1.2f, 0.f, 3.f), 0.f);
	TestEqual(TEXT("hove-to she rises to them"), SlamWash(2.6f, 0.f, 1.0f), 0.f);
	TestEqual(TEXT("a stem clear of the sea throws nothing aboard"), SlamWash(2.6f, -0.1f, 3.f), 0.f);
	TestTrue(TEXT("a hard slam at speed: half a sheet"), FMath::IsNearlyEqual(SlamWash(2.6f, 0.f, 3.f), 0.5f, 1e-5f));
	TestTrue(TEXT("harder throws more"), SlamWash(2.2f, 0.f, 3.f) > SlamWash(1.8f, 0.f, 3.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDeckRunoffDrainTest, "SailingSim.Visual.DeckRunoff.Drain", DeckRunoffTestsLocal::Flags)
bool FDeckRunoffDrainTest::RunTest(const FString&)
{
	using namespace SailingDeckRunoff;
	const float Deg = 3.14159265f / 180.f;
	TestEqual(TEXT("level, the gale's drain as it was"), DrainSeconds(1.8f, 0.f), 1.8f);
	TestTrue(TEXT("heeled 20 degrees, twice as fast"), FMath::IsNearlyEqual(DrainSeconds(1.8f, 20.f * Deg), 0.9f, 1e-4f));
	TestTrue(TEXT("either way"), FMath::IsNearlyEqual(DrainSeconds(1.8f, -20.f * Deg), DrainSeconds(1.8f, 20.f * Deg), 1e-6f));
	TestEqual(TEXT("positive heel: the port rail is low"), LowSide(0.2f), -1.f);
	TestEqual(TEXT("negative heel: starboard"), LowSide(-0.2f), 1.f);
	// Over the bow, heeled 15 degrees to port's low rail: the sheet gathers to port within a second or two.
	float Side = 0.f;
	for (int32 I = 0; I < 120; ++I) Side = DrainSide(Side, 15.f * Deg, 1.f / 60.f);
	AddInfo(FString::Printf(TEXT("WashSide after 2 s at 15 deg: %.2f"), Side));
	TestTrue(TEXT("the water gathers to the low rail"), Side < -0.5f);
	float Level = 0.6f;
	for (int32 I = 0; I < 120; ++I) Level = DrainSide(Level, 0.f, 1.f / 60.f);
	TestEqual(TEXT("level, it stays where it came aboard"), Level, 0.6f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDeckRunoffRateTest, "SailingSim.Visual.DeckRunoff.Runoff", DeckRunoffTestsLocal::Flags)
bool FDeckRunoffRateTest::RunTest(const FString&)
{
	using namespace SailingDeckRunoff;
	TestEqual(TEXT("a damp deck pours nothing"), RunoffRate(0.04f), 0.f);
	TestEqual(TEXT("a full sheet pours 90 drops a second"), RunoffRate(1.f), 90.f);
	TestTrue(TEXT("more water, more runoff"), RunoffRate(0.4f) > RunoffRate(0.2f));
	TestTrue(TEXT("level, most leaves by the transom"), RailShare(0.f) < 0.5f);
	TestTrue(TEXT("heeled, most goes over the lee rail"), RailShare(0.3f) > 0.85f);
	return true;
}

#endif

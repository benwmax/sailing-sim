// Slender-hull sheets (docs/bow-split/, SlenderSheets.h): the keelboats' hulls are untouched, the Hobie's hulls are slender,
// and a slender hull's wall and sheets are lower, smaller and shorter-lived, tearing more of them into drops the faster she goes.

#include "Misc/AutomationTest.h"
#include "BoatModel.h"
#include "SlenderSheets.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace SlenderSheetsTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	float SlenderOf(Sailing::EBoatType Type)
	{
		const Sailing::FBoatConfig C = Sailing::FBoatConfig::Make(Type);
		float Most = 0.f;
		for (const Sailing::FHullShape& H : C.Hulls) Most = FMath::Max(Most, SailingSlenderSheets::Slender(H.BowX - H.SternX, H.MaxHalfBeam));
		return Most;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlenderSheetsFleetTest, "SailingSim.Visual.SlenderSheets.Fleet", SlenderSheetsTestsLocal::Flags)
bool FSlenderSheetsFleetTest::RunTest(const FString&)
{
	using namespace Sailing;
	const float J22 = SlenderSheetsTestsLocal::SlenderOf(EBoatType::J22);
	const float C22 = SlenderSheetsTestsLocal::SlenderOf(EBoatType::Catalina22);
	const float C30 = SlenderSheetsTestsLocal::SlenderOf(EBoatType::Catalina30);
	const float Hobie = SlenderSheetsTestsLocal::SlenderOf(EBoatType::Hobie16);
	AddInfo(FString::Printf(TEXT("slenderness: J/22 %.2f, Catalina 22 %.2f, Catalina 30 %.2f, Hobie 16 %.2f"), J22, C22, C30, Hobie));
	TestEqual(TEXT("the J/22's hull keeps the keelboat's sheets"), J22, 0.f);
	TestEqual(TEXT("so does the Catalina 22's"), C22, 0.f);
	TestEqual(TEXT("and the Catalina 30's"), C30, 0.f);
	TestTrue(TEXT("the Hobie's hulls are slender"), Hobie > 0.8f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSlenderSheetsShapeTest, "SailingSim.Visual.SlenderSheets.Shape", SlenderSheetsTestsLocal::Flags)
bool FSlenderSheetsShapeTest::RunTest(const FString&)
{
	using namespace SailingSlenderSheets;
	const FSheetShape Keel = ShapeFor(0.f, 6.f);
	TestTrue(TEXT("a keelboat's sheets are unchanged"), Keel.Wall == 1.f && Keel.Life == 1.f && Keel.Size == 1.f && Keel.Up == 1.f && Keel.Break == 0.f);
	const FSheetShape Slow = ShapeFor(1.f, 2.f), Fast = ShapeFor(1.f, 6.f);
	TestTrue(TEXT("a slender hull's wall is a fifth"), FMath::IsNearlyEqual(Fast.Wall, 0.2f, 1e-5f));
	TestTrue(TEXT("its sheets are smaller, lower and shorter-lived"), Fast.Size < 0.7f && Fast.Up < 0.7f && Fast.Life < 0.5f);
	TestTrue(TEXT("faster, more of them tear at once"), Fast.Break > Slow.Break && Fast.Break <= 0.7f);
	TestTrue(TEXT("but never all of them"), Fast.Break < 1.f);
	return true;
}

#endif

// The Ocean Cruiser 69 (internal id HR69) appended to the fleet (Bean, Dec 17 2026): her save id round-trips, every boat a
// save could name before her keeps its index and id, a save written before her loads unchanged, and no player-facing name
// or line carries the builder's name.
#include "Misc/AutomationTest.h"
#include "SailSave.h"
#include "SailSession.h"
#include "SailingSettings.h"
#include "BoatModel.h"
#include "UI/SailCatalog.h"

namespace HR69SaveTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	// Every boat id a save could hold before the 69, in EBoatType's order then (V1, Dec 17 2026).
	const TCHAR* const PreviousIds[] = { TEXT("J22"), TEXT("Sunfish"), TEXT("ILCA7"), TEXT("Catalina22"), TEXT("Catalina30"), TEXT("Hobie16"),
		TEXT("Corsair880"), TEXT("Lagoon42"), TEXT("Maxi"), TEXT("Bluebonnet"), TEXT("Commonwealth"), TEXT("Lacewing11") };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingSaveHR69Test, "SailingSim.Save.HR69", HR69SaveTestsLocal::Flags)
bool FSailingSaveHR69Test::RunTest(const FString&)
{
	using namespace HR69SaveTestsLocal;
	using Sailing::EBoatType;
	// Appended: the boats before her keep their indexes and ids.
	TestEqual(TEXT("One boat more than before"), int32(EBoatType::Count), int32(UE_ARRAY_COUNT(PreviousIds)) + 1);
	TestEqual(TEXT("She is the last boat"), int32(EBoatType::HR69), int32(EBoatType::Count) - 1);
	for (int32 I = 0; I < int32(UE_ARRAY_COUNT(PreviousIds)); ++I)
	{
		TestEqual(*FString::Printf(TEXT("%s keeps its index"), PreviousIds[I]), FSailSave::BoatIndex(PreviousIds[I]), I);
		TestEqual(*FString::Printf(TEXT("Index %d keeps its id"), I), FSailSave::BoatId(I), FString(PreviousIds[I]));
	}
	TestEqual(TEXT("Her id"), FSailSave::BoatId(int32(EBoatType::HR69)), FString(TEXT("HR69")));
	TestEqual(TEXT("Her index"), FSailSave::BoatIndex(TEXT("HR69")), int32(EBoatType::HR69));

	FString Message;
	// Round trip: settings and the last session name her, read back, applied, captured and written again.
	{
		FSailSave Save;
		Save.Settings.BoatId = TEXT("HR69");
		Save.bHasLast = true;
		Save.Last.BoatId = TEXT("HR69");
		FSailSave Read;
		TestEqual(TEXT("Her save reads"), int32(FSailSave::FromJson(Save.ToJson(), Read, &Message)), int32(FSailSave::EResult::Ok));
		TestEqual(TEXT("Settings boat read"), Read.Settings.BoatId, FString(TEXT("HR69")));
		TestEqual(TEXT("Last-session boat read"), Read.Last.BoatId, FString(TEXT("HR69")));
		USailingSettings* S = NewObject<USailingSettings>();
		USailSessionSave* Session = NewObject<USailSessionSave>();
		Read.Apply(*S, *Session);
		TestEqual(TEXT("Her save loads her"), S->BoatType, int32(EBoatType::HR69));
		TestTrue(TEXT("Last session kept"), Session->bHasLast);
		TestEqual(TEXT("Last session loads her"), Session->Last.Boat, int32(EBoatType::HR69));
		FSailSave Again;
		Again.Capture(*S, *Session);
		TestEqual(TEXT("Written back as HR69"), Again.Settings.BoatId, FString(TEXT("HR69")));
		TestEqual(TEXT("Last session written back as HR69"), Again.Last.BoatId, FString(TEXT("HR69")));
		FSailSave Twice;
		TestEqual(TEXT("Second round trip reads"), int32(FSailSave::FromJson(Again.ToJson(), Twice, &Message)), int32(FSailSave::EResult::Ok));
		TestEqual(TEXT("Second round trip keeps HR69"), Twice.Settings.BoatId, FString(TEXT("HR69")));
	}
	// A save from before her (each earlier boat in settings and the last session) loads the same boat and writes the same id.
	for (int32 I = 0; I < int32(UE_ARRAY_COUNT(PreviousIds)); ++I)
	{
		FSailSave Legacy;
		Legacy.Settings.BoatId = PreviousIds[I];
		Legacy.bHasLast = true;
		Legacy.Last.BoatId = PreviousIds[I];
		FSailSave Read;
		TestEqual(*FString::Printf(TEXT("Earlier save (%s) reads"), PreviousIds[I]), int32(FSailSave::FromJson(Legacy.ToJson(), Read, &Message)), int32(FSailSave::EResult::Ok));
		USailingSettings* S = NewObject<USailingSettings>();
		USailSessionSave* Session = NewObject<USailSessionSave>();
		Read.Apply(*S, *Session);
		TestEqual(*FString::Printf(TEXT("Earlier save (%s) loads its boat"), PreviousIds[I]), S->BoatType, I);
		TestEqual(*FString::Printf(TEXT("Earlier save (%s) last session"), PreviousIds[I]), Session->Last.Boat, I);
		FSailSave Again;
		Again.Capture(*S, *Session);
		TestEqual(*FString::Printf(TEXT("Earlier save (%s) written back unchanged"), PreviousIds[I]), Again.Settings.BoatId, FString(PreviousIds[I]));
	}
	// A save naming a boat this game doesn't have (a later one's) still loads, on a boat it has.
	{
		FSailSave Later;
		Later.Settings.BoatId = TEXT("Cruiser99");
		FSailSave Read;
		const FSailSave::EResult R = FSailSave::FromJson(Later.ToJson(), Read, &Message);
		TestTrue(TEXT("A later boat's save still reads"), R == FSailSave::EResult::Ok || R == FSailSave::EResult::Migrated);
		USailingSettings* S = NewObject<USailingSettings>();
		USailSessionSave* Session = NewObject<USailSessionSave>();
		Read.Apply(*S, *Session);
		TestTrue(TEXT("... on a boat of this game's"), S->BoatType >= 0 && S->BoatType < int32(EBoatType::Count));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingUIHR69NamesTest, "SailingSim.UI.HR69Names", HR69SaveTestsLocal::Flags)
bool FSailingUIHR69NamesTest::RunTest(const FString&)
{
	using Sailing::EBoatType;
	TestEqual(TEXT("Her player-facing name"), FString(UTF8_TO_TCHAR(Sailing::BoatDisplayName(EBoatType::HR69))), FString(TEXT("Ocean Cruiser 69")));
	TestEqual(TEXT("Her card"), SailCatalog::Boat(int32(EBoatType::HR69)).Name, FString(TEXT("Ocean Cruiser 69")));
	TestEqual(TEXT("Her card is hers (by type)"), SailCatalog::Boat(int32(EBoatType::HR69)).Type, int32(EBoatType::HR69));
	TestEqual(TEXT("-SailingBoat=HR69 still finds her"), USailingSettings::MatchBoatName(TEXT("HR69")), int32(EBoatType::HR69));
	// No builder's name in what the player reads about any boat.
	for (const SailCatalog::FBoat& B : SailCatalog::Boats())
	{
		for (const FString& Text : { B.Name, B.TypeLine, B.Description })
		{
			TestFalse(*FString::Printf(TEXT("%s: no builder's name"), *B.Name), Text.Contains(TEXT("Hallberg")) || Text.Contains(TEXT("Rassy")));
		}
	}
	for (int32 T = 0; T < int32(EBoatType::Count); ++T)
	{
		const FString Name = UTF8_TO_TCHAR(Sailing::BoatDisplayName(EBoatType(T)));
		TestFalse(*FString::Printf(TEXT("%s: no builder's name"), *Name), Name.Contains(TEXT("Hallberg")) || Name.Contains(TEXT("Rassy")));
	}
	return true;
}

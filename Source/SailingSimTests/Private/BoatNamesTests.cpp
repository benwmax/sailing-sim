#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "BoatModel.h"
#include "Chart.h"
#include "SailingSettings.h"
#include "UI/SailCatalog.h"

#if WITH_DEV_AUTOMATION_TESTS

// Invented names in player-facing text (docs/boat-names/; Bean, Dec 3 2026: "we do need to avoid real business / boat
// names for now"). Code names, save ids and dev arguments keep the real ones.
namespace BoatNamesTestsLocal
{
	constexpr EAutomationTestFlags NameFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** The real classes, makers and clubs the game used to name. */
	const TCHAR* const Real[] = { TEXT("J/22"), TEXT("Sunfish"), TEXT("ILCA"), TEXT("Laser"), TEXT("Catalina"), TEXT("Hobie"),
		TEXT("Corsair"), TEXT("Lagoon"), TEXT("Leopard"), TEXT("Rush Creek"), TEXT("Chandlers"), TEXT("Pleasure Pier"), TEXT("ASA "), TEXT("J-Class"),
		TEXT("J Class") };

	FString RealNameIn(const FString& Text)
	{
		for (const TCHAR* R : Real) if (Text.Contains(R, ESearchCase::CaseSensitive)) return R;
		return FString();
	}

	/** Every string a player can read in a content file: notes, conventions and id lists are for us. */
	void Walk(const TSharedPtr<FJsonValue>& V, const FString& Path, TArray<TPair<FString, FString>>& Out)
	{
		static const TSet<FString> Skip = { TEXT("notes"), TEXT("conventions"), TEXT("about"), TEXT("generated"), TEXT("boats"),
			TEXT("unlocks"), TEXT("id"), TEXT("lessons"), TEXT("schema_version") };
		if (!V.IsValid()) return;
		if (V->Type == EJson::String) { Out.Add({ Path, V->AsString() }); return; }
		if (V->Type == EJson::Array)
		{
			const TArray<TSharedPtr<FJsonValue>>& A = V->AsArray();
			for (int32 I = 0; I < A.Num(); ++I) Walk(A[I], FString::Printf(TEXT("%s[%d]"), *Path, I), Out);
			return;
		}
		if (V->Type == EJson::Object)
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& F : V->AsObject()->Values)
			{
				if (!Skip.Contains(F.Key)) Walk(F.Value, Path + TEXT(".") + F.Key, Out);
			}
		}
	}
}

// The boats' player names are invented, the catalogue shows them, and both the code names and the new names still pick a
// boat on the command line (benches and scripts pass -SailingBoat=J22, Hobie, ILCA, Catalina30, Lagoon).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingBoatNamesTest, "SailingSim.UI.BoatNames", BoatNamesTestsLocal::NameFlags)
bool FSailingBoatNamesTest::RunTest(const FString&)
{
	using namespace Sailing;
	using namespace BoatNamesTestsLocal;
	for (int32 T = 0; T < int32(EBoatType::Count); ++T)
	{
		const FString Name = UTF8_TO_TCHAR(BoatDisplayName(EBoatType(T)));
		TestTrue(FString::Printf(TEXT("%hs has a player name"), BoatTypeName(EBoatType(T))), !Name.IsEmpty() && Name != TEXT("Boat"));
		TestTrue(FString::Printf(TEXT("%s names no real class"), *Name), RealNameIn(Name).IsEmpty());
	}
	for (const SailCatalog::FBoat& B : SailCatalog::Boats())
	{
		TestEqual(FString::Printf(TEXT("The catalogue shows %s"), *B.Name), B.Name, FString(UTF8_TO_TCHAR(BoatDisplayName(EBoatType(B.Type)))));
		for (const FString& Text : { B.Name, B.TypeLine, B.Description })
		{
			const FString Found = RealNameIn(Text);
			TestTrue(FString::Printf(TEXT("%s: \"%s\" has no %s"), *B.Name, *Text, *Found), Found.IsEmpty());
		}
	}
	const TPair<const TCHAR*, EBoatType> Args[] = { { TEXT("J22"), EBoatType::J22 }, { TEXT("Sunfish"), EBoatType::Sunfish },
		{ TEXT("ILCA"), EBoatType::ILCA7 }, { TEXT("Catalina30"), EBoatType::Catalina30 }, { TEXT("Hobie"), EBoatType::Hobie16 },
		{ TEXT("Leopard45"), EBoatType::Lagoon42 }, { TEXT("Lagoon"), EBoatType::Lagoon42 }, { TEXT("Club Keelboat"), EBoatType::J22 }, { TEXT("ClubDinghy"), EBoatType::Sunfish },
		{ TEXT("Weekender"), EBoatType::Catalina22 }, { TEXT("Beach Cat"), EBoatType::Hobie16 } };
	for (const TPair<const TCHAR*, EBoatType>& A : Args)
	{
		TestEqual(FString::Printf(TEXT("-SailingBoat=%s"), A.Key), USailingSettings::MatchBoatName(A.Key), int32(A.Value));
	}
	return true;
}

// Charted names keep places and numbers and lose businesses and operator codes.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingPlaceNamesTest, "SailingSim.UI.PlaceNames", BoatNamesTestsLocal::NameFlags)
bool FSailingPlaceNamesTest::RunTest(const FString&)
{
	const TPair<const TCHAR*, const TCHAR*> Cases[] = {
		{ TEXT("Lakewood Yacht Club Channel Daybeacon 1"), TEXT("Yacht Club Channel Daybeacon 1") },
		{ TEXT("Hilton Hotel Marina Channel Range Front Light"), TEXT("Hotel Marina Channel Range Front Light") },
		{ TEXT("Texas Corinthian Yacht Club Pier Light"), TEXT("Yacht Club Pier Light") },
		{ TEXT("Watergate Marina Channel Light 11"), TEXT("Marina Channel Light 11") },
		{ TEXT("APACHE-GA-301"), TEXT("Platform") },
		{ TEXT("SD-BA-250-L-1"), TEXT("Platform") },
		{ TEXT("Fieldwood-123-3"), TEXT("Platform") },
		{ TEXT("BLACK POOL GA ST 307 L"), TEXT("Platform") },
		{ TEXT("Tour CMA CGM"), TEXT("Tower") },
		{ TEXT("Bolivar Roads Alternate Inbound Route Lighted Buoy 2"), TEXT("Bolivar Roads Alternate Inbound Route Lighted Buoy 2") },
		{ TEXT("Galveston-Freeport Cutoff Light 3"), TEXT("Galveston-Freeport Cutoff Light 3") },
		{ TEXT("Freeport Harbor Tide Station 8772471"), TEXT("Freeport Harbor Tide Station 8772471") },
		{ TEXT("Chateau d'If"), TEXT("Chateau d'If") },
	};
	for (const TPair<const TCHAR*, const TCHAR*>& C : Cases)
	{
		TestEqual(FString::Printf(TEXT("\"%s\""), C.Key), SailingChart::PlaceName(C.Key), FString(C.Value));
	}
	return true;
}

// The career, the lessons, the tips and the quiz, and every world's launch spots, name no real class, club or business.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingContentNamesTest, "SailingSim.UI.ContentNames", BoatNamesTestsLocal::NameFlags)
bool FSailingContentNamesTest::RunTest(const FString&)
{
	using namespace BoatNamesTestsLocal;
	const TCHAR* const Files[] = { TEXT("Career/career.json"), TEXT("Learning/drill-briefings.json"), TEXT("Learning/learning-tips.json"),
		TEXT("Learning/quiz-bank.json") };
	for (const TCHAR* File : Files)
	{
		FString Text;
		if (!TestTrue(FString::Printf(TEXT("%s loads"), File), FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / File)))) continue;
		TSharedPtr<FJsonValue> Root;
		if (!TestTrue(FString::Printf(TEXT("%s parses"), File), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) && Root.IsValid())) continue;
		TArray<TPair<FString, FString>> Strings;
		Walk(Root, File, Strings);
		TestTrue(FString::Printf(TEXT("%s has text"), File), Strings.Num() > 10);
		for (const TPair<FString, FString>& S : Strings)
		{
			const FString Found = RealNameIn(S.Value);
			if (!Found.IsEmpty()) AddError(FString::Printf(TEXT("%s names %s: \"%s\""), *S.Key, *Found, *S.Value));
		}
	}
	for (const SailCatalog::FWorld& W : SailCatalog::Worlds())
	{
		for (const FString& Text : { W.Name, W.Tagline, W.Description })
		{
			const FString Found = RealNameIn(Text);
			TestTrue(FString::Printf(TEXT("%s: no %s"), *W.Name, *Found), Found.IsEmpty());
		}
		for (const SailCatalog::FSpot& S : W.Spots)
		{
			const FString Found = RealNameIn(S.Name);
			TestTrue(FString::Printf(TEXT("%s: spot \"%s\" has no %s"), *W.Name, *S.Name, *Found), Found.IsEmpty());
		}
	}
	// The lake's renamed spots keep the save ids their old names made.
	const TArray<FString>& Ids = SailCatalog::SpotIds(0);
	for (const TCHAR* Id : { TEXT("rush-creek-yacht-club"), TEXT("off-rush-creek-open-water"), TEXT("chandlers-landing") })
	{
		TestTrue(FString::Printf(TEXT("Lake spot id %s kept"), Id), Ids.Contains(Id));
	}
	return true;
}

#endif

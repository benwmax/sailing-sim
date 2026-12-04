#include "Misc/AutomationTest.h"
#include "SailSession.h"
#include "SailSave.h"
#include "SailingSettings.h"
#include "SprayHaze.h"
#include "Weather.h"
#include "UI/SailCatalog.h"

// The ocean gale pack (docs/ocean-gale/, Dec 11 2026 release): the Ocean gale card on the Conditions screen (open sea only,
// the prologue's gale, held, its sea with the card's wind), saved and loaded like the other skies, and the spray haze that
// takes the horizon in a gale at sea (SprayHaze.h).

namespace OceanGaleTestsLocal
{
	constexpr EAutomationTestFlags OceanGaleFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	const FSailPreset* GaleCard()
	{
		return USailSessionSubsystem::Presets().FindByPredicate([](const FSailPreset& P) { return P.Id == FName(TEXT("OceanGale")); });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingOceanGaleCardTest, "SailingSim.UI.OceanGale.Card", OceanGaleTestsLocal::OceanGaleFlags)
bool FSailingOceanGaleCardTest::RunTest(const FString&)
{
	using namespace OceanGaleTestsLocal;
	const FSailPreset* Card = GaleCard();
	TestNotNull(TEXT("The Ocean gale card"), Card);
	if (!Card) return false;
	TestEqual(TEXT("Its name"), Card->Name, FString(TEXT("Ocean gale")));
	TestTrue(TEXT("Open sea only"), Card->bOceanOnly);
	TestTrue(TEXT("Its sky is the gale"), Card->Values.Sky == ESailSky::Gale);
	TestEqual(TEXT("It runs the prologue's gale (the mistral)"), USailSessionSubsystem::WeatherPresetFor(ESailSky::Gale), int32(ESailingWeather::Mistral));
	TestEqual(TEXT("The gale's name"), USailSessionSubsystem::SkyName(ESailSky::Gale), FString(TEXT("Gale")));
	TestTrue(TEXT("A Force 8 gale: 34 to 40 kn"), Card->Values.WindKn >= 34.f && Card->Values.WindKn <= 40.f);
	TestTrue(TEXT("Gusts over the wind"), Card->Values.GustKn > Card->Values.WindKn);
	// Onshore on the coasts it sails (from the south-east quarter to the south): the big sea comes in with it.
	TestTrue(TEXT("From the south-southeast"), Card->Values.WindFromDeg >= 135.f && Card->Values.WindFromDeg <= 200.f);

	// Ocean worlds only: not the lake; the bay, the Gulf passage, Marseille and the Texas coast are open sea (their bakes' "ocean").
	TestFalse(TEXT("Not on the lake"), USailSessionSubsystem::PresetAvailable(*Card, 0));
	TestFalse(TEXT("The lake is not open sea"), SailCatalog::IsOceanWorld(0));
	for (int32 World : { 1, 2, 3, 4 })
	{
		TestTrue(FString::Printf(TEXT("World %d is open sea"), World), SailCatalog::IsOceanWorld(World));
		TestTrue(FString::Printf(TEXT("The card on world %d"), World), USailSessionSubsystem::PresetAvailable(*Card, World));
	}
	// The other cards keep their worlds.
	for (const FSailPreset& P : USailSessionSubsystem::Presets())
	{
		if (P.bOceanOnly) continue;
		TestTrue(FString::Printf(TEXT("%s on the lake as before"), *P.Name), USailSessionSubsystem::PresetAvailable(P, 0) == !P.bGalvestonOnly);
		TestTrue(FString::Printf(TEXT("%s on Galveston Bay"), *P.Name), USailSessionSubsystem::PresetAvailable(P, 1));
	}

	// The sliders show the card's wind as it is (never clamped to the lake's 30 kn); the lake keeps its tops.
	TestEqual(TEXT("Lake wind top"), USailSessionSubsystem::WindMaxKn(0), 30.f);
	TestEqual(TEXT("Lake gust top"), USailSessionSubsystem::GustMaxKn(0), 40.f);
	for (int32 World : { 1, 3, 4 })
	{
		TestTrue(TEXT("The sea's wind slider holds the card's wind"), USailSessionSubsystem::WindMaxKn(World) >= Card->Values.WindKn);
		TestTrue(TEXT("The sea's gust slider holds the card's gusts"), USailSessionSubsystem::GustMaxKn(World) >= Card->Values.GustKn);
		FSailConditions K;
		USailSessionSubsystem::ApplyPreset(K, *Card);
		TestFalse(TEXT("On the sea the gale is left as it is"), USailSessionSubsystem::FitConditionsToWorld(K, World));
		TestTrue(TEXT("... still the gale"), K.Sky == ESailSky::Gale && K.WindKn == Card->Values.WindKn && K.GustKn == Card->Values.GustKn);
	}
	// A gale carried to the lake goes back to the lesson day, the lake level kept.
	{
		FSailConditions K;
		K.LakeLevelFt = -1.5f;
		USailSessionSubsystem::ApplyPreset(K, *Card);
		TestTrue(TEXT("Fitted to the lake"), USailSessionSubsystem::FitConditionsToWorld(K, 0));
		TestTrue(TEXT("... the lesson day's sky"), K.Sky == USailSessionSubsystem::Presets()[0].Values.Sky);
		TestEqual(TEXT("... its wind"), K.WindKn, USailSessionSubsystem::Presets()[0].Values.WindKn);
		TestEqual(TEXT("... the lake level kept"), K.LakeLevelFt, -1.5f);
		// The Gale sky without the card (picked on the sky row), on the lake: the same.
		K.Sky = ESailSky::Gale;
		TestTrue(TEXT("Gale sky on the lake: fitted"), USailSessionSubsystem::FitConditionsToWorld(K, 0));
		TestFalse(TEXT("... no gale"), K.Sky == ESailSky::Gale);
		// Lake conditions are left alone.
		FSailConditions Lake;
		USailSessionSubsystem::ApplyPreset(Lake, USailSessionSubsystem::Presets()[1]);
		TestFalse(TEXT("The July storm on the lake: unchanged"), USailSessionSubsystem::FitConditionsToWorld(Lake, 0));
	}
	// A session started on the sea runs the mistral's weather.
	{
		FSailSessionConfig S = USailSessionSubsystem::MakeDefault();
		S.World = 4;
		USailSessionSubsystem::ApplyPreset(S.Conditions, *Card);
		USailingSettings* Settings = USailingSettings::Get();
		const ESailingWeather Was = Settings->WeatherPreset;
		const int32 WasWorld = Settings->World, WasSpot = Settings->LaunchSpot, WasBoat = Settings->BoatType;
		USailSessionSubsystem::ApplyToSettings(S);
		TestTrue(TEXT("Texas coast: the mistral's gale"), Settings->WeatherPreset == ESailingWeather::Mistral);
		Settings->WeatherPreset = Was; Settings->World = WasWorld; Settings->LaunchSpot = WasSpot; Settings->BoatType = WasBoat;
	}

	// "What to expect" says plainly what it does to a small boat, and what to do first.
	const FString Expect = SailCatalog::Expect(Card->Values.WindKn, Card->Values.GustKn, int32(ESailSky::Gale), 13.f, 11, 15, 0, 4);
	TestTrue(TEXT("Expect: big waves"), Expect.Contains(TEXT("waves of 3 to 4 m")));
	TestTrue(TEXT("Expect: capsize"), Expect.Contains(TEXT("capsize")));
	TestTrue(TEXT("Expect: reef, in plain words"), Expect.Contains(TEXT("reef (make the sail smaller)")));
	TestFalse(TEXT("Expect: not the thunderstorm's line"), Expect.Contains(TEXT("thunderstorm")));
	TestEqual(TEXT("Loading look: Grey"), FString(SailCatalog::LoadingLookName(SailCatalog::LoadingLook(Card->Values, 4))), FString(TEXT("Grey")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingOceanGaleSaveTest, "SailingSim.Save.OceanGale", OceanGaleTestsLocal::OceanGaleFlags)
bool FSailingOceanGaleSaveTest::RunTest(const FString&)
{
	using namespace OceanGaleTestsLocal;
	const FSailPreset* Card = GaleCard();
	TestNotNull(TEXT("The Ocean gale card"), Card);
	if (!Card) return false;
	// A last session on the Texas coast in the gale: written by id, read back to the gale.
	USailingSettings* Old = NewObject<USailingSettings>();
	USailSessionSave* OldSession = NewObject<USailSessionSave>();
	OldSession->bHasLast = true;
	OldSession->Last.World = 4;
	USailSessionSubsystem::ApplyPreset(OldSession->Last.Conditions, *Card);
	FSailSave Save;
	Save.Capture(*Old, *OldSession);
	const FString Text = Save.ToJson();
	TestTrue(TEXT("The sky is written by name"), Text.Contains(TEXT("\"Gale\"")));
	TestTrue(TEXT("The card by id"), Text.Contains(TEXT("\"OceanGale\"")));
	FSailSave Read;
	TestEqual(TEXT("Reads back"), int32(FSailSave::FromJson(Text, Read)), int32(FSailSave::EResult::Ok));
	USailingSettings* New = NewObject<USailingSettings>();
	USailSessionSave* NewSession = NewObject<USailSessionSave>();
	Read.Apply(*New, *NewSession);
	TestTrue(TEXT("Last sky: the gale"), NewSession->Last.Conditions.Sky == ESailSky::Gale);
	TestEqual(TEXT("Last card"), NewSession->Last.Conditions.PresetId, FName(TEXT("OceanGale")));
	TestEqual(TEXT("Last wind"), NewSession->Last.Conditions.WindKn, Card->Values.WindKn);
	TestEqual(TEXT("Last gusts"), NewSession->Last.Conditions.GustKn, Card->Values.GustKn);

	// An older save (every sky it can hold, before the gale existed) loads unchanged: the new value is at the end of the enum
	// and the file names skies, so nothing moves.
	for (ESailSky Sky : { ESailSky::Clear, ESailSky::Fair, ESailSky::Overcast, ESailSky::Storms, ESailSky::Fog, ESailSky::Rain })
	{
		USailSessionSave* Before = NewObject<USailSessionSave>();
		Before->bHasLast = true;
		Before->Last.World = 0;
		Before->Last.Conditions.Sky = Sky;
		FSailSave B;
		B.Capture(*Old, *Before);
		FSailSave BRead;
		FSailSave::FromJson(B.ToJson(), BRead);
		USailSessionSave* After = NewObject<USailSessionSave>();
		BRead.Apply(*New, *After);
		TestTrue(FString::Printf(TEXT("Sky %s loads as it was"), *USailSessionSubsystem::SkyName(Sky)), After->Last.Conditions.Sky == Sky);
	}
	TestEqual(TEXT("The old values keep their numbers"), int32(ESailSky::Rain), 5);
	TestEqual(TEXT("The gale is after them"), int32(ESailSky::Gale), 6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingOceanGaleWeatherTest, "SailingSim.UI.OceanGale.Weather", OceanGaleTestsLocal::OceanGaleFlags)
bool FSailingOceanGaleWeatherTest::RunTest(const FString&)
{
	// What the game mode does for the card (ApplyWeatherSettings): the mistral with the card's direction as its prevailing
	// wind, and the clearing never cued. The squall line still comes through; the gale and its sea hold, from the card's way.
	using namespace Sailing;
	FWeatherSystem Gale;
	Gale.Configure(EWeatherPreset::Mistral, 1, 13.0, 0.0, 0.0);
	Gale.SetPrevailingFrom(160.0);
	Gale.CueClearing(1.0e18);
	const FWeatherState Start = Gale.Evaluate(10.0);
	TestEqual(TEXT("Wind from the card's way"), Start.Wind.FromDegrees, 160.0, 1e-9);
	TestEqual(TEXT("Its sea from the same way"), Start.SwellFromDeg, 160.0, 1e-9);
	TestTrue(TEXT("A big sea"), Start.WindSeaHsM >= 3.0);
	const FWeatherState Late = Gale.Evaluate(1800.0);
	TestEqual(TEXT("Half an hour on: not clearing"), Late.StormClearing, 0.0, 1e-9);
	TestEqual(TEXT("... the gale's full wind (no easing)"), Late.Wind.SpeedKnots, FWeatherSystem::kMistralKnots, 1e-6);
	TestTrue(TEXT("... the gale's air, not the cleared 25 km"), Late.VisibilityKm < 10.0);
	// The uncued mistral (the classic switch) clears after its squall.
	FWeatherSystem Classic;
	Classic.Configure(EWeatherPreset::Mistral, 1, 13.0, 0.0, 0.0);
	const FWeatherState ClassicLate = Classic.Evaluate(1800.0);
	TestTrue(TEXT("Classic: cleared by then"), ClassicLate.StormClearing > 0.99);
	TestEqual(TEXT("Classic: from the mistral's own way"), ClassicLate.Wind.FromDegrees, FWeatherSystem::kMistralFromDeg, 1e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingSprayHazeTest, "SailingSim.Visual.SprayHaze", OceanGaleTestsLocal::OceanGaleFlags)
bool FSailingSprayHazeTest::RunTest(const FString&)
{
	using namespace SailingSprayHaze;
	// Nothing below the onset (every lake and bay breeze, the lake storm's mean wind).
	for (double Kn : { 0.0, 10.0, 20.0, 29.9 }) TestEqual(FString::Printf(TEXT("No limit at %.1f kn"), Kn), VisibilityKm(Kn), NoLimitKm);
	TestEqual(TEXT("NaN wind: no limit"), VisibilityKm(std::numeric_limits<double>::quiet_NaN()), NoLimitKm);
	// At the onset it allows more than any weather's visibility short of a clear mistral's 60 km: no step in the horizon.
	TestTrue(TEXT("30 kn: nothing yet a storm or gale would see"), VisibilityKm(30.0) >= 25.0);
	// The starting numbers (to tune against stills): about 4 km at 35 kn, 2 km at 40, 1 km at Force 10, 300 m at hurricane force.
	TestEqual(TEXT("35 kn"), VisibilityKm(35.0), 4.0, 1e-9);
	TestEqual(TEXT("40 kn"), VisibilityKm(40.0), 2.0, 1e-9);
	TestEqual(TEXT("48 kn"), VisibilityKm(48.0), 1.0, 1e-9);
	TestEqual(TEXT("64 kn and up"), VisibilityKm(80.0), 0.3, 1e-9);
	// Marks and boats a mile off stay in sight below about 40 kn.
	TestTrue(TEXT("Under 40 kn: over a mile and a half"), VisibilityKm(39.0) > 2.0);
	// Never rising with the wind.
	double Last = VisibilityKm(30.0);
	for (double Kn = 30.25; Kn <= 70.0; Kn += 0.25)
	{
		const double V = VisibilityKm(Kn);
		if (V > Last + 1e-12) { AddError(FString::Printf(TEXT("Visibility rises at %.2f kn"), Kn)); break; }
		Last = V;
	}
	// Applied: the thicker wins; the lake and the classic switch keep the weather's own; a clearer sky is capped.
	TestEqual(TEXT("Rain thicker than spray: rain's"), Apply(0.8, 35.0, true, false), 0.8, 1e-9);
	TestEqual(TEXT("Spray thicker: spray's"), Apply(6.5, 35.0, true, false), 4.0, 1e-9);
	TestEqual(TEXT("On the lake: the weather's"), Apply(6.5, 35.0, false, false), 6.5, 1e-9);
	TestEqual(TEXT("Classic: the weather's"), Apply(6.5, 35.0, true, true), 6.5, 1e-9);
	TestEqual(TEXT("A breeze at sea: the weather's"), Apply(25.0, 18.0, true, false), 25.0, 1e-9);
	return true;
}

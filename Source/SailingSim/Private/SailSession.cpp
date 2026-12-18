#include "SailSession.h"
#include "SailingSettings.h"
#include "SailSave.h"
#include "UI/SailCatalog.h"
#include "BoatModel.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"

USailSessionSubsystem* USailSessionSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	return GI ? GI->GetSubsystem<USailSessionSubsystem>() : nullptr;
}

void USailSessionSave::Commit()
{
	if (USailingSettings::IgnoresSavedChoices()) return;   // a measuring run keeps the player's Continue
	SaveConfig();
	SailSaveStore::Commit();
}

void USailSessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	SailSaveStore::LoadOnce();
}

const TArray<FSailPreset>& USailSessionSubsystem::Presets()
{
	// The spec's presets (Inputs/g4/ui-spec.md 2.5). Directions are where the wind blows from, true.
	static TArray<FSailPreset> P = []
	{
		TArray<FSailPreset> Out;
		auto Add = [&Out](const TCHAR* Id, const TCHAR* Name, const TCHAR* Summary, float From, float Kn, float Gust, ESailSky Sky, float Hour,
			int32 Month, int32 Day, float Temp, bool bGalveston)
		{
			FSailPreset S;
			S.Id = Id; S.Name = Name; S.Summary = Summary; S.bGalvestonOnly = bGalveston;
			S.Values.WindFromDeg = From; S.Values.WindKn = Kn; S.Values.GustKn = Gust; S.Values.Sky = Sky; S.Values.LocalHour = Hour;
			S.Values.Month = Month; S.Values.Day = Day; S.Values.AirTempF = Temp; S.Values.PresetId = Id;
			Out.Add(S);
		};
		Add(TEXT("Lesson"), TEXT("Lesson day"), TEXT("10 kn S · fair · 10:00"), 180.f, 10.f, 13.f, ESailSky::Fair, 10.f, 4, 18, 74.f, false);
		Add(TEXT("July"), TEXT("July afternoon storm"), TEXT("12 kn SSE · storm arriving in minutes"), 157.5f, 12.f, 20.f, ESailSky::Storms, 14.5f, 7, 15, 98.f, false);
		Add(TEXT("Glassy"), TEXT("Glassy morning"), TEXT("2 kn · clear, haze · 07:30"), 120.f, 2.f, 4.f, ESailSky::Clear, 7.5f, 8, 9, 79.f, false);
		Add(TEXT("Norther"), TEXT("Blue norther"), TEXT("20 kn N · overcast · cold"), 0.f, 20.f, 28.f, ESailSky::Overcast, 11.f, 11, 22, 48.f, false);
		Add(TEXT("SeaBreeze"), TEXT("Bay sea breeze"), TEXT("14 kn SE · fair · 15:00"), 140.f, 14.f, 18.f, ESailSky::Fair, 15.f, 6, 20, 88.f, true);
		// docs/rain-hits/ (Bean, Dec 8 2026: rain hits on the water "especially when the weather is rainy but not stormy"):
		// two quiet wet days. Light rain on near-calm water is where each drop's rings show; steady rain in a light breeze is
		// the fizzing grey lake. Both run the Rain preset at their own rate (RainRateFor).
		Add(TEXT("LightRain"), TEXT("Light rain"), TEXT("3 kn SW · light rain · rings on the water"), 225.f, 3.f, 5.f, ESailSky::LightRain, 9.f, 4, 6, 62.f, false);
		Add(TEXT("SteadyRain"), TEXT("Steady rain"), TEXT("7 kn E · steady rain · grey and wet"), 90.f, 7.f, 10.f, ESailSky::SteadyRain, 11.f, 5, 12, 66.f, false);
		// docs/ocean-gale/ (Bean, Dec 4 2026: "let users turn this storm on on the ocean like they can other weather
		// settings"): the prologue's gale (EWeatherPreset::Mistral, a 3.5 m sea and its squall line), open sea only. A Force 8
		// gale is 34 to 40 kn: 35 gusting 45. From the south-southeast, onshore on the Texas coast and on Marseille's (a wind
		// off the land shuts the ocean mask and the big sea never comes: docs/gulf-swell/).
		Add(TEXT("OceanGale"), TEXT("Ocean gale"), TEXT("35 kn SSE · gusts 45 · big seas"), 160.f, 35.f, 45.f, ESailSky::Gale, 13.f, 11, 15, 64.f, false);
		Out.Last().bOceanOnly = true;
		// docs/waterspouts/ (Bean, Dec 4 2026: "also water spouts"): a warm, light day at sea under building cumulus, where
		// fair-weather waterspouts form under the cloud line offshore, drift with it and die within a quarter of an hour.
		// Open sea only (a spout needs warm water and a long fetch under the cloud); the sky is ESailSky::Waterspouts.
		Add(TEXT("Waterspout"), TEXT("Waterspout day"), TEXT("10 kn ESE · warm · spouts offshore"), 110.f, 10.f, 14.f, ESailSky::Waterspouts, 11.5f, 8, 20, 90.f, false);
		Out.Last().bOceanOnly = true;
		// docs/hurricane/ (Bean, Dec 4 2026: "a then b": free weather on the open sea first, outer bands Force 9-10, switchable
		// like the other weather): a hurricane offshore, its outer bands on the boat. The wind is the start's (the storm is put
		// so she has it: FHurricane::PlaceForWind), from the east-southeast (onshore on the Texas coast: the storm's centre lies
		// to the southwest in the Gulf); the gusts are the storm's own (about 1.25 times), the slider's only say so. September,
		// the season's peak, in the warm tropical air.
		Add(TEXT("Hurricane"), TEXT("Hurricane"), TEXT("45 kn ESE · outer rain bands · very big seas"), 115.f, 45.f, 56.f, ESailSky::Hurricane, 13.f, 9, 10, 82.f, false);
		Out.Last().bOceanOnly = true;
		// "Live from today": no station history is bundled, so it is today's date at the hour with a Texas climatological
		// breeze for the month (the summary says so).
		const FDateTime Now = FDateTime::Now();
		static const float MonthWind[12] = { 11, 12, 13, 13, 11, 10, 9, 8, 9, 10, 11, 11 };
		static const float MonthTemp[12] = { 55, 60, 68, 76, 83, 91, 95, 95, 88, 78, 66, 57 };
		Add(TEXT("Today"), TEXT("Live from today"), TEXT("Today's date · average breeze for the month"), Now.GetMonth() >= 10 || Now.GetMonth() <= 3 ? 0.f : 170.f,
			MonthWind[Now.GetMonth() - 1], MonthWind[Now.GetMonth() - 1] + 5.f, ESailSky::Fair, FMath::Clamp(float(Now.GetHour()) + Now.GetMinute() / 60.f, 7.f, 19.f),
			Now.GetMonth(), Now.GetDay(), MonthTemp[Now.GetMonth() - 1], false);
		return Out;
	}();
	return P;
}

void USailSessionSubsystem::ApplyPreset(FSailConditions& Conditions, const FSailPreset& Preset)
{
	const float Level = Conditions.LakeLevelFt;   // the lake level is the player's, not the weather's
	Conditions = Preset.Values;
	Conditions.LakeLevelFt = Level;
}

FSailSessionConfig USailSessionSubsystem::MakeDefault()
{
	FSailSessionConfig C;
	const USailSessionSave* Save = USailSessionSave::Get();
	C.World = Save->bHasLast ? Save->Last.World : USailingSettings::Get()->World;
	if (C.World == 2) C.World = 1;   // the Gulf passage is Galveston's Passage mode
	// The last session's spot and boat (the save file's), on the conditions of a lesson day.
	C.Boat = Save->bHasLast ? Save->Last.Boat : 0;
	C.LaunchSpot = Save->bHasLast && Save->Last.World == C.World ? Save->Last.LaunchSpot : 0;
	ApplyPreset(C.Conditions, Presets()[0]);
	C.bFreeSail = USailingSettings::Get()->IsFreeSailChoice();
	// The player's own difficulty, as MakeLesson takes it: the config's default (Easy) used to stand, so Title > Sail
	// preselected Easy on the Mode screen and cast off saved it over a Realistic player's choice (PC, Dec 17 2026).
	C.bEasy = USailingSettings::Get()->Difficulty == ESailingDifficulty::Easy;
	return C;
}

FSailSessionConfig USailSessionSubsystem::LastSessionFor(const FSailSessionConfig& Active)
{
	// Continue sails the same place freely, not the scene again; #599: except the first job, which it resumes until it is
	// done (the title's Continue checks: SSailFrontEnd::ResumesFirstJob).
	FSailSessionConfig Last = Active;
	if (Last.SceneId != TEXT("first-job")) Last.SceneId.Reset();
	return Last;
}

FSailSessionConfig USailSessionSubsystem::MakeLesson(const FString& WorldId, const FString& BoatId, int32 DrillIndex, const FString& PresetId, int32 Traffic)
{
	FSailSessionConfig C = MakeDefault();   // the lesson-day conditions, unless the lesson names others
	for (const FSailPreset& P : Presets()) if (P.Id == FName(*PresetId)) ApplyPreset(C.Conditions, P);
	C.World = FMath::Max(FSailSave::WorldIndex(WorldId), 0);
	C.LaunchSpot = 0;
	C.Boat = FMath::Max(FSailSave::BoatIndex(BoatId), 0);
	C.Mode = ESailMode::Drill;
	C.DrillIndex = DrillIndex;
	C.Traffic = FMath::Clamp(Traffic, 0, 2);
	C.bLearningMode = true;
	C.bLearningTips = true;
	C.bEasy = USailingSettings::Get()->Difficulty == ESailingDifficulty::Easy;
	C.bFreeSail = false;
	return C;
}

int32 USailSessionSubsystem::WeatherPresetFor(ESailSky Sky)
{
	// Sailing::EWeatherPreset: CalmMorning, AfternoonBreeze, Overcast, Rain, Thunderstorm, RandomDay. Fog has no preset of its
	// own yet: it runs as overcast (the low, grey sky without rain).
	switch (Sky)
	{
	case ESailSky::Clear: return 0;
	case ESailSky::Fair: return 1;
	case ESailSky::Storms: return 4;
	case ESailSky::Rain: return 3;     // steady rain from the start (the storm's rain only comes with its front)
	case ESailSky::LightRain:          // docs/rain-hits/: the same preset at a gentler rate (RainRateFor)
	case ESailSky::SteadyRain: return 3;
	case ESailSky::Gale: return int32(ESailingWeather::Mistral);   // docs/ocean-gale/: the prologue's gale, held
	case ESailSky::Waterspouts: return 1;   // docs/waterspouts/: the fair cumulus afternoon, with spouts under its cloud line
	case ESailSky::Hurricane: return int32(ESailingWeather::Hurricane);   // docs/hurricane/
	default: return 2;
	}
}

FString USailSessionSubsystem::SkyName(ESailSky Sky)
{
	static const TCHAR* Names[] = { TEXT("Clear"), TEXT("Fair"), TEXT("Overcast"), TEXT("Storms"), TEXT("Fog"), TEXT("Rain"), TEXT("Gale"), TEXT("Waterspouts"), TEXT("Light rain"), TEXT("Steady rain"), TEXT("Hurricane") };
	return Names[FMath::Clamp(int32(Sky), 0, int32(UE_ARRAY_COUNT(Names)) - 1)];
}

double USailSessionSubsystem::RainRateFor(ESailSky Sky)
{
	return Sky == ESailSky::LightRain ? 1.5 : Sky == ESailSky::SteadyRain ? 5.0 : -1.0;
}

bool USailSessionSubsystem::PresetAvailable(const FSailPreset& Preset, int32 World)
{
	if (Preset.bGalvestonOnly && World != 1) return false;
	if (Preset.bOceanOnly && !SailCatalog::IsOceanWorld(World)) return false;
	return true;
}

float USailSessionSubsystem::WindMaxKn(int32 World)
{
	return SailCatalog::IsOceanWorld(World) ? 60.f : 30.f;
}

float USailSessionSubsystem::GustMaxKn(int32 World)
{
	return SailCatalog::IsOceanWorld(World) ? 75.f : 40.f;
}

bool USailSessionSubsystem::IsOceanOnlySky(ESailSky Sky)
{
	return Sky == ESailSky::Gale || Sky == ESailSky::Waterspouts || Sky == ESailSky::Hurricane;
}

bool USailSessionSubsystem::FitConditionsToWorld(FSailConditions& Conditions, int32 World)
{
	bool bChanged = false;
	if (IsOceanOnlySky(Conditions.Sky) && !SailCatalog::IsOceanWorld(World))
	{
		ApplyPreset(Conditions, Presets()[0]);
		bChanged = true;
	}
	const float WindTop = WindMaxKn(World), GustTop = GustMaxKn(World);
	if (Conditions.WindKn > WindTop) { Conditions.WindKn = WindTop; bChanged = true; }
	if (Conditions.GustKn > GustTop) { Conditions.GustKn = GustTop; bChanged = true; }
	if (Conditions.GustKn < Conditions.WindKn) { Conditions.GustKn = Conditions.WindKn; bChanged = true; }
	return bChanged;
}

FString USailSessionSubsystem::ModeName(ESailMode Mode)
{
	static const TCHAR* Names[] = { TEXT("Free sail"), TEXT("Drills"), TEXT("Race"), TEXT("Passage") };
	return Names[FMath::Clamp(int32(Mode), 0, 3)];
}

FString USailSessionSubsystem::CompassPoint(float Degrees)
{
	static const TCHAR* P[] = { TEXT("N"), TEXT("NNE"), TEXT("NE"), TEXT("ENE"), TEXT("E"), TEXT("ESE"), TEXT("SE"), TEXT("SSE"),
		TEXT("S"), TEXT("SSW"), TEXT("SW"), TEXT("WSW"), TEXT("W"), TEXT("WNW"), TEXT("NW"), TEXT("NNW") };
	const int32 I = FMath::RoundToInt(FMath::Fmod(FMath::Fmod(Degrees, 360.f) + 360.f, 360.f) / 22.5f) % 16;
	return P[I];
}

int32 USailSessionSubsystem::PassageWorld(int32 World)
{
	return World == 3 || World == 5 ? World : 2;
}

int32 USailSessionSubsystem::PassageStartSpot(int32 World, int32 ChosenSpot)
{
	if (World == 5) return 0; // off Fowey Rocks
	if (World != 3) return ChosenSpot;
	// Marseille: the passage's first waypoint is the Vieux-Port entrance; start on its launch spot, outbound.
	const TArray<SailCatalog::FSpot>& Spots = SailCatalog::Spots(3);
	const int32 I = Spots.IndexOfByPredicate([](const SailCatalog::FSpot& S) { return S.Name.StartsWith(TEXT("Vieux-Port entrance")); });
	return I != INDEX_NONE ? I : ChosenSpot;
}

void USailSessionSubsystem::ApplyToSettings(const FSailSessionConfig& Config)
{
	USailingSettings* S = USailingSettings::Get();
	// Passage mode on Galveston sails the Gulf world (the passage to Freeport); on Marseille its own passage to Cassis.
	S->World = Config.Mode == ESailMode::Passage ? PassageWorld(Config.World) : Config.World;
	S->LaunchSpot = Config.Mode == ESailMode::Passage ? PassageStartSpot(Config.World, Config.LaunchSpot) : Config.LaunchSpot;
	// A boat pulled from the game (SailCatalog::IsWithdrawnBoat: the Lagoon until her remodel) in a saved or carried-over
	// session sails as the J/22.
	S->BoatType = SailCatalog::IsWithdrawnBoat(Config.Boat) ? int32(Sailing::EBoatType::J22) : Config.Boat;
	S->WeatherPreset = ESailingWeather(WeatherPresetFor(Config.Conditions.Sky));
	S->StartHour = FMath::Clamp(Config.Conditions.LocalHour, 5.f, 22.f);
	S->TrafficLevel = FMath::Clamp(Config.Traffic, 0, 2);
	S->Difficulty = Config.bEasy ? ESailingDifficulty::Easy : ESailingDifficulty::Realistic;
	S->bLearningMode = Config.bLearningMode;
	// Bean, Nov 7: the session sails in its own mode (a lesson as Career, medals count) but never writes the player's
	// Free Sail choice; the title clears the run's mode (USailingSettings::RunFreeSail).
	S->RunFreeSail = Config.bFreeSail ? 1 : 0;
	S->Save();
}

void USailSessionSubsystem::TravelBehindMenus(const FSailSessionConfig& InPending, int32 Resume, UObject* WorldContext)
{
	Pending = InPending;
	bHasPending = true;
	MenuResumeScreen = Resume;
	// Only the place: the rest of the choices stay in Pending until Cast off (nothing is saved).
	USailingSettings* S = USailingSettings::Get();
	S->World = InPending.World;
	S->LaunchSpot = InPending.LaunchSpot;
	if (WorldContext) UGameplayStatics::OpenLevel(WorldContext, FName(*UGameplayStatics::GetCurrentLevelName(WorldContext)));
}

void USailSessionSubsystem::ResetForRun()
{
	Pending = FSailSessionConfig();
	bHasPending = false;
	MenuResumeScreen = -1;
	Active = FSailSessionConfig();
	bHasActive = false;
	bStarted = false;
	UIScript.Reset();
	bUIScriptRead = false;
}

void USailSessionSubsystem::StartSession(const FSailSessionConfig& Config, UObject* WorldContext)
{
	Active = Config;
	// docs/ocean-gale/: never a gale on the lake (a session saved on the sea, then started on the lake).
	FitConditionsToWorld(Active.Conditions, Active.Mode == ESailMode::Passage ? PassageWorld(Active.World) : Active.World);
	Active.SavedAt = FDateTime::Now();
	bHasActive = true;
	bHasPending = false;
	MenuResumeScreen = -1;
	bStarted = false;
	USailSessionSave* Save = USailSessionSave::Get();
	Save->bHasLast = true;
	Save->Last = LastSessionFor(Active);
	Save->Commit();
	ApplyToSettings(Active);
	if (WorldContext)
	{
		UGameplayStatics::OpenLevel(WorldContext, FName(*UGameplayStatics::GetCurrentLevelName(WorldContext)));
	}
}

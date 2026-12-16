#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "SailSession.generated.h"

/**
 * Graphics G4: everything the front end chooses for a session (Inputs/g4/ui-spec.md 2.3). Choosing a world sets the
 * session and reloads the one map with it; the game mode applies the rest at InitGame (the same paths the command-line
 * overrides use), so a session started from the menus and a benchmark started from arguments go the same way.
 */
UENUM(BlueprintType)
// Rain is last so the int uses of the others (SailCatalog::Expect) and old saves (string ids) keep their meaning; the
// Conditions screen shows it after Overcast (SkyRowOrder). docs/ocean-gale/: Gale (the Ocean gale card, open sea only) is
// after it for the same reason.
// docs/rain-hits/: LightRain and SteadyRain are the Rain preset at a gentler rate (RainRateFor); Rain stays the heavy one.
// docs/hurricane/: Hurricane (open sea only).
enum class ESailSky : uint8 { Clear, Fair, Overcast, Storms, Fog, Rain, Gale, Waterspouts, LightRain, SteadyRain, Hurricane };   // new skies go last (saves name them; ints keep meaning)

UENUM(BlueprintType)
enum class ESailMode : uint8 { Free, Drill, Race, Passage };

USTRUCT(BlueprintType)
struct FSailConditions
{
	GENERATED_BODY()

	UPROPERTY(config) float WindFromDeg = 180.f;   // true, where it blows from
	UPROPERTY(config) float WindKn = 10.f;
	UPROPERTY(config) float GustKn = 13.f;
	UPROPERTY(config) ESailSky Sky = ESailSky::Fair;
	UPROPERTY(config) float LocalHour = 10.f;
	UPROPERTY(config) int32 Month = 4;
	UPROPERTY(config) int32 Day = 18;
	UPROPERTY(config) float AirTempF = 74.f;
	UPROPERTY(config) float LakeLevelFt = 0.f;      // Ray Hubbard: relative to the 435.5 ft pool
	UPROPERTY(config) FName PresetId = TEXT("Lesson");
	UPROPERTY(config) FString RealDay;              // W5b: a baked real day (YYYY-MM-DD), Lake Ray Hubbard only; empty = none
};

USTRUCT(BlueprintType)
struct FSailSessionConfig
{
	GENERATED_BODY()

	UPROPERTY(config) int32 World = 0;             // 0 Lake Ray Hubbard, 1 Galveston Bay, 2 Gulf passage
	UPROPERTY(config) int32 LaunchSpot = 0;        // index into the world's launch spots
	UPROPERTY(config) int32 Boat = 0;              // Sailing::EBoatType
	UPROPERTY(config) FSailConditions Conditions;
	UPROPERTY(config) ESailMode Mode = ESailMode::Free;
	UPROPERTY(config) int32 DrillIndex = 0;
	UPROPERTY(config) bool bLearningMode = true;
	UPROPERTY(config) bool bEasy = true;
	UPROPERTY(config) bool bLearningTips = true;
	UPROPERTY(config) bool bFreeSail = false;      // the play mode (docs/free-sail): Free Sail, or Career
	UPROPERTY(config) int32 Traffic = 1;           // 0 off, 1 light, 2 busy
	/** #402: a scripted scene this session sails ("first-job", Content/FirstSail): set by the first-launch screen. Only
	 *  the first job goes into the save's last session (#599: the title's Continue resumes it until it is done); any other
	 *  scene is cleared there (Continue sails free: LastSessionFor). Empty: none. */
	UPROPERTY() FString SceneId;
	/** #636: the career lesson this session sails (FCareerLesson::Id), set wherever a lesson starts; the pause menu is titled
	 *  by it (lessons in different tiers share drills). Empty: a drill picked from the Mode screen, a free sail. Not saved.
	 *  The menus clear it when the world, boat, mode or drill is changed by hand (seeded from the active session in game, a
	 *  hand-picked drill kept the old lesson's title). */
	UPROPERTY() FString LessonId;
	UPROPERTY(config) FDateTime SavedAt;
};

/** A named set of conditions (the spec's six presets). */
struct FSailPreset
{
	FName Id;
	FString Name, Summary;
	FSailConditions Values;
	bool bGalvestonOnly = false;
	/** docs/ocean-gale/: live only on open-sea worlds (SailCatalog::IsOceanWorld): the Ocean gale and Hurricane cards. */
	bool bOceanOnly = false;
};

/** The last session, kept in GameUserSettings.ini for Continue. */
UCLASS(config = GameUserSettings)
class SAILINGSIM_API USailSessionSave : public UObject
{
	GENERATED_BODY()
public:
	UPROPERTY(config) bool bHasLast = false;
	UPROPERTY(config) FSailSessionConfig Last;
	UPROPERTY(config) TArray<int32> DrillsPassed;   // drill indices passed at least once
	static USailSessionSave* Get() { return GetMutableDefault<USailSessionSave>(); }
	/** Writes it to the save file (SailSave.h) and the ini, unless the run ignores saved choices. */
	void Commit();
};

UCLASS()
class SAILINGSIM_API USailSessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	/** The config being built in the menus. */
	FSailSessionConfig Pending;
	/** The menus closed with Pending in hand (docs/showroom-wiring/): they open on it again until a session starts. */
	bool bHasPending = false;
	/**
	 * docs/showroom-world/: the menus loaded the picked world behind them (Bean, Oct 27): the screen they go on from once
	 * it has loaded (an ESailScreen; -1 none). The world the travel loads wins over -SailingWorld.
	 */
	int32 MenuResumeScreen = -1;
	/** Loads Pending's world behind the menus (the map reloads; the menus open again on Resume with Pending). */
	void TravelBehindMenus(const FSailSessionConfig& InPending, int32 Resume, UObject* WorldContext);
	/** The config the running session was started with (valid when bHasActive). */
	FSailSessionConfig Active;
	bool bHasActive = false;
	/** The player confirmed "Start sailing" (or the session needs no loading screen). */
	bool bStarted = false;
	/** Graphics G4: -SailingUIScript keys still to play (they carry over the reload a cast off makes). */
	TArray<FString> UIScript;
	bool bUIScriptRead = false;

	/** Reads the save file (SailSaveStore::LoadOnce) before anything reads the settings. */
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	/** Starts a session: saves it for Continue, applies the settings it overrides, and reloads the map. */
	/** #599: what a started session leaves as the last session (Continue): the session, its scene kept only for the first job. */
	static FSailSessionConfig LastSessionFor(const FSailSessionConfig& Active);
	void StartSession(const FSailSessionConfig& Config, UObject* WorldContext);
	/** Bench-fast: back to a new process's state (no session, nothing pending, no UI script); a bench list's next view. */
	void ResetForRun();
	/** Writes a session's choices into the persistent settings (world, spot, boat, difficulty, traffic...). */
	static void ApplyToSettings(const FSailSessionConfig& Config);
	/** Wide World Rendering PR 6: Passage mode's world and start for a chosen world (Galveston sails the Gulf world to
	 *  Freeport from the chosen spot; Marseille sails its own passage to Cassis from the Vieux-Port entrance). */
	static int32 PassageWorld(int32 World);
	static int32 PassageStartSpot(int32 World, int32 ChosenSpot);
	/** Whether a world has a passage to sail (Galveston's Gulf passage, Marseille's to Cassis). */
	static bool HasPassage(int32 World) { return World == 1 || World == 3 || World == 5; }
	/** A fresh config: the last world, the J/22, the lesson-day preset, free sail, learning, easy, the title's play mode. */
	static FSailSessionConfig MakeDefault();
	/** #402: a Career lesson, sailed straight from its row (no menus in between): the tier's world and boat, the home
	 *  spot, the lesson's own conditions (a Presets id, career.json) and traffic, Learning mode, the player's difficulty,
	 *  Career mode. DrillIndex is ESailingDrill - 1. */
	static FSailSessionConfig MakeLesson(const FString& WorldId, const FString& BoatId, int32 DrillIndex, const FString& PresetId = TEXT("Lesson"), int32 Traffic = 0);
	static const TArray<FSailPreset>& Presets();
	static void ApplyPreset(FSailConditions& Conditions, const FSailPreset& Preset);
	/** The weather preset (Sailing::EWeatherPreset) a sky choice runs on. */
	static int32 WeatherPresetFor(ESailSky Sky);
	static FString SkyName(ESailSky Sky);
	/** docs/rain-hits/: the rain rate (mm/h) a sky holds the Rain preset at: Light rain 1.5, Steady rain 5; -1 for the rest
	 *  (Rain keeps the preset's own 18). */
	static double RainRateFor(ESailSky Sky);
	/** docs/ocean-gale/: whether a preset card can be chosen in a world (Galveston-only and ocean-only cards). */
	static bool PresetAvailable(const FSailPreset& Preset, int32 World);
	/** docs/ocean-gale/: the Conditions screen's wind and gust sliders' tops in a world: 30 and 40 kn on the lake, and on the
	 *  open sea 60 and 75 kn (docs/hurricane/: a hurricane's start wind reaches Force 11; was 40 and 50 for the Ocean gale). */
	static float WindMaxKn(int32 World);
	static float GustMaxKn(int32 World);
	/** docs/hurricane/: an open-sea-only sky (Gale, Waterspouts, Hurricane). */
	static bool IsOceanOnlySky(ESailSky Sky);
	/** docs/ocean-gale/: conditions a world can't sail (the gale chosen on the sea, then the lake picked) go back to the lesson
	 *  day, keeping the lake level; the wind and gusts are held under the world's slider tops. True when it changed them. */
	static bool FitConditionsToWorld(FSailConditions& Conditions, int32 World);
	static FString ModeName(ESailMode Mode);
	/** Compass point for a direction in degrees (16 points). */
	static FString CompassPoint(float Degrees);

	static USailSessionSubsystem* Get(const UObject* WorldContext);
};

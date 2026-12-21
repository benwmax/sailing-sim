#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "InputCoreTypes.h"
#include "SailingSettings.generated.h"

UENUM(BlueprintType)
enum class ESailingDifficulty : uint8
{
	/** Same physics, with help: auto-trim assist on the sheets, extra roll damping, a light helm, softer gusts. */
	Easy,
	/** The raw model: you trim everything, feel weather helm, and take the gusts as they come. */
	Realistic
};

/** Weather picker; same order as Sailing::EWeatherPreset. */
UENUM(BlueprintType)
enum class ESailingWeather : uint8
{
	CalmMorning,
	AfternoonBreeze,
	Overcast,
	Rain,
	Thunderstorm,
	RandomDay,
	Mistral,    // prologue step 4 (the scene's gale)
	ClearMistral, // Wide World Rendering PR 4: a dry, cloudless mistral day, 60 km of visibility
	Hurricane    // docs/hurricane/: a hurricane with a moving centre, its outer bands on the boat (Sailing::FHurricane)
};

/** Graphics quality tier, measured on the build Mac (see docs/phase-2). */
UENUM(BlueprintType)
enum class ESailingQuality : uint8
{
	Low,
	Medium,
	High,
	Ultra      // Graphics G1: for a desktop GPU (Bean's RTX 4090); the Mac's gates stay Medium 60 and High 45
};

/** Simple: tiller, mainsheet, jib sheet and hiking; the crew handles the rest. Full: every control. */
UENUM(BlueprintType)
enum class ESailingControlLayout : uint8
{
	Simple,
	Full
};

/**
 * Player-facing settings, saved per user in GameUserSettings.ini. The physics is identical in learning and
 * game mode; learning mode only adds help on screen.
 */
UCLASS(config = GameUserSettings)
class SAILINGSIM_API USailingSettings : public UObject
{
	GENERATED_BODY()

public:
	USailingSettings();

	/** Learning mode shows wind arrows, point-of-sail names and trim tips. Game mode hides them. */
	UPROPERTY(config, EditAnywhere, Category = "Sailing")
	bool bLearningMode = true;

	UPROPERTY(config, EditAnywhere, Category = "Sailing")
	ESailingDifficulty Difficulty = ESailingDifficulty::Easy;

	UPROPERTY(config, EditAnywhere, Category = "Sailing")
	bool bShowHud = true;

	/** The interface mode (UI overhaul, docs/ui-overhaul/): 0 Helpful (full text and explainers), 1 Natural (a glimpse of
	 *  what is hard to see, few words), 2 Off. SailUI::UiMode() reads it; the HUD's SSailHud::Mode follows it. */
	UPROPERTY(config, EditAnywhere, Category = "Sailing")
	int32 UiMode = 0;

	/** Simple is the default; on Easy the layout is always Simple. */
	UPROPERTY(config, EditAnywhere, Category = "Sailing")
	ESailingControlLayout ControlLayout = ESailingControlLayout::Simple;

	/** The crew trims the sails whenever you leave the sheets alone for a few seconds. */
	UPROPERTY(config, EditAnywhere, Category = "Sailing")
	bool bTrimAssist = true;

	/** The crew figures on your own boat (Settings > Show crew, off by default: the slice's MVP hides them). Only drawn: the
	 *  crew's weight, hiking, trim and stations sail the boat either way; other boats keep theirs. */
	UPROPERTY(config, EditAnywhere, Category = "Sailing")
	bool bShowCrew = false;

	UPROPERTY(config, EditAnywhere, Category = "Weather")
	ESailingWeather WeatherPreset = ESailingWeather::AfternoonBreeze;

	/** Local solar time the session starts at (dawn to dusk; night sailing comes in a later phase). */
	UPROPERTY(config, EditAnywhere, Category = "Weather", meta = (ClampMin = "6.0", ClampMax = "20.0"))
	float StartHour = 15.f;

	/** Same seed, same weather: gusts, shifts, lightning and the random day all repeat. */
	UPROPERTY(config, EditAnywhere, Category = "Weather")
	int32 WeatherSeed = 2027;

	UPROPERTY(config, EditAnywhere, Category = "Graphics")
	ESailingQuality Quality = ESailingQuality::Medium;

	/** Where the boat starts on the lake (index into the lake's launch spots; 0 = the home club). */
	UPROPERTY(config, EditAnywhere, Category = "Sailing")
	int32 LaunchSpot = 0;

	/** Sailing area: 0 = Lake Ray Hubbard (Rush Creek Yacht Club), 1 = Galveston Bay (Clear Lake / Kemah). */
	UPROPERTY(config, EditAnywhere, Category = "Sailing")
	int32 World = 0;

	/** Other vessels on the water: 0 none, 1 light, 2 busy. */
	UPROPERTY(config, EditAnywhere, Category = "Sailing")
	int32 TrafficLevel = 1;

	/** The boat you sail (Sailing::EBoatType: 0 = J/22, the lesson boat). */
	UPROPERTY(config, EditAnywhere, Category = "Sailing")
	int32 BoatType = 0;

	/** Sail at the lake's last gauge reading instead of full pool (takes effect at the next start). */
	UPROPERTY(config, EditAnywhere, Category = "Sailing")
	bool bGaugeLakeLevel = false;

	UPROPERTY(config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Volume = 0.8f;

	// Slice sound pass: the mix by group, each under the master (SailingSound::EGroup, SailingSound::UpdateMix).
	/** On board: wind in your ears and the rig, the sails, the hull in the water, winches, sheets, the slip. */
	UPROPERTY(config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float VolumeBoat = 1.f;
	/** Lake and shore: birds, insects, frogs, the marina's halyards, other boats' engines, distant traffic. */
	UPROPERTY(config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float VolumeWorld = 1.f;
	/** Weather: rain, the squall, thunder. */
	UPROPERTY(config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float VolumeWeather = 1.f;
	/** Horns and voices: sound signals, the race committee, the captain and crew calls. */
	UPROPERTY(config, EditAnywhere, Category = "Audio", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float VolumeSignals = 1.f;
	/** Every sound centred in both ears (hearing on one side, one speaker). Takes effect at the next session. */
	UPROPERTY(config, EditAnywhere, Category = "Audio")
	bool bMonoAudio = false;
	/** Captions for the sounds that matter (horn signals, thunder, crew calls), with where they come from. */
	UPROPERTY(config, EditAnywhere, Category = "Audio")
	bool bSoundCaptions = true;

	// Graphics G4: the Settings screen's rows (ui-spec.md 5.10).
	/** Render resolution: 0 = the tier's own (and High's governor), otherwise a fixed percentage. */
	UPROPERTY(config, EditAnywhere, Category = "Graphics")
	int32 ResolutionScale = 0;

	/** Frame-rate cap (t.MaxFPS); 0 = uncapped. */
	UPROPERTY(config, EditAnywhere, Category = "Graphics")
	int32 FrameCap = 0;

	/** Graphics G8 cinematic look (docs/graphics-8/cinematic): the grade, bloom and glitter of a photograph rather than
	 *  the metered neutral look. Photo mode always uses it; -SailingCinematic=0|1 overrides. Medium and above. */
	UPROPERTY(config, EditAnywhere, Category = "Graphics")
	bool bCinematicLook = false;
	/** Storm look (docs/storm-look/): rain and spray drops on the camera's glass (M_LensWater; High and Ultra, not in the
	 *  capture mode). On by default (Bean, Nov 15 2026). */
	UPROPERTY(config, EditAnywhere, Category = "Graphics")
	bool bLensWater = true;
	/** Storm look: the camera shakes with the boat's slams, a sea coming aboard and the gusts (the chase and cockpit
	 *  views; never in photo mode, the capture mode or a measured run). On by default; off for anyone motion bothers. */
	UPROPERTY(config, EditAnywhere, Category = "Display")
	bool bCameraShake = true;
	/** Camera views (docs/camera-views/): the view the player sails in, ChaseCamera::EView (0 Chase, 1 Overview, 2 Helm, 3 Drone,
	 *  4 Chase boat, 5 Masthead, 6 Transom, 7 Bow);
	 *  F5, the middle mouse button or the right stick's click cycles them and the last one is kept. */
	UPROPERTY(config, EditAnywhere, Category = "Display")
	int32 CameraView = 0;
	/** How fast the mouse and right stick turn the cameras (1 = the game's own; 0.25 to 3). */
	UPROPERTY(config, EditAnywhere, Category = "Display")
	float LookSpeed = 1.f;
	/** Up on the mouse or stick looks down. */
	UPROPERTY(config, EditAnywhere, Category = "Display")
	bool bInvertLook = false;
	/** The chase views ease back behind the boat a couple of seconds after you stop turning them. */
	UPROPERTY(config, EditAnywhere, Category = "Display")
	bool bCameraRecentre = true;
	/** Photo mode's speed step (FreeCameraMath::SpeedStep, 0 to 7), kept from one photo session to the next. */
	UPROPERTY(config, EditAnywhere, Category = "Display")
	int32 PhotoSpeed = 2;
	/** UI overhaul (Bean, Nov 15 2026: "do it"): after dark the HUD turns red, as a boat's instruments do, so the eye
	 *  keeps its night sight. On by default; off keeps the day colours all night. */
	UPROPERTY(config, EditAnywhere, Category = "Display")
	bool bNightHud = true;

	/** Pin the second row of instruments in Helpful mode. */
	UPROPERTY(config)
	bool bHudDetails = false;

	// Bean's playtest (Oct 20): the Display and Graphics page. Each row is -1 (Auto: the Quality tier's own, so the tiers are
	// presets that fill them in) or an override; benches and captures ignore them all (IsMeasuring).
	/** Anti-aliasing: -1 Auto, 0 off, 2 TAA, 4 TSR, 5 SMAA (r.AntiAliasingMethod); with NVIDIA's DLSS plugin on an NVIDIA
	 *  GPU (DLSSAvailable) also 10 DLAA, 11 DLSS Quality, 12 Balanced, 13 Performance (their own render scale). */
	UPROPERTY(config, EditAnywhere, Category = "Graphics")
	int32 AntiAliasing = -1;
	/** Per-feature detail, -1 Auto or an ESailingQuality (0 Low .. 3 Ultra): the engine's scalability group, or ours. */
	UPROPERTY(config, EditAnywhere, Category = "Graphics")
	int32 ShadowQuality = -1;
	UPROPERTY(config, EditAnywhere, Category = "Graphics")
	int32 LightingQuality = -1;
	UPROPERTY(config, EditAnywhere, Category = "Graphics")
	int32 ReflectionQuality = -1;
	UPROPERTY(config, EditAnywhere, Category = "Graphics")
	int32 CloudQuality = -1;
	UPROPERTY(config, EditAnywhere, Category = "Graphics")
	int32 WaterQuality = -1;
	UPROPERTY(config, EditAnywhere, Category = "Graphics")
	int32 FoliageQuality = -1;
	UPROPERTY(config, EditAnywhere, Category = "Graphics")
	int32 ViewDistanceQuality = -1;
	/**
	 * Motion blur: 1 on; anything else is off for a player (the default, -1, and 0). Bean's call for the Dec 22 release
	 * ("Default Off", Dec 15): in real-time play the tier's light blur smeared the water and the wake on 50-86 frames a
	 * take on the Mac, and none with it off. Until then -1 was Auto (the tier's camera look), and every older save holds
	 * that -1 untouched, so it reads as off with no save migration. Benches (IsMeasuring) still take the tier's look, and
	 * a capture camera that asks for blur (film mode) keeps it: BlurRow, BlurQualityFor.
	 */
	UPROPERTY(config, EditAnywhere, Category = "Graphics")
	int32 MotionBlur = -1;
	/** Wait for the display's refresh (r.VSync). */
	UPROPERTY(config, EditAnywhere, Category = "Display")
	bool bVSync = false;
	/** The chase camera's horizontal field of view, degrees; 0 = the game's 90 (the cockpit view takes 10 less). */
	UPROPERTY(config, EditAnywhere, Category = "Display")
	int32 FieldOfView = 0;
	/** Brightness, percent (50..150): an exposure bias of log2(Brightness / 100) stops on the metered exposure. */
	UPROPERTY(config, EditAnywhere, Category = "Display")
	int32 Brightness = 100;

	/** HUD scale around its anchors, percent (85..130). */
	UPROPERTY(config, EditAnywhere, Category = "Display")
	int32 HudScale = 100;

	/** Body, small and UI text, percent (100..150). */
	UPROPERTY(config, EditAnywhere, Category = "Accessibility")
	int32 TextScale = 100;

	/** Lightning comfort (docs/lightning-comfort/, LightningComfort.h): lightning lights the scene at a third of its
	 *  brightness, fades in and out slowly and at most once a second, for players sensitive to flashing light. Off by
	 *  default (the flash is already one pulse, three a second at most). -SailingReduceFlashes=0|1 overrides. */
	UPROPERTY(config, EditAnywhere, Category = "Accessibility")
	bool bReduceFlashes = false;

	/** Boat speed and wind: 0 knots, 1 mph, 2 km/h. */
	UPROPERTY(config, EditAnywhere, Category = "Gameplay")
	int32 SpeedUnits = 0;

	/** Depth: 0 feet, 1 metres, 2 fathoms. */
	UPROPERTY(config, EditAnywhere, Category = "Gameplay")
	int32 DepthUnits = 0;

	/** Headings in degrees true instead of magnetic. */
	UPROPERTY(config, EditAnywhere, Category = "Gameplay")
	bool bHeadingsTrue = false;

	/** Skip the "Start sailing" prompt when the world has loaded. */
	UPROPERTY(config, EditAnywhere, Category = "Gameplay")
	bool bAutoStart = false;

	/** Pause when the window loses focus. */
	UPROPERTY(config, EditAnywhere, Category = "Gameplay")
	bool bPauseOnFocusLoss = false;

	/** Send crash and bug reports (docs/sentry): on by default for testers (Bean, Nov 7 2026), off in Settings > Gameplay >
	 *  Privacy. Only a build with a Sentry DSN (the PC's tester builds) can send anything; the Mac and a fresh clone have none. */
	UPROPERTY(config, EditAnywhere, Category = "Privacy")
	bool bSendCrashReports = true;

	/** The play mode (docs/free-sail), chosen on the title screen: Free Sail opens every world, spot, boat, condition and
	 *  mode and earns no career medals or unlocks (the logbook still counts); false is Career. Career 1's Open
	 *  everything switch became this. */
	UPROPERTY(config, EditAnywhere, Category = "Gameplay")
	bool bFreeSail = false;

	/** Speed (m/s) in the chosen unit, and the unit's label. */
	double SpeedIn(double MetersPerSecond) const { return MetersPerSecond * (SpeedUnits == 1 ? 2.236936 : (SpeedUnits == 2 ? 3.6 : 1.943844)); }
	const TCHAR* SpeedUnit() const { return SpeedUnits == 1 ? TEXT("mph") : (SpeedUnits == 2 ? TEXT("km/h") : TEXT("kn")); }
	double DepthIn(double Meters) const { return Meters / (DepthUnits == 1 ? 1.0 : (DepthUnits == 2 ? 1.8288 : 0.3048)); }
	const TCHAR* DepthUnit() const { return DepthUnits == 1 ? TEXT("m") : (DepthUnits == 2 ? TEXT("fm") : TEXT("ft")); }
	/** Applies the display rows that live outside the quality tiers (frame cap, focus pause). */
	void ApplyDisplay() const;
	/** Hands bSendCrashReports to the crash reporter (SailCrashReports::SetConsent). */
	void ApplyCrashReports() const;
	/** A benchmark or capture run (-SailingBench): it measures the tiers as they are, not the player's display rows. */
	static bool IsMeasuring();
	/**
	 * Bench, capture, shot, demo, drill and automation runs: the player's saved choices (GameUserSettings.ini) are
	 * neither used nor written. Such a run takes the class defaults (the J/22 at Rush Creek, Lake Ray Hubbard) plus its
	 * own command line.
	 */
	static bool IgnoresSavedChoices();
	/** Puts every saved choice back to the class default for this run, once per process; nothing is saved. */
	static void UseRunDefaults();
	/** Sets every config property of the settings back to its class default (in memory only). */
	static void RestoreClassDefaults();
	/** -SailingBoat=<prefix>: the fleet boat whose name starts with it, ignoring case, spaces and slashes (J22 is the J/22); -1 if none. */
	static int32 MatchBoatName(const FString& Prefix);
	/** The player's fixed resolution percentage, or 0 (the tier's own; always 0 when measuring). */
	int32 FixedResolutionScale() const { return IsMeasuring() ? 0 : ResolutionScale; }
	/** A Graphics row's override as it applies: -1 (the tier's) when measuring or when the row is Auto. */
	static int32 Override(int32 Row) { return IsMeasuring() ? -1 : Row; }
	/** The chase camera's field of view (degrees), and the exposure bias the Brightness row adds (stops). */
	float ChaseFov() const { return IsMeasuring() || FieldOfView <= 0 ? 90.f : float(FMath::Clamp(FieldOfView, 60, 120)); }
	float BrightnessBias() const { return IsMeasuring() ? 0.f : FMath::Log2(FMath::Clamp(float(Brightness), 50.f, 150.f) / 100.f); }
	/** Choosing a Quality tier makes it the preset again: every Graphics row back to Auto. */
	void ResetGraphicsRows();
	/** NVIDIA DLSS can run: the optional plugin is installed (its r.NGX.DLSS.Enable exists) and the GPU is NVIDIA's. */
	static bool DLSSAvailable();
	/** The DLSS mode in force (10..13), or -1: none chosen, measuring, or DLSS not available here (another GPU, the Mac). */
	int32 DLSSMode() const { const int32 A = Override(AntiAliasing); return A >= 10 && A <= 13 && DLSSAvailable() ? A : -1; }
	/** A DLSS mode's render scale, percent: DLAA native, Quality 67, Balanced 58, Performance 50. */
	static float DLSSScreenPercentage(int32 Mode) { return Mode == 10 ? 100.f : (Mode == 11 ? 66.7f : (Mode == 12 ? 58.f : 50.f)); }

	/**
	 * Easy mode's assists are on (Sailing::FEasyAssists, docs/easy-mode/README.md): -SailingEasy=0|1 decides; otherwise the
	 * Difficulty, except in measuring, capture and automation runs, which sail Realistic.
	 */
	bool IsEasy() const;
	/** -SailingEasy=0|1, or -1 when the command line doesn't say. */
	static int32 EasyArg();
	/** Your boat's crew figures are drawn: -SailingShowCrew=0|1 decides, otherwise bShowCrew. */
	bool IsShowCrew() const;
	/** -SailingShowCrew=0|1, or -1 when the command line doesn't say. */
	static int32 ShowCrewArg();
	/** The Motion blur row in effect: 1 on, 0 off, -1 the tier's own look (benches, or -SailingBlurRow=-1 to compare). */
	int32 BlurRow() const;
	/** -SailingBlurRow=-1|0|1 for this run (not saved): -1 the tier's look (the old Auto), 0 off, 1 on; -2 when the
	 *  command line doesn't say. */
	static int32 BlurRowArg();
	/** BlurRow from the saved row, the -SailingBlurRow argument (-2 none) and whether this is a bench. */
	static int32 BlurRowFor(int32 Saved, int32 Arg, bool bMeasuring) { return (Arg >= -1) ? Arg : (bMeasuring ? -1 : (Saved == 1 ? 1 : 0)); }
	/** r.MotionBlurQuality for a BlurRow: 4 on, 0 off, -1 leave it (the tier's look; or off while a capture camera asks for
	 *  blur, which sets 4 itself: ASailboatPawn::BeginCapture). */
	static int32 BlurQualityFor(int32 Row, bool bCaptureBlur) { return Row > 0 ? 4 : ((Row < 0 || bCaptureBlur) ? -1 : 0); }
	/** Lightning flashes are reduced: -SailingReduceFlashes=0|1 decides, otherwise bReduceFlashes. */
	bool IsReduceFlashes() const;
	/** -SailingReduceFlashes=0|1, or -1 when the command line doesn't say. */
	static int32 ReduceFlashesArg();
	/** The run is in Free Sail mode: -SailingFreeSail=0|1 decides, then the running session's mode (RunFreeSail), otherwise
	 *  bFreeSail (docs/free-sail). */
	bool IsFreeSail() const;
	/** The player's own choice (the title's Mode switch, Settings): -SailingFreeSail, otherwise bFreeSail; a session's mode
	 *  never changes it. */
	bool IsFreeSailChoice() const;
	/** The mode of the session being sailed, set by USailSessionSubsystem::ApplyToSettings and cleared on the title
	 *  (-1): a Career lesson or the first job sails as Career over a Free Sail choice without writing it (Bean, Nov 7). */
	int32 RunFreeSail = -1;
	/** -SailingFreeSail=0|1, or -1 when the command line doesn't say. */
	static int32 FreeSailArg();
	/**
	 * The slice build (#399): a tester build's menus show only the vertical slice: Lake Ray Hubbard and Galveston Bay,
	 * the J/22, Sunfish and Catalina 22, free sail and the drills, the slice's career tiers; no Race, Passage or Gallery.
	 * Everything else stays cooked and reachable from the command line. Set for a build in the engine ini
	 * ([SailingSim.Slice] bSliceBuild=True: scripts/windows/friday.ps1 stages it with the Friday cook), off otherwise;
	 * -SailingSlice=0|1 overrides it. Menus only: the save is untouched.
	 */
	static bool SliceOnly();

	/** Simple layout is in effect (always on Easy). */
	bool UseSimpleControls() const { return Difficulty == ESailingDifficulty::Easy || ControlLayout == ESailingControlLayout::Simple; }

	static USailingSettings* Get() { return GetMutableDefault<USailingSettings>(); }
	/**
	 * Developer tools (the asset gallery, docs/gallery-core/): on by default in every build while Bean playtests the
	 * packaged game (his call, Oct 29; cut before any release). This line in the user's GameUserSettings.ini turns them
	 * off (no settings page shows it):
	 *   [/Script/SailingSim.SailingSettings]
	 *   bShowDeveloperTools=False
	 * (Renamed from bDeveloperTools, off in Shipping before: the settings save writes every config field, so a player's ini
	 * already holds bDeveloperTools=False and would have kept the gallery hidden.)
	 */
	UPROPERTY(config)
	bool bShowDeveloperTools = true;
	/** Off in a slice build whatever the ini says (#436): a tester build never shows the developers' tools. */
	static bool DeveloperTools() { return Get()->bShowDeveloperTools && !SliceOnly(); }
	/** Writes the player's choices to the save file and GameUserSettings.ini (never in a run that ignores them). */
	void Save();

private:
	void SnapshotClassDefaults();
};

/** One key bound to one action. Scale -1 reverses an axis (for example A steers left, D right). */
USTRUCT()
struct FSailingKeyBinding
{
	GENERATED_BODY()

	UPROPERTY(config, EditAnywhere, Category = "Input")
	FName Action;

	UPROPERTY(config, EditAnywhere, Category = "Input")
	FKey Key;

	UPROPERTY(config, EditAnywhere, Category = "Input")
	float Scale = 1.f;
};

/**
 * Key bindings, read from Input.ini so they can be changed without code: add a
 * [/Script/SailingSim.SailingInputSettings] section with +Bindings=(Action="Tiller",Key=J,Scale=-1)
 * lines (in Config/DefaultInput.ini for everyone, or the user's Saved/Config Input.ini). If none are
 * configured, the defaults in the constructor are used.
 */
UCLASS(config = Input)
class SAILINGSIM_API USailingInputSettings : public UObject
{
	GENERATED_BODY()

public:
	USailingInputSettings();

	UPROPERTY(config, EditAnywhere, Category = "Input")
	TArray<FSailingKeyBinding> Bindings;

	/**
	 * The keymap a saved list was written for (docs/keymap-dec8/): 0 is a list from before Dec 8 2026, whose old default
	 * keys AddMissingActions moves once (SailingBindings::MoveToKeymap); written with the list from then on.
	 */
	UPROPERTY(config)
	int32 KeymapVersion = 0;
	static constexpr int32 CurrentKeymapVersion = 1;

	/** Bindings in effect: the configured ones, or the defaults. */
	const TArray<FSailingKeyBinding>& GetBindings() const { return Bindings.Num() > 0 ? Bindings : Defaults; }
	const TArray<FSailingKeyBinding>& GetDefaults() const { return Defaults; }
	/** The Classic keys preset (the layout before Dec 8 2026), offered on the Controls screen. */
	TArray<FSailingKeyBinding> GetClassic() const;

	virtual void PostInitProperties() override;
	virtual void PostReloadConfig(FProperty* PropertyThatWasLoaded) override;
	/** A saved list from before a command existed (photo mode's free camera) gets that command's default keys, and a
	 *  known command a new default pad axis (the stick throttle) where nothing in its layer holds that axis. */
	void AddMissingActions();

private:
	TArray<FSailingKeyBinding> Defaults;
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Waves.h"
#include "SeaState.h"
#include "Ocean.h"
#include "Weather.h"
#include "Wind.h"
#include "WorldClock.h"
#include "ScriptedScene.h"
#include "PerfScopes.h"
#include "SailSession.h"
#include "LakeData.h"
#include "Chart.h"
#include "WorldStreaming.h"
#include "FilmMode.h"
#include "Async/Future.h"
#include "SailingGameMode.generated.h"

/**
 * Owns the world's weather, wind and waves and the simulation clock (the boat's physics time), and spawns
 * the player's boat. Command line (for benchmarks and recordings):
 *   -SailingWeather=<CalmMorning|AfternoonBreeze|Overcast|Rain|Thunderstorm|RandomDay|Mistral>  -SailingHour=<h>
 *   -SailingWind=<knots> (scale the preset to this base wind)  -SailingWeatherTime=<s> (start partway in)
 *   -SailingSeed=<n>  -SailingBench=<s>  -SailingRecord=<s>  -SailingRecordInterval=<s>  -SailingShot=<name>
 *   (under a fixed step, -benchmark -fps=60, the recording is counted in frames: FilmMode.h)
 */
UCLASS()
class SAILINGSIM_API ASailingGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASailingGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	const Sailing::FWindField& GetWind() const { return Wind; }
	/** docs/waterspouts/: the spouts alive now (Waterspout day, or -SailingWaterspout= for stills); the funnel and spray read them. */
	const Sailing::FWaterspoutField& GetWaterspouts() const { return Waterspouts; }
	const Sailing::FWaveField& GetWaves() const { return Waves; }
	/**
	 * Ship wakes (docs/ship-wake/): the traffic hands over the passing vessels whose wakes reach the player (at most
	 * FKelvinWake::MaxSources, nearest first); they go into the waves at the next weather update, so the boats float on
	 * them and M_WaterV4 draws them. Off (ShipWakesOn false): none.
	 */
	void SetWakeSources(const TArray<Sailing::FWakeSource>& Sources) { PendingWake = Sources; }
	/** sailing.ShipWakes (1 on) and -SailingNoShipWakes for one run. */
	static bool ShipWakesOn();
	/**
	 * Big seas (docs/big-seas/): the open sea on FOceanSeas' ladder of FFT cascades (5 to 15 m seas in groups, no visible
	 * repeat) for the physics and the water. sailing.BigSeas (0 off, 1 on; off until Bean's feel check) and
	 * -SailingBigSeas=0|1 for one run, which wins. Read each ocean update: switching it lays the sea again.
	 */
	static bool BigSeasOn();
	/** docs/big-seas/: the hurricane's sea cap with big seas on (off: FHurricane::kSeaCapM, 5 m). */
	static constexpr double kBigSeasHurricaneCapM = 12.0;
	const Sailing::FWeatherState& GetWeatherState() const { return WeatherState; }
	const Sailing::FWeatherSystem& GetWeather() const { return Weather; }
	/** The weather's name for the player (HUD, logbook): the preset's, or "Gale" for the Ocean gale card (docs/ocean-gale/:
	 *  it runs the mistral, whose name on a Texas gale would be wrong). */
	FString GetWeatherDisplayName() const;
	/** The lake (terrain, docks, bridges, launch spots); empty if no lake data is found (open water). */
	const FLakeData& GetLake() const { return Lake; }
	/** Where the boat is launched (from the settings' launch spot); false on open water. */
	bool GetLaunchSpot(FLaunchSpot& Out) const;
	/** Measuring (-SailingNearShip=<m>): ATrafficManager puts the player this far abeam of the first ship it spawns, so a still
	 *  can frame her exhaust (the ships' spawn varies run to run); GetLaunchSpot returns it once set. */
	TOptional<FLaunchSpot> NearShipStart;
	/** The area's data files by setting: "RayHubbard" or "GalvestonBay". */
	static const TCHAR* WorldFileName(int32 World);
	/** A world by its name or number (-SailingWorld, a scene's setting.world_stand_in): "Lake" 0, "Galveston" 1, "Gulf" 2. */
	static int32 WorldIndexFromName(const FString& Name);
	/** Central European time's offset from UTC on a date (+1, +2 in summer time): the Marseille world's clock. */
	static int32 CentralEuropeanOffsetHours(const FDateTime& Date);
	static const TCHAR* WorldDisplayName(int32 World);

	/** Real time (seconds since 1970 UTC): the chosen date and start time plus the time sailed. Tides run on it. */
	double GetUnixTime() const { return StartUnix + (GetSimTime() - ClockBase); }
	/** Day of the year (1-366) of the session's date, for the sun. */
	int32 GetDayOfYear() const { return DayOfYear; }
	/** Local clock hours (0-24) now, in the area's time zone. */
	double GetLocalHour() const;
	static int EasternOffset(const FDateTime& Date);
	static FDateTime NextMorning(double Unix, int CurrentOffset);
	bool StayOvernight(FString& Message);
	/** Water level above chart datum at the boat (m); 0 on the lake. */
	double GetTideHeight() const { return TideHeight; }
	/** The offset (cm, up) the tide's followers stand at: -tide in 2 cm steps (the terrain, bridges, landmarks and fixed
	 *  navaids all read this one value, so they step in the same frame). Moving them every frame would keep invalidating
	 *  their shadows and resending their instances to the distance-field scene. */
	double GetTideFollowZ() const { return -TideStepHeld * 100.0; }   // cm per m
	/** A tide height (m) in the followers' 2 cm steps. */
	static double TideStepped(double TideM) { return FMath::RoundToDouble(TideM / 0.02) * 0.02; }
	/** The step the followers stand on, given the one they stood on (Held) and the tide now: it changes only once the tide is
	 *  2 mm past the half-way mark between steps, so a tide sitting on the boundary (the boat moving, the level turning)
	 *  doesn't flip the followers back and forth every few frames (each flip re-sends them: 70-90 ms frames on the PC). */
	static double TideStepWithDeadBand(double Held, double TideM) { return FMath::Abs(TideM - Held) > 0.012 ? TideStepped(TideM) : Held; }
	/** -SailingTideStepEvery=<s> (measuring the tide step's hitch without a 2 h soak): the extra height (m) that forces a
	 *  step every <s> seconds of play, 0 and 0.03 in turn; 0 without the argument (Every <= 0). 3 cm, not 2: past the dead
	 *  band from anywhere inside it (a tide 1.1 cm under its held step plus 2 cm is only 0.9 cm over, and nothing moved). */
	static double ForcedTideStep(double Seconds, double Every) { return Every > 0.0 && FMath::FloorToInt64(Seconds / Every) % 2 == 1 ? 0.03 : 0.0; }
	/** Tidal current at a point (m/s, map frame). */
	Sailing::Vec3 GetCurrentAt(double X, double Y) const { return Lake.IsTidal() ? Lake.Tides.CurrentAt(X, Y, GetUnixTime()) : Sailing::Vec3(); }

	/** The next high or low water at the boat (refreshed every minute); false off the coast. */
	bool GetNextTide(Sailing::FTideEvent& Out) const { Out = NextTide; return bHasNextTide; }
	/** Hours to add to UTC for the area's local clock. */
	int32 GetUtcOffsetHours() const { return UtcOffsetHours; }
	/** The vector chart of the area (loaded the first time it is asked for); empty on the lake. */
	const FChartData& GetChart() const;
	/** Whether lights are showing: from sunset to sunrise (sun below the horizon) and in restricted visibility. */
	bool IsDark() const;
	/** Photo mode's time of day (docs/photo-mode/pc/): the sun, sky and lights are drawn at this local hour while it is
	 *  set (< 0 clears it). Visual only: the clock, the weather and the tide never see it. */
	void SetDrawnHourOverride(double Hour) { DrawnHourOverride = Hour; }
	double GetDrawnHour() const;

	/** Physics time (s): the world clock (FWorldClock), which every boat, the wind, waves and water material run on. */
	double GetSimTime() const { return Clock.GetTime(); }
	/** The instant the world is drawn at (FWorldClock::GetRenderTime, feedback #26: at most one physics step behind
	 *  GetSimTime, moving by each frame's own length): the water and the player's boat. -SailingClassicClock draws at
	 *  GetSimTime(), in whole steps (compare the stutter). */
	double GetRenderTime() const;
	/** Moves the world clock by this frame's time, once a frame: the game mode's tick or the first boat to tick, whichever
	 *  runs first (boats step until they reach it, so it has to have moved before they do). */
	void AdvanceClock(float DeltaSeconds);
	/** Online readiness rule 9: the single-player hold at the top. Held, the world clock stops (so the boats, traffic,
	 *  weather, tide and the water's own time stop with it) while the renderer and the cameras keep running: photo mode. */
	void SetWorldHeld(bool bHeld) { bWorldHeld = bHeld; }
	/** Held, unless the conditions preview has the world live (SetPreviewLive wins: the menus show the weather moving). */
	bool IsWorldHeld() const { return bWorldHeld && !bPreviewLive; }
	/** docs/showroom-wiring/: Change conditions in game keeps the world running while it is open, whatever holds it. */
	void SetPreviewLive(bool bLive) { bPreviewLive = bLive; }
	bool IsPreviewLive() const { return bPreviewLive; }
	/** Seconds since the current weather started (the storm timeline runs on this). */
	auto VoyageWeather() const
	{
		return [Forecast = Weather, Start = GetWeatherTime(), Scale = WindScale, Direction = WindFromOverride](double Ahead)
		{
			auto State = Forecast.Evaluate(Start + Ahead);
			State.Wind.SpeedKnots *= Scale;
			if (!FMath::IsNaN(Direction)) State.Wind.FromDegrees = Direction;
			return State;
		};
	}
	double GetWeatherTime() const { return GetSimTime() - WeatherStartTime; }

	/** W5b: rain (0..1) at a point (m), where the storm's core or the radar puts it; the weather's amount otherwise. */
	double GetRainAt(double X, double Y) const { return WeatherState.RainAt(X, Y, GetSimTime()); }
	/** W5b: the real day running (Tools/weather), or null for a preset. */
	const Sailing::FWeatherDay* GetRealDay() const { return RealDay.get(); }
	/** W5b: loads Content/TerrainData/Weather/<date>.wxday; null if it is not there or not valid. */
	static std::shared_ptr<const Sailing::FWeatherDay> LoadRealDay(const FString& Date);

	/** Prologue step 1 (docs/prologue/README.md): the scripted crew scene this session runs, or null. A prologue session is
	 *  -SailingPrologue=1 for now (the first-launch flow comes later); it sails the scene's stand-in boat and wind. */
	const Sailing::FScriptedScene* GetScene() const { return bScene ? &Scene : nullptr; }
	/** #596: a finished scene hands over to its next session in a few seconds (the first job to its lesson). */
	bool IsSceneHandoverPending() const { return bScene && bSceneHandover; }
	static bool IsPrologueRun();
	/** The boat the scene follows hands it her state and the crew's input once a frame, after her physics (the pawn).
	 *  The scene steps on the sim clock (her physics time). */
	void UpdateScene(const Sailing::FBoatModel& Boat, const Sailing::FSceneInput& Input);
	/** The boat is being (re)started: the scene goes back to its last checkpoint if it is running, and Out* is the pose to
	 *  start from (that checkpoint's, or the first step's before it starts). False when the step has no pose. */
	bool RestartScene(double& OutTwaDeg, double& OutKnots);
	/** Content/Prologue/prologue.json read and checked; false (with a log line) if it is missing or invalid. */
	static bool LoadPrologue(Sailing::FScriptedScene& Out, FString* OutError = nullptr);
	/** #402: the first job, the guided first sail (Content/FirstSail/first-sail.json, the prologue's format). */
	static bool LoadFirstJob(Sailing::FScriptedScene& Out, FString* OutError = nullptr);
	/** A scripted scene file read and checked (the prologue's format). */
	static bool LoadSceneFile(const FString& Path, Sailing::FScriptedScene& Out, FString* OutError = nullptr);
	/** Prologue step 3: the scene sails its own boat (setting.boat, the maxi) unless -SailingPrologueBoat names its stand-in;
	 *  the reefs the crew start with (setting.reefs, or the stand-in's). */
	bool IsSceneStandIn() const { return bScene && bSceneStandIn; }
	int32 GetSceneReefs() const { return bScene ? SceneReefs : 0; }

	/** Re-reads the weather picker, time of day and seed from settings and restarts the weather: its clock starts over now,
	 *  unless KeepWeatherStartTime gives the start it had
	 *  (#623 follow-up: backing out of Change conditions keeps the weather time and the front where they were). */
	void ApplyWeatherSettings(TOptional<double> KeepWeatherStartTime = TOptional<double>());
	/** Applies the quality tier from settings to engine scalability and the water mesh. */
	void ApplyQualitySettings();
	/** Film mode (FilmMode.h): seconds from the first recorded frame of a bench run (negative in the warm-up), counted in
	 *  frames under a fixed step (-benchmark -fps=60); NAN when no bench runs. The same value for every actor in a frame. */
	double GetFilmClock() const;
	/** Kept for the difficulty toggle: gusts are softer on easy. The weather keeps its clock (a storm's front stays where it
	 *  was: #623 follow-up). */
	void ApplyDifficultyToWind() { ApplyWeatherSettings(WeatherStartTime); }

	/** World streaming (docs/world-streaming): the world's height tiles around the boat. */
	void LoadVoyageArea(FVector2D Point)
	{
		Streamer.WaitForWorker();
		Streamer.LoadAround(Point.X, Point.Y, Streamer.Radii.LoadM);
	}
	const FWorldStreamer& GetStreamer() const { return Streamer; }
	/** Moves the render frame's origin to this map point (m, on the re-centre lattice or not) now; false if the engine
	 *  refused (a level becoming visible). The game does it itself when the boat is kRecentreM from the origin. */
	bool RecentreAt(double NorthM, double EastM);
	/** Re-centres so far, and the longest one's game-thread time (ms). */
	int32 GetRecentres() const { return Recentres; }
	double GetLongestRecentreMs() const { return LongestRecentreMs; }
	/** Where the boat the world follows is (map frame, m): the player's boat, or the camera when there is none. */
	FVector2D GetFollowPoint() const;
	/** The physics' window on a streamed world (the sea fetch, ocean mask and shelter map are built over it). */
	const Sailing::FPhysicsWindow& GetPhysicsWindow() const { return PhysicsWindow; }
	int32 GetWindowMarches() const { return WindowMarches; }
	/** Whether a march of the physics' window is running on a worker. */
	bool IsWindowMarching() const { return bWindowMarching; }

private:
	TArray<Sailing::FWakeSource> PendingWake;

	// World streaming.
	FWorldStreamer Streamer;
	UPROPERTY(Transient) TObjectPtr<class UMaterialParameterCollection> WorldCollection;
	int32 Recentres = 0;
	double LongestRecentreMs = 0.0;
	/** Starts the world's streaming and reads the tiles around the launch spot (end of InitGame). */
	void StartStreaming();
	/** Each frame: tiles around the boat, the render origin, the physics' window. */
	void UpdateStreaming();
	/** MPC_World.RenderOrigin (cm): the materials put their positions back in the map frame with it. */
	void PublishRenderOrigin();
	struct FWindowGrids
	{
		TSharedPtr<const Sailing::FSeaFetch, ESPMode::ThreadSafe> Fetch;
		TSharedPtr<Sailing::FShelterMap> Shelter;
		Sailing::FOcean::FMask Mask;
		bool bMask = false;
		double CenterX = 0.0, CenterY = 0.0, ShelterFrom = 0.0;
		double Ms = 0.0;
	};
	Sailing::FPhysicsWindow PhysicsWindow;
	TFuture<FWindowGrids> PendingWindow;
	bool bWindowMarching = false;
	bool bWindowStale = false;   // the ocean's swell changed: march the window again
	int32 WindowMarches = 0;
	/** Marches the sea fetch, the ocean mask and the shelter map over a window centred on (X, Y) on a worker. */
	void MarchWindow(double X, double Y);
	/** The terrain the derived grids are built on: the window on a streamed world, the whole grid otherwise (a copy). */
	Sailing::FLakeTerrain DerivedTerrain(double CenterX, double CenterY) const;
	void UpdateWeather(float DeltaSeconds);
	/** Feedback #27 (docs/blow-sea/): the blow sea's lift, FWaveField::kBlowLift unless -SailingBlowSea=<lift> or
	 *  -SailingClassicBlowSea (0) says otherwise; read again after a command-line swap. */
	static double BlowSeaLift();
	void UpdateOcean(double WindKnots, double WindFromDeg);
	TSharedPtr<Sailing::FOcean> Ocean;
	bool bOceanConfigured = false;
	void UpdateTide();
	double StartUnix = 0.0;
	double ClockBase = 0.0;
	int32 DayOfYear = 285;
	double SunsetHour = 19.0; // docs/night-clouds/: local hour, from the date and the latitude (BeginPlay)
	int32 UtcOffsetHours = -5;
	double TideHeight = 0.0;
	double TideStepHeld = 0.0;      // GetTideFollowZ's step (m), with its dead band
	bool bTideStepHeld = false;
	Sailing::FTideEvent NextTide;
	bool bHasNextTide = false;
	double NextTideUpdate = -1e9;
	mutable FChartData Chart;
	mutable bool bChartTried = false;
	TWeakObjectPtr<AActor> TerrainActor;
	void FinishBenchmark();

	Sailing::FWeatherSystem Weather;
	Sailing::FWeatherState WeatherState;
	Sailing::FWindField Wind;
	// docs/waterspouts/: spouts form only on the Waterspout day card (ESailSky::Waterspouts, bWaterspouts) or with
	// -SailingWaterspout=<bearing deg>,<distance m>[,<age s>] (one placed spout, for stills and the knockdown run).
	Sailing::FWaterspoutField Waterspouts;
	Sailing::FWaterspoutSpawner WaterspoutSpawner;
	bool bWaterspoutArgDone = false, bWaterspoutArg = false, bWaterspoutArgHeld = false;
	/** -SailingWaterspout's placed spout: its index, where it sits from the boat (m, map frame), and until when (sim s) it is
	 *  kept there while the boat is still being put at her start (the first frames can run before the launch spot). */
	int32 WaterspoutArgIndex = -1;
	double WaterspoutArgDX = 0.0, WaterspoutArgDY = 0.0, WaterspoutArgHoldUntil = -1.0;
	void UpdateWaterspouts(double Now, double BoatX, double BoatY, bool bHaveBoat);
	Sailing::FWaveField Waves{ 2027 };
	FLakeData Lake;
	TSharedPtr<Sailing::FShelterMap> Shelter;
	TFuture<TSharedPtr<Sailing::FShelterMap>> PendingShelter;
	bool bShelterBuilding = false;
	// W3: the effective fetch at the boat (nine marches), recomputed when she has moved 25 m or the wind turned 2 deg.
	double FetchCacheX = 1e18, FetchCacheY = 1e18, FetchCacheFrom = 1e18, FetchCacheMeters = 4000.0;
	/** When the off-map warning may be logged again (UpdateWeather, crash-01). */
	double NextOffMapLog = 0.0;
	std::vector<Sailing::FShelterObstacle> ShelterObstacles; // W1: the houses, for the lee map
	// W3, sea state by direction (SeaState.h): the fetch map, built at load; the sea map for the mean wind, rebuilt on a
	// worker when the wind's speed changes 5% or its direction 11.25 deg (-SailingNoSeaMap: one sea everywhere, as before).
	TSharedPtr<const Sailing::FSeaFetch, ESPMode::ThreadSafe> SeaFetch;
	TFuture<std::shared_ptr<const Sailing::FSeaMap>> PendingSeaMap;
	bool bSeaMapBuilding = false;
	double SeaMapKnots = -1.0, SeaMapFrom = 1e9;
	uint32 SeaMapDirections = 0; // the components' direction generation the map was built on
	void UpdateSeaMap(double Knots, double FromDegrees);
	void UpdateShelter();
	void UpdateResolutionGovernor(float DeltaSeconds);
	float GovernorMs = 16.f, GovernorClock = 0.f;
public:
	/** The render resolution in percent now (High's governor may lower it in heavy views). */
	float GetRenderScale() const;
private:
	bool bMarinaMorning = false;
	double WeatherStartTime = 0.0;
	Sailing::FWorldClock Clock;
	uint64 ClockFrame = MAX_uint64;
	bool bWorldHeld = false;
	double DrawnHourOverride = -1.0;
	bool bPreviewLive = false;
	bool bPreviewing = false;
	int32 LoadedWorld = 0;
	/** What a preview goes back to: the weather's inputs as they were (a session's or the front end's). */
	struct FWeatherInputs
	{
		uint8 Preset = 0;
		float StartHour = 10.f, WindOverrideKnots = 0.f, WindFromOverride = 0.f, GustOverride = 0.f;
		FString RealDayDate;
		bool bWasMarinaMorning = false;
		bool bRealDayHour = false, bSessionDate = false, bWindArgsRead = false, bGustLabel = false;
		FDateTime SessionDate;
		double WeatherStartTime = 0.0;   // the weather's clock before the preview, kept when it is put back
		bool bSessionConditions = false; FSailConditions SessionConditions;   // the session's own conditions, if there is a session
		bool bOceanGale = false;
		bool bWaterspouts = false;
		double SkyRainRate = -1.0;
	};
	FWeatherInputs PreviewRestore;
	FSailConditions LastPreviewed;
	double PreviewMsMax = 0.0, NextPreviewLog = 0.0;
	int32 PreviewCount = 0;
	void ApplyConditionsLocal(const struct FSailConditions& Conditions, TOptional<double> KeepWeatherStartTime = TOptional<double>());
	float WindOverrideKnots = 0.f;
	double WindScale = 1.0;
	// Graphics G4: the wind direction (true, from) and gust intensity a session or the command line fixes; NaN = the preset's.
	float WindFromOverride = NAN, GustOverride = NAN;
	// docs/ocean-gale/: the conditions applied are the Ocean gale card's (ESailSky::Gale): the mistral, its sea from the
	// chosen wind, held (ApplyWeatherSettings), and named "Gale" (GetWeatherDisplayName).
	bool bOceanGale = false;
	// docs/hurricane/: where the boat is in the hurricane (its outer bands, a rain band, the eyewall, the eye), for the HUD's
	// and the logbook's weather name (GetWeatherDisplayName); Outside without one.
	Sailing::EHurricaneZone HurricaneZone = Sailing::EHurricaneZone::Outside;
	// docs/hurricane/: the sea's cap (FHurricane::kSeaCapM, or -SailingHurricaneSeaCap=<m>, read in ApplyWeatherSettings).
	double HurricaneSeaCapM = 5.0;
	// docs/rain-hits/: the rain rate (mm/h) the conditions' sky holds the Rain preset at (Light rain, Steady rain); -1: its own.
	double SkyRainRate = -1.0;
	// docs/waterspouts/: the conditions applied are the Waterspout day card's (ESailSky::Waterspouts): spouts form offshore.
	bool bWaterspouts = false;
	// Nov 11 2026 review: GustOverride is a day's label ("10 gusting 13", the session's), read the way a sailor reads it
	// (Sailing::ApplySailorGust: the usual strongest gust is the label), not the stations' gust factor (-SailingGust=,
	// the reference captures, and the prologue's stand-in keep that). GustLabelScale is its scale on the calibrated
	// gustiness, found once when the weather is set (like WindScale).
	bool bGustLabel = false;
	double GustLabelScale = 1.0;
	// W5b: a real day (session or -SailingDay=YYYY-MM-DD) and whether its start hour was given (-SailingHour, the session).
	FString RealDayDate;
	bool bRealDayHour = false;
	std::shared_ptr<const Sailing::FWeatherDay> RealDay;
	FString RealDayLoaded;   // the date RealDay was read for
	// Graphics G4: the session's date (the clock's day); unset = today or -SailingDate.
	FDateTime SessionDate;
	bool bSessionDate = false;
	bool bWindArgsRead = false;
	// Prologue step 1: the scene, its clock (the boat's physics time when it last stepped) and the last call voiced.
	Sailing::FScriptedScene Scene;
	bool bScene = false, bSceneStarted = false, bSceneRecorded = false, bSceneStandIn = false;
	bool bSceneHandover = false;   // #596: a finished scene's cut to its lesson (setting.then) is on its way
	int32 SceneReefs = 0;
	double SceneTime = 0.0;
	int32 SceneCallSerial = 0;
	int32 SceneWeatherSerial = -1;
	int32 SceneStartStep = 0;  // -SailingPrologueStep (stills)
	bool bScenePreset = false; // the scene's setting.weather named a preset (step 4: the mistral)
public:
	/** Graphics G4: changes the running session's weather in place (Pause > Change conditions): no reload. */
	void ApplyConditions(const struct FSailConditions& Conditions);
	/**
	 * The live preview behind the Conditions screen (Inputs/ui-showroom/brief.md section 6): the same path as
	 * ApplyConditions, but local presentation only (the session is untouched). The first preview keeps what to go back
	 * to: EndPreview(false) restores it (in game, Back), EndPreview(true) keeps the preview; ApplyConditions commits it.
	 * Every value snaps (the weather timeline restarts at the chosen hour, as a cast off would).
	 */
	void PreviewConditions(const struct FSailConditions& Conditions);
	void EndPreview(bool bKeep);
	bool IsPreviewing() const { return bPreviewing; }
	/** The world this map was loaded with (USailingSettings::World at InitGame). */
	int32 GetLoadedWorld() const { return LoadedWorld; }
private:

	float BenchSeconds = 0.f;
	float BenchWarmup = 3.f;
	float NextBenchActivate = 0.f;   // docs/bench-fullres/: the warm-up's next try at bringing the window to the front
	bool bBenchTrace = false;
	int32 ForegroundFrames = 0;
	/** -SailingBenchTrace: one row a frame (time since start, frame ms, then the game, render, RHI and GPU times the
	 *  engine last published: those lag the frame by one or two). */
	struct FTraceFrame { float T, FrameMs, GameMs, RenderMs, RhiMs, GpuMs; };
	TArray<FTraceFrame> TraceTimes;
	float RecordSeconds = 0.f;
	TArray<TPair<float, FString>> ExecAt;   // -SailingExecAt: (seconds, console command)
	int32 NextExecAt = 0;
	float NextPosLog = 0.f;   // -SailingBenchTrace: the player's position once a minute (soaks: is the boat parked?)
	FVector LastPosLog = FVector::ZeroVector;
	float RecordInterval = 0.1f;
	float NextFrameTime = 0.f;
	int32 FrameIndex = 0;
	// Film mode: under a fixed step the recording is counted in frames (FFilmFrameClock), from the bench's first tick.
	bool bFrameClock = false;
	FFilmFrameClock FilmFrames;
	bool bRecordLog = false;      // -SailingRecordLog: one state line per recorded frame (#925's frame offset)
	FDelegateHandle RecordStampHandle;   // -SailingRecordLog: the frame stamp drawn into the picture
	void DrawRecordStamp(class UCanvas* Canvas, class APlayerController* PC);
	int32 RecordStallMs = 0;      // -SailingRecordStallMs=<ms>: the game thread sleeps this long after each recorded frame
	// -SailingRecordVideo (FilmVideoRecorder.h): the frame clock's frames go to ffmpeg instead of PNGs. Null: PNGs.
	TSharedPtr<class FFilmVideoRecorder> VideoRecorder;
	// The recorder starts once the game window exists (in a package it doesn't yet at BeginPlay), at the latest on the
	// first recorded frame; till then the switch's settings wait here.
	bool bVideoPending = false;
	FFilmVideoSettings PendingVideo;
	bool bVideoFinishing = false;
	double RecordWallStart = -1.0;   // FPlatformTime::Seconds at the first recorded frame (both paths, for the log)
	double RecordWallEnd = -1.0;     // ... at the last one (PNG) or when ffmpeg closed the file (video)
	int64 BenchFrameBase = -1;     // GFrameCounter at the bench's first tick
	float ShotRequestedAt = 0.f;   // Elapsed when the end screenshot was asked for
	float Elapsed = 0.f;
	bool bScreenshotRequested = false;
	bool bBenchDone = false;
	FString ShotName = TEXT("screenshot");
	TArray<float> FrameTimes;
	// Visual V1: GPU time per budget slice (see GpuSlices.h), profiled inside the measured window since Perf (storm-high
	// 2026-10-18); the frames around each profiled one are left out of the frame times.
	TSharedPtr<class FGpuProfileCapture> GpuCapture;
	int32 GpuProfilesRequested = 0;
	int32 GpuProfileSkipFrames = 0;
	int32 GpuProfileSkipped = 0;
	FString GpuSlicesJson;
	double ClothSecondsAtStart = -1.0;
	double WrinkleSecondsAtStart = -1.0; // the sails' wrinkles (bench.json wrinkle_cpu_ms)
	double WaterSecondsAtStart = -1.0;
	double WindMapSecondsAtStart = -1.0; // W2: the two-level wind map (bench.json windmap_cpu_ms)
	double FarCapSecondsAtStart = -1.0; // far-cap sprites (bench.json farcap_cpu_ms)
	double CannonSecondsAtStart = -1.0; // cannon fire (bench.json cannon_cpu_ms)
	// Perf 1: stat unit's thread times over the measured window, and the game thread's slices at its start.
	SailingPerf::FThreadTimes ThreadTimes;
	double SlicesAtStart[int32(SailingPerf::ESlice::Count)] = {};
	double SlicesAtEnd[int32(SailingPerf::ESlice::Count)] = {};
	bool bSlicesStarted = false;
	void FinishGpuSlices();
};

#include "SailingGameMode.h"
#include "CannonBattery.h"
#include "SailingFrame.h"
#include "EasyAssists.h"
#include "BenchRunner.h"
#include "WorldKit.h"
#include "CrashReports.h"
#include "WindClimate.h"
#include "CoastMarinasActor.h"
#include "SailSession.h"
#include "SprayHaze.h"
#include "Career.h"
#include "Showroom.h"
#include "SailSave.h"
#include "SailingAudio.h"
#include "SailingSim.h"
#include "SailboatPawn.h"
#include "SailingHUD.h"
#include "SailingSettings.h"
#include "WaterSurface.h"
#include "DynamicRHI.h"
#include "RenderingThread.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "Widgets/SWindow.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Debug/DebugDrawService.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "GenericPlatform/GenericPlatformMisc.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "GpuSlices.h"
#include "VisualPipeline.h"
#include "FilmMode.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Scalability.h"
#include "FilmVideoRecorder.h"
#include "Async/Async.h"
#include "LakeTerrainActor.h"
#include "NavaidsActor.h"
#include "FarLightsActor.h"
#include "MarinaActor.h"
#include "BridgesActor.h"
#include "LandmarksActor.h"
#include "NightLightsActor.h"
#include "WildlifeActor.h"
#include "Ocean.h"
#include "TrafficManager.h"
#include "SailingEnvironment.h"
#include "UnrealClient.h"
#include "ShaderCompiler.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "UObject/ConstructorHelpers.h"

using namespace Sailing;


ASailingGameMode::ASailingGameMode()
{
	DefaultPawnClass = ASailboatPawn::StaticClass();
	HUDClass = ASailingHUD::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	// World streaming: the render origin goes to every material through MPC_World.RenderOrigin (a hard reference).
	static ConstructorHelpers::FObjectFinder<UMaterialParameterCollection> WorldMpc(TEXT("/Game/World/MPC_World.MPC_World"));
	WorldCollection = WorldMpc.Object;
}

void ASailingGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	// Bench-fix: bench, capture, shot, demo, drill and automation runs start from the class defaults (the J/22 at Rush
	// Creek), not the player's saved choices; the ini is left as it is.
	USailingSettings::UseRunDefaults();
	// Command-line overrides (benchmarks, recordings) are applied to settings for this run only.
	USailingSettings* Settings = USailingSettings::Get();
	FString Value;
	// Prologue step 3: the scene's own boat (setting.boat, the maxi), or its stand-in with -SailingPrologueBoat=J22 (steps 1
	// and 2's J/22 in the stand-in wind, for comparison); -SailingBoat still wins. Until the mistral coast exists (step 4)
	// the maxi sails the Gulf's offshore spot, 15 nm south of Galveston: the only water in the game deep enough for her
	// 6 m draft. The command line's world and launch spot still win.
	FString SceneError;
	if (IsPrologueRun())
	{
		bScene = LoadPrologue(Scene, &SceneError);
		if (bScene)
		{
			const Sailing::FSceneSetting& Set = Scene.GetSetting();
			FString Want = UTF8_TO_TCHAR(Set.Boat.c_str());
			FParse::Value(SailingArgs::Dev(), TEXT("SailingPrologueBoat="), Want);
			bSceneStandIn = !Set.StandInBoat.empty() && Want.Equals(UTF8_TO_TCHAR(Set.StandInBoat.c_str()), ESearchCase::IgnoreCase);
			SceneReefs = bSceneStandIn ? Set.StandInReefs : Set.Reefs;
			// -SailingBoat wins (the pawn applies it again; resolved here so the world below follows it).
			const bool bBoatArg = FParse::Value(SailingArgs::Dev(), TEXT("SailingBoat="), Value);
			const int32 Match = USailingSettings::MatchBoatName(bBoatArg ? Value : Want);
			if (Match >= 0) Settings->BoatType = Match;
			// Step 4: the scene's stand-in world (setting.world_stand_in: the Gulf's offshore spot) until its own exists.
			if (!bSceneStandIn && Settings->BoatType == int32(Sailing::EBoatType::Maxi) && !Set.WorldStandIn.empty() && !FParse::Value(SailingArgs::Dev(), TEXT("SailingWorld="), Value))
			{
				Settings->World = WorldIndexFromName(UTF8_TO_TCHAR(Set.WorldStandIn.c_str()));
				Settings->LaunchSpot = Set.WorldStandInLaunch;
			}
			// Step 4: the scene's weather preset (setting.weather, the mistral) and hour; -SailingWeather and -SailingHour win.
			for (int32 I = 0; I < int32(EWeatherPreset::Count); ++I)
			{
				if (FString(UTF8_TO_TCHAR(Set.Weather.c_str())).Equals(FString(WeatherPresetName(EWeatherPreset(I))).Replace(TEXT(" "), TEXT("")), ESearchCase::IgnoreCase))
				{
					Settings->WeatherPreset = ESailingWeather(I);
					bScenePreset = true;
				}
			}
			if (Set.Hour >= 0.0) Settings->StartHour = float(Set.Hour);
			// Stills: -SailingPrologueStep=<step id> starts the scene at that step, the boat on the checkpoint before it.
			FString StepId;
			if (FParse::Value(SailingArgs::Dev(), TEXT("SailingPrologueStep="), StepId))
			{
				SceneStartStep = FMath::Max(0, Scene.FindStep(TCHAR_TO_UTF8(*StepId)));
				SAIL_LOG(Display, TEXT("Prologue: starting at step %d (%s)"), SceneStartStep, *StepId);
			}
		}
	}
	// A world the menus loaded behind them (docs/showroom-world/) wins over the command line's.
	const USailSessionSubsystem* MenuSession = USailSessionSubsystem::Get(this);
	// #402: the first job (Content/FirstSail), when the first-launch screen started the session for it. Its place, boat and
	// wind are the session's (the screen sets them); the scene sets the hour.
	if (!bScene && MenuSession && MenuSession->bHasActive && MenuSession->Active.SceneId == TEXT("first-job"))
	{
		bScene = LoadFirstJob(Scene, &SceneError);
		if (bScene && Scene.GetSetting().Hour >= 0.0) Settings->StartHour = float(Scene.GetSetting().Hour);
		SAIL_LOG(Display, TEXT("First job: %s"), bScene ? TEXT("loaded") : *SceneError);
	}
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingWorld="), Value) && !(MenuSession && MenuSession->MenuResumeScreen >= 0))
	{
		Settings->World = WorldIndexFromName(Value);
	}
	LoadedWorld = Settings->World;
	Lake.Load(FLakeData::DefaultDirectory(), WorldFileName(Settings->World));
	// World streaming: the tile index (a streamed world's heights arrive in StartStreaming, at the end of InitGame).
	Streamer.Start(Lake, FLakeData::DefaultDirectory(), WorldFileName(Settings->World));
	// gulf-swell: Galveston carries the Gulf's ocean too (masked out of the bay); -SailingNoOcean compares without it.
	if (Lake.bOcean && !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoOcean")))
	{
		Ocean = MakeShared<FOcean>();
		Waves.SetOcean(std::shared_ptr<FOcean>(Ocean.Get(), [Keep = Ocean](FOcean*) {}));
	}
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingWeather="), Value))
	{
		for (int32 I = 0; I < int32(EWeatherPreset::Count); ++I)
		{
			if (Value.Equals(FString(WeatherPresetName(EWeatherPreset(I))).Replace(TEXT(" "), TEXT("")), ESearchCase::IgnoreCase))
			{
				Settings->WeatherPreset = ESailingWeather(I);
			}
		}
	}
	bRealDayHour = FParse::Value(SailingArgs::Dev(), TEXT("SailingHour="), Settings->StartHour);
	FParse::Value(SailingArgs::Dev(), TEXT("SailingDay="), RealDayDate);
	FParse::Value(SailingArgs::Dev(), TEXT("SailingSeed="), Settings->WeatherSeed);
	FParse::Value(SailingArgs::Dev(), TEXT("SailingWind="), WindOverrideKnots);
	FParse::Value(SailingArgs::Dev(), TEXT("SailingLaunch="), Settings->LaunchSpot);
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingLakeLevel="), Value))
	{
		Settings->bGaugeLakeLevel = Value.Equals(TEXT("gauge"), ESearchCase::IgnoreCase);
	}
	if (Settings->bGaugeLakeLevel)
	{
		Lake.Terrain.SetLevelBelowPool(FMath::Max(0.0, (Lake.PoolFeet - Lake.LevelFeet) * 0.3048));
	}
	// Graphics G4: a session started from the front end (SailSession.h): its weather, date and lake level. The
	// command line still wins (benchmarks pass their own conditions).
	if (const USailSessionSubsystem* Session = USailSessionSubsystem::Get(this); Session && Session->bHasActive)
	{
		const FSailConditions& C = Session->Active.Conditions;
		if (!C.RealDay.IsEmpty() && RealDayDate.IsEmpty())
		{
			// W5b: a real day brings its own wind; its start hour is the session's.
			RealDayDate = C.RealDay;
			bRealDayHour = true;
		}
		else if (C.RealDay.IsEmpty())
		{
			if (!FParse::Value(SailingArgs::Dev(), TEXT("SailingWind="), Value)) WindOverrideKnots = FMath::Max(C.WindKn, 0.5f);
			WindFromOverride = C.WindFromDeg;
			GustOverride = FMath::Clamp(C.GustKn / FMath::Max(C.WindKn, 1.f) - 1.f, 0.f, 1.f);
			bGustLabel = true;
		}
		SessionDate = FDateTime(FDateTime::Now().GetYear(), FMath::Clamp(C.Month, 1, 12), FMath::Clamp(C.Day, 1, FDateTime::DaysInMonth(FDateTime::Now().GetYear(), FMath::Clamp(C.Month, 1, 12))));
		bSessionDate = true;
		bOceanGale = C.Sky == ESailSky::Gale;
		SkyRainRate = USailSessionSubsystem::RainRateFor(C.Sky);   // docs/rain-hits/
		bWaterspouts = C.Sky == ESailSky::Waterspouts && Lake.bOcean;
		WaterspoutSpawner.Reset();
		if (!Lake.IsCoast() && FMath::Abs(C.LakeLevelFt) > 0.01f)
		{
			Lake.Terrain.SetLevelBelowPool(-C.LakeLevelFt * 0.3048);   // above the pool raises the water: the shore drops by as much
		}
	}
	// docs/storm-reference/: -SailingOceanGale runs the Ocean gale card without the menus (benches, stills, the storm
	// reference set): with -SailingWeather=Mistral on an open sea world, the gale holds and its sea comes with the card's
	// wind, 160 deg unless -SailingWindFrom says otherwise (docs/ocean-gale/).
	if (FParse::Param(SailingArgs::Dev(), TEXT("SailingOceanGale")))
	{
		bOceanGale = true;
		FString WeatherArg;
		if (!FParse::Value(SailingArgs::Dev(), TEXT("SailingWeather="), WeatherArg) || !WeatherArg.Equals(TEXT("Mistral"), ESearchCase::IgnoreCase))
			UE_LOG(LogSailing, Warning, TEXT("-SailingOceanGale without -SailingWeather=Mistral: only the wind's direction changes"));
		float From = 160.f;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingWindFrom="), From);
		WindFromOverride = From;
	}
	// Prologue: the scene's wind, by its preset (step 4: the mistral's own 32 kn gusting 40) or, with the stand-in boat
	// or no preset, scaled to the setting's wind and gusts (the command line still wins).
	if (IsPrologueRun())
	{
		if (bScene)
		{
			const Sailing::FSceneSetting& Set = Scene.GetSetting();
			const bool bStandInWind = bSceneStandIn && Set.StandInWindKn > 0.0;
			const double Kn = bStandInWind ? Set.StandInWindKn : Set.WindKn;
			const double Gust = bStandInWind ? Set.StandInGustKn : Set.GustKn;
			if (!FParse::Value(SailingArgs::Dev(), TEXT("SailingWind="), Value)) WindOverrideKnots = float(Kn);
			if (!FParse::Value(SailingArgs::Dev(), TEXT("SailingGust="), Value) && (bStandInWind || !bScenePreset))
			{
				GustOverride = float(FMath::Clamp(Gust / FMath::Max(Kn, 1.0) - 1.0, 0.0, 1.0));
				bGustLabel = false;   // the prologue's stand-in keeps the stations' gust factor it was tuned in
			}
			SAIL_LOG(Display, TEXT("Prologue: \"%s\", %d steps, %s%s in %.0f kn gusting %.0f, %d reefs"), UTF8_TO_TCHAR(Scene.GetTitle().c_str()),
				int32(Scene.GetSteps().size()), UTF8_TO_TCHAR(Sailing::BoatTypeName(Sailing::EBoatType(Settings->BoatType))), bSceneStandIn ? TEXT(" (stand-in)") : TEXT(""),
				Kn, Gust, SceneReefs);
		}
		else SAIL_LOG(Warning, TEXT("Prologue: %s"), *SceneError);
	}
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingQuality="), Value))
	{
		Settings->Quality = Value.Equals(TEXT("Low"), ESearchCase::IgnoreCase) ? ESailingQuality::Low
			: (Value.Equals(TEXT("Medium"), ESearchCase::IgnoreCase) ? ESailingQuality::Medium
			: (Value.Equals(TEXT("Ultra"), ESearchCase::IgnoreCase) ? ESailingQuality::Ultra : ESailingQuality::High));
	}
	StartStreaming();
}

void ASailingGameMode::StartStreaming()
{
	// World streaming (docs/world-streaming). A streamed world reads the tiles within the load radius of the launch spot
	// now (the loading screen's "Reading the coast"); every world's derived grids are then marched once here.
	FLaunchSpot Spot;
	const bool bSpot = GetLaunchSpot(Spot);
	if (Lake.bStreamed && Streamer.IsStarted())
	{
		Streamer.LoadAround(bSpot ? Spot.X : 0.0, bSpot ? Spot.Y : 0.0, Streamer.Radii.LoadM);
	}
	// W3: the fetch every way at every point, and the water's depth (about 50 ms). The components' wavenumbers follow the
	// world's median depth (shallow-water dispersion) before anything reads them. On a streamed world, over the physics'
	// window around the start (and again on a worker as the boat sails on: MarchWindow).
	if (Lake.bStreamed)
	{
		PhysicsWindow.CenterX = bSpot ? Spot.X : 0.0;
		PhysicsWindow.CenterY = bSpot ? Spot.Y : 0.0;
		PhysicsWindow.bValid = true;
	}
	if (Lake.IsLoaded() && !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoSeaMap")))
	{
		const double Start = FPlatformTime::Seconds();
		TSharedPtr<Sailing::FSeaFetch, ESPMode::ThreadSafe> Fetch = MakeShared<Sailing::FSeaFetch, ESPMode::ThreadSafe>();
		Fetch->Build(DerivedTerrain(PhysicsWindow.CenterX, PhysicsWindow.CenterY));
		SeaFetch = Fetch;
		Waves.SetDepth(Fetch->GetMedianDepth());
		SAIL_LOG(Display, TEXT("Sea fetch map: %d x %d cells of %.0f m, median depth %.1f m, built in %.0f ms"),
			Fetch->GetRows(), Fetch->GetCols(), Fetch->GetCell(), Fetch->GetMedianDepth(), (FPlatformTime::Seconds() - Start) * 1000.0);
	}
}

Sailing::FLakeTerrain ASailingGameMode::DerivedTerrain(double CenterX, double CenterY) const
{
	return Lake.bStreamed ? Lake.Terrain.WindowAround(CenterX, CenterY, PhysicsWindow.HalfM) : Lake.Terrain;
}

FVector2D ASailingGameMode::GetFollowPoint() const
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (const ASailboatPawn* Boat = PC ? Cast<ASailboatPawn>(PC->GetPawn()) : nullptr)
	{
		const Sailing::Vec3 O = Boat->GetBoatModel().OriginPosition();
		return FVector2D(O.X, O.Y);
	}
	if (PC && PC->PlayerCameraManager) return SailingFrame::ToMap(GetWorld(), PC->PlayerCameraManager->GetCameraLocation());
	return SailingFrame::OriginM(GetWorld());
}

void ASailingGameMode::PublishRenderOrigin()
{
	if (!WorldCollection || !GetWorld()) return;
	const FVector O = SailingFrame::OriginCm(GetWorld());
	UKismetMaterialLibrary::SetVectorParameterValue(this, WorldCollection, TEXT("RenderOrigin"), FLinearColor(float(O.X), float(O.Y), float(O.Z), 0.f));
}

bool ASailingGameMode::RecentreAt(double NorthM, double EastM)
{
	UWorld* World = GetWorld();
	if (!World) return false;
	const FIntVector To(int32(FMath::RoundToInt64(NorthM * CmPerMeter)), int32(FMath::RoundToInt64(EastM * CmPerMeter)), 0);
	if (To == World->OriginLocation) return true;
	const double Start = FPlatformTime::Seconds();
	// The engine shifts every actor, component and render primitive by the difference in one go (UWorld::SetNewWorldOrigin);
	// the physics is in the map frame and does not move.
	// The scene's own shift is one render command (FScene::ApplyWorldOffset); two markers around it time it there.
	TSharedRef<double, ESPMode::ThreadSafe> RenderStart = MakeShared<double, ESPMode::ThreadSafe>(0.0);
	ENQUEUE_RENDER_COMMAND(SailingRecentreStart)([RenderStart](FRHICommandListImmediate&) { *RenderStart = FPlatformTime::Seconds(); });
	if (!World->SetNewWorldOrigin(To)) return false;
	ENQUEUE_RENDER_COMMAND(SailingRecentreEnd)([RenderStart](FRHICommandListImmediate&)
	{
		SAIL_LOG(Display, TEXT("World streaming: the scene's shift took %.2f ms of render thread"), (FPlatformTime::Seconds() - *RenderStart) * 1000.0);
	});
	PublishRenderOrigin();
	const double Ms = (FPlatformTime::Seconds() - Start) * 1000.0;
	LongestRecentreMs = FMath::Max(LongestRecentreMs, Ms);
	++Recentres;
	SAIL_LOG(Display, TEXT("World streaming: render origin to %.1f N %.1f E km (%.2f ms)"), NorthM / 1000.0, EastM / 1000.0, Ms);
	return true;
}

void ASailingGameMode::MarchWindow(double X, double Y)
{
	if (bWindowMarching || !Lake.IsLoaded()) return;
	bWindowMarching = true;
	++WindowMarches;
	const Sailing::FLakeTerrain Window = Lake.Terrain.WindowAround(X, Y, PhysicsWindow.HalfM);   // a snapshot: shares the tiles
	const bool bFetch = SeaFetch.IsValid();
	const bool bMask = Ocean.IsValid() && bOceanConfigured;
	const double SwellFrom = bMask ? Ocean->GetParams().SwellFromRad : 0.0, Hs = bMask ? Ocean->SignificantHeight() : 0.0;
	const double ShelterFrom = WeatherState.Wind.FromDegrees * Sailing::kDegToRad;
	const std::vector<Sailing::FShelterObstacle>* Obstacles = &ShelterObstacles;
	PendingWindow = Async(EAsyncExecution::ThreadPool, [Window, X, Y, bFetch, bMask, SwellFrom, Hs, ShelterFrom, Obstacles]()
	{
		const double Start = FPlatformTime::Seconds();
		FWindowGrids G;
		G.CenterX = X;
		G.CenterY = Y;
		G.ShelterFrom = ShelterFrom;
		if (bFetch)
		{
			TSharedPtr<Sailing::FSeaFetch, ESPMode::ThreadSafe> Fetch = MakeShared<Sailing::FSeaFetch, ESPMode::ThreadSafe>();
			Fetch->Build(Window);
			G.Fetch = Fetch;
		}
		if (bMask)
		{
			G.Mask = Sailing::FOcean::MakeMask(Window, SwellFrom, Hs);
			G.bMask = true;
		}
		G.Shelter = MakeShared<Sailing::FShelterMap>();
		G.Shelter->Build(Window, ShelterFrom, 40.0, Obstacles);
		G.Ms = (FPlatformTime::Seconds() - Start) * 1000.0;
		return G;
	});
}

void ASailingGameMode::UpdateStreaming()
{
	if (!Streamer.IsStarted()) return;
	const FVector2D At = GetFollowPoint();
	Streamer.Tick(At.X, At.Y);
	// The render frame: moved when the boat is kRecentreM from its origin, to the lattice point nearest her.
	const FVector2D Origin = SailingFrame::OriginM(GetWorld());
	double NX, NY;
	bool bMoved = false;
	if (Sailing::NeedsRecentre(Origin.X, Origin.Y, At.X, At.Y, NX, NY)) bMoved = RecentreAt(NX, NY);
	if (!Lake.bStreamed) return;
	// The physics' window: its grids, when a march has finished; a new march when the boat has left its core, or the
	// render origin has moved.
	if (bWindowMarching && PendingWindow.IsReady())
	{
		FWindowGrids G = PendingWindow.Consume();
		bWindowMarching = false;
		PhysicsWindow.CenterX = G.CenterX;
		PhysicsWindow.CenterY = G.CenterY;
		PhysicsWindow.bValid = true;
		if (G.Fetch.IsValid())
		{
			SeaFetch = G.Fetch;
			SeaMapKnots = -1.0;   // the sea map again on the new fetch
		}
		if (G.bMask && Ocean.IsValid()) Ocean->SetMask(MoveTemp(G.Mask));
		if (G.Shelter.IsValid())
		{
			Shelter = G.Shelter;
			Wind.SetShelter(Shelter.Get());
		}
		SAIL_LOG(Display, TEXT("World streaming: physics window at %.1f N %.1f E km marched in %.0f ms (worker)"), G.CenterX / 1000.0, G.CenterY / 1000.0, G.Ms);
	}
	if (!bWindowMarching && (bMoved || !PhysicsWindow.Contains(At.X, At.Y))) MarchWindow(At.X, At.Y);
	else if (!bWindowMarching && bWindowStale) MarchWindow(PhysicsWindow.CenterX, PhysicsWindow.CenterY);
	if (bWindowMarching) bWindowStale = false;
}

double ASailingGameMode::GetRenderTime() const
{
	static SailingArgs::FCachedFlag ClassicClockArg(TEXT("SailingClassicClock")); // measuring: the world drawn in whole steps
	return ClassicClockArg.Get() ? Clock.GetTime() : Clock.GetRenderTime();
}

void ASailingGameMode::AdvanceClock(float DeltaSeconds)
{
	if (ClockFrame == GFrameCounter) return;
	ClockFrame = GFrameCounter;
	if (!GetWorld()->IsPaused() && !IsWorldHeld()) Clock.Advance(DeltaSeconds);
}

int32 ASailingGameMode::CentralEuropeanOffsetHours(const FDateTime& Date)
{
	// world-marseille: central European time, +1, and +2 from the last Sunday of March to the last Sunday of October (the
	// change is at 01:00 UTC; by the day is close enough for a sailing day's clock).
	auto LastSunday = [](int32 Year, int32 Month)
	{
		const FDateTime Last(Year, Month, FDateTime::DaysInMonth(Year, Month));
		return Last.GetDay() - (int32(Last.GetDayOfWeek()) + 1) % 7;   // EDayOfWeek: Monday 0 .. Sunday 6
	};
	const int32 Y = Date.GetYear(), M = Date.GetMonth(), D = Date.GetDay();
	const bool bSummer = (M > 3 && M < 10) || (M == 3 && D >= LastSunday(Y, 3)) || (M == 10 && D < LastSunday(Y, 10));
	return bSummer ? 2 : 1;
}

int32 ASailingGameMode::WorldIndexFromName(const FString& Name)
{
	// 0 or "Lake", 1 or "Galveston", 2 or "Gulf", 3 or "Marseille", 4 or "TexasCoast" (world streaming: the bay and the
	// Gulf passage as one streamed coast).
	if (Name.Equals(TEXT("MiamiBimini"), ESearchCase::IgnoreCase) || Name == TEXT("5")) return 5;
	if (Name.StartsWith(TEXT("Texas"), ESearchCase::IgnoreCase) || Name == TEXT("4")) return 4;
	if (Name.StartsWith(TEXT("Mars"), ESearchCase::IgnoreCase) || Name == TEXT("3")) return 3;
	return (Name.StartsWith(TEXT("Gulf"), ESearchCase::IgnoreCase) || Name == TEXT("2")) ? 2
		: ((Name.StartsWith(TEXT("Galv"), ESearchCase::IgnoreCase) || Name == TEXT("1")) ? 1 : 0);
}

const TCHAR* ASailingGameMode::WorldFileName(int32 World)
{
	if (World == 5) return TEXT("MiamiBimini");
	if (World == 4) return TEXT("TexasCoast");
	return World == 3 ? TEXT("Marseille") : (World == 2 ? TEXT("GulfPassage") : (World == 1 ? TEXT("GalvestonBay") : TEXT("RayHubbard")));
}

const TCHAR* ASailingGameMode::WorldDisplayName(int32 World)
{
	if (World == 5) return TEXT("Miami to Bimini");
	if (World == 4) return TEXT("Texas coast (Clear Lake to Freeport, streamed)");
	return World == 3 ? TEXT("Marseille (Vieux-Port, Frioul, the Calanques)") : (World == 2 ? TEXT("Gulf passage (Galveston to Freeport)")
		: (World == 1 ? TEXT("Galveston Bay (Clear Lake, Kemah)") : TEXT("Lake Ray Hubbard (Lakeside YC)")));
}

int ASailingGameMode::EasternOffset(const FDateTime& Date)
{
	const int M = Date.GetMonth();
	const int Sunday = Date.GetDay() - (int(Date.GetDayOfWeek()) + 1) % 7;
	return ((M > 3 && M < 11) || (M == 3 && Sunday >= 8) || (M == 11 && Sunday < 1)) ? -4 : -5;
}

FDateTime ASailingGameMode::NextMorning(double Unix, int CurrentOffset)
{
	const auto Local = FDateTime::FromUnixTimestamp(int64(Unix) + CurrentOffset*3600);
	const auto Morning = Local.GetDate() + FTimespan::FromHours(7);
	return Local < Morning ? Morning : Morning + FTimespan::FromDays(1);
}

bool ASailingGameMode::StayOvernight(FString& Message)
{
	const auto* PC = GetWorld()->GetFirstPlayerController();
	const auto* Player = PC ? Cast<ASailboatPawn>(PC->GetPawn()) : nullptr;
	if (!Player || !Player->IsAtGuestPier() || Lake.GuestQuay.IsEmpty() || bScene || bPreviewing)
	{
		Message = TEXT("Secure both guest lines before staying overnight");
		return false;
	}
	const double Now = GetUnixTime();
	const FDateTime Morning = NextMorning(Now, UtcOffsetHours);
	const double End = double(Morning.ToUnixTimestamp()) - EasternOffset(Morning)*3600.;
	const auto Here = Player->GetMapPosition();
	const double DatumDepth = Lake.Terrain.GetLevelBelowPool() - Lake.Terrain.HeightAt(Here.X,Here.Y);
	const double Draft = Player->GetBoatModel().GetConfig().Draft;
	// Include the intervening lows, even when both endpoints are near high water.
	double Lowest = FMath::Min(TideHeight, Lake.Tides.HeightAt(Here.X, Here.Y, End));
	Sailing::FTideEvent Event;
	for (double T = Now; T < End && Lake.Tides.NextExtreme(Here.X,Here.Y,T,Event) && Event.Time < End; )
	{
		Lowest = FMath::Min(Lowest, Event.Value);
		T = FMath::Max(T + 60., Event.Time + 60.);
	}
	if (DatumDepth + Lowest < Draft + .25)
	{
		Message = TEXT("Overnight low tide leaves too little keel clearance");
		return false;
	}
	// Reset the weather day without advancing physics, traffic or race timers.
	SessionDate = Morning.GetDate();
	bSessionDate = bMarinaMorning = true;
	ApplyWeatherSettings(GetSimTime());
	UpdateTide();
	Message = FString::Printf(TEXT("%s 07:00 • Stayed %.1f h • %.1f m under keel"),
		*Morning.ToString(TEXT("%Y-%m-%d")), (End-Now)/3600., DatumDepth + TideHeight - Draft);
	SAIL_LOG(Display, TEXT("Marina stay: %s, local %.3f, day %d"), *Message, GetLocalHour(), DayOfYear);
	return true;
}

double ASailingGameMode::GetLocalHour() const
{
	const double Local = GetUnixTime() + UtcOffsetHours * 3600.0;
	double Hours = FMath::Fmod(Local / 3600.0, 24.0);
	return Hours < 0.0 ? Hours + 24.0 : Hours;
}

const FChartData& ASailingGameMode::GetChart() const
{
	if (!bChartTried && Lake.IsCoast())
	{
		bChartTried = true;
		Chart.Load(FLakeData::DefaultDirectory() / (Lake.FileName + TEXT(".chart.json")));
	}
	return Chart;
}

double ASailingGameMode::GetDrawnHour() const
{
	return DrawnHourOverride >= 0.0 ? DrawnHourOverride : WeatherState.HourOfDay;
}

bool ASailingGameMode::IsDark() const
{
	static SailingArgs::FCachedFlag LightsOnArg(TEXT("SailingLightsOn")); // screenshots, debugging
	const bool bForceOn = LightsOnArg.Get();
	double Elevation = 0.0, Azimuth = 0.0;
	ASailingEnvironment::SunPosition(GetDrawnHour(), DayOfYear, Lake.Latitude, Lake.Longitude, UtcOffsetHours, Elevation, Azimuth);
	return bForceOn || Elevation < -1.0 || WeatherState.VisibilityKm < 2.0;
}

void ASailingGameMode::UpdateTide()
{
	if (!Lake.IsTidal()) return;
	// The water level at the boat: the terrain (and everything on it) moves down as the tide rises, so the water
	// surface stays at zero; the physics sees the same bed through the terrain's level offset.
	double X = 0.0, Y = 0.0;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (const APawn* P = PC->GetPawn())
		{
			const FVector2D At = SailingFrame::ToMap(GetWorld(), P->GetActorLocation());
			X = At.X;
			Y = At.Y;
		}
	}
	TideHeight = Lake.Tides.HeightAt(X, Y, GetUnixTime());
	static double StepEvery = -1.0;
	static uint32 StepEveryGen = MAX_uint32;
	if (StepEveryGen != SailingArgs::Generation())
	{
		StepEveryGen = SailingArgs::Generation();
		StepEvery = 0.0;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingTideStepEvery="), StepEvery);
	}
	TideHeight += ForcedTideStep(GetWorld()->GetTimeSeconds(), StepEvery);
	if (FMath::Abs(GetUnixTime() - NextTideUpdate) > 60.0)
	{
		NextTideUpdate = GetUnixTime();
		bHasNextTide = Lake.Tides.NextExtreme(X, Y, GetUnixTime(), NextTide);
	}
	Lake.Terrain.SetLevelBelowPool(-TideHeight);
	TideStepHeld = bTideStepHeld ? TideStepWithDeadBand(TideStepHeld, TideHeight) : TideStepped(TideHeight);
	bTideStepHeld = true;
	if (!TerrainActor.IsValid())
	{
		for (TActorIterator<ALakeTerrainActor> It(GetWorld()); It; ++It) TerrainActor = *It;
	}
	if (TerrainActor.IsValid())
	{
		// In 2 cm steps, like the rest of the world kit: moving the actor re-uploads every instance under it (the shore's
		// reeds, houses and docks, some 300,000 on Galveston Bay), and doing that each frame cost the render thread 20 ms.
		const FVector At = SailingFrame::MapAnchor(GetWorld(), -TideStepHeld);   // the map's origin, in the render frame
		if (!TerrainActor->GetActorLocation().Equals(At, 0.1))
		{
			TerrainActor->SetActorLocation(At);
			SAIL_LOG(Display, TEXT("Tide step: the followers stand at %.0f cm (frame %llu)"), GetTideFollowZ(), uint64(GFrameCounter));
		}
	}
}

bool ASailingGameMode::GetLaunchSpot(FLaunchSpot& Out) const
{
	if (NearShipStart) { Out = *NearShipStart; return true; }
	// -SailingStartAt=<north m>,<east m>,<heading deg> overrides (tests, screenshots).
	FString At;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingStartAt="), At, false))
	{
		TArray<FString> Parts;
		At.ParseIntoArray(Parts, TEXT(","));
		if (Parts.Num() >= 3)
		{
			Out = { TEXT("Command line"), FCString::Atod(*Parts[0]), FCString::Atod(*Parts[1]), FCString::Atod(*Parts[2]) };
			return true;
		}
	}
	if (Lake.LaunchSpots.Num() == 0) return false;
	Out = Lake.LaunchSpots[FMath::Clamp(USailingSettings::Get()->LaunchSpot, 0, Lake.LaunchSpots.Num() - 1)];
	// docs/jclass-14/: a boat whose keel the spot is too shallow for (Bluebonnet at a Galveston marina, from a saved session
	// or a lesson's spot), or too big for the room it has (the frigate off a marina, docs/frigate-physics/), starts at the
	// world's deepest spot she fits instead; the Boat screen won't offer it there.
	const int32 KeelBoat = USailingSettings::Get()->BoatType;
	if (KeelBoat >= 0 && KeelBoat < int32(Sailing::EBoatType::Count))
	{
		const Sailing::FBoatConfig Cfg = Sailing::FBoatConfig::Make(Sailing::EBoatType(KeelBoat));
		auto Fits = [&](const FLaunchSpot& S) { return LaunchSpotFits(S.DepthM, Cfg.Draft, S.ClearM, Cfg.LengthOverall); };
		if (!Fits(Out))
		{
			const FLaunchSpot* Best = nullptr;
			for (const FLaunchSpot& S : Lake.LaunchSpots) if (Fits(S) && (!Best || S.DepthM > Best->DepthM)) Best = &S;
			// (None fits: the deepest, as before.)
			if (!Best) for (const FLaunchSpot& S : Lake.LaunchSpots) if (!Best || S.DepthM > Best->DepthM) Best = &S;
			if (Best) Out = *Best;
		}
	}
	return true;
}

void ASailingGameMode::UpdateShelter()
{
	if (!Lake.IsLoaded()) return;
	if (bShelterBuilding && PendingShelter.IsReady())
	{
		Shelter = PendingShelter.Get();
		Wind.SetShelter(Shelter.Get());
		bShelterBuilding = false;
	}
	// Rebuild the lee map on a worker thread when the wind has swung more than 8 degrees.
	const double From = WeatherState.Wind.FromDegrees * Sailing::kDegToRad;
	if (!bShelterBuilding && (!Shelter || FMath::Abs(Sailing::WrapAngle(Shelter->GetFromRadians() - From)) > 8.0 * Sailing::kDegToRad))
	{
		bShelterBuilding = true;
		// A copy (it shares the heights): a streamed world's tiles may change while the worker reads. On a streamed world,
		// the physics' window.
		const Sailing::FLakeTerrain Terrain = DerivedTerrain(PhysicsWindow.CenterX, PhysicsWindow.CenterY);
		// W1: houses shelter the water too (their ridge above the water, their wings' extent).
		if (ShelterObstacles.empty())
		{
			for (const FLakeHouse& H : Lake.Houses)
			{
				Sailing::FShelterObstacle O;
				O.X = H.X;
				O.Y = H.Y;
				O.Top = FMath::Max(Lake.Terrain.HeightAt(H.X, H.Y), 0.15) + FMath::Max(H.Ridge, H.Eave);
				O.Radius = 4.0;
				for (const FLakeHouse::FWing& W : H.Wings) O.Radius = FMath::Max(O.Radius, double(FMath::Max(W.HalfLength, W.HalfWidth)) + FVector2D(W.X - H.X, W.Y - H.Y).Size());
				ShelterObstacles.push_back(O);
			}
		}
		const std::vector<Sailing::FShelterObstacle>* Obstacles = &ShelterObstacles;
		PendingShelter = Async(EAsyncExecution::ThreadPool, [Terrain, From, Obstacles]()
		{
			const double Start = FPlatformTime::Seconds();
			TSharedPtr<Sailing::FShelterMap> Map = MakeShared<Sailing::FShelterMap>();
			Map->Build(Terrain, From, 40.0, Obstacles);
			SAIL_LOG(Display, TEXT("Shelter map for wind from %.0f built in %.0f ms"), FMath::RadiansToDegrees(From), (FPlatformTime::Seconds() - Start) * 1000.0);
			return Map;
		});
	}
}

void ASailingGameMode::ApplyConditions(const FSailConditions& C)
{
	// #624 QA: Apply on the session's own conditions (unchanged, or changed and changed back) keeps the weather as it was:
	// its clock from before any preview. A real change starts the timeline over, as a new session does.
	const USailSessionSubsystem* Session = USailSessionSubsystem::Get(this);
	TOptional<double> Keep;
	if (Session && Session->bHasActive && SailShowroom::SameConditions(C, Session->Active.Conditions))
	{
		Keep = bPreviewing ? PreviewRestore.WeatherStartTime : WeatherStartTime;
	}
	if (bPreviewing && Keep && PreviewRestore.bWasMarinaMorning)
	{
		bMarinaMorning = true;
		SessionDate = PreviewRestore.SessionDate;
	}
	bPreviewing = false; // the preview, if any, is now the session's
	ApplyConditionsLocal(C, Keep);
	if (USailSessionSubsystem* Active = USailSessionSubsystem::Get(this)) Active->Active.Conditions = C;
}

void ASailingGameMode::PreviewConditions(const FSailConditions& C)
{
	// The PC's Conditions screen re-previews at 5 Hz: the same conditions again cost nothing.
	if (bPreviewing && SailShowroom::SameConditions(C, LastPreviewed)) return;
	LastPreviewed = C;
	if (!bPreviewing)
	{
		// What Back (or the gallery's close) goes back to: the weather's inputs as they are now.
		bPreviewing = true;
		FWeatherInputs& R = PreviewRestore;
		R.Preset = uint8(USailingSettings::Get()->WeatherPreset);
		R.StartHour = USailingSettings::Get()->StartHour;
		R.WindOverrideKnots = WindOverrideKnots;
		R.WindFromOverride = WindFromOverride;
		R.GustOverride = GustOverride;
		R.bGustLabel = bGustLabel;
		R.RealDayDate = RealDayDate;
		R.bRealDayHour = bRealDayHour;
		R.SessionDate = SessionDate;
		R.bSessionDate = bSessionDate;
		R.bWasMarinaMorning = bMarinaMorning;
		R.bWindArgsRead = bWindArgsRead;
		R.bOceanGale = bOceanGale;
		R.SkyRainRate = SkyRainRate;
		R.bWaterspouts = bWaterspouts;
		R.WeatherStartTime = WeatherStartTime;
		const USailSessionSubsystem* Session = USailSessionSubsystem::Get(this);
		R.bSessionConditions = Session && Session->bHasActive;
		if (R.bSessionConditions) R.SessionConditions = Session->Active.Conditions;
	}
	const double Start = FPlatformTime::Seconds();
	// #623 follow-up: a preview that lands back on the session's own conditions puts the weather back as it was, its clock
	// and the front with it (a real change still starts the weather's timeline over, as a new session would).
	const bool bBack = PreviewRestore.bSessionConditions && SailShowroom::SameConditions(C, PreviewRestore.SessionConditions);
	if (bBack && PreviewRestore.bWasMarinaMorning)
	{
		bMarinaMorning = true;
		SessionDate = PreviewRestore.SessionDate;
	}
	ApplyConditionsLocal(C, bBack ? TOptional<double>(PreviewRestore.WeatherStartTime) : TOptional<double>());
	UE_LOG(LogSailing, Verbose, TEXT("Preview conditions: %.2f ms"), (FPlatformTime::Seconds() - Start) * 1000.0);
	PreviewMsMax = FMath::Max(PreviewMsMax, (FPlatformTime::Seconds() - Start) * 1000.0);
	++PreviewCount;
	if (FPlatformTime::Seconds() >= NextPreviewLog)
	{
		// Once every 2 s at most: what the previews cost (the PC's Conditions screen re-previews at 5 Hz).
		SAIL_LOG(Display, TEXT("Preview conditions: %d applied, the slowest %.2f ms"), PreviewCount, PreviewMsMax);
		NextPreviewLog = FPlatformTime::Seconds() + 2.0;
		PreviewMsMax = 0.0;
		PreviewCount = 0;
	}
}

void ASailingGameMode::EndPreview(bool bKeep)
{
	if (!bPreviewing) return;
	bPreviewing = false;
	SAIL_LOG(Display, TEXT("Conditions: %s (wind %.0f kn gusting %.0f from %.0f, sky %d, %.1f h, %d/%d)"), bKeep ? TEXT("kept") : TEXT("put back"),
		LastPreviewed.WindKn, LastPreviewed.GustKn, LastPreviewed.WindFromDeg, int32(LastPreviewed.Sky), LastPreviewed.LocalHour, LastPreviewed.Month, LastPreviewed.Day);
	if (bKeep) return;
	const FWeatherInputs& R = PreviewRestore;
	USailingSettings::Get()->WeatherPreset = ESailingWeather(R.Preset);
	USailingSettings::Get()->StartHour = R.StartHour;
	WindOverrideKnots = R.WindOverrideKnots;
	WindFromOverride = R.WindFromOverride;
	GustOverride = R.GustOverride;
	bGustLabel = R.bGustLabel;
	RealDayDate = R.RealDayDate;
	bRealDayHour = R.bRealDayHour;
	SessionDate = R.SessionDate;
	bSessionDate = R.bSessionDate;
	bMarinaMorning = R.bWasMarinaMorning;
	bWindArgsRead = R.bWindArgsRead;
	bOceanGale = R.bOceanGale;
	bWaterspouts = R.bWaterspouts;
	SkyRainRate = R.SkyRainRate;
	// #623 follow-up: put back, the weather keeps its clock (the front where it was), not a timeline started over.
	ApplyWeatherSettings(R.WeatherStartTime);
}

FString ASailingGameMode::GetWeatherDisplayName() const
{
	if (bOceanGale && !bScene && Weather.GetPreset() == EWeatherPreset::Mistral) return USailSessionSubsystem::SkyName(ESailSky::Gale);
	// docs/hurricane/: "Hurricane, outer bands", "Hurricane, rain band", "... eyewall", "... eye".
	if (Weather.GetPreset() == EWeatherPreset::Hurricane && HurricaneZone != Sailing::EHurricaneZone::Outside)
		return FString::Printf(TEXT("Hurricane, %hs"), Sailing::FHurricane::ZoneName(HurricaneZone));
	if (bWaterspouts && !bScene) return USailSessionSubsystem::SkyName(ESailSky::Waterspouts);   // docs/waterspouts/
	// docs/rain-hits/: the Rain preset held at a gentler rate is named for its sky.
	if (SkyRainRate >= 0.0 && !bScene && Weather.GetPreset() == EWeatherPreset::Rain)
		return USailSessionSubsystem::SkyName(SkyRainRate < 3.0 ? ESailSky::LightRain : ESailSky::SteadyRain);
	return FString(UTF8_TO_TCHAR(WeatherPresetName(Weather.GetPreset())));
}

void ASailingGameMode::ApplyConditionsLocal(const FSailConditions& C, TOptional<double> KeepWeatherStartTime)
{
	// The same weather path as a new session, without the reload: preset by sky, start hour, wind speed, direction, gusts.
	USailingSettings* Settings = USailingSettings::Get();
	Settings->WeatherPreset = ESailingWeather(USailSessionSubsystem::WeatherPresetFor(C.Sky));
	Settings->StartHour = FMath::Clamp(C.LocalHour, 5.f, 22.f);
	RealDayDate = C.RealDay;
	bRealDayHour = true;
	WindOverrideKnots = C.RealDay.IsEmpty() ? FMath::Max(C.WindKn, 0.5f) : 0.f;
	WindFromOverride = C.RealDay.IsEmpty() ? C.WindFromDeg : NAN;
	GustOverride = C.RealDay.IsEmpty() ? FMath::Clamp(C.GustKn / FMath::Max(C.WindKn, 1.f) - 1.f, 0.f, 1.f) : NAN;
	bGustLabel = C.RealDay.IsEmpty();
	bOceanGale = C.Sky == ESailSky::Gale;
	SkyRainRate = USailSessionSubsystem::RainRateFor(C.Sky);   // docs/rain-hits/
	const bool bWereSpouts = bWaterspouts;
	bWaterspouts = C.Sky == ESailSky::Waterspouts && Lake.bOcean;
	if (bWaterspouts && !bWereSpouts) WaterspoutSpawner.Reset();   // the first spout within a minute again
	if (!(KeepWeatherStartTime && bMarinaMorning))
		SessionDate = FDateTime(FDateTime::Now().GetYear(), FMath::Clamp(C.Month, 1, 12), 1) + FTimespan::FromDays(FMath::Max(C.Day, 1) - 1);
	bSessionDate = true;
	bWindArgsRead = true;   // the session's values stand
	ApplyWeatherSettings(KeepWeatherStartTime);
}

std::shared_ptr<const FWeatherDay> ASailingGameMode::LoadRealDay(const FString& Date)
{
	TArray<uint8> Bytes;
	const FString Path = FPaths::ProjectContentDir() / TEXT("TerrainData") / TEXT("Weather") / (Date + TEXT(".wxday"));
	if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent)) return nullptr;
	auto Day = std::make_shared<FWeatherDay>();
	std::string Error;
	if (!Day->LoadFromMemory(Bytes.GetData(), size_t(Bytes.Num()), &Error))
	{
		SAIL_LOG(Warning, TEXT("SailingDay: %s: %hs"), *Path, Error.c_str());
		return nullptr;
	}
	return Day;
}

void ASailingGameMode::ApplyWeatherSettings(TOptional<double> KeepWeatherStartTime)
{
	const USailingSettings* Settings = USailingSettings::Get();
	float WeatherOffset = 0.f;
	const bool bWeatherTimeArg = FParse::Value(SailingArgs::Dev(), TEXT("SailingWeatherTime="), WeatherOffset);
	// Feedback #21 (Bean: "real sea, storm arrives sooner"): a played storm day starts half a minute before the gust front
	// reaches the boat. Benches, captures and stills pass -SailingWeatherTime (or -SailingStormDelay) and keep their timing.
	if (!bWeatherTimeArg && !KeepWeatherStartTime && RealDayDate.IsEmpty() && !bScene
		&& FCString::Strifind(SailingArgs::Dev(), TEXT("SailingStormDelay=")) == nullptr)
	{
		WeatherOffset = float(FWeatherSystem::SessionStartTime(EWeatherPreset(Settings->WeatherPreset)));
	}
	WeatherStartTime = KeepWeatherStartTime ? *KeepWeatherStartTime : GetSimTime() - WeatherOffset;
	// The storm's timeline is set for the boat's start (the gust front reaches it at kFrontArrives); before Visual V5 it
	// was the map origin, so a start away from the club met the front a minute or more early.
	FLaunchSpot Start;
	const bool bStart = GetLaunchSpot(Start);
	// -SailingStormDelay=<s> (stills, Graphics G1): the front reaches the start that much later, so a capture a few seconds
	// in sees the storm still kilometres off (the point it reaches at kFrontArrives moved back up its track, toward 290 deg,
	// where it comes from).
	double StormDelay = 0.0;
	FParse::Value(SailingArgs::Dev(), TEXT("SailingStormDelay="), StormDelay);
	const double TrackRad = FMath::DegreesToRadians(290.0);
	const double Shift = FWeatherSystem::StormFrontSpeed() * StormDelay;
	// W5b: a real day replaces the preset (its storm, if any, reaches the start when it reached the lake).
	if (!KeepWeatherStartTime) bMarinaMorning = false;
	double StartHour = bMarinaMorning ? 7. : Settings->StartHour;
	// The baked day is read once per date (the Conditions screen re-previews at 5 Hz).
	if (RealDayDate.IsEmpty() || Settings->World != 0) { RealDay.reset(); RealDayLoaded.Reset(); }
	else if (!RealDay || RealDayLoaded != RealDayDate)
	{
		RealDay = LoadRealDay(RealDayDate);
		RealDayLoaded = RealDay ? RealDayDate : FString();
		if (!RealDay) SAIL_LOG(Warning, TEXT("SailingDay: no baked day %s in Content/TerrainData/Weather"), *RealDayDate);
	}
	// docs/rain-hits/: the Rain preset's rate: the sky's (Light rain 1.5 mm/h, Steady rain 5), or -SailingRainRate=<mm/h> for
	// the look grid (with -SailingWeather=Rain); neither: the preset's own 18.
	{
		double RainRate = SkyRainRate;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingRainRate="), RainRate);
		Weather.SetRainRate(RainRate);
	}
	if (RealDay)
	{
		if (!bRealDayHour) StartHour = RealDay->StartHour;
		Weather.ConfigureDay(RealDay, uint32(FMath::Max(Settings->WeatherSeed, 1)), StartHour, bStart ? Start.X : 0.0, bStart ? Start.Y : 0.0);
	}
	else
	{
		Weather.Configure(EWeatherPreset(Settings->WeatherPreset), uint32(FMath::Max(Settings->WeatherSeed, 1)), StartHour,
			(bStart ? Start.X : 0.0) + FMath::Cos(TrackRad) * Shift, (bStart ? Start.Y : 0.0) + FMath::Sin(TrackRad) * Shift);
	}
	// Prologue step 4: in the scene's stand-in world its wind comes from where that world has the open water
	// (setting.world_stand_in.wind_from_deg); a scene runs its weather on cue (UpdateScene), not on the preset's timeline.
	Weather.SetPrevailingFrom(std::numeric_limits<double>::quiet_NaN());
	static SailingArgs::FCachedFlag ClassicOceanGaleArg(TEXT("SailingClassicOceanGale"));
	if (bScene)
	{
		const Sailing::FSceneSetting& Set = Scene.GetSetting();
		if (!Set.WorldStandIn.empty() && Set.WorldStandInWindFromDeg >= 0.0 && Settings->World == WorldIndexFromName(UTF8_TO_TCHAR(Set.WorldStandIn.c_str())))
			Weather.SetPrevailingFrom(Set.WorldStandInWindFromDeg);
		Weather.ClearCues();
		SceneWeatherSerial = -1;
	}
	// docs/ocean-gale/: the Ocean gale card (bOceanGale: the conditions' sky is Gale) sails the mistral's gale outside the
	// prologue. Its sea comes with the wind the card chose (the mistral's own is from 320 deg: off the land on the Texas
	// coast, where the ocean mask shuts the big sea out), and the gale holds: the squall line comes through about four
	// minutes in, then the deck stays (the uncued timeline cleared at 5.5 minutes and eased the wind 12%).
	// -SailingClassicOceanGale keeps the uncued timeline. -SailingWeather=Mistral runs are unchanged.
	else if (bOceanGale && EWeatherPreset(Settings->WeatherPreset) == EWeatherPreset::Mistral && !ClassicOceanGaleArg.Get())
	{
		if (!FMath::IsNaN(WindFromOverride)) Weather.SetPrevailingFrom(WindFromOverride);
		Weather.CueClearing(1.0e18);   // never (FWeatherSystem's own "never")
	}
	// docs/hurricane/: the storm is put so the start has the chosen wind (the session's or -SailingWind=, else Force 9) from
	// the chosen direction (else the east-southeast): its outer bands, the centre about 120 km off in the Gulf. Set piece:
	// -SailingHurricaneEye=<minutes> puts the start on the storm's track with the eye reaching her then (time-compressed).
	if (!RealDay && EWeatherPreset(Settings->WeatherPreset) == EWeatherPreset::Hurricane)
	{
		double EyeMinutes = 0.0;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingHurricaneEye="), EyeMinutes);
		// docs/big-seas/: with big seas on, the ladder carries seas to about 14 m without visible repeats: the cap rises to 12 m.
		HurricaneSeaCapM = BigSeasOn() ? kBigSeasHurricaneCapM : Sailing::FHurricane::kSeaCapM;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingHurricaneSeaCap="), HurricaneSeaCapM);
		Weather.SetHurricaneStart(WindOverrideKnots > 0.f ? double(WindOverrideKnots) : FWeatherSystem::kHurricaneStartKnots,
			FMath::IsNaN(WindFromOverride) ? FWeatherSystem::kHurricaneFromDeg : double(WindFromOverride), FMath::Max(EyeMinutes, 0.0));
		const Sailing::FHurricane& H = Weather.GetHurricane();
		SAIL_LOG(Display, TEXT("Hurricane: %.0f kn at %.0f km, centre moving %03.0f at %.1f m/s (x%.1f), Rmax %.0f km"),
			H.VmaxKnots, FMath::Sqrt(FMath::Square(H.X0 - (bStart ? Start.X : 0.0)) + FMath::Square(H.Y0 - (bStart ? Start.Y : 0.0))) / 1000.0,
			H.TrackDeg, H.TrackMs, H.TimeScale, H.RmaxM / 1000.0);
	}

	// The clock: today's date (or -SailingDate=YYYY-MM-DD) at the start time, in this machine's time zone (Texas).
	FDateTime Date = bSessionDate ? SessionDate : FDateTime::Now();
	FString DateArg;
	if (!bMarinaMorning && FParse::Value(SailingArgs::Dev(), TEXT("SailingDate="), DateArg))
	{
		TArray<FString> Parts;
		DateArg.ParseIntoArray(Parts, TEXT("-"));
		if (Parts.Num() == 3) Date = FDateTime(FCString::Atoi(*Parts[0]), FCString::Atoi(*Parts[1]), FCString::Atoi(*Parts[2]));
	}
	if (RealDay) Date = FDateTime(RealDay->Year(), RealDay->Month(), RealDay->DayOfMonth());
	UtcOffsetHours = Lake.TimeZone == TEXT("Europe/Paris") ? CentralEuropeanOffsetHours(Date)
		: FMath::RoundToInt((FDateTime::Now() - FDateTime::UtcNow()).GetTotalHours());
	if (Lake.TimeZone == TEXT("America/New_York"))
	{
		UtcOffsetHours = EasternOffset(Date);
	}
	DayOfYear = Date.GetDayOfYear();
	// W1: the wind's calibration and stability follow the month and the water (the lake, or the bay and the Gulf).
	Weather.SetClimate(Date.GetMonth(), Settings->World != 0);
	// docs/night-clouds/: the day's sunset (the sun's upper limb at the horizon, -0.83 deg with refraction), for the
	// cumulus that dies away after it.
	{
		auto Elev = [&](double Hour)
		{
			double El = 0.0, Az = 0.0;
			ASailingEnvironment::SunPosition(Hour, DayOfYear, Lake.Latitude, Lake.Longitude, UtcOffsetHours, El, Az);
			return El + 0.833;
		};
		double Lo = 12.0, Hi = 23.99;
		for (double Hour = 12.0; Hour < 24.0; Hour += 0.25)
		{
			if (Elev(Hour) < 0.0) { Lo = FMath::Max(12.0, Hour - 0.25); Hi = Hour; break; }
		}
		for (int32 I = 0; I < 20; ++I) { const double Mid = 0.5 * (Lo + Hi); (Elev(Mid) > 0.0 ? Lo : Hi) = Mid; }
		SunsetHour = 0.5 * (Lo + Hi);
		Weather.SetSunset(SunsetHour);
		SAIL_LOG(Display, TEXT("Sunset %02d:%02d local (day %d)"), int32(SunsetHour), int32(FMath::Fmod(SunsetHour, 1.0) * 60.0), DayOfYear);
	}
	// #624 QA: the day's clock (sun, HUD, tide) runs from the weather's start, so a kept weather time keeps the hour too.
	ClockBase = WeatherStartTime;
	StartUnix = Sailing::UnixSecondsUtc(Date.GetYear(), Date.GetMonth(), Date.GetDay(), 0, 0) + (StartHour - UtcOffsetHours) * 3600.0;

	// Scale the preset's wind to an explicit base speed when asked (benchmarks, and every session's chosen wind). Nov 11
	// 2026 review (Bean: "fix to hold"): a chosen wind is held, not built through the day by the preset's daily cycle.
	WindScale = 1.0;
	Weather.SetHoldWind(WindOverrideKnots > 0.f);
	FWeatherState Now = Weather.Evaluate(WeatherOffset);
	if (WindOverrideKnots > 0.f && Now.Wind.SpeedKnots > 0.1)
	{
		WindScale = WindOverrideKnots / Now.Wind.SpeedKnots;
	}
	// The label's gusts, the sailor's way (bGustLabel), on the start's calibrated gustiness at the chosen wind.
	GustLabelScale = 1.0;
	if (bGustLabel && !FMath::IsNaN(GustOverride))
	{
		Now.Wind.SpeedKnots *= WindScale;
		GustLabelScale = Sailing::SailorGustScale(Now.Wind, 1.0 + GustOverride);
	}
	UpdateWeather(0.f);
	Waves.SnapToTarget();
}

void ASailingGameMode::ApplyQualitySettings()
{
	const ESailingQuality Quality = USailingSettings::Get()->Quality;
	// docs/slip-clouds/: the clouds' sample scales follow the tier too (a switch from High kept its 0.65 and 0.5).
	for (TActorIterator<ASailingEnvironment> It(GetWorld()); It; ++It) It->ApplyTierCloudScales();
	// The project's own anti-aliasing (DefaultEngine.ini), read before any tier or row has set one.
	static const int32 ProjectAA = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod"))->GetInt();
	// Engine scalability: Low = engine Medium (no Lumen), Medium = High, High = Epic. Then the tier's own console
	// variables (VisualPipeline.h: cloud samples, virtual shadow maps, ray tracing, anti-aliasing and resolution).
	Scalability::FQualityLevels Levels = Scalability::GetQualityLevels();
	Levels.SetFromSingleQualityLevel(QualityScalabilityLevel(Quality));
	Levels.GlobalIlluminationQuality = QualityGIScalabilityLevel(Quality);
	// Settings > Graphics (Bean's playtest): a row set to a tier takes that tier's engine level for its group; Auto (-1)
	// and every measuring run keep the Quality tier's.
	const USailingSettings* S = USailingSettings::Get();
	auto Row = [](int32 V) { const int32 O = USailingSettings::Override(V); return O < 0 ? -1 : FMath::Clamp(O, 0, 3); };
	if (Row(S->ShadowQuality) >= 0) Levels.ShadowQuality = QualityScalabilityLevel(ESailingQuality(Row(S->ShadowQuality)));
	if (Row(S->LightingQuality) >= 0) Levels.GlobalIlluminationQuality = QualityGIScalabilityLevel(ESailingQuality(Row(S->LightingQuality)));
	if (Row(S->ReflectionQuality) >= 0) Levels.ReflectionQuality = QualityScalabilityLevel(ESailingQuality(Row(S->ReflectionQuality)));
	if (Row(S->FoliageQuality) >= 0) Levels.FoliageQuality = QualityScalabilityLevel(ESailingQuality(Row(S->FoliageQuality)));
	if (Row(S->ViewDistanceQuality) >= 0) Levels.ViewDistanceQuality = QualityScalabilityLevel(ESailingQuality(Row(S->ViewDistanceQuality)));
	FParse::Value(SailingArgs::Dev(), TEXT("SailingGI="), Levels.GlobalIlluminationQuality); // measuring
	Scalability::SetQualityLevels(Levels);
	for (const FQualityCVar& C : QualityCVars(Quality))
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(C.Name))
		{
			// Hardware ray tracing only where the RHI has it (Metal on Apple silicon M3 and later, SM6).
			const bool bRayTracing = FCString::Strcmp(C.Name, TEXT("r.RayTracing.Enable")) == 0 || FCString::Strcmp(C.Name, TEXT("r.Lumen.HardwareRayTracing")) == 0;
			const float Value = bRayTracing && !GRHISupportsRayTracing ? 0.f : C.Value;
			// Only on a change: toggling ray tracing recreates every render state.
			if (Var->GetFloat() != Value) Var->Set(Value, ECVF_SetByCode);
		}
	}
	// docs/high-headroom/: High's sun shadow pages at -0.5, not Epic scalability's -1.5 (the Medium tier's level uses 0). At
	// -1.5 the sun's map is about three times the screen's resolution each way; at -0.5 the deck, crew and marina shadows
	// look the same at full resolution, and the crew, slip and coast-day views save 0.9 to 1.3 ms of GPU (interleaved,
	// three pairs each). Only with the Shadows row on Auto (a row set to a tier keeps that tier's level); Ultra keeps -1.5.
	// (Set by code it outranks the scalability level from then on, so on any other tier or row it is put back to that
	// level's own value, BaseScalability.ini's -1.5 at Epic and Cinematic, 0 below, once this has set it.)
	{
		static bool bVsmBiasSet = false;
		const bool bHighAuto = Quality == ESailingQuality::High && Row(S->ShadowQuality) < 0;
		if (bHighAuto || bVsmBiasSet)
		{
			const float Bias = bHighAuto ? -0.5f : (Levels.ShadowQuality >= 3 ? -1.5f : 0.f);
			for (const TCHAR* Name : { TEXT("r.Shadow.Virtual.ResolutionLodBiasDirectional"), TEXT("r.Shadow.Virtual.ResolutionLodBiasDirectionalMoving") })
			{
				if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name); Var && Var->GetFloat() != Bias) Var->Set(Bias, ECVF_SetByCode);
			}
			bVsmBiasSet = true;
		}
	}
	// The Clouds row: that tier's cloud march (samples, tracing resolution, near-ray distance), whatever the Quality tier.
	if (Row(S->CloudQuality) >= 0)
	{
		auto Set = [](const TCHAR* Name, float Value) { if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name); Var && Var->GetFloat() != Value) Var->Set(Value, ECVF_SetByCode); };
		Set(TEXT("r.VolumetricCloud.DistanceToSampleMaxCount"), 15.f);   // the engine's own, unless the cloud tier sets it
		for (const FQualityCVar& C : QualityCVars(ESailingQuality(Row(S->CloudQuality))))
		{
			if (FCString::Strncmp(C.Name, TEXT("r.VolumetricCloud."), 18) == 0 || FCString::Strncmp(C.Name, TEXT("r.VolumetricRenderTarget."), 25) == 0) Set(C.Name, C.Value);
		}
	}
	// The Anti-aliasing row (0 off, 2 TAA, 4 TSR, 5 SMAA); -SailingAA below still wins for measuring. Low sets no method of
	// its own: back on Auto it gets the project's again.
	IConsoleVariable* AAVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod"));
	const int32 AARow = USailingSettings::Override(S->AntiAliasing);
	const int32 DLSS = S->DLSSMode();
	if (DLSS >= 0) AAVar->Set(4, ECVF_SetByCode);          // DLSS takes TSR's place as the temporal upscaler
	else if (AARow >= 0 && AARow < 10) AAVar->Set(AARow, ECVF_SetByCode);
	else if (Quality == ESailingQuality::Low) AAVar->Set(ProjectAA, ECVF_SetByCode);   // Auto, or DLSS where it can't run
	if (IConsoleVariable* DLSSVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.NGX.DLSS.Enable"))) DLSSVar->Set(DLSS >= 0 ? 1 : 0, ECVF_SetByCode);
	// The Motion blur row: on or off over the tier's camera look (ASailingEnvironment::ApplyCameraLook sets the amount).
	// Off by default from the Dec 22 release (USailingSettings::MotionBlur); benches keep the tier's look, and film mode's
	// capture camera keeps its own blur.
	if (const int32 BlurQuality = USailingSettings::BlurQualityFor(S->BlurRow(), CaptureMotionBlurAmount(SailingArgs::Dev()) > 0.f); BlurQuality >= 0)
	{
		IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionBlurQuality"))->Set(BlurQuality, ECVF_SetByCode);
	}
	// Film mode (FilmMode.h): the offline quality boost over the tier (the measuring switches below still win).
	if (IsFilmMode())
	{
		for (const FQualityCVar& C : FilmQualityCVars())
		{
			if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(C.Name); Var && Var->GetFloat() != C.Value) Var->Set(C.Value, ECVF_SetByCode);
		}
	}
	// Measuring (Graphics G1): -SailingCloudMode=<r.VolumetricRenderTarget.Mode> -SailingCloudSamples=<view ray max>.
	int32 CloudMode = -1, CloudSamples = 0;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingCloudMode="), CloudMode))
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricRenderTarget.Mode"))) Var->Set(CloudMode, ECVF_SetByCode);
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingCloudSamples="), CloudSamples))
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VolumetricCloud.ViewRaySampleMaxCount"))) Var->Set(float(CloudSamples), ECVF_SetByCode);
	// Film mode: what the clouds and reflections actually run at, read back (the PC's A/B of -SailingCloudMode=1 against
	// film's 3 looked the same, and nothing in the log said which mode was live).
	if (IsFilmMode() || CloudMode >= 0)
	{
		FString Live;
		for (const TCHAR* Name : { TEXT("r.VolumetricRenderTarget"), TEXT("r.VolumetricRenderTarget.Mode"), TEXT("r.VolumetricRenderTarget.UpsamplingMode"),
			TEXT("r.VolumetricCloud.ViewRaySampleMaxCount"), TEXT("r.Water.SingleLayer.Reflection.DownsampleFactor"), TEXT("r.Lumen.Reflections.DownsampleFactor"),
			TEXT("r.TSR.History.ScreenPercentage"), TEXT("r.AntiAliasingMethod"), TEXT("r.ScreenPercentage") })
		{
			const IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name);
			Live += FString::Printf(TEXT(" %s=%s"), Name, Var ? *Var->GetString() : TEXT("(none)"));
		}
		SAIL_LOG(Display, TEXT("Film quality:%s"), *Live);
	}
	// Measuring (Visual V1): -SailingAA=<0 none, 2 TAA, 4 TSR, 5 SMAA> and -SailingScreenPct=<percent> override the tier.
	int32 AAOverride = -1, PctOverride = -1;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingAA="), AAOverride))
	{
		IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod"))->Set(AAOverride, ECVF_SetByCode);
	}
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingScreenPct="), PctOverride))
	{
		IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"))->Set(PctOverride, ECVF_SetByCode);
	}
	// Graphics G4: the player's resolution scale (Settings > Graphics) fixes the tier's percentage, governor off.
	// NVIDIA DLSS: its mode owns the render scale (the Render scale row and High's governor stand aside).
	else if (S->DLSSMode() >= 0)
	{
		IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"))->Set(USailingSettings::DLSSScreenPercentage(S->DLSSMode()), ECVF_SetByCode);
	}
	else if (USailingSettings::Get()->FixedResolutionScale() > 0)
	{
		IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"))->Set(float(USailingSettings::Get()->FixedResolutionScale()), ECVF_SetByCode);
	}
	USailingSettings::Get()->ApplyDisplay();
	USailingSettings::Get()->ApplyCrashReports();
	if (!GIsAutomationTesting) SailCrashReports::ResendPendingFeedback();   // pc/feedback-send: reports that didn't get through last time
	SailCrashReports::SetPlace(FSailSave::WorldId(S->World), FSailSave::BoatId(S->BoatType));
	{
		// The session log's line for this load (docs/session-log/): what a tester's report needs to place it.
		const USailSessionSubsystem* Session = USailSessionSubsystem::Get(this);
		const bool bSession = Session && Session->bHasActive;
		SAIL_LOG(Display, TEXT("Session: world %s, spot %d, boat %s, mode %s%s, weather %s at %.1f h (seed %d), %s, %s; quality %d, %dx%d (window mode %d), RHI %s, GPU %s"),
			*FSailSave::WorldId(S->World), S->LaunchSpot, *FSailSave::BoatId(S->BoatType),
			bSession ? *USailSessionSubsystem::ModeName(Session->Active.Mode) : TEXT("free"),
			bSession && !Session->Active.SceneId.IsEmpty() ? *(TEXT(" (") + Session->Active.SceneId + TEXT(")")) : TEXT(""),
			*UEnum::GetValueAsString(S->WeatherPreset), S->StartHour, S->WeatherSeed,
			S->IsEasy() ? TEXT("Easy") : TEXT("Realistic"), S->IsFreeSail() ? TEXT("Free Sail") : TEXT("Career"),
			int32(Quality), GSystemResolution.ResX, GSystemResolution.ResY, int32(GSystemResolution.WindowMode),
			GDynamicRHI ? GDynamicRHI->GetName() : TEXT("none"), *GRHIAdapterName);
	}
	int32 LumenHW = -1;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingLumenHW="), LumenHW))
	{
		IConsoleManager::Get().FindConsoleVariable(TEXT("r.RayTracing.Enable"))->Set(LumenHW, ECVF_SetByCode);
		IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.HardwareRayTracing"))->Set(LumenHW, ECVF_SetByCode);
	}
	// Measuring (docs/far-grain-tests/): -SailingCVars="<name>=<value>;..." after everything above, each read back in the log
	// (a refused or unknown name says so), for A/B stills of tier settings that have no switch of their own.
	{
		FString CVarArg;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingCVars="), CVarArg, false))
		{
			for (const TPair<FString, FString>& Pair : ParseMeasureCVars(CVarArg))
			{
				IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(*Pair.Key);
				if (!Var)
				{
					SAIL_LOG(Warning, TEXT("Measure cvar %s: no such console variable"), *Pair.Key);
					continue;
				}
				Var->Set(*Pair.Value, ECVF_SetByCode);
				SAIL_LOG(Display, TEXT("Measure cvar %s: asked %s, live %s%s"), *Pair.Key, *Pair.Value, *Var->GetString(),
					Var->TestFlags(ECVF_ReadOnly) ? TEXT(" (read-only: the renderer may only read it at startup)") : TEXT(""));
			}
		}
	}
	// The Water row: that tier's water (rings and the V4 material), whatever the Quality tier.
	const ESailingQuality WaterTier = Row(S->WaterQuality) >= 0 ? ESailingQuality(Row(S->WaterQuality)) : Quality;
	for (TActorIterator<AWaterSurface> It(GetWorld()); It; ++It)
	{
		It->SetRingCount(WaterTier == ESailingQuality::Low ? 4 : 5);
		It->SetQualityTier(WaterTier == ESailingQuality::Low ? 0 : (WaterTier == ESailingQuality::Medium ? 1 : 2));
	}
	SAIL_LOG(Display, TEXT("Quality %d: AA %d, screen %d%%, VSM %d, ray tracing supported %d enabled %d, Lumen HW %d, Substrate %d"),
		int32(Quality), IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod"))->GetInt(),
		IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"))->GetInt(),
		IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.Enable"))->GetInt(), int32(GRHISupportsRayTracing),
		IConsoleManager::Get().FindConsoleVariable(TEXT("r.RayTracing.Enable"))->GetInt(),
		IConsoleManager::Get().FindConsoleVariable(TEXT("r.Lumen.HardwareRayTracing"))->GetInt(),
		IConsoleManager::Get().FindConsoleVariable(TEXT("r.Substrate"))->GetInt());
	for (TActorIterator<ALakeTerrainActor> It(GetWorld()); It; ++It)
	{
		// The Foliage row: that tier's share of the trees.
		const ESailingQuality TreeTier = Row(S->FoliageQuality) >= 0 ? ESailingQuality(Row(S->FoliageQuality)) : Quality;
		It->SetTreeFraction(TreeTier == ESailingQuality::Low ? 0.35f : (TreeTier == ESailingQuality::Medium ? 0.7f : 1.f));
	}
	// docs/tide-hitch: a coast's tide followers are out of the distance fields only under hardware Lumen.
	if (const int32 Changed = RefreshTideFollowers(GetWorld())) SAIL_LOG(Display, TEXT("Tide followers: %d components in or out of the distance fields"), Changed);
}

double ASailingGameMode::BlowSeaLift()
{
	static uint32 Gen = MAX_uint32;
	static double Lift = Sailing::FWaveField::kBlowLift;
	if (Gen != SailingArgs::Generation())
	{
		Gen = SailingArgs::Generation();
		Lift = Sailing::FWaveField::kBlowLift;
		float Arg = 0.f;
		if (SailingArgs::LastValue(SailingArgs::Dev(), TEXT("SailingBlowSea="), Arg)) Lift = FMath::Clamp(double(Arg), 0.0, 0.5);
		if (FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicBlowSea"))) Lift = 0.0;
	}
	return Lift;
}

void ASailingGameMode::UpdateWeather(float DeltaSeconds)
{
	const bool bEasy = USailingSettings::Get()->IsEasy();
	const double Now = GetSimTime();
	WeatherState = Weather.Evaluate(Now - WeatherStartTime);
	WeatherState.Wind.SpeedKnots *= WindScale;
	// Reference captures: the wind of the real clip (direction it blows from, degrees true; gust intensity as a fraction).
	// Graphics G4: or the session's (InitGame); the command line wins.
	if (!bWindArgsRead)
	{
		bWindArgsRead = true;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingWindFrom="), WindFromOverride);
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingGust="), GustOverride)) bGustLabel = false;
	}
	if (!FMath::IsNaN(WindFromOverride)) WeatherState.Wind.FromDegrees = WindFromOverride;
	if (!FMath::IsNaN(GustOverride) && bGustLabel)
	{
		// A session's label: the calibrated gusts and puffs scaled together so the usual strongest gust is the label's.
		WeatherState.Wind.GustIntensity *= GustLabelScale;
		if (WeatherState.Wind.PuffIntensity > 0.0) WeatherState.Wind.PuffIntensity *= GustLabelScale;
	}
	else if (!FMath::IsNaN(GustOverride))
	{
		// The override is the gusts over the mean (a gust factor less one, the stations' measure): the fine turbulence for
		// that factor, the puffs scaled with it (W1).
		const double Fine = Sailing::GustIntensityForFactor(1.0 + GustOverride);
		const double Scale = WeatherState.Wind.GustIntensity > 1e-6 ? Fine / WeatherState.Wind.GustIntensity : 1.0;
		WeatherState.Wind.GustIntensity = Fine;
		WeatherState.Wind.PuffIntensity = WeatherState.Wind.PuffIntensity >= 0.0 ? WeatherState.Wind.PuffIntensity * FMath::Min(Scale, 3.0) : -1.0;
	}
	if (bEasy)
	{
		// Easy mode (EasyAssists.h): the gusts, puffs and shifts at a fraction of their strength.
		const double Scale = Sailing::FEasyAssists().WindVariabilityScale;
		WeatherState.Wind.GustIntensity *= Scale;
		if (WeatherState.Wind.PuffIntensity > 0.0) WeatherState.Wind.PuffIntensity *= Scale;
		WeatherState.Wind.ShiftDegrees *= Scale;
		WeatherState.Wind.PersistentShiftDegrees *= Scale;
	}
	// The weather's own clock starts at zero; the wind field runs on simulation time.
	WeatherState.Front.StartTime += WeatherStartTime;
	WeatherState.Front.DecayStartTime += WeatherStartTime;
	WeatherState.Front.BurstStartTime += WeatherStartTime;
	WeatherState.DayStartHour -= WeatherStartTime / 3600.0; // the radar's clock too (its hour = start + sim time)
	Vec3 BoatPos;
	bool bHaveBoat = false;
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (const ASailboatPawn* Boat = Cast<ASailboatPawn>(PC->GetPawn()))
		{
			BoatPos = Boat->GetBoatModel().OriginPosition();
			bHaveBoat = true;
		}
	}
	// docs/hurricane/: the storm on the sim clock (its T0 was weather time), and everything single-valued (the wind and its
	// gusts, the rain, the gloom, the visibility, the sea) the boat's: the wind field reads the storm at every other point.
	// The session's wind and direction placed the storm (ApplyWeatherSettings); they are not laid over it here. Easy mode's
	// gentler gusts still apply. -SailingHurricaneSeaCap=<m> moves the sea's cap (FHurricane::kSeaCapM; 0 = none).
	const Sailing::EHurricaneZone LastZone = HurricaneZone;
	HurricaneZone = Sailing::EHurricaneZone::Outside;
	if (WeatherState.Hurricane.bActive)
	{
		WeatherState.Hurricane.T0 += WeatherStartTime;
		WeatherState.LocalizeHurricane(BoatPos.X, BoatPos.Y, Now, HurricaneSeaCapM);
		if (bEasy) WeatherState.Wind.GustIntensity *= Sailing::FEasyAssists().WindVariabilityScale;
		HurricaneZone = WeatherState.Hurricane.ZoneAt(BoatPos.X, BoatPos.Y, Now);
		// One line per zone change, for soaks and stills (the Mac, Dec 11: the zone was only on the HUD).
		if (HurricaneZone != LastZone)
		{
			double Cx = 0.0, Cy = 0.0;
			WeatherState.Hurricane.CentreAt(Now, Cx, Cy);
			SAIL_LOG(Display, TEXT("Hurricane zone: %hs at %.0f s, %.0f kn, rain %.0f mm/h, %.1f km from the centre"),
				Sailing::FHurricane::ZoneName(HurricaneZone), Now, WeatherState.Wind.SpeedKnots,
				WeatherState.Hurricane.RainRateAt(BoatPos.X, BoatPos.Y, Now), FMath::Sqrt(FMath::Square(BoatPos.X - Cx) + FMath::Square(BoatPos.Y - Cy)) / 1000.0);
		}
	}
	// W1: the wind's patterns drift around the boat; a change of direction turns them about her, not the map origin.
	FWeatherSystem::ApplyToWind(WeatherState, Wind, Now, BoatPos.X, BoatPos.Y);
	UpdateWaterspouts(Now, BoatPos.X, BoatPos.Y, bHaveBoat);
	// W5b: a storm rains where its core (or the radar's rain) is: the rain and the visibility are the boat's (the water,
	// the deck, the sound and the haze follow them).
	if (WeatherState.bStormRain && !WeatherState.Hurricane.bActive)   // (the hurricane's are LocalizeHurricane's, above)
	{
		WeatherState.Rain = WeatherState.RainAt(BoatPos.X, BoatPos.Y, Now);
		// W8: and the storm's gloom is the boat's too (sunshine ahead of the front until the shelf is close).
		if (WeatherState.Front.bActive || WeatherState.bSquall) WeatherState.LocalizeStorm(BoatPos.X, BoatPos.Y, Now);
		else WeatherState.VisibilityKm = Sailing::FStormRain::VisibilityKm(FMath::Max(WeatherState.VisibilityKm, 10.0), WeatherState.Rain);
	}
	// docs/ocean-gale/: spray haze (SprayHaze.h): in a gale at sea the spray hides the horizon, from a 30 kn mean wind up;
	// open-sea worlds only. -SailingClassicSprayHaze keeps the weather's own visibility.
	{
		static SailingArgs::FCachedFlag ClassicSprayHaze(TEXT("SailingClassicSprayHaze"));
		WeatherState.VisibilityKm = SailingSprayHaze::Apply(WeatherState.VisibilityKm, WeatherState.Wind.SpeedKnots, Lake.bOcean, ClassicSprayHaze.Get());
	}

	// The sea follows the mean wind at the boat (including a gust front's outflow once it has passed).
	FWaveParams WaveParams;
	WaveParams.WindSpeedKnots = WeatherState.Wind.SpeedKnots;
	WaveParams.WindFromDegrees = WeatherState.Wind.FromDegrees;
	// On the lake, fetch is the open water upwind of the boat, to the real shore: W3's effective fetch over +/-45 deg of
	// the wind (the chop at a lee shore grows along the lake too).
	// The soak's crash-01: a boat position of 1.26e17 m (a diverged state) reached the fetch march below. Off any map
	// (or non-finite), keep the last fetch and say so in the log once a minute, so the state shows instead of a crash.
	const bool bBoatOnMap = FMath::IsFinite(BoatPos.X) && FMath::IsFinite(BoatPos.Y) && FMath::Abs(BoatPos.X) < 1.0e7 && FMath::Abs(BoatPos.Y) < 1.0e7
		&& FMath::IsFinite(WeatherState.Wind.FromDegrees);
	if (!bBoatOnMap && FPlatformTime::Seconds() > NextOffMapLog)
	{
		NextOffMapLog = FPlatformTime::Seconds() + 60.0;
		SAIL_LOG(Warning, TEXT("Weather: the boat is off the map or not finite (%g, %g; wind from %g deg): fetch kept at %.0f m"),
			BoatPos.X, BoatPos.Y, WeatherState.Wind.FromDegrees, FetchCacheMeters);
	}
	if (Lake.IsLoaded() && bBoatOnMap)
	{
		const double From = WeatherState.Wind.FromDegrees * kDegToRad;
		if (FMath::Square(BoatPos.X - FetchCacheX) + FMath::Square(BoatPos.Y - FetchCacheY) > 25.0 * 25.0
			|| FMath::Abs(Sailing::WrapAngle(From - FetchCacheFrom)) > 2.0 * kDegToRad)
		{
			FetchCacheX = BoatPos.X;
			FetchCacheY = BoatPos.Y;
			FetchCacheFrom = From;
			FetchCacheMeters = FMath::Clamp(Lake.Terrain.EffectiveFetch(BoatPos.X, BoatPos.Y, From), 200.0, 15000.0);
		}
		WaveParams.FetchMeters = FetchCacheMeters;
	}
	else
	{
		WaveParams.FetchMeters = Lake.IsLoaded() ? FetchCacheMeters : WeatherState.FetchMeters;
	}
	UpdateShelter();
	if (WeatherState.Front.bActive)
	{
		// Feedback #21: behind the front the sea grows under the storm's own wind at the boat (the outflow and the burst,
		// easing out with the decay), not a switch to the bare outflow that dropped back the moment the decay began.
		WeatherState.Front.SeaWindAt(BoatPos.X, BoatPos.Y, Now, WaveParams.WindSpeedKnots, WaveParams.WindFromDegrees,
			WaveParams.WindSpeedKnots, WaveParams.WindFromDegrees);
	}
	if (Ocean)
	{
		// Offshore the wind sea and swell are the FFT ocean's; the chop components only make the sheltered water's.
		if (Ocean->MaskAt(BoatPos.X, BoatPos.Y) > 0.5) WaveParams.FetchMeters = 200.0;
		UpdateOcean(WaveParams.WindSpeedKnots, WaveParams.WindFromDegrees);
	}
	// Feedback #27 (docs/blow-sea/): from 20 kn the lake's (and the bay's) sea is built in a stronger wind than the mean
	// (FWaveField::BlowSeaKnots), so a blow's chop stands taller, a little steeper and caps more; the air's own wind is kept
	// beside it (AirKnots: the wind maps' gusts and the spray's onsets read it). Not offshore: there the FFT ocean is the
	// sea (and the prologue's gale is tuned on it), so the lift fades out across the ocean mask's 0.3-0.7 band (no step at
	// a harbour mouth). -SailingBlowSea=<lift> (0 is off) and -SailingClassicBlowSea compare.
	WaveParams.AirKnots = WaveParams.WindSpeedKnots;
	{
		const double Open = Ocean ? Sailing::SmoothStep(0.3, 0.7, Ocean->MaskAt(BoatPos.X, BoatPos.Y)) : 0.0;
		WaveParams.WindSpeedKnots = Sailing::FWaveField::BlowSeaKnots(WaveParams.WindSpeedKnots, BlowSeaLift() * (1.0 - Open));
	}
	// The wind lays the components' directions first (and, after a turn past 45 deg, again: in phase at the boat), then
	// the sea map reads them.
	WaveParams.HoldX = BoatPos.X;
	WaveParams.HoldY = BoatPos.Y;
	Waves.SetWind(WaveParams);
	UpdateSeaMap(WaveParams.WindSpeedKnots, WaveParams.WindFromDegrees);
	// Ripples and chop follow a puff within seconds, the longest lake waves over minutes (FWaveField::GrowthSeconds).
	Waves.Update(DeltaSeconds);
	// Ship wakes (docs/ship-wake/): the traffic's passing vessels, set here beside the waves' own update (the boats' physics
	// reads both after the game mode's tick).
	if (ShipWakesOn()) Waves.SetWakeSources(PendingWake.GetData(), PendingWake.Num());
	else Waves.SetWakeSources(nullptr, 0);
}

namespace ShipWakeLocal
{
	// The release switch: 0 ships the sea without passing vessels' wakes (as before vessel water Build 3).
	int32 GShipWakes = 1;
	FAutoConsoleVariableRef CVarShipWakes(TEXT("sailing.ShipWakes"), GShipWakes,
		TEXT("Ship wakes (1 on, 0 off): passing vessels' Kelvin wakes in the waves the boats float on and M_WaterV4 draws."));
}

bool ASailingGameMode::ShipWakesOn()
{
	static SailingArgs::FCachedFlag NoArg(TEXT("SailingNoShipWakes"));
	return ShipWakeLocal::GShipWakes != 0 && !NoArg.Get();
}

namespace BigSeasLocal
{
	// The release switch, on since the Dec 22 build (Bean, Dec 15 2026): 0 goes back to the classic two-cascade ocean
	// (480 m and 60 m tiles).
	int32 GBigSeas = 1;
	FAutoConsoleVariableRef CVarBigSeas(TEXT("sailing.BigSeas"), GBigSeas,
		TEXT("Big seas (1 on, 0 off): the open sea on a ladder of 13 FFT cascades (docs/big-seas/), in the physics and the water."));
}

bool ASailingGameMode::BigSeasOn()
{
	// -SailingBigSeas=0|1 (or a bare -SailingBigSeas) beats the console variable; read again after a bench list's swap.
	static uint32 Gen = MAX_uint32;
	static int32 Arg = -1;
	if (Gen != SailingArgs::Generation())
	{
		Gen = SailingArgs::Generation();
		Arg = -1;
		int32 Value = 0;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingBigSeas="), Value)) Arg = Value != 0 ? 1 : 0;
		else if (FParse::Param(SailingArgs::Dev(), TEXT("SailingBigSeas"))) Arg = 1;
	}
	return Arg >= 0 ? Arg == 1 : BigSeasLocal::GBigSeas != 0;
}

namespace SailingGameModeSpouts
{
	// docs/waterspouts/: the vortex is separable. 0 keeps the spouts' air off the boats (sails, hull, spray: no knockdown)
	// while the water's wind map still draws their swirl; -SailingWaterspoutAir=0 sets it at launch.
	static int32 GWaterspoutAir = 1;
	static FAutoConsoleVariableRef CVarWaterspoutAir(TEXT("sailing.WaterspoutAir"), GWaterspoutAir,
		TEXT("Waterspouts' wind reaches the boats: 1 (default) or 0 (drawn on the water only). docs/waterspouts/"));
	// Spouts an hour on the Waterspout day: one every ten minutes or so (the first within a minute), up to three at once.
	constexpr double kPerHour = 6.0;
	// Their cloud base (m) when the sky has no volumetric layer: a warm, humid day's cumulus. Otherwise the sky's own lowest
	// base, so the funnel meets the clouds drawn over it (the Mac, Dec 8: at a fixed 700 m it stopped short of them).
	constexpr double kCloudBaseM = 700.0;
}

void ASailingGameMode::UpdateWaterspouts(double Now, double BoatX, double BoatY, bool bHaveBoat)
{
	using namespace SailingGameModeSpouts;
	static SailingArgs::FOnce AirArgOnce;
	if (AirArgOnce.Take())
	{
		int32 V = 1;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingWaterspoutAir="), V)) GWaterspoutAir = V;
	}
	// The air travels toward FromDegrees + 180 (map frame: +X north, +Y east); the cloud line carries the spouts that way.
	const double From = Wind.GetParams().FromDegrees * Sailing::kDegToRad;
	const double DownX = -FMath::Cos(From), DownY = -FMath::Sin(From);
	double SkyBaseKm = 0.0, SkyTopKm = 0.0;
	WeatherState.Sky.Span(SkyBaseKm, SkyTopKm);
	const double CloudBaseM = SkyBaseKm > 0.2 && SkyBaseKm < 3.0 ? SkyBaseKm * 1000.0 : kCloudBaseM;
	// (The arg waits for the player's boat: before she exists her position reads as the map's origin.)
	if (!bWaterspoutArgDone && bHaveBoat)
	{
		bWaterspoutArgDone = true;
		FString Arg;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingWaterspout="), Arg, false))
		{
			// <bearing deg true from the boat>,<distance m>[,<age s>[,<life s>]]: one spout there now, at that age (default 240 s:
			// mature), drifting with the wind, no wander (so a still lands where it was asked for).
			TArray<FString> Parts;
			Arg.ParseIntoArray(Parts, TEXT(","));
			if (Parts.Num() >= 2)
			{
				const double Bearing = FCString::Atod(*Parts[0]) * Sailing::kDegToRad;
				const double Dist = FMath::Max(FCString::Atod(*Parts[1]), 0.0);
				const double Age = Parts.Num() >= 3 ? FMath::Max(FCString::Atod(*Parts[2]), 0.0) : 240.0;
				const double U[6] = { 0.5, 0.5, 0.5, 0.5, 0.5, 0.0 };   // middling life, drift, size and strength; counterclockwise
				Sailing::FWaterspout S = Sailing::FWaterspoutSpawner::Make(0.0, 0.0, Now - Age, DownX, DownY, CloudBaseM, U);
				S.WanderM = 0.0;
				S.LifeSeconds = FMath::Max(S.LifeSeconds, Age / 0.95);   // alive at that age (its own life's stage: 560 s of 660 is decay)
				// A fourth value sets the life itself (s), so a still can reach any share of it, the last second too
				// (age 659 with life 660 is its last second; the life is kept at least half a second past the age).
				if (Parts.Num() >= 4) S.LifeSeconds = FMath::Max(FCString::Atod(*Parts[3]), Age + 0.5);
				S.X0 = BoatX + FMath::Cos(Bearing) * Dist - S.DriftX * Age;
				S.Y0 = BoatY + FMath::Sin(Bearing) * Dist - S.DriftY * Age;
				if (Waterspouts.Add(S))
				{
					bWaterspoutArg = true;
					WaterspoutArgIndex = Waterspouts.Num - 1;
					WaterspoutArgDX = FMath::Cos(Bearing) * Dist;
					WaterspoutArgDY = FMath::Sin(Bearing) * Dist;
					WaterspoutArgHoldUntil = Now + 5.0;
				}
				SAIL_LOG(Display, TEXT("Waterspout: placed at %.0f deg, %.0f m, age %.0f s (life %.0f s, core %.1f m, %.0f m/s), boat at map %.0f,%.0f, foot at %.0f,%.0f"),
					Bearing * Sailing::kRadToDeg, Dist, Age, S.LifeSeconds, S.CoreRadius, S.PeakWindMs, BoatX, BoatY,
					S.FootAt(Now).X, S.FootAt(Now).Y);
			}
		}
	}
	// Kept at its bearing and distance from the boat (and its age) while she is put at her start, then left to drift.
	if (bWaterspoutArg && Now < WaterspoutArgHoldUntil && bHaveBoat && WaterspoutArgIndex >= 0 && WaterspoutArgIndex < Waterspouts.Num)
	{
		Sailing::FWaterspout& S = Waterspouts.Spouts[WaterspoutArgIndex];
		S.X0 = BoatX + WaterspoutArgDX - S.DriftX * (Now - S.StartTime);
		S.Y0 = BoatY + WaterspoutArgDY - S.DriftY * (Now - S.StartTime);
		bWaterspoutArgHeld = true;
	}
	else if (bWaterspoutArgHeld && WaterspoutArgIndex >= 0 && WaterspoutArgIndex < Waterspouts.Num)
	{
		// The hold is over: where it was left (the "placed" line can print before the boat is at her start).
		bWaterspoutArgHeld = false;
		const Sailing::Vec3 F = Waterspouts.Spouts[WaterspoutArgIndex].FootAt(Now);
		SAIL_LOG(Display, TEXT("Waterspout: held, boat at map %.0f,%.0f, foot at %.0f,%.0f (%.0f m), cloud base %.0f m; now drifting at %.1f m/s"),
			BoatX, BoatY, F.X, F.Y, FMath::Sqrt(FMath::Square(F.X - BoatX) + FMath::Square(F.Y - BoatY)), Waterspouts.Spouts[WaterspoutArgIndex].CloudBaseM,
			FMath::Sqrt(FMath::Square(Waterspouts.Spouts[WaterspoutArgIndex].DriftX) + FMath::Square(Waterspouts.Spouts[WaterspoutArgIndex].DriftY)));
	}
	const double PerHour = bWaterspouts && Lake.bOcean ? kPerHour : 0.0;
	const int32 Before = Waterspouts.Num;
	WaterspoutSpawner.Update(Now, PerHour, BoatX, BoatY, DownX, DownY, CloudBaseM, Waterspouts);
	if (Waterspouts.Num > Before)
	{
		const Sailing::FWaterspout& S = Waterspouts.Spouts[Waterspouts.Num - 1];
		SAIL_LOG(Display, TEXT("Waterspout: forms %.0f m from the boat (life %.0f s, core %.1f m, %.0f m/s, %s)"),
			FMath::Sqrt(FMath::Square(S.X0 - BoatX) + FMath::Square(S.Y0 - BoatY)), S.LifeSeconds, S.CoreRadius, S.PeakWindMs,
			S.Spin > 0.0 ? TEXT("counterclockwise") : TEXT("clockwise"));
	}
	// The card put back (a preview ended, the conditions changed): its spouts go with it; a placed one stays.
	if (PerHour <= 0.0 && Waterspouts.Num > 0 && !bWaterspoutArg) Waterspouts.Clear();
	Wind.SetSpouts(Waterspouts, GWaterspoutAir != 0);
}

void ASailingGameMode::UpdateSeaMap(double Knots, double FromDegrees)
{
	if (!SeaFetch) return;
	if (bSeaMapBuilding && PendingSeaMap.IsReady())
	{
		Waves.SetSeaMap(PendingSeaMap.Get());
		bSeaMapBuilding = false;
	}
	// The map's ratios depend on the wind's speed (the growth laws' spectrum against fetch) and, through the components'
	// fetch directions pulled toward it, its direction. The first one is built here (the start snaps to it).
	const bool bFirst = Waves.GetSeaMap() == nullptr && !bSeaMapBuilding;
	const bool bStale = FMath::Abs(Knots - SeaMapKnots) > 0.05 * FMath::Max(SeaMapKnots, 2.0)
		|| FMath::Abs(Sailing::WrapAngle((FromDegrees - SeaMapFrom) * kDegToRad)) > 11.25 * kDegToRad
		|| Waves.GetDirectionGeneration() != SeaMapDirections;
	if (bSeaMapBuilding || (!bFirst && !bStale)) return;
	SeaMapKnots = Knots;
	SeaMapFrom = FromDegrees;
	SeaMapDirections = Waves.GetDirectionGeneration();
	// The open sea's mask, copied: the FFT ocean carries the wind sea there and the chop keeps a 200 m fetch.
	TSharedPtr<FOcean::FMask, ESPMode::ThreadSafe> Mask;
	if (Ocean && Ocean->GetMask().Rows > 0) Mask = MakeShared<FOcean::FMask, ESPMode::ThreadSafe>(Ocean->GetMask());
	TArray<FWaveComponent> Components(Waves.GetComponents(), kWaveComponents);
	auto Build = [Fetch = SeaFetch, Mask, Components = MoveTemp(Components), Knots, FromDegrees]() -> std::shared_ptr<const Sailing::FSeaMap>
	{
		const double Start = FPlatformTime::Seconds();
		std::function<double(double, double)> OpenSea;
		if (Mask)
		{
			OpenSea = [Mask](double X, double Y)
			{
				// Nearest cell is enough for a 0.5 threshold; beyond the charts is open sea (FOcean::MaskAt).
				const int R = FMath::RoundToInt((X - Mask->X0) / Mask->Cell), C = FMath::RoundToInt((Y - Mask->Y0) / Mask->Cell);
				if (R < 0 || C < 0 || R >= Mask->Rows || C >= Mask->Cols) return 1.0;
				return double(Mask->Values[size_t(R) * Mask->Cols + C]);
			};
		}
		auto Map = std::make_shared<Sailing::FSeaMap>();
		Map->Build(*Fetch, Components.GetData(), Knots * kKnot, FromDegrees * kDegToRad + kPi, true, Sailing::kSeaTowardWind, OpenSea);
		UE_LOG(LogSailing, Verbose, TEXT("Sea map for %.1f kn from %.0f built in %.0f ms"), Knots, FromDegrees, (FPlatformTime::Seconds() - Start) * 1000.0);
		return Map;
	};
	if (bFirst)
	{
		Waves.SetSeaMap(Build());
		return;
	}
	bSeaMapBuilding = true;
	PendingSeaMap = Async(EAsyncExecution::ThreadPool, MoveTemp(Build));
}

void ASailingGameMode::UpdateOcean(double WindKnots, double WindFromDeg)
{
	// The Gulf's swell by the day's weather: it runs in from the southeast, longer and higher ahead of a front.
	FOceanParams P = Ocean->GetParams();
	P.WindMs = WindKnots * kKnot;
	P.WindFromRad = WindFromDeg * kDegToRad;
	switch (Weather.GetPreset())
	{
	case EWeatherPreset::CalmMorning: P.SwellHs = 0.5; P.SwellTp = 8.0; break;
	case EWeatherPreset::Overcast: P.SwellHs = 1.2; P.SwellTp = 9.0; break;
	case EWeatherPreset::Rain: P.SwellHs = 1.0; P.SwellTp = 8.0; break;
	case EWeatherPreset::Thunderstorm: P.SwellHs = 1.4; P.SwellTp = 8.0; break;
	default: P.SwellHs = 0.9; P.SwellTp = 9.0; break;
	}
	// The Gulf's swell runs in from the southeast; a world can give its own (Marseille: from the south-southwest).
	P.SwellFromRad = (FMath::IsFinite(Lake.SwellFromDeg) ? Lake.SwellFromDeg : 135.0) * kDegToRad;
	P.WindSeaHs = P.WindSeaTp = 0.0;
	// Prologue step 4: weather that brings its own sea (the mistral's short fetch-limited sea on an older sea from the
	// same way) instead of the Gulf's climatology.
	if (WeatherState.SwellHsM >= 0.0)
	{
		P.SwellHs = WeatherState.SwellHsM;
		P.SwellTp = WeatherState.SwellTpS;
		P.SwellFromRad = WeatherState.SwellFromDeg * kDegToRad;
		P.WindSeaHs = WeatherState.WindSeaHsM;
		P.WindSeaTp = WeatherState.WindSeaTpS;
	}
	float SwellArg = 0.f;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingSwell="), SwellArg)) P.SwellHs = SwellArg;
	// docs/big-seas/: the ladder (physics and water) or the classic two tiles.
	P.Layout = BigSeasOn() ? EOceanLayout::BigSeas : EOceanLayout::Classic;
	const FOceanParams& Old = Ocean->GetParams();
	const bool bChanged = !bOceanConfigured || FMath::Abs(P.WindMs - Old.WindMs) > 0.4 || FMath::Abs(FMath::UnwindRadians(P.WindFromRad - Old.WindFromRad)) > 0.1
		|| P.SwellHs != Old.SwellHs || P.SwellTp != Old.SwellTp || P.SwellFromRad != Old.SwellFromRad || P.WindSeaHs != Old.WindSeaHs || P.WindSeaTp != Old.WindSeaTp
		|| P.Layout != Old.Layout;
	if (!bChanged) return;
	const double OldHs = Ocean->SignificantHeight();
	Ocean->Configure(P);
	// The depth limit depends on the wave height: rebuild the mask when it has changed noticeably.
	if (!bOceanConfigured || FMath::Abs(Ocean->SignificantHeight() - OldHs) > 0.15 * OldHs || P.SwellFromRad != Old.SwellFromRad)
	{
		// World streaming: a streamed world's mask is marched over the physics' window, on a worker once under way.
		if (!Lake.bStreamed || !bOceanConfigured) Ocean->BuildMask(DerivedTerrain(PhysicsWindow.CenterX, PhysicsWindow.CenterY));
		else bWindowStale = true;
	}
	bOceanConfigured = true;
}

void ASailingGameMode::StartPlay()
{
	// World streaming: the render frame starts on the lattice point nearest the launch spot when that is past the re-centre
	// distance (Bolivar Roads, the Gulf's offshore spots, a streamed coast's far end), before any actor begins play, so
	// everything is built in its frame from the start.
	PublishRenderOrigin();
	{
		FLaunchSpot Spot;
		double NX, NY;
		if (GetLaunchSpot(Spot) && Sailing::NeedsRecentre(0.0, 0.0, Spot.X, Spot.Y, NX, NY)) RecentreAt(NX, NY);
	}
	// Weather first: the boat reads the wind when it is spawned during Super::StartPlay.
	ApplyQualitySettings();
	ApplyWeatherSettings();
	Super::StartPlay();
	// Cannon fire (docs/cannon-fire/): -SailingCannonStage puts a battery off the player's boat, for tuning before the frigate.
	ACannonBattery::SpawnStageIfAsked(GetWorld());
	if (Lake.Navaids.Num() > 0)
	{
		GetWorld()->SpawnActor<ANavaidsActor>(SailingFrame::MapAnchor(GetWorld()), FRotator::ZeroRotator);
	}
	// Wide World Rendering PR 3: the far lights, lit shores and horizon ships (-SailingNoFarLights compares).
	if ((Lake.FarLights.Lights.Num() > 0 || Lake.FarLights.Shore.Num() > 0 || Lake.FarLights.Lanes.Num() > 0)
		&& !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoFarLights")))
	{
		GetWorld()->SpawnActor<AFarLightsActor>(SailingFrame::MapAnchor(GetWorld()), FRotator::ZeroRotator);
	}
	if (Lake.Marina.IsLoaded() && !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoMarina")))
	{
		GetWorld()->SpawnActor<AMarinaActor>(SailingFrame::MapAnchor(GetWorld()), FRotator::ZeroRotator);
	}
	// Graphics G7: the coast's moored boats and floating walkways (Inputs/g2/piers, <Lake>.piers).
	if ((Lake.MooredBoats.Num() > 0 || Lake.FileName == TEXT("MiamiBimini")) && USailingSettings::Get()->Quality != ESailingQuality::Low)
	{
		GetWorld()->SpawnActor<ACoastMarinasActor>(SailingFrame::MapAnchor(GetWorld()), FRotator::ZeroRotator);
	}
	if ((Lake.Bridges.Num() > 0 || Lake.Docks.Num() > 0) && USailingSettings::Get()->Quality != ESailingQuality::Low)
	{
		GetWorld()->SpawnActor<ABridgesActor>(SailingFrame::MapAnchor(GetWorld()), FRotator::ZeroRotator);
	}
	if (Lake.Landmarks.Num() > 0 && USailingSettings::Get()->Quality != ESailingQuality::Low)
	{
		GetWorld()->SpawnActor<ALandmarksActor>(SailingFrame::MapAnchor(GetWorld()), FRotator::ZeroRotator);
	}
	if (USailingSettings::Get()->Quality != ESailingQuality::Low)
	{
		GetWorld()->SpawnActor<ANightLightsActor>(SailingFrame::MapAnchor(GetWorld()), FRotator::ZeroRotator);
	}
	// Wildlife Phase 1 (docs/wildlife-1): the distant birds from the world's table (-SailingNoWildlife compares).
	if (Lake.IsLoaded() && !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoWildlife")))
	{
		GetWorld()->SpawnActor<AWildlifeActor>(SailingFrame::MapAnchor(GetWorld()), FRotator::ZeroRotator);
	}
	// Other vessels and races. -SailingTraffic=0|1|2 overrides the setting; -SailingRace=<seconds to the start>.
	int32 TrafficArg = 0;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingTraffic="), TrafficArg)) USailingSettings::Get()->TrafficLevel = FMath::Clamp(TrafficArg, 0, 2);
	GetWorld()->SpawnActor<ATrafficManager>(SailingFrame::MapAnchor(GetWorld()), FRotator::ZeroRotator);

	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingBench="), BenchSeconds) && BenchSeconds > 0.f)
	{
		// Bench-fast: -SailingBenchWarmup=<s> (3 by default); -SailingBenchTrace keeps every frame from the start
		// (Saved/Bench/<shot>.frames.csv) to see where the frames settle.
		FParse::Value(SailingArgs::Dev(), TEXT("SailingBenchWarmup="), BenchWarmup);
		bBenchTrace = FParse::Param(SailingArgs::Dev(), TEXT("SailingBenchTrace"));
		SAIL_LOG(Display, TEXT("SailingBench: measuring %.1f s after %.1f s warm-up"), BenchSeconds, BenchWarmup);
		FrameTimes.Reserve(FMath::CeilToInt(BenchSeconds * 240.f));
		FParse::Value(SailingArgs::Dev(), TEXT("SailingRecord="), RecordSeconds);
		FParse::Value(SailingArgs::Dev(), TEXT("SailingRecordInterval="), RecordInterval);
		// -SailingSlowMo=<f>: the world's time dilated (bench clock, physics and materials alike), so -SailingRecord's
		// screenshots, slow on the Mac (about 0.8 s each), land a short game time apart (docs/far-cap-sprites: popping).
		float SlowMo = 1.f;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingSlowMo="), SlowMo) && SlowMo > 0.f && GetWorldSettings()) GetWorldSettings()->SetTimeDilation(SlowMo);
		// Film mode (FilmMode.h): under a fixed step every frame is the same game time, so the recording is counted in
		// frames. Timed, the 1/60 s interval added up against the end landed a 481st frame (Inputs/reel-test/README.md).
		if (FilmUsesFrameClock())
		{
			const double Dilation = GetWorldSettings() ? GetWorldSettings()->GetEffectiveTimeDilation() : 1.0;
			FilmFrames = FFilmFrameClock::Make(FApp::GetFixedDeltaTime() * Dilation, BenchWarmup, RecordSeconds, RecordInterval);
			bFrameClock = true;
			// Diagnosis (#925): whether anything in the sim follows the wall clock, which the PNG path (1.2 s a frame) and
			// the video (0.04-0.14 s) give it very differently.
			bRecordLog = FParse::Param(SailingArgs::Dev(), TEXT("SailingRecordLog"));
			// The same numbers stamped into the picture (the Game show flag's canvas, HUD or not), so each path's frame can
			// be read off its own pixels.
			if (bRecordLog) RecordStampHandle = UDebugDrawService::Register(TEXT("Game"), FDebugDrawDelegate::CreateUObject(this, &ASailingGameMode::DrawRecordStamp));
			FParse::Value(SailingArgs::Dev(), TEXT("SailingRecordStallMs="), RecordStallMs);
			SAIL_LOG(Display, TEXT("SailingRecord: fixed step %.5f s, %d frames from frame %d, one every %d"), FilmFrames.FrameSeconds,
				FilmFrames.Count, FilmFrames.WarmupFrames, FilmFrames.Stride);
		}
		FParse::Value(SailingArgs::Dev(), TEXT("SailingShot="), ShotName);
		NextFrameTime = BenchWarmup;
		// -SailingRecordVideo: the frames to ffmpeg (hardware HEVC on the PC) instead of a PNG each (FilmVideoRecorder.h).
		// Only under the frame clock; anything that stops it here leaves the PNG path as it was.
		FFilmVideoSettings VideoSettings;
		if (FFilmVideoSettings::Parse(SailingArgs::Dev(), VideoSettings))
		{
			if (!bFrameClock || FilmFrames.Count <= 0)
			{
				SAIL_LOG(Warning, TEXT("SailingRecordVideo: needs -SailingRecord under a fixed step (-benchmark -fps=60, or -UseFixedTimeStep); ignored"));
			}
			else
			{
				// Started in Tick: a packaged game has no game window yet here (PC A-run on #925 at 1928ee1).
				PendingVideo = VideoSettings;
				bVideoPending = true;
			}
		}
		// Soaks: -SailingExecAt=<s>:<cmd>[;<s>:<cmd>...] runs console commands at those seconds of the bench clock, '+' for
		// spaces (e.g. 600:memreport+-full;600:DumpLLM; docs/budget/mac-soak-high-2-2026-10-17.md).
		FString ExecArg;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingExecAt="), ExecArg, false))
		{
			TArray<FString> Parts;
			ExecArg.ParseIntoArray(Parts, TEXT(";"));
			for (const FString& Part : Parts)
			{
				FString At, Cmd;
				if (Part.Split(TEXT(":"), &At, &Cmd)) ExecAt.Emplace(FCString::Atof(*At), Cmd.Replace(TEXT("+"), TEXT(" ")));
			}
			ExecAt.StableSort([](const TPair<float, FString>& A, const TPair<float, FString>& B) { return A.Key < B.Key; });
		}
		// Graphics G4: a bench of the pause menu still ends (and takes its screenshot) while the game is paused.
		SetTickableWhenPaused(true);
		// Bench-fast: macOS throttles a window it hides. A single run is brought to the front by `open`; a bench list
		// keeps one window for many views, so each view brings it forward again (bench.json "foreground" says if it
		// stayed there).
#if PLATFORM_MAC
		FPlatformApplicationMisc::ActivateApplication();   // (Mac only; on Windows BringToFront below is enough)
#endif
		if (GEngine && GEngine->GameViewport && GEngine->GameViewport->GetWindow().IsValid()) GEngine->GameViewport->GetWindow()->BringToFront(true);
	}
}

void ASailingGameMode::UpdateResolutionGovernor(float DeltaSeconds)
{
	// Visual V7: High renders at native resolution, but where a view is heavier than 45 fps allows (Bean's slip at Rush
	// Creek: a hundred berthed boats, leaf-card trees and Lumen's reflections of them), the resolution steps down, at most
	// to 82% (TAA upsamples it back), and climbs back when there is headroom. Not in the capture mode (comparable stills)
	// or when -SailingScreenPct fixes it.
	static uint32 FixedGen = MAX_uint32;
	static bool bFixed = false;
	if (FixedGen != SailingArgs::Generation())
	{
		FixedGen = SailingArgs::Generation();
		bFixed = FParse::Param(SailingArgs::Dev(), TEXT("SailingScreenPct")) || FCString::Strifind(SailingArgs::Dev(), TEXT("SailingScreenPct=")) != nullptr
		|| FCString::Strifind(SailingArgs::Dev(), TEXT("SailingCapture=")) != nullptr;
	}
	if (USailingSettings::Get()->FixedResolutionScale() > 0 || USailingSettings::Get()->DLSSMode() >= 0) return;   // the player fixed it, or DLSS has
	if (bFixed || USailingSettings::Get()->Quality != ESailingQuality::High || DeltaSeconds <= 0.f || DeltaSeconds > 0.25f) return;
	GovernorMs += (DeltaSeconds * 1000.f - GovernorMs) * FMath::Clamp(DeltaSeconds / 0.5f, 0.f, 1.f);
	GovernorClock += DeltaSeconds;
	if (GovernorClock < 0.5f) return;
	GovernorClock = 0.f;
	IConsoleVariable* Pct = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
	const float Now = Pct->GetFloat();
	float Next = Now;
	if (GovernorMs > 21.6f) Next = FMath::Max(82.f, Now - 3.f);      // over 46 fps' budget: step down
	else if (GovernorMs < 18.5f) Next = FMath::Min(100.f, Now + 2.f); // headroom: step back up
	if (Next != Now)
	{
		Pct->Set(Next, ECVF_SetByCode);
		SAIL_LOG(Display, TEXT("Resolution governor: %.0f%% -> %.0f%% (frame %.2f ms smoothed)"), Now, Next, GovernorMs);
	}
}

double ASailingGameMode::GetFilmClock() const
{
	if (BenchSeconds <= 0.f) return NAN;
	if (!bFrameClock) return double(Elapsed) - double(BenchWarmup);
	// (A pawn ticking before the game mode in the bench's first frame sees frame 0, as the game mode will.)
	const int64 Frame = BenchFrameBase < 0 ? 0 : int64(GFrameCounter) - BenchFrameBase;
	return FilmFrames.ClockAt(Frame);
}

float ASailingGameMode::GetRenderScale() const
{
	return IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"))->GetFloat();
}

void ASailingGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AdvanceClock(DeltaSeconds);
	{ SAILING_PERF_SCOPE(Streaming); UpdateStreaming(); }
	if (!GetWorld()->IsPaused() && !IsWorldHeld())
	{
		UpdateWeather(DeltaSeconds);
		UpdateTide();
		UpdateResolutionGovernor(DeltaSeconds);
	}

	if (BenchSeconds <= 0.f || bBenchDone)
	{
		return;
	}

#if WITH_EDITOR
	// Graphics G6: uncooked runs (run-game.sh, capture-scenes.sh) compile shaders on demand and draw a material's default
	// until it is ready: a still once showed a storm sky with no clouds. Finish the compiling before the measured window.
	if (Elapsed < BenchWarmup && GShaderCompilingManager && GShaderCompilingManager->GetNumRemainingJobs() > 0)
	{
		GShaderCompilingManager->FinishAllCompilation();
	}
#endif
	Elapsed += DeltaSeconds;
	if (BenchFrameBase < 0) BenchFrameBase = int64(GFrameCounter);
	const int64 BenchFrame = int64(GFrameCounter) - BenchFrameBase;
	if (bBenchTrace)
	{
		TraceTimes.Add({ Elapsed, float(FApp::GetDeltaTime() * 1000.0), float(FPlatformTime::ToMilliseconds(GGameThreadTime)),
			float(FPlatformTime::ToMilliseconds(GRenderThreadTime)), float(FPlatformTime::ToMilliseconds(GRHIThreadTime)),
			float(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0))) });
	}
	// Visual V1: three frames profiled on the GPU (ProfileGPU) and summed into the plan's budget slices. They are taken
	// inside the measured window, at 40, 60 and 80% of it, so they see the same GPU state as the frames measured (after
	// the window the storm's cloud march sat in its slow phase on every launch: docs/budget/storm-high-2026-10-18.md).
	// A profiled frame and the dump hitch the frames that follow; those are left out of the frame and thread times.
	// -SailingNoGpuSlices skips it.
	static SailingArgs::FCachedFlag NoGpuSlicesArg(TEXT("SailingNoGpuSlices"));
	const bool bGpuSlices = !NoGpuSlicesArg.Get();
	const float ProfileAt[] = { 0.4f, 0.6f, 0.8f };
	constexpr int32 FramesSkippedPerProfile = 16; // the profiled frame lands 8-13 frames after the request (storm, High)
	// docs/bench-fullres/: a single run asked to be in front at BeginPlay, before its window was up, and on macOS 27 that
	// request is dropped (bench.json "foreground" 0 on every single run since the update; the list runs, asking once the
	// app is up, stayed in front). So through the warm-up the game raises its own window again every half second until
	// it is the frontmost app.
	if (Elapsed <= BenchWarmup && Elapsed >= NextBenchActivate && !FPlatformApplicationMisc::IsThisApplicationForeground())
	{
		NextBenchActivate = Elapsed + 0.5f;
#if PLATFORM_MAC
		FPlatformApplicationMisc::ActivateApplication();
#endif
		if (GEngine && GEngine->GameViewport && GEngine->GameViewport->GetWindow().IsValid()) GEngine->GameViewport->GetWindow()->BringToFront(true);
	}
	if (Elapsed > BenchWarmup && Elapsed <= BenchWarmup + BenchSeconds && GpuProfileSkipFrames > 0)
	{
		--GpuProfileSkipFrames;
		++GpuProfileSkipped;
	}
	else if (Elapsed > BenchWarmup && Elapsed <= BenchWarmup + BenchSeconds)
	{
		if (ClothSecondsAtStart < 0.0) ClothSecondsAtStart = ASailboatPawn::ClothCpuSeconds;
		if (WrinkleSecondsAtStart < 0.0) WrinkleSecondsAtStart = ASailboatPawn::WrinkleCpuSeconds;
		if (WaterSecondsAtStart < 0.0) WaterSecondsAtStart = AWaterSurface::WaterCpuSeconds;
		if (WindMapSecondsAtStart < 0.0) WindMapSecondsAtStart = AWaterSurface::WindMapCpuSeconds;
		if (FarCapSecondsAtStart < 0.0) FarCapSecondsAtStart = AWaterSurface::FarCapCpuSeconds;
		if (CannonSecondsAtStart < 0.0) CannonSecondsAtStart = ACannonBattery::CpuSeconds;
		if (!bSlicesStarted) { bSlicesStarted = true; FMemory::Memcpy(SlicesAtStart, SailingPerf::GSliceSeconds, sizeof(SlicesAtStart)); }
		// (The thread times read here are the previous frame's, all of them inside the window but the first.)
		ThreadTimes.Sample();
		FMemory::Memcpy(SlicesAtEnd, SailingPerf::GSliceSeconds, sizeof(SlicesAtEnd));
		// Real wall-clock frame time, not the (possibly clamped) game delta.
		FrameTimes.Add(static_cast<float>(FApp::GetDeltaTime()));
		ForegroundFrames += FPlatformApplicationMisc::IsThisApplicationForeground() ? 1 : 0;
		if (bGpuSlices && GpuProfilesRequested < UE_ARRAY_COUNT(ProfileAt) && Elapsed > BenchWarmup + BenchSeconds * ProfileAt[GpuProfilesRequested])
		{
			if (!GpuCapture.IsValid())
			{
				GpuCapture = MakeShared<FGpuProfileCapture>();
				GLog->AddOutputDevice(GpuCapture.Get());
			}
			++GpuProfilesRequested;
			GpuProfileSkipFrames = FramesSkippedPerProfile;
			GEngine->Exec(GetWorld(), TEXT("ProfileGPU"));
		}
	}

	if (bFrameClock && bVideoPending)
	{
		// The video recorder takes the game window's screenshots (or, fast, its back buffer): start it as soon as the window is up, and decide by the
		// first recorded frame at the latest (no window then: the take writes PNGs).
		const bool bWindow = GEngine && GEngine->GameViewport && GEngine->GameViewport->GetWindow().IsValid();
		if (bWindow || BenchFrame >= FilmFrames.WarmupFrames)
		{
			bVideoPending = false;
			TSharedPtr<FFilmVideoRecorder> Recorder = MakeShared<FFilmVideoRecorder>();
			const FString VideoFile = PendingVideo.ResolvedPath(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()), ShotName);
			if (Recorder->Start(PendingVideo, VideoFile, RecordInterval > 0.f ? 1.0 / RecordInterval : 60.0, FilmFrames.Count)) VideoRecorder = Recorder;
		}
	}
	if (bFrameClock)
	{
		const int32 Index = FilmFrames.CaptureIndexAt(BenchFrame);
		if (Index >= 0)
		{
			if (RecordWallStart < 0.0) RecordWallStart = FPlatformTime::Seconds();
			if (VideoRecorder.IsValid())
			{
				VideoRecorder->Mark(Index);
			}
			else
			{
				const FString FramePath = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Bench/rec/frame_%04d.png"), Index));
				FScreenshotRequest::RequestScreenshot(FramePath, /*bShowUI*/ true, /*bAddFilenameSuffix*/ false);
			}
			if (bRecordLog)
			{
				const APlayerController* PC = GetWorld()->GetFirstPlayerController();
				const APlayerCameraManager* Cam = PC ? PC->PlayerCameraManager : nullptr;
				const FVector CamAt = Cam ? SailingFrame::ToMapCm(GetWorld(), Cam->GetCameraLocation()) / CmPerMeter : FVector::ZeroVector;
				const FRotator CamRot = Cam ? Cam->GetCameraRotation() : FRotator::ZeroRotator;
				const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
				const FVector BoatAt = Pawn ? SailingFrame::ToMapCm(GetWorld(), Pawn->GetActorLocation()) / CmPerMeter : FVector::ZeroVector;
				FString WaterState;
				if (TActorIterator<AWaterSurface> It{GetWorld()}) WaterState = It->FilmDebugState();
				SAIL_LOG(Display, TEXT("SailingRecordLog: frame %d bench %lld gframe %llu dt %.7f sim %.6f render %.6f cam %.4f %.4f %.4f rot %.4f %.4f %.4f boat %.4f %.4f %.4f %s"),
					Index, (long long)BenchFrame, (unsigned long long)GFrameCounter, FApp::GetDeltaTime(), GetSimTime(), GetRenderTime(), CamAt.X, CamAt.Y, CamAt.Z,
					CamRot.Pitch, CamRot.Yaw, CamRot.Roll, BoatAt.X, BoatAt.Y, BoatAt.Z, *WaterState);
			}
			if (RecordStallMs > 0) FPlatformProcess::Sleep(RecordStallMs / 1000.f);
			FrameIndex = Index + 1;
			if (Index == FilmFrames.Count - 1 && !VideoRecorder.IsValid()) RecordWallEnd = FPlatformTime::Seconds();
		}
	}
	else if (RecordSeconds > 0.f && Elapsed >= NextFrameTime && Elapsed < BenchWarmup + RecordSeconds)
	{
		const FString FramePath = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Bench/rec/frame_%04d.png"), FrameIndex++));
		FScreenshotRequest::RequestScreenshot(FramePath, /*bShowUI*/ true, /*bAddFilenameSuffix*/ false);
		NextFrameTime += RecordInterval;
	}

	if (bBenchTrace && Elapsed >= NextPosLog)
	{
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (const APawn* Pawn = PC ? PC->GetPawn() : nullptr)
		{
			const FVector Pos = SailingFrame::ToMapCm(GetWorld(), Pawn->GetActorLocation()) / CmPerMeter;
			SAIL_LOG(Display, TEXT("SailingBench: at %.0f s: boat at %.1f N %.1f E, %.1f m since the last line"), Elapsed, Pos.X, Pos.Y,
				NextPosLog > 0.f ? FVector::Dist2D(Pos, LastPosLog) : 0.0);
			LastPosLog = Pos;
		}
		NextPosLog += 60.f;
	}

	while (NextExecAt < ExecAt.Num() && Elapsed >= ExecAt[NextExecAt].Key)
	{
		SAIL_LOG(Display, TEXT("SailingBench: at %.0f s: %s"), Elapsed, *ExecAt[NextExecAt].Value);
		// Through the player's console, as typed: it reaches the game viewport's own commands too (`viewmode`, `show`), which
		// GEngine->Exec never did (PC rehearsal on main 6630fe1e: "viewmode wireframe" at a time changed nothing).
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (PC && PC->Player) PC->ConsoleCommand(ExecAt[NextExecAt].Value, false);
		else GEngine->Exec(GetWorld(), *ExecAt[NextExecAt].Value);
		++NextExecAt;
	}

	// -SailingProfileGPU: dump one frame's GPU timings to the log (for tuning quality tiers).
	static SailingArgs::FOnce Profiled;
	if (!Profiled.Taken() && Elapsed > BenchWarmup + 3.f && FParse::Param(SailingArgs::Dev(), TEXT("SailingProfileGPU")))
	{
		Profiled.Take();
		GEngine->Exec(GetWorld(), TEXT("ProfileGPU"));
	}

	// The screenshot is taken after the measured window, and the stats a second later once it is written: inside the
	// window its frame (a render flush and a synchronous PNG compress, about 280 ms) set every view's max_ms and could
	// lift p99 on short runs (the PC's stream-run trace, Oct 20).
	const float End = BenchWarmup + BenchSeconds;
	// A frame-counted recording runs to its last frame even past the bench's end (its own screenshot waits for it).
	bool bRecordPending = bFrameClock && FilmFrames.Count > 0 && BenchFrame <= FilmFrames.LastFrame();
	// The video's last frames are still being read back and encoded: the bench waits until ffmpeg has closed the file.
	if (VideoRecorder.IsValid() && !bRecordPending)
	{
		if (!bVideoFinishing)
		{
			bVideoFinishing = true;
			VideoRecorder->BeginFinish();
		}
		if (!VideoRecorder->IsFinished()) bRecordPending = true;
		else if (RecordWallEnd < 0.0) RecordWallEnd = FPlatformTime::Seconds();
	}
	if (!bScreenshotRequested && Elapsed > End && !bRecordPending)
	{
		const FString ShotPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Bench/%s.png"), *ShotName));
		FScreenshotRequest::RequestScreenshot(ShotPath, /*bShowUI*/ true, /*bAddFilenameSuffix*/ false);
		bScreenshotRequested = true;
		ShotRequestedAt = Elapsed;
	}
	if (bScreenshotRequested && Elapsed > FMath::Max(End, ShotRequestedAt) + 1.f)
	{
		if (bFrameClock && FilmFrames.Count > 0)
		{
			// Wall time from the first recorded frame to the last (PNG: the last request; video: ffmpeg's file closed).
			const double Wall = RecordWallStart >= 0.0 && RecordWallEnd >= RecordWallStart ? RecordWallEnd - RecordWallStart : 0.0;
			const double PerFrameMs = FrameIndex > 0 ? Wall * 1000.0 / FrameIndex : 0.0;
			if (VideoRecorder.IsValid())
			{
				SAIL_LOG(Display, TEXT("SailingRecordVideo: %d of %d frames in %.1f s (%.0f ms a frame), ffmpeg exit %d%s, %s"), VideoRecorder->FramesWritten(),
					FilmFrames.Count, Wall, PerFrameMs, VideoRecorder->ExitCode(), VideoRecorder->Failed() ? TEXT(", FAILED (see the lines above)") : TEXT(""),
					*VideoRecorder->File());
				VideoRecorder->Shutdown();
			}
			else
			{
				SAIL_LOG(Display, TEXT("SailingRecord: %d of %d frames recorded in %.1f s (%.0f ms a frame)"), FrameIndex, FilmFrames.Count, Wall, PerFrameMs);
			}
		}
		FinishGpuSlices();
		FinishBenchmark();
	}
}

void ASailingGameMode::DrawRecordStamp(UCanvas* Canvas, APlayerController* PC)
{
	if (!Canvas || BenchFrameBase < 0) return;
	const int64 BenchFrame = int64(GFrameCounter) - BenchFrameBase;
	const FString Stamp = FString::Printf(TEXT("bench %lld  gframe %llu  render %.4f"), (long long)BenchFrame, (unsigned long long)GFrameCounter, GetRenderTime());
	UFont* Font = GEngine ? GEngine->GetLargeFont() : nullptr;
	Canvas->SetDrawColor(FColor::Black);
	Canvas->DrawTile(Canvas->DefaultTexture, 20.f, 20.f, 1100.f, 70.f, 0.f, 0.f, 1.f, 1.f);
	Canvas->SetDrawColor(FColor::White);
	Canvas->DrawText(Font, Stamp, 30.f, 28.f, 3.f, 3.f);
}

void ASailingGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Quitting a scripted run before FinishBenchmark must also unregister
	// the GPU log sink before the game mode releases its last reference.
	FinishGpuSlices();
	if (RecordStampHandle.IsValid())
	{
		UDebugDrawService::Unregister(RecordStampHandle);
		RecordStampHandle.Reset();
	}
	// A take cut short: unhook the recorder from the window and stop ffmpeg before the game mode goes.
	if (VideoRecorder.IsValid())
	{
		VideoRecorder->Shutdown();
		VideoRecorder.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void ASailingGameMode::FinishGpuSlices()
{
	if (!GpuCapture.IsValid())
	{
		return;
	}
	GLog->RemoveOutputDevice(GpuCapture.Get());
	FGpuSlices Sum;
	for (const TArray<FString>& Dump : GpuCapture->Take())
	{
		FGpuSlices Frame;
		if (ParseProfileGpu(Dump, Frame)) Sum.Accumulate(Frame);
	}
	if (Sum.Frames > 0)
	{
		const FGpuSlices Avg = Sum.Average();
		GpuSlicesJson = Avg.ToJsonField();
		UE_LOG(LogTemp, Log, TEXT("Bench GPU Lumen passes (ms): %s"), *Avg.LumenPassesText());
	}
	GpuCapture.Reset();
}

void ASailingGameMode::FinishBenchmark()
{
	bBenchDone = true;

	TArray<float> Sorted = FrameTimes;
	Sorted.Sort();
	const int32 N = Sorted.Num();
	double Total = 0.0;
	for (float T : Sorted)
	{
		Total += T;
	}
	const double AvgMs = N > 0 ? Total / N * 1000.0 : 0.0;
	const double AvgFps = Total > 0.0 ? N / Total : 0.0;
	const double P99Ms = N > 0 ? Sorted[FMath::Min(N - 1, FMath::FloorToInt(N * 0.99))] * 1000.0 : 0.0;
	const double MaxMs = N > 0 ? Sorted.Last() * 1000.0 : 0.0;
	const USailingSettings* Settings = USailingSettings::Get();

	FString Summary = FString::Printf(
		TEXT("{\"frames\":%d,\"seconds\":%.2f,\"avg_fps\":%.1f,\"avg_ms\":%.2f,\"p99_ms\":%.2f,\"max_ms\":%.2f,\"rhi\":\"%s\",\"resolution\":\"%dx%d\",\"quality\":\"%s\",\"weather\":\"%hs\",\"hour\":%.1f}"),
		N, Total, AvgFps, AvgMs, P99Ms, MaxMs, GDynamicRHI ? GDynamicRHI->GetName() : TEXT("none"),
		GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport ? GEngine->GameViewport->Viewport->GetSizeXY().X : 0,
		GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport ? GEngine->GameViewport->Viewport->GetSizeXY().Y : 0,
		Settings->Quality == ESailingQuality::Low ? TEXT("Low") : (Settings->Quality == ESailingQuality::Medium ? TEXT("Medium")
			: (Settings->Quality == ESailingQuality::High ? TEXT("High") : TEXT("Ultra"))),
		RealDay ? RealDay->Date.c_str() : WeatherPresetName(EWeatherPreset(Settings->WeatherPreset)), WeatherState.HourOfDay);
	// Visual V3: sail cloth simulation on the CPU, all boats, per frame of the measured window.
	if (N > 0 && ClothSecondsAtStart >= 0.0)
	{
		Summary = Summary.LeftChop(1) + FString::Printf(TEXT(",\"cloth_cpu_ms\":%.3f}"), (ASailboatPawn::ClothCpuSeconds - ClothSecondsAtStart) * 1000.0 / N);
		// docs/sail-wrinkles-cost/: the wrinkles' share, summed over the sails' tasks (they run side by side, so it can pass the
		// wall time above).
		Summary = Summary.LeftChop(1) + FString::Printf(TEXT(",\"wrinkle_cpu_ms\":%.3f}"), (ASailboatPawn::WrinkleCpuSeconds - WrinkleSecondsAtStart) * 1000.0 / N);
	}
	// Visual V4: the water's game-thread work (FFT frames blended and uploaded, the wake grid stepped).
	if (N > 0 && WaterSecondsAtStart >= 0.0)
	{
		Summary = Summary.LeftChop(1) + FString::Printf(TEXT(",\"water_cpu_ms\":%.3f}"), (AWaterSurface::WaterCpuSeconds - WaterSecondsAtStart) * 1000.0 / N);
		Summary = Summary.LeftChop(1) + FString::Printf(TEXT(",\"windmap_cpu_ms\":%.3f}"), (AWaterSurface::WindMapCpuSeconds - WindMapSecondsAtStart) * 1000.0 / N);
		Summary = Summary.LeftChop(1) + FString::Printf(TEXT(",\"farcap_cpu_ms\":%.3f}"), (AWaterSurface::FarCapCpuSeconds - FarCapSecondsAtStart) * 1000.0 / N);
		Summary = Summary.LeftChop(1) + FString::Printf(TEXT(",\"farcap_slots\":%d}"), AWaterSurface::FarCapSlotsHeld);
		// Cannon fire (docs/cannon-fire/): the batteries' game-thread time and the smoke's puffs at the end.
		Summary = Summary.LeftChop(1) + FString::Printf(TEXT(",\"cannon_cpu_ms\":%.3f,\"cannon_puffs\":%d}"),
			CannonSecondsAtStart >= 0.0 ? (ACannonBattery::CpuSeconds - CannonSecondsAtStart) * 1000.0 / N : 0.0, ACannonBattery::PuffsAlive);
		// World streaming (docs/world-streaming): what the loader, the re-centre and the chunks did over the run.
		{
			int32 Chunks = 0, Made = 0, Dropped = 0, FarDropped = 0;
			for (TActorIterator<ALakeTerrainActor> It(GetWorld()); It; ++It)
			{
				Chunks = It->GetNumChunks(); Made = It->GetChunksMade(); Dropped = It->GetChunksDropped(); FarDropped = It->GetFarTilesDropped();
			}
			const FVector2D At = GetFollowPoint();
			Summary = Summary.LeftChop(1) + FString::Printf(TEXT(",\"world\":{\"streamed\":%s,\"tiles_resident\":%d,\"tile_mb\":%.1f,\"tile_loads\":%d,\"tile_drops\":%d,\"loader_longest_ms\":%.3f,\"recentres\":%d,\"recentre_longest_ms\":%.2f,\"window_marches\":%d,\"chunks\":%d,\"chunks_made\":%d,\"chunks_dropped\":%d,\"far_dropped\":%d,\"boat_n\":%.0f,\"boat_e\":%.0f}}"),
				Streamer.IsStreamed() ? TEXT("true") : TEXT("false"), Streamer.NumResident(), Streamer.ResidentBytes() / 1e6, Streamer.NumLoads(), Streamer.NumDrops(),
				Streamer.LongestTickMs(), Recentres, LongestRecentreMs, WindowMarches, Chunks, Made, Dropped, FarDropped, At.X, At.Y);
		}
	}
	// Perf 1: the threads' own times (game thread without its waits) and the game thread's named slices.
	if (const FString Threads = ThreadTimes.JsonFields(); !Threads.IsEmpty())
	{
		Summary = Summary.LeftChop(1) + TEXT(",") + Threads + TEXT(",\"gt\":") + SailingPerf::SlicesJson(SlicesAtStart, SlicesAtEnd, N) + TEXT("}");
	}
	if (!GpuSlicesJson.IsEmpty())
	{
		Summary = Summary.LeftChop(1) + TEXT(",") + GpuSlicesJson + FString::Printf(TEXT(",\"gpu_skipped_frames\":%d}"), GpuProfileSkipped);
	}
	// Easy mode's gate runs: the assists, the player's max heel and the crude tack (ASailboatPawn::EasyRunJson).
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (const ASailboatPawn* Player = Cast<ASailboatPawn>(PC->GetPawn())) Summary = Summary.LeftChop(1) + TEXT(",") + Player->EasyRunJson() + TEXT("}");
	}
	// Visual V7: the render resolution at the end of the window (High's governor may have lowered it).
	Summary = Summary.LeftChop(1) + FString::Printf(TEXT(",\"render_pct\":%.0f}"), GetRenderScale());
	// Bench-fast: the share of the window's frames with the game in front (below 1, the view may have been throttled).
	Summary = Summary.LeftChop(1) + FString::Printf(TEXT(",\"foreground\":%.3f}"), N > 0 ? double(ForegroundFrames) / N : 0.0);
	// Bench-fast: the process's memory at the end of the window (a bench list runs many views in one process).
	const FPlatformMemoryStats Mem = FPlatformMemory::GetStats();
	FTextureMemoryStats TexMem;
	RHIGetTextureMemoryStats(TexMem);
	Summary = Summary.LeftChop(1) + FString::Printf(TEXT(",\"mem_used_mb\":%.0f,\"mem_peak_mb\":%.0f,\"tex_mem_mb\":%.0f}"),
		Mem.UsedPhysical / 1048576.0, Mem.PeakUsedPhysical / 1048576.0, TexMem.StreamingMemorySize / 1048576.0 + TexMem.NonStreamingMemorySize / 1048576.0);

	SAIL_LOG(Display, TEXT("SailingBench result: %s"), *Summary);
	FFileHelper::SaveStringToFile(Summary, *(FPaths::ProjectSavedDir() / TEXT("Bench/bench.json")));
	if (bBenchTrace)
	{
		FString Csv = TEXT("t_s,frame_ms,game_ms,render_ms,rhi_ms,gpu_ms\n");
		for (const FTraceFrame& F : TraceTimes)
		{
			Csv += FString::Printf(TEXT("%.4f,%.3f,%.3f,%.3f,%.3f,%.3f\n"), F.T, F.FrameMs, F.GameMs, F.RenderMs, F.RhiMs, F.GpuMs);
		}
		FFileHelper::SaveStringToFile(Csv, *(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Bench/%s.frames.csv"), *ShotName)));
	}

	// The capture's telemetry CSV is written once, now that the measured frames are over.
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (ASailboatPawn* Player = Cast<ASailboatPawn>(PC->GetPawn())) Player->FinishCaptureTelemetry();
	}

	// Bench-fast: in a bench list the runner saves the view's result and loads the next view.
	if (USailingBenchRunner* Runner = USailingBenchRunner::Get(this))
	{
		Runner->ViewFinished(Summary, this);
		return;
	}
	FPlatformMisc::RequestExit(false, TEXT("SailingBench finished"));
}

bool ASailingGameMode::IsPrologueRun()
{
	static uint32 Gen = MAX_uint32;
	static bool bArg = false;
	if (Gen != SailingArgs::Generation())
	{
		Gen = SailingArgs::Generation();
		int32 V = 0;
		bArg = FParse::Value(SailingArgs::Dev(), TEXT("SailingPrologue="), V) && V != 0;
	}
	return bArg;
}

bool ASailingGameMode::LoadPrologue(Sailing::FScriptedScene& Out, FString* OutError)
{
	return LoadSceneFile(FPaths::ProjectContentDir() / TEXT("Prologue/prologue.json"), Out, OutError);
}

bool ASailingGameMode::LoadFirstJob(Sailing::FScriptedScene& Out, FString* OutError)
{
	return LoadSceneFile(FPaths::ProjectContentDir() / TEXT("FirstSail/first-sail.json"), Out, OutError);
}

bool ASailingGameMode::LoadSceneFile(const FString& Path, Sailing::FScriptedScene& Out, FString* OutError)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		if (OutError) *OutError = FString::Printf(TEXT("%s not found"), *Path);
		return false;
	}
	std::string Error;
	if (!Out.LoadText(TCHAR_TO_UTF8(*Text), &Error))
	{
		if (OutError) *OutError = FString::Printf(TEXT("%s: %s"), *Path, UTF8_TO_TCHAR(Error.c_str()));
		return false;
	}
	return true;
}

bool ASailingGameMode::RestartScene(double& OutTwaDeg, double& OutKnots)
{
	if (!bScene || Scene.GetSteps().empty()) return false;
	if (Scene.IsActive()) Scene.RestartFromCheckpoint();
	const std::string& At = Scene.GetCheckpoint();
	const Sailing::FSceneStep* Pose = &Scene.GetSteps()[size_t(bSceneStarted ? 0 : Scene.CheckpointAtOrBefore(SceneStartStep))];
	for (const Sailing::FSceneStep& S : Scene.GetSteps()) if (!At.empty() && S.Id == At) Pose = &S;
	if (!Pose->bRestartPose) return false;
	OutTwaDeg = Pose->RestartTwaDeg;
	OutKnots = Pose->RestartSpeedKn;
	return true;
}

void ASailingGameMode::UpdateScene(const Sailing::FBoatModel& Boat, const Sailing::FSceneInput& Input)
{
	if (!bScene) return;
	const double Now = Boat.GetState().Time;
	if (!bSceneStarted)
	{
		bSceneStarted = true;
		SceneTime = Now;
		Scene.Start(Boat, WeatherState.Wind.SpeedKnots, SceneStartStep);
	}
	Scene.SetMeanWindKn(WeatherState.Wind.SpeedKnots);
	Scene.Update(Boat, Input, FMath::Max(0.0, Now - SceneTime));
	SceneTime = Now;
	// Step 4: the scene's weather cues (the squall on the "dump the main" step, its front reaching her as the step's gust
	// trigger is due; the break on the next), on the sim clock: weather time is sim time less WeatherStartTime.
	if (Scene.GetWeatherSerial() != SceneWeatherSerial)
	{
		SceneWeatherSerial = Scene.GetWeatherSerial();
		const Sailing::FSceneStep* Cue = Scene.GetWeatherStep();
		const Vec3 O = Boat.OriginPosition(), V = Boat.GetState().Velocity;
		Weather.ApplySceneCue(Cue ? Cue->WeatherCue : std::string(), Cue && Cue == Scene.GetStep() ? Cue->WeatherInSeconds : 0.0,
			Now - WeatherStartTime, O.X, O.Y, V.X, V.Y);
		SAIL_LOG(Display, TEXT("Prologue %.1f s: weather %hs (squall at %.0f s, clearing at %.0f s of sim time)"), Scene.GetElapsed(),
			Cue ? Cue->WeatherCue.c_str() : "none yet", Weather.GetSquallArrives() + WeatherStartTime, Weather.GetClearingStarts() + WeatherStartTime);
	}
	// The captain's voice: a recording named for the call id, if the pack has one (none yet: the caption carries it).
	if (Scene.GetCallSerial() != SceneCallSerial)
	{
		SceneCallSerial = Scene.GetCallSerial();
		const FString CallId = UTF8_TO_TCHAR(Scene.GetCallId().c_str());
		const FString Cue = CallId.Replace(TEXT("."), TEXT("_")).Replace(TEXT("-"), TEXT("_"));
		if (USoundBase* Voice = Cue.IsEmpty() ? nullptr : SailingSound::LoadPack(TEXT("Voice/") + Cue)) UGameplayStatics::PlaySound2D(this, Voice, SailingSound::GroupGain(SailingSound::EGroup::Signals));
		SAIL_LOG(Display, TEXT("Prologue %.1f s: %s (repeat %d)"), Scene.GetElapsed(), *CallId, Scene.GetCallRepeats());
	}
	// The sim judged the scene finished: the save keeps it by id (rule 7), unless this run never writes the save.
	if (Scene.IsComplete() && !bSceneRecorded)
	{
		bSceneRecorded = true;
		const Sailing::FSceneResult& R = Scene.GetResult();
		SAIL_LOG(Display, TEXT("Scene %hs"), Sailing::SceneResultSummary(R).c_str());
		if (!USailingSettings::IgnoresSavedChoices())
		{
			SailSaveStore::Progress().RecordScene(R, FDateTime::UtcNow());
			USailSessionSave::Get()->Commit();
		}
		// #402: the first job hands over to its tier's first lesson (setting.then), once the instructor's last line has
		// been on screen a moment; a measuring or automation run stays put.
		const Sailing::FSceneSetting& Set = Scene.GetSetting();
		if (Set.ThenCut == "lesson" && !USailingSettings::IgnoresSavedChoices())
		{
			const FCareerTier* Tier = FCareerContent::Get().Tier(UTF8_TO_TCHAR(Set.ThenTier.c_str()));
			if (Tier && Tier->Lessons.Num())
			{
				FSailSessionConfig Lesson = USailSessionSubsystem::MakeLesson(Tier->WorldId, Tier->Boats.Num() ? Tier->Boats[0] : FString(TEXT("J22")),
					int32(Tier->Lessons[0].Drill) - 1, Tier->Lessons[0].Conditions, Tier->Lessons[0].Traffic);
				Lesson.LessonId = Tier->Lessons[0].Id;   // #636: the pause menu is titled by it
				FTimerHandle Later;
				GetWorldTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [this, Lesson]()
				{
					if (USailSessionSubsystem* Session = USailSessionSubsystem::Get(this)) Session->StartSession(Lesson, this);
				}), 6.f, false);
				bSceneHandover = true;
				SAIL_LOG(Display, TEXT("Next: %s's first lesson, %s, loads in 6 s"), *Tier->Name, *Tier->Lessons[0].Title);
			}
		}
	}
}

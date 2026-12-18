#include "SailingHUD.h"
#include "UnrealClient.h"
#include "BenchRunner.h"
#include "Learning.h"
#include "Handbook.h"
#include "SailingSim.h"
#include "SailSession.h"
#include "SailSave.h"
#include "UI/SailFrontEnd.h"
#include "UI/SailLoading.h"
#include "UI/SailSplash.h"
#include "UI/SailHud.h"
#include "UI/SailPhotoPanel.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Kismet/GameplayStatics.h"
#include "SailboatPawn.h"
#include "FreeCamera.h"
#include "GalleryStage.h"
#include "FilmMode.h"
#include "UI/SailUIStyle.h"
#include "SailingSettings.h"
#include "SailingBindings.h"
#include "SailingGameMode.h"
#include "Weather.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Misc/Paths.h"
#include "CanvasItem.h"
#include "Chart.h"
#include "Navigation.h"
#include "Tides.h"
#include "TrafficManager.h"

using namespace Sailing;

namespace SailingHUDLocal
{
	const FLinearColor Panel(0.f, 0.f, 0.f, 0.45f);
	const FLinearColor Dim(0.75f, 0.8f, 0.85f);
	const FLinearColor Good(0.4f, 1.f, 0.5f);
	const FLinearColor Warn(1.f, 0.8f, 0.2f);
	const FLinearColor Bad(1.f, 0.35f, 0.3f);

	FString PointOfSail(double TwaDeg, bool bInIrons)
	{
		const double A = FMath::Abs(TwaDeg);
		if (bInIrons) return TEXT("In irons");
		if (A < 35.0) return TEXT("No-go zone (head to wind)");
		if (A < 50.0) return TEXT("Close-hauled");
		if (A < 80.0) return TEXT("Close reach");
		if (A < 100.0) return TEXT("Beam reach");
		if (A < 160.0) return TEXT("Broad reach");
		return TEXT("Run");
	}
}

void ASailingHUD::Text(const FString& Str, float X, float Y, const FLinearColor& Color, float Scale, bool bBig)
{
	using namespace SailingHUDLocal;
	UFont* Font = bBig ? GEngine->GetLargeFont() : GEngine->GetMediumFont();
	DrawText(Str, Color, X * UIScale, Y * UIScale, Font, Scale * UIScale);
}

void ASailingHUD::Bar(const FString& Label, float Value, float Lo, float Hi, float X, float Y, float Width, const FLinearColor& Color)
{
	using namespace SailingHUDLocal;
	const float T = FMath::Clamp((Value - Lo) / (Hi - Lo), 0.f, 1.f);
	Text(Label, X, Y - 2.f, Dim, 0.9f);
	const float BX = X + 110.f;
	DrawRect(FLinearColor(1, 1, 1, 0.15f), BX * UIScale, (Y + 3.f) * UIScale, Width * UIScale, 10.f * UIScale);
	if (Lo < 0.f)
	{
		const float Zero = (0.f - Lo) / (Hi - Lo);
		const float A = FMath::Min(Zero, T), B = FMath::Max(Zero, T);
		DrawRect(Color, (BX + A * Width) * UIScale, (Y + 3.f) * UIScale, FMath::Max(2.f, (B - A) * Width) * UIScale, 10.f * UIScale);
	}
	else
	{
		DrawRect(Color, BX * UIScale, (Y + 3.f) * UIScale, T * Width * UIScale, 10.f * UIScale);
	}
}

ASailingHUD::ASailingHUD()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;   // the scripted menu check runs through Pause too
}

bool ASailingHUD::UsesFrontEnd() const
{
	using namespace SailingHUDLocal;
	const bool bOff = USailingSettings::IgnoresSavedChoices() || FParse::Param(SailingArgs::Dev(), TEXT("SailingNoFrontEnd"))
		|| FParse::Param(SailingArgs::Dev(), TEXT("SailingMenu")) || IsRunningCommandlet() || ASailingGameMode::IsPrologueRun();
	FString Forced;   // -SailingFrontEnd=<screen> forces it (screenshots of the menus)
	return !bOff || FParse::Value(SailingArgs::Dev(), TEXT("SailingFrontEnd="), Forced);
}

void ASailingHUD::BeginPlay()
{
	using namespace SailingHUDLocal;
	Super::BeginPlay();
	// The asset gallery's stills (docs/gallery-core/): -SailingGallery=<asset> opens its stage a second in.
	FString GalleryArg;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingGallery="), GalleryArg, false))
	{
		FTimerHandle Later;
		GetWorldTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [this]() { AGalleryStage::OpenFromArgs(PlayerOwner); }), 1.f, false);
	}
	if (PlayerOwner && GEngine && GEngine->GameViewport && !IsRunningCommandlet())
	{
		// UI overhaul: the HUD starts in the player's saved interface mode (Helpful, Natural, Off); a measuring run keeps
		// the full HUD, as it ignores the player's other display choices, unless it asked for the capture HUD
		// (-SailingCaptureHud, docs/film-mode/): then the chosen mode, as a player would see it.
		SSailHud::Mode = StartingHudMode(USailingSettings::IsMeasuring(), CaptureShowsHud(), int32(SailUI::UiMode()));
		SlateHud = SNew(SSailHud).Player(PlayerOwner);
		GEngine->GameViewport->AddViewportWidgetContent(SlateHud.ToSharedRef(), 5);
		PhotoPanel = SNew(SSailPhotoPanel).Player(PlayerOwner);
		GEngine->GameViewport->AddViewportWidgetContent(PhotoPanel.ToSharedRef(), 6);
	}
	if (!UsesFrontEnd() || !PlayerOwner) return;
	OpenSplash();
	USailSessionSubsystem* Session = USailSessionSubsystem::Get(this);
	if (Session && Session->MenuResumeScreen >= 0 && !Session->bHasActive)
	{
		// docs/showroom-world/: the menus loaded this world behind them; they open again where they were (the flow walked to
		// it, so Back works), with their choices (Session->Pending).
		const int32 Resume = Session->MenuResumeScreen;
		Session->MenuResumeScreen = -1;
		OpenFrontEnd(ESailScreen::Title);
		for (int32 K = 1; K <= Resume && K <= int32(ESailScreen::Mode); ++K) FrontEnd->Push(ESailScreen(K));
		SAIL_LOG(Display, TEXT("Menus: back on screen %d with world %d loaded"), Resume, USailingSettings::Get()->World);
		return;
	}
	FString Screen;
	// A session that has just loaded goes to its loading screen, whatever screen the command line asked for first.
	const bool bLoadingSession = Session && Session->bHasActive && !Session->bStarted && Session->Active.SavedAt > FDateTime::MinValue()
		&& (FDateTime::Now() - Session->Active.SavedAt).GetTotalMinutes() < 10.0;
	if (!bLoadingSession && FParse::Value(SailingArgs::Dev(), TEXT("SailingFrontEnd="), Screen))
	{
		// Screenshots of each screen: -SailingFrontEnd=World|Launch|Boat|Conditions|Mode|Pause|Settings|Controls|Credits|Loading.
		// Splash: the opening splash alone, held at full opacity (OpenSplash above; docs/splash/README.md).
		if (Screen == TEXT("Splash")) return;
		if (Screen == TEXT("Briefing") || Screen == TEXT("Quiz"))
		{
			// Graphics G7 stills: the drill's briefing or its quiz a few seconds in (with -SailingDrill=<name>).
			bLearningScreensAuto = false;
			FTimerHandle Later;
			const ESailScreen Learn = Screen == TEXT("Briefing") ? ESailScreen::Briefing : ESailScreen::Quiz;
			GetWorldTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [this, Learn]() { OpenLearning(Learn); }), 4.f, false);
			return;
		}
		if (Screen == TEXT("GameMenu"))
		{
			// The game menu's stills (docs/game-menu/): -SailingGameMenuTab=<tab label> (Lesson, Chart, Logbook, Controls...),
			// a few seconds in, like Pause, so the view behind it is the sailing.
			FString TabArg;
			FParse::Value(SailingArgs::Dev(), TEXT("SailingGameMenuTab="), TabArg);
			int32 TabScreen = -1;
			for (const SSailFrontEnd::FGameMenuTab& T : SSailFrontEnd::GameMenuTabs()) if (TabArg == T.Label) TabScreen = int32(T.Screen);
			// The Handbook's stills: -SailingHandbookSeen=all|<n> files every tip (or the first n) as met on this sail, and
			// -SailingHandbookTip=<tip id> opens on that tip's page.
			FString SeenArg, TipArg;
			FParse::Value(SailingArgs::Dev(), TEXT("SailingHandbookSeen="), SeenArg);
			FParse::Value(SailingArgs::Dev(), TEXT("SailingHandbookTip="), TipArg);
			bLearningScreensAuto = false;   // a drill's briefing would take the screen first (the Lesson tab's still)
			CloseFrontEnd();
			FTimerHandle Later;
			GetWorldTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [this, TabScreen, SeenArg, TipArg]()
			{
				const TArray<FLearningTip>& AllTips = FLearningContent::Get().Tips;
				const int32 SeenCount = SeenArg == TEXT("all") ? AllTips.Num() : FMath::Clamp(FCString::Atoi(*SeenArg), 0, AllTips.Num());
				for (int32 TipIndex = 0; TipIndex < SeenCount; ++TipIndex) SailHandbook::NoteShown(AllTips[TipIndex].Id);
				OpenGameMenu(TabScreen, TipArg);
			}), 4.f, false);
			return;
		}
		if (Screen == TEXT("FirstLaunch"))
		{
			OpenFrontEnd(ESailScreen::FirstLaunch);
			return;
		}
		if (Screen == TEXT("Credits") || Screen == TEXT("Career") || Screen == TEXT("Gallery") || Screen == TEXT("Components") || Screen == TEXT("Logbook"))
		{
			OpenFrontEnd(ESailScreen::Title);
			FrontEnd->Push(Screen == TEXT("Career") ? ESailScreen::Career : Screen == TEXT("Gallery") ? ESailScreen::Gallery
				: Screen == TEXT("Components") ? ESailScreen::Components : Screen == TEXT("Logbook") ? ESailScreen::Logbook : ESailScreen::Credits);
			return;
		}
		if (Screen == TEXT("Customize"))
		{
			// Boat skins stills: the flow walked to the Boat screen, then Customize on the session's boat (-SailingCustomTab=<0..4>).
			OpenFrontEnd(ESailScreen::Title);
			for (int32 K = 1; K <= int32(ESailScreen::Boat); ++K) FrontEnd->Push(ESailScreen(K));
			int32 BoatArg = 0;
			if (const ASailboatPawn* Pawn = Cast<ASailboatPawn>(PlayerOwner->GetPawn())) BoatArg = Pawn->GetBoatTypeIndex();
			FrontEnd->OpenCustomize(BoatArg);
			return;
		}
		if (Screen == TEXT("Feedback"))
		{
			// Like Pause: 4 s in, so the view behind it is the sailing.
			CloseFrontEnd();
			FTimerHandle Later;
			GetWorldTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [this]() { OpenPause(); if (FrontEnd.IsValid()) FrontEnd->OpenFeedback(); }), 4.f, false);
			return;
		}
		if (Screen == TEXT("Loading"))
		{
			if (Session && !Session->bHasActive) { Session->Active = USailSessionSubsystem::MakeDefault(); Session->bHasActive = true; }
			// #490 stills: -SailingBoat=<name> loads under that boat (its title and its loading still), -SailingWorld in that
			// world (the game mode has applied it to the settings by now).
			FString BoatArg, WorldArg;
			if (Session && FParse::Value(SailingArgs::Dev(), TEXT("SailingWorld="), WorldArg)) Session->Active.World = USailingSettings::Get()->World == 2 ? 1 : USailingSettings::Get()->World;
			if (Session && FParse::Value(SailingArgs::Dev(), TEXT("SailingBoat="), BoatArg))
			{
				const int32 Match = USailingSettings::MatchBoatName(BoatArg);
				if (Match >= 0) Session->Active.Boat = Match;
			}
			Session->bStarted = false;
		}
		else
		{
			static const TCHAR* Names[] = { TEXT("Title"), TEXT("World"), TEXT("Launch"), TEXT("Boat"), TEXT("Conditions"), TEXT("Mode"), TEXT("Pause"), TEXT("ConditionsInGame"), TEXT("Settings"), TEXT("Controls") };
			for (int32 I = 0; I < UE_ARRAY_COUNT(Names); ++I)
			{
				if (Screen == Names[I])
				{
					OpenFrontEnd(ESailScreen::Title);
					if (I > 0 && I != int32(ESailScreen::Pause))
					{
						// Walk the flow to it, so Back works as it would.
						for (int32 K = 1; K <= I && K <= int32(ESailScreen::Mode); ++K) FrontEnd->Push(ESailScreen(K));
						if (I > int32(ESailScreen::Mode)) FrontEnd->Push(ESailScreen(I));
					}
					else if (I == int32(ESailScreen::Pause))
					{
						// Paused a few seconds in, once the camera has settled behind the boat.
						CloseFrontEnd();
						FTimerHandle Later;
						GetWorldTimerManager().SetTimer(Later, FTimerDelegate::CreateUObject(this, &ASailingHUD::OpenPause), 4.f, false);
					}
					return;
				}
			}
		}
	}
	if (Session && Session->bHasActive && !Session->bStarted)
	{
		// A session just loaded: the loading screen until the world is ready and the player says go.
		if (ASailboatPawn* Pawn = Cast<ASailboatPawn>(PlayerOwner->GetPawn())) Pawn->SetHeldByUI(true);
		Loading = SNew(SSailLoading).World(GetWorld()).OnStart(FSimpleDelegate::CreateUObject(this, &ASailingHUD::StartSailing));
		ShowWidget(Loading.ToSharedRef(), Loading);
	}
	else if (!Session || !Session->bHasActive)
	{
		// #402: a save that has not answered the first launch's questions opens on them (never in a measuring run).
		const bool bFirst = !SailSaveStore::Progress().FirstLaunch.bSeen && !USailingSettings::IgnoresSavedChoices();
		OpenFrontEnd(bFirst ? ESailScreen::FirstLaunch : ESailScreen::Title);
	}
}

void ASailingHUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// A held key goes up when its time is up, whatever else the script or the game is doing.
	if (ScriptHeldKey.IsValid() && FPlatformTime::Seconds() >= ScriptHoldUntil) ReleaseScriptHold(TEXT("done"));
	WatchDrill();
	USailSessionSubsystem* Session = USailSessionSubsystem::Get(this);
	if (!Session) return;
	if (!Session->bUIScriptRead)
	{
		Session->bUIScriptRead = true;
		FString Script;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingUIScript="), Script, false)) Script.ParseIntoArray(Session->UIScript, TEXT(","));
		NextScriptKey = FPlatformTime::Seconds() + 4.0;
	}
	if (Session->UIScript.Num() == 0 || FPlatformTime::Seconds() < NextScriptKey) return;
	NextScriptKey = FPlatformTime::Seconds() + 0.6;
	const FString Token = Session->UIScript[0];
	Session->UIScript.RemoveAt(0);
	if (Token == TEXT("Wait")) { NextScriptKey += 2.0; return; }
#if !UE_BUILD_SHIPPING
	// docs/showroom/pc/: Cmd:<console command>, '+' for spaces (the showroom's memreport after cycling the fleet). Not in
	// Shipping, where the release smoke's script is allowed but a console command is nothing a player can do.
	if (Token.StartsWith(TEXT("Cmd:")))
	{
		const FString Cmd = Token.Mid(4).Replace(TEXT("+"), TEXT(" "));
		SAIL_LOG(Display, TEXT("UI script: %s"), *Cmd);
		if (GEngine) GEngine->Exec(GetWorld(), *Cmd);
		return;
	}
#endif
	if (Token == TEXT("Quit"))
	{
		// The save check's launches end themselves (no simulated input on the build Mac).
		ReleaseScriptHold(TEXT("quit"));
		SAIL_LOG(Display, TEXT("UI script: quit"));
		FPlatformMisc::RequestExit(false, TEXT("SailingUIScript"));
		return;
	}
	// #404's nightly playthrough (scripts/nightly/playthrough.sh): Expect:<screen> logs whether that screen is up (a front
	// end screen, Loading, or Hud when the menus are closed), Shot:<name> saves the window with its UI to Saved/Bench, and
	// Finish:<outcome> ends the running drill with that outcome through the drill's own finish (developer builds or
	// developer tools only).
	auto ScreenNow = [this]() -> FString
	{
		static const TCHAR* const Names[] = { TEXT("Title"), TEXT("World"), TEXT("Launch"), TEXT("Boat"), TEXT("Conditions"), TEXT("Mode"),
			TEXT("Pause"), TEXT("ConditionsInGame"), TEXT("Settings"), TEXT("Controls"), TEXT("Confirm"), TEXT("Briefing"), TEXT("Quiz"),
			TEXT("Credits"), TEXT("Career"), TEXT("Gallery"), TEXT("Feedback"), TEXT("FirstLaunch"), TEXT("Customize"), TEXT("Components") };
		if (FrontEnd.IsValid()) { const int32 I = int32(FrontEnd->Current()); return I < UE_ARRAY_COUNT(Names) ? Names[I] : TEXT("?"); }
		return Loading.IsValid() ? TEXT("Loading") : TEXT("Hud");
	};
	// WaitFor:<screen> holds the script (up to two minutes) until that screen is up; WaitFor:LoadingDone until the loading
	// screen has finished (it then waits for Enter) or gone. A slow load then doesn't put the steps out of step.
	if (Token.StartsWith(TEXT("WaitFor:")))
	{
		const FString Want = Token.Mid(8);
		const double Now = FPlatformTime::Seconds();
		if (ScriptWaitStart < 0.0) ScriptWaitStart = Now;
		FString Stage;
		const bool bThere = Want == TEXT("LoadingDone") ? (!Loading.IsValid() || Loading->Progress(Stage) >= 0.999f) : ScreenNow() == Want;
		if (!bThere && Now - ScriptWaitStart < 120.0)
		{
			Session->UIScript.Insert(Token, 0);
			NextScriptKey = Now + 0.5;
			return;
		}
		SAIL_LOG(Display, TEXT("UI script: wait for %s: %s after %.0f s"), *Want, bThere ? TEXT("ok") : TEXT("timed out"), Now - ScriptWaitStart);
		ScriptWaitStart = -1.0;
		return;
	}
	if (Token.StartsWith(TEXT("Expect:")))
	{
		const FString Now = ScreenNow();
		const FString Want = Token.Mid(7);
		SAIL_LOG(Display, TEXT("UI script: expect %s: %s"), *Want, Now == Want ? TEXT("ok") : *FString::Printf(TEXT("MISSING (on %s)"), *Now));
		return;
	}
	if (Token.StartsWith(TEXT("Shot:")))
	{
		const FString Path = FPaths::ProjectSavedDir() / TEXT("Bench") / (Token.Mid(5) + TEXT(".png"));
		FScreenshotRequest::RequestScreenshot(Path, /*bShowUI*/ true, /*bAddFilenameSuffix*/ false);
		SAIL_LOG(Display, TEXT("UI script: shot %s"), *Path);
		return;
	}
	if (Token.StartsWith(TEXT("Stage:")))
	{
		SAIL_LOG(Display, TEXT("UI script: stage %s"), *Token.Mid(6));
		return;
	}
	// Hold:<Key>:<seconds> (QA, developer builds or developer tools only): the key goes down now and up after the time
	// (0.05 to 30 s), across frames, so the game sees a held key as a player's; the script waits until it is up. A held key
	// is released when its time is up (Tick), before the next hold, before Quit and in EndPlay. Open loop only: nothing
	// here watches the boat, so a step that needs steering to a course is still a person's.
	if (Token.StartsWith(TEXT("Hold:")))
	{
		TArray<FString> Parts;
		Token.Mid(5).ParseIntoArray(Parts, TEXT(":"));
		const FKey HoldKey(Parts.Num() == 2 ? FName(*Parts[0]) : NAME_None);
		const bool bAllowed = SailingArgs::DevScriptStepsAllowed(UE_BUILD_SHIPPING != 0, USailingSettings::DeveloperTools());
		if (!bAllowed || !HoldKey.IsValid() || !Parts[1].IsNumeric())
		{
			SAIL_LOG(Display, TEXT("UI script: hold %s: %s"), *Token.Mid(5), bAllowed ? TEXT("bad key or time") : TEXT("not in this build"));
			return;
		}
		ReleaseScriptHold(TEXT("next hold"));
		const double Seconds = FMath::Clamp(FCString::Atod(*Parts[1]), 0.05, 30.0);
		FSlateApplication& App = FSlateApplication::Get();
		const bool bHandled = App.ProcessKeyDownEvent(FKeyEvent(HoldKey, FModifierKeysState(), 0, false, 0, 0));
		ScriptHeldKey = HoldKey;
		ScriptHoldUntil = FPlatformTime::Seconds() + Seconds;
		NextScriptKey = ScriptHoldUntil + 0.1;
		SAIL_LOG(Display, TEXT("UI script: hold %s for %.2f s (%s)"), *HoldKey.ToString(), Seconds, bHandled ? TEXT("handled") : TEXT("unhandled"));
		return;
	}
	if (Token.StartsWith(TEXT("Answer:")))
	{
		const bool bAllowed = SailingArgs::DevScriptStepsAllowed(UE_BUILD_SHIPPING != 0, USailingSettings::DeveloperTools());
		const int32 N = bAllowed && FrontEnd.IsValid() ? FrontEnd->DevAnswerQuiz() : 0;
		SAIL_LOG(Display, TEXT("UI script: answer %s: %s"), *Token.Mid(7), N > 0 ? *FString::Printf(TEXT("ok, %d answered"), N) : bAllowed ? TEXT("no question open") : TEXT("not in this build"));
		return;
	}
	if (Token.StartsWith(TEXT("Finish:")))
	{
		const bool bAllowed = SailingArgs::DevScriptStepsAllowed(UE_BUILD_SHIPPING != 0, USailingSettings::DeveloperTools());
		ASailboatPawn* Pawn = bAllowed && PlayerOwner ? Cast<ASailboatPawn>(PlayerOwner->GetPawn()) : nullptr;
		const bool bDone = Pawn && Pawn->DevFinishDrill(Token.Mid(7));
		SAIL_LOG(Display, TEXT("UI script: finish %s: %s"), *Token.Mid(7), bDone ? TEXT("ok") : bAllowed ? TEXT("no drill running") : TEXT("not in this build"));
		return;
	}
	if (Token == TEXT("Log"))
	{
		const USailingSettings* S = USailingSettings::Get();
		FString Stage = TEXT("-");
		const float Progress = Loading.IsValid() ? Loading->Progress(Stage) : 1.f;
		SAIL_LOG(Display, TEXT("UI script: world %d, launch %d, boat %d, preset %d, hour %.2f, traffic %d, front end %s, loading %.0f%% (%s)"),
			S->World, S->LaunchSpot, S->BoatType, int32(S->WeatherPreset), S->StartHour, S->TrafficLevel, IsFrontEndOpen() ? TEXT("open") : TEXT("closed"), Progress * 100.f, *Stage);
		const USailSessionSave* Last = USailSessionSave::Get();
		SAIL_LOG(Display, TEXT("UI script: save %s; last session %s, world %d, launch %d, boat %d, mode %d; %d drills passed"), *SailSaveStore::Status(),
			Last->bHasLast ? TEXT("yes") : TEXT("no"), Last->Last.World, Last->Last.LaunchSpot, Last->Last.Boat, int32(Last->Last.Mode), Last->DrillsPassed.Num());
		return;
	}
	const FKey Key(*Token);
	if (!Key.IsValid()) return;
	FSlateApplication& App = FSlateApplication::Get();
	const FKeyEvent Down(Key, FModifierKeysState(), 0, false, 0, 0);
	const TSharedPtr<SWidget> Focused = App.GetUserFocusedWidget(0);
	const bool bHandled = App.ProcessKeyDownEvent(Down);
	const FString FocusName = !Focused.IsValid() ? FString(TEXT("nothing"))
		: (Focused->GetTag().IsNone() ? Focused->ToString() : FString::Printf(TEXT("%s '%s'"), *Focused->ToString(), *Focused->GetTag().ToString()));
	SAIL_LOG(Display, TEXT("UI script: %s -> %s (%s)"), *Token, *FocusName, bHandled ? TEXT("handled") : TEXT("unhandled"));
	App.ProcessKeyUpEvent(FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0));
}

void ASailingHUD::ReleaseScriptHold(const TCHAR* Why)
{
	if (!ScriptHeldKey.IsValid()) return;
	const FKey Key = ScriptHeldKey;
	ScriptHeldKey = FKey();
	if (FSlateApplication::IsInitialized())
		FSlateApplication::Get().ProcessKeyUpEvent(FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0));
	SAIL_LOG(Display, TEXT("UI script: release %s (%s)"), *Key.ToString(), Why);
}

void ASailingHUD::EndPlay(const EEndPlayReason::Type Reason)
{
	using namespace SailingHUDLocal;
	ReleaseScriptHold(TEXT("end play"));
	RemoveWidgets();
	if (SlateHud.IsValid() && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(SlateHud.ToSharedRef());
	SlateHud.Reset();
	if (PhotoPanel.IsValid() && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(PhotoPanel.ToSharedRef());
	PhotoPanel.Reset();
	CloseSplash();
	Super::EndPlay(Reason);
}

void ASailingHUD::ShowWidget(TSharedRef<SWidget> Widget, TSharedPtr<SWidget> Focus)
{
	using namespace SailingHUDLocal;
	RemoveWidgets();
	if (!GEngine || !GEngine->GameViewport) return;
	GEngine->GameViewport->AddViewportWidgetContent(Widget, 50);
	ShownWidget = Widget;
	PlayerOwner->SetShowMouseCursor(true);
	FInputModeUIOnly Mode;
	Mode.SetWidgetToFocus(Focus);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PlayerOwner->SetInputMode(Mode);
}

void ASailingHUD::RemoveWidgets()
{
	using namespace SailingHUDLocal;
	if (ShownWidget.IsValid() && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(ShownWidget.ToSharedRef());
	ShownWidget.Reset();
}

void ASailingHUD::OpenSplash()
{
	if (!SailSplash::Wanted() || !GEngine || !GEngine->GameViewport) return;
	SailSplash::MarkShown();
	Splash = SNew(SSailSplash).ShowNvidia(SailSplash::NvidiaPluginPresent()).Hold(SailSplash::IsStillRun())
		.OnDone(FSimpleDelegate::CreateUObject(this, &ASailingHUD::CloseSplash));
	GEngine->GameViewport->AddViewportWidgetContent(Splash.ToSharedRef(), 100);   // over the front end (50) and the HUD
}

void ASailingHUD::CloseSplash()
{
	if (Splash.IsValid() && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(Splash.ToSharedRef());
	Splash.Reset();
}

void ASailingHUD::OpenFrontEnd(ESailScreen Screen)
{
	using namespace SailingHUDLocal;
	if (ASailboatPawn* Pawn = Cast<ASailboatPawn>(PlayerOwner->GetPawn()); Pawn && Screen != ESailScreen::Pause) Pawn->SetHeldByUI(true);
	Loading.Reset();
	FrontEnd = SNew(SSailFrontEnd).Start(Screen).Player(PlayerOwner).OnClose(FSimpleDelegate::CreateUObject(this, &ASailingHUD::CloseFrontEnd));
	// The input mode's focus lands later than the menus' own: aim it at the screen's default too, not the menus' root.
	const TSharedPtr<SWidget> DefaultFocus = FrontEnd->FocusTarget();
	ShowWidget(FrontEnd.ToSharedRef(), DefaultFocus.IsValid() ? DefaultFocus : TSharedPtr<SWidget>(FrontEnd));
	FrontEnd->FocusCurrent();
}

void ASailingHUD::OpenPause()
{
	using namespace SailingHUDLocal;
	if (IsFrontEndOpen()) return;
	UGameplayStatics::SetGamePaused(this, true);
	bPausedByMenu = true;
	OpenFrontEnd(ESailScreen::Pause);
}

void ASailingHUD::OpenGameMenu(int32 Tab, const FString& HandbookTip)
{
	using namespace SailingHUDLocal;
	if (IsFrontEndOpen() || !PlayerOwner) return;
	const TArray<SSailFrontEnd::FGameMenuTab>& Tabs = SSailFrontEnd::GameMenuTabs();
	if (Tabs.Num() == 0) return;
	ESailScreen Start = Tabs[0].Screen;
	const int32 Want = Tab >= 0 ? Tab : LastGameMenuTab;
	if (Want >= 0 && Want <= 255 && SSailFrontEnd::GameMenuTabIndex(ESailScreen(Want)) != INDEX_NONE) Start = ESailScreen(Want);
	const USailSessionSubsystem* Session = USailSessionSubsystem::Get(this);
	if (SSailFrontEnd::GameMenuPauses(Session && Session->bHasActive ? Session->Active.Mode : ESailMode::Free))
	{
		UGameplayStatics::SetGamePaused(this, true);
		bPausedByMenu = true;
	}
	Loading.Reset();
	FrontEnd = SNew(SSailFrontEnd).Start(Start).GameMenu(true).HandbookTip(HandbookTip).Player(PlayerOwner).OnClose(FSimpleDelegate::CreateUObject(this, &ASailingHUD::CloseFrontEnd));
	const TSharedPtr<SWidget> DefaultFocus = FrontEnd->FocusTarget();
	ShowWidget(FrontEnd.ToSharedRef(), DefaultFocus.IsValid() ? DefaultFocus : TSharedPtr<SWidget>(FrontEnd));
	FrontEnd->FocusCurrent();
	SAIL_LOG(Display, TEXT("Game menu: open on tab %d (%s)"), int32(Start), bPausedByMenu ? TEXT("paused") : TEXT("running"));
}

void ASailingHUD::OpenHandbook(const FString& TipId) { OpenGameMenu(int32(ESailScreen::Handbook), TipId); }

void ASailingHUD::OpenLearning(ESailScreen Screen)
{
	using namespace SailingHUDLocal;
	if (IsFrontEndOpen()) return;
	UGameplayStatics::SetGamePaused(this, true);
	bPausedByMenu = true;
	OpenFrontEnd(Screen);
}

void ASailingHUD::WatchDrill()
{
	using namespace SailingHUDLocal;
	// Graphics G7: in learning mode, the briefing when a drill starts and a short quiz a few seconds after it ends.
	ASailboatPawn* Pawn = PlayerOwner ? Cast<ASailboatPawn>(PlayerOwner->GetPawn()) : nullptr;
	if (!Pawn || !bLearningScreensAuto || !UsesFrontEnd() || IsFrontEndOpen()) return;
	const bool bLearning = USailingSettings::Get()->bLearningMode;
	const FDrillRunner& D = Pawn->GetDrill();
	const int32 Serial = Pawn->GetDrillSerial();
	if (Serial != BriefedSerial)
	{
		BriefedSerial = Serial;
		DrillDoneAt = -1.0;
		if (bLearning && D.IsActive() && FLearningContent::Get().Briefing(D.GetDrill())) OpenLearning(ESailScreen::Briefing);
		return;
	}
	if (!D.IsComplete() || QuizzedSerial == Serial) return;
	const double Now = FPlatformTime::Seconds();
	if (DrillDoneAt < 0.0) DrillDoneAt = Now;
	if (Now - DrillDoneAt < 3.0) return;
	QuizzedSerial = Serial;
	DrillDoneAt = -1.0;
	if (bLearning && FLearningContent::Get().Briefing(D.GetDrill())) OpenLearning(ESailScreen::Quiz);
}

void ASailingHUD::CloseFrontEnd()
{
	using namespace SailingHUDLocal;
	if (FrontEnd.IsValid() && FrontEnd->IsGameMenu())
	{
		// The game menu opens again on the tab it closed on; the chart goes back to the sail's view.
		LastGameMenuTab = int32(FrontEnd->Current());
		if (ASailboatPawn* Pawn = PlayerOwner ? Cast<ASailboatPawn>(PlayerOwner->GetPawn()) : nullptr) Pawn->SetChartShownByMenu(false);
	}
	RemoveWidgets();
	FrontEnd.Reset();
	Loading.Reset();
	if (bPausedByMenu) { UGameplayStatics::SetGamePaused(this, false); bPausedByMenu = false; }
	if (ASailboatPawn* Pawn = Cast<ASailboatPawn>(PlayerOwner->GetPawn())) Pawn->SetHeldByUI(false);
	PlayerOwner->SetShowMouseCursor(false);
	PlayerOwner->SetInputMode(FInputModeGameOnly());
	FSlateApplication::Get().SetAllUserFocusToGameViewport();
}

void ASailingHUD::StartSailing()
{
	using namespace SailingHUDLocal;
	if (USailSessionSubsystem* Session = USailSessionSubsystem::Get(this)) Session->bStarted = true;
	CloseFrontEnd();
}

void ASailingHUD::DrawHUD()
{
	using namespace SailingHUDLocal;
	Super::DrawHUD();
	if (IsFrontEndOpen())
	{
		// The menus own the screen, but for the game menu's Chart tab: the chart is drawn here, under its tabs and prompts.
		const ASailboatPawn* ChartBoat = PlayerOwner ? Cast<ASailboatPawn>(PlayerOwner->GetPawn()) : nullptr;
		if (FrontEnd.IsValid() && FrontEnd->ShowsChart() && ChartBoat && ChartBoat->IsChartOpen() && Canvas)
		{
			UIScale = FMath::Clamp(Canvas->ClipY / 1080.f, 0.7f, 2.f);
			DrawChart(*ChartBoat, true);
		}
		return;
	}
	const ASailboatPawn* Boat = PlayerOwner ? Cast<ASailboatPawn>(PlayerOwner->GetPawn()) : nullptr;
	if (!Boat || !Canvas)
	{
		return;
	}
	UIScale = FMath::Clamp(Canvas->ClipY / 1080.f, 0.7f, 2.f);

	const USailingSettings* Settings = USailingSettings::Get();
	if (CaptureHidesHud(Boat->IsCaptureMode(), CaptureShowsHud())) return; // reference captures: the picture only (-SailingCaptureHud keeps the HUD)
	if (Boat->IsPhotoMode())
	{
		// Nothing over the picture but a moment's hint and the camera's speed (H hides both). The shot is the scene and
		// this canvas, so neither is drawn while a photo is being taken (the panel and guides are Slate: never in it).
		if (Boat->ArePhotoHintsHidden() || Boat->IsTakingPhoto()) return;
		const double Now = FPlatformTime::Seconds();
		const bool bPad = SailUI::UsingGamepad();
		auto L = [bPad](const TCHAR* Action, bool bNegative = false) { return SailingBindings::Label(Action, bNegative, bPad); };
		const AFreeCamera* Cam = Boat->GetFreeCamera();
		const bool bOrbit = Cam && Cam->GetMode() == EFreeCameraMode::Orbit;
		const float Y = Canvas->ClipY / UIScale - 40.f;
		const FString Move = bPad ? L(TEXT("PhotoForward")) : L(TEXT("PhotoForward")) + L(TEXT("PhotoRight"), true) + L(TEXT("PhotoForward"), true) + L(TEXT("PhotoRight"));
		const FString Leave = bPad ? L(TEXT("PhotoBack")) : L(TEXT("Photo"));
		// Camera views slice 3: on a pad the zoom is X held with the left stick, the speed X held with the D-pad's up and
		// down (or the D-pad alone with the panel closed).
		const FString Zoom = bPad ? FString::Printf(TEXT("hold %s + left stick"), *L(TEXT("PhotoAlt"))) : FString(TEXT("wheel"));
		const FString Speed = bPad ? FString::Printf(TEXT("hold %s + D-pad"), *L(TEXT("PhotoAlt"))) : FString::Printf(TEXT("%s / %s"), *L(TEXT("PhotoSpeed"), true), *L(TEXT("PhotoSpeed")));
		if (Now < Boat->GetPhotoHintUntil())
		{
			// Camera views slice 2: it opens orbiting the boat; the left stick (WASD) goes round and in, the look turns.
			const FString Msg = Boat->GetStatusMessage();
			const FString PanelNote = Boat->IsPhotoPanelOpen() ? FString() : FString::Printf(TEXT(" %s opens the panel."), *L(TEXT("PhotoHideUI")));
			const FString Hint = bOrbit
				? FString::Printf(TEXT("Orbit: %s round the boat and in, %s / %s over and under, %s zoom. %s flies free, %s takes a photo, %s leaves.%s"),
					*Move, *L(TEXT("PhotoUpDown"), true), *L(TEXT("PhotoUpDown")), *Zoom, *L(TEXT("PhotoOrbit")), *L(TEXT("PhotoShot")), *Leave, *PanelNote)
				: FString::Printf(TEXT("Fly: %s fly, %s / %s up and down, %s speed, %s fast, %s zoom, %s orbit, %s back to the boat, %s takes a photo, %s leaves"),
					*Move, *L(TEXT("PhotoUpDown"), true), *L(TEXT("PhotoUpDown")), *Speed, *L(TEXT("PhotoBoost")), *Zoom,
					*L(TEXT("PhotoOrbit")), *L(TEXT("PhotoToBoat")), *L(TEXT("PhotoShot")), *Leave);
			Text(Msg.IsEmpty() ? Hint : Msg, 20.f, Y, FLinearColor::White, 0.8f);
		}
		if (Cam && Now < FMath::Max(Boat->GetPhotoReadoutUntil(), Boat->GetPhotoHintUntil()))
		{
			const float Mm = PhotoMath::FocalForFov(Cam->GetCamera()->FieldOfView);
			const FString Readout = bOrbit ? FString::Printf(TEXT("Orbit   %.0f mm"), Mm)
				: Cam->IsAtLeash() ? FString::Printf(TEXT("%.0f m/s   %.1f km from the boat (5 km at most)"), Cam->GetBaseSpeed(), Cam->GetLeashDistanceM() / 1000.0)
				: FString::Printf(TEXT("%g m/s"), Cam->GetBaseSpeed());
			Text(Readout, 20.f, Y - 28.f, FLinearColor::White, 0.8f);
		}
		return;
	}
	if (Boat->IsWatching())
	{
		const FReplay& Run = Boat->GetLastRun();
		const float W = 760.f, X = Canvas->ClipX / UIScale * 0.5f - W * 0.5f, Y = Canvas->ClipY / UIScale - 110.f;
		DrawRect(Panel, X * UIScale, Y * UIScale, W * UIScale, 90.f * UIScale);
		const double T = Boat->GetWatchTime(), D = Run.Duration();
		Text(FString::Printf(TEXT("Replay: %s   %d:%02d / %d:%02d   x%g"), *Run.Label, int32(T) / 60, int32(T) % 60, int32(D) / 60, int32(D) % 60, Boat->GetWatchSpeed()),
			X + 14.f, Y + 10.f, FLinearColor::White, 0.95f);
		DrawRect(FLinearColor(1, 1, 1, 0.2f), (X + 14.f) * UIScale, (Y + 42.f) * UIScale, (W - 28.f) * UIScale, 6.f * UIScale);
		DrawRect(Good, (X + 14.f) * UIScale, (Y + 42.f) * UIScale, float((W - 28.f) * (D > 0.0 ? T / D : 0.0)) * UIScale, 6.f * UIScale);
		Text(TEXT("Left / Right skip 10 s, Up / Down speed, mouse orbits, wheel zooms, comma returns to your boat"), X + 14.f, Y + 58.f, Dim, 0.75f);
		return;
	}
	if (Boat->IsKeysOpen())
	{
		DrawKeys(*Boat);
		return;
	}
	if (Boat->IsMenuOpen())
	{
		DrawMenu(*Boat);
		return;
	}
	if (Boat->IsControlsCardOpen())
	{
		DrawControlsCard(*Boat);
		return;
	}
	if (Boat->IsChartOpen())
	{
		DrawChart(*Boat);
		return;
	}
	if (Boat->IsLogOpen())
	{
		DrawLogbook(*Boat);
		return;
	}
	if (!Settings->bShowHud)
	{
		// Clean stills (-SailingNoHud) get no hint line either.
		static SailingArgs::FCachedFlag NoHudArg(TEXT("SailingNoHud"));
		const bool bNoHud = NoHudArg.Get();
		if (!bNoHud && !SlateHud.IsValid()) Text(FString::Printf(TEXT("%s: show instruments   %s: controls   Esc: settings"), *SailingBindings::Label(TEXT("ToggleHud"), false, false), *SailingBindings::Label(TEXT("ControlsCard"), false, false)), 20.f, 20.f, Dim, 0.8f);
		return;
	}
	if (SlateHud.IsValid())
	{
		// Graphics G4: the Slate HUD (UI/SailHud.h) draws everything the canvas did: instruments, tips, drill, race,
		// rules callouts and the coast's navigation.
		return;
	}
	DrawInstruments(*Boat);
	DrawControls(*Boat);
	DrawWeather(*Boat);
	DrawDrillAndStatus(*Boat);
	if (Settings->bLearningMode)
	{
		DrawWindDiagram(*Boat, FVector2D(Canvas->ClipX / UIScale - 140.f, 160.f), 100.f);
		DrawTips(*Boat);
	}
	DrawNavigation(*Boat, Settings->bLearningMode ? 300.f : 10.f);
	DrawTraffic(*Boat);
}

void ASailingHUD::DrawKeys(const ASailboatPawn& Boat)
{
	using namespace SailingHUDLocal;
	const TArray<ASailboatPawn::FKeyRow>& Rows = Boat.GetKeyRows();
	const float RowH = 24.f;
	const int32 PerColumn = FMath::Max(1, int32((Canvas->ClipY / UIScale - 200.f) / RowH));
	const int32 Columns = (Rows.Num() + PerColumn - 1) / PerColumn;
	const float ColW = 580.f, W = FMath::Max(1, Columns) * ColW + 40.f, H = FMath::Min(Rows.Num(), PerColumn) * RowH + 140.f;
	const float X = Canvas->ClipX / UIScale * 0.5f - W * 0.5f, Y = Canvas->ClipY / UIScale * 0.5f - H * 0.5f;
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.78f), X * UIScale, Y * UIScale, W * UIScale, H * UIScale);
	Text(TEXT("Keys"), X + 20.f, Y + 14.f, FLinearColor::White, 1.1f, true);
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		const float CX = X + 20.f + (I / PerColumn) * ColW, RY = Y + 60.f + (I % PerColumn) * RowH;
		const bool bSel = I == Boat.GetKeysIndex();
		if (bSel) DrawRect(FLinearColor(0.3f, 0.5f, 0.8f, 0.5f), (CX - 6.f) * UIScale, (RY - 3.f) * UIScale, (ColW - 20.f) * UIScale, RowH * UIScale);
		Text(Rows[I].Label, CX, RY, bSel ? FLinearColor::White : Dim, 0.78f);
		Text(bSel && Boat.IsCapturingKey() ? FString(TEXT("...")) : Rows[I].Key.GetDisplayName().ToString(), CX + 330.f, RY, bSel ? Good : FLinearColor::White, 0.78f);
		// The controller's button (rebound on the Controls screen), or the stick or trigger that drives the command.
		const FKey& Pad = Rows[I].PadKey.IsValid() ? Rows[I].PadKey : Rows[I].PadAxis;
		if (Pad.IsValid()) Text(SailingBindings::PadLabel(Pad), CX + 420.f, RY, Dim, 0.78f);
	}
	Text(Boat.GetKeysMessage(), X + 20.f, Y + H - 56.f, Boat.IsCapturingKey() ? Warn : Dim, 0.8f);
	Text(TEXT("Saved to your Input.ini. Controller buttons are rebound on the Controls screen (pause menu)."), X + 20.f, Y + H - 30.f, Dim, 0.7f);
}

void ASailingHUD::DrawLogbook(const ASailboatPawn& Boat)
{
	using namespace SailingHUDLocal;
	const FLogbook& Log = Boat.GetLogbook();
	const float W = 1240.f, H = Canvas->ClipY / UIScale - 80.f;
	const float X = Canvas->ClipX / UIScale * 0.5f - W * 0.5f, Y = 40.f;
	// Paper and ink.
	// UI overhaul: the brand's chart paper and inks (the menus' Logbook screen is the full page; this is the quick look on Y).
	DrawRect(SailUI::Paper, X * UIScale, Y * UIScale, W * UIScale, H * UIScale);
	const FLinearColor Ink = SailUI::PaperInk, Faint = SailUI::PaperMuted, Red = SailUI::PaperPort;
	Text(FString::Printf(TEXT("Ship's log: %s, %s"), *Log.GetBoat(), *Log.GetArea()), X + 20.f, Y + 12.f, Ink, 1.05f, true);
	const TArray<FLogEntry>& E = Log.GetEntries();
	const double Hours = E.Num() > 0 ? (E.Last().UnixTime - Log.SessionStartUnix) / 3600.0 : 0.0;
	Text(FString::Printf(TEXT("%.1f nm by the log in %.1f h; best speed %.1f kn. Saved to %s"), E.Num() ? E.Last().LogNm : 0.0, Hours, Log.MaxSpeedKnots,
		*FPaths::GetCleanFilename(Log.GetFilePath())), X + 20.f, Y + 48.f, Faint, 0.72f);
	const float Cols[] = { 20.f, 90.f, 340.f, 420.f, 490.f, 560.f, 640.f, 760.f, 830.f };
	const TCHAR* Heads[] = { TEXT("Time"), TEXT("Position"), TEXT("Course"), TEXT("Speed"), TEXT("Hdg M"), TEXT("Log nm"), TEXT("Wind"), TEXT("Sea"), TEXT("Remarks") };
	float RY = Y + 78.f;
	for (int32 I = 0; I < UE_ARRAY_COUNT(Cols); ++I) Text(Heads[I], X + Cols[I], RY, Faint, 0.75f);
	RY += 26.f;
	const int32 Rows = FMath::Max(1, int32((H - 130.f) / 22.f));
	for (int32 I = FMath::Max(0, E.Num() - Rows); I < E.Num(); ++I)
	{
		const FLogEntry& L = E[I];
		const FLinearColor C = L.Kind == TEXT("Watch") ? Ink : Red;
		Text(L.Clock, X + Cols[0], RY, C, 0.72f);
		Text(FLogbook::FormatPosition(L.Latitude, L.Longitude), X + Cols[1], RY, C, 0.72f);
		Text(FString::Printf(TEXT("%03.0f T"), L.CourseTrue), X + Cols[2], RY, C, 0.72f);
		Text(FString::Printf(TEXT("%.1f"), L.SpeedKnots), X + Cols[3], RY, C, 0.72f);
		Text(FString::Printf(TEXT("%03.0f"), L.HeadingMagnetic), X + Cols[4], RY, C, 0.72f);
		Text(FString::Printf(TEXT("%.1f"), L.LogNm), X + Cols[5], RY, C, 0.72f);
		Text(FString::Printf(TEXT("%03.0f %.0f kn"), L.WindFromDeg, L.WindKnots), X + Cols[6], RY, C, 0.72f);
		Text(FString::Printf(TEXT("%.1f m"), L.SeaMeters), X + Cols[7], RY, C, 0.72f);
		Text(L.Remarks.IsEmpty() ? FString(TEXT("Watch")) : L.Remarks, X + Cols[8], RY, C, 0.72f);
		RY += 22.f;
	}
	Text(TEXT("Y closes the log"), X + 20.f, Y + H - 28.f, Faint, 0.7f);
}

void ASailingHUD::DrawTraffic(const ASailboatPawn& Boat)
{
	using namespace SailingHUDLocal;
	const ATrafficManager* TM = ATrafficManager::Find(GetWorld());
	if (!TM) return;
	const USailingSettings* Settings = USailingSettings::Get();
	const double Now = TM->GetSim().GetTime();
	const float CX = Canvas->ClipX / UIScale * 0.5f, Bottom = Canvas->ClipY / UIScale;
	const FRulesCoach& Coach = TM->GetCoach();
	float Y = Bottom - 140.f;

	// Learning: what the rules say about the vessel that matters most right now.
	const FRulesCoach::FAdvice& A = Coach.GetAdvice();
	if (Settings->bLearningMode && A.bActive)
	{
		const float W = 700.f, H = 118.f;
		Y = Bottom - 150.f - H;
		DrawRect(Panel, (CX - W * 0.5f) * UIScale, Y * UIScale, W * UIScale, H * UIScale);
		const FLinearColor RoleColour = A.bGiveWay ? Warn : (A.bStandOn ? Good : Dim);
		Text(UTF8_TO_TCHAR(A.Who.c_str()), CX - W * 0.5f + 12.f, Y + 8.f, FLinearColor::White, 0.85f);
		Text(FString::Printf(TEXT("%s  (%s)"), UTF8_TO_TCHAR(A.Role.c_str()), UTF8_TO_TCHAR(A.Rule.c_str())), CX - W * 0.5f + 12.f, Y + 30.f, RoleColour, 0.95f);
		Text(UTF8_TO_TCHAR(A.Reason.c_str()), CX - W * 0.5f + 12.f, Y + 54.f, Dim, 0.72f);
		Text(UTF8_TO_TCHAR(A.Action.c_str()), CX - W * 0.5f + 12.f, Y + 74.f, FLinearColor::White, 0.75f);
		if (A.Tcpa > 0.0 && A.Tcpa < 900.0)
		{
			Text(FString::Printf(TEXT("Closest approach %.0f m in %.0f s"), A.Cpa, A.Tcpa), CX - W * 0.5f + 12.f, Y + 96.f, A.Cpa < 30.0 ? Bad : Dim, 0.72f);
		}
	}
	// Game mode: the rules score and the latest judgment.
	if (!Settings->bLearningMode || !Coach.GetScores().empty())
	{
		const std::vector<FRulesCoach::FScore>& Scores = Coach.GetScores();
		if (!Settings->bLearningMode)
		{
			Text(FString::Printf(TEXT("Rules score %+d"), Coach.GetScore()), CX - 70.f, 14.f, Coach.GetScore() < 0 ? Bad : Good, 0.95f);
		}
		if (!Scores.empty() && Now - Scores.back().Time < 8.0)
		{
			const FRulesCoach::FScore& Last = Scores.back();
			Text(FString::Printf(TEXT("%+d  %s"), Last.Points, UTF8_TO_TCHAR(Last.Text.c_str())), CX - 330.f, Y - 26.f, Last.Points < 0 ? Bad : Good, 0.8f);
		}
	}
	// Signals heard and vessels keeping clear: the last few seconds.
	float MY = Y - 52.f;
	const TArray<TPair<double, FString>>& Messages = TM->GetMessages();
	for (int32 I = Messages.Num() - 1, Shown = 0; I >= 0 && Shown < 3; --I)
	{
		if (Now - Messages[I].Key > 8.0) break;
		Text(Messages[I].Value, CX - 330.f, MY, FLinearColor(0.85f, 0.9f, 1.f), 0.75f);
		MY -= 22.f;
		++Shown;
	}

	// The race.
	const FRaceRunner* R = TM->GetRace();
	if (!R) return;
	const FRaceEntry* Me = R->FindEntry(FTrafficSim::PlayerId);
	const float X = 10.f, Top = 300.f, W = 330.f;
	const int32 Rows = R->IsOver() ? int32(R->Entries.size()) : 0;
	DrawRect(Panel, X * UIScale, Top * UIScale, W * UIScale, (104.f + Rows * 22.f) * UIScale);
	const double ToStart = R->StartTime() - Now;
	FString Head;
	FLinearColor HeadColour = FLinearColor::White;
	switch (R->Phase(Now))
	{
	case FRaceRunner::EPhase::Warning: Head = FString::Printf(TEXT("Start in %d:%02d   class flag up"), int32(ToStart) / 60, int32(ToStart) % 60); break;
	case FRaceRunner::EPhase::Preparatory: Head = FString::Printf(TEXT("Start in %d:%02d   class flag + P flag"), int32(ToStart) / 60, int32(ToStart) % 60); HeadColour = Warn; break;
	case FRaceRunner::EPhase::OneMinute: Head = FString::Printf(TEXT("Start in 0:%02d   P flag down"), int32(ToStart)); HeadColour = Bad; break;
	case FRaceRunner::EPhase::Racing: Head = FString::Printf(TEXT("Racing %d:%02d   position %d of %d"), int32(-ToStart) / 60, int32(-ToStart) % 60, TM->GetRacePosition(), int32(R->Entries.size())); HeadColour = Good; break;
	default: Head = TEXT("Race over: results"); break;
	}
	Text(Head, X + 12.f, Top + 8.f, HeadColour, 0.95f);
	if (Me)
	{
		Text(UTF8_TO_TCHAR(R->NextTask(*Me).c_str()), X + 12.f, Top + 34.f, Me->bOcs ? Bad : FLinearColor::White, 0.78f);
		// How far to the line (before the start) or to the next mark.
		const FVector2D P = Boat.GetMapPosition();
		if (!Me->bStarted || Me->bOcs)
		{
			Text(FString::Printf(TEXT("Line: %.0f m %s"), FMath::Abs(R->Course.CourseSide(P.X, P.Y)), R->Course.CourseSide(P.X, P.Y) > 0.0 ? TEXT("over (on the course side)") : TEXT("below")),
				X + 12.f, Top + 58.f, R->Course.CourseSide(P.X, P.Y) > 0.0 ? Bad : Dim, 0.75f);
		}
		else if (Me->NextMark < int32(R->Course.Marks.size()))
		{
			const FRaceMark& M = R->Course.Marks[Me->NextMark];
			const double Brg = SailingNav::BearingDeg(P, FVector2D(M.X, M.Y));
			Text(FString::Printf(TEXT("%s: %.0f m, bearing %03.0f"), UTF8_TO_TCHAR(M.Name.c_str()), FVector2D::Distance(P, FVector2D(M.X, M.Y)), Brg), X + 12.f, Top + 58.f, Dim, 0.75f);
		}
	}
	Text(TEXT("Esc > Race: Left ends the race"), X + 12.f, Top + 80.f, Dim, 0.65f);
	if (R->IsOver())
	{
		TArray<const FRaceEntry*> Sorted;
		for (const FRaceEntry& E : R->Entries) Sorted.Add(&E);
		Sorted.Sort([](const FRaceEntry& A2, const FRaceEntry& B2) { return A2.Points < B2.Points; });
		for (int32 I = 0; I < Sorted.Num(); ++I)
		{
			const FRaceEntry& E = *Sorted[I];
			const FString Line = E.bFinished ? FString::Printf(TEXT("%d. %s  %d:%02d  %d pt"), E.Place, UTF8_TO_TCHAR(E.Name.c_str()), int32(E.FinishTime - R->StartTime()) / 60, int32(E.FinishTime - R->StartTime()) % 60, E.Points)
				: FString::Printf(TEXT("-  %s  %s  %d pt"), UTF8_TO_TCHAR(E.Name.c_str()), UTF8_TO_TCHAR(E.Status.c_str()), E.Points);
			Text(Line, X + 12.f, Top + 104.f + I * 22.f, E.VesselId == FTrafficSim::PlayerId ? Good : FLinearColor::White, 0.78f);
		}
	}
}

void ASailingHUD::DrawNavigation(const ASailboatPawn& Boat, float Top)
{
	using namespace SailingHUDLocal;
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM || !GM->GetLake().IsCoast()) return;
	const FLakeData& Lake = GM->GetLake();
	const FBoatModel& Model = Boat.GetBoatModel();
	const FBoatTelemetry& T = Model.GetTelemetry();
	const float W = 270.f, X = Canvas->ClipX / UIScale - W - 10.f;
	const TArray<TPair<FString, FVector2D>>& Plan = Boat.GetVoyage().Marks.IsEmpty() ? Lake.Passage : Boat.GetVoyage().Marks;
	const bool bPassage = Boat.GetPassageIndex() >= 0 && Boat.GetPassageIndex() < Plan.Num();
	DrawRect(Panel, X * UIScale, Top * UIScale, W * UIScale, (bPassage ? 222.f : 196.f) * UIScale);
	float Y = Top + 8.f;
	const double HeadingT = Boat.GetHeadingTrueDeg();
	Text(FString::Printf(TEXT("Compass  %03.0f M"), SailingNav::TrueToMagnetic(HeadingT, Lake.VariationDeg)), X + 12.f, Y, FLinearColor::White, 1.f);
	Y += 24.f;
	// The depth sounder reads from the transducer (about 0.3 m down) to the bottom, in feet as the chart is.
	const double Depth = T.DepthUnderKeel + Model.GetConfig().Draft - 0.3;
	Text(FString::Printf(TEXT("Depth    %.1f ft"), Depth / 0.3048), X + 12.f, Y, T.DepthUnderKeel < 1.0 ? Warn : FLinearColor::White, 1.f);
	Y += 24.f;
	Text(FString::Printf(TEXT("Log      %.1f kn"), T.SpeedThroughWater / kKnot), X + 12.f, Y, FLinearColor::White, 1.f);
	Y += 24.f;
	const Vec3 V = Model.GetState().Velocity;
	const double Sog = FMath::Sqrt(V.X * V.X + V.Y * V.Y);
	if (Boat.IsGpsShown())
	{
		const double Cog = SailingNav::NormalizeDeg(FMath::RadiansToDegrees(FMath::Atan2(V.Y, V.X)) + Boat.GetConvergenceDeg());
		Text(FString::Printf(TEXT("GPS      %.1f kn  %03.0f T"), Sog / kKnot, Sog > 0.1 ? Cog : HeadingT), X + 12.f, Y, Dim, 0.9f);
	}
	else
	{
		Text(TEXT("GPS      off (O)"), X + 12.f, Y, Dim, 0.9f);
	}
	Y += 24.f;
	if (Lake.IsTidal())
	{
		// Tide: height above chart datum (MLLW) and the next turn, in local time.
		FTideEvent Next;
		FString TideLine = FString::Printf(TEXT("Tide     %+.1f ft"), GM->GetTideHeight() / 0.3048);
		if (GM->GetNextTide(Next))
		{
			const double Local = Next.Time + GM->GetUtcOffsetHours() * 3600.0;
			const int32 Minutes = int32(FMath::Fmod(Local / 60.0, 1440.0));
			TideLine += FString::Printf(TEXT("  %s %02d:%02d"), Next.Type == FTideEvent::High ? TEXT("HW") : TEXT("LW"), Minutes / 60, Minutes % 60);
		}
		Text(TideLine, X + 12.f, Y, FLinearColor::White, 0.9f);
		Y += 24.f;
		const Vec3 Cur = GM->GetCurrentAt(Model.OriginPosition().X, Model.OriginPosition().Y);
		const double Set = SailingNav::NormalizeDeg(FMath::RadiansToDegrees(FMath::Atan2(Cur.Y, Cur.X)) + Boat.GetConvergenceDeg());
		const double Drift = FMath::Sqrt(Cur.X * Cur.X + Cur.Y * Cur.Y);
		Text(Drift < 0.03 ? FString(TEXT("Current  slack")) : FString::Printf(TEXT("Current  %.1f kn setting %03.0f T"), Drift / kKnot, Set), X + 12.f, Y, Dim, 0.9f);
		Y += 24.f;
	}
	if (bPassage)
	{
		// The passage plan: the next waypoint by GPS, bearing in degrees magnetic, and time at the speed made good.
		const TPair<FString, FVector2D>& Waypoint = Plan[Boat.GetPassageIndex()];
		const FVector2D Here = Boat.GetMapPosition();
		const auto Leg = SailingNav::PassageLeg(Model.GetPassageAnchor(), Here, Waypoint.Value);
		const double Dist = Leg.Metres;
		const double Brg = SailingNav::TrueToMagnetic(Leg.TrueDeg, Lake.VariationDeg);
		Text(FString::Printf(TEXT("Next   %s %s %03.0f M%s"), *Waypoint.Key, *SailingNav::FormatDistance(Dist), Brg,
			Sog > 0.5 ? *FString::Printf(TEXT("  %.0f min"), Dist / Sog / 60.0) : TEXT("")), X + 12.f, Y, Warn, 0.72f);
		Y += 24.f;
	}
	Text(TEXT("P chart   U bearing   O GPS   Y log"), X + 12.f, Y + 2.f, Dim, 0.75f);
}

void ASailingHUD::DrawChart(const ASailboatPawn& Boat, bool bInMenu)
{
	using namespace SailingHUDLocal;
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM) return;
	const FChartData& Chart = GM->GetChart();
	const FLakeData& Lake = GM->GetLake();
	const SailingNav::FPlot& Plot = Boat.GetPlot();
	const double Var = Lake.VariationDeg;
	const float SW = Canvas->ClipX, SH = Canvas->ClipY;
	const FVector2D Center = Boat.GetChartCenter();
	const double Mpp = Boat.GetChartMetersPerPixel() / UIScale; // meters per screen pixel
	auto ToScreen = [&](const FVector2D& P) { return FVector2D(SW * 0.5 + (P.Y - Center.Y) / Mpp, SH * 0.5 - (P.X - Center.X) / Mpp); };
	const FBox2D View(FVector2D(Center.X - SH * 0.5 * Mpp, Center.Y - SW * 0.5 * Mpp), FVector2D(Center.X + SH * 0.5 * Mpp, Center.Y + SW * 0.5 * Mpp));
	auto Visible = [&](const FBox2D& B) { return B.bIsValid && B.Intersect(View); };
	const FLinearColor Ink(0.08f, 0.08f, 0.1f), Magenta = FLinearColor::FromSRGBColor(FColor(200, 30, 140)), ContourInk = FLinearColor::FromSRGBColor(FColor(70, 110, 160));

	// Paper: white inside the chart's coverage (dredged channels, not depth areas in the ENC, print white), grey beyond.
	DrawRect(FLinearColor(0.6f, 0.6f, 0.6f), 0.f, 0.f, SW, SH);
	if (Chart.Bounds.bIsValid)
	{
		const FVector2D A = ToScreen(FVector2D(Chart.Bounds.Max.X, Chart.Bounds.Min.Y)), B = ToScreen(FVector2D(Chart.Bounds.Min.X, Chart.Bounds.Max.Y));
		DrawRect(FLinearColor::White, A.X, A.Y, B.X - A.X, B.Y - A.Y);
	}
	TArray<FCanvasUVTri> Tris;
	Tris.Reserve(Chart.TriangleClass.Num());
	for (int32 Block = 0; Block < Chart.TriangleBounds.Num(); ++Block)
	{
		if (!Visible(Chart.TriangleBounds[Block])) continue;
		const int32 End = FMath::Min((Block + 1) * FChartData::TrianglesPerBlock, Chart.TriangleClass.Num());
		for (int32 I = Block * FChartData::TrianglesPerBlock; I < End; ++I)
		{
			FCanvasUVTri Tri;
			Tri.V0_Pos = ToScreen(Chart.Triangles[3 * I]);
			Tri.V1_Pos = ToScreen(Chart.Triangles[3 * I + 1]);
			Tri.V2_Pos = ToScreen(Chart.Triangles[3 * I + 2]);
			Tri.V0_Color = Tri.V1_Color = Tri.V2_Color = SailingChart::AreaColour(Chart.TriangleClass[I]);
			Tris.Add(Tri);
		}
	}
	if (Tris.Num() > 0)
	{
		FCanvasTriangleItem Item(Tris, GWhiteTexture);
		Item.BlendMode = SE_BLEND_Opaque;
		Canvas->DrawItem(Item);
	}

	auto DrawPolyline = [&](const FChartData::FLine& L, const FLinearColor& Colour, float Thickness, bool bDashed = false)
	{
		if (!Visible(L.Bounds)) return;
		FVector2D Prev = ToScreen(L.Points[0]);
		for (int32 I = 1; I < L.Points.Num(); ++I)
		{
			const FVector2D P = ToScreen(L.Points[I]);
			if (!bDashed || (I % 2) == 1) DrawLine(Prev.X, Prev.Y, P.X, P.Y, Colour, Thickness);
			Prev = P;
		}
	};
	const double Zoom = Boat.GetChartMetersPerPixel(); // m per (1080p) pixel: smaller is closer in
	if (Zoom < 25.0) for (const FChartData::FLine& L : Chart.Contours) DrawPolyline(L, ContourInk, 1.f);
	for (const FChartData::FLine& L : Chart.Channels) DrawPolyline(L, Magenta, 1.f, true);
	for (const FChartData::FLine& L : Chart.Coast) DrawPolyline(L, Ink, 1.5f);
	if (Zoom < 8.0) for (const FChartData::FLine& L : Chart.Docks) DrawPolyline(L, Ink, 1.f);
	for (const FChartData::FLine& L : Chart.Bridges) DrawPolyline(L, Ink, 2.5f);

	UFont* Small = GEngine->GetSmallFont();
	UFont* Tiny = GEngine->GetTinyFont();
	// Soundings in feet, thinned so they never pile up.
	if (Zoom < 14.0)
	{
		TSet<int64> Used;
		const float Cell = 34.f * UIScale;
		for (const FVector3d& S : Chart.Soundings)
		{
			const FVector2D P = ToScreen(FVector2D(S.X, S.Y));
			if (P.X < 0 || P.Y < 0 || P.X > SW || P.Y > SH) continue;
			const int64 Key = (int64(P.X / Cell) << 32) | int64(P.Y / Cell);
			if (Used.Contains(Key)) continue;
			Used.Add(Key);
			DrawText(SailingChart::SoundingText(S.Z), Ink, P.X - 5.f * UIScale, P.Y - 6.f * UIScale, Tiny, UIScale);
		}
	}

	// ENC hazards may have no surveyed least depth. Show their positions without a sounding.
	if (Zoom < 20.0) for (const FChartData::FLine& H : Chart.Hazards)
	{
		if (!Visible(H.Bounds)) continue;
		if (H.Points.Num() > 1) DrawPolyline(H, Magenta, 1.5f);
		const FVector2D P = ToScreen(H.Points[0]);
		const float D = 4.f * UIScale;
		DrawLine(P.X - D, P.Y - D, P.X + D, P.Y + D, Magenta, 2.f);
		DrawLine(P.X + D, P.Y - D, P.X - D, P.Y + D, Magenta, 2.f);
		if (Zoom < 5.0) DrawText(H.Kind, Ink, P.X + D, P.Y - D, Tiny, UIScale);
	}

	// Aids to navigation (U.S. Chart No. 1): buoys and beacons in their colors, a magenta flare on every light.
	TArray<FCanvasUVTri> Symbols;
	auto Tri = [&](const FVector2D& A, const FVector2D& B, const FVector2D& C, const FLinearColor& Colour)
	{
		FCanvasUVTri T;
		T.V0_Pos = A; T.V1_Pos = B; T.V2_Pos = C;
		T.V0_Color = T.V1_Color = T.V2_Color = Colour;
		Symbols.Add(T);
	};
	auto Quad = [&](const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, const FLinearColor& Colour) { Tri(A, B, C, Colour); Tri(A, C, D, Colour); };
	const float U = FMath::Clamp(float(6.0 / FMath::Sqrt(Zoom)), 0.8f, 2.0f) * UIScale; // symbol size
	TArray<TPair<FVector2D, FString>> Labels;
	TArray<FVector2D> Outlines;
	for (const FNavaid& N : Lake.Navaids)
	{
		const FVector2D P = ToScreen(FVector2D(N.X, N.Y));
		if (P.X < -20 || P.Y < -20 || P.X > SW + 20 || P.Y > SH + 20) continue;
		const FLinearColor C = SailingChart::AidColour(N);
		const SailingChart::ESymbol Sym = SailingChart::SymbolFor(N);
		if (N.bLit)
		{
			// The light flare: a magenta teardrop from the position, pointing up and to the right.
			Tri(P, P + FVector2D(5.f, -12.f) * U, P + FVector2D(9.f, -9.f) * U, Magenta);
		}
		switch (Sym)
		{
		case SailingChart::ESymbol::Can:
			Quad(P + FVector2D(-3.f, -1.f) * U, P + FVector2D(3.f, -1.f) * U, P + FVector2D(4.f, -7.f) * U, P + FVector2D(-2.f, -7.f) * U, C);
			break;
		case SailingChart::ESymbol::Nun:
			Tri(P + FVector2D(-4.f, -1.f) * U, P + FVector2D(4.f, -1.f) * U, P + FVector2D(1.5f, -9.f) * U, C);
			break;
		case SailingChart::ESymbol::Beacon:
			if (N.Colours.Num() == 0 && N.DaymarkColours.Num() == 0 && N.CatLam == 0)
			{
				// A private or special-purpose beacon with no charted color: the plain beacon outline.
				Outlines.Add(P + FVector2D(0.f, -4.f) * U);
				break;
			}
			// Daybeacon: green square, red triangle (by the daymark's shape when charted, else by side).
			if (C.R > C.G) Tri(P + FVector2D(-4.f, -2.f) * U, P + FVector2D(4.f, -2.f) * U, P + FVector2D(0.f, -9.f) * U, C);
			else Quad(P + FVector2D(-3.5f, -2.f) * U, P + FVector2D(3.5f, -2.f) * U, P + FVector2D(3.5f, -9.f) * U, P + FVector2D(-3.5f, -9.f) * U, C);
			break;
		case SailingChart::ESymbol::LightMajor:
			Tri(P + FVector2D(-2.f, 0.f) * U, P + FVector2D(2.f, 0.f) * U, P + FVector2D(0.f, -14.f) * U, Magenta);
			break;
		default: // pillar, spar, sphere: a slanted buoy
			Quad(P + FVector2D(-3.5f, -1.f) * U, P + FVector2D(3.5f, -1.f) * U, P + FVector2D(4.5f, -8.f) * U, P + FVector2D(-1.f, -10.f) * U, C);
			break;
		}
		if (Zoom < 6.0) Labels.Add({ P + FVector2D(8.f, -2.f) * U, SailingChart::AidLabel(N) });
	}
	if (Symbols.Num() > 0)
	{
		FCanvasTriangleItem Item(Symbols, GWhiteTexture);
		Canvas->DrawItem(Item);
	}
	for (const FNavaid& N : Lake.Navaids)
	{
		// The position circle at the foot of each symbol.
		const FVector2D P = ToScreen(FVector2D(N.X, N.Y));
		if (P.X < 0 || P.Y < 0 || P.X > SW || P.Y > SH) continue;
		DrawRect(Ink, P.X - 1.5f, P.Y - 1.5f, 3.f, 3.f);
	}
	for (const FVector2D& O : Outlines)
	{
		const float H = 3.f * U;
		DrawLine(O.X - H, O.Y - H, O.X + H, O.Y - H, Ink, 1.f);
		DrawLine(O.X + H, O.Y - H, O.X + H, O.Y + H, Ink, 1.f);
		DrawLine(O.X + H, O.Y + H, O.X - H, O.Y + H, Ink, 1.f);
		DrawLine(O.X - H, O.Y + H, O.X - H, O.Y - H, Ink, 1.f);
	}
	for (const TPair<FVector2D, FString>& L : Labels) DrawText(L.Value, FLinearColor(0.3f, 0.05f, 0.3f), L.Key.X, L.Key.Y, Tiny, UIScale);
	if (Zoom < 10.0)
	{
		for (const FLandmark& L : Lake.Landmarks)
		{
			if (!L.bConspicuous || L.Name.IsEmpty() || L.Name == TEXT("Landmark")) continue;
			const FVector2D P = ToScreen(FVector2D(L.X, L.Y));
			if (P.X < 0 || P.Y < 0 || P.X > SW || P.Y > SH) continue;
			for (int32 I = 0; I < 12; ++I)
			{
				const float A0 = I * PI / 6.f, A1 = (I + 1) * PI / 6.f;
				DrawLine(P.X + 4.f * UIScale * FMath::Cos(A0), P.Y + 4.f * UIScale * FMath::Sin(A0), P.X + 4.f * UIScale * FMath::Cos(A1), P.Y + 4.f * UIScale * FMath::Sin(A1), Ink, 1.f);
			}
			DrawText(SailingChart::PlaceName(L.Name).ToUpper(), Ink, P.X + 6.f * UIScale, P.Y - 4.f * UIScale, Tiny, UIScale);
		}
	}

	// The plot: bearing lines (LOPs), the fix, the DR track.
	auto Circle = [&](const FVector2D& P, float R, const FLinearColor& Colour, float Thick)
	{
		for (int32 I = 0; I < 20; ++I)
		{
			const float A0 = I * PI / 10.f, A1 = (I + 1) * PI / 10.f;
			DrawLine(P.X + R * FMath::Cos(A0), P.Y + R * FMath::Sin(A0), P.X + R * FMath::Cos(A1), P.Y + R * FMath::Sin(A1), Colour, Thick);
		}
	};
	const double Now = Boat.GetSessionTime();
	for (const SailingNav::FBearing& B : Plot.Bearings)
	{
		const bool bRecent = Now - B.Time <= SailingNav::FPlot::FixWindow;
		const double Back = FMath::DegreesToRadians(SailingNav::MagneticToTrue(B.MagneticDeg, Var) - B.ConvergenceDeg + 180.0);
		// Drawn from the object to a little past the boat's side, as on paper.
		const double Length = FVector2D::Distance(B.Object, Plot.bHasFix ? Plot.Fix : Plot.Dr) * 1.12 + 300.0;
		const FVector2D A = ToScreen(B.Object), E = ToScreen(B.Object + FVector2D(FMath::Cos(Back), FMath::Sin(Back)) * Length);
		DrawLine(A.X, A.Y, E.X, E.Y, bRecent ? Ink : FLinearColor(0.4f, 0.4f, 0.4f), bRecent ? 1.5f : 1.f);
		const FVector2D Mid = A + (E - A) * 0.35;
		DrawText(FString::Printf(TEXT("%03.0f M"), B.MagneticDeg), Ink, Mid.X + 4.f, Mid.Y, Small, UIScale * 0.9f);
	}
	if (Plot.DrTrack.Num() > 0)
	{
		FVector2D Prev = ToScreen(Plot.DrTrack[0]);
		for (int32 I = 1; I <= Plot.DrTrack.Num(); ++I)
		{
			const FVector2D P = ToScreen(I < Plot.DrTrack.Num() ? Plot.DrTrack[I] : Plot.Dr);
			DrawLine(Prev.X, Prev.Y, P.X, P.Y, Ink, 1.f);
			Prev = P;
		}
		// DR position: a half circle (Chapman's convention) with "DR".
		const FVector2D D = ToScreen(Plot.Dr);
		for (int32 I = 0; I < 10; ++I)
		{
			const float A0 = PI + I * PI / 10.f, A1 = PI + (I + 1) * PI / 10.f;
			DrawLine(D.X + 7.f * UIScale * FMath::Cos(A0), D.Y + 7.f * UIScale * FMath::Sin(A0), D.X + 7.f * UIScale * FMath::Cos(A1), D.Y + 7.f * UIScale * FMath::Sin(A1), Ink, 2.f);
		}
		DrawLine(D.X - 7.f * UIScale, D.Y, D.X + 7.f * UIScale, D.Y, Ink, 2.f);
		DrawText(TEXT("DR"), Ink, D.X + 8.f * UIScale, D.Y - 18.f * UIScale, Small, UIScale);
	}
	if (Plot.bHasFix)
	{
		const FVector2D F = ToScreen(Plot.Fix);
		Circle(F, 7.f * UIScale, Ink, 2.f);
		DrawRect(Ink, F.X - 1.5f, F.Y - 1.5f, 3.f, 3.f);
		const int32 Minutes = FMath::RoundToInt((Now - Plot.FixTime) / 60.0);
		DrawText(FString::Printf(TEXT("FIX (%d min ago, cocked hat %.0f m)"), Minutes, Plot.FixSpread), Ink, F.X + 9.f * UIScale, F.Y + 4.f * UIScale, Small, UIScale * 0.9f);
	}

	// Other vessels as a chartplotter shows AIS targets (with the GPS on): a pointed outline along her heading.
	if (Boat.IsGpsShown())
	{
		if (const ATrafficManager* TM = ATrafficManager::Find(GetWorld()))
		{
			for (const FTrafficVessel& V : TM->GetSim().GetVessels())
			{
				const FVesselSnapshot S = V.Snapshot();
				const FVector2D P = ToScreen(FVector2D(S.X, S.Y));
				if (P.X < 0 || P.Y < 0 || P.X > SW || P.Y > SH) continue;
				const FLinearColor C = V.IsSail() ? FLinearColor(0.1f, 0.5f, 0.2f) : (V.Kind == ETrafficKind::Ship || V.Kind == ETrafficKind::TugAndTow ? Magenta : Ink);
				const double H = S.Heading;
				const FVector2D Fwd(FMath::Sin(H), -FMath::Cos(H)), Side(-Fwd.Y, Fwd.X);
				const float L = FMath::Max(7.f * UIScale, float(0.5 * S.Length / Mpp));
				DrawLine(P.X + Fwd.X * L, P.Y + Fwd.Y * L, P.X - Fwd.X * L + Side.X * L * 0.45f, P.Y - Fwd.Y * L + Side.Y * L * 0.45f, C, 1.5f);
				DrawLine(P.X + Fwd.X * L, P.Y + Fwd.Y * L, P.X - Fwd.X * L - Side.X * L * 0.45f, P.Y - Fwd.Y * L - Side.Y * L * 0.45f, C, 1.5f);
				DrawLine(P.X - Fwd.X * L + Side.X * L * 0.45f, P.Y - Fwd.Y * L + Side.Y * L * 0.45f, P.X - Fwd.X * L - Side.X * L * 0.45f, P.Y - Fwd.Y * L - Side.Y * L * 0.45f, C, 1.5f);
				// Course over ground vector: six minutes ahead.
				const FVector2D Ahead = ToScreen(FVector2D(S.X + S.VX * 360.0, S.Y + S.VY * 360.0));
				DrawLine(P.X, P.Y, Ahead.X, Ahead.Y, C, 1.f);
				if (Zoom < 12.0) DrawText(UTF8_TO_TCHAR(V.Name.c_str()), C, P.X + 8.f * UIScale, P.Y + 4.f * UIScale, Tiny, UIScale);
			}
		}
	}

	// The arrival circle is a game objective, separate from charted features.
	if (Lake.ArrivalRadiusM > 0 && !Lake.Passage.IsEmpty() && Zoom < 40.0)
	{
		const FVector2D Centre = ToScreen(Lake.Passage.Last().Value);
		const double R = Lake.ArrivalRadiusM / Mpp;
		const FLinearColor Goal = FLinearColor::FromSRGBColor(FColor(0, 95, 95));
		FVector2D Prev = Centre + FVector2D(R, 0);
		for (int32 I = 1; I <= 48; ++I)
		{
			const double A = 2.0 * PI * I / 48;
			const FVector2D At = Centre + FVector2D(FMath::Cos(A), FMath::Sin(A)) * R;
			DrawLine(Prev.X, Prev.Y, At.X, At.Y, Goal, 2.f);
			Prev = At;
		}
		DrawText(TEXT("Passage finish"), Goal, Centre.X + R + 4.f, Centre.Y, Small, UIScale);
	}

	// Completed legs stay on the chart. The active leg follows the GPS or the DR.
	const auto& Voyage = Boat.GetVoyage();
	FVector2D Previous = Voyage.Origin;
	FVector2D LastLabel(-1000.,-1000.);
	for (int I = 0; I < Voyage.Marks.Num(); ++I)
	{
		const bool Active = I == Voyage.Next;
		const auto Colour = I < Voyage.Next ? FLinearColor(.32f,.4f,.4f) :
			Active ? FLinearColor(.86f,.15f,.025f) : FLinearColor(.015f,.18f,.45f);
		const auto A = ToScreen(Active ? (Boat.IsGpsShown() ? Boat.GetMapPosition() : Plot.Dr) : Previous);
		Previous = Voyage.Marks[I].Value;
		const auto B = ToScreen(Previous);
		DrawLine(A.X,A.Y,B.X,B.Y,Colour,(Active ? 3.f : 2.f)*UIScale);
		if (!View.IsInsideOrOn(Previous)) continue;
		const float R = (Active ? 7.f : 4.f)*UIScale;
		DrawRect(Colour,B.X-R,B.Y-R,2*R,2*R);
		if (Active || FVector2D::Distance(B,LastLabel) > 48.*UIScale)
		{
			const FString Label = Active || Zoom < 20. ? FString::Printf(TEXT("%d  %s"),I+1,*Voyage.Marks[I].Key) : FString::FromInt(I+1);
			DrawText(Label,Colour,B.X+R+3,B.Y-22*UIScale,Small,UIScale);
			LastLabel = B;
		}
	}

	// The boat (GPS) and her heading.
	const FVector2D Me = Boat.GetMapPosition();
	if (Boat.IsGpsShown())
	{
		const FVector2D P = ToScreen(Me);
		const double H = FMath::DegreesToRadians(Boat.GetHeadingGridDeg());
		const FVector2D Fwd(FMath::Sin(H), -FMath::Cos(H)), Side(-Fwd.Y, Fwd.X);
		const float L = 10.f * UIScale;
		DrawLine(P.X + Fwd.X * L, P.Y + Fwd.Y * L, P.X - Fwd.X * L + Side.X * L * 0.5f, P.Y - Fwd.Y * L + Side.Y * L * 0.5f, Bad, 2.5f);
		DrawLine(P.X + Fwd.X * L, P.Y + Fwd.Y * L, P.X - Fwd.X * L - Side.X * L * 0.5f, P.Y - Fwd.Y * L - Side.Y * L * 0.5f, Bad, 2.5f);
		DrawLine(P.X - Fwd.X * L + Side.X * L * 0.5f, P.Y - Fwd.Y * L + Side.Y * L * 0.5f, P.X - Fwd.X * L - Side.X * L * 0.5f, P.Y - Fwd.Y * L - Side.Y * L * 0.5f, Bad, 2.5f);
		DrawLine(P.X, P.Y, P.X + Fwd.X * 60.f * UIScale, P.Y + Fwd.Y * 60.f * UIScale, Bad, 1.f);
	}

	// Course line: from the boat (GPS) or the DR to the crosshair, with its true and magnetic course and distance.
	const FVector2D From = Boat.IsGpsShown() ? Me : Plot.Dr;
	const FVector2D FS = ToScreen(From), CS(SW * 0.5f, SH * 0.5f);
	DrawLine(CS.X - 12.f, CS.Y, CS.X + 12.f, CS.Y, Ink, 1.f);
	DrawLine(CS.X, CS.Y - 12.f, CS.X, CS.Y + 12.f, Ink, 1.f);
	const auto Leg = SailingNav::PassageLeg(Boat.GetBoatModel().GetPassageAnchor(), From, Center);
	const double Dist = Leg.Metres;
	if (Dist > 20.0 && Voyage.Marks.IsEmpty())
	{
		DrawLine(FS.X, FS.Y, CS.X, CS.Y, Magenta, 1.5f);
		const double Course = Leg.TrueDeg;
		const double Sog = FMath::Max(Boat.GetBoatModel().GetTelemetry().SpeedThroughWater, 0.3);
		DrawText(FString::Printf(TEXT("%03.0f T  %03.0f M  %s  %.0f min"), Course, SailingNav::TrueToMagnetic(Course, Var), *SailingNav::FormatDistance(Dist), Dist / Sog / 60.0),
			Magenta, CS.X + 14.f * UIScale, CS.Y + 6.f * UIScale, Small, UIScale);
	}

	// Compass rose: true outside (star at north), magnetic inside, turned by the variation.
	// (In the game menu the rose, the scale and the title block keep clear of its tabs above and its prompts below.)
	const FVector2D Rose(SW - 150.f * UIScale, SH - (bInMenu ? 230.f : 170.f) * UIScale);
	const FGeoAnchor& Anchor = Boat.GetBoatModel().GetPassageAnchor();
	const double Convergence = Anchor.bValid ? FMath::RadiansToDegrees(Anchor.MetricAt(SailingNav::LatLonAt(Anchor, Center)).ConvergenceRad) : 0.0;
	const float RO = 110.f * UIScale, RI = 80.f * UIScale;
	Circle(Rose, RO, Magenta, 1.f);
	Circle(Rose, RI, Magenta, 1.f);
	for (int32 D = 0; D < 360; D += 10)
	{
		const float AT = FMath::DegreesToRadians(float(D - Convergence)), AM = FMath::DegreesToRadians(float(D + Var - Convergence));
		const float LT = D % 30 == 0 ? 10.f : 5.f;
		DrawLine(Rose.X + RO * FMath::Sin(AT), Rose.Y - RO * FMath::Cos(AT), Rose.X + (RO - LT * UIScale) * FMath::Sin(AT), Rose.Y - (RO - LT * UIScale) * FMath::Cos(AT), Magenta, 1.f);
		DrawLine(Rose.X + RI * FMath::Sin(AM), Rose.Y - RI * FMath::Cos(AM), Rose.X + (RI - LT * UIScale) * FMath::Sin(AM), Rose.Y - (RI - LT * UIScale) * FMath::Cos(AM), Magenta, 1.f);
		if (D % 30 == 0)
		{
			DrawText(FString::Printf(TEXT("%d"), D), Magenta, Rose.X + (RO + 12.f * UIScale) * FMath::Sin(AT) - 8.f * UIScale, Rose.Y - (RO + 12.f * UIScale) * FMath::Cos(AT) - 6.f * UIScale, Tiny, UIScale);
		}
	}
	Symbols.Reset();
	const FVector2D North = FVector2D(0.0, -1.0).GetRotated(-Convergence);
	const FVector2D Wing(-North.Y, North.X);
	const FVector2D Base = Rose + North * (RO - 10.f * UIScale);
	Tri(Rose + North * (RO + 4.f * UIScale), Base - Wing * (5.f * UIScale), Base + Wing * (5.f * UIScale), Magenta);
	{
		FCanvasTriangleItem Star(Symbols, GWhiteTexture);
		Canvas->DrawItem(Star);
	}
	const double VarMin = FMath::Abs(Var) * 60.0;
	DrawText(FString::Printf(TEXT("VAR %d%c%02d'%s (%d)"), int32(VarMin / 60.0), TCHAR(0xB0), int32(FMath::Fmod(VarMin, 60.0)), Var >= 0.0 ? TEXT("E") : TEXT("W"), 2026), Magenta, Rose.X - 50.f * UIScale, Rose.Y - 6.f * UIScale, Small, UIScale);

	// Keep the bar legible at both harbour and regional scales.
	const double ScaleNm = Zoom >= 250. ? 50. : Zoom >= 60. ? 10. : Zoom > 3. ? 1. : .1;
	const double BarM = ScaleNm * SailingNav::MetersPerNauticalMile;
	const float BarPx = float(BarM / Mpp), BX = 30.f * UIScale, BY = SH - (bInMenu ? 110.f : 40.f) * UIScale;
	DrawRect(Ink, BX, BY, BarPx, 4.f * UIScale);
	DrawText(FString::Printf(TEXT("%g nm"), ScaleNm), Ink, BX, BY - 18.f * UIScale, Small, UIScale);

	// Title block and keys.
	const float TB = bInMenu ? 140.f : 10.f;
	DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.85f), 10.f * UIScale, TB * UIScale, 520.f * UIScale, (bInMenu ? 66.f : 92.f) * UIScale);
	Text(Lake.FileName == TEXT("MiamiBimini") ? FString(TEXT("Miami to the Exumas   •   Modelled island depths"))
		: FString::Printf(TEXT("%s  (NOAA ENC)  soundings in feet at MLLW"), *Lake.LakeName), 20.f, TB + 6.f, Ink, 0.95f);
	FTideEvent Next;
	const bool bNext = GM->GetNextTide(Next);
	const int32 NextMin = bNext ? int32(FMath::Fmod((Next.Time + GM->GetUtcOffsetHours() * 3600.0) / 60.0, 1440.0)) : 0;
	Text(FString::Printf(TEXT("Tide %+.1f ft%s   Not for navigation"), GM->GetTideHeight() / 0.3048,
		bNext ? *FString::Printf(TEXT(", %s %02d:%02d"), Next.Type == FTideEvent::High ? TEXT("high") : TEXT("low"), NextMin / 60, NextMin % 60) : TEXT("")), 20.f, TB + 30.f, Ink, 0.85f);
	// (The game menu's prompt bar lists its keys.)
	if (!bInMenu) Text(TEXT("Mouse pans, wheel zooms, P closes.  U bearing on what the camera faces,  O GPS,  I clear the plot"), 20.f, 64.f, Ink, 0.7f);
}

void ASailingHUD::DrawInstruments(const ASailboatPawn& Boat)
{
	using namespace SailingHUDLocal;
	const FBoatTelemetry& T = Boat.GetBoatModel().GetTelemetry();
	DrawRect(Panel, 10.f * UIScale, 10.f * UIScale, 330.f * UIScale, 278.f * UIScale);

	double Heading = FMath::RadiansToDegrees(T.Heading);
	if (Heading < 0.0) Heading += 360.0;
	const double Twd = FMath::Fmod(Heading + FMath::RadiansToDegrees(T.TrueWindAngle) + 360.0, 360.0);
	const double Awa = FMath::RadiansToDegrees(T.ApparentWindAngle);
	const double Heel = FMath::RadiansToDegrees(T.Heel);
	const double HeelLeeward = Heel * Boat.GetBoatModel().GetState().WindwardSide;

	float Y = 18.f;
	Text(FString::Printf(TEXT("%.1f kn"), T.BoatSpeed / kKnot), 22.f, Y, FLinearColor::White, 1.6f, true);
	Text(TEXT("boat speed"), 200.f, Y + 12.f, Dim, 0.8f);
	Y += 46.f;
	Text(FString::Printf(TEXT("Heading   %03.0f"), Heading), 22.f, Y);
	Y += 24.f;
	Text(FString::Printf(TEXT("App. wind %3.0f %s  %.1f kn"), FMath::Abs(Awa), Awa >= 0.0 ? TEXT("stbd") : TEXT("port"), T.ApparentWindSpeed / kKnot), 22.f, Y);
	Y += 24.f;
	Text(FString::Printf(TEXT("True wind %03.0f  %.1f kn"), Twd, T.TrueWindSpeed / kKnot), 22.f, Y);
	Y += 24.f;
	Text(FString::Printf(TEXT("TWA       %3.0f %s"), FMath::Abs(FMath::RadiansToDegrees(T.TrueWindAngle)), T.TrueWindAngle >= 0.0 ? TEXT("(starboard tack)") : TEXT("(port tack)")), 22.f, Y);
	Y += 24.f;
	Text(FString::Printf(TEXT("Heel      %3.0f%s"), FMath::Abs(Heel), HeelLeeward < -1.0 ? TEXT("  to windward") : TEXT("")), 22.f, Y,
		FMath::Abs(Heel) > 25.0 ? Bad : (FMath::Abs(Heel) > 20.0 ? Warn : FLinearColor::White));
	Y += 24.f;
	Text(FString::Printf(TEXT("VMG       %.1f kn"), T.VMG / kKnot), 22.f, Y);
	Y += 24.f;
	Text(FString::Printf(TEXT("Leeway    %.1f"), FMath::Abs(FMath::RadiansToDegrees(T.Leeway))), 22.f, Y, Dim);
	Y += 26.f;
	// The boat and what she is carrying.
	const FBoatConfig& Cfg = Boat.GetBoatModel().GetConfig();
	const FBoatControls& C = Boat.GetControls();
	FString Rig = FString(Cfg.Name);
	if (Boat.GetBoatModel().GetState().Reef > 0) Rig += FString::Printf(TEXT(" | reef %d"), Boat.GetBoatModel().GetState().Reef);
	if (T.NumSpinStrips > 0) Rig += Cfg.bAsymmetricSpinnaker ? TEXT(" | gennaker") : TEXT(" | spinnaker");
	if (Cfg.HasBoard() && C.Board < 0.5) Rig += TEXT(" | board up");
	if (!Cfg.Engines.empty() && FMath::Abs(C.Throttle) > 0.02) Rig += FString::Printf(TEXT(" | engine %.0f%% %s"), FMath::Abs(C.Throttle) * 100.0, C.Throttle > 0.0 ? TEXT("ahead") : TEXT("astern"));
	Text(Rig, 22.f, Y, Good, 0.85f);
}

void ASailingHUD::DrawControls(const ASailboatPawn& Boat)
{
	using namespace SailingHUDLocal;
	const FBoatControls& C = Boat.GetControls();
	const FBoatTelemetry& T = Boat.GetBoatModel().GetTelemetry();
	const USailingSettings* Settings = USailingSettings::Get();
	const bool bSimple = Settings->UseSimpleControls();
	const float Height = bSimple ? 190.f : 290.f;
	const float X = 10.f, Top = Canvas->ClipY / UIScale - Height - 10.f;
	DrawRect(Panel, X * UIScale, Top * UIScale, 340.f * UIScale, Height * UIScale);

	float Y = Top + 10.f;
	const bool bAssist = Boat.IsTrimAssistActive();
	Text(FString::Printf(TEXT("%s | %s | %s%s"), Settings->bLearningMode ? TEXT("Learning") : TEXT("Game"),
		Settings->Difficulty == ESailingDifficulty::Easy ? TEXT("Easy") : TEXT("Realistic"), bSimple ? TEXT("Simple") : TEXT("Full"),
		bAssist ? TEXT(" | crew trimming") : TEXT("")), X + 12.f, Y, Good, 0.9f);
	Y += 26.f;
	Bar(TEXT("Tiller"), -C.Tiller, -1.f, 1.f, X + 12.f, Y, 190.f, FLinearColor(0.9f, 0.7f, 0.3f)); Y += 20.f;
	// Weather helm: how hard the tiller pulls (N), positive = boat wants to round up.
	Bar(FString::Printf(TEXT("Helm %3.0f N"), T.HelmForce), T.HelmForce, -60.f, 60.f, X + 12.f, Y, 190.f, T.HelmForce > 40.0 ? Warn : FLinearColor(0.6f, 0.8f, 1.f)); Y += 24.f;
	Bar(TEXT("Mainsheet"), 1.f - C.MainSheet, 0.f, 1.f, X + 12.f, Y, 190.f, FLinearColor(0.4f, 0.8f, 1.f)); Y += 20.f;
	const FBoatConfig& Cfg = Boat.GetBoatModel().GetConfig();
	if (C.bSpinnaker && Cfg.HasSpinnaker()) { Bar(TEXT("Spin sheet"), 1.f - C.SpinSheet, 0.f, 1.f, X + 12.f, Y, 190.f, FLinearColor(1.f, 0.45f, 0.4f)); Y += 20.f; }
	else if (Cfg.HasJib()) { Bar(TEXT("Jib sheet"), 1.f - C.JibSheet, 0.f, 1.f, X + 12.f, Y, 190.f, FLinearColor(0.4f, 0.8f, 1.f)); Y += 20.f; }
	else { Text(TEXT("(una rig: one sail)"), X + 12.f, Y - 2.f, Dim, 0.8f); Y += 20.f; }
	Bar(TEXT("Crew"), C.Hike, -1.f, 1.f, X + 12.f, Y, 190.f, FLinearColor(1.f, 0.8f, 0.2f)); Y += 20.f;
	if (!Cfg.Engines.empty() && FMath::Abs(C.Throttle) > 0.0)
	{
		Bar(TEXT("Throttle"), C.Throttle, -1.f, 1.f, X + 12.f, Y - 2.f, 190.f, FLinearColor(0.8f, 0.8f, 0.8f));
	}
	if (!bSimple)
	{
		Bar(TEXT("Traveler"), C.Traveler, -1.f, 1.f, X + 12.f, Y, 190.f, FLinearColor(0.7f, 0.7f, 1.f)); Y += 20.f;
		Bar(TEXT("Vang"), C.Vang, 0.f, 1.f, X + 12.f, Y, 190.f, Dim); Y += 20.f;
		Bar(TEXT("Cunningham"), C.Cunningham, 0.f, 1.f, X + 12.f, Y, 190.f, Dim); Y += 20.f;
		Bar(TEXT("Outhaul"), C.Outhaul, 0.f, 1.f, X + 12.f, Y, 190.f, Dim); Y += 20.f;
		Bar(TEXT("Backstay"), C.Backstay, 0.f, 1.f, X + 12.f, Y, 190.f, Dim); Y += 22.f;
	}
	else
	{
		Text(TEXT("Crew handles traveler and sail shape"), X + 12.f, Y, Dim, 0.8f); Y += 22.f;
	}
	Text(FString::Printf(TEXT("Wing-on-wing %s (%s)   %s controls   Esc settings"), C.bWingOnWing ? TEXT("on") : TEXT("off"), *SailingBindings::Label(TEXT("WingOnWing"), false, false), *SailingBindings::Label(TEXT("ControlsCard"), false, false)), X + 12.f, Y, Dim, 0.8f);
}

void ASailingHUD::DrawWeather(const ASailboatPawn& Boat)
{
	using namespace SailingHUDLocal;
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM) return;
	const FWeatherState& W = GM->GetWeatherState();
	const FBoatTelemetry& T = Boat.GetBoatModel().GetTelemetry();
	const float X = Canvas->ClipX / UIScale - 300.f, Y = Canvas->ClipY / UIScale - 112.f;
	DrawRect(Panel, X * UIScale, Y * UIScale, 290.f * UIScale, 100.f * UIScale);
	const int32 Hour = int32(W.HourOfDay), Minute = int32(FMath::Fmod(W.HourOfDay, 1.0) * 60.0);
	Text(FString::Printf(TEXT("%hs  %02d:%02d"), WeatherPresetName(GM->GetWeather().GetPreset()), Hour, Minute), X + 10.f, Y + 8.f, FLinearColor::White, 0.9f);
	Text(FString::Printf(TEXT("Wind %.0f kn  waves %.2f m"), T.TrueWindSpeed / kKnot, GM->GetWaves().SignificantHeightAt(Boat.GetBoatModel().OriginPosition().X, Boat.GetBoatModel().OriginPosition().Y)), X + 10.f, Y + 32.f, Dim, 0.85f);
	Text(FString::Printf(TEXT("Visibility %.0f km%s"), W.VisibilityKm, W.Rain > 0.05 ? TEXT("  rain") : TEXT("")), X + 10.f, Y + 54.f, Dim, 0.85f);
	if (W.Storm != EStormPhase::None)
	{
		Text(FString(StormPhaseName(W.Storm)), X + 10.f, Y + 76.f, W.Storm == EStormPhase::GustFront || W.Storm == EStormPhase::Rain ? Bad : Warn, 0.9f);
	}
}

void ASailingHUD::DrawDrillAndStatus(const ASailboatPawn& Boat)
{
	using namespace SailingHUDLocal;
	const FBoatTelemetry& T = Boat.GetBoatModel().GetTelemetry();
	const float CX = Canvas->ClipX / UIScale * 0.5f;
	float Y = Canvas->ClipY / UIScale * 0.62f;
	if (T.bAground)
	{
		Text(TEXT("AGROUND"), CX - 70.f, Y, Bad, 1.6f, true);
		Text(TEXT("Ease the sheets, heel her (crew to leeward) and back off the way you came."), CX - 300.f, Y + 40.f, Bad, 0.85f);
		Y += 80.f;
	}
	else if (T.DepthUnderKeel < 1.0)
	{
		Text(FString::Printf(TEXT("Shoal water: %.1f m under the keel"), T.DepthUnderKeel), CX - 150.f, Y, Warn, 0.95f);
		Y += 30.f;
	}
	const FBoatConfig& Cfg = Boat.GetBoatModel().GetConfig();
	if (T.bCapsized)
	{
		Text(TEXT("CAPSIZED"), CX - 80.f, Y, Bad, 1.6f, true);
		const bool bPad = SailUI::UsingGamepad();
		Text(Cfg.RightingLever > 0.0 ? FString::Printf(TEXT("Let the sheets go, point the bow toward the wind and press %s to right her."), *SailingBindings::Label(TEXT("Righting"), false, bPad))
			: FString::Printf(TEXT("She will not come back up on her own. Hold %s to start again."), *SailingBindings::Label(TEXT("ResetBoat"), false, bPad)), CX - 330.f, Y + 40.f, Bad, 0.85f);
		Y += 80.f;
	}
	else if (T.bFlyingHull)
	{
		Text(TEXT("Flying a hull"), CX - 60.f, Y, Good, 0.95f);
		Y += 30.f;
	}
	else if (T.bPlaning)
	{
		Text(TEXT("Planing"), CX - 40.f, Y, Good, 0.95f);
		Y += 30.f;
	}
	if (T.bCollision && T.BoatSpeed > 0.25 * kKnot) // lying quietly against the fenders is not news
	{
		Text(TEXT("Contact!"), CX - 50.f, Y, Bad, 1.1f, true);
		Y += 34.f;
	}
	const FString Msg = Boat.GetStatusMessage();
	if (!Msg.IsEmpty())
	{
		Text(Msg, CX - 220.f, Y, FLinearColor::White, 0.95f);
	}

	const FDrillRunner& D = Boat.GetDrill();
	if (D.GetDrill() == ESailingDrill::None) return;
	const TArray<FString>& Steps = D.GetSteps();
	const float X = 360.f, Top = 300.f, W = 520.f, H = 70.f + Steps.Num() * 24.f;
	DrawRect(Panel, X * UIScale, Top * UIScale, W * UIScale, H * UIScale);
	Text(FString::Printf(TEXT("Drill: %s%s"), DrillName(D.GetDrill()), D.IsComplete() ? TEXT("  (complete)") : TEXT("")), X + 12.f, Top + 8.f, D.IsComplete() ? Good : FLinearColor::White, 1.f);
	for (int32 I = 0; I < Steps.Num(); ++I)
	{
		const bool bCurrent = !D.IsComplete() && I == D.GetStep();
		const bool bDone = D.IsComplete() || I < D.GetStep();
		Text(FString::Printf(TEXT("%s %d. %s"), bDone ? TEXT("+") : (bCurrent ? TEXT(">") : TEXT(" ")), I + 1, *Steps[I]), X + 12.f, Top + 36.f + I * 24.f, bCurrent ? Warn : (bDone ? Good : Dim), 0.82f);
	}
	Text(D.GetStatus(), X + 12.f, Top + H - 26.f, FLinearColor::White, 0.82f);
}

void ASailingHUD::DrawMenu(const ASailboatPawn& Boat)
{
	using namespace SailingHUDLocal;
	const TArray<TPair<FString, FString>> Rows = Boat.GetMenuRows();
	// Sections: what you sail and against whom, the water and weather, how the game helps, display and keys.
	const TMap<int32, const TCHAR*> Sections = { { 0, TEXT("SAILING") }, { 6, TEXT("WATER AND WEATHER") }, { 11, TEXT("HELP AND CONTROLS") }, { 15, TEXT("DISPLAY, SOUND AND KEYS") } };
	const float RowH = 29.f, SectionH = 24.f;
	// Bottom: the hint and two credit lines, then the same 20 px margin as the sides (the last credit line used to sit on
	// the panel's edge at 1280x720).
	const float Margin = 20.f, CreditH = 16.f;
	const float W = 760.f, H = 110.f + Rows.Num() * RowH + Sections.Num() * SectionH + Margin;
	const float X = Canvas->ClipX / UIScale * 0.5f - W * 0.5f, Y = FMath::Max(10.f, Canvas->ClipY / UIScale * 0.5f - H * 0.5f);
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.72f), X * UIScale, Y * UIScale, W * UIScale, H * UIScale);
	Text(TEXT("Settings"), X + 20.f, Y + 12.f, FLinearColor::White, 1.1f, true);
	float RY = Y + 50.f;
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		if (const TCHAR* const* Section = Sections.Find(I))
		{
			Text(*Section, X + 20.f, RY + 4.f, FLinearColor(0.55f, 0.75f, 1.f), 0.68f);
			RY += SectionH;
		}
		const bool bSel = I == Boat.GetMenuIndex();
		ON_SCOPE_EXIT { RY += RowH; };
		if (bSel) DrawRect(FLinearColor(0.3f, 0.5f, 0.8f, 0.5f), (X + 10.f) * UIScale, (RY - 4.f) * UIScale, (W - 20.f) * UIScale, (RowH - 1.f) * UIScale);
		Text(Rows[I].Key, X + 24.f, RY, bSel ? FLinearColor::White : Dim, 0.9f);
		Text(FString::Printf(TEXT("<  %s  >"), *Rows[I].Value), X + 290.f, RY, bSel ? Good : FLinearColor::White, 0.9f);
	}
	const float Bottom = Y + H - Margin;
	Text(TEXT("Up/Down choose, Left/Right change, Esc (Menu) closes"), X + Margin, Bottom - 2.f * CreditH - 26.f, Dim, 0.8f);
	// Required attribution for the map data (OpenStreetMap is ODbL; Overture's buildings carry Esri Community Maps, CC BY 4.0,
	// and Microsoft's Global ML Building Footprints, ODbL); the full wording is in CREDITS.md and on the Credits screen.
	Text(TEXT("Map data (c) OpenStreetMap contributors (ODbL); buildings via Overture Maps: Esri Community Maps contributors (CC BY 4.0), Microsoft (ODbL). Terrain: USGS 3DEP."), X + Margin, Bottom - 2.f * CreditH, Dim, 0.7f);
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	Text(GM && GM->GetLake().IsTidal() ? TEXT("Chart, tides and currents: NOAA (ENC, CO-OPS). Not for navigation.")
		: (GM && GM->GetLake().IsCoast() ? TEXT("Chart: OpenStreetMap, EMODnet Bathymetry (CC BY 4.0), NGA lights; land: IGN RGE ALTI, Copernicus DEM. Not for navigation.")
		: TEXT("Lake depths and levels: Texas Water Development Board.")), X + Margin, Bottom - CreditH, Dim, 0.7f);
}

void ASailingHUD::DrawControlsCard(const ASailboatPawn& Boat)
{
	using namespace SailingHUDLocal;
	const bool bSimple = USailingSettings::Get()->UseSimpleControls();
	// Every key and button from the live bindings (Input.ini, the Controls screen), not a fixed layout.
	auto Kb = [](const TCHAR* Action, bool bNegative) { return SailingBindings::Label(Action, bNegative, false); };
	auto Pad = [](const TCHAR* Action, bool bNegative)
	{
		const TArray<FSailingKeyBinding>& Bindings = GetDefault<USailingInputSettings>()->GetBindings();
		FKey Key = SailingBindings::Find(Bindings, Action, bNegative, SailingBindings::EColumn::Gamepad);
		if (!Key.IsValid()) Key = SailingBindings::FindPadAxis(Bindings, Action, bNegative);
		return Key.IsValid() ? SailingBindings::PadLabel(Key) : FString();
	};
	// "minus / plus" for a two-way command, collapsing a stick that does both.
	auto Join = [](const FString& A, const FString& B) { return A.IsEmpty() || B.IsEmpty() ? A + B : A == B ? A : A + TEXT(" / ") + B; };
	struct FLine { FString Label, Key, Button; };
	auto Two = [&](const TCHAR* Label, const TCHAR* Action) { return FLine{ Label, Join(Kb(Action, true), Kb(Action, false)), Join(Pad(Action, true), Pad(Action, false)) }; };
	auto TwoUp = [&](const TCHAR* Label, const TCHAR* Action) { return FLine{ Label, Join(Kb(Action, false), Kb(Action, true)), Join(Pad(Action, false), Pad(Action, true)) }; };
	auto One = [&](const TCHAR* Label, const TCHAR* Action) { return FLine{ Label, Kb(Action, false), Pad(Action, false) }; };
	TArray<FLine> Lines = {
		Two(TEXT("Steer (tiller)"), TEXT("Tiller")),
		Two(TEXT("Mainsheet trim / ease"), TEXT("MainSheet")),
		Two(TEXT("Jib sheet trim / ease"), TEXT("JibSheet")),
		TwoUp(TEXT("Crew hike out / in"), TEXT("Hike")),
		One(TEXT("Wing-on-wing"), TEXT("WingOnWing")),
		One(TEXT("Back the jib (heave to, irons)"), TEXT("BackJib")),
		One(TEXT("Dock lines on / off (hold on the pad)"), TEXT("DockLines")),
		One(TEXT("Crew action (answer the captain)"), TEXT("CrewAction")),
		One(TEXT("Crew station: grind the jib winch (tap or hold)"), TEXT("Grind")),
		One(TEXT("Crew station: dump the traveller"), TEXT("TravellerDump")),
		One(TEXT("Crew station: move to the next"), TEXT("Station")),
		One(TEXT("Spinnaker up / down (the jib sheet trims it)"), TEXT("Spinnaker")),
		One(TEXT("Take a reef / shake out"), TEXT("Reef")),
		One(TEXT("Board or swing keel up / down"), TEXT("Board")),
		One(TEXT("Right a capsized boat"), TEXT("Righting")),
		FLine{ TEXT("Engine ahead / astern, neutral"), Join(Kb(TEXT("Throttle"), false), Kb(TEXT("Throttle"), true)) + TEXT(", ") + Kb(TEXT("EngineNeutral"), false), Join(Pad(TEXT("Throttle"), false), Pad(TEXT("Throttle"), true)) },
		Two(TEXT("Twin engines: pivot"), TEXT("ThrottleSplit")),
	};
	if (const ASailboatPawn* Pawn = PlayerOwner ? Cast<ASailboatPawn>(PlayerOwner->GetPawn()) : nullptr; Pawn && Pawn->HasWipers())
		Lines.Add(FLine{ TEXT("Wipers on/off and speed"), Join(Kb(TEXT("Wipers"), false), Kb(TEXT("WiperSpeed"), false)),
			Join(Pad(TEXT("Wipers"), false), Pad(TEXT("WiperSpeed"), false)) });
	if (!bSimple)
	{
		Lines.Add(Two(TEXT("Traveler windward / leeward"), TEXT("Traveler")));
		Lines.Add(FLine{ TEXT("Vang, cunningham, outhaul"), FString::Printf(TEXT("%s, %s, %s"), *Join(Kb(TEXT("Vang"), true), Kb(TEXT("Vang"), false)), *Join(Kb(TEXT("Cunningham"), true), Kb(TEXT("Cunningham"), false)), *Join(Kb(TEXT("Outhaul"), true), Kb(TEXT("Outhaul"), false))), FString() });
		Lines.Add(Two(TEXT("Backstay ease / on"), TEXT("Backstay")));
	}
	Lines.Append({
		FLine{ TEXT("Chart, bearing, GPS, clear the plot (coast)"), FString::Printf(TEXT("%s, %s, %s, %s"), *Kb(TEXT("Chart"), false), *Kb(TEXT("Bearing"), false), *Kb(TEXT("Gps"), false), *Kb(TEXT("ClearPlot"), false)), FString() },
		One(TEXT("Ship's log"), TEXT("Logbook")),
		One(TEXT("Watch your last run (ghost: Esc > Ghost)"), TEXT("Replay")),
		FLine{ TEXT("Photo mode (hold on the pad; B backs out), take a photo"), Kb(TEXT("Photo"), false) + TEXT(", ") + Kb(TEXT("PhotoShot"), false), Join(Pad(TEXT("Photo"), false), Pad(TEXT("PhotoShot"), false)) },
		FLine{ TEXT("Photo: fly, up / down, roll"), Kb(TEXT("PhotoForward"), false) + Kb(TEXT("PhotoRight"), true) + Kb(TEXT("PhotoForward"), true) + Kb(TEXT("PhotoRight"), false)
			+ TEXT(", ") + Join(Kb(TEXT("PhotoUpDown"), true), Kb(TEXT("PhotoUpDown"), false)) + TEXT(", ") + Join(Kb(TEXT("PhotoRoll"), true), Kb(TEXT("PhotoRoll"), false)),
			Pad(TEXT("PhotoForward"), false) + TEXT(", ") + Join(Pad(TEXT("PhotoUpDown"), true), Pad(TEXT("PhotoUpDown"), false)) + TEXT(", ") + Pad(TEXT("PhotoAlt"), false) + TEXT(" + right stick") },
		FLine{ TEXT("Photo: zoom, speed, fast, orbit, back to the boat"), FString::Printf(TEXT("Wheel, %s, %s, %s, %s"), *Join(Kb(TEXT("PhotoSpeed"), true), Kb(TEXT("PhotoSpeed"), false)), *Kb(TEXT("PhotoBoost"), false), *Kb(TEXT("PhotoOrbit"), false), *Kb(TEXT("PhotoToBoat"), false)),
			FString::Printf(TEXT("%s + left stick, %s + D-pad, %s, %s, %s"), *Pad(TEXT("PhotoAlt"), false), *Pad(TEXT("PhotoAlt"), false), *Pad(TEXT("PhotoBoost"), false), *Pad(TEXT("PhotoOrbit"), false), *Pad(TEXT("PhotoToBoat"), false)) },
		FLine{ TEXT("Photo panel: tab, row, change, reset the tab, open / close"), FString::Printf(TEXT("%s %s, %s %s, %s %s, %s, %s"), *Kb(TEXT("PhotoPagePrev"), false), *Kb(TEXT("PhotoPageNext"), false),
			*Kb(TEXT("PhotoRowUp"), false), *Kb(TEXT("PhotoRowDown"), false), *Kb(TEXT("PhotoValueDown"), false), *Kb(TEXT("PhotoValueUp"), false), *Kb(TEXT("PhotoResetTab"), false), *Kb(TEXT("PhotoHideUI"), false)),
			FString::Printf(TEXT("%s %s, %s %s, %s %s, %s (hold), %s"), *Pad(TEXT("PhotoPagePrev"), false), *Pad(TEXT("PhotoPageNext"), false), *Pad(TEXT("PhotoRowUp"), false), *Pad(TEXT("PhotoRowDown"), false),
				*Pad(TEXT("PhotoValueDown"), false), *Pad(TEXT("PhotoValueUp"), false), *Pad(TEXT("PhotoResetTab"), false), *Pad(TEXT("PhotoHideUI"), false)) },
		One(TEXT("Learning mode"), TEXT("ToggleLearning")),
		One(TEXT("Game menu (lesson, chart, logbook, controls)"), TEXT("GameMenu")),
		FLine{ TEXT("Pause menu (settings, restart, quit)"), TEXT("Esc"), Pad(TEXT("Menu"), false) },
		One(TEXT("Instruments"), TEXT("ToggleHud")),
		One(TEXT("Wrist compass (interface off)"), TEXT("Wrist")),
		One(TEXT("Tip: why (pauses outside a race)"), TEXT("CoachWhy")),
		One(TEXT("Last tip again"), TEXT("LastTip")),
		One(TEXT("Lesson: all the steps"), TEXT("LessonSteps")),
		One(TEXT("Reset boat (hold)"), TEXT("ResetBoat")),
		FLine{ TEXT("Camera"), TEXT("Mouse, wheel"), Pad(TEXT("Look"), false) },
		One(TEXT("Change view (chase, overview, helm)"), TEXT("ChangeView")),
		One(TEXT("Helm view"), TEXT("CockpitView")),
		One(TEXT("Close this card"), TEXT("ControlsCard")) });
	// Each cell wraps at its commas to its column (Mac stills of #920: the photo rows ran into the controller column), and
	// the card shrinks to fit the window with a margin (it filled a 1080p screen and would be cut in a smaller one).
	constexpr float LabelX = 24.f, KeyX = 380.f, PadX = 640.f, W = 900.f, RowH = 26.f, Head = 60.f, Foot = 14.f;
	UFont* Font = GEngine->GetMediumFont();
	auto Wrap = [&](const FString& Cell, float MaxW)
	{
		TArray<FString> Out;
		TArray<FString> Parts;
		Cell.ParseIntoArray(Parts, TEXT(", "), true);
		FString Cur;
		for (const FString& Part : Parts)
		{
			const FString Try = Cur.IsEmpty() ? Part : Cur + TEXT(", ") + Part;
			float TW = 0.f, TH = 0.f;
			GetTextSize(Try, TW, TH, Font, UIScale);
			if (!Cur.IsEmpty() && TW / UIScale > MaxW) { Out.Add(Cur + TEXT(",")); Cur = Part; }
			else Cur = Try;
		}
		if (!Cur.IsEmpty() || Out.Num() == 0) Out.Add(Cur);
		return Out;
	};
	struct FCells { TArray<FString> Label, Key, Button; int32 Rows = 1; };
	TArray<FCells> Cells;
	int32 TotalRows = 0;
	for (const FLine& L : Lines)
	{
		FCells C{ Wrap(L.Label, KeyX - LabelX - 16.f), Wrap(L.Key, PadX - KeyX - 16.f), Wrap(L.Button, W - PadX - 16.f) };
		C.Rows = FMath::Max3(C.Label.Num(), C.Key.Num(), C.Button.Num());
		TotalRows += C.Rows;
		Cells.Add(C);
	}
	const float H = Head + TotalRows * RowH + Foot;
	const float Base = UIScale;
	ON_SCOPE_EXIT { UIScale = Base; };
	UIScale = Base * FMath::Min(1.f, FMath::Min((Canvas->ClipY - 40.f) / (H * Base), (Canvas->ClipX - 40.f) / (W * Base)));
	const float X = Canvas->ClipX / UIScale * 0.5f - W * 0.5f, Y = Canvas->ClipY / UIScale * 0.5f - H * 0.5f;
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.7f), X * UIScale, Y * UIScale, W * UIScale, H * UIScale);
	Text(bSimple ? TEXT("Controls (Simple layout)") : TEXT("Controls (Full layout)"), X + 20.f, Y + 14.f, FLinearColor::White, 1.1f, true);
	float RY = Y + Head;
	for (const FCells& C : Cells)
	{
		for (int32 R = 0; R < C.Label.Num(); ++R) Text(C.Label[R], X + LabelX, RY + R * RowH, Dim);
		for (int32 R = 0; R < C.Key.Num(); ++R) Text(C.Key[R], X + KeyX, RY + R * RowH, FLinearColor::White);
		for (int32 R = 0; R < C.Button.Num(); ++R) Text(C.Button[R], X + PadX, RY + R * RowH, FLinearColor::White);
		RY += C.Rows * RowH;
	}
}

void ASailingHUD::DrawWindDiagram(const ASailboatPawn& Boat, const FVector2D& Center, float Radius)
{
	using namespace SailingHUDLocal;
	// Boat-up diagram: true wind (blue) and apparent wind (yellow) arrows point where the wind comes from.
	const FBoatTelemetry& T = Boat.GetBoatModel().GetTelemetry();
	const FVector2D C = Center * UIScale;
	const float R = Radius * UIScale;
	DrawRect(Panel, C.X - R - 20.f * UIScale, C.Y - R - 30.f * UIScale, 2.f * R + 40.f * UIScale, 2.f * R + 60.f * UIScale);
	for (int32 I = 0; I < 36; ++I)
	{
		const float A0 = I * 10.f * PI / 180.f, A1 = (I + 1) * 10.f * PI / 180.f;
		DrawLine(C.X + R * FMath::Sin(A0), C.Y - R * FMath::Cos(A0), C.X + R * FMath::Sin(A1), C.Y - R * FMath::Cos(A1), FLinearColor(1, 1, 1, 0.4f), 1.f);
	}
	// No-go zone either side of the true wind, at the sim's angle (wider on Easy: FEasyAssists::NoGoDeg).
	const float Twa = float(T.TrueWindAngle);
	const float NoGo = FMath::DegreesToRadians(float(Boat.GetEasyAssists().NoGoDeg()));
	for (const float Edge : { Twa - NoGo, Twa + NoGo })
	{
		DrawLine(C.X, C.Y, C.X + R * FMath::Sin(Edge), C.Y - R * FMath::Cos(Edge), FLinearColor(1.f, 0.3f, 0.3f, 0.5f), 1.f);
	}
	// Boat silhouette pointing up.
	DrawLine(C.X, C.Y - 28.f * UIScale, C.X - 9.f * UIScale, C.Y + 22.f * UIScale, FLinearColor::White, 2.f);
	DrawLine(C.X, C.Y - 28.f * UIScale, C.X + 9.f * UIScale, C.Y + 22.f * UIScale, FLinearColor::White, 2.f);
	DrawLine(C.X - 9.f * UIScale, C.Y + 22.f * UIScale, C.X + 9.f * UIScale, C.Y + 22.f * UIScale, FLinearColor::White, 2.f);

	auto Arrow = [&](float Angle, float Len, const FLinearColor& Color)
	{
		const FVector2D Tip(C.X + R * FMath::Sin(Angle), C.Y - R * FMath::Cos(Angle));
		const FVector2D Tail(C.X + (R - Len) * FMath::Sin(Angle), C.Y - (R - Len) * FMath::Cos(Angle));
		DrawLine(Tip.X, Tip.Y, Tail.X, Tail.Y, Color, 3.f);
		// Arrowhead at the inner end: wind flows toward the boat.
		const FVector2D Dir = (Tail - Tip).GetSafeNormal();
		const FVector2D Side(-Dir.Y, Dir.X);
		DrawLine(Tail.X, Tail.Y, Tail.X - Dir.X * 10.f * UIScale + Side.X * 6.f * UIScale, Tail.Y - Dir.Y * 10.f * UIScale + Side.Y * 6.f * UIScale, Color, 3.f);
		DrawLine(Tail.X, Tail.Y, Tail.X - Dir.X * 10.f * UIScale - Side.X * 6.f * UIScale, Tail.Y - Dir.Y * 10.f * UIScale - Side.Y * 6.f * UIScale, Color, 3.f);
	};
	Arrow(Twa, 0.55f * R, FLinearColor(0.4f, 0.7f, 1.f));
	Arrow(float(T.ApparentWindAngle), 0.4f * R, FLinearColor(1.f, 0.85f, 0.2f));
	Text(TEXT("true"), Center.X - Radius, Center.Y + Radius + 6.f, FLinearColor(0.4f, 0.7f, 1.f), 0.8f);
	Text(TEXT("apparent"), Center.X - Radius + 50.f, Center.Y + Radius + 6.f, FLinearColor(1.f, 0.85f, 0.2f), 0.8f);
}

FString SailingPointOfSail(double TwaDeg, bool bInIrons) { return SailingHUDLocal::PointOfSail(TwaDeg, bInIrons); }

/** Graphics G4: the coach's trim and safety tips, shared by the canvas HUD and the Slate HUD (severity 0 note, 1 good, 2 caution, 3 fault). */
void SailingCollectTips(const ASailboatPawn& Boat, const UWorld* World, TArray<TPair<FString, int32>>& Tips)
{
	using namespace SailingHUDLocal;
	const FBoatModel& Model = Boat.GetBoatModel();
	SailingCollectBoatTips(Model.GetTelemetry(), Model.GetState().WindwardSide, Boat.GetControls(), Boat.GetEasyAssists(),
		Boat.IsEasyRecovering(), Boat.IsTiedUp(), Tips, Boat.GetSecondsSinceStart() < SailingNoGoTipHoldSeconds);
	if (const ASailingGameMode* GM = World ? World->GetAuthGameMode<ASailingGameMode>() : nullptr)
		SailingCollectWeatherTips(GM->GetWeatherState(), Tips);
}

void SailingCollectWeatherTips(const FWeatherState& W, TArray<TPair<FString, int32>>& Tips)
{
	if (W.bSquall)
	{
		// A squall line in a gale (the mistral's): no thunderstorm, no lightning.
		if (W.Storm == EStormPhase::Building)
			Tips.Add({ TEXT("Squall coming: watch upwind and be ready to depower."), 3 });
		else if (W.Storm == EStormPhase::GustFront)
			Tips.Add({ TEXT("Squall: ease the sheets, traveller down, bow off the wind."), 3 });
	}
	else if (W.Storm == EStormPhase::Building)
		Tips.Add({ TEXT("Thunderstorm building: reef or head in now."), 3 });
	else if (W.Storm == EStormPhase::GustFront || W.Storm == EStormPhase::Rain)
		Tips.Add({ TEXT("Storm: ease the sheets, hike, keep the bow off the wind."), 3 });
}

void SailingCollectBoatTips(const FBoatTelemetry& T, double WindwardSide, const FBoatControls& C, const FEasyAssists& Easy,
	bool bEasyRecovering, bool bTiedUp, TArray<TPair<FString, int32>>& Tips, bool bHoldNoGo)
{
	using namespace SailingHUDLocal;
	const double TwaDeg = FMath::RadiansToDegrees(T.TrueWindAngle);
	const double HeelLeeward = FMath::RadiansToDegrees(T.Heel) * WindwardSide;

	// feedback #488: at the dock the sails can't draw and she can't be in irons; the drill panel says what to do.
	if (bTiedUp)
	{
		Tips.Add({ TEXT("Tied up"), 0 });
		return;
	}
	const FString Pos = PointOfSail(TwaDeg, T.bInIrons);
	Tips.Add({ FString::Printf(TEXT("%s  (%s tack)"), *Pos, TwaDeg >= 0.0 ? TEXT("starboard") : TEXT("port")), 0 });

	// The no-go cue is the sim's (EasyAssists.h): Easy draws it wider and warns before the bow gets there.
	const ENoGoCue Cue = NoGoCueFor(T, Easy);
	if (bEasyRecovering)
	{
		Tips.Add({ TEXT("In irons: the crew backed the jib for you. Next time, back it yourself."), 2 });
	}
	else if (T.bInIrons)
	{
		Tips.Add({ TEXT("Stuck head to wind: push the tiller toward the boom and back the jib (B)."), 2 });
	}
	else if (bHoldNoGo)
	{
		// #598: just put at her start, nobody has had the helm yet.
	}
	else if (Cue == ENoGoCue::Inside)
	{
		Tips.Add({ TEXT("Too close to the wind: bear away to about 45 degrees."), 2 });
	}
	else if (Cue == ENoGoCue::Near)
	{
		Tips.Add({ TEXT("Close to the no-go zone: bear away a little before she slows."), 2 });
	}

	auto Count = [](const FSailStripState* Strips, int32 N, ESailFlow Flow) { int32 K = 0; for (int32 I = 0; I < N; ++I) K += Strips[I].Flow == Flow; return K; };
	const int32 JibLuff = Count(T.JibStrips, T.NumJibStrips, ESailFlow::Luffing) + Count(T.JibStrips, T.NumJibStrips, ESailFlow::Backed);
	const int32 JibStall = Count(T.JibStrips, T.NumJibStrips, ESailFlow::Stalled);
	const int32 MainLuff = Count(T.MainStrips, T.NumMainStrips, ESailFlow::Luffing) + Count(T.MainStrips, T.NumMainStrips, ESailFlow::Backed);
	const int32 MainStall = Count(T.MainStrips, T.NumMainStrips, ESailFlow::Stalled);
	const bool bUpwind = FMath::Abs(TwaDeg) < 60.0;

	// A square-rigged ship (the frigate) is trimmed by bracing her yards: no jib or main telltale tips on her (#857).
	if (!T.bInIrons && FMath::Abs(TwaDeg) >= 35.0 && T.NumSquareSails <= 0)
	{
		if (T.NumJibStrips <= 0)
		{
			// A cat rig (Sunfish, ILCA): no jib to talk about (#712's Mac stills had "Jib telltales streaming" on a Sunfish).
		}
		else if (JibLuff >= 2)
			Tips.Add({ bUpwind ? TEXT("Jib is luffing (windward telltales lifting): trim the jib in (E), or bear away a little.") : TEXT("Jib is luffing: trim the jib in (E) until the luff stops bubbling."), 2 });
		else if (JibStall >= 2)
			Tips.Add({ TEXT("Jib is stalled (leeward telltales drooping): ease the jib (Q), or head up a little."), 2 });
		else
			Tips.Add({ TEXT("Jib telltales streaming: well trimmed."), 1 });

		// A cat rig's one sail is "the sail" (the trim panel says the same), not the main.
		const bool bCatRig = T.NumJibStrips <= 0;
		if (MainLuff >= 2)
			Tips.Add({ bCatRig ? TEXT("Sail is luffing: trim the sheet in (W).") : TEXT("Main is luffing: trim the mainsheet in (W)."), 2 });
		else if (MainStall >= 2)
			Tips.Add({ bCatRig ? TEXT("Sail is stalled (leech telltales curling behind the sail): ease the sheet (S).")
				: TEXT("Main is stalled (leech telltales curling behind the sail): ease the mainsheet (S)."), 2 });
		else
			Tips.Add({ bCatRig ? TEXT("Leech telltales streaming: well trimmed.") : TEXT("Main leech telltales streaming: well trimmed."), 1 });
	}

	// The heel, helm and downwind tips are a small boat's (hike, ease the main, wing-on-wing): none on a square rig (#857).
	if (T.NumSquareSails > 0) return;
	if (HeelLeeward > 22.0)
		Tips.Add({ USailingSettings::Get()->UseSimpleControls() ? TEXT("Heeling too much: hike out (F) and ease the main (S) in the puffs.")
			: TEXT("Heeling too much: hike out (F), ease the main or drop the traveler (C)."), 3 });
	else if (HeelLeeward > 12.0 && C.Hike < 0.8)
		Tips.Add({ TEXT("Building breeze: get the crew hiking (F)."), 0 });
	if (T.HelmForce > 40.0)
		Tips.Add({ TEXT("Heavy weather helm: ease the main to balance her."), 2 });
	if (FMath::Abs(TwaDeg) > 160.0 && !C.bWingOnWing)
		Tips.Add({ TEXT("Dead downwind: try wing-on-wing (G)."), 0 });
	if (FMath::Abs(TwaDeg) > 170.0)
		Tips.Add({ TEXT("Sailing by the lee: steer a few degrees toward the wind."), 2 });

}

FString SailingTipWhy(const FString& Tip)
{
	// The why behind each line above, by its headline (the text before the colon): the Why key opens it on the card.
	static const TCHAR* const Whys[][2] = {
		{ TEXT("Squall coming"), TEXT("A squall is a line of heavier rain with a harder gust behind it. You can see it coming as dark water upwind. Ease the sheets and drop the traveller before it reaches you, not after.") },
		{ TEXT("Squall"), TEXT("Depower until it passes: ease the sheets, drop the traveller and keep the bow off the wind so the boat stays on her feet. It usually blows through in a few minutes.") },
		{ TEXT("Thunderstorm building"), TEXT("Watch for the dark line of the gust front on the water. Storms build fast in the afternoon and arrive before the rain: reef or head for the dock while it is still calm.") },
		{ TEXT("Storm"), TEXT("Depower: ease the sheets and hike to keep her flat, and keep the bow off the wind so she doesn't stall in irons. In lightning, stay low and clear of the mast, shrouds and other metal.") },
		{ TEXT("In irons"), TEXT("Stopped head to wind, the sails can't fill. Hold the jib out on the side the wind comes from (opposite where the bow should go), and as she drifts back push the tiller toward the side you want the bow to go.") },
		{ TEXT("Stuck head to wind"), TEXT("In irons the sails can't fill. Backing the jib pushes the bow off; with the tiller toward the boom she drifts backward first, the bow falls off, then you trim in and sail away.") },
		{ TEXT("Too close to the wind"), TEXT("No sail can draw inside the no-go zone, about 45 degrees either side of the wind. Steer away from the wind until the sails fill and the boat picks up speed.") },
		{ TEXT("Close to the no-go zone"), TEXT("The red band on the wind dial is the no-go zone. Close to its edge the sails start to soften and the boat slows; bear away a little and keep her moving.") },
		{ TEXT("Heeling too much"), TEXT("Too much heel slows the boat and makes her hard to steer. Put the crew's weight on the high side first, then depower: ease the main in the puffs, drop the traveller, pull on the backstay.") },
		{ TEXT("Building breeze"), TEXT("Crew weight on the high side keeps the boat flat, and a flat boat is faster and easier to steer.") },
		{ TEXT("Heavy weather helm"), TEXT("When the tiller pulls hard the boat wants to round up into the wind. Easing the main or flattening her takes the load off the rudder.") },
		{ TEXT("Dead downwind"), TEXT("With the wind right behind, the jib hides behind the main. Hold it out on the other side to catch the wind. Watch for an accidental gybe.") },
		{ TEXT("Sailing by the lee"), TEXT("The wind is coming over the same side as the boom, so an accidental gybe is close. A few degrees toward the wind puts it back behind the sail.") },
	};
	FString Head = Tip, Rest;
	Tip.Split(TEXT(":"), &Head, &Rest);
	for (const auto& W : Whys) if (Head == W[0]) return W[1];
	return FString();
}

bool SailingIsTrimTip(const FString& Tip)
{
	// The trim lines above, by their openings (keep in step with SailingCollectBoatTips).
	static const TCHAR* const Openings[] = { TEXT("Jib is luffing"), TEXT("Jib is stalled"), TEXT("Jib telltales streaming"),
		TEXT("Main is luffing"), TEXT("Main is stalled"), TEXT("Main leech telltales streaming"),
		TEXT("Sail is luffing"), TEXT("Sail is stalled"), TEXT("Leech telltales streaming") };
	for (const TCHAR* Opening : Openings) if (Tip.StartsWith(Opening, ESearchCase::CaseSensitive)) return true;
	return false;
}

void ASailingHUD::DrawTips(const ASailboatPawn& Boat)
{
	using namespace SailingHUDLocal;
	TArray<TPair<FString, int32>> Collected;
	SailingCollectTips(Boat, GetWorld(), Collected);
	TArray<TPair<FString, FLinearColor>> Tips;
	for (const TPair<FString, int32>& T : Collected) Tips.Add({ T.Key, T.Value == 1 ? Good : (T.Value == 2 ? Warn : (T.Value == 3 ? Bad : FLinearColor::White)) });
	const float X = Canvas->ClipX / UIScale * 0.5f - 330.f;
	float Y = 18.f;
	DrawRect(Panel, X * UIScale, 10.f * UIScale, 660.f * UIScale, (Tips.Num() * 24.f + 16.f) * UIScale);
	for (const TPair<FString, FLinearColor>& Tip : Tips)
	{
		Text(Tip.Key, X + 12.f, Y, Tip.Value, 0.85f);
		Y += 24.f;
	}
}

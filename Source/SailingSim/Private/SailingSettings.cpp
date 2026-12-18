#include "SailingSettings.h"
#include "SailingBindings.h"
#include "BenchRunner.h"
#include "BoatModel.h"
#include "CrashReports.h"
#include "SailSave.h"
#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "RHI.h"
#include "Misc/CommandLine.h"

USailingSettings::USailingSettings()
{
#if PLATFORM_WINDOWS && !WITH_EDITOR
	// The packaged PC game starts on Ultra, the desktop tier (Bean's RTX 4090); a choice saved in GameUserSettings.ini
	// still wins. The editor (and so the tests) keeps Medium, as on the Mac.
	Quality = ESailingQuality::Ultra;
#endif
	// The class defaults, before GameUserSettings.ini is loaded over them: what a measuring run sails with.
	if (HasAnyFlags(RF_ClassDefaultObject)) SnapshotClassDefaults();
}

namespace
{
	TArray<TPair<const FProperty*, FString>>& ClassDefaultValues()
	{
		static TArray<TPair<const FProperty*, FString>> Values;
		return Values;
	}
}

void USailingSettings::SnapshotClassDefaults()
{
	TArray<TPair<const FProperty*, FString>>& Values = ClassDefaultValues();
	Values.Reset();
	for (TFieldIterator<FProperty> It(GetClass()); It; ++It)
	{
		if (!It->HasAnyPropertyFlags(CPF_Config)) continue;
		FString Text;
		It->ExportText_InContainer(0, Text, this, this, nullptr, PPF_None);
		Values.Emplace(*It, Text);
	}
}

void USailingSettings::Save()
{
	if (IgnoresSavedChoices()) return;
	SaveConfig();   // the ini stays current too (version 0 of the save: docs/save/README.md)
	SailSaveStore::Commit();
}

bool USailingSettings::IgnoresSavedChoices()
{
	// Read again when a bench list swaps the command line (BenchRunner.h).
	static uint32 Gen = MAX_uint32;
	static bool bArgs = false;
	if (Gen != SailingArgs::Generation())
	{
		Gen = SailingArgs::Generation();
		const TCHAR* Cmd = SailingArgs::Dev();
		bArgs = FCString::Strifind(Cmd, TEXT("SailingBench=")) || FCString::Strifind(Cmd, TEXT("SailingCapture="))
			|| FCString::Strifind(Cmd, TEXT("SailingShot=")) || FCString::Strifind(Cmd, TEXT("SailingDrill="))
			|| FParse::Param(Cmd, TEXT("SailingDemo"));
	}
	return bArgs || GIsAutomationTesting;
}

int32 USailingSettings::EasyArg()
{
	static uint32 Gen = MAX_uint32;
	static int32 Arg = -1;
	if (Gen != SailingArgs::Generation())
	{
		Gen = SailingArgs::Generation();
		Arg = -1;
		int32 V = 0;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingEasy="), V)) Arg = V != 0 ? 1 : 0;
	}
	return Arg;
}

int32 USailingSettings::ShowCrewArg()
{
	static uint32 Gen = MAX_uint32;
	static int32 Arg = -1;
	if (Gen != SailingArgs::Generation())
	{
		Gen = SailingArgs::Generation();
		Arg = -1;
		int32 V = 0;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingShowCrew="), V)) Arg = V != 0 ? 1 : 0;
	}
	return Arg;
}

int32 USailingSettings::BlurRowArg()
{
	static uint32 Gen = MAX_uint32;
	static int32 Arg = -2;
	if (Gen != SailingArgs::Generation())
	{
		Gen = SailingArgs::Generation();
		Arg = -2;
		int32 V = 0;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingBlurRow="), V)) Arg = FMath::Clamp(V, -1, 1);
	}
	return Arg;
}

int32 USailingSettings::BlurRow() const
{
	return BlurRowFor(MotionBlur, BlurRowArg(), IsMeasuring());   // benches keep the tier's camera look, as before
}

bool USailingSettings::IsShowCrew() const
{
	const int32 Arg = ShowCrewArg();
	return Arg >= 0 ? Arg != 0 : bShowCrew;
}

int32 USailingSettings::ReduceFlashesArg()
{
	static uint32 Gen = MAX_uint32;
	static int32 Arg = -1;
	if (Gen != SailingArgs::Generation())
	{
		Gen = SailingArgs::Generation();
		Arg = -1;
		int32 V = 0;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingReduceFlashes="), V)) Arg = V != 0 ? 1 : 0;
	}
	return Arg;
}

bool USailingSettings::IsReduceFlashes() const
{
	// Benches and stills keep the full flash unless the command line asks (the player's choice is theirs alone).
	const int32 Arg = ReduceFlashesArg();
	return Arg >= 0 ? Arg != 0 : (bReduceFlashes && !IsMeasuring());
}

bool USailingSettings::IsEasy() const
{
	const int32 Arg = EasyArg();
	if (Arg >= 0) return Arg != 0;
	if (IsMeasuring() || GIsAutomationTesting || FCString::Strifind(SailingArgs::Dev(), TEXT("SailingCapture="))) return false;
	return Difficulty == ESailingDifficulty::Easy;
}

bool USailingSettings::SliceOnly()
{
	static uint32 Gen = MAX_uint32;
	static bool bSlice = false;
	if (Gen != SailingArgs::Generation())
	{
		Gen = SailingArgs::Generation();
		int32 V = 0;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingSlice="), V)) bSlice = V != 0;
		else
		{
			bSlice = false;
			if (GConfig) GConfig->GetBool(TEXT("SailingSim.Slice"), TEXT("bSliceBuild"), bSlice, GEngineIni);
		}
	}
	return bSlice;
}

int32 USailingSettings::FreeSailArg()
{
	static uint32 Gen = MAX_uint32;
	static int32 Arg = -1;
	if (Gen != SailingArgs::Generation())
	{
		Gen = SailingArgs::Generation();
		Arg = -1;
		int32 V = 0;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingFreeSail="), V)) Arg = V != 0 ? 1 : 0;
	}
	return Arg;
}

bool USailingSettings::IsFreeSail() const
{
	const int32 Arg = FreeSailArg();
	return Arg >= 0 ? Arg != 0 : RunFreeSail >= 0 ? RunFreeSail != 0 : bFreeSail;
}

bool USailingSettings::IsFreeSailChoice() const
{
	const int32 Arg = FreeSailArg();
	return Arg >= 0 ? Arg != 0 : bFreeSail;
}

void USailingSettings::UseRunDefaults()
{
	static bool bDone = false;
	if (bDone || !IgnoresSavedChoices()) return;
	bDone = true;
	RestoreClassDefaults();
	// -SailingEasy picks the difficulty for the run too (the HUD and the menus say what the physics does).
	if (EasyArg() >= 0) Get()->Difficulty = EasyArg() ? ESailingDifficulty::Easy : ESailingDifficulty::Realistic;
	if (FreeSailArg() >= 0) Get()->bFreeSail = FreeSailArg() != 0;
}

void USailingSettings::RestoreClassDefaults()
{
	USailingSettings* S = Get();
	for (const TPair<const FProperty*, FString>& V : ClassDefaultValues()) V.Key->ImportText_InContainer(*V.Value, S, S, PPF_None);
}

int32 USailingSettings::MatchBoatName(const FString& Prefix)
{
	auto Bare = [](FString Name) { return Name.Replace(TEXT(" "), TEXT("")).Replace(TEXT("/"), TEXT("")); };
	const FString Want = Bare(Prefix);
	if (Want.IsEmpty()) return -1;
	if (Want.Equals(TEXT("Lagoon42"), ESearchCase::IgnoreCase) || Want.Equals(TEXT("Lagoon"), ESearchCase::IgnoreCase))
		return int32(Sailing::EBoatType::Lagoon42); // legacy capture commands
	if (Want.Equals(TEXT("HR69"), ESearchCase::IgnoreCase)) return int32(Sailing::EBoatType::HR69);
	for (int32 I = 0; I < int32(Sailing::EBoatType::Count); ++I)
	{
		if (Bare(UTF8_TO_TCHAR(Sailing::BoatTypeName(Sailing::EBoatType(I)))).StartsWith(Want, ESearchCase::IgnoreCase)) return I;
	}
	// The player-facing names ("ClubKeelboat") too, after every code name so old prefixes keep their boats.
	for (int32 I = 0; I < int32(Sailing::EBoatType::Count); ++I)
	{
		if (Bare(UTF8_TO_TCHAR(Sailing::BoatDisplayName(Sailing::EBoatType(I)))).StartsWith(Want, ESearchCase::IgnoreCase)) return I;
	}
	return -1;
}

bool USailingSettings::IsMeasuring()
{
	static uint32 Gen = MAX_uint32;
	static bool bMeasuring = false;
	if (Gen != SailingArgs::Generation())
	{
		Gen = SailingArgs::Generation();
		bMeasuring = FCString::Strifind(SailingArgs::Dev(), TEXT("SailingBench=")) != nullptr;
	}
	return bMeasuring;
}

void USailingSettings::ApplyDisplay() const
{
	// Benchmarks and captures measure the uncapped game in the foreground, whatever the player chose.
	if (IsMeasuring()) return;
	if (IConsoleVariable* Cap = IConsoleManager::Get().FindConsoleVariable(TEXT("t.MaxFPS"))) Cap->Set(float(FrameCap), ECVF_SetByGameSetting);
	if (IConsoleVariable* VSync = IConsoleManager::Get().FindConsoleVariable(TEXT("r.VSync"))) VSync->Set(bVSync ? 1 : 0, ECVF_SetByGameSetting);
	if (GEngine) GEngine->bPauseOnLossOfFocus = bPauseOnFocusLoss;
}

void USailingSettings::ApplyCrashReports() const
{
	SailCrashReports::SetConsent(bSendCrashReports);
}

bool USailingSettings::DLSSAvailable()
{
	// No link to the plugin: the Mac and a fresh clone build without it (docs/windows/README.md, "NVIDIA DLSS").
	return IConsoleManager::Get().FindConsoleVariable(TEXT("r.NGX.DLSS.Enable")) != nullptr && IsRHIDeviceNVIDIA();
}

void USailingSettings::ResetGraphicsRows()
{
	AntiAliasing = ShadowQuality = LightingQuality = ReflectionQuality = CloudQuality = WaterQuality = FoliageQuality = ViewDistanceQuality = MotionBlur = -1;
}

void USailingInputSettings::PostInitProperties()
{
	Super::PostInitProperties();
	AddMissingActions();
}

void USailingInputSettings::PostReloadConfig(FProperty* PropertyThatWasLoaded)
{
	Super::PostReloadConfig(PropertyThatWasLoaded);
	AddMissingActions();
}

TArray<FSailingKeyBinding> USailingInputSettings::GetClassic() const
{
	return SailingBindings::ClassicKeys(Defaults);
}

void USailingInputSettings::AddMissingActions()
{
	if (Bindings.Num() == 0)
	{
		KeymapVersion = CurrentKeymapVersion;   // the defaults are in effect, and they are this keymap's
		return;
	}
	// The game menu (docs/game-menu/) took Tab from the pause menu (Esc stays fixed on it, and the controller's Menu button)
	// and the controller's View tap from the controls card (its key, /, stays). A saved list from before has those old
	// defaults taken off first, so the new command gets them below; a key someone chose themselves is left alone.
	if (!Bindings.ContainsByPredicate([](const FSailingKeyBinding& B) { return B.Action == TEXT("GameMenu"); }))
	{
		Bindings.RemoveAll([](const FSailingKeyBinding& B)
		{
			return (B.Action == TEXT("Menu") && B.Key == EKeys::Tab) || (B.Action == TEXT("ControlsCard") && B.Key == EKeys::Gamepad_Special_Left);
		});
	}
	// The keymap of Dec 8 2026 (docs/keymap-dec8/): a list saved before it has its old default keys moved once; a key the
	// player chose stays. The version is written with the list, so a key chosen after the move is never moved again.
	if (KeymapVersion < CurrentKeymapVersion)
	{
		SailingBindings::MoveToKeymap(Bindings);
		KeymapVersion = CurrentKeymapVersion;
	}
	TSet<FName> Known;
	for (const FSailingKeyBinding& B : Bindings) Known.Add(B.Action);
	// A new command gets its default keys, except one another command in its layer already holds in the saved list (the
	// player's, or an older default: photo mode's tilt kept the bumpers when the lens zoom came, docs/camera-views/); a
	// hold beside a tap may share a button (the dock lines and the view on the right stick's click).
	TArray<FSailingKeyBinding> Added;
	for (const FSailingKeyBinding& B : Defaults)
	{
		if (Known.Contains(B.Action)) continue;
		const bool bTaken = Bindings.ContainsByPredicate([&B](const FSailingKeyBinding& Have)
		{
			return Have.Key == B.Key && Have.Action != B.Action && SailingBindings::SameLayer(Have.Action, B.Action)
				&& !SailingBindings::IsHoldAction(Have.Action) && !SailingBindings::IsHoldAction(B.Action);
		});
		if (!bTaken) Added.Add(B);
	}
	Bindings.Append(Added);
	// Camera views slice 3: photo mode's pad layout moved (the bumpers from the lens to the panel's tabs, the D-pad's up
	// and down from the speed to the rows, X from the rows to the camera modifier). A saved list still holding those old
	// defaults has them taken off, and photo mode's new pad defaults go where nothing else in its layer holds the button.
	// Only a list that still had an old default changes, so a pad key someone took off later stays off.
	static const TPair<const TCHAR*, FKey> OldPhotoPad[] = {
		{ TEXT("PhotoZoom"), EKeys::Gamepad_RightShoulder }, { TEXT("PhotoZoom"), EKeys::Gamepad_LeftShoulder },
		{ TEXT("PhotoSpeed"), EKeys::Gamepad_DPad_Up }, { TEXT("PhotoSpeed"), EKeys::Gamepad_DPad_Down },
		{ TEXT("PhotoRowDown"), EKeys::Gamepad_FaceButton_Left } };
	const int32 Before = Bindings.Num();
	Bindings.RemoveAll([](const FSailingKeyBinding& B)
	{
		for (const TPair<const TCHAR*, FKey>& Old : OldPhotoPad) if (B.Action == FName(Old.Key) && B.Key == Old.Value) return true;
		return false;
	});
	if (Bindings.Num() != Before)
	{
		for (const FSailingKeyBinding& D : Defaults)
		{
			if (!SailingBindings::IsPhotoAction(D.Action) || !D.Key.IsGamepadKey()) continue;
			const bool bTaken = Bindings.ContainsByPredicate([&D](const FSailingKeyBinding& Have)
			{
				return Have.Key == D.Key && (Have.Action == D.Action || (SailingBindings::SameLayer(Have.Action, D.Action)
					&& SailingBindings::IsHoldAction(Have.Action) == SailingBindings::IsHoldAction(D.Action)));
			});
			if (!bTaken) Bindings.Add(D);
		}
	}
	// A pad stick or trigger can't be rebound from the Controls screen, so a saved list gets a known command's new
	// default axis (the throttle's left stick) unless the command has one or another command in its layer holds it.
	for (const FSailingKeyBinding& D : Defaults)
	{
		if (!SailingBindings::IsPadAxis(D.Key)) continue;
		const bool bTaken = Bindings.ContainsByPredicate([&D](const FSailingKeyBinding& B)
		{
			return (B.Action == D.Action && SailingBindings::IsPadAxis(B.Key))
				|| (B.Key == D.Key && B.Action != D.Action && SailingBindings::SameLayer(B.Action, D.Action));
		});
		if (!bTaken) Bindings.Add(D);
	}
}

USailingInputSettings::USailingInputSettings()
{
	auto Add = [this](const TCHAR* Action, const FKey& Key, float Scale = 1.f)
	{
		FSailingKeyBinding B;
		B.Action = Action;
		B.Key = Key;
		B.Scale = Scale;
		Defaults.Add(B);
	};

	// Tiller: positive turns the bow to starboard.
	Add(TEXT("Tiller"), EKeys::D);
	Add(TEXT("Tiller"), EKeys::A, -1.f);
	Add(TEXT("Tiller"), EKeys::Right);
	Add(TEXT("Tiller"), EKeys::Left, -1.f);
	Add(TEXT("Tiller"), EKeys::Gamepad_LeftX);

	// Sheets: positive eases, negative trims in.
	Add(TEXT("MainSheet"), EKeys::S);
	Add(TEXT("MainSheet"), EKeys::W, -1.f);
	Add(TEXT("MainSheet"), EKeys::Down);          // keymap Dec 8 (docs/keymap-dec8/): the arrows' hand trims too
	Add(TEXT("MainSheet"), EKeys::Up, -1.f);
	Add(TEXT("MainSheet"), EKeys::Gamepad_LeftTriggerAxis);
	Add(TEXT("MainSheet"), EKeys::Gamepad_RightTriggerAxis, -1.f);
	Add(TEXT("JibSheet"), EKeys::Q);
	Add(TEXT("JibSheet"), EKeys::E, -1.f);
	Add(TEXT("JibSheet"), EKeys::Gamepad_LeftShoulder);
	Add(TEXT("JibSheet"), EKeys::Gamepad_RightShoulder, -1.f);

	// Traveler: positive to leeward, negative to windward.
	Add(TEXT("Traveler"), EKeys::C);
	Add(TEXT("Traveler"), EKeys::Z, -1.f);
	Add(TEXT("Traveler"), EKeys::Gamepad_DPad_Right);
	Add(TEXT("Traveler"), EKeys::Gamepad_DPad_Left, -1.f);

	// Crew: positive hikes out, negative moves in (and to leeward).
	// Keymap Dec 8: Space hikes out, Ctrl comes in (both held); F is the use key (the dock lines), V the view.
	Add(TEXT("Hike"), EKeys::SpaceBar);
	Add(TEXT("Hike"), EKeys::LeftControl, -1.f);
	Add(TEXT("Hike"), EKeys::Gamepad_DPad_Up);
	Add(TEXT("Hike"), EKeys::Gamepad_DPad_Down, -1.f);

	// Sail shape: positive pulls on.
	Add(TEXT("Vang"), EKeys::Two);
	Add(TEXT("Vang"), EKeys::One, -1.f);
	Add(TEXT("Cunningham"), EKeys::Four);
	Add(TEXT("Cunningham"), EKeys::Three, -1.f);
	Add(TEXT("Outhaul"), EKeys::Six);
	Add(TEXT("Outhaul"), EKeys::Five, -1.f);
	Add(TEXT("Backstay"), EKeys::Eight);
	Add(TEXT("Backstay"), EKeys::Seven, -1.f);
	Add(TEXT("Backstay"), EKeys::Gamepad_FaceButton_Right);
	Add(TEXT("Backstay"), EKeys::Gamepad_FaceButton_Bottom, -1.f);

	// Camera.
	Add(TEXT("Look"), EKeys::Mouse2D);
	Add(TEXT("Look"), EKeys::Gamepad_Right2D, 3.f);
	Add(TEXT("Zoom"), EKeys::MouseWheelAxis);
	// Camera views (docs/camera-views/): V (keymap Dec 8), F5 (as in many games), the middle mouse button, or a tap of the right stick cycle
	// the views (Chase to Helm); a half-second hold of the stick works the dock lines (ASailboatPawn::BuildContext).
	Add(TEXT("ChangeView"), EKeys::V);
	Add(TEXT("ChangeView"), EKeys::F5);
	Add(TEXT("ChangeView"), EKeys::MiddleMouseButton);
	Add(TEXT("ChangeView"), EKeys::Gamepad_RightThumbstick);

	// Buttons.
	Add(TEXT("WingOnWing"), EKeys::G);
	Add(TEXT("WingOnWing"), EKeys::Gamepad_FaceButton_Left);
	Add(TEXT("ToggleLearning"), EKeys::L);
	Add(TEXT("ToggleLearning"), EKeys::Gamepad_FaceButton_Top);
	// (The difficulty has no key since the keymap of Dec 8: it changes the physics help, so it lives in Settings.)
	Add(TEXT("ToggleHud"), EKeys::H);
	Add(TEXT("Wrist"), EKeys::Period);          // UI overhaul: the wrist compass, for sailing with the interface off (keyboard only)
	// HUD coaching slice 2 (docs/hud-coaching/): the tip's why, the last tip again, the lesson's steps. No free pad button.
	Add(TEXT("CoachWhy"), EKeys::F1);             // keymap Dec 8: F1 is help in nearly every PC program
	Add(TEXT("LastTip"), EKeys::F2);
	Add(TEXT("LessonSteps"), EKeys::F3);
	Add(TEXT("ResetBoat"), EKeys::BackSpace);     // held a second (ASailboatPawn::BuildContext): a slip can't end a run
	Add(TEXT("DockLines"), EKeys::F);
	Add(TEXT("MarinaStay"), EKeys::Y);
	Add(TEXT("BackJib"), EKeys::B);
	Add(TEXT("BackJib"), EKeys::Gamepad_LeftThumbstick);
	Add(TEXT("DockLines"), EKeys::Gamepad_RightThumbstick);
	// The prologue's station layer (docs/prologue/README.md): at a crew station the crew hold the boat's other commands,
	// so these share keys and pad buttons with commands only the crew work there (SailingBindings::SameLayer).
	Add(TEXT("CrewAction"), EKeys::SpaceBar);   // Prologue step 1: answer the captain's call (clip on)
	Add(TEXT("CrewAction"), EKeys::Gamepad_FaceButton_Left);
	Add(TEXT("Grind"), EKeys::G);               // Prologue step 2: the jib winch, tap or hold
	Add(TEXT("Grind"), EKeys::Gamepad_FaceButton_Bottom);
	Add(TEXT("TravellerDump"), EKeys::X);       // the main trimmer drops the traveller car to leeward
	Add(TEXT("TravellerDump"), EKeys::Gamepad_FaceButton_Right);
	Add(TEXT("Station"), EKeys::F);             // move to the next station
	Add(TEXT("Station"), EKeys::Gamepad_FaceButton_Top);
	// Fleet: spinnaker, reefs, the board, the engine(s) and righting a capsized boat.
	Add(TEXT("Spinnaker"), EKeys::N);
	Add(TEXT("Reef"), EKeys::R);
	Add(TEXT("Board"), EKeys::K);                 // K for the keel (or the board)
	Add(TEXT("Righting"), EKeys::X);
	Add(TEXT("EngineNeutral"), EKeys::Zero);
	Add(TEXT("Throttle"), EKeys::Equals);
	Add(TEXT("Throttle"), EKeys::Hyphen, -1.f);
	Add(TEXT("Throttle"), EKeys::PageUp);
	Add(TEXT("Throttle"), EKeys::PageDown, -1.f);
	// The pad's throttle is the left stick pushed forward (ahead) or back (astern), past a 0.5 dead zone so steering
	// on the same stick doesn't touch it (ASailboatPawn::BuildContext); it does nothing without an engine. The board has
	// no free pad button and stays on the keyboard (docs/slice-audit: every boat-layer button is taken).
	Add(TEXT("Throttle"), EKeys::Gamepad_LeftY);
	Add(TEXT("ThrottleSplit"), EKeys::RightBracket);
	Add(TEXT("ThrottleSplit"), EKeys::LeftBracket, -1.f);
	// Navigation: chart, hand-bearing compass, GPS on the chart, clear the plot.
	Add(TEXT("Chart"), EKeys::M);                 // keymap Dec 8: M is the map in nearly every game
	Add(TEXT("Bearing"), EKeys::U);
	Add(TEXT("Gps"), EKeys::O);
	Add(TEXT("ClearPlot"), EKeys::I);
	Add(TEXT("Logbook"), EKeys::J);               // J for the journal
	// Debrief and pictures: watch the last run, photo mode and its shutter.
	Add(TEXT("Replay"), EKeys::Comma);
	Add(TEXT("Photo"), EKeys::P);                 // P is photo mode in racing games
	Add(TEXT("Photo"), EKeys::Gamepad_Special_Left);   // held half a second (a tap is the controls card)
	Add(TEXT("CockpitView"), EKeys::End);         // End: cockpit and outside in flight sims; \ still works
	Add(TEXT("Wipers"), EKeys::F6); // the Veyrholm 69's windscreen wipers (keys free in every layer; Codex had . and ;,
	Add(TEXT("WiperSpeed"), EKeys::F7); // the wrist compass's and CoachWhy's old key)
	Add(TEXT("CockpitView"), EKeys::Backslash);
	Add(TEXT("PhotoShot"), EKeys::Enter);
	Add(TEXT("PhotoShot"), EKeys::Gamepad_FaceButton_Bottom);
	// Photo mode's free camera (docs/photo-freefly/): its own layer and context, so it shares keys with the boat's.
	Add(TEXT("PhotoForward"), EKeys::W);
	Add(TEXT("PhotoForward"), EKeys::S, -1.f);
	Add(TEXT("PhotoForward"), EKeys::Gamepad_LeftY);
	Add(TEXT("PhotoRight"), EKeys::D);
	Add(TEXT("PhotoRight"), EKeys::A, -1.f);
	Add(TEXT("PhotoRight"), EKeys::Gamepad_LeftX);
	Add(TEXT("PhotoUpDown"), EKeys::E);
	Add(TEXT("PhotoUpDown"), EKeys::Q, -1.f);
	Add(TEXT("PhotoUpDown"), EKeys::Gamepad_RightTriggerAxis);
	Add(TEXT("PhotoUpDown"), EKeys::Gamepad_LeftTriggerAxis, -1.f);
	// Camera views slices 2 and 3 (docs/camera-views/): the wheel zooms the lens (the tilt is Z and C); on a pad, X held
	// turns the left stick into the zoom, the right stick into the tilt and the D-pad's up and down into the speed (Alt
	// on a keyboard shows the pointer to click the panel, and turns the wheel into the speed). The speed is also = and -,
	// or the D-pad's up and down with the panel closed. Y orbits, B is back (the panel, then out), a tap of View opens
	// or closes the panel, the right stick's click goes back to the boat's view (held, it resets the panel's tab).
	Add(TEXT("PhotoRoll"), EKeys::C);
	Add(TEXT("PhotoRoll"), EKeys::Z, -1.f);
	Add(TEXT("PhotoRollReset"), EKeys::X);
	Add(TEXT("PhotoZoom"), EKeys::MouseWheelAxis);
	Add(TEXT("PhotoAlt"), EKeys::LeftAlt);
	Add(TEXT("PhotoAlt"), EKeys::Gamepad_FaceButton_Left);
	Add(TEXT("PhotoBoost"), EKeys::LeftShift);
	Add(TEXT("PhotoBoost"), EKeys::Gamepad_LeftThumbstick);
	Add(TEXT("PhotoSlow"), EKeys::LeftControl);
	Add(TEXT("PhotoSpeed"), EKeys::Equals);
	Add(TEXT("PhotoSpeed"), EKeys::Hyphen, -1.f);
	Add(TEXT("PhotoToBoat"), EKeys::F);
	Add(TEXT("PhotoToBoat"), EKeys::Gamepad_RightThumbstick);
	Add(TEXT("PhotoOrbit"), EKeys::Tab);
	Add(TEXT("PhotoOrbit"), EKeys::Gamepad_FaceButton_Top);
	Add(TEXT("PhotoHideUI"), EKeys::H);
	Add(TEXT("PhotoHideUI"), EKeys::Gamepad_Special_Left);
	Add(TEXT("PhotoBack"), EKeys::BackSpace);
	Add(TEXT("PhotoBack"), EKeys::Gamepad_FaceButton_Right);
	// Its panel (docs/photo-mode/pc/, camera views slice 3): the tabs on the bumpers (Page Up/Down), the rows on the
	// D-pad's up and down (the arrows), the value on its sides; R resets the tab (the right stick's click, held).
	Add(TEXT("PhotoRowDown"), EKeys::Down);
	Add(TEXT("PhotoRowDown"), EKeys::Gamepad_DPad_Down);
	Add(TEXT("PhotoRowUp"), EKeys::Up);
	Add(TEXT("PhotoRowUp"), EKeys::Gamepad_DPad_Up);
	Add(TEXT("PhotoValueUp"), EKeys::Right);
	Add(TEXT("PhotoValueUp"), EKeys::Gamepad_DPad_Right);
	Add(TEXT("PhotoValueDown"), EKeys::Left);
	Add(TEXT("PhotoValueDown"), EKeys::Gamepad_DPad_Left);
	Add(TEXT("PhotoPageNext"), EKeys::PageDown);
	Add(TEXT("PhotoPageNext"), EKeys::Gamepad_RightShoulder);
	Add(TEXT("PhotoPagePrev"), EKeys::PageUp);
	Add(TEXT("PhotoPagePrev"), EKeys::Gamepad_LeftShoulder);
	Add(TEXT("PhotoResetTab"), EKeys::R);
	Add(TEXT("PhotoResetTab"), EKeys::Gamepad_RightThumbstick);   // held half a second (a tap is back to the boat)
	// Walking a ship (docs/ship-walk/): the On deck view's own layer and context (above the boat's while you walk), so it
	// shares keys with the boat's: WASD and the left stick walk, the mouse and right stick look as ever.
	Add(TEXT("WalkForward"), EKeys::W);
	Add(TEXT("WalkForward"), EKeys::S, -1.f);
	Add(TEXT("WalkForward"), EKeys::Gamepad_LeftY);
	Add(TEXT("WalkRight"), EKeys::D);
	Add(TEXT("WalkRight"), EKeys::A, -1.f);
	Add(TEXT("WalkRight"), EKeys::Gamepad_LeftX);
	Add(TEXT("WalkRun"), EKeys::LeftShift);
	Add(TEXT("WalkRun"), EKeys::Gamepad_LeftThumbstick);
	Add(TEXT("WalkCrouch"), EKeys::LeftControl);
	Add(TEXT("WalkCrouch"), EKeys::Gamepad_FaceButton_Right);
	Add(TEXT("WalkUse"), EKeys::E);
	Add(TEXT("WalkUse"), EKeys::Gamepad_FaceButton_Bottom);
	Add(TEXT("WalkToHelm"), EKeys::F);
	Add(TEXT("WalkToHelm"), EKeys::Gamepad_FaceButton_Top);
	// A ship's orders panel (docs/ship-orders/): its key on a ship in place of wing on wing's; its own keys while it is open.
	Add(TEXT("ShipOrders"), EKeys::G);
	Add(TEXT("ShipOrders"), EKeys::Gamepad_FaceButton_Left);
	Add(TEXT("OrdersUp"), EKeys::Up);
	Add(TEXT("OrdersUp"), EKeys::Gamepad_DPad_Up);
	Add(TEXT("OrdersDown"), EKeys::Down);
	Add(TEXT("OrdersDown"), EKeys::Gamepad_DPad_Down);
	Add(TEXT("OrdersLeft"), EKeys::Left);
	Add(TEXT("OrdersLeft"), EKeys::Gamepad_DPad_Left);
	Add(TEXT("OrdersRight"), EKeys::Right);
	Add(TEXT("OrdersRight"), EKeys::Gamepad_DPad_Right);
	Add(TEXT("OrdersSelect"), EKeys::Enter);
	Add(TEXT("OrdersSelect"), EKeys::Gamepad_FaceButton_Bottom);
	Add(TEXT("OrdersClose"), EKeys::BackSpace);
	Add(TEXT("OrdersClose"), EKeys::Gamepad_FaceButton_Right);
	Add(TEXT("ControlsCard"), EKeys::Slash);
	// The game menu (HUD coaching plan slice 3, docs/game-menu/): Tab and a tap of the controller's View (its half-second
	// hold is photo mode). The pause menu is the controller's Menu button, and Esc (fixed: MapFixedKeys).
	Add(TEXT("GameMenu"), EKeys::Tab);
	Add(TEXT("GameMenu"), EKeys::Gamepad_Special_Left);
	Add(TEXT("Menu"), EKeys::Gamepad_Special_Right);
	Add(TEXT("MenuUp"), EKeys::Up);
	Add(TEXT("MenuUp"), EKeys::Gamepad_DPad_Up);
	Add(TEXT("MenuDown"), EKeys::Down);
	Add(TEXT("MenuDown"), EKeys::Gamepad_DPad_Down);
	Add(TEXT("MenuLeft"), EKeys::Left);
	Add(TEXT("MenuLeft"), EKeys::Gamepad_DPad_Left);
	Add(TEXT("MenuRight"), EKeys::Right);
	Add(TEXT("MenuRight"), EKeys::Gamepad_DPad_Right);
}

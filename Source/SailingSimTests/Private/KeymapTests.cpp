#include "Misc/AutomationTest.h"
#include "SailingBindings.h"
#include "SailingSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

// The keymap of Dec 8 2026 (docs/keymap-dec8/, Bean approved all of it): new defaults, saved lists moved once with the
// player's own keys kept, the Classic keys preset, and the controller's righting button.
namespace
{
	constexpr EAutomationTestFlags KeymapFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	FString KeymapEntry(const FSailingKeyBinding& B)
	{
		return FString::Printf(TEXT("%s %s %s"), *B.Action.ToString(), *B.Key.ToString(), B.Scale < 0.f ? TEXT("-") : TEXT("+"));
	}

	TArray<FString> KeymapSorted(const TArray<FSailingKeyBinding>& L)
	{
		TArray<FString> Out;
		for (const FSailingKeyBinding& B : L) Out.Add(KeymapEntry(B));
		Out.Sort();
		return Out;
	}

	FKey KeymapKey(const TArray<FSailingKeyBinding>& L, const TCHAR* Action, bool bNegative = false)
	{
		return SailingBindings::Find(L, Action, bNegative, SailingBindings::EColumn::Keyboard);
	}

	void KeymapSet(TArray<FSailingKeyBinding>& L, const TCHAR* Action, const FKey& From, const FKey& To)
	{
		for (FSailingKeyBinding& B : L) if (B.Action == FName(Action) && B.Key == From) B.Key = To;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingKeymapDefaultsTest, "SailingSim.UI.Keymap.Defaults", KeymapFlags)
bool FSailingKeymapDefaultsTest::RunTest(const FString&)
{
	using namespace SailingBindings;
	const TArray<FSailingKeyBinding> D = GetDefault<USailingInputSettings>()->GetDefaults();
	TestEqual(TEXT("Hike out on Space"), KeymapKey(D, TEXT("Hike")), EKeys::SpaceBar);
	TestEqual(TEXT("Move in on Left Ctrl"), KeymapKey(D, TEXT("Hike"), true), EKeys::LeftControl);
	TestEqual(TEXT("Dock lines on F"), KeymapKey(D, TEXT("DockLines")), EKeys::F);
	TestEqual(TEXT("View on V first"), KeymapKey(D, TEXT("ChangeView")), EKeys::V);
	TestEqual(TEXT("Helm view on End first"), KeymapKey(D, TEXT("CockpitView")), EKeys::End);
	TestEqual(TEXT("Chart on M"), KeymapKey(D, TEXT("Chart")), EKeys::M);
	TestEqual(TEXT("Reef on R"), KeymapKey(D, TEXT("Reef")), EKeys::R);
	TestEqual(TEXT("Reset on Backspace"), KeymapKey(D, TEXT("ResetBoat")), EKeys::BackSpace);
	TestEqual(TEXT("Photo on P"), KeymapKey(D, TEXT("Photo")), EKeys::P);
	TestEqual(TEXT("Logbook on J"), KeymapKey(D, TEXT("Logbook")), EKeys::J);
	TestEqual(TEXT("Board on K"), KeymapKey(D, TEXT("Board")), EKeys::K);
	TestFalse(TEXT("Difficulty has no key"), KeymapKey(D, TEXT("ToggleDifficulty")).IsValid());
	TestTrue(TEXT("The arrows trim the main too"), D.ContainsByPredicate([](const FSailingKeyBinding& B) { return B.Action == TEXT("MainSheet") && B.Key == EKeys::Up && B.Scale < 0.f; })
		&& D.ContainsByPredicate([](const FSailingKeyBinding& B) { return B.Action == TEXT("MainSheet") && B.Key == EKeys::Down && B.Scale > 0.f; }));

	// No keyboard key twice in one layer (a hold beside a tap may share; menu navigation shares the arrows on purpose).
	bool bClean = true;
	for (int32 I = 0; I < D.Num(); ++I)
	{
		if (D[I].Key.IsGamepadKey() || !IsRowAction(D[I].Action)) continue;
		for (int32 J = I + 1; J < D.Num(); ++J)
		{
			if (D[J].Key != D[I].Key || !IsRowAction(D[J].Action) || !SameLayer(D[I].Action, D[J].Action)) continue;
			if (D[I].Action == D[J].Action && (D[I].Scale < 0.f) == (D[J].Scale < 0.f)) continue;
			bClean = false;
			AddInfo(FString::Printf(TEXT("%s on both %s and %s"), *D[I].Key.ToString(), *KeymapEntry(D[I]), *KeymapEntry(D[J])));
		}
	}
	TestTrue(TEXT("No key twice in a layer"), bClean);

	// Shift stays free in the boat's keys: Steam's overlay is Shift+Tab, and five Shifts start Sticky Keys.
	TestFalse(TEXT("Shift is free while sailing"), D.ContainsByPredicate([](const FSailingKeyBinding& B)
	{
		return (B.Key == EKeys::LeftShift || B.Key == EKeys::RightShift) && SailingBindings::SameLayer(B.Action, TEXT("Tiller"));
	}));

	// The controller rights the boat with A (the backstay's ease button) unless the player gives righting its own.
	TestEqual(TEXT("Righting on the pad is A"), RightingPadKey(D), EKeys::Gamepad_FaceButton_Bottom);
	TArray<FSailingKeyBinding> Own = D;
	FSailingKeyBinding R;
	R.Action = TEXT("Righting");
	R.Key = EKeys::Gamepad_FaceButton_Right;
	Own.Add(R);
	TestEqual(TEXT("Its own button wins"), RightingPadKey(Own), EKeys::Gamepad_FaceButton_Right);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingKeymapMigrationTest, "SailingSim.UI.Keymap.Migration", KeymapFlags)
bool FSailingKeymapMigrationTest::RunTest(const FString&)
{
	using namespace SailingBindings;
	const TArray<FSailingKeyBinding> D = GetDefault<USailingInputSettings>()->GetDefaults();
	const TArray<FSailingKeyBinding> Classic = ClassicKeys(D);
	TestEqual(TEXT("Classic: hike on F"), KeymapKey(Classic, TEXT("Hike")), EKeys::F);
	TestEqual(TEXT("Classic: chart on P"), KeymapKey(Classic, TEXT("Chart")), EKeys::P);
	TestEqual(TEXT("Classic: reset on R"), KeymapKey(Classic, TEXT("ResetBoat")), EKeys::R);
	TestEqual(TEXT("Classic: photo on 9"), KeymapKey(Classic, TEXT("Photo")), EKeys::Nine);
	TestEqual(TEXT("Classic: difficulty on K"), KeymapKey(Classic, TEXT("ToggleDifficulty")), EKeys::K);
	TestEqual(TEXT("Classic: view on F5"), KeymapKey(Classic, TEXT("ChangeView")), EKeys::F5);

	// A list saved before Dec 8 with nothing changed comes out as the new defaults.
	TArray<FSailingKeyBinding> L = Classic;
	TestTrue(TEXT("An old list moves"), MoveToKeymap(L));
	TestEqual(TEXT("... to exactly the new defaults"), KeymapSorted(L), KeymapSorted(D));
	TestFalse(TEXT("Moving again changes nothing"), MoveToKeymap(L));
	TArray<FSailingKeyBinding> Fresh = D;
	TestFalse(TEXT("The new defaults don't move"), MoveToKeymap(Fresh));

	// A key the player chose stays: the chart on F9 keeps F9, and the photo still takes P.
	L = Classic;
	KeymapSet(L, TEXT("Chart"), EKeys::P, EKeys::F9);
	MoveToKeymap(L);
	TestEqual(TEXT("Chosen chart key stays"), KeymapKey(L, TEXT("Chart")), EKeys::F9);
	TestEqual(TEXT("Photo still moves to P"), KeymapKey(L, TEXT("Photo")), EKeys::P);

	// A chosen key in a chain's way: the wrist compass on R (the reset took its period). The reef can't have R, so it
	// keeps M, the chart keeps P and the photo keeps 9; nothing is left without a key.
	L = Classic;
	KeymapSet(L, TEXT("ResetBoat"), EKeys::R, EKeys::Period);
	KeymapSet(L, TEXT("Wrist"), EKeys::Period, EKeys::R);
	MoveToKeymap(L);
	TestEqual(TEXT("Wrist keeps the chosen R"), KeymapKey(L, TEXT("Wrist")), EKeys::R);
	TestEqual(TEXT("Reset keeps the chosen period"), KeymapKey(L, TEXT("ResetBoat")), EKeys::Period);
	TestEqual(TEXT("Reef keeps M"), KeymapKey(L, TEXT("Reef")), EKeys::M);
	TestEqual(TEXT("Chart keeps P"), KeymapKey(L, TEXT("Chart")), EKeys::P);
	TestEqual(TEXT("Photo keeps 9"), KeymapKey(L, TEXT("Photo")), EKeys::Nine);
	TestEqual(TEXT("Hike still moves to Space"), KeymapKey(L, TEXT("Hike")), EKeys::SpaceBar);

	// A chosen difficulty key stays; only the old K comes off.
	L = Classic;
	KeymapSet(L, TEXT("ToggleDifficulty"), EKeys::K, EKeys::F8);
	MoveToKeymap(L);
	TestEqual(TEXT("Chosen difficulty key stays"), KeymapKey(L, TEXT("ToggleDifficulty")), EKeys::F8);

	// Through the settings object: an ini from before has KeymapVersion 0 and is moved once.
	USailingInputSettings* Settings = NewObject<USailingInputSettings>();
	Settings->Bindings = Classic;
	Settings->KeymapVersion = 0;
	Settings->AddMissingActions();
	TestEqual(TEXT("Settings: moved"), KeymapKey(Settings->Bindings, TEXT("Chart")), EKeys::M);
	TestEqual(TEXT("Settings: version written"), Settings->KeymapVersion, USailingInputSettings::CurrentKeymapVersion);
	// A key chosen after the move is never moved again.
	KeymapSet(Settings->Bindings, TEXT("Chart"), EKeys::M, EKeys::P);
	KeymapSet(Settings->Bindings, TEXT("Photo"), EKeys::P, EKeys::Nine);
	Settings->AddMissingActions();
	TestEqual(TEXT("Settings: a later choice stays"), KeymapKey(Settings->Bindings, TEXT("Chart")), EKeys::P);
	return true;
}

#endif

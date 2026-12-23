#include "Misc/AutomationTest.h"
#include "UI/SailFrontEnd.h"
#include "SailboatPawn.h"
#include "SailingBindings.h"
#include "SailingSettings.h"
#include "SailSession.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputTriggers.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Text/STextBlock.h"

#if WITH_DEV_AUTOMATION_TESTS

// The game menu (HUD coaching plan slice 3, docs/game-menu/): Tab's menu of tabs, apart from the pause menu (Esc).
namespace
{
	constexpr EAutomationTestFlags GameMenuFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** Every text block's text under a widget, upper-cased (some type styles draw their text in capitals). */
	void GameMenuTexts(const TSharedRef<SWidget>& W, TArray<FString>& Out)
	{
		if (W->GetType() == TEXT("STextBlock")) Out.Add(StaticCastSharedRef<STextBlock>(W)->GetText().ToString().ToUpper());
		FChildren* Children = W->GetChildren();
		for (int32 I = 0; Children && I < Children->Num(); ++I) GameMenuTexts(Children->GetChildAt(I), Out);
	}

	FKeyEvent GameMenuKey(const FKey& Key) { return FKeyEvent(Key, FModifierKeysState(), 0, false, 0, 0); }

	bool HasBinding(const TArray<FSailingKeyBinding>& L, const TCHAR* Action, const FKey& Key)
	{
		return L.ContainsByPredicate([Action, &Key](const FSailingKeyBinding& B) { return B.Action == FName(Action) && B.Key == Key; });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingChartButtonsTest, "SailingSim.UI.GameMenu.ChartButtons", GameMenuFlags)
bool FSailingChartButtonsTest::RunTest(const FString&)
{
	TArray<FSailingKeyBinding> Bindings;
	auto Key = [&Bindings](FName Name) { return SSailFrontEnd::ChartPadKey(Bindings, Name); };
	TestTrue(TEXT("X toggles GPS on the chart"), Key(TEXT("Gps")) == EKeys::Gamepad_FaceButton_Left);
	TestTrue(TEXT("A requests confirmation before clearing"), Key(TEXT("ClearPlot")) == EKeys::Gamepad_FaceButton_Bottom);
	FSailingKeyBinding& Custom = Bindings.AddDefaulted_GetRef();
	Custom.Action = TEXT("Gps");
	Custom.Key = EKeys::Gamepad_FaceButton_Bottom;
	TestTrue(TEXT("Custom GPS binding wins"), Key(TEXT("Gps")) == Custom.Key);
	TestFalse(TEXT("Clear cannot also take A"), Key(TEXT("ClearPlot")).IsValid());
	Custom.Action = TEXT("Logbook");
	TestFalse(TEXT("Tab shortcut retains A"), Key(TEXT("ClearPlot")).IsValid());
	return true;
}

// The tabs: Lesson, Chart, Logbook, Handbook, Controls in that order, round the ends both ways; the chart and logbook keys land on
// their tabs; it pauses the sail except in a race.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingGameMenuTabsTest, "SailingSim.UI.GameMenu.Tabs", GameMenuFlags)
bool FSailingGameMenuTabsTest::RunTest(const FString&)
{
	const TArray<SSailFrontEnd::FGameMenuTab>& Tabs = SSailFrontEnd::GameMenuTabs();
	const ESailScreen Order[] = { ESailScreen::Lesson, ESailScreen::Chart, ESailScreen::Logbook, ESailScreen::Handbook, ESailScreen::Controls };
	if (!TestTrue(TEXT("At least the five tabs of slices 3 and 4"), Tabs.Num() >= UE_ARRAY_COUNT(Order))) return false;
	for (int32 I = 0; I < UE_ARRAY_COUNT(Order); ++I)
	{
		TestTrue(FString::Printf(TEXT("Tab %d is %s"), I, Tabs[I].Label), Tabs[I].Screen == Order[I]);
		TestEqual(FString::Printf(TEXT("%s is found at %d"), Tabs[I].Label, I), SSailFrontEnd::GameMenuTabIndex(Tabs[I].Screen), I);
	}
	TSet<FString> Labels;
	for (const SSailFrontEnd::FGameMenuTab& T : Tabs) Labels.Add(T.Label);
	TestEqual(TEXT("Every tab has its own name"), Labels.Num(), Tabs.Num());
	TestEqual(TEXT("Pause is not a tab (Esc's menu)"), SSailFrontEnd::GameMenuTabIndex(ESailScreen::Pause), int32(INDEX_NONE));
	TestEqual(TEXT("Nor is Settings"), SSailFrontEnd::GameMenuTabIndex(ESailScreen::Settings), int32(INDEX_NONE));
	const int32 N = Tabs.Num();
	TestEqual(TEXT("E from the first goes to the second"), SSailFrontEnd::StepGameMenuTab(0, 1), 1);
	TestEqual(TEXT("Q from the first goes round to the last"), SSailFrontEnd::StepGameMenuTab(0, -1), N - 1);
	TestEqual(TEXT("E from the last goes round to the first"), SSailFrontEnd::StepGameMenuTab(N - 1, 1), 0);
	TestEqual(TEXT("A screen that is not a tab steps from the first"), SSailFrontEnd::StepGameMenuTab(INDEX_NONE, 1), 1);
	auto HotkeyTab = [&Tabs](const TCHAR* Action)
	{
		for (const SSailFrontEnd::FGameMenuTab& T : Tabs) if (FCString::Strcmp(T.Hotkey, Action) == 0) return T.Screen;
		return ESailScreen::Title;
	};
	TestTrue(TEXT("The chart key opens the Chart tab"), HotkeyTab(TEXT("Chart")) == ESailScreen::Chart);
	TestTrue(TEXT("The logbook key opens the Logbook tab"), HotkeyTab(TEXT("Logbook")) == ESailScreen::Logbook);
	TestTrue(TEXT("Free sailing pauses"), SSailFrontEnd::GameMenuPauses(ESailMode::Free));
	TestTrue(TEXT("A lesson pauses"), SSailFrontEnd::GameMenuPauses(ESailMode::Drill));
	TestTrue(TEXT("A passage pauses"), SSailFrontEnd::GameMenuPauses(ESailMode::Passage));
	TestFalse(TEXT("A race never stops for the menu"), SSailFrontEnd::GameMenuPauses(ESailMode::Race));
	return true;
}

// The keys: Tab and a tap of the controller's View open the game menu; Esc and the controller's Menu button keep the
// pause menu; the controls card keeps /. A saved key list from before the game menu has Tab and View moved over, and a
// key the player chose is left alone.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingGameMenuKeysTest, "SailingSim.UI.GameMenu.Keys", GameMenuFlags)
bool FSailingGameMenuKeysTest::RunTest(const FString&)
{
	using namespace SailingBindings;
	const TArray<FSailingKeyBinding>& Defaults = GetDefault<USailingInputSettings>()->GetDefaults();
	TestEqual(TEXT("Game menu: Tab"), Find(Defaults, TEXT("GameMenu"), false, EColumn::Keyboard), EKeys::Tab);
	TestEqual(TEXT("Game menu: the controller's View"), Find(Defaults, TEXT("GameMenu"), false, EColumn::Gamepad), EKeys::Gamepad_Special_Left);
	TestFalse(TEXT("The pause menu has no keyboard row key (Esc is fixed)"), Find(Defaults, TEXT("Menu"), false, EColumn::Keyboard).IsValid());
	TestEqual(TEXT("The pause menu: the controller's Menu button"), Find(Defaults, TEXT("Menu"), false, EColumn::Gamepad), EKeys::Gamepad_Special_Right);
	TestEqual(TEXT("The controls card keeps /"), Find(Defaults, TEXT("ControlsCard"), false, EColumn::Keyboard), EKeys::Slash);
	TestFalse(TEXT("... and has no button now"), Find(Defaults, TEXT("ControlsCard"), false, EColumn::Gamepad).IsValid());
	TestTrue(TEXT("The game menu is in every layer, like the pause menu"), SameLayer(TEXT("GameMenu"), TEXT("Grind")) && SameLayer(TEXT("GameMenu"), TEXT("Tiller")));

	// The mappings: Tab on the press, View's tap beside photo mode's hold, Esc still the pause menu's.
	UObject* Outer = NewObject<UInputMappingContext>(GetTransientPackage());
	TMap<FName, TObjectPtr<UInputAction>> Actions;
	ASailboatPawn::MakeActions(Outer, Defaults, Actions);
	const UInputMappingContext* Boat = ASailboatPawn::BuildContext(Outer, TEXT("IMC_GameMenuTest"), Defaults, Actions, false);
	const UInputAction* GameMenu = Actions.FindRef(TEXT("GameMenu"));
	const UInputAction* Menu = Actions.FindRef(TEXT("Menu"));
	TestTrue(TEXT("The game menu is a button (pressed, not held)"), GameMenu && GameMenu->ValueType == EInputActionValueType::Boolean);
	auto Has = [Boat](const UInputAction* Action, const FKey& Key, UClass* Trigger)
	{
		return Boat->GetMappings().ContainsByPredicate([&](const FEnhancedActionKeyMapping& M)
		{
			return M.Action == Action && M.Key == Key && M.Triggers.ContainsByPredicate([Trigger](const TObjectPtr<UInputTrigger>& T) { return T && T->IsA(Trigger); });
		});
	};
	TestTrue(TEXT("Tab opens it on the press"), Has(GameMenu, EKeys::Tab, UInputTriggerPressed::StaticClass()));
	TestTrue(TEXT("View's tap opens it"), Has(GameMenu, EKeys::Gamepad_Special_Left, UInputTriggerTap::StaticClass()));
	TestTrue(TEXT("Esc is still the pause menu's"), Has(Menu, EKeys::Escape, UInputTriggerPressed::StaticClass()));
	TestFalse(TEXT("Tab is not the pause menu's"), Boat->GetMappings().ContainsByPredicate([Menu](const FEnhancedActionKeyMapping& M) { return M.Action == Menu && M.Key == EKeys::Tab; }));

	// A list saved before the game menu: Tab on the pause menu, View on the controls card.
	USailingInputSettings* Settings = NewObject<USailingInputSettings>();
	TArray<FSailingKeyBinding> Old = Settings->GetDefaults().FilterByPredicate([](const FSailingKeyBinding& B) { return B.Action != TEXT("GameMenu"); });
	auto AddBinding = [](TArray<FSailingKeyBinding>& L, const TCHAR* Action, const FKey& Key) { FSailingKeyBinding B; B.Action = Action; B.Key = Key; L.Add(B); };
	AddBinding(Old, TEXT("Menu"), EKeys::Tab);
	AddBinding(Old, TEXT("ControlsCard"), EKeys::Gamepad_Special_Left);
	Settings->Bindings = Old;
	Settings->AddMissingActions();
	TestTrue(TEXT("Saved list: Tab moves to the game menu"), HasBinding(Settings->Bindings, TEXT("GameMenu"), EKeys::Tab) && !HasBinding(Settings->Bindings, TEXT("Menu"), EKeys::Tab));
	TestTrue(TEXT("Saved list: View's tap moves to the game menu"), HasBinding(Settings->Bindings, TEXT("GameMenu"), EKeys::Gamepad_Special_Left)
		&& !HasBinding(Settings->Bindings, TEXT("ControlsCard"), EKeys::Gamepad_Special_Left));
	TestTrue(TEXT("Saved list: the pause menu keeps its button"), HasBinding(Settings->Bindings, TEXT("Menu"), EKeys::Gamepad_Special_Right));
	const int32 Count = Settings->Bindings.Num();
	Settings->AddMissingActions();
	TestEqual(TEXT("Moved once"), Settings->Bindings.Num(), Count);
	// A player who had put the pause menu on F1 keeps it; the game menu still gets Tab.
	Old = Settings->GetDefaults().FilterByPredicate([](const FSailingKeyBinding& B) { return B.Action != TEXT("GameMenu"); });
	AddBinding(Old, TEXT("Menu"), EKeys::F1);
	Settings->Bindings = Old;
	Settings->AddMissingActions();
	TestTrue(TEXT("A chosen pause key stays"), HasBinding(Settings->Bindings, TEXT("Menu"), EKeys::F1));
	TestTrue(TEXT("... and the game menu gets Tab"), HasBinding(Settings->Bindings, TEXT("GameMenu"), EKeys::Tab));
	return true;
}

// The menu itself (no world: the pages show their empty states): each tab builds under its tab strip, Q and E and the
// bumpers move between tabs round the ends, Tab, Esc, View and B close it, and only the Chart tab asks for the chart.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingGameMenuWidgetTest, "SailingSim.UI.GameMenu.Widget", GameMenuFlags)
bool FSailingGameMenuWidgetTest::RunTest(const FString&)
{
	if (!FSlateApplication::IsInitialized())
	{
		AddInfo(TEXT("No Slate application: the widget checks are skipped"));
		return true;
	}
	const TArray<SSailFrontEnd::FGameMenuTab>& Tabs = SSailFrontEnd::GameMenuTabs();
	for (const SSailFrontEnd::FGameMenuTab& T : Tabs)
	{
		TSharedRef<SSailFrontEnd> F = SNew(SSailFrontEnd).Start(T.Screen).GameMenu(true);
		TestTrue(FString::Printf(TEXT("%s builds as the game menu"), T.Label), F->IsGameMenu() && F->Current() == T.Screen);
		TestEqual(FString::Printf(TEXT("%s: the chart only on its tab"), T.Label), F->ShowsChart(), T.Screen == ESailScreen::Chart);
		TArray<FString> Texts;
		GameMenuTexts(F, Texts);
		if (T.Screen == ESailScreen::Chart)
		{
			TestTrue(TEXT("Uncharted water directs the player to the minimap"), Texts.ContainsByPredicate([](const FString& S) { return S.Contains(TEXT("MINIMAP")); }));
			TestFalse(TEXT("No plot action without a chart"), Texts.ContainsByPredicate([](const FString& S) { return S.Contains(TEXT("CLEAR PLOT")); }));
		}
		TestTrue(TEXT("Each tab identifies Sailing tools"), Texts.Contains(FString(TEXT("SAILING TOOLS"))));
		TestTrue(TEXT("Free sailing defaults to paused without a world"), Texts.Contains(FString(TEXT("PAUSED"))));
		for (const SSailFrontEnd::FGameMenuTab& Other : Tabs)
		{
			TestTrue(FString::Printf(TEXT("%s's page shows the %s tab"), T.Label, Other.Label), Texts.Contains(FString(Other.Label).ToUpper()));
		}
		TestTrue(FString::Printf(TEXT("%s's page says how to close it"), T.Label), Texts.Contains(FString(TEXT("CLOSE"))));
	}
	// The Lesson tab with no lesson running says so, and where lessons are.
	{
		TSharedRef<SSailFrontEnd> F = SNew(SSailFrontEnd).Start(ESailScreen::Lesson).GameMenu(true);
		TArray<FString> Texts;
		GameMenuTexts(F, Texts);
		TestTrue(TEXT("No lesson: the Lesson tab says so"), Texts.Contains(FString(TEXT("NO LESSON ON THIS SAIL"))));
		TestTrue(TEXT("The empty lesson directs players to Career"), Texts.ContainsByPredicate([](const FString& S) { return S.Contains(TEXT("CAREER")); }));
		TestFalse(TEXT("The empty lesson has no panel controls"), Texts.Contains(FString(TEXT("PANEL"))));
	}
	// The keys.
	TSharedRef<SSailFrontEnd> F = SNew(SSailFrontEnd).Start(ESailScreen::Lesson).GameMenu(true);
	const FGeometry G;
	TestTrue(TEXT("E: the next tab"), F->OnKeyDown(G, GameMenuKey(EKeys::E)).IsEventHandled() && F->Current() == Tabs[1].Screen);
	TestTrue(TEXT("RB: the one after"), F->OnKeyDown(G, GameMenuKey(EKeys::Gamepad_RightShoulder)).IsEventHandled() && F->Current() == Tabs[2].Screen);
	F->OnKeyDown(G, GameMenuKey(EKeys::Q));
	F->OnKeyDown(G, GameMenuKey(EKeys::Gamepad_LeftShoulder));
	TestTrue(TEXT("Q and LB: back to the first"), F->Current() == Tabs[0].Screen);
	F->OnKeyDown(G, GameMenuKey(EKeys::Q));
	TestTrue(TEXT("Q on the first: round to the last"), F->Current() == Tabs.Last().Screen);
	F->SetGameMenuTab(SSailFrontEnd::GameMenuTabIndex(ESailScreen::Logbook));
	TestTrue(TEXT("A click on a tab goes to it"), F->Current() == ESailScreen::Logbook);
	for (const FKey& CloseKey : { EKeys::Tab, EKeys::Escape, EKeys::Gamepad_Special_Left, EKeys::Gamepad_FaceButton_Right })
	{
		int32 Closed = 0;
		TSharedRef<SSailFrontEnd> M = SNew(SSailFrontEnd).Start(ESailScreen::Logbook).GameMenu(true).OnClose(FSimpleDelegate::CreateLambda([&Closed]() { ++Closed; }));
		M->OnKeyDown(G, GameMenuKey(CloseKey));
		TestEqual(FString::Printf(TEXT("%s closes the game menu"), *CloseKey.ToString()), Closed, 1);
	}
	// Outside the game menu the screens are as they were: Controls' Tab still listens for a controller button.
	TSharedRef<SSailFrontEnd> Plain = SNew(SSailFrontEnd).Start(ESailScreen::Logbook);
	TestFalse(TEXT("The pause menu's Logbook is not the game menu"), Plain->IsGameMenu());
	TArray<FString> PlainTexts;
	GameMenuTexts(Plain, PlainTexts);
	TestFalse(TEXT("Standalone Logbook has no tools header"), PlainTexts.Contains(FString(TEXT("SAILING TOOLS"))));
	TSharedRef<SSailFrontEnd> NotATab = SNew(SSailFrontEnd).Start(ESailScreen::Settings).GameMenu(true);
	TestFalse(TEXT("A screen that is not a tab never opens as the game menu"), NotATab->IsGameMenu());
	return true;
}

#endif

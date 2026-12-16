#include "SailingBindings.h"
#include "SailingSettings.h"
#include "BenchRunner.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace SailingBindings
{
	namespace
	{
		struct FPadName { FKey Key; const TCHAR* Label; };

		const TArray<FPadName>& PadButtons()
		{
			static const TArray<FPadName> Buttons = {
				{ EKeys::Gamepad_FaceButton_Bottom, TEXT("A") }, { EKeys::Gamepad_FaceButton_Right, TEXT("B") },
				{ EKeys::Gamepad_FaceButton_Left, TEXT("X") }, { EKeys::Gamepad_FaceButton_Top, TEXT("Y") },
				{ EKeys::Gamepad_LeftShoulder, TEXT("LB") }, { EKeys::Gamepad_RightShoulder, TEXT("RB") },
				{ EKeys::Gamepad_DPad_Up, TEXT("D-pad up") }, { EKeys::Gamepad_DPad_Down, TEXT("D-pad down") },
				{ EKeys::Gamepad_DPad_Left, TEXT("D-pad left") }, { EKeys::Gamepad_DPad_Right, TEXT("D-pad right") },
				{ EKeys::Gamepad_LeftThumbstick, TEXT("Left stick press") }, { EKeys::Gamepad_RightThumbstick, TEXT("Right stick press") },
				{ EKeys::Gamepad_Special_Left, TEXT("View") }, { EKeys::Gamepad_Special_Right, TEXT("Menu") } };
			return Buttons;
		}

		const TArray<FPadName>& PadAxes()
		{
			static const TArray<FPadName> Axes = {
				{ EKeys::Gamepad_LeftX, TEXT("Left stick") }, { EKeys::Gamepad_LeftY, TEXT("Left stick") }, { EKeys::Gamepad_Left2D, TEXT("Left stick") },
				{ EKeys::Gamepad_RightX, TEXT("Right stick") }, { EKeys::Gamepad_RightY, TEXT("Right stick") }, { EKeys::Gamepad_Right2D, TEXT("Right stick") },
				{ EKeys::Gamepad_LeftTriggerAxis, TEXT("LT") }, { EKeys::Gamepad_RightTriggerAxis, TEXT("RT") },
				{ EKeys::Gamepad_LeftTrigger, TEXT("LT") }, { EKeys::Gamepad_RightTrigger, TEXT("RT") },
				{ EKeys::Gamepad_LeftStick_Up, TEXT("Left stick") }, { EKeys::Gamepad_LeftStick_Down, TEXT("Left stick") },
				{ EKeys::Gamepad_LeftStick_Left, TEXT("Left stick") }, { EKeys::Gamepad_LeftStick_Right, TEXT("Left stick") },
				{ EKeys::Gamepad_RightStick_Up, TEXT("Right stick") }, { EKeys::Gamepad_RightStick_Down, TEXT("Right stick") },
				{ EKeys::Gamepad_RightStick_Left, TEXT("Right stick") }, { EKeys::Gamepad_RightStick_Right, TEXT("Right stick") } };
			return Axes;
		}

		bool IsTrigger(const FKey& Key)
		{
			return Key == EKeys::Gamepad_LeftTriggerAxis || Key == EKeys::Gamepad_RightTriggerAxis || Key == EKeys::Gamepad_LeftTrigger || Key == EKeys::Gamepad_RightTrigger;
		}

		bool SameRow(const FSailingKeyBinding& B, FName Action, bool bNegative) { return B.Action == Action && (B.Scale < 0.f) == bNegative; }
	}

	bool IsKeyboardKey(const FKey& Key)
	{
		return Key.IsValid() && !Key.IsGamepadKey() && !Key.IsMouseButton() && !Key.IsAxis1D() && !Key.IsAxis2D() && !Key.IsAxis3D() && !Key.IsTouch()
			&& Key != EKeys::MouseWheelAxis && Key != EKeys::Mouse2D;
	}

	bool IsPadButton(const FKey& Key) { return PadButtons().ContainsByPredicate([&](const FPadName& P) { return P.Key == Key; }); }
	bool IsPadAxis(const FKey& Key) { return PadAxes().ContainsByPredicate([&](const FPadName& P) { return P.Key == Key; }); }
	bool InColumn(const FKey& Key, EColumn Column) { return Column == EColumn::Gamepad ? IsPadButton(Key) : IsKeyboardKey(Key); }

	namespace
	{
		EPadStyle GPadStyle = EPadStyle::Xbox;

		// -SailingPadStyle=PlayStation|Xbox fixes the names (stills, and checking the PlayStation prompts without a pad).
		// Read again only when a bench list swaps the command line (PadLabel runs for every prompt, ten times a second).
		bool ForcedPadStyle(EPadStyle& Out)
		{
			static uint32 Gen = MAX_uint32;
			static bool bForced = false;
			static EPadStyle Forced = EPadStyle::Xbox;
			if (Gen != SailingArgs::Generation())
			{
				Gen = SailingArgs::Generation();
				FString Arg;
				bForced = FParse::Value(FCommandLine::Get(), TEXT("-SailingPadStyle="), Arg);
				Forced = Arg.StartsWith(TEXT("P"), ESearchCase::IgnoreCase) ? EPadStyle::PlayStation : EPadStyle::Xbox;
			}
			Out = Forced;
			return bForced;
		}

		// A PlayStation pad's names for the buttons whose Xbox names differ; everything else (D-pad, sticks, stick presses)
		// is named the same way on both.
		const TCHAR* PlayStationName(const FKey& Key)
		{
			if (Key == EKeys::Gamepad_FaceButton_Bottom) return TEXT("Cross");
			if (Key == EKeys::Gamepad_FaceButton_Right) return TEXT("Circle");
			if (Key == EKeys::Gamepad_FaceButton_Left) return TEXT("Square");
			if (Key == EKeys::Gamepad_FaceButton_Top) return TEXT("Triangle");
			if (Key == EKeys::Gamepad_LeftShoulder) return TEXT("L1");
			if (Key == EKeys::Gamepad_RightShoulder) return TEXT("R1");
			if (Key == EKeys::Gamepad_LeftTriggerAxis || Key == EKeys::Gamepad_LeftTrigger) return TEXT("L2");
			if (Key == EKeys::Gamepad_RightTriggerAxis || Key == EKeys::Gamepad_RightTrigger) return TEXT("R2");
			if (Key == EKeys::Gamepad_Special_Left) return TEXT("Create");
			if (Key == EKeys::Gamepad_Special_Right) return TEXT("Options");
			return nullptr;
		}
	}

	EPadStyle PadStyle()
	{
		EPadStyle Forced;
		return ForcedPadStyle(Forced) ? Forced : GPadStyle;
	}

	void SetPadStyle(EPadStyle Style) { GPadStyle = Style; }

	EPadStyle PadStyleFor(bool bHasDescriptor, const FString& InputDeviceName, const FString& HardwareDeviceIdentifier, bool bWindows)
	{
		if (!bHasDescriptor) return bWindows ? EPadStyle::PlayStation : EPadStyle::Xbox;
		for (const TCHAR* Mark : { TEXT("DualSense"), TEXT("DualShock"), TEXT("PS5"), TEXT("PS4"), TEXT("PlayStation") })
		{
			if (InputDeviceName.Contains(Mark) || HardwareDeviceIdentifier.Contains(Mark)) return EPadStyle::PlayStation;
		}
		// GameInput reads only the Sony pads DefaultInput.ini configures (its gamepad processing is off: XInput reads the rest).
		if (bWindows && InputDeviceName == TEXT("GameInput")) return EPadStyle::PlayStation;
		return EPadStyle::Xbox;
	}

	FString PadLabel(const FKey& Key, EPadStyle Style)
	{
		if (Style == EPadStyle::PlayStation)
		{
			if (const TCHAR* Name = PlayStationName(Key)) return Name;
		}
		for (const FPadName& P : PadButtons()) if (P.Key == Key) return P.Label;
		for (const FPadName& P : PadAxes()) if (P.Key == Key) return P.Label;
		return Key.GetDisplayName().ToString();
	}

	FString PadLabel(const FKey& Key) { return PadLabel(Key, PadStyle()); }

	FString KeyLabel(const FKey& Key)
	{
		if (!Key.IsValid()) return TEXT("–");
		return Key.IsGamepadKey() ? PadLabel(Key) : Key.GetDisplayName().ToString();
	}

	FString PadColumnText(const FKey& PadKey, const FKey& PadAxis)
	{
		if (PadKey.IsValid()) return PadLabel(PadKey);
		if (PadAxis.IsValid()) return PadLabel(PadAxis) + TEXT(" (fixed)");
		return TEXT("Keyboard only");
	}

	bool IsRowAction(FName Action)
	{
		return Action != TEXT("MenuUp") && Action != TEXT("MenuDown") && Action != TEXT("MenuLeft") && Action != TEXT("MenuRight");
	}

	bool IsStationAction(FName Action)
	{
		return Action == TEXT("CrewAction") || Action == TEXT("Grind") || Action == TEXT("TravellerDump") || Action == TEXT("Station");
	}

	bool IsPhotoAction(FName Action)
	{
		return Action == TEXT("PhotoShot") || Action == TEXT("PhotoForward") || Action == TEXT("PhotoRight") || Action == TEXT("PhotoUpDown")
			|| Action == TEXT("PhotoRoll") || Action == TEXT("PhotoRollReset") || Action == TEXT("PhotoBoost") || Action == TEXT("PhotoSlow")
			|| Action == TEXT("PhotoSpeed") || Action == TEXT("PhotoToBoat") || Action == TEXT("PhotoOrbit") || Action == TEXT("PhotoHideUI")
			|| Action == TEXT("PhotoZoom") || Action == TEXT("PhotoBack") || Action == TEXT("PhotoAlt")
			|| IsPhotoPanelAction(Action);
	}

	bool IsPhotoPanelAction(FName Action)
	{
		return Action == TEXT("PhotoRowDown") || Action == TEXT("PhotoRowUp") || Action == TEXT("PhotoValueUp") || Action == TEXT("PhotoValueDown")
			|| Action == TEXT("PhotoPageNext") || Action == TEXT("PhotoPagePrev") || Action == TEXT("PhotoResetTab");
	}

	bool IsWalkAction(FName Action)
	{
		return Action == TEXT("WalkForward") || Action == TEXT("WalkRight") || Action == TEXT("WalkRun") || Action == TEXT("WalkCrouch")
			|| Action == TEXT("WalkUse") || Action == TEXT("WalkToHelm") || Action == TEXT("ShipOrders");
	}

	bool IsOrdersAction(FName Action)
	{
		return Action == TEXT("OrdersUp") || Action == TEXT("OrdersDown") || Action == TEXT("OrdersLeft") || Action == TEXT("OrdersRight")
			|| Action == TEXT("OrdersSelect") || Action == TEXT("OrdersClose");
	}

	bool InWalkContext(const FSailingKeyBinding& Binding)
	{
		return IsWalkAction(Binding.Action) && Binding.Action != TEXT("ShipOrders");
	}

	bool InShipContext(const FSailingKeyBinding& Binding)
	{
		return Binding.Action == TEXT("ShipOrders");
	}

	bool InOrdersContext(const FSailingKeyBinding& Binding)
	{
		return IsOrdersAction(Binding.Action);
	}

	bool SameLayer(FName A, FName B)
	{
		// The photo layer has its own keys for the menu (Tab orbits; Esc, fixed, still leaves).
		if (IsPhotoAction(A) || IsPhotoAction(B)) return IsPhotoAction(A) == IsPhotoAction(B);
		// Walking a ship (docs/ship-walk/): its own layer too (the menu, the view and the controls card are the boat
		// context's keys, which stay live under it, so walking keys must not take theirs).
		auto Shared = [](FName N) { return N == TEXT("Menu") || N == TEXT("GameMenu") || N == TEXT("ControlsCard") || N == TEXT("ChangeView") || N == TEXT("Look"); };
		if (IsOrdersAction(A) || IsOrdersAction(B)) return IsOrdersAction(A) == IsOrdersAction(B) || Shared(A) || Shared(B);
		if (IsWalkAction(A) || IsWalkAction(B)) return IsWalkAction(A) == IsWalkAction(B) || Shared(A) || Shared(B);
		auto Global = [](FName N) { return N == TEXT("Menu") || N == TEXT("GameMenu") || N == TEXT("ControlsCard"); };
		return Global(A) || Global(B) || IsStationAction(A) == IsStationAction(B);
	}

	bool IsHoldAction(FName Action)
	{
		return Action == TEXT("Photo") || Action == TEXT("DockLines") || Action == TEXT("PhotoResetTab");
	}

	bool InPhotoContext(const FSailingKeyBinding& Binding)
	{
		return IsPhotoAction(Binding.Action) || (Binding.Action == TEXT("Photo") && Binding.Key.IsGamepadKey());
	}

	bool InBoatContext(const FSailingKeyBinding& Binding)
	{
		if (IsWalkAction(Binding.Action) || IsOrdersAction(Binding.Action)) return false;
		return !IsPhotoAction(Binding.Action) || (Binding.Action == TEXT("PhotoShot") && !Binding.Key.IsGamepadKey());
	}

	FKey Find(const TArray<FSailingKeyBinding>& Bindings, FName Action, bool bNegative, EColumn Column)
	{
		for (const FSailingKeyBinding& B : Bindings) if (SameRow(B, Action, bNegative) && InColumn(B.Key, Column)) return B.Key;
		return FKey();
	}

	FKey FindPadAxis(const TArray<FSailingKeyBinding>& Bindings, FName Action, bool bNegative)
	{
		for (const FSailingKeyBinding& B : Bindings)
		{
			if (B.Action != Action || !IsPadAxis(B.Key)) continue;
			// A trigger pulls one way; a stick axis covers both directions of its command.
			if (!IsTrigger(B.Key) || (B.Scale < 0.f) == bNegative) return B.Key;
		}
		return FKey();
	}

	FAssignResult Assign(TArray<FSailingKeyBinding>& Bindings, FName Action, bool bNegative, const FKey& Key)
	{
		FAssignResult R;
		const EColumn Column = IsPadButton(Key) ? EColumn::Gamepad : EColumn::Keyboard;
		if (!InColumn(Key, Column) || !IsRowAction(Action)) return R;
		R.Old = Find(Bindings, Action, bNegative, Column);
		if (R.Old == Key) return R;
		// Who else has it (menu navigation shares keys on purpose and is left alone).
		int32 Other = INDEX_NONE;
		for (int32 I = 0; I < Bindings.Num(); ++I)
		{
			const FSailingKeyBinding& B = Bindings[I];
			if (B.Key == Key && IsRowAction(B.Action) && !SameRow(B, Action, bNegative) && SameLayer(B.Action, Action)) { Other = I; break; }
		}
		if (Other != INDEX_NONE)
		{
			if (!R.Old.IsValid() && Bindings[Other].Action == TEXT("Menu")) { R.bRefused = true; R.OtherAction = Bindings[Other].Action; return R; }
			R.bSwapped = true;
			R.OtherAction = Bindings[Other].Action;
			R.bOtherNegative = Bindings[Other].Scale < 0.f;
			// Every binding of that key on another row moves (an action can list the same key twice in a hand-edited ini).
			for (int32 I = Bindings.Num() - 1; I >= 0; --I)
			{
				FSailingKeyBinding& B = Bindings[I];
				if (B.Key != Key || !IsRowAction(B.Action) || SameRow(B, Action, bNegative) || !SameLayer(B.Action, Action)) continue;
				if (R.Old.IsValid()) B.Key = R.Old;
				else Bindings.RemoveAt(I);
			}
		}
		bool bPlaced = false;
		if (R.Old.IsValid())
		{
			for (FSailingKeyBinding& B : Bindings)
				if (SameRow(B, Action, bNegative) && B.Key == R.Old) { B.Key = Key; bPlaced = true; break; }
		}
		if (!bPlaced)
		{
			FSailingKeyBinding B;
			B.Action = Action;
			B.Key = Key;
			B.Scale = bNegative ? -1.f : 1.f;
			Bindings.Add(B);
		}
		R.bChanged = true;
		return R;
	}

	const TArray<FKeyMove>& KeymapMoves()
	{
		static const TArray<FKeyMove> Moves = {
			{ TEXT("Hike"), false, EKeys::F, EKeys::SpaceBar, false, false },
			{ TEXT("Hike"), true, EKeys::V, EKeys::LeftControl, false, false },
			{ TEXT("DockLines"), false, EKeys::T, EKeys::F, false, false },
			{ TEXT("Chart"), false, EKeys::P, EKeys::M, false, false },
			{ TEXT("Reef"), false, EKeys::M, EKeys::R, false, false },
			{ TEXT("ResetBoat"), false, EKeys::R, EKeys::BackSpace, false, false },
			{ TEXT("Photo"), false, EKeys::Nine, EKeys::P, false, false },
			{ TEXT("Logbook"), false, EKeys::Y, EKeys::J, false, false },
			{ TEXT("Board"), false, EKeys::J, EKeys::K, false, false },
			{ TEXT("CoachWhy"), false, EKeys::Semicolon, EKeys::F1, false, false },
			{ TEXT("LastTip"), false, EKeys::Apostrophe, EKeys::F2, false, false },
			{ TEXT("LessonSteps"), false, EKeys::Home, EKeys::F3, false, false },
			{ TEXT("MainSheet"), false, EKeys::S, EKeys::Down, true, false },
			{ TEXT("MainSheet"), true, EKeys::W, EKeys::Up, true, false },
			{ TEXT("ChangeView"), false, EKeys::F5, EKeys::V, true, true },
			{ TEXT("CockpitView"), false, EKeys::Backslash, EKeys::End, true, true } };
		return Moves;
	}

	namespace
	{
		bool HasBinding(const TArray<FSailingKeyBinding>& Bindings, FName Action, bool bNegative, const FKey& Key)
		{
			return Bindings.ContainsByPredicate([&](const FSailingKeyBinding& B) { return SameRow(B, Action, bNegative) && B.Key == Key; });
		}

		/** Nothing else in the row's layer holds the key (menu navigation shares the arrows on purpose). */
		bool KeyFree(const TArray<FSailingKeyBinding>& Bindings, FName Action, bool bNegative, const FKey& Key)
		{
			return !Bindings.ContainsByPredicate([&](const FSailingKeyBinding& B)
			{
				return B.Key == Key && !SameRow(B, Action, bNegative) && IsRowAction(B.Action) && SameLayer(B.Action, Action);
			});
		}

		FSailingKeyBinding MakeBinding(FName Action, bool bNegative, const FKey& Key)
		{
			FSailingKeyBinding B;
			B.Action = Action;
			B.Key = Key;
			B.Scale = bNegative ? -1.f : 1.f;
			return B;
		}

		/** Puts a binding beside the row's others: in front of its first binding, or after its last. */
		void InsertInRow(TArray<FSailingKeyBinding>& Bindings, const FSailingKeyBinding& New, bool bFirst)
		{
			int32 First = INDEX_NONE, Last = INDEX_NONE;
			for (int32 I = 0; I < Bindings.Num(); ++I)
			{
				if (Bindings[I].Action != New.Action) continue;
				if (First == INDEX_NONE) First = I;
				Last = I;
			}
			if (First == INDEX_NONE) Bindings.Add(New);
			else if (bFirst) Bindings.Insert(New, First);
			else Bindings.Insert(New, Last + 1);
		}
	}

	bool MoveToKeymap(TArray<FSailingKeyBinding>& Bindings)
	{
		bool bChanged = false;
		// The difficulty lives in Settings now: its old K comes off (a key the player chose for it stays).
		bChanged |= Bindings.RemoveAll([](const FSailingKeyBinding& B) { return B.Action == TEXT("ToggleDifficulty") && B.Key == EKeys::K; }) > 0;
		// Every row still on its old key lets go of it first, so a chain of moves (the chart takes the reef's M, the reef
		// the reset's R) finds its new key free.
		TArray<const FKeyMove*> Moving;
		for (const FKeyMove& M : KeymapMoves())
		{
			if (M.bKeepOld || !HasBinding(Bindings, M.Action, M.bNegative, M.Old)) continue;
			Bindings.RemoveAll([&M](const FSailingKeyBinding& B) { return SameRow(B, M.Action, M.bNegative) && B.Key == M.Old; });
			Moving.Add(&M);
		}
		TArray<const FKeyMove*> Placed, Blocked;
		for (const FKeyMove* M : Moving)
		{
			if (KeyFree(Bindings, M->Action, M->bNegative, M->New)) { InsertInRow(Bindings, MakeBinding(M->Action, M->bNegative, M->New), false); Placed.Add(M); }
			else Blocked.Add(M);
		}
		// Where the new key belongs to something the player chose, the row keeps its old key. If a move in the same chain
		// took that old key (the reef blocked on R while the chart took its M), that move goes back too, and so on.
		while (Blocked.Num() > 0)
		{
			const FKeyMove* M = Blocked.Pop();
			if (!KeyFree(Bindings, M->Action, M->bNegative, M->Old))
			{
				const int32 Taker = Placed.IndexOfByPredicate([M](const FKeyMove* N) { return N->New == M->Old && SameLayer(N->Action, M->Action); });
				if (Taker == INDEX_NONE) continue;   // a key the player chose holds it: the row is left for the Controls screen
				const FKeyMove* N = Placed[Taker];
				Placed.RemoveAt(Taker);
				Bindings.RemoveAll([N](const FSailingKeyBinding& B) { return SameRow(B, N->Action, N->bNegative) && B.Key == N->New; });
				Blocked.Add(N);
			}
			InsertInRow(Bindings, MakeBinding(M->Action, M->bNegative, M->Old), false);
		}
		bChanged |= Moving.Num() > 0;
		// Added keys: only beside a row that still has its old default, and only where free.
		for (const FKeyMove& M : KeymapMoves())
		{
			if (!M.bKeepOld || !HasBinding(Bindings, M.Action, M.bNegative, M.Old) || HasBinding(Bindings, M.Action, M.bNegative, M.New)) continue;
			if (!KeyFree(Bindings, M.Action, M.bNegative, M.New)) continue;
			FSailingKeyBinding New = MakeBinding(M.Action, M.bNegative, M.New);
			if (M.bNewFirst)
			{
				const int32 At = Bindings.IndexOfByPredicate([&M](const FSailingKeyBinding& B) { return SameRow(B, M.Action, M.bNegative) && B.Key == M.Old; });
				Bindings.Insert(New, At);
			}
			else InsertInRow(Bindings, New, false);
			bChanged = true;
		}
		return bChanged;
	}

	TArray<FSailingKeyBinding> ClassicKeys(const TArray<FSailingKeyBinding>& Defaults)
	{
		TArray<FSailingKeyBinding> L = Defaults;
		for (const FKeyMove& M : KeymapMoves())
		{
			if (M.bKeepOld)
			{
				L.RemoveAll([&M](const FSailingKeyBinding& B) { return SameRow(B, M.Action, M.bNegative) && B.Key == M.New; });
				continue;
			}
			for (FSailingKeyBinding& B : L) if (SameRow(B, M.Action, M.bNegative) && B.Key == M.New) B.Key = M.Old;
		}
		if (!HasBinding(L, TEXT("ToggleDifficulty"), false, EKeys::K)) L.Add(MakeBinding(TEXT("ToggleDifficulty"), false, EKeys::K));
		return L;
	}

	FKey RightingPadKey(const TArray<FSailingKeyBinding>& Bindings)
	{
		const FKey Own = Find(Bindings, TEXT("Righting"), false, EColumn::Gamepad);
		return Own.IsValid() ? Own : Find(Bindings, TEXT("Backstay"), true, EColumn::Gamepad);
	}

	FString Label(FName Action, bool bNegative, bool bGamepad)
	{
		const TArray<FSailingKeyBinding>& Bindings = GetDefault<USailingInputSettings>()->GetBindings();
		if (bGamepad)
		{
			FKey Pad = Action == TEXT("Righting") ? RightingPadKey(Bindings) : Find(Bindings, Action, bNegative, EColumn::Gamepad);
			if (!Pad.IsValid()) Pad = FindPadAxis(Bindings, Action, bNegative);
			if (Pad.IsValid()) return PadLabel(Pad);
		}
		const FKey Key = Find(Bindings, Action, bNegative, EColumn::Keyboard);
		return Key.IsValid() ? Key.GetDisplayName().ToString() : FString(TEXT("?"));
	}
}

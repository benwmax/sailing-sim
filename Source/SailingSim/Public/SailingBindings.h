#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

struct FSailingKeyBinding;

/**
 * Gamepad rebinding: the rules both columns of the Controls screen share, on a plain list of bindings (USailingInputSettings'
 * flat Bindings, where one action may carry keyboard keys, gamepad buttons and gamepad axes side by side). A row is an
 * action and a direction (scale < 0 is the negative one). The keyboard column is its first keyboard key, the gamepad
 * column its first gamepad button; sticks and triggers stay on their axes and are shown, never rebound.
 */
namespace SailingBindings
{
	enum class EColumn : uint8 { Keyboard, Gamepad };

	/** A keyboard key the keyboard column takes (not a mouse button, an axis, a gamepad key or touch). */
	SAILINGSIM_API bool IsKeyboardKey(const FKey& Key);
	/** A gamepad button the gamepad column takes: face buttons, bumpers, the D-pad, stick presses, View and Menu. */
	SAILINGSIM_API bool IsPadButton(const FKey& Key);
	/** A stick or trigger (its axis, or the button form Slate also sends for it): shown, never rebound. */
	SAILINGSIM_API bool IsPadAxis(const FKey& Key);
	SAILINGSIM_API bool InColumn(const FKey& Key, EColumn Column);

	/**
	 * Which controller's names the prompts use (docs/dualsense/): Xbox ("A", "LB", "View") or PlayStation ("Cross", "L1",
	 * "Create"). It follows the pad last used (SailUI's input tracker calls SetPadStyle); -SailingPadStyle=PlayStation|Xbox
	 * fixes it for stills. The bindings themselves are the same keys either way: a DualSense's Cross is Gamepad_FaceButton_Bottom.
	 */
	enum class EPadStyle : uint8 { Xbox, PlayStation };
	SAILINGSIM_API EPadStyle PadStyle();
	SAILINGSIM_API void SetPadStyle(EPadStyle Style);
	/**
	 * The style for a pad, from what the engine knows of the device: a descriptor naming a PlayStation pad (the Mac's
	 * "PS5 Wireless Controller", GameInput's "DualSense"/"DualShock4" ids from DefaultInput.ini) is PlayStation, any other
	 * descriptor (XInput's, the Mac's Xbox pad) is Xbox. Without a descriptor: on Windows the pad came through GameInput,
	 * which this game only lets read Sony pads (XInput registers every pad it reads), so PlayStation; elsewhere Xbox.
	 */
	SAILINGSIM_API EPadStyle PadStyleFor(bool bHasDescriptor, const FString& InputDeviceName, const FString& HardwareDeviceIdentifier, bool bWindows);

	/** Short name for a gamepad key, as the prompt bars write them: "A", "LB", "D-pad up", "Left stick" (PadStyle's names:
	 *  "Cross", "L1" on a PlayStation pad). */
	SAILINGSIM_API FString PadLabel(const FKey& Key);
	SAILINGSIM_API FString PadLabel(const FKey& Key, EPadStyle Style);
	/** PadLabel for gamepad keys, the key's display name otherwise. */
	SAILINGSIM_API FString KeyLabel(const FKey& Key);
	/** The Controls screen's controller column for a command: its button, else the stick or trigger that drives it
	 *  ("<axis> (fixed)"), else "Keyboard only" (no controller button yet: Bean's call for the slice, #497). */
	SAILINGSIM_API FString PadColumnText(const FKey& PadKey, const FKey& PadAxis);

	/** Menu navigation (MenuUp/Down/Left/Right) shares the arrows and the D-pad with game commands: no row, never swapped. */
	SAILINGSIM_API bool IsRowAction(FName Action);

	/**
	 * Key layers: the prologue's crew-station commands (CrewAction, Grind, TravellerDump, Station) are only live at a crew
	 * station, where the crew hold the boat's other commands, so the two layers may share a key or a button. Menu and the
	 * controls card are in both. Two rows clash (and swap on Assign) only when they share a layer.
	 */
	SAILINGSIM_API bool IsStationAction(FName Action);
	/**
	 * Photo mode's layer (docs/photo-freefly/): the free camera's commands are live only in photo mode, where the boat
	 * takes no input, so they share keys with the boat's (WASD flies, F goes back to the boat). The shutter is in this
	 * layer too (Enter, and A on the pad only while photo mode is open). Photo mode's own toggle is a boat command.
	 */
	SAILINGSIM_API bool IsPhotoAction(FName Action);
	/** The photo panel's rows, values and pages (docs/photo-mode/pc/), part of that layer. */
	SAILINGSIM_API bool IsPhotoPanelAction(FName Action);
	/**
	 * Walking a ship's layer (docs/ship-walk/): the On deck view's commands, live only while you walk her decks, where the
	 * boat takes no input from the keys they share (WASD walks, E takes a ladder, F goes back to the wheel).
	 */
	SAILINGSIM_API bool IsWalkAction(FName Action);
	/** A ship's orders panel's own keys (docs/ship-orders/: rows, tabs, give the order, close), live only while it is open. */
	SAILINGSIM_API bool IsOrdersAction(FName Action);
	/** The walking context (IMC_Walk, above the boat's while you walk): every walking command but the orders panel's key. */
	SAILINGSIM_API bool InWalkContext(const FSailingKeyBinding& Binding);
	/** A ship's context (IMC_Ship, above the boat's whenever she is a ship you can walk): the orders panel's key. */
	SAILINGSIM_API bool InShipContext(const FSailingKeyBinding& Binding);
	/** The orders panel's context (IMC_Orders, above the others while it is open). */
	SAILINGSIM_API bool InOrdersContext(const FSailingKeyBinding& Binding);
	SAILINGSIM_API bool SameLayer(FName A, FName B);
	/** A pad button this command shares as a half-second hold (photo mode's toggle on View, the dock lines on the right
	 *  stick's click): the other commands on that button in its context take the tap (ASailboatPawn::BuildContext). */
	SAILINGSIM_API bool IsHoldAction(FName Action);
	/** Photo mode's input context (IMC_Photo, above the boat's): every photo command, and the toggle's pad button (the
	 *  context takes that button for the orbit toggle, so it carries the hold that leaves too). */
	SAILINGSIM_API bool InPhotoContext(const FSailingKeyBinding& Binding);
	/** The boat's context: everything else, and the shutter's keyboard key (the Controls screen's Enter chooses). */
	SAILINGSIM_API bool InBoatContext(const FSailingKeyBinding& Binding);

	/** The row's key in a column (the first binding), or an invalid key. */
	SAILINGSIM_API FKey Find(const TArray<FSailingKeyBinding>& Bindings, FName Action, bool bNegative, EColumn Column);
	/** The stick or trigger that drives this row on the pad, or an invalid key. Sticks drive both directions, triggers one. */
	SAILINGSIM_API FKey FindPadAxis(const TArray<FSailingKeyBinding>& Bindings, FName Action, bool bNegative);

	struct FAssignResult
	{
		bool bChanged = false;
		/** Refused (the key belongs to a command that must keep it): Bindings are unchanged. */
		bool bRefused = false;
		/** Another row had the key: it took this row's old key (Old), or lost it when this row had none. */
		bool bSwapped = false;
		FName OtherAction;
		bool bOtherNegative = false;
		FKey Old;
	};
	/**
	 * Puts Key on the row in Key's column (the column follows the key). Another row with Key swaps to this row's old key,
	 * so nothing is left without one; if this row had none, the other row loses it (refused for Menu: the pad must keep
	 * a pause button). The same rule for both columns.
	 */
	SAILINGSIM_API FAssignResult Assign(TArray<FSailingKeyBinding>& Bindings, FName Action, bool bNegative, const FKey& Key);

	/**
	 * The keyboard keymap of Dec 8 2026 (docs/keymap-dec8/): keys moved to where players reach for them (hike on Space and
	 * Ctrl, dock lines on F, chart on M, reef on R, reset on a held Backspace, photo mode on P, log on J, board on K, the tips
	 * on F1 to F3) and a few added beside the old ones (mainsheet on the Up and Down arrows, the view on V, the helm view on
	 * End). One table drives both the saved-list move and the Classic keys preset.
	 */
	struct FKeyMove
	{
		const TCHAR* Action;
		bool bNegative;
		FKey Old;
		FKey New;
		/** The old key stays beside the new one (an added key, not a move). */
		bool bKeepOld;
		/** The new key goes in front of the old one, so the Controls screen and the hints name it. */
		bool bNewFirst;
	};
	SAILINGSIM_API const TArray<FKeyMove>& KeymapMoves();
	/**
	 * A saved list from before the keymap: each row still holding its old default moves to the new key where nothing else
	 * in its layer holds it (else it keeps the old one); added keys go in where free; the difficulty's old K comes off (it
	 * lives in Settings now). A key the player chose is left alone. True when anything changed.
	 */
	SAILINGSIM_API bool MoveToKeymap(TArray<FSailingKeyBinding>& Bindings);
	/** The Classic keys preset: the defaults with every move undone (the layout before Dec 8 2026). */
	SAILINGSIM_API TArray<FSailingKeyBinding> ClassicKeys(const TArray<FSailingKeyBinding>& Defaults);
	/**
	 * The controller's righting button: Righting's own button if the player gave it one, else the backstay's ease (A),
	 * which does nothing while she is on her side. Pressed while capsized, it rights her (ASailboatPawn::PollPadRighting).
	 */
	SAILINGSIM_API FKey RightingPadKey(const TArray<FSailingKeyBinding>& Bindings);

	/** The live name of a command's key for prompts and tips: the gamepad's when bGamepad (its button, else its stick or
	 *  trigger), falling back to the keyboard's; "?" when unbound. Reads USailingInputSettings. */
	SAILINGSIM_API FString Label(FName Action, bool bNegative, bool bGamepad);
}

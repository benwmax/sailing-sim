# PlayStation pads (DualSense, DualShock 4)

Bean, Dec 5 2026: a PS5 controller plugged into the PC worked in other games but not in Ready About.

## Why it wasn't seen

On Windows, Unreal reads pads through XInput, Microsoft's Xbox controller interface. A DualSense or DualShock 4 isn't an
XInput device (Windows sees it as a generic HID game controller), so the game never got a button from it. Other games
either run through Steam, whose Steam Input hands them a virtual Xbox pad, or ship their own PlayStation support. On the
Mac nothing was missing: Apple's GameController framework reads PlayStation pads and Unreal's Mac input uses it.

## What this changes

- **Windows reads Sony pads through GameInput.** The engine's GameInput plugin (Microsoft's newer input API, Win64 only)
  is enabled in `SailingSim.uproject`. `Config/DefaultInput.ini` turns on its generic-controller path only for Sony's
  pads (vendor 0x054C: DualSense 0x0CE6, DualSense Edge 0x0DF2, DualShock 4 0x05C4 and 0x09CC) and maps their buttons,
  hat and axes to Unreal's gamepad keys. A DualSense's Cross is `Gamepad_FaceButton_Bottom`, the same key as an Xbox A,
  so every binding, the Controls screen and rebinding work unchanged. GameInput's own gamepad, keyboard and mouse
  processing stay off: XInput keeps reading Xbox pads (and Steam Input's virtual pad), so nothing is read twice.
- **Prompts use the pad's names.** `SailingBindings::PadStyle()` follows the pad last used (SailUI's input tracker asks
  `FInputDeviceRegistry` about the device): on a PlayStation pad, `PadLabel` says Cross, Circle, Square, Triangle, L1, R1,
  L2, R2, Create and Options, and the prompt glyphs draw the four shapes in their colours, L1/R1 and L2/R2 on the
  shoulder shapes, and Create's three strokes. Xbox pads keep A/B/X/Y. The D-pad and sticks are named the same way on both.
  `-SailingPadStyle=PlayStation|Xbox` fixes it for stills.
- Detection: a device the engine describes as a PlayStation pad (the Mac's "PS5/PS4 Wireless Controller", GameInput's
  "DualSense"/"DualShock4" ids) gets PlayStation names; XInput's devices and the Mac's Xbox pad get Xbox names. On
  Windows, GameInput (5.8) doesn't register its devices in `FInputDeviceRegistry`, so a pad event with no descriptor is
  GameInput's, which this game only lets read Sony pads: PlayStation. `SailingSim.UI.PadStyle` holds the rules.

## Not covered yet

- Adaptive triggers, the light bar, the touchpad, gyro and the speaker: GameInput's raw reports could drive some later.
- The PS button, the touchpad click and Mute do nothing.
- Players without the GameInput runtime (Windows 10 19H1+; Microsoft's GameInputRedist) fall back to today: Xbox pads
  only. Steam can install the redistributable with the game.
- Steam Input left on in Steam wraps the DualSense as an Xbox pad (Xbox names); forum reports say Steam can also stop the
  GameInput DLL loading. Either way the pad works through XInput.

## PC check (BEN-PC, not yet run)

1. `scripts/windows/build.ps1` (MSVC clean, the GameInput plugin compiles and loads: `LogGameInput` in the log), then
   `scripts/windows/test.ps1 SailingSim.UI` (PadStyle, PadGlyphs, GamepadBindings).
2. Run the game (uncooked is fine) with the DualSense on USB and `-LogCmds="LogGameInput VeryVerbose"`:
   - every face button, L1/R1, L2/R2, Create, Options, L3/R3 and the D-pad act as the Xbox pad's matching button does;
   - both sticks: up is up, right is right; triggers read 0 at rest and 1 fully pulled;
   - the log's `[ProcessControllerAxisState] ... axis 'N'` lines: if a stick drives the wrong axis, the axis order in
     `DefaultInput.ini` is the thing to fix (the other likely order is X, Y, Z, Rx(L2), Ry(R2), Rz(right Y));
   - the prompts read Cross/Circle and show the shapes; `Controller: PlayStation names` is in the log.
3. An Xbox pad afterwards: A/B names back, every button still works once (no double presses).
4. The DualSense over Bluetooth, if handy.

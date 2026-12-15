# Camera cuts (Dec 2026)

## The problem

The game never told the renderer when the view jumped. On a respawn (`ASailboatPawn::ResetBoat`), a view change
(Helm, Chase, Overview, a mounted camera) or a chase snap after a teleport, the frame after the jump was drawn as if
the camera had flown there in one frame:

- **Motion blur** smeared the whole scene along that flight (Windows captures on High: frames 2916-2917 and 2898-2899
  on a respawn, 4478 and 4506 on a helm-to-chase switch).
- **TSR/TAA history** from the old view was reprojected into the new one, a ghost of the old picture for a few frames.
  This one stays even with motion blur Off (#947).

Nothing in `Source/SailingSim` called `APlayerCameraManager::SetGameCameraCutThisFrame()`.

## The fix

`ASailboatPawn::MarkCameraCut` flags the jump's frame and the next on the player camera manager. The engine then draws
those frames with `bCameraCut` (no motion blur, history dropped) and clears the flag after the viewport has drawn.
It is called from:

| Where | Why |
| --- | --- |
| `SnapChaseCamera` | reset, back to Chase/Overview, a teleport over 50 m (`ChaseSnapJumpCm`) |
| `SetCockpitView` | to and from the helm's eyes |
| `EnterMountedView` / `LeaveMountedView` | drone, chase boat, masthead, transom, bow, mount to mount |

Two frames because the chase arm updates after the pawn and the reset's move can land a frame after the call. The cost
is that one extra frame starts its TSR history from scratch (slightly softer for that frame only).

Your boat only: an AI boat or the ghost never flags a cut. Photo mode and the replay keep their blends (a blend is a
move, not a cut).

`-SailingClassicCameraCut` turns it off, for before/after stills.

Test: `SailingSim.Smoke.CameraCut`.

## Checks owed

- Mac and/or PC build (MSVC), `SailingSim.Smoke.CameraCut`, `SailingSim.UI`, `SailingSim.Smoke`.
- Still pairs (`-SailingClassicCameraCut` vs default, motion blur On via `-SailingBlurRow=1` once #947 is in, else the
  tier default): the frame after a respawn and after a helm-to-chase switch.

# Water touches: animal splashes and rings

Birds and fish now mark the water. A pelican plunge, a tern dive, a mullet jump or a fish boil leaves a splash
(spray quads), a small wave and foam patch in the wake grid, and rings that spread on the surface.

## What it does

- `FWaterLife` (`WaterLife.h`, PR #866) and `FBirdFlocks` make the events. `AWildlifeActor::Tick` hands the bird splashes to
  the water life, steps it, and sends its splashes and rings to `AWaterSurface::SetWaterTouches`. Without water life
  (a world with no table, or `-SailingNoWaterLife`) the bird splashes still go, with no rings.
- `WaterTouch.h` (plain, SailingPhysics) turns each splash into:
  - a wake-grid kick (`TouchKickFor`): down push, radius and foam by kind (plunge, landing, flop, entry, exit, swirl;
    a flicker makes none), scaled by size^0.75 and strength, never more than 0.12 m down;
  - a spray recipe (`TouchSprayFor`): drops, a sheet and mist by kind, at most 24 per part.
- `FTouchRingTable` packs up to 192 rings into a 64x70 float texture (`TouchRings`): a 64x64 grid of 4 m cells round the
  camera holding up to four ring ids each, then six rows of ring data. `M_WaterV4`'s `TOUCH_RINGS` (make_materials.py)
  reads the four rings of its cell and adds each ring's slope to the normal (a damped cosine across the ring, `TouchRingSlope`),
  faded where the ring is thinner than two pixels. `TouchP.z` 0 skips it.
- `WaterTouchVisuals.cpp`: kicks only inside the drawn wake grid (12 a frame, nearest first), spray on High and Ultra within
  120 m from 15% of the spray pool, the table rebuilt each frame.

## Switch and args

- `sailing.WaterTouches 0|1` (console), `-SailingClassicWaterTouches` (one run off).
- `-SailingDebugWaterTouches` logs once a second: splashes, kicks, spray, rings packed, skipped and crowded.
- `-SailingNoWaterLife` keeps the birds' own splashes only.

## Checks

- Standalone clang (`-Wall -Wextra -Werror -Wshadow`) builds `WaterTouch.cpp`. Steepest ring slope 0.244 (profile peak 3.04 x 0.08).
- The HLSL run as C++ against `FTouchRingTable` and `TouchRingSlope` over 200k random points (150 rings): max slope error
  1.7e-4.
- Tests: `SailingSim.Visual.TouchRings` (profile, table packing and readback), `SailingSim.Visual.TouchSplashes` (kick and
  spray bounds, ordering by kind), `SailingSim.Visual.TouchOnWakeGrid` (a plunge on a High grid: foam, spreading ring).
  All three pass offline (the grid and tests built with clang against a stand-in for the engine types): the plunge's ring
  reaches 1.6 m at 0.5 s (7.7 mm high) and 5.2 m at 1.5 s (3.1 mm).

## Cost

One texture upload of 64x70 float4 (72 KB) a frame, at most 12 kicks a frame into the existing grid, spray from the
shared pool. In the shader: one texture read for the cell and up to four pairs for its rings, inside a branch that is
skipped where the table is off.

## Not yet

Fish, turtles and sharks have no bodies yet (wildlife step 2b): only their splashes and rings show. Mac material rebuild
(`MATERIALS_ONLY=build_water_v4`), tests, water gate and `wildlife-check.sh all` still to run.

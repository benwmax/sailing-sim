# GPU spray (V6)

The boats' and crests' spray flown and drawn on the GPU. Part of the GPU water work (cloud work list items 7, 16 and V6 of
8; `docs/gpu-water/`). **Off by default**: `sailing.GpuSpray 1` or `-SailingGpuSpray` turns it on for a run,
`-SailingGpuSpray=0` turns it off whatever the console says. High and Ultra only (Medium keeps its smoke-only pool, Low has
no spray). It is the first thing cut from Dec 18 if the week runs short.

## What moves to the GPU, what stays

| | CPU (as before) | GPU (switch on) |
|---|---|---|
| Where spray starts (bow sheets and wall, bow crash wings and peel, slams, crest drops, spume, torn lips, spindrift, gale driving spray, `-SailingDebugSpray`) | decided in `UpdateSpray` | the same code; `Emit`/`EmitBow` hand the drop to `EmitGpuSpray` |
| Flying, landing in the sea, stopping in a boat | `UpdateSpray`'s loop over `Droplets` | `SailingSpray.usf` `StepCS` |
| Drawing | `Spray` ISM, `M_Spray`, a transform and three custom floats a drop each frame | `GpuSprayMesh` (one quad a slot), `M_SprayGpu` placed by WPO from `GpuSprayMap` |
| Deck hits (`GetDeckSprayHits`, the pawn's wet deck rings via `DeckRainFor`) | counted in the loop | counted on the GPU, read back a few frames late (running totals) |
| Lens drops (`LensSpray`) | the loop | counted on the GPU, read back |
| Smoking sea streamers (#898), capsize water, water touches, strut spray, boom/sheer drips | CPU | **still CPU** (their own lists and pools) |

`-SailingClassicGaleSpray` keeps its meaning: it switches the gale extras off at the emitters, before either pool.

## How it works

- **Slots** (`GpuSprayPool.h`, `FGpuSprayPool`): the pool has the CPU pool's size rounded up to whole rows of 256 (High
  1280, Ultra 3072). The GPU never tells the CPU which drops have ended, so the CPU holds a slot until the drop's
  estimated end: its life, or where its flight first falls 5 cm through the sea height it started from
  (`PredictEnd`, the same fly in 1/30 s steps, plus 0.1 s). A drop the GPU ends early leaves its slot idle; one the
  estimate ends early is overwritten (it vanishes, as one landing would). The bow crash keeps its 45% share
  (`kBowCrashPoolShare`) of the slots.
- **Spawn** (`SpawnCS`): the frame's new drops, with their slots, three float4 each: (position m from the pool's anchor,
  age), (velocity, life), (size, kind, seed, flags).
- **Step** (`StepCS`): the anchor follows the camera in 50 m steps (drops move back by the step); each drop flies as the
  CPU's did (`SP_FlyVelocity`: gravity and the drag toward the 2 m wind by the camera; mist and spume barely fall),
  ends past its life, 5 cm under the sea (a 48 x 48 grid at 2.5 m about the camera of the long waves' height and vertical
  speed, `FWaveField::Sample`, remade about every 0.1 s on the game thread, eight rows a frame in parallel, and run on by its speed in between; a full pool refuses a drop before its sea height and predicted end are worked out: the CPU's
  spray landed on `Waves->Height`, the same long waves), or after 0.15 s inside one of the hulls of the boats within 80 m
  of the camera (`SP_InsideHull`).
- **Draw**: `StepCS` writes each drop's quad into `GpuSprayMap` (RGBA32F, 768 x slots/256): (centre cm from the anchor,
  alpha), (half the quad along X in cm, grain), (half along Y in cm, seed); a dead drop's axes are zero. The quad is
  `SprayQuadFor`'s (`SP_QuadFor`: size by kind and life, the 1/60 s smear, far drops as mist with the same ink) turned to
  the camera and stretched along its motion across the view (`SP_QuadAxisX`), with `-SailingSpumeAlpha=` and
  `-SailingMistAlpha=` applied. `M_SprayGpu` is `M_Spray`'s look (`SPRAY_CODE`, the forward glow, the up-leaning normal,
  `Fine` on Ultra, `UpNormal` 0 with `-SailingClassicSprayLight`); its WPO reads the three texels by the quad's slot (UV1.x)
  and corner (UV0). Every vertex of the mesh sits at its anchor; two loose vertices span 150 m for its bounds.

## Differences from the CPU spray

- The aboard test is a plain shape of `CrewInsideBoat`'s hull test (`GpuSpray::HullBoxFor`): between her stern, widest
  station and bow; inside the deck's half beam (straight-ish aft, falling away forward as a fitted power of the distance:
  `Shape`); under her sheer; over her deepest keel line. A cockpit well is inside (the CPU let spray into the well; here
  drops landing in it end there and count as deck hits), a cabin trunk over the sheer is not. Checked by
  `GpuWaveChecks::SprayHull`: J/22, Hobie 16 and the frigate agree with the hull's own surfaces at 94-95% of points over
  her whole box, never wrong 0.25 m (a fifth of a slim hull's half beam) inside or outside.
- Landing reads the sea grid by bilinear interpolation (2.5 m nodes); outside the grid (past ~59 m from the camera) drops
  only end by age. The crests' spray starts within 60 m of the camera.
- The camera, wind and anchor are the frame's; the GPU draws the drops one step on from where the CPU would have drawn
  them (it steps, then draws, in the same pass: as the CPU did).
- `-SailingSprayOnly=` and `-SailingDebugSprayLog`'s per-kind counts see only the CPU's pool; the log adds a line for the
  GPU pool's held slots.
- One draw for all the slots (no per-quad sort), as the ISM's.

## Checks

- `scripts/gpu-water-check.sh` (standalone, no Unreal): `SprayFly` (drops, sheet, mist, spume 1.5 s at 60 fps in float vs
  the CPU's loop in double: within 2e-5 m) and `SprayHull` (above).
- `SailingSim.Visual.GpuWater.SprayFly`, `.SprayHull`; `SailingSim.Visual.GpuSpray.QuadMatchesCpu` (`SP_QuadFor` vs
  `AWaterSurface::SprayQuadFor` over every kind, life, distance, smear and rise: within 1e-4) and `.Pool` (slots, shares,
  `PredictEnd`).
- `SailingSpray.usf` and `M_SprayGpu`'s custom nodes compile with DXC 1.8 (cs/vs/ps 6.0) in the cloud; the Mac's Metal
  compile is the real one.

## Asks for the Mac and PC

1. Build (both), `MATERIALS_ONLY=build_spray_gpu` on the Mac (new `M_SprayGpu.uasset`; Bean's push line and label).
2. Tests: `SailingSim.Visual.GpuSpray`, `SailingSim.Visual.GpuWater`, `SailingSim.Smoke`.
3. Stills with `-SailingGpuSpray` against without, same seed and time: J/22 beating in 20 kn (bow sheets, slams), Gulf
   gale 35 kn (crest spray, spume, driving spray onto the deck; the deck's wet rings still come), `-SailingDebugSpray`
   fountain, Ultra close-up (fine spray). Look for: quads where the CPU had none, missing spray inside 25 m, spray hanging
   in a cabin, a frozen quad (a stale texture).
4. Cost: High and Ultra, the storm view and a 25 kn boat view, switch on vs off (`water_cpu_ms` and GPU slices).

# GPU water

[Post-launch large-hull experiment](large-hulls.md) covers the opt-in ship grid, foam and pixel cut.

## Original implementation

Bean's Dec 4 decision moved GPU water to the Jan 15 update. This is the first of its pull requests. It moves the
short-wave FFT (`FWaveDetail`'s four cascades) from the CPU workers to compute shaders that run every frame, so the
short waves are made at the frame's own time: no 30 Hz steps, no blend between two steps, no half-float pack and no
texture upload.

Part 2 does the same for the wake grid (`FWakeGrid`'s solver): stepped on the GPU at each frame's own time, so the water
draws this frame's wake with no 30 Hz steps, no blend of two and no upload.

Part 3 is the hull flow (V5 of the water plan; phases 4 and 5 of the bow wave plan): bubbles under the wake, waterline
foam on the nearest other boats, and on High and Ultra a fine wake grid at the hull with a dense patch of water mesh to
show it. It runs only with the GPU wake.

It is **off by default**. `-SailingGpuWater` (or the console variable `sailing.GpuWater 1`) turns both on;
`-SailingGpuWater=0` keeps the CPU path. `-SailingCpuWake` keeps the CPU wake with the GPU short waves (to compare the two
halves). Nothing else changes when it is off.

## What runs where

| Step | Before (CPU) | With `-SailingGpuWater` |
|---|---|---|
| Chop, long chop, ripple, capillary FFTs | workers, 30 Hz, blended | `SpectrumCS` + `FftCS` (rows, columns) every frame |
| DetailA (H, Dx, Dy, JCap), DetailB (slopes, squared slopes) | packed to half floats, mips on CPU, uploaded | `AssembleChopCS`, `BlurCS` x2, `CapJCS`, `MipCS` into render targets |
| DetailC (fold table) | CPU | `CapJCS` (same `CapTableEntry`) |
| DetailD/E (long chop), RippleB, CapillaryB | CPU upload | `AssembleLongCS`, `AssembleSlopesCS` |
| Cap thresholds, foam grid | CPU (chop + long chop only) | unchanged: still CPU, ripple and capillary skipped |

The render targets are RGBA16F with UAVs, wrap addressing and full mip chains; they are bound to the same
`M_WaterV4` parameters as the CPU textures (all `LINEAR_COLOR` samplers), so **the material does not change** in this
part. `make_materials.py` is not touched.

### Float time

The GPU works in float. Each cascade's modes are packed (`FWaveDetail::PackModes`) with h0 already turned to a base
time `AWaterSurface::GpuModesBase(T)` (the minute at or before T) in double, so the shader's phase is omega x (T - base),
under 90 s. A worker repacks once a minute (and when the sea or the tier changes). The error this leaves is under one
half-float step (`LongClock` check).

### Files

- `Shaders/Private/SailingWaveFFTCommon.ush`: every piece of arithmetic (mode terms, butterflies, assembly, blur
  normalisation, cap Jacobian, fold table entry, bilinear, mip average). The C++ includes the same file through
  `HlslShim.h`, so the cloud tests run the shader's own code.
- `Shaders/Private/SailingWaveFFT.usf`: the compute entry points.
- `Source/SailingShaders/{Public,Private}/SailingWaveFFT.*`: the RDG passes (`SailingWaveFFTRender`).
- `Source/SailingPhysics/.../GpuWaveReference.*`: the CPU reference of the GPU pipeline; `GpuWaveChecks.*` the checks.
- `AWaterSurface`: `BindGpuDetailMaps`, `PackGpuModes`, `UpdateGpuDetail`, `UpdateGpuDetailCheck`.

## Checks

`scripts/gpu-water-check.sh` (standalone, a few seconds) and `SailingSim.Visual.GpuWater.*` run the same checks:

| Check | Holds | Cloud result |
|---|---|---|
| MatchesCpu | GPU arithmetic = `FWaveDetail::Evaluate` on every field | 3.6e-5 relative |
| LongClock | 90 s from the base time, float phase | 2.0e-4 (limit 4.9e-4, one half-float step) |
| CapJacobian | blurred Jacobian = CPU W8 caps | 1.7e-6 |
| FoldTable | DetailC entries = CPU table | 4.1e-5 |
| Mips | mip chain = CPU mips | 1.3e-7 |
| RoundTrip | FFT forward/back at 64, 256, 512 | 1.4e-6 |
| ModesBase | base time is the minute and phase stays under 90 s | (Unreal test) |

`-SailingGpuWaterCheck` reads DetailA's first row back from the GPU every 2 s and logs `GPU water check at ...` with
the largest difference from the CPU's evaluation at the same time. That is the on-device proof that the shaders match.

## What the Mac and the PC must check (never compiled in the cloud)

1. Build (clang, MSVC) and the shader compile (Metal, D3D12). Watch: typed UAV stores to RGBA16F on Metal, the render
   target's mips as UAVs, `IMPLEMENT_GLOBAL_SHADER` names.
2. `scripts/gpu-water-check.sh` and `scripts/test.sh SailingSim.Visual.GpuWater`.
3. `scripts/run-game.sh 30 -SailingGpuWater -SailingGpuWaterCheck` at 12 and 25 kn, High and Ultra: the log's
   difference under 1e-3 m, and stills beside the CPU path (should look the same, minus the step blend).
4. The water gate with and without `-SailingGpuWater`: GPU ms (water slice) and CPU (`water_cpu_ms` should fall).

## Part 2: the wake grid

| Step | Before (CPU worker, 30 Hz) | With `-SailingGpuWater` (every frame) |
|---|---|---|
| Hull draft, stir, mid-stir per cell | `StepOnce`'s first loop | CPU, same code (`FWakeGrid::StampCell`), only inside the hulls' reach box; sent as a list of cells (`GpuStamp`) |
| Near stir, Froude per cell | same loop | GPU from a list of hulls (`GpuHullTerms`, `SW_WakeNear`) |
| Pressure, forward FFT, exact mode step, inverse FFTs | worker FFTs | `PressureCS`, `FftCS` (shared with part 1), `ModeCS`, `FftCS` x2 |
| Fold, height, velocity, foam, slick | worker loops | `UpdateCS`, `SlickCS` (writes the water's `WakeGrid` map on the frame's last step) |
| Grid follows the boat, kicks | `Follow`, `ApplyKicks` | `FollowCorner` on the CPU, `ShiftCS`, `KickCS` |
| Upload, three-texture ring, blend clock | yes | none: one render target bound as `WakeGrid` and `WakeGridPrev`, `WakeBlend` 1 |
| Bow curl heights, foam grid's wake channel | the uploaded frame | read back from the GPU (one copy in flight, a few frames late) |

A frame's time is cut into steps of at most 1/30 s (capped at four, as before). The modes are solved exactly over any step
(`WakeExactSteps`), and stepping at jittery 45-75 fps gives the same wake as 30 Hz within 0.7% RMS (`WakeFrameTime`).

Files: `Shaders/Private/SailingWakeCommon.ush` (the arithmetic, shared with `GpuWakeReference.cpp`),
`Shaders/Private/SailingWake.usf`, `Source/SailingShaders/{Public,Private}/SailingWake.*`, `AWaterSurface::UpdateGpuWake`,
`SwitchGpuWake`, `PollGpuWakeReadback`, `GatherWakeHulls` (the old hull loop, now shared).

Wake checks (standalone and `SailingSim.Visual.GpuWater.Wake*`):

| Check | Holds | Cloud result |
|---|---|---|
| WakeExactSteps | one 4/30 s step = two = four | 1.5e-5 of the height |
| WakeKelvin | a hull-sized patch at 1.5 m/s leaves its highest waves 15-24 deg off the track | 18.3 deg (Kelvin 19.5) |
| WakeFrameTime | frame-time steps vs 30 Hz | 0.7% RMS height, 0.6% foam |
| GpuWake.MatchesWakeGrid (Unreal) | the GPU's arithmetic vs `FWakeGrid` itself, J/22 at 6 kn heeled, a kick, a grid move, 30 Hz and frame times | heights 0.4e-3 to 0.9e-3 of the largest, fold 9e-5, slick 7e-7, foam identical (run in the cloud against FWakeGrid compiled with a stand-in for Unreal's containers) |

Part 2 checks on the Mac and PC, beside part 1's: wake stills with and without `-SailingGpuWater` (J/22 at 6 kn from the
chase view and from above: same wake, no judder), the frigate (long grid) and a capsize (kicks), `-SailingCpuWake` for a
mixed run, and the water gate's `water_cpu_ms` (the wake worker should be gone). Risks: the readback copies the whole
state (1 MB on High, 4 MB on Ultra) each time one arrives; the stamp now runs on the game thread's workers (inside the
hulls' box only).

## Part 3: hull flow and bubbles

On with the GPU wake (`sailing.HullFlow 1`, the default; `-SailingNoHullFlow` or `sailing.HullFlow 0` compares). All the
numbers are in `Source/SailingPhysics/Public/HullFlow.h`; `M_WaterV4` mirrors `FineWeight`, `RingDrop` and
`BubblesFromSlick` (held to them by an offline HLSL-as-C++ run: within 6e-6).

**The fine hull grid (High and Ultra).** A second wake grid on the same GPU solver, a few centimetres a cell, around the
player's boat: High 256 cells of 6 cm (15.4 m round a J/22), Ultra 512 of 4 cm (20.5 m). A longer boat gets a coarser
cell, so the grid holds her and 4 m round her (a 12.8 m cat: 8.2 cm on High); past 12 cm, or half the main grid's cell,
it stays off (the frigate). It follows her within 2% of its size (a shift every few frames, `FWakeGrid::FollowShare`), so
she never nears its edge. Its stamp is `FWakeGrid::GpuStamp` at its own cells, so her stem, cushion and split are
pressed in at 6 cm instead of 25 cm. The water draws it instead of the main grid inside its rect, blended over a metre
inside its sponge. It needs no new texture: the GPU wake never blends two steps, so `WakeGridPrev` is free. `WakeBlend`
2 is the fine mode, with `WakeGridPrev` the fine grid and `WakeGridRectPrev` its rect.

**The dense patch.** A square of water mesh over the fine grid: High at most 96 quads a side at 15 cm or more (88 at
0.15 m = 13.2 m for a J/22, about 15,500 triangles), Ultra at most 192 at 10 cm (188 = 18.8 m, about 71,000). It has the
same material, so it gets the same waves, hull clip and everything else. The camera's rings drop 3 m out of its way
beneath it (`HullPatch`, `RingDrop`). Each ring knows its spacing from its custom primitive data 0 (the patch carries
-1), so nothing drops within one ring cell of the patch's edge, and the ring's sloping triangles lie under the patch. A
ring as coarse as a quarter of the patch (seen from far off) is not dropped. The patch sits on the fine grid's centre,
snapped to two spacings so its vertices don't swim.

**Bubbles.** On the fine grid the slick's channel holds bubbles instead (`SW_WakeBubbles`). They are born where the water
is white (the bow wave's spilling crest drives air under) and under a stirring hull (her trail), last 8 s (the foam 4 s)
and spread slowly. The main grid's bubbles come from its slick: the freshest of her stirred lane. `SUN_GLOW_CODE` lights
them as a pale patch of the water body's own colour (turquoise offshore, paler khaki on the lake), brighter looking into
the sun, never through foam. `SunGlow.z` is the strength (`-SailingWakeBubbles=<f>` for stills).

**Waterline foam for other boats.** The nearest four other boats in the main grid (`HullFlow::kLapBoats`; a catamaran's
hulls count as one boat) lay foam in the cells just outside their draft: 0.3 at rest up to 0.75 at 3 m/s
(`HullFlow::LapFor`). These are the hull terms' third value (`SW_WakeLap`). The player's boat keeps `FHullClipMap`'s
own waterline foam.

Checks (standalone and `SailingSim.Visual.GpuWater.*`):

| Check | Holds | Cloud result |
|---|---|---|
| WakeBubbles | behind a patch at 2.6 m/s, bubbles over 0.2 reach 2 m or more further astern than foam and cover more; 6 s after she has gone, 0.1 to 0.75 of them is left | 23.2 m vs 18.4 m; 1480 cells vs 1130; 0.62 left |
| WakeLap | Lap 0.5: foam 0.5 on every waterline cell, nothing added under her or a metre off; Lap 0: none | 12 cells at 0.500; none added |
| WakeFineGrid | 6.25 cm grid following the patch (43 moves) vs the 25 cm grid, averaged onto the main cells where the fine grid is drawn alone | correlation 0.990; slope RMS 0.107 vs 0.070; crest 0.193 vs 0.134 m |
| HullFlowLayout | J/22, Hobie 16, a 12.8 m cat held with a metre to spare each end on High and Ultra; patch edge out of the sponge; frigate off; ring drop and fine weight | as the table above |

What the Mac and PC must check for part 3:

1. Rebuild M_WaterV4 (`MATERIALS_ONLY=build_water_v4`): `MaterialExpressionCustomPrimitiveData` in the WPO, and the
   new `WakeBubble` output.
2. Stills with `-SailingGpuWater` and with `-SailingNoHullFlow`: J/22 at 3 and 6 kn, from the lee bow close, low abeam,
   chase, helm, and above. Look for a seam at the patch's edge and the rings showing through it (the camera far
   astern, then close), the bow's split, and the bubbly lane.
3. An AI fleet nearby (`-SailingTraffic=1`): waterline foam on the four nearest.
4. The water gate with and without `-SailingNoHullFlow` on High and Ultra: the fine grid's GPU time (a 256² solve per
   frame, two inverse transforms) and the patch's triangles.

Risks: the patch and the ring under it near its edge may z-fight where the ring isn't dropped yet (one ring cell). If
it shows, lift the patch's outer band a centimetre. `FWakeGrid::Init` gives the fine grid the CPU solver's arrays it
never uses (14 MB on Ultra). When `#904` (foam memory, O4 bubble glow) merges first, fold `WakeBubble` into its
`Bubble` (max) as well, so the albedo turns turquoise under the wake too.

## Main merged Dec 11: frigate teeth and bow wave 4 on the GPU wake

Main (0b60239, with #922 frigate teeth and #899 bow wave 4) was merged in for a Dec 18 try, still off by default. The GPU
wake now does what `FWakeGrid::StepOnce` does on main:

- `FWakeGrid::StampCell` returns every per-cell term (`FCellStamp`), and `StepOnce` and `GpuStamp` both use it. The GPU
  stamp is two float4 a cell: (draft, stir, mid-stir, push), then (tunnel, lane stamp, 0, 0). The stamp and state
  buffers on the GPU are two layers of N^2 (`SailingWake.usf`'s header); the state's second layer is (lane foam, fill).
- Frigate teeth: `PressureCS` presses the push (a fitted hull's scaled section) and writes the fill; the output's height
  is `SW_WakeDrawnHeight` (= `FWakeGrid::DrawnHeight`); the lane is stamped, laid and decays over `LaneLifeFor`; the
  surface is held to `max(nearby hulls' MaxHeight, StateLimit)`. Switches come from `AWaterSurface::ApplyWakeSwitches`
  (the CPU step's own), so `sailing.WakeFit`, `-SailingClassicWakePush`, `-SailingNoWakeFill` and
  `-SailingWakeFitHead=` act the same with `-SailingGpuWater`.
- Bow wave 4: each hull's spill point (`BowFoamFroude`, `HullTerms.w`) and height limit (`MaxHeight`, `HullPlace.w`),
  and the tunnel between a multihull's hulls.

`SailingSim.Visual.GpuWake.MatchesWakeGrid` now runs the J/22, the frigate (fitted, fill 0.44 m, lane 1.0) and the
Hobie 16 (tunnel 1.0) against the CPU grid at 30 Hz and at frame times. In the cloud (shim build of WakeGrid.cpp against
FGpuWakeReference), heights agree to 1.2e-3 of the largest or better, drawn heights the same, fold 7e-5, slick 1e-6, foam
in every cell.

## Risks (part 1)

- Mip generation on a UAV render target can differ per RHI; `MipCS` writes each level itself, so `bAutoGenerateMips`
  is only there to allocate the chain.
- The first frame after a new sea packs the modes on the game thread (once).
- The foam grid and cap thresholds still need the CPU's chop; moving them is part 2 (read back the cap samples).

## Next parts

4. GPU spray (V6), with its Niagara asset made on the Mac by script, after the ocean gale pack (#898) merges. It replaces
   the per-drop CPU spray (bow, slam, wall, drips) behind its own switch, keeps a deck-hit count (`GetDeckSprayHits`,
   the deck's wetness), and keeps `-SailingClassicGaleSpray`'s meaning if the smoke streamers move too.

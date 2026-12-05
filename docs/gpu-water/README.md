# GPU water: the short waves and the wake on the GPU (Jan 15 update)

Bean's Dec 4 decision moved GPU water to the Jan 15 update. This is the first of its pull requests. It moves the
short-wave FFT (`FWaveDetail`'s four cascades) from the CPU workers to compute shaders that run every frame, so the
short waves are made at the frame's own time: no 30 Hz steps, no blend between two steps, no half-float pack and no
texture upload.

Part 2 does the same for the wake grid (`FWakeGrid`'s solver): stepped on the GPU at each frame's own time, so the water
draws this frame's wake with no 30 Hz steps, no blend of two and no upload.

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

## Risks (part 1)

- Mip generation on a UAV render target can differ per RHI; `MipCS` writes each level itself, so `bAutoGenerateMips`
  is only there to allocate the chain.
- The first frame after a new sea packs the modes on the game thread (once).
- The foam grid and cap thresholds still need the CPU's chop; moving them is part 2 (read back the cap samples).

## Next parts

3. Hull flow and bubbles (V5).
4. GPU spray (V6), with its Niagara asset made on the Mac by script.

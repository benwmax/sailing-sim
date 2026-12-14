# Windows DX12 GPU hull-patch previous transform

**W01-03 · Windows implementation review · December 14, 2026**

Game source `ce0d6b522` is based on the tested candidate `6fcd2ea1f`. The prototype keeps an existing motion-vector simulation hold across ring and patch placement on eligible opt-in frames. At the first compensated patch move of each hold, a render-command fence waits for Unreal to publish the accepted cvar enable before the scene reads the submitted transform. The existing `ECVF_SetByCode` priority, camera-jump guard and `EndPlay` release still apply. The patch remains opt-in and touches water rendering only.

## Packaged 4K chase

Win64 Development, UE 5.8.4 CL 58902052, RTX 4090 with D3D12 SM6, 3840 × 2160 at 100%, real-time clocks. The test reuses the J/22 chase/helm sequence at Lake Ray Hubbard from the baseline, including steady pursuit, rotation, rapid reversals, zoom with rotation and 24 camera cuts per run. Each run was unrecorded and used ordinary motion-vector switch ownership. The disposable diagnostic wrapped the actual lookup in `FScene::UpdatePrimitiveTransformInternal<UPrimitiveComponent>` and compared nonempty results with the submitted location, rotation and scale. The game module and executable hook lived outside the source branch. [Baseline and diagnostic method](https://github.com/benwmax/sailing-sim/blob/b096bfbb4/docs/water-improvements/benchmarks/pc-packaged-lookup/README.md)

| Quality | Original ordinary misses / lookups | Fresh ordinary replay | Prototype misses / lookups | Patch-only after a quiet tick | Guarded lookups empty / total |
|---|---:|---:|---:|---:|---:|
| High | 540/1,061 | 157/349 | 0/1,055 | 0/362 | 7/7 |
| Ultra | 471/1,031 | 154/342 | 0/1,037 | 0/306 | 4/4 |

The prototype had 0 submissions without an observed call and 0 returned transforms that differed from the submitted transform. The cut-window counts are in the comparison CSV. Lookup outcomes measure availability of the correction in this workload. Visible smear incidence and displayed pacing require separate capture.

## Frame timing

Each entry is the benchmark p99 frame time in ms. The first recorded High process of each series had lower throughput than subsequent warm High runs. The fresh replays used an isolated copy of the original diagnostic executable and cooked package. Frame timing can include run-to-run scheduling and cache variation.

| Quality | Original ordinary | Fresh replay | Prototype |
|---|---:|---:|---:|
| High | 28.2, 16.85, 18.36 | 27.23 | 34.9, 21.11, 20.84 |
| Ultra | 30.34, 29.97, 29.95 | 29.83 | 33.36, 31.34, 31.21 |

The first patch move of a hold can block the game thread on the render thread. In the two faster High runs, the median trace interval after the first compensated patch move following a quiet or guarded tick rose from 13.80–14.06 ms to 19.03–19.21 ms. The median after subsequent compensated moves was 14.08–14.42 ms in the baseline and 14.35–14.41 ms in the prototype. This grouping measures total frame intervals and approximates fence exposure from placement records. The timing regression makes this a review prototype. [Run manifest](manifest.csv) · [Per-phase, cut-window and quiet-tick counts](comparison.csv)

## Lifecycle and review limits

One separate High run started GPU water through the console so it could switch to CPU water and back at runtime. It exercised the water clock hold and resume used by photo mode, a 64 m origin rebase, the GPU/CPU round trip, and `sailing.RingSnapCalm` off and on. There were 0/310 eligible misses across that pass. Windows within two frames of lifecycle transitions may include either state because the pawn and water actor tick separately.

| Exercise | Observation |
|---|---|
| Water clock held | 0 submissions during the hold interval |
| 64 m rebase | Guard triggered on 1 tick within two frames of the rebase, with 0 guarded patch lookups |
| GPU to CPU and back | 0 submissions while CPU water was active. The first resumed patch lookup returned its transform before the ring-snap toggle. |
| Ring snap correction off and on | 0 submissions while off, then 171 eligible lookups after re-enabling |
| Console priority | Explicit `r.MotionVectorSimulation 0` produced 357/357 expected empty eligible lookups. EndPlay reported value 0 and retained console priority `0x10000000` versus ordinary code priority `0x0e000000`. |
| Teardown | EndPlay reported the local hold released (`held=0`) and the ordinary switch value 0. All prototype processes exited normally. |

`HL` used a command-line GPU water override, which took precedence over the runtime GPU toggle. The lifecycle table uses `HGL`, the rerun with console-controlled GPU water. `HL` adds a second water hold, rebase and ring-snap-toggle observation.


Raw traces, run arguments, logs, build output and the probe source are in `D:/dev/water-w01-03` on the test PC. The earlier controlled editor comparison links an empty lookup to near-water smear. A matched visual retake, displayed-frame timing, true engine pause, live quality changes and Metal validation remain open. This assignment leaves the Mac CPU-water and profiler stall investigations with their respective owners. [Controlled Windows editor comparison](https://github.com/benwmax/sailing-sim/blob/b096bfbb4/docs/water-improvements/benchmarks/pc-715676/renderer-lookup.md)

# Windows DX12 hull-patch readiness polling

**W01-03 · Follow-up for Claude · December 14, 2026**

The Windows prototype at `15d1b2ea7` replaces the game-thread `Wait()` in the first prototype with a readiness poll. An eligible move requests the existing `r.MotionVectorSimulation` hold and starts a render-command fence. While the enable is in flight, the mesh and its ring cutout stay at their preceding placement. Subsequent ticks recompute the target and recheck the 8 m camera guard. The first ready tick submits the actual target as the previous transform immediately before moving. If the camera guard triggers or the patch stops needing a move, the ordinary release path applies. The hold can span pending ticks. The GPU hull correction stays opt-in, uses the same cvar priority and releases at EndPlay. [First prototype and baseline](https://github.com/benwmax/sailing-sim/blob/11c5cb754/docs/water-improvements/benchmarks/w01-03-windows-prototype/README.md)

## Direct fence cost

The fenced control brackets `FRenderCommandFence::Wait()` with `FPlatformTime::Seconds()`. It records each wait in the same per-frame probe as the renderer lookups. Frame intervals and fence-wait durations are separate measurements. Time totals cover the 60 seconds of chase after warmup in each run.

| Run | Quality | Waits | Median (ms) | p95 (ms) | Maximum (ms) | Total (s) |
|---|---|---:|---:|---:|---:|---:|
| H1F | High | 247 | 15.469 | 21.0 | 24.629 | 3.820 |
| H2F | High | 274 | 10.115 | 12.17 | 16.214 | 2.742 |
| U1F | Ultra | 220 | 18.726 | 22.227 | 26.002 | 3.999 |
| U2F | Ultra | 222 | 18.464 | 22.029 | 40.658 | 4.133 |

## Renderer lookup and overall timing

Win64 Development on UE 5.8.4 CL 58902052, RTX 4090, D3D12 SM6, 3840 × 2160 at 100%, real-time game clocks. All runs reused the cooked package for candidate `6fcd2ea1f`. All ordinary runs used the same J/22 chase at Lake Ray Hubbard with steady pursuit, rotation, reversals, zoom and 24 chase/helm cut commands. The diagnostic wrapper checks the original UE renderer lookup for the actual submitted transform, including its location, rotation and scale. The phase traces and scene instrumentation remain in the disposable build. The timing comparisons were unrecorded.

| Quality | Original ordinary misses / lookups | Fresh ordinary replay | Fenced control | Readiness polling | Polling guarded lookups empty / total |
|---|---:|---:|---:|---:|---:|
| High | 540/1,061 | 189/355 | 0/705 | 0/1,051 | 16/16 |
| Ultra | 471/1,031 | 158/345 | 0/683 | 0/1,018 | 18/18 |

The polling runs had zero wrong transforms and zero submitted overrides without an observed call. Benchmark frame-time p99 was measured separately from the fence.

| Quality | Original ordinary p99 (ms) | Fresh replay | Fenced control | Readiness polling |
|---|---:|---:|---:|---:|
| High | 28.2, 16.85, 18.36 | 17.26 | 34.09, 20.52 | 28.05, 18.29, 17.26 |
| Ultra | 30.34, 29.97, 29.95 | 27.6 | 32.85, 32.24 | 27.54, 29.29, 30.22 |

## Patch placement latency

The polling implementation has zero fence waits. A deferral episode is a consecutive run of ticks that leave the patch and cutout in place because the fence is still pending. The distance column measures the requested patch offset from its current mesh location. The next tick can submit a move or re-evaluate which placement is needed.

| Quality | Deferred ticks | Episodes | Episodes followed by submission | Episodes followed by camera guard | Longest (ticks) | Largest deferred offset (m) |
|---|---:|---:|---:|---:|---:|---:|
| High | 788 | 786 | 776 | 10 | 2 | 64.501 |
| Ultra | 666 | 666 | 656 | 10 | 1 | 0.671 |

## Lifecycle and review limits

The lifecycle pass recovered 306 eligible transforms with zero misses. The guard triggered on 1 tick within two frames of the 64 m rebase. The guarded lookup returned an empty optional, as expected. CPU water, the water-clock hold and `sailing.RingSnapCalm 0` each produced zero submissions and zero deferrals in their measured intervals. Lookup coverage resumed when GPU water returned and again after ring-snap correction was re-enabled. The higher-priority console setting `r.MotionVectorSimulation 0` prevented all 355 eligible lookups from receiving the override and produced zero deferrals. With the patch correction opt-in absent, the visible patch made 360 tracked moves with zero submissions and zero deferrals. EndPlay reported a released hold and preserved ordinary and console switch priorities.

The polling p99 landed at 17.26–18.29 ms in the faster High runs and 28.05 ms in the slower first High run, close to the corresponding ordinary runs. Ultra was 27.54–30.22 ms, compared with 27.60 ms in the fresh ordinary replay and 29.95–30.34 ms in the original runs. Every polling p99 was below the comparable fenced result. The benchmark captures elapsed engine frames on one PC. Displayed pacing and visible water behavior require synchronized footage.

Across the six ordinary polling runs, the per-run p95 offset on deferred ticks was 0.60 m. Two High episodes lasted two ticks. The three offsets near 64.5 m occurred around demo respawns in High, one per run. Each was followed by a camera-guarded tick that moved the patch without an override. The 64.5 m cases are important for a matched visual pass alongside steady wake placement and the scripted cuts.

The Win64 Development source also built successfully with the lookup probe removed. The source stays on a review branch. A matched near-water retake, true engine pause, live quality rebuilds and Metal validation remain open.

Raw probes, arguments, build logs and disposable instrumentation are under `D:/dev/water-w01-03-nonblocking` on the test PC. [Timing and deferral manifest](timings.csv) · [Lookup counts by run, phase and cut window](lookups.csv)

# Game-thread traces: main 83aa7652 (Nov 25) vs 806d5bb7 (PC, Dec 1 2026, 03:26 to 03:43 local)

**Why:** the overnight soaks on 806d5bb7 had the game thread at 11.7 ms on the lake (9.8 on the Nov 25 83aa7652 soak) and 15.1 ms on Galveston (13.9 on Nov 27).

## Method

**Packages:**
- `Windows-main-83aa7652`: packaged fresh, since the Nov 25 package was gone. Worktree `pr852-30b9ea2f` moved clean to 83aa7652, Development, warmed.
- `Windows-main-806d5bb7`: the soaks' package.

**Runs:**
- The soaks' lake view: launch 1, demo, 15:00, 3840x2160 Ultra at 100%, crew off, `-SailingNoGpuSlices`.
- `-SailingBench=160 -trace=cpu,frame -statnamedevents`.
- Alternated: 83aa7652, 806d5bb7, 83aa7652, 806d5bb7.
- Bean's Saved was restored after each run (7B5CA7BE).
- The traces were 0.9 to 0.95 GB each. They stay on the PC in `Artifacts\bench\gtt\traces`.

**Export:**
- `UnrealInsights -NoUI -AutoQuit`: `TimingInsights.ExportTimingEvents` for `FEngineLoop::Tick`, then `ExportTimerStatistics` for GameThread and `RenderThread*`.
- Each covers the run's last 150 s, which skips the load and warm-up. That's 8,184 to 8,310 frames per run.
- Per-run exports are in `raw/`.

**Tables:**
- `GameThread-self-ms-per-frame.csv` and `RenderThread-self-ms-per-frame.csv` have every scope's self (exclusive) and inclusive time in ms per frame, and its calls per frame.
- Each value is summed over both runs of a build and divided by both runs' frames.

## Bench results of the traced runs

| Run | fps | p99 ms | max ms |
|---|---|---|---|
| 83aa7652 r1 | 51.2 | 23.41 | 36.9 |
| 806d5bb7 r1 | 50.6 | 23.83 | 39.9 |
| 83aa7652 r2 | 50.9 | 23.80 | 37.1 |
| 806d5bb7 r2 | 50.5 | 23.92 | 35.2 |

- With the trace on, both builds are near 51 fps, 0.5 fps apart.
- The frame is set by the render thread and GPU, not the game thread. The game thread idles 6.9 to 8.1 ms a frame.
- Tracing costs some frame rate, so these runs can't be set against the untraced soaks (83aa7652 53.7 fps on Nov 25, 806d5bb7 51.3 last night). Traced side by side, the code accounts for only about 0.5 fps of that 2.4. An untraced A/B on the same lake view would size the rest.

## Game thread: busy time up 1.36 ms per frame

| Per frame | 83aa7652 | 806d5bb7 | Delta |
|---|---|---|---|
| Frame | 19.70 ms | 19.93 ms | +0.23 |
| Idle ("Game thread idle time") | 8.05 | 6.93 | -1.13 |
| Busy | 11.65 | 13.00 | **+1.36** |

**Top game-thread scopes by self time on 806d5bb7** (ms per frame):

| Scope | 83aa7652 | 806d5bb7 | Delta |
|---|---|---|---|
| Sailing_Water | 0.875 | 1.404 | **+0.529** |
| Sailing_RigLines | 1.266 | 1.282 | +0.015 |
| Sailing_TrafficBoatStep | (unnamed) | 1.180 | see below |
| UpdateSection GT | 0.774 | 0.804 | +0.030 |
| Sailing_SailClothRender | (unnamed) | 0.736 | see below |
| ParallelFor.Wait | 0.635 | 0.677 | +0.042 |
| Sailing_WindMapRows | (unnamed) | 0.552 | see below |
| FTaskBase::WaitImpl_StateChangeEvent_WaitFor | 0.480 | 0.496 | +0.016 |
| WildlifeActor | (absent) | 0.474 | **+0.474** |
| Sailing_WaterUploads | 0.434 | 0.410 | -0.025 |
| Sailing_BoatVisuals | 0.187 | 0.398 | **+0.211** |
| Sailing_Crew | 0.266 | 0.294 | +0.028 |
| ISM BatchUpdateInstancesTransform | 0.211 | 0.233 | +0.022 |

### Reading the deltas

**Renamed, not new: about +0.04 ms.**
- 806d5bb7 has three named scopes that 83aa7652 doesn't: `Sailing_TrafficBoatStep` (1.180), `Sailing_SailClothRender` (0.736) and `Sailing_WindMapRows` (0.552), 2.468 ms together.
- 83aa7652 has the same amount as anonymous `ParallelFor Task` self time: 2.429 ms, against 0.003 on 806d5bb7.
- So that work was there on Nov 25, unlabelled inside the ParallelFor bodies, and is now named.

**The real increases: +1.21 ms of the +1.36.**
- **Sailing_Water +0.53 ms** (0.88 → 1.40), the same one call per frame. It's the biggest change in code that was already there.
- **WildlifeActor +0.47 ms.** It's new since 83aa7652: #834's birds came in on Nov 26.
- **Sailing_BoatVisuals +0.21 ms** (0.19 → 0.40), the same 4 calls per frame.
- The rest is small: wait scopes, UpdateSection GT, crew and ISM transform updates, each +0.02 to +0.04.

## Render thread: unchanged

- Self time is 19.55 vs 19.76 ms per frame. Most of it is `WaitForTasks` (5.9 ms on both).
- No scope moved more than 0.12 ms. The biggest is `UpdateTextureRegionsData`, at -0.12 ms (0.60 → 0.48).

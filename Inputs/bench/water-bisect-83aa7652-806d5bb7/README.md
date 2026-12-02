# Water cost bisect, main 83aa7652 to 806d5bb7 (PC, Dec 1 2026, 19:57 to 23:19 local)

**Target:** from the untraced A/B (`../ab-83aa7652-vs-806d5bb7/`), the water's game-thread time went 1.40 → 1.83 ms. That's bench.json's `water_cpu_ms`, the `Sailing_Water` scope; the traces put it at +0.53 ms. The GPU water slice went 1.51 → 1.80 ms (+0.29).

## Method

**Points:** main at each first-parent merge in the range that touches the water (WaterSurface, WakeGrid, make_materials.py), oldest first. I added fd58ea5f (#858), the last merge before #855, as a drift check over the non-water merges #852, #845, #853, #857 and #858.

**Packages:**
- New for this: `Windows-wb-<sha>` for #840, #837, #839, #842 and #855 (worktree `wbisect`).
- Reused (all Development): 2479e9cf, fd58ea5f, b0256925 and 806d5bb7.

**Runs:**
- The soaks' lake view: launch 1, demo, 15:00, 3840x2160 Ultra at 100%, crew off.
- `-SailingBench=300 -SailingBenchTrace`, GPU slices on.
- Each point ran beside a run of the base 83aa7652, in two rounds: 36 runs of 5 min.
- Bean's Saved was restored after every run (7B5CA7BE).

**Columns** (`runs.csv`, per-run `*.bench.json`):
- `water_cpu_ms`: Sailing_Water on the game thread.
- `gpu_water_ms`: the GPU water slice.
- game, render and GPU: per-frame trace means after the warm-up.

**The base was steady:** 83aa7652 over its 18 runs gave water_cpu 1.42-1.50 ms, GPU water 1.49-1.59 ms, 49.3-51.7 fps.

## Per point (each is main at that merge, so it includes everything before it), mean of r1 and r2

| Point | PR | water_cpu ms | step | GPU water ms | step | game ms | fps |
|---|---|---|---|---|---|---|---|
| base 83aa7652 | | 1.47 | | 1.54 | | 10.9 | 50.8 |
| 580e5270 | #840 frigate wood grain | 1.57 (1.45, 1.69) | +0.10 (noise: r1 = base) | 1.59 | +0.05 | 11.3 | 50.1 |
| 20f03152 | **#837** lake streaks, smooth wind maps, background wake solve | 1.49 | -0.08 | **1.72** | **+0.13** | 11.0 | 49.8 |
| 568cca9b | #839 bow wave 2 | 1.40 | -0.09 | 1.68 | -0.04 | 11.2 | 50.3 |
| 411258e1 | #842 frigate polish | 1.40 | 0.00 | 1.70 | +0.02 | 11.3 | 49.9 |
| 2479e9cf | **#843** bow wave 3: sharper wake crests, breaking bow crest | **2.02** (1.99, 2.05) | **+0.62** | 1.66 | -0.04 | **12.1** | 50.2 |
| fd58ea5f | #858 (drift check: #852, #845, #853, #857, #858) | 2.00 | -0.02 | 1.67 | +0.01 | 12.3 | 50.5 |
| 1f7c9243 | #855 fainter spray | 2.03 | +0.03 | 1.63 | -0.04 | 12.3 | 50.9 |
| b0256925 | #861 stern blotches, foam streaks | 2.16 (2.31, 2.02) | +0.13 (r1 outlier; r2 = #855) | 1.64 | +0.01 | 12.5 | 50.5 |
| 806d5bb7 | **#862** hashes without sine | 2.06 | -0.10 | **1.83** (1.77, 1.88) | **+0.19** | 12.5 | 50.3 |

## Who costs what

**Game thread, Sailing_Water +0.6 ms: #843 (Bow wave 3), alone.**
- water_cpu jumps 1.40 → 2.02 ms at 2479e9cf, in both rounds (1.99 and 2.05), and stays near 2.0-2.1 ms to 806d5bb7.
- The whole game thread rises with it: 11.3 → 12.1 ms.
- #843 adds 36 lines to `WakeGrid.cpp` and 40 to `WaterSurface.cpp` (sharper wake crests, breaking bow crest).
- No other point moves water_cpu by more than one run's noise.

**GPU water slice +0.29 ms: two steps.**
- **#862 (sine-free hash): +0.19 ms** (1.64 → 1.83, both rounds 1.77 and 1.88).
- **#837 (lake streaks, smooth wind maps): +0.13 ms** (1.59 → 1.72; rounds 1.80 and 1.63, so the noisier of the two).
- Together that's +0.32, which matches the A/B's +0.29.

**fps:** every point is 49.8-50.9 against the base's 50.8. The cumulative cost is about 0.5-1 fps on this view, inside the run-to-run spread of single points. As the A/B found, the frame follows the render thread and GPU, which barely moved. So #843's game-thread +0.6 ms is hidden on this PC, but would show on a game-thread-bound machine.

**The drift check (#858) moved nothing:** the non-water merges between #843 and #855 cost no water time.

**Run notes:**
- The bisect was paused twice at package-step boundaries, with no bench run lost: for the #863 stills and the #864 live rain frames. It resumed from its packages.
- `status.txt` has every run's line.

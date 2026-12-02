# Dec 4 tester-build canary: Shipping at origin/main 88ddd68a (PC, Dec 2 2026, 14:48-15:24 local)

**Not a tester build and not shared.** It's a dry run of the Friday path on today's main, to catch packaging or start-up trouble before Dec 4.

## Build and package (Friday-style, as `friday.ps1` does it)

**Tree:** new worktree `D:\dev\ss-fix-wt\main-88ddd68a` at origin/main 88ddd68a, LFS pulled, crew linked.

**Steps:**
- Editor build: **Succeeded, 0 errors.**
- Staged for the cook:
  - the version line "88ddd68a, Dec 2 2026 Dec 4 canary, Sentry off";
  - `[SailingSim.Slice] bSliceBuild=True`.
  - **Sentry was off:** no DSN staged.
- Full Shipping cook into `Packaged\Shipping-88ddd68a-canary`: **exit 0, 5 min.**
- The ini and the stamp were restored afterwards: `git status -- Config Content` is clean.
- **Zip:** `Packaged\ReadyAbout-88ddd68a-canary-Win64.zip`, 5.01 GB (4.66 GiB). Built with Windows' tar.exe like the Friday zips, with TESTER-GUIDE.md and a BUILD.md marked "NOT a tester build: not shared" inside. It stays on the PC.

## Smoke: the Shipping game, Lake launch 1, 1920x1080 Ultra

**Args:** `-SailingShippingSmoke -SailingWorld=Lake -SailingLaunch=1 -SailingBench=60`. Shipping keeps only those six Sailing args.

**Saved:** Bean's Saved was held aside and restored (7B5CA7BE). Each run had a fresh Saved, and only this build's processes were stopped (none were left).

| Run | Wall time | Bench | Crashes |
|---|---|---|---|
| warm (first launch) | 116 s | 72.9 fps, p99 20.1 ms | 0 |
| **smoke** | **78 s** | **95.6 fps, p99 16.9 ms, max 29.0 ms** (59.5 s, 5,690 frames) | 0 |

**Start-up:** the smoke's 78 s wall for a 3 s warm-up plus 60 s bench puts launch to the first measured frame at about **15 s**. The first launch took about 50 s longer: shader and PSO caches being built.

**Log:** Shipping writes no game log on this PC, so there's nothing to scan.
- Both runs exited 0 with no crash folders.
- The end frame looks normal (`smoke-end.webp`).

## 16-view Ultra bench: the canary's tree vs main 21527c55

**Setup:**
- `mainbench2.ps1`: Development packages, Ultra 1920x1080, ScreenPct 100, the 16 standard views once each.
- Canary first: `Windows-88ddd68a`, packaged fresh.
- Then 21527c55: `Windows-main-21527c55`, the overnight soak's package.
- Data: `ultra16-*.csv`.

| View | 21527c55 fps | 88ddd68a fps | Δ | p99 ms (base / canary) | GPU ms (base / canary) |
|---|---|---|---|---|---|
| beam8 | 71.5 | 70.5 | -1.0 | 19.2 / 18.6 | 6.66 / 6.98 |
| beat15 | 61.9 | 59.3 | -2.6 | 25.5 / 26.0 | 7.32 / 7.82 |
| storm | 58.7 | 57.6 | -1.1 | 27.5 / 27.0 | 8.08 / 8.68 |
| marina | 60.8 | 60.6 | -0.2 | 23.1 / 23.8 | 7.34 / 7.15 |
| coast-day | 61.6 | 60.2 | -1.4 | 22.9 / 25.7 | 7.81 / 7.78 |
| coast-night | 53.6 | 55.7 | +2.1 | 30.3 / 26.8 | 7.72 / 7.91 |
| gulf-sea | 56.8 | 55.3 | -1.5 | 26.1 / 27.0 | 6.51 / 6.97 |
| helm-eye | 59.6 | 57.9 | -1.7 | 23.5 / **29.4** | 7.49 / 7.95 |
| slip | 67.6 | 73.4 | +5.8 | 21.3 / 19.3 | 7.66 / 7.85 |
| bridge | 62.4 | 69.7 | +7.3 | 21.8 / 19.1 | 6.97 / 6.49 |
| crew | 57.7 | 58.6 | +0.9 | 22.7 / 20.6 | 8.24 / 8.30 |
| marina-night | 86.8 | 82.7 | -4.1 | 16.1 / 15.9 | 7.33 / 7.66 |
| far-coast | 63.9 | 66.1 | +2.2 | 25.6 / 21.3 | 6.71 / 6.83 |
| far-coast-night | 61.7 | 72.3 | +10.6 | 24.8 / 19.6 | 5.57 / 5.61 |
| marseille-port | 63.0 | 69.4 | +6.4 | 26.3 / 21.6 | 7.23 / 8.01 |
| stream-run | 59.8 | 66.5 | +6.7 | 27.0 / 21.9 | 8.78 / 8.20 |
| **mean** | **63.0** | **64.7** | **+1.8** | | |

**Reading:**
- **No view is below 55 fps on the canary.** The lowest is gulf-sea at 55.3 and coast-night at 55.7.
- On the mean, the canary is level with or slightly above 21527c55.
- **One run each, so single views move by run-to-run noise.** On Dec 1 the same view moved 2.5 fps between runs, and the big gains here (far-coast-night +10.6, bridge +7.3) are on views that swing with streaming and warm-up order.
- The **sailing views lean slightly slower** on the canary:
  - beat15 -2.6, helm-eye -1.7 (p99 29.4 ms), gulf-sea -1.5.
  - The GPU is +0.3-0.6 ms on most of them.
  - That fits the water and Moth/bird changes since 21527c55. An alternating rerun of those views would confirm it if it matters for Dec 4.

**Files:** `status.txt`, `smoke-bench.json`, `warm-bench.json`, `smoke-end.webp`, `ultra16-88ddd68a.csv`, `ultra16-21527c55.csv`.

## Rerun of the slower views: 3 rounds alternating (Dec 2, 15:47-16:14 local)

**Views:** the six that were more than 1 fps slower on the canary above: beat15, storm, coast-day, gulf-sea, helm-eye and marina-night.

**Method:**
- 88ddd68a and 21527c55 alternated, three rounds.
- `mainbench2 -Only <views>`, Ultra 1920x1080, ScreenPct 100, GPU slices on.
- The same two Development packages as above.
- Data: `sailing-views-rerun.csv`.

| View | 21527c55 fps (r1/r2/r3) | 88ddd68a fps (r1/r2/r3) | Mean Δ | GPU ms (base / canary) | p99 ms (base / canary) | GPU water ms |
|---|---|---|---|---|---|---|
| beat15 | 68.4 / 67.3 / 67.9 | 68.9 / 69.3 / 67.2 | **+0.6** | 7.55 / 7.60 | 19.5 / 20.0 | 0.62 / 0.64 |
| storm | 71.6 / 70.4 / 69.7 | 72.2 / 71.6 / 69.9 | +0.7 | 7.58 / 7.70 | 19.9 / 19.9 | 0.66 / 0.67 |
| coast-day | 68.9 / 68.6 / 68.9 | 69.3 / 68.9 / 69.5 | +0.4 | 7.76 / 7.81 | 20.3 / 19.8 | 0.61 / 0.61 |
| gulf-sea | 73.4 / 73.2 / 76.2 | 74.7 / 73.0 / 73.2 | -0.6 | 6.36 / 6.41 | 19.4 / 19.3 | 0.58 / 0.58 |
| helm-eye | 72.0 / 74.4 / 71.3 | 76.5 / 72.9 / 71.4 | **+1.0** | 7.39 / 7.21 | 18.0 / 17.7 | 0.40 / 0.41 |
| marina-night | 90.9 / 85.1 / 89.5 | 91.3 / 85.6 / 89.7 | +0.4 | 7.23 / 7.18 | 15.5 / 15.4 | 0.57 / 0.58 |

**Result: cleared. There's no drop.**
- On the alternating mean, 88ddd68a is level with or slightly ahead of 21527c55 on all six views (-0.6 to +1.0 fps).
- GPU time is within 0.15 ms and p99 within 0.5 ms.
- The -1.4 to -4.1 fps in the single 16-view run was run-to-run noise.

**Note:** these six-view runs read 5-10 fps higher than the same views inside the full 16-view runs (beat15 about 68 here, about 60 there), on both builds. Absolute fps depends on how many views run in a row. Compare builds only within the same kind of run.

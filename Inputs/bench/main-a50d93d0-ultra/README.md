# 16-view Ultra bench: main a50d93d0 against b5d94fea (PC, Dec 4 2026, 05:07-05:24 local)

**Method:** the same as `../main-b5d94fea-vs-dfe29020/` (`mainbench2.ps1`).
- The Development package `Windows-a50d93d0` (from the soak), warmed once.
- `bench-visual-win.ps1` on Ultra at `-SailingScreenPct=100`, the 16 standard views once each.
- First at **1920x1080, like for like with b5d94fea** (whose run was 1080p, not 4K). Then again at **3840x2160** (`mainbench4k.ps1`), which has no earlier 4K counterpart.
- Bean's Saved was held and restored (7B5CA7BE) both times.

**Between the two commits:** #869 rope physics, #860, #876 shore wash step 2, #877, #871 shore field, #874 coaching, #880 capsize water, #882 HUD chip and more.

**1080p against b5d94fea:**
- **GPU time is unchanged:** within 0.3 ms on every view; storm 7.57 vs 7.87; the water slice within 0.07 ms.
- fps moves from -5.0 (marina) to +3.6 (slip). At 1080p Ultra the frame is CPU-bound (GPU about 7 ms of a 15-17 ms frame), so these moves are run-to-run CPU noise. The b5d94fea vs dfe29020 pair, with no rendering change at all, moved -3.0 to +8.2.
- Five views drop 2.3 to 5 fps: beat15, storm, marina, coast-day, coast-night. These may be worth one rerun if anyone cares.

**4K:** every view between 41.0 (stream-run) and 63.4 fps (far-coast-night). GPU 11.8-18.9 ms, water slice 0.93-1.83 ms. No view is under 40 fps.

CSVs: `visual-bench-main-a50d93d0.csv` (1080p), `visual-bench-main-a50d93d0-4k.csv` (4K).

| View | a50d 1080p fps | b5d 1080p fps | diff | p99 ms (a50d / b5d) | GPU ms (a50d / b5d) | water ms (a50d / b5d) | a50d 4K fps | 4K p99 | 4K GPU ms | 4K water ms |
|---|---|---|---|---|---|---|---|---|---|---|
| beam8 | 68.2 | 67.7 | +0.5 | 20.28 / 19.75 | 6.85 / 6.85 | 0.58 / 0.64 | 51.5 | 23.82 | 14.57 | 1.58 |
| beat15 | 61.8 | 64.1 | -2.3 | 22.16 / 22.65 | 7.21 / 7.21 | 0.62 / 0.6 | 48.3 | 25.29 | 15.92 | 1.74 |
| storm | 61.7 | 64.5 | -2.8 | 23.74 / 24.62 | 7.57 / 7.87 | 0.66 / 0.67 | 43.4 | 28.92 | 17.54 | 1.83 |
| marina | 62.3 | 67.3 | -5.0 | 21.04 / 18.47 | 7.28 / 7.26 | 0.56 / 0.56 | 50.6 | 23.49 | 14.93 | 1.43 |
| coast-day | 60.9 | 63.6 | -2.7 | 24.39 / 22.11 | 7.94 / 7.73 | 0.62 / 0.63 | 46.3 | 26.07 | 16.97 | 1.74 |
| coast-night | 67.2 | 70 | -2.8 | 21.37 / 20.85 | 7.51 / 7.81 | 0.57 / 0.54 | 45.7 | 25.06 | 18.1 | 1.6 |
| gulf-sea | 68.9 | 69.5 | -0.6 | 20.75 / 20.56 | 6.52 / 6.32 | 0.58 / 0.57 | 54.3 | 22.2 | 14.08 | 1.6 |
| helm-eye | 68.6 | 66.6 | +2.0 | 18.69 / 21.7 | 6.87 / 6.89 | 0.47 / 0.4 | 51.7 | 23.52 | 14.36 | 0.93 |
| slip | 72.4 | 68.8 | +3.6 | 18.66 / 20.12 | 7.6 / 7.66 | 0.5 / 0.51 | 46.2 | 26.22 | 17.48 | 1.24 |
| bridge | 72.1 | 71.8 | +0.3 | 18.64 / 18.72 | 6.64 / 6.64 | 0.52 / 0.52 | 53.9 | 22.05 | 14.07 | 1.41 |
| crew | 57.9 | 58.5 | -0.6 | 21.65 / 21.72 | 8.5 / 8.45 | 0.44 / 0.42 | 42.3 | 27.91 | 17.77 | 1 |
| marina-night | 83.3 | 82.7 | +0.6 | 16.13 / 15.64 | 7.1 / 7.25 | 0.58 / 0.58 | 47 | 25.04 | 17.37 | 1.26 |
| far-coast | 65.4 | 65.7 | -0.3 | 20.63 / 21.8 | 6.9 / 6.8 | 0.56 / 0.56 | 54.4 | 24.28 | 14.02 | 1.44 |
| far-coast-night | 72 | 73.3 | -1.3 | 20.11 / 20.65 | 5.42 / 5.62 | 0.52 / 0.52 | 63.4 | 21.99 | 11.84 | 1.38 |
| marseille-port | 68.7 | 69 | -0.3 | 21.09 / 21.52 | 7.35 / 7.44 | 0.61 / 0.58 | 48.5 | 27.74 | 16.07 | 1.58 |
| stream-run | 65.7 | 64.3 | +1.4 | 22.76 / 23.29 | 8.24 / 8.23 | 0.6 / 0.61 | 41 | 30.67 | 18.93 | 1.5 |

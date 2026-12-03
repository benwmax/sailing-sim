# 16-view Ultra bench: main b5d94fea (newest) against dfe29020 (PC, Dec 3 2026, 03:03-03:36 local)

Overnight fill-in (Bean's rule, via the coordinator).

**Method:**
- `mainbench2.ps1` per sha: a Development package of each commit's worktree (`Packaged\Windows-b5d94fea`, `Windows-dfe29020`), warmed once.
- Then `bench-visual-win.ps1` on Ultra at 1920x1080, `-SailingScreenPct=100`, the 16 standard views once each, back to back.
- Bean's Saved was held aside and restored (7B5CA7BE) both times.
- The CSVs are `visual-bench-main-*.csv`.

**The only difference between the two commits is #872** (invented names in player-facing text). No rendering or simulation change is expected.

| View | b5d94fea fps | dfe29020 fps | diff | p99 ms (b5d / dfe) | GPU ms (b5d / dfe) |
|---|---|---|---|---|---|
| beam8 | 67.7 | 68.8 | -1.1 | 19.75 / 19.91 | 6.85 / 6.99 |
| beat15 | 64.1 | 63.9 | +0.2 | 22.65 / 22.55 | 7.21 / 7.35 |
| storm | 64.5 | 64.5 | 0.0 | 24.62 / 22.55 | 7.87 / 7.79 |
| marina | 67.3 | 66.9 | +0.4 | 18.47 / 18.33 | 7.26 / 7.25 |
| coast-day | 63.6 | 66.6 | -3.0 | 22.11 / 21.48 | 7.73 / 7.82 |
| coast-night | 70.0 | 61.8 | +8.2 | 20.85 / 26.15 | 7.81 / 7.75 |
| gulf-sea | 69.5 | 63.4 | +6.1 | 20.56 / 23.39 | 6.32 / 6.36 |
| helm-eye | 66.6 | 65.9 | +0.7 | 21.70 / 21.43 | 6.89 / 6.77 |
| slip | 68.8 | 66.9 | +1.9 | 20.12 / 19.97 | 7.66 / 7.68 |
| bridge | 71.8 | 66.1 | +5.7 | 18.72 / 20.99 | 6.64 / 6.47 |
| crew | 58.5 | 55.6 | +2.9 | 21.72 / 25.30 | 8.45 / 8.75 |
| marina-night | 82.7 | 82.4 | +0.3 | 15.64 / 15.96 | 7.25 / 7.42 |
| far-coast | 65.7 | 65.1 | +0.6 | 21.80 / 21.83 | 6.80 / 6.71 |
| far-coast-night | 73.3 | 71.5 | +1.8 | 20.65 / 20.91 | 5.62 / 5.48 |
| marseille-port | 69.0 | 69.1 | -0.1 | 21.52 / 23.88 | 7.44 / 7.17 |
| stream-run | 64.3 | 64.8 | -0.5 | 23.29 / 22.74 | 8.23 / 8.34 |
| **Mean** | **68.0** | **66.5** | **+1.5** | | |

**Reading:**
- **The GPU time per view is the same within ±0.3 ms on every view.** At 1080p on the 4090 these views are CPU-bound: the GPU frame is 5.5-8.8 ms against 12-18 ms frames.
- The fps gaps of 5-8 on coast-night, gulf-sea and bridge come with matching p99 gaps (higher p99 on the slower run). That's the run-to-run CPU variance seen before: a single pass of each view, about 30 s each, and a six-view run reads 5-10 fps higher than the same views in a full run.
- **There's no regression either way.** b5d94fea is +1.5 fps on the mean, which is noise for a names-only change.
- A single pass can't separate differences under about 5 fps on these CPU-bound views. A second pass of each, interleaved, would be needed for that.

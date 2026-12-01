# Main b0256925: 16-view Ultra bench vs 8768dacc (PC RTX 4090, Nov 30 2026)

Release prep regression check. Worktree `pr861-e62c54c0` at **b0256925** (clean), Dev package `Windows-b0256925` made
and warmed by `mainbench2.ps1`, the same script and settings as the 8768dacc baseline
(`Inputs/bench/ultra16-8768dacc/`): `bench-visual-win.ps1 -Tiers Ultra -Extra '-SailingScreenPct=100'`, 1920x1080, the
16 standard views once (19:00-19:08 local). Bean's Saved held aside and restored (7B5CA7BE). Per-view bench.json and
the CSV are in `visual/`. Engine 5.8.4 CL 58902052.

Main has since moved to 806d5bb7 (#862, sine-free water hashes), which the overnight soaks use. #862's own fps pair
showed no measurable cost.

| view | fps 8768dacc | fps b0256925 | change | p99 ms (old / new) | GPU slices that moved ≥ 0.1 ms |
|---|---|---|---|---|---|
| beam8 | 63.4 | 72.0 | +8.6 | 22.2 / 17.7 | gpu -0.26, other -0.25 |
| beat15 | 53.9 | 67.6 | +13.7 | 26.2 / 22.9 | base -0.15, other +0.26 |
| storm | 61.4 | 68.5 | +7.1 | 26.2 / 21.9 | base -0.13, post +0.12 |
| marina | 66.0 | 69.7 | +3.7 | 19.4 / 19.3 | gpu +0.12, other +0.14 |
| coast-day | 64.9 | 70.7 | +5.8 | 21.2 / 19.3 | none |
| **coast-night** | 69.9 | 67.4 | **-2.5** | 20.9 / 23.3 | base +0.11 |
| gulf-sea | 69.0 | 70.9 | +1.9 | 20.5 / 20.1 | none |
| helm-eye | 66.4 | 66.6 | +0.2 | 21.4 / 19.5 | gpu -0.17, base -0.21 |
| slip | 72.3 | 79.1 | +6.8 | 18.7 / 17.7 | none |
| bridge | 69.1 | 72.2 | +3.1 | 18.5 / 18.7 | gpu +0.17, other +0.27 |
| crew | 57.3 | 60.5 | +3.2 | 21.8 / 20.1 | gpu +0.24, base -0.19, other +0.38 |
| marina-night | 87.0 | 87.0 | 0.0 | 15.6 / 15.1 | gpu +0.50, base +0.14, clouds_fog +0.16 |
| far-coast | 65.1 | 68.6 | +3.5 | 20.6 / 20.3 | gpu +0.12, other +0.13 |
| far-coast-night | 72.8 | 75.2 | +2.4 | 19.9 / 19.7 | none |
| marseille-port | 68.4 | 72.6 | +4.2 | 21.1 / 21.5 | gpu +0.82, base +0.36, other +0.40 |
| stream-run | 65.6 | 68.4 | +2.8 | 22.4 / 21.6 | gpu +0.13, other +0.20 |

Mean **71.1 vs 67.0 fps** (+4.1) against 8768dacc's first pass. Its reruns put 8768dacc nearer 70.1 (the coordinator's
figure), so main is still about +1 against that.

- **One view down more than 2 fps: coast-night, -2.5 fps (69.9 → 67.4), p99 20.9 → 23.3 ms.** Its GPU time barely
  moved (base +0.11 ms; total GPU within 0.1 ms), so the loss is on the CPU or render-thread side, or noise. In the
  baseline's own reruns, single-pass swings of 2-4 fps on one view were common (beat15 went 53.9 → 63.5). A rerun pair
  (main and 8768dacc alternating) would settle it.
- Several views gained a lot (beat15 +13.7, beam8 +8.6, slip +6.8, storm +7.1). Part of that is 8768dacc's first pass
  being low (its reruns were 3-10 fps higher on the same views), so read the gains as "no regression", not as speed-ups.
- GPU slices: nothing moved more than 0.82 ms on any view. The largest are marseille-port (gpu +0.82 ms, still +4.2 fps)
  and marina-night (+0.50 ms, flat fps).

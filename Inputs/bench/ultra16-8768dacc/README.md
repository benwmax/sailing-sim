# 16-view Ultra bench: main 8768dacc (#852) against the freeze 2479e9cf, PC RTX 4090, Nov 28 2026

The only change between the two is #852: `git diff --stat 2479e9cf 8768dacc` is 6 lines in
`Config/Windows/WindowsEngine.ini` (`d3d12.UploadHeap.PoolAllocationStrategy=0`). Packages `Packaged\Windows-8768dacc`
and `Packaged\Windows-2479e9cf` (Development), each warmed, then `bench-visual-win.ps1 -Tiers Ultra -Extra
'-SailingScreenPct=100'` at 1920x1080, the same as the a3f81854 baseline. Run back to back (main 09:41, freeze 09:49),
then the five views down more than 2 fps rerun twice, alternating main, freeze, main, freeze (14:32 to 14:43).
Bean's Saved held aside and restored each time (7B5CA7BE). CSVs and bench.json per view in `8768dacc/`, `2479e9cf/`;
reruns in `rerun/`.

## First pass, all 16 views

| View | fps 8768dacc | fps 2479e9cf | change | GPU ms (main / freeze) |
|---|---|---|---|---|
| beam8 | 63.4 | 64.6 | -1.2 | 7.18 / 6.90 |
| beat15 | 53.9 | 58.5 | -4.6 | 7.49 / 7.17 |
| storm | 61.4 | 64.3 | -2.9 | 7.74 / 7.53 |
| marina | 66.0 | 64.9 | +1.1 | 7.13 / 7.16 |
| coast-day | 64.9 | 67.0 | -2.1 | 7.64 / 7.63 |
| coast-night | 69.9 | 73.4 | -3.5 | 7.64 / 7.40 |
| gulf-sea | 69.0 | 70.5 | -1.5 | 6.38 / 6.29 |
| helm-eye | 66.4 | 68.6 | -2.2 | 7.06 / 7.19 |
| slip | 72.3 | 72.9 | -0.6 | 7.70 / 7.66 |
| bridge | 69.1 | 68.4 | +0.7 | 6.57 / 6.79 |
| crew | 57.3 | 56.7 | +0.6 | 8.48 / 8.30 |
| marina-night | 87.0 | 82.3 | +4.7 | 7.16 / 7.11 |
| far-coast | 65.1 | 64.6 | +0.5 | 6.61 / 6.79 |
| far-coast-night | 72.8 | 73.1 | -0.3 | 5.38 / 5.42 |
| marseille-port | 68.4 | 69.1 | -0.7 | 7.18 / 7.07 |
| stream-run | 65.6 | 64.4 | +1.2 | 8.23 / 8.24 |

Mean **67.0 vs 67.7 fps** (-0.7).

## Reruns of the five views down more than 2 fps

| View | main: pass 1, r1, r2 | freeze: pass 1, r1, r2 | reruns only: main / freeze, change |
|---|---|---|---|
| beat15 | 53.9, 63.3, 63.7 | 58.5, 63.2, 65.6 | 63.5 / 64.4, **-0.9** |
| storm | 61.4, 66.4, 67.3 | 64.3, 67.9, 68.8 | 66.9 / 68.4, **-1.5** |
| coast-day | 64.9, 66.0, 68.2 | 67.0, 67.0, 66.9 | 67.1 / 67.0, **+0.1** |
| coast-night | 69.9, 72.2, 71.8 | 73.4, 74.2, 73.3 | 72.0 / 73.8, **-1.8** |
| helm-eye | 66.4, 68.4, 70.6 | 68.6, 69.4, 71.1 | 69.5 / 70.3, **-0.8** |

## Reading

- **GPU time is unchanged** on every view (within 0.3 ms, and the sign flips between passes): the ini doesn't touch the
  GPU's work.
- The first pass's big drops (beat15 -4.6, coast-night -3.5) shrink to under 2 fps on the reruns: most of them was
  run-to-run noise in the CPU-bound views (game and render threads), which move 2-5 fps between passes on this PC.
- What's left is small but leans one way: 4 of the 5 rerun views are 0.8 to 1.8 fps (1-2.5%) lower on main, all on
  the CPU side. Caveats: the five were picked for being low on main in pass 1, and main always ran first in each pair,
  so an order effect can't be ruled out. Read it as **no fps change beyond about 1-2 fps on CPU-bound views**, not
  as a clean zero.
- If a cleaner answer is wanted: run Windows-8768dacc with the cvar set back to the default on the command line
  (`-dpcvars=d3d12.UploadHeap.PoolAllocationStrategy=1`), in the same process build, alternating order.

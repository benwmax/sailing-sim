# PR #859 wake diamond on the PC, head c8b78806 (Nov 30 2026)

New worktree `D:\dev\ss-fix-wt\pr859-c8b78806`, LFS pulled. Nothing was pushed to the PR branch.

- **MSVC build:** succeeded, 0 project warnings, 0 errors.
- **SailingSim.Visual.WakeGrid** (covers `WakeGrid`, `WakeGridAhead`, `WakeGridShip`): 3 tests, 3 succeeded, 0 failed
  (`test-Visual.WakeGrid.json`).
- **SailingSim.Smoke:** 38 tests, 37 succeeded, 1 with warnings, 0 failed (`test-Smoke.json`).
- Dev package `Windows-pr859-c8b78806`, warmed. Bean's Saved was 7B5CA7BE after every run.

## Stills: the frigate from ahead of her bow, Ultra 1920x1080

The PR's docs don't record the Mac's camera, so these use the chase camera:
- Commonwealth on the Gulf, launch 2, 14 kn true at TWA 120 held, 30 s bench.
- Pitch -8, distance 70 m.
- Yaw 180 (`ahead0`) and yaw 150 (`ahead30`).
- Each with and without `-SailingClassicWakeGrid` (args in `args.txt`).

`sheet-fixed-left-classic-right.webp`: fixed (the PR) left, classic right; ahead0 top, ahead30 bottom.

| still | fps (fixed / classic) | PSNR fixed vs classic |
|---|---|---|
| ahead0 | 73.9 / 75.7 | 28.3 dB |
| ahead30 | 74.5 / 73.3 | 21.0 dB |

What they show: in all four I see no diamond, ripple ring or wake pattern in the water ahead of her bow, **with or
without** `-SailingClassicWakeGrid`. The water there is the plain sea surface, sun path and chop, in both. The
differences between each pair are the frigate's position and attitude and the waves (separate runs, no fixed
clock), not a wake feature. So these views don't reproduce the classic grid's diamond on the PC, and they can't show
the fix removing it.

- The yaw-180 view sits high, nearly over her line, looking down at the bow, so the water ahead is under her bowsprit
  and headsails.
- The yaw-150 view shows the bow and the water off it on the starboard side.

If you have the Mac's camera args for `comm-ahead0/30` (or a capture-mode `-SailingCamWorld` pose), I can reshoot
exactly those. With `-benchmark -fps=60 -SailingSeed=1` the pair would also be frame-matched.

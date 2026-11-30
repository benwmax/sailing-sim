# PR #862 water sine-free hashes on the PC, head f92d8d39 (Nov 30 2026)

`claude/water-sinehash` at **f92d8d39** ("make_materials.py: one shared HASH12_HLSL for the water-surface hashes"),
merge base main b0256925. New worktree `D:\dev\ss-fix-wt\pr862-f92d8d39`, LFS pulled. Nothing was pushed to the PR
branch. Bean's Saved was 7B5CA7BE after every run. Engine 5.8.4 (CL 58902052), the same as the Mac.

- **MSVC build:** succeeded, 0 project warnings.
- **SailingSim.Visual:** 111 tests, 108 succeeded, 3 with warnings, 0 failed.
- **SailingSim.Smoke:** 39 tests, 38 succeeded, 1 with warnings, 0 failed.
- Dev package `Windows-pr862-f92d8d39`, warmed. The A/B is against `Windows-main-b0256925`.

## Stern-ab at wake frames 300 and 600: the planes are gone

High 1920x1080, `-benchmark -fps=60 -SailingSeed=1`, photo cam `-5.6,0,1.5,0,-22`, `-SailingPhoto=5.02` / `10.02`
(the world held just past wake frames 300 / 600), crop 1300x580 at 350,500 (`stern-*-crop.webp`).
`sheet-stern-main-left-pr-right.webp`: main left, PR right; 300 top, 600 bottom.

- **Main:** the straight-edged translucent panels in both trails, as before.
- **PR:** gone at both frames. The trails are soft-edged continuous wash, and the foam pattern (lace and cell texture)
  looks right: the same character as main, without the cut planes. A very faint straight edge or two may remain at the
  outer edge of the port trail at 600; nothing like the panels.

## Main vs PR at 4K Ultra (`-SailingBench=15`, one run each)

| view | fps main / PR | PSNR | what changed |
|---|---|---|---|
| calm08 (3 kn, 08:00) | 52.2 / 51.3 | 33.7 dB | nothing visible: the mirror, reflections and sky are the same |
| helm12 (helm-eye, 12 kn) | 50.0 / 49.3 | 23.5 dB | nothing visible: the same chop and glints (PSNR is wave phase) |
| graze17 (17:00, toward the sun) | 48.9 / 51.5 | 29.8 dB | the far sparkle and glitter path are kept, wake the same |
| bowwave (J/22, 16 kn, photo cam at the lee bow) | 44.9 / 45.3 | 25.1 dB | the bow wave's sheet and spray read the same; my camera ended up behind the jib with lens drops, so the M_BowWave noise is only partly visible: no seams in either |
| farcaps20 (20 kn, low chase view) | 48.7 / 49.0 | 23.0 dB | far whitecaps and flecks: the same density and look; no lattice or banding in either |
| storm | 44.1 / 42.5 | 33.5 dB | nothing visible: caps, rain, streaks the same |

Sheets: `sheet-calm-graze-helm-storm-main-left-pr-right.webp` and `sheet-bowwave-farcaps-main-left-pr-right.webp`. The
full frames are `<view>-{main,pr}.webp`, 1920 wide.

## fps pairs, 4K Ultra, GPU slices on, 30 s, main / PR alternating twice

| view | main 1 | PR 1 | main 2 | PR 2 | mean main / PR |
|---|---|---|---|---|---|
| helm-eye 12 kn | 47.2 | 47.1 | 48.3 | 47.3 | 47.8 / 47.2 |
| storm | 43.2 | 42.9 | 43.3 | 44.3 | 43.3 / 43.6 |

**No measurable cost.** Helm-eye is -0.6 and storm +0.3, both within run-to-run spread; p99 is 25.8-27.6 ms on both.

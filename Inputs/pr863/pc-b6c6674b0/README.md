# PR #863 (sine-free hash12 in the world materials) on the PC, head b6c6674b0 (Dec 1 2026)

**Head:** the PR tip at 07:37 local was b6c6674b0, as briefed. It's a merge of main 46b23513a, so `Windows-main-46b23513` is its exact base.

**Build:**
- Worktree `D:\dev\ss-fix-wt\pr863-b6c6674b`, LFS pulled.
- MSVC build succeeded, 0 project warnings.
- Packages: `Windows-pr863-b6c6674b` and `Windows-main-46b23513` (worktree `pr861-e62c54c0` moved to 46b23513), both Development and warmed.

**Bean's Saved** was restored after every run (7B5CA7BE).

| Filter | Tests | Passed | With warnings | Failed |
|---|---|---|---|---|
| SailingSim.Visual | 112 | 109 | 3 | 0 |
| SailingSim.Smoke | 39 | 38 | 1 | 0 |
| SailingSim.Fleet | 19 | 12 | 7 | 0 |

The warnings are this PC's usual ones: the offline HTTP probe, the missing `S_Wind`/`S_GustRumble` samples and the git-ignored `.detail` files (`test-*.json`).

## Stills: 1080p High, main (left) vs PR (right)

**Settings:** `-benchmark -fps=60 -SailingSeed=1`, crew off. Every command line is in `args.txt`.
- The photo-mode views (sky, night, rain deck) hold the world at the same instant, so main and PR frame the same.
- The chase-camera views (bridge, marina, slip, docks close) drift a little between runs, so boats and masts sit a few pixels apart.

| View | What changed |
|---|---|
| **rain-deck-a** (J/22 hero, `-SailingWeather=Rain -SailingPuddle=0.8`, cockpit sole) | **Main:** the cockpit puddle has fine straight diagonal streaks across it, a regular line grain. **PR:** the streaks are gone. **New in the PR:** the puddle shows soft dark blotches, 2-6 cm, in a cloudy pattern (see the crop). It reads as uneven water depth or dirt under the film rather than a pattern, but it's a visible change. Rain rings and beads look the same. |
| **rain-deck-b** (foredeck and jib) | Same in both apart from the deck's puddle tone. No straight edges in either. |
| **docks-close** (slip, cam 8 m) | **Main:** the nearest mast's lower half has a band of white speckle. **PR:** the mast is clean. The straight-edged outline on the water to the right is a rig line, the same in both. Deck planks, pilings and dock boxes look the same. |
| **slip**, **marina** | No visible change: wood, pilings, boats and water match. |
| **bridge** (bench view, 20 m behind the boat) | No visible change at this distance. The bridge is about 1 km off and only a few pixels tall. |
| **sky-cirrus** (CalmMorning, 12:00, pitched up 30 deg) | No visible change in the cumulus or the cirrus streaks. No straight edges in either. |
| **night-stars** (ClearMistral, 22:00, no moon, pitched up 35 deg) | No visible change in the stars or the sky glow. |

**Crops at 1:1:**
- `crop-rain-deck-a-puddle-main-left-pr-right.webp`
- `crop-docks-close-mast-main-left-pr-right.webp`

## Not done yet: the club lawn

My two photo-camera directions from the slip framed the marina and the breakwater, not the lawn. Those frames aren't included.

The PR's own `s4-lawn` stills frame the lawn behind a J/22 sailing along the club shore. A reshoot along those lines (default and `-SailingClassicGround`) is queued after the water bisect, about 3.5 h from now. Its results will be added here.

Files: per-view `<view>-main.webp` / `<view>-pr.webp`, `compare-<view>-main-left-pr-right.webp`, the crops, `args.txt`, `status.txt`, `test-*.json`.

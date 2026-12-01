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

## Added 09:14 local: the puddle up close, and the club lawn

**Run:** `lawn863.ps1`, ahead of the water bisect. Command lines are in `args-lawn863.txt`, the log in `status-lawn863.txt`.

### Cockpit puddle at three distances

**Setup:**
- `-SailingWeather=Rain -SailingPuddle=0.8`, photo held at 12 s.
- The camera is rain-deck-a's, turned onto the puddle (yaw 14, pitch -55) and moved along that ray.
- Main and PR are framed the same.

**Results:**
- **~2 m (`compare-puddle-d2m-*`):** as in rain-deck-a. Main has the fine diagonal streaks; the PR has dark blotches instead.
- **~1 m (`compare-puddle-d1m-*`, `crop-puddle-d1m-*` at 1:1):** the PR's blotches are **blocky**. They're soft-edged dark cells, roughly square, about 3-6 cm, lying in rows like a coarse grid. Main's puddle at the same spot is smooth and even.
  - This reads as a cell-noise artefact, not natural depth or dirt variation: the cells have the grid's shape.
  - It's the one place in this set where the PR looks worse than main.
- **~0.4 m:** the camera ended up at or below the coaming and the frame is dark on both builds, so it's not included.

### Club lawn

**Framing:** the slip camera looking ashore (`lawn-slip-y20`, `lawn-slip-y340`) shows the club lawn behind the marina, about 150-250 m off. The two sailing views (`lawn-l1-*`) show open water and far shore only.

| Frames | What I see |
|---|---|
| `crop-lawn-slip-y20-*` (2x, default ground: the dry tan M_Ground lawn) | Main and PR match. No straight edges or block pattern on the lawn in either. |
| `crop-lawn-slip-y20-classic-*` (2x, `-SailingClassicGround`: the green M_Terrain lawn) | Main and PR match. No straight edges in either. |
| `compare-lawn-*` (all 8 pairs) | Whole-frame differences of 0.3-1.3% of pixels, all from water and boat motion between runs. Nothing on the ground. |

At these distances the PR changes nothing visible on the lawn, with either ground. The PR's own `s4-lawn` frames are similar distances.

Files: per-view `<view>-main.webp` / `<view>-pr.webp`, `compare-<view>-main-left-pr-right.webp`, the crops, `args.txt`, `status.txt`, `test-*.json`.

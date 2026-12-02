# PR #863 at cf96e0c8 (integer hash for the boat and hero materials) on the PC, Dec 1 2026

**The tree:**
- The PR tip cf96e0c8 with origin/main **13645790** merged locally: 678040ad, parents cf96e0c8d and 136457900. The merge was clean.
- Nothing was pushed.
- Worktree `D:\dev\ss-fix-wt\pr863-b6c6674b`, LFS pulled after the merge.
- Bean's Saved was restored after every run (7B5CA7BE).

**Packages:**
- PR side: `Windows-pr863-cf96e0c8-m13645790` (Development, warmed).
- **Main side of the stills: `Windows-main-46b23513`**, the same main package as the b6c6674b stills (`../pc-b6c6674b0/`). So "main" here is 46b23513, not 13645790.

| Step | Result | Time |
|---|---|---|
| MSVC build | Succeeded, 0 project warnings | 2 min |
| SailingSim.Visual | 113 tests, 113 pass (3 with warnings), 0 failed | 13 min |
| SailingSim.Smoke | 39 tests, 39 pass (1 with warnings), 0 failed | 1 min |
| SailingSim.Fleet | 19 tests, 19 pass (9 with warnings), 0 failed | 18 min |

**Warnings:** this PC's usual ones only (missing audio samples, HTTP probe, git-ignored `.detail` files).

## Stills: 1080p High, the same args as the b6c6674b reshoots (`args.txt`), main 46b23513 left, PR right

### The blocky puddle cells are gone

| Frames | b6c6674b (before) | cf96e0c8 (now) |
|---|---|---|
| **puddle at ~1 m** (`crop-puddle-d1m-*`, 1:1) | Soft-edged square dark cells, about 3-6 cm, in rows like a coarse grid. | **No cells and no grid.** The puddle is nearly even, with a few faint, rounded, irregular shade changes of different sizes. There are no straight edges or rows. It reads as water depth over the sole, not a pattern. |
| **puddle at ~2 m** (`crop-puddle-d2m-*`) | Dark blotches. | A faint, irregular tone variation. No blocks. |
| **rain-deck-a** (`crop-rain-deck-a-puddle-*`) | Main had fine straight diagonal streaks; the PR had blotches. | **No straight streaks** (main's are still there on the left). Rain rings and beads match main. |

### The rest

| Frames | Result |
|---|---|
| **docks-close** (`crop-docks-close-mast-*`) | Main's white speckle on the nearest mast is gone in the PR, as on b6c6674b. Nothing else changed. |
| **lawn-slip-y20, lawn-slip-y340**, each default and `-SailingClassicGround` (`compare-lawn-*`) | Main and PR match. Whole-frame differences are 0.9-1.3% of pixels, all water and boat motion. No straight edges on the lawn with either ground. |

**Files:**
- `<view>-main.webp` / `<view>-pr.webp`
- `compare-<view>-main-left-pr-right.webp`
- the 1:1 crops
- `test-*.json`, `status.txt`, `args.txt`

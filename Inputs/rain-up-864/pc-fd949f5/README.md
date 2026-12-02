# Draft PR #864 (rain falls upward) on the PC, head fd949f5 (Dec 1 2026)

**The tree:**
- fd949f587 with origin/main **13645790** merged locally: 68d8879b, parents fd949f587 and 136457900. The merge was clean.
- Nothing was pushed.
- Worktree `D:\dev\ss-fix-wt\pr864-fd949f58`.

**Packages:**
- PR side: `Windows-pr864-fd949f58-m13645790`.
- Before side: `Windows-main-13645790`, plain origin/main (`../../main-13645790/pc-check/`).

**Bean's Saved** was restored after every run (7B5CA7BE).

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings |
| SailingSim.Visual | 113 tests, 113 pass (4 with warnings), 0 failed |
| SailingSim.Smoke | 39 tests, 39 pass (1 with warnings), 0 failed |

Visual and Smoke only, as asked; the Mac runs the full suite. The warnings are this PC's usual ones.

## Rain frames: Ultra 1080p, Thunderstorm at 200 s, seed 1, `-benchmark -fps=60`, `-SailingNoLightning`, same camera on both builds

### 1. Photo-mode stills (`rain-t1000-*`, `rain-t1010-*`): can't show direction

- The world was held at 10.00 s and 10.10 s, with the photo camera behind the boat.
- **The photo hold freezes the rain sheet.** With contrast stretched, the streaks sit in exactly the same places at 10.00 and 10.10 s, on both builds.
- They're kept only as a record. Use the live frames below.

### 2. Live frames (`live-b1200-*`, `live-b1210-*`): the end-of-bench screenshot at 12.00 s and 12.10 s

**Setup:**
- 6 game frames apart.
- Chase camera behind the boat: `-SailingCamYaw=180 -SailingCamPitch=-2 -SailingCamDist=9`.
- The command lines are in `args.txt`.

**Files:**
- `compare-live-main-left-pr-right-top-12.00s-bottom-12.10s.webp`: the four frames.
- `anim-live-main-*.webp` / `anim-live-pr-*.webp`: two-frame loops, 0.3 s per frame.
- `crop-live-<build>-streaks-contrast-*.webp`: contrast-stretched water areas at 12.00 s (left) and 12.10 s (right).

**What the frames show:**
- **The rain sheet looks different between builds.**
  - Main: the near streaks lean about 30 deg from vertical, slanting up to the right ("/"), across the frame.
  - PR: the near streaks are close to vertical, a few degrees off.
  - The camera, boat, sea and frame times are the same on both, so this difference is the PR's.
- **The fall direction can't be read reliably from two frames 0.1 s apart.**
  - At storm speeds a streak moves further in 6 frames than its own spacing, and streaks fade in and out between the two times. So the eye can match a streak to the wrong one in the next frame.
  - In the PR's contrast crop, several streaks are brighter and wider at their top end and fade toward the bottom. That's the look of a falling streak with its tail above. I wouldn't call that conclusive.

**To settle it, a slow-motion pair:** `-SailingSlowMo=0.1` (the time dilation for slow-motion recordings), with the same two end times. That makes the 0.1 s step 0.01 s of rain, so each streak moves a fraction of its length and can be followed. It's ~3 min of runs. I didn't run it now: the water bisect is mid bench runs and restarting it would lose them. It can go after the bisect, or ahead of it on your word.

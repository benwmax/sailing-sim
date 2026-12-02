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

**What the frames show:** see the correction in section 3. The fall direction can't be read reliably from two frames 0.1 s apart: at storm speeds a streak moves further in 6 frames than its own spacing, and streaks fade in and out between the two times.

**To settle it, a slow-motion pair:** `-SailingSlowMo=0.1` (the time dilation for slow-motion recordings), with the same two end times. That makes the 0.1 s step 0.01 s of rain, so each streak moves a fraction of its length and can be followed. It ran after the water bisect: see section 3.

### 3. Slow-motion pair (`slowmo-b1200-*`, `slowmo-b1210-*`, Dec 2 01:36-01:43 local)

**Setup:**
- The live pair's args plus `-SailingSlowMo=0.1`.
- Same builds as above: main 13645790 vs #864 + 13645790.
- Each run took about 135 s of wall time (30 s without slow motion), so the dilation was on.

**Files:**
- `compare-slowmo-main-left-pr-right-top-12.00s-bottom-12.10s.webp`
- `anim-slowmo-<build>-b1200-b1210.webp`

**Correction to section 2:** the rain streaks' lean is not a difference between the builds. It changes with time on both:
- At 12.00 s, main and PR both show "/" streaks leaning about 30 deg.
- At 12.10 s, both show near-vertical streaks.
- The boat, sea and camera also move visibly between the two times on both builds.

So my earlier "main leans, the PR is near vertical" wasn't the PR. In section 2 the two builds were at the same nominal time, but runs aren't frame-identical in a storm: the gusts, the boat and the camera differ from run to run. So those frames caught the sheet at different leans.

**Direction:** these frames still don't show which way the drops travel. Between the two frames the whole scene moves, the streaks re-form, and no single streak can be followed. Frame pairs from the packaged game won't settle it.

**What would settle it:**
- A recorded clip: the Mac's `DEMO=1 RECORD=15 scripts/bench-mac.sh`, or the PC with a frame recorder. Nothing like that is installed here, and I won't add one without Bean's OK.
- Or reading `M_Rain`'s streak-direction term, the V panner against the cylinder's V = 0 end the PR comment describes, in the editor.

**Tests stay green:** Visual and Smoke on #864 + main 13645790 (see the top of this file).

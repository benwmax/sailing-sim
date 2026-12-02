# Draft PR #867 bird flight fixes, final head 3af9b50, on the PC (Dec 2 2026)

**The tree:**
- 3af9b504, the PR tip as briefed: birds ride the waves, birds keep clear of boats, the new BoatAvoidance test.
- `git merge origin/main` (88ddd68a5) had nothing to add: main is already in the branch.
- Nothing was pushed.
- New worktree `D:\dev\ss-fix-wt\pr867-3af9b504`.

| Step | Result | Time |
|---|---|---|
| MSVC build (the first Unreal compile of the WildlifeActor changes on Windows) | **Succeeded, 0 project warnings, 0 errors** | 3 min |
| SailingSim.Wildlife | 15 tests, **15 pass**, 0 with warnings, 0 failed | 1 min |
| SailingSim.Smoke | 39 tests, 39 pass (1 with warnings), 0 failed | 1 min |

**Wildlife tests, all passing:** BoatAvoidance (new), CircleBreakOff, Counts, Day, FloatOnWater, Flush, Habitats, Keys, Passes, RaftWaits, Repeatable, Sprites, Tables, View, WingBeats.

**No MSVC-only errors.**
- The build log's 53 `warning C4996` lines are all engine-header deprecations, the same as on every build here.
- Smoke's one warning is the PC's missing audio samples.

Files: `test-Wildlife.json`, `test-Smoke.json`, `status.txt`.

# Draft PR #866 wildlife water life on the PC, head 8f521fb (Dec 2 2026)

**The tree:**
- 8f521fb6, the PR tip as briefed.
- `git merge origin/main` (88ddd68a5) had nothing to add: main is already in the branch (HEAD 8f521fb6, parent 88ddd68a5).
- Nothing was pushed.
- New worktree `D:\dev\ss-fix-wt\pr866-8f521fb6`.

| Step | Result | Time |
|---|---|---|
| MSVC build | **Succeeded, 0 project warnings, 0 errors** | 3 min |
| SailingSim.Wildlife | 17 tests, 16 pass, **1 failed** | 1 min |

**The build has no MSVC-only errors.** The 53 `warning C4996` lines are engine-header deprecations, the same on every build here (`build-msvc-warnings-summary.txt`).

## The failure: `SailingSim.Wildlife.WaterReactions`

```
Expected 'fins and heads went down for her (0)' to be true.
```

**What the check does** (`WaterLifeTests.cpp:267-283`):
- A boat at 3 m/s criss-crosses the lake's middle for 10 min of 30 Hz steps, turning when she's 1 km out.
- Then the test requires that at least one fin or turtle head dived for her: `W.Stats().Dived > 0`.
- `Dived` counts only when an animal happens to be within its flee distance of her track (`WaterLife.cpp:516-520` for fins, `:537-543` for heads).

**On MSVC that count was 0.** "Schools scattered for her", on the line before, passed.

**Likely cause:** the count depends on chance encounters.
- The animals' random draws come from the project's own `Ev.Rng`, which should be the same on both platforms.
- But their paths and the boat's track run through `std::sin`/`std::cos`/`std::sqrt` over 18,000 steps. The MSVC CRT and Apple's libm can round those differently in the last bit, and that can move every animal and the boat apart over 10 minutes.
- So "some animal came near her" can be true on one platform and false on the other.

**A more robust test:** place a fin and a head on the boat's line (or steer her at a spawned one) and check that each dives. Then the test no longer relies on an encounter.

I haven't checked whether the Mac passes it at this head.

Files: `test-Wildlife.json`, `status.txt`.

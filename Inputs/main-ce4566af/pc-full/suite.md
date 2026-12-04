# Full SailingSim suite on main ce4566af on the PC (Dec 3 2026, 15:18-17:54 local)

**Source:** origin/main ce4566af (after #876 shore wash step 2 and #877), in the reused worktree `main-b5d94fea`.

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors |
| `SailingSim` (everything, one pass) | **530: 492 clean, 37 with warnings, 1 failed** (154 min) |

## The one failure, verbatim

```
SailingSim.Drills.DinghyContent
    Expected 'Sail a triangle dinghy text says no 'keelboat': A triangle puts every point of sail, a series of tacks and a jibe into one short course, which is what a basic keelboat course's on-water check looks for.' to be true.
```

The dinghy lesson "Sail a triangle" says "keelboat" in its text, which this test forbids.

## Against dfe29020 (this morning's group runs, `md\main-*.json`)

The morning runs only covered Fleet, Physics, Smoke, Visual and Wildlife, so `Drills` has no earlier run on the PC to compare with.

| Group | dfe29020 | ce4566af |
|---|---|---|
| Fleet | 19, 0 failed | 19, 0 failed |
| Physics | 99, 0 failed | 99, 0 failed |
| Smoke | 39, 0 failed | 39, 0 failed |
| Visual | 113, 0 failed | 134, 0 failed (21 new, all `Visual.RopeSim.*` and other tests from merged PRs; none gone) |
| Wildlife | 15, 0 failed | 15, 0 failed |

The other groups all pass, each with 0 failed: Audio 9, Career 15, Coast 23, Drills 11 (1 failed), Feedback 1, Geo 5, Lake 20, Prologue 5, Race 2, Save 7, Scene 1, ShipFrames 5, ShipOrders 4, ShipOutside 5, ShipRig 4, ShipWalk 8, Skin 10, Slice 3, Traffic 8, UI 58, Water 3, Weather 8, World 9.

The Galveston soak that was part of this job was skipped (past 13:00 UTC). The coordinator's overnight soaks run separately (`Inputs/soak/`).

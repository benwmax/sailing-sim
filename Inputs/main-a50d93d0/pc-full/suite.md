# Full SailingSim suite on main a50d93d0 on the PC (Dec 4 2026, 00:57-03:31 local)

**Source:** origin/main a50d93d0, which has #880 and #882, in the reused worktree `main-b5d94fea`.

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors |
| `SailingSim` (everything, one pass) | **535: 500 clean, 34 with warnings, 1 failed** (155 min) |

## The one failure, verbatim (the same as on ce4566af)

```
SailingSim.Drills.DinghyContent
    Expected 'Sail a triangle dinghy text says no 'keelboat': A triangle puts every point of sail, a series of tacks and a jibe into one short course, which is what a basic keelboat course's on-water check looks for.' to be true.
```

## Against ce4566af (`../../main-ce4566af/pc-full/`)

- **New tests (5), all pass:**
  - `UI.TopCentreMargin` (#882);
  - `Visual.CapsizeWater.Contacts`, `.Draft`, `.Kick`, `.SailFloats` (#880).
- **Tests gone:** none.
- **Pass/fail changes:** none. `Drills.DinghyContent` still fails the same way; everything else still passes.

**Groups:** Audio 9, Career 15, Coast 23, Drills 11 (1 failed), Feedback 1, Fleet 19, Geo 5, Lake 20, Physics 99, Prologue 5, Race 2, Save 7, Scene 1, ShipFrames 5, ShipOrders 4, ShipOutside 5, ShipRig 4, ShipWalk 8, Skin 10, Slice 3, Smoke 39, Traffic 8, UI 59, Visual 138, Water 3, Weather 8, Wildlife 15, World 9.

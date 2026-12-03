# #879 (rope follow-up: RopeLoose.h, RopeLooseChecks.inl) at 34ed8a92 + main on the PC (Dec 3 2026, 07:31-07:43 local)

**Source:** branch `claude/project-thread-dnnvzz` tip 34ed8a92, merged locally with origin/main 4f07c3bbf (#874 merged) as 221c01bc. Not pushed.

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors; no C4251/shadowing/link lines |
| `SailingSim.Visual.Rope` (all) | 27: 27 clean |
| `SailingSim.Visual.SheetClearance` | 1: passes, with warnings (missing sounds only) |
| `SailingSim.Visual.RigClearance` | 1: passes, with warnings (missing sounds only) |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning, 0 failed |

## The clearance lines (`sheetclearance-lines.txt`, `rigclearance-lines.txt`)

**SheetClearance:** "314817 sheet points checked; **14 kinds of contact**", all `Info`, none failing. That's up from 12 at #869 47b63e0 (`../../pr869/pc-47b63e0/`). The two new kinds:
- **`J/22: jib sheet through the mast`**: 1 sample, 2.3 cm at (67, -3, 85), tacking 4.3 s in (heel -10, TWA -29, boom -3).
- **`Catalina 22: lazy jib sheet through crew 0's head`**: 1 sample, 4.7 cm, tacking 4.7 s in.

The rest are the same contacts as at 47b63e0, with small depth changes: Bluebonnet's crew spine and thighs, the C22 lifeline, C30, ILCA, Maxi, Sunfish.

**RigClearance:** "119602 line points checked; 1 kinds of clip" (`Catalina 30: upper shroud through the jib`, 1 sample, close-hauled port, fresh), Info only.

The J/22 mast line is listed, not failed: 1 sample of 2.3 cm in a tack.

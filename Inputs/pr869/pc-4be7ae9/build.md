# #869 rope physics at 4be7ae96 + main on the PC (Dec 2 2026, 23:26-23:37 local)

**Source:** branch tip 4be7ae96, merged locally with origin/main b5d94fea5 (= dfe290200 + #872's renames), as fad9a1cb. Not pushed.

## Build: clean

MSVC, `Result: Succeeded`, 0 project warnings, 0 errors.

## Tests

| Filter | Tests | Clean | Warnings | Failed |
|---|---|---|---|---|
| `SailingSim.Visual.Rope` (all) | 26 | 26 | 0 | 0 |
| `SailingSim.Visual.RigClearance` | 1 | 0 | 1 | 0 |
| `SailingSim.Visual.SheetClearance` | 1 | 0 | 0 | **1** |
| `SailingSim.Smoke` | 39 | 38 | 1 | 0 |

**The one failure, `SheetClearance`:**

> Bluebonnet: lazy jib sheet through the mast (3 samples); first 1.5 cm at (319, -1, 150), reaching, port tack (heel -6, TWA -83); the line (321, 117, 148) to (-680, -303, 142)

- It's the J-Class's lazy (leeward-off, slack) jib sheet: 3 samples, at most 1.5 cm into the mast, reaching on port.
- **Main passes it on the PC:** dfe29020's `SailingSim.Visual` (same day, `../../main-dfe29020/pc-check/`) had 0 failures, SheetClearance included. The only main commit since is #872 (names), so the failure is this branch's: the new rope lay puts Bluebonnet's lazy sheet 1.5 cm into the mast.

**The warnings** (RigClearance, Smoke's AsyncPhysicsMatchesSync) are only the missing `/Game/Audio/Samples/S_*` sounds. RigClearance logs no clearance message.

No earlier PC run of #869 to compare with: the 19:20 c46263d run was doubled and stopped before its build was used.

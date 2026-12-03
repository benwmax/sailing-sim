# #869 rope physics at 47b63e0a + main on the PC (Dec 3 2026, 00:11-00:24 local)

**Source:** branch tip 47b63e0a (replaces a24e684), merged locally with origin/main b5d94fea5 as e7d4982a. Not pushed.

**Previously failing:** `SailingSim.Visual.SheetClearance` at 4be7ae9 ("Bluebonnet: lazy jib sheet through the mast", `../pc-4be7ae9/`). **It passes now.**

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors |
| `SailingSim.Visual.Rope` (all) | 27: 27 clean |
| `SailingSim.Visual.SheetClearance` | 1: passes, with warnings (missing sounds only); **no "through the mast" line** |
| `SailingSim.Visual.RigClearance` | 1: passes, with warnings (missing `/Game/Audio/Samples/S_*` sounds only) |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning, 0 failed |

Bluebonnet's sheet no longer goes through the mast, so the `-SailingDebugRopeSim` run was not needed.

## Every SheetClearance line (`sheetclearance-lines.txt`)

- **13 Warning lines:** `/Game/Audio/Samples/S_*` not found.
- **12 Info lines, the contacts the test lists without failing.** None is the mast:
  - Bluebonnet: lazy jib sheet through crew 3's spine (1 sample, 3.6 cm, gybing); crew 5's spine and thigh_l (1 sample each, 4.9 / 3.4 cm, tacking 0.3 s in).
  - Catalina 22: jib sheet through a lifeline (3 samples, close-hauled port, light).
  - Catalina 30: lazy jib sheet inside the boat (1 sample, 4.0 cm deep, tacking); through crew 0's calf_l (2 samples, 2.8 cm, gybing).
  - ILCA 7: mainsheet tail through crew 0's upperarm_l (2 samples, 2.8 cm, tacking).
  - Maxi 100: lazy jib sheet through crew 5's spine (2, 7.0 cm) and thigh_r (1, 2.0 cm), crew 6's spine (1, 7.0 cm), all tacking 5.0 s in.
  - Sunfish: mainsheet tail through crew 0's calf_l (4 samples, 2.4 cm, tacking).
  - "314819 sheet points checked; 11 kinds of contact".

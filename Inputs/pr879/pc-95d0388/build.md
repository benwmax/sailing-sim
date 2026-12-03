# #879 rope follow-up at 95d03881 + main on the PC (Dec 3 2026, 12:37-12:47 local)

**Source:** branch `claude/project-thread-dnnvzz` tip 95d03881, merged locally with origin/main f9f130dc9 as 1704f5d1. Not pushed.

**Previously failing:** none at b30f67c0 (`../pc-b30f67c/`).

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors; no C4251/shadowing/link lines |
| `SailingSim.Visual.Rope` | **29: 29 clean**, including `LooseSettle` (with LooseCaught, LooseCost, LooseFront, LooseRules, LooseTack) |
| `SailingSim.Visual.SheetClearance` | 1: passes, with warnings (missing sounds only) |
| `SailingSim.Visual.RigClearance` | 1: passes, with warnings (missing sounds only) |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning, 0 failed |

## SheetClearance

**Summary:** "314409 sheet points checked; **12 kinds of contact**", all Info. That is one more than at b30f67c0 (11).

**J/22: none.** The mast line is still gone.

**Hobie 16: one line, new since b30f67c0** (there was none there). The new kind is a sheet through the mast, this time on the Hobie:
- `Hobie 16: jib sheet through the mast: 1 samples; first 3.4 cm at (55, 1, 48), gybing, 5.7 s in (heel -3, TWA -173, boom -11); the line (32, 150, 112) to (54, 42, 42)`

**Maxi 100: the same two lines as at b30f67c0:**
- `Maxi 100: lazy jib sheet through crew 5's spine: 2 samples; first 6.9 cm at (-570, 253, 221), tacking, 5.0 s in (heel 28, TWA 27, boom 4); the line (-320, 295, 224) to (-700, 255, 235)`
- `Maxi 100: lazy jib sheet through crew 6's spine: 1 samples; first 7.0 cm at (-618, 257, 225), tacking, 5.0 s in (heel 28, TWA 27, boom 4); the line (-320, 295, 224) to (-700, 255, 235)`

The other boats' lines (Bluebonnet 3, Catalina 22 2, Catalina 30 2, ILCA 1, Sunfish 1) are crew, lifeline and inside-the-boat contacts.

**RigClearance:** "119602 line points checked; 1 kinds of clip": the same Catalina 30 upper shroud through the jib as before.

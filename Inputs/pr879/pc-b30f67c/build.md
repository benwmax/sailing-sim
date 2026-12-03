# #879 (the lazy jib sheet in front of the mast) at b30f67c0 + main on the PC (Dec 3 2026, 08:24-08:36 local)

**Source:** branch `claude/project-thread-dnnvzz` tip b30f67c0, merged locally with origin/main 4f07c3bbf as c074b702. Not pushed. This is the first real compile of the game glue.

**Previously listed:** at 34ed8a9 (`../pc-34ed8a9/`), SheetClearance had "J/22: jib sheet through the mast" as an Info contact (1 sample, 2.3 cm, mid-tack). **It's gone.**

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors; no C4251/shadowing/link lines |
| `SailingSim.Visual.Rope` | **28**: 28 clean, `RopeSim.LooseFront` included |
| `SailingSim.Visual.SheetClearance` | 1: passes, with warnings (missing sounds only) |
| `SailingSim.Visual.RigClearance` | 1: passes, with warnings (missing sounds only) |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning, 0 failed |

## SheetClearance (`sheetclearance-lines.txt`)

**Summary:** "314517 sheet points checked; **11 kinds of contact**" (14 at 34ed8a9), all Info. **No line mentions the mast.**

**Every line for J/22, Hobie 16 and Maxi 100:**
- **J/22: none.** The "jib sheet through the mast" line is gone.
- **Hobie 16: none.**
- **Maxi 100: two lines, both crew contacts during a tack:**
  - `Info: Maxi 100: lazy jib sheet through crew 5's spine: 2 samples; first 6.9 cm at (-570, 253, 221), tacking, 5.0 s in (heel 28, TWA 27, boom 4); the line (-320, 295, 224) to (-700, 255, 235)`
  - `Info: Maxi 100: lazy jib sheet through crew 6's spine: 1 samples; first 7.0 cm at (-618, 257, 225), tacking, 5.0 s in (heel 28, TWA 27, boom 4); the line (-320, 295, 224) to (-700, 255, 235)`

  The Maxi's crew-5 thigh line from 34ed8a9 is gone.

The other boats' Info lines (Bluebonnet, Catalina 22 and 30, ILCA, Sunfish) are in the file.

**RigClearance** (`rigclearance-lines.txt`): Info only, the same single clip as at 34ed8a9 (Catalina 30's upper shroud through the jib).

**Stills:** the optional close-hauled stills weren't taken (left out to keep #880 on time).

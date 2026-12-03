# #876 shore wash at ae3c3aea on the PC (Dec 3 2026, 10:14-10:36 local)

**Source:** branch `claude/shore-wash-24opir` tip ae3c3aea, which merges main through 70992a18b (#871 shore field). Merging origin/main 70992a18b added nothing, so HEAD is ae3c3aea. Not pushed.

**Previously failing:** none. The settled pass at 87d1b86f (`../pc-87d1b86/`) was clean too.

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors; no C4251/shadowing/link lines |
| `SailingSim.Visual` | 132: 129 clean, 3 with warnings, **0 failed** |
| `SailingSim.Lake` | 20: 19 clean, 1 with a warning, **0 failed** |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning, **0 failed** |

The counts and warnings match the settled pass at 87d1b86f. No stills or bench this round (build and tests only, as for a watch build).

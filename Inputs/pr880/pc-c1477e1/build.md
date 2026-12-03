# #880 at c1477e1c (Kick test fix) + main on the PC (Dec 3 2026, 08:59-09:03 local)

**Source:** branch `claude/project-thread-7r6qjx` tip c1477e1c, merged with origin/main 4f07c3bbf. It already contains it, so HEAD is c1477e1c.

**Previously failing:** `SailingSim.Visual.CapsizeWater.Kick` at f84b6e9 ("The ring travels outward"; ring 1.08 m out at 0.5 s, 1.29 m at 1.5 s). **It passes now.**

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors; no C4251/shadowing/link lines |
| `SailingSim.Visual.CapsizeWater` | **3: 3 clean** |

`Kick` now reads: "foam 0.71 at once, 0.001 after 30 s; ring 0.72 m out at 0.5 s, 2.26 m at 1.5 s". Contacts and Draft read the same as at f84b6e9.

No stills, no Smoke (as asked). The full `SailingSim.Visual` and `Smoke` runs at f84b6e9 had no other failures (`../pc-f84b6e9/`).

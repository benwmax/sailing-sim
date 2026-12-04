# #888 water fix (wake judder and distant grain) at b942c004 + main on the PC (Dec 4 2026, 13:22-13:41 local)

**Source:** branch `claude/project-thread-fsuh79` tip b942c004 (the C4456 fix), merged locally with origin/main 76112d6ec as e7c3bfd9. Not pushed.

**Previously failing:** the MSVC build at 0345d784 (C4456 `Runs` in WakeBlendTests.cpp:135). **It builds now.**

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors; no C4251/shadowing/link lines |
| `SailingSim.Visual` | 144: 139 clean, 4 with warnings, **1 failed: `WakeBlendClock`** |

**"too many samplers": none** in the build or test logs.

**The failure, verbatim:**
> `SailingSim.Visual.WakeBlendClock`: Expected 'Three steps: the clock starts a step behind the newest' to be true.

The rest of its AddInfo, which passes:

| Case | Now: on pace / held | Before: on pace / held | Lag at most (now / before) |
|---|---|---|---|
| PC VSync off | 100.0% / 0.0% | 0.5% / 37.1% | 72 / 68 ms |
| PC VSync on | 100.0% / 0.0% | 0.0% / 42.1% | 71 / 55 ms |
| PC after #839 | 100.0% / 0.0% | 0.0% / 41.0% | 71 / 56 ms |
| PC 40 fps cap | 100.0% / 0.0% | 0.0% / 25.0% | 73 / 53 ms |
| Exact 60 fps | 100.0% / 0.0% | 0.0% / 50.0% | 58 / 33 ms |
| Exact 45 fps | 100.0% / 0.0% | 0.0% / 33.3% | 78 / 56 ms |

The remaining cases:
- **60 fps, worker late every 7th frame:** 100% on pace.
- **Jittery frames with a late worker:** 0 backward steps over 100 runs.
- **Held 200 frames:** 100% on pace, 23.8% held.
- **A 250 ms hitch:** 99.8% on pace, lag up to 250 ms.

**`FarGrain.*` passes:**
- **`Flecks`:** cells of 2 and 16 m, cover 0.002 to 0.080, drawn at 94-100% of the cover.
- **`Params`:** lake at 20 kn: peak 14.1 m, group 2.34 m/s, size 0.83. Gulf gale: 143.9 m, 7.49 m/s, size 2.00.
- **`TableRepeat`:** one 23.0 m tile correlates 1.00 along x and y; the hex read is 0.01 and -0.01; mean cover 0.0530 and 0.0513.

**Waiting on the Mac's material:** no test failed for want of the Mac's rebuilt M_WaterV4. The one failure is `WakeBlendClock`'s own step-count assertion. The 4K High J/22 wake pair still waits for that material.

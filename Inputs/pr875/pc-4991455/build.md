# #875 (Tab game menu) at 4991455d + main on the PC (Dec 3 2026, 00:37-00:43 local)

**Source:** branch tip 4991455d (the C4459 fix), merged locally with origin/main b5d94fea5 as bc7009ca. Not pushed.

**Previously failing:** the build at 6fa6c97 (`../pc-6fa6c97/`: C4459 'Line' in SailFrontEnd.cpp). **Fixed.**

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors; no C4251/C4458/C4459/C4456/C4457 or link lines |
| `SailingSim.UI` | 55: 53 clean, 2 with warnings, 0 failed |
| `SailingSim.Save` | 7: 7 clean |

**The UI warnings:** `Feedback.Jpeg` (its deliberately missing file) and `LoadingStill` (no arrow glyphs in the UI font). The same appear on #873 and #874.

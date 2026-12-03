# #873 (DinghyContent fix) at 462f37b7 + main on the PC (Dec 3 2026, 00:23-00:28 local)

**Source:** branch `claude/project-thread-qvzve1` tip 462f37b7, merged with origin/main b5d94fea5. It already contains it, so HEAD is 462f37b7.

**Previously failing:** `SailingSim.Drills.DinghyContent` (broken on main by #872). **It passes here.**

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors; no C4251/shadowing/link lines |
| `SailingSim.Drills` | 11: 11 clean (DinghyContent included) |
| `SailingSim.UI` | 49: 47 clean, 2 with warnings, 0 failed |

**The two UI warnings** are the same on #874 and #875 today:
- `UI.Feedback.Jpeg`: its deliberately missing `missing.png` is "Failed to read".
- `UI.LoadingStill`: the UI font has no glyph for U+2190/U+2192 (the arrows) and falls back.

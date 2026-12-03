# #874 (coach queue) at 4f6d7188 + main on the PC (Dec 3 2026, 00:32-00:38 local)

**Source:** branch tip 4f6d7188 (the LNK1120 fix 1c6673b9 plus a test-only fix), merged with origin/main b5d94fea5. It already contains it, so HEAD is 4f6d7188.

**Previously failing:** the link at e1d228e (`../pc-e1d228e/`: LNK1120, 10 `SailCoach::FQueue` members). **Fixed: it builds and links.**

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors; no C4251/shadowing/link lines |
| `SailingSim.UI` | 58: 56 clean, 2 with warnings, 0 failed |
| `SailingSim.Drills` | 11: 10 clean, **1 failed: `DinghyContent` (main's, not #874's; see below)** |
| `SailingSim.Slice` | 3: 3 clean |
| `SailingSim.Career` | 15: 15 clean |

**The one failure is main's:**

> Expected 'Sail a triangle dinghy text says no 'keelboat': A triangle puts every point of sail, a series of tacks and a jibe into one short course, which is what a basic keelboat course's on-water check looks for.' to be true.

`Drills.DinghyContent` fails on main since #872 and is fixed by #873 (11/11 there, `../../pr873/pc-462f37b/`). It is not #874's.

**The UI warnings:** `Feedback.Jpeg` (its deliberately missing file) and `LoadingStill` (no arrow glyphs U+2190/U+2192 in the UI font). The same appear on #873 and #875.

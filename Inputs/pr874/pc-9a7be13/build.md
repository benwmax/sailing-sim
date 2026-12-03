# #874 (coach queue, one SailHud.cpp string) at 9a7be132 + main on the PC (Dec 3 2026, 02:20-02:25 local)

**Source:** branch tip 9a7be132, merged with origin/main b5d94fea5. It already contains it, so HEAD is 9a7be132.

| Step | Result |
|---|---|
| MSVC compile | Succeeded, 0 project warnings, 0 errors; no C4251/shadowing/link lines |
| `SailingSim.UI` | 58: 56 clean, 2 with warnings, 0 failed |

**The two warnings:** the same as on 4f6d718, #873 and #875. They're `UI.Feedback.Jpeg`'s deliberately missing file and `UI.LoadingStill`'s arrow glyphs (U+2190/U+2192), which the UI font doesn't have.

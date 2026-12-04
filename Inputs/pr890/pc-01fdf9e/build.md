# #890 Lagoon withdrawn from the Boat screen and boat row, at 01fdf9e7 + main on the PC (Dec 4 2026, 12:00-12:04 local)

**Source:** branch `claude/lagoon-withdrawn` tip 01fdf9e7. It already contains origin/main b0ef20c34, so HEAD is 01fdf9e7. Not pushed. This was its first compile.

| Step | Result |
|---|---|
| MSVC build | **Succeeded, 0 project warnings, 0 errors**; no C4251/shadowing/link lines |
| `SailingSim.UI` | 59: 57 clean, 2 with warnings, **0 failed** |

The two UI warnings are the same environmental ones as on main: `Feedback.Jpeg`'s deliberately missing png, and `LoadingStill`'s arrow glyphs missing from Besley-Bold.

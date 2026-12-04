# #882 HUD rules-points chip at deb9f255 + main on the PC (Dec 3 2026, 17:54-17:59 local)

**Source:** branch `claude/project-thread-aph5v8` tip deb9f255 (after b9b28f5b and 5d0c9b7e). It already contains origin/main ce4566af5, so HEAD is deb9f255. Not pushed.

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors; no C4251/shadowing/link lines |
| `SailingSim.UI` | **59: 57 clean, 2 with warnings, 0 failed** |

- **`SailingSim.UI.TopCentreMargin`** (new): passes clean.
- **The 2 warnings are environmental, not from #882:**
  - `UI.Feedback.Jpeg` reads a deliberately missing png.
  - `UI.LoadingStill` hits missing arrow glyphs (U+2190/U+2192) in Besley-Bold and falls back to the last-resort font.

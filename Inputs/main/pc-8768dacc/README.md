# Full SailingSim suite on main 8768dacc (post-#852 baseline), PC RTX 4090, Nov 28 2026

Worktree detached at 8768dacc (LFS pulled), MSVC editor build: **Succeeded, 0 project warnings, 0 errors**.
`scripts\windows\test.ps1 -Filter SailingSim` (headless, -nullrhi): **482 tests, 482 pass (445 clean, 37 with
warnings), 0 failed, 0 not run**, 153 min. Report: `test-report.json`; first warning of each: `warnings.txt`.

The 37 warnings are the PC's usual ones, none new to the code:
- 21 `LogStreaming: Failed to read file ... <World>.detail / TexasCoast.height`: that bake is optional (the 1 m shore
  detail and the composed world's heights are git-ignored / not on the PC), the tests fall back as designed.
- 11 `LogHttp: HTTP request timed out ... generate_204`: the engine's connectivity probe while long physics tests run.
- `Smoke.AsyncPhysicsMatchesSync` (13): `S_Wind` and the other `/Game/Audio/Samples` cues are not imported on the PC.
- `UI.LoadingStill` (20): arrow glyph U+2190 falls back to the last-resort font.
- `Visual.J22HeroMesh` (2): canoe body 1.085 m^3 vs physics 1.052, outside J22Mesh's tolerance (a warning by design).
- `Geo.SaveFallback` (2), `UI.Feedback.Jpeg` (1): the tests' own expected fallbacks.

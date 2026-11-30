# PR #857 (frigate HUD trim) at e03b470a on the PC, Nov 30 2026

Fresh worktree `D:\dev\ss-fix-wt\pr857-e03b470a` (detached, LFS pulled, crew junction).

- **MSVC build: Succeeded, 0 project warnings, 0 errors.**
- **Tests, all pass, 0 failed:** `SailingSim.Drills` 11/11 (no warnings); `SailingSim.UI` 46 (44 clean, 2 with warnings:
  `UI.Feedback.Jpeg`'s own missing-file case and `UI.LoadingStill`'s U+2190 glyph fallback, both as on main);
  `SailingSim.Smoke` 39 (38 clean, 1: AsyncPhysicsMatchesSync's missing audio samples, as on main). Reports `test-*.json`.
- **Dev package** `Packaged\Windows-pr857-e03b470a`, warmed.

**Still** (`pr857-hud-comm.webp`; args in `args.txt`): 3840x2160 Ultra, `-SailingBoat=Comm`, Gulf launch 2, 12 kn, demo at
TWA 90, 15:00, **HUD on**. The HUD shows time, wind, sky, tide, the compass strip, the minimap, navigation, the wind
dial, speed and depth. **No telltale panel** (a J/22 frame's bottom-right TELLTALES box is absent: `crop-hud-bottom-right.webp`)
and **no jib tip** or learning tip anywhere. Only the A/D Steer, P Chart, Esc Pause prompts remain at the bottom right.

(Not #857's: her shadow on the water still ends in the hard-edged box noted on #853.)

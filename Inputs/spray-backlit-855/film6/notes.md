# #855 at c48ba6d8: film6, the new opacity against the old, PC, Nov 30 2026

pr855 worktree detached to c48ba6d8 (code only): **MSVC build Succeeded, 0 warnings, 0 errors**.
**`SailingSim.Visual.SprayQuad` 1/1 and `SailingSim.Visual.GaleSpray` 1/1 pass, no warnings** (`test-*.json`). Dev package
`Packaged\Windows-pr855-c48ba6d8`. Takes as film5 (`rec.ps1` film mode, 4K Ultra, Gulf launch 2, Mistral from 315, demo
TWA +65, chase camera, 120 frames at 1/30 s after 8 s, `-SailingDebugSprayLog`), at 16:30 into the sun and sun behind,
three versions: **(a) as is**, **(b) old opacity** (`-SailingSpumeAlpha=2.25 -SailingMistAlpha=2.75`), **(c) no spray**; plus
sun behind at 12:00, as is vs old opacity. All 8 takes normal. Frame 60 WebPs; 2x crops at the blotch spots (top to bottom:
as is, old opacity, no spray).

## Light over the water band vs no spray (frame 60, rows 1100-2160)

| Version | into the sun | sun behind |
|---|---|---|
| (a) as is | **+1.27** | **+0.87** |
| (b) old opacity | +1.96 | +1.65 |
| (no-spray luma) | 60.89 | 62.81 |

(film5's as-is on 85e8be35 was +2.26 / +3.38.)

## Is any tan streak or round blotch left at normal viewing size?

- **Sun behind, the round mist blotch: gone at normal size.** At 2x (`zoom2x-sun-behind-...`, top) only a very faint
  trace is left where the old opacity (middle) shows it plainly.
- **Into the sun, the tan streaks: mostly gone.** A few faint tan streaks are still just visible at the right of the
  frame at 640-1920 wide (`into-sun-f060-asis`); the old opacity has many more.

## Does midday spray still look like spray?

**Yes.** At 12:00 with the sun behind (`midday-sun-behind-f060-*`, `crop-midday-asis-top-old-bottom`) the crests, foam
and bow spray read white and alike in both. The old opacity also lays tan, hazy patches over the water at the right; the
fix doesn't. Water band luma, as is / old: frame 30 62.28 / 63.32, frame 60 63.79 / 64.81, frame 90 56.09 / 56.31.
About 1 lower with the fix: the haze gone, not the spray dimmed.

# Far rain without the picket fence (Dec 10 2026)

Bean's call (Dec 10, "Fix before Dec 18"). Brief: `/mnt/project-files/storm/dec18-briefs/extra-rain-curtain-stripes.md`.

## What was wrong

From far off, storm rain drew about 45 evenly spaced vertical stripes along the horizon (PC, lake thunderstorm, view
`storm-b115`: ~85 px apart at 4K Ultra, ~61 px at 1440p High, the same angle on both, gone with `-SailingNoRainCurtains`).
The Mac's "darker streak columns" at weather time 220 (Dec 9) are probably the same term seen closer (to be checked).

## Cause

`M_RainCurtain`'s finer striations were one product of two sines,
`striae = 0.8 + 0.2 * sin(u * 170 + Seed * 40) * sin(u * 61 + 2)`: two exact periods (60 m and 127 m on the 2,200 m card).
The seed only shifted the phase, so every curtain (up to 32, on a 2 km grid out to 26 km, `UpdateRainCurtains`) carried the
same fence. `M_RainWall`'s `shafts` was the same kind of term (3 km and 6.8 km on its 40 km card); not reported, fixed in
the same pass.

## The change (`scripts/make_materials.py`, block marked `//@RAIN_SHAFTS@`)

- Curtain: two octaves of 1D value noise along the card, 150 m and 45 m cells, on a length warped by up to 35 m so the
  spacing drifts. The hash is `BOAT_HASH_HLSL`'s exact integer hash (no sine hash: docs/water-sinehash), with the curtain's
  seed (0..999) as the second coordinate, so no two curtains match.
- Wall: the same with 2.5 km and 900 m cells and one fixed seed (57: its mean over the wall is main's 0.85).
- Mean, spread and range are main's (curtain 0.8, std ~0.1, 0.6-1.0; wall 0.85, std 0.075, 0.7-1.0), so the curtains
  are as dense as before and nothing else is retuned. `veil`, `fall`, the foot and `UpdateRainCurtains` are untouched.
- `ShaftGain` (scalar, both materials, default 1; 0 = flat). `-SailingRainShafts=<f>` sets it at launch for tuning without a
  rebuild (the wall gets a dynamic instance only when the argument is given). The brief's fallback (strength 0.2 -> 0.06)
  is `-SailingRainShafts=0.3`.
- Main is the "before"; there is no classic switch.

## Checks

`python3 -I Tools/rain/check_rain_shafts.py` (numpy; mirrors the shader lines, fails if they change under it):

| check | this branch | main |
|---|---|---|
| curtain mean, range | 0.799, 0.60-1.00 | 0.8, 0.60-1.00 |
| curtain spread (std per card) | 0.098 | 0.100 |
| strongest spacing over its neighbours (1,000 curtains) | 1.7 | 354 |
| neighbouring seeds | correlation -0.04 | the same fence (spectra correlate 1.00) |
| wall mean, spread | 0.852, 0.075 | 0.85, 0.075 |
| wall strongest spacing | 12 (one wall's scatter) | 113 |

Open question from the QA review: `veil` is also an even sine product (about 730 m), which at 20 km+ would also give
stripes near 85 px. The PC checks first that the fence is gone at `-SailingRainShafts=0` (striations flat); if it is not,
the cause is `veil` and this PR changes. Seeds take 1,000 values (`UpdateRainCurtains`), so two of 32 curtains can share
shafts; they stand at different places, so that is not a fence.

Owed (Mac and PC, to be filled in): Metal cook log for both materials; the PC's same frame (`storm-b115`, Ultra 3840x2160 and
High 2560x1440) main against head by eye and by the horizon-band profile; motion with a still camera; the Mac at weather
time 220 and one frame ahead of the storm for the wall; Visual and Smoke; cost main against head on the gate's lake storm
view, High and Medium, alternating in one session.

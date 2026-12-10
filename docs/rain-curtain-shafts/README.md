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

## Results (head 9187cdfed: the Mac's rebuilt M_RainCurtain and M_RainWall, Dec 10)

Cook: Mac Metal FULL cook 0 failed materials, 0 shader errors, 0 FP64; PC package 0 failed materials (D3D12 SM6). Tests:
Visual 179/179 and Smoke 41/41 on both; MSVC 0 project warnings; `check_rain_shafts.py` ALL PASS on both.

Look, PC (`storm-b115`, the report's frame): main's evenly spaced fence under the cloud base is gone; the curtains show
soft, uneven shafts of varying width and still read as falling rain. With `-SailingRainShafts=0` the fence is gone too,
so the cause was `striae` (not `veil`, which the QA review had questioned). Tripod (fixed camera, boat moving, 4.2 s):
nothing in the curtains slides against the shore. Horizon band, strongest spacing over its neighbours (the PC's method;
x3-6 is the floor with no curtains):

| | main aa3c767 | this branch |
|---|---|---|
| Ultra 3840x2160 | 56 px x9.8 / 83 px x17.5 | 135 px x3.6 / 57 px x3.1; next frame 101 px x4.2 / 115 px x4.5 |
| High 2560x1440 | 83 px x11.5 / 88 px x12.3 | 131 px x3.2 / 110 px x3.7 |
| shafts 0 (Ultra) | | 44 px x3.5 / x6.7 |

Look, Mac (gate storm view, High 100%): at weather time 120 (rain wall ahead of the storm) main draws thin regular
stripes across the whole wall; this branch a soft grey veil with a few broad, uneven shafts, nothing flat or card-like.
At weather time 220 the camera is inside the rain and the far curtains don't show in either build (Dec 9's columns not
reproduced at this camera).

Cost, Mac (bench: gate.sh's lake storm view, demo on, J/22, 12 s, main 5beb47a12 and head alternating x3 in one session):

| tier | main | this branch | difference |
|---|---|---|---|
| High (100%) | 45.0 fps, GPU 21.27 ms | 45.2 fps, GPU 21.18 ms | -0.09 ms |
| Medium | 63.0 fps, GPU 15.70 ms | 63.0 fps, GPU 15.67 ms | -0.03 ms |

Both under 0.1 ms: no measurable cost. Seeds take 1,000 values (`UpdateRainCurtains`), so two of 32 curtains can share
shafts; they stand at different places, so that is not a fence.

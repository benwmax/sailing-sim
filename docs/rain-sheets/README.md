# Gust sheets in the far rain (Dec 18)

Brief: the storm research thread's "gust sheets you can see" (`extra-gust-sheets-far-curtains.md`, Dec 11). Bean moved the
Jan 15 items into the Dec 18 release; this one is cut cleanly if it is not proven and passed by Tue Dec 15, 3 PM CT.

## Why the far curtains

Rain v2's near layers (#897, #917) already carry gust sheets, but nobody could see them: the layers sit 4 to 60 m from the
camera, inside one 55 m band, so a passing band showed only as the whole shower getting a little thicker and thinner.
A sheet you can follow with your eye has to be drawn where a band is smaller than the view: on the far curtains
(`M_RainCurtain`, 2.2 km cards 0.7 to 26 km out).

## What changed

- **`veil` is a field in the world, travelling with the wind.** It was `0.55 + 0.45 sin(...)` along each card, fixed to
  the card and nearly still. Now (`RAIN_CURTAIN_CODE`, mirrored by `RainV2.h CurtainVeilAt`):
  `s = map position . the sheets' direction - their travel + bend(cross-wind position)` and
  `veil = 0.55 (1 + depth b(s))`, with `b` two sizes of 1D value noise (200 m and 525 m cells) on the exact integer hash
  #929 uses, scaled to [-1, 1] with mean 0. So the mean is the old veil's (the same rain on screen, at the same cost),
  only where it sits changes. A thick band every ~800 m on average, lesser ones between, uneven by construction.
- **Bands are ragged arcs, not ruler lines:** `s` is bent by a slow noise of the cross-wind position (up to 300 m along the
  wind, over 3 km cells).
- **One wave with the near rain.** The near layers and the curtains read one clock (`FSheetClock`): the distance the
  sheets have travelled, summed on the sim clock at the wind the rain is in. The near layers wrap it to 1,485 m, the
  curtains to 12,600 m (the noise is made whole over that, so the wrap never jumps).
  - Fixed on the way: the near bands' phase was sim time x the current wind. When the wind changed, every band jumped
    (1 m/s more, a quarter of an hour in: 900 m), and through a front's arrival they raced at hundreds of m/s.
  - The wind the rain is in: with a front (thunderstorm, squall) the outflow behind it (its direction, speed and
    gustiness), otherwise the session's wind. The near layers' lean still follows the session's wind, as on main.
- **Depth follows the gusts:** `CurtainSheetDepth(gust intensity x the wind's speed)`: 0.15 (nearly even) under 1 m/s of
  gusts, 0.5 (3 to 1 between thickest and thinnest) from 2.5 m/s. Thunderstorm outflow, the Mistral and the Ocean gale
  are all about 2.6-3.2 m/s; steady rain under 1.
- **The foot** (mist at the water) is unchanged. It could take a share of the band later if the veils read.
- **The rain wall** (`M_RainWall`) is unchanged.

## Switches (no material rebuild needed to try values)

| Argument | What it does |
|---|---|
| `-SailingRainSheets=0` | the old card-fixed veil: main's picture |
| `-SailingDebugRainSheets` | the band field alone, painted magenta and strong on every curtain with rain (feet hidden); the near layers' bands deep as before; a `Rain sheets:` log line each second |
| `-SailingRainSheetDepth=<f>` | one depth whatever the gusts (0 even, 0.5 three to one, up to 0.95) |
| `-SailingRainSheetCells="<a>,<b>[,<bend>]"` | the two noise cells and the bend in metres (quote it: commas) |
| `-SailingRainSheetFreeze` | holds the bands' clock at 0 (they stay put in the world): the control run for the travel check; the debug log then lists the camera and every drawn curtain's bearing and distance |
| `-SailingRainCurtainPop` | the old pick: a far curtain entering or leaving the 32 drawn pops on or off at once (default: fades over `CurtainFadeSeconds`, 2 s) |
| `-SailingDebugRain` | also logs the `Rain sheets:` line |

The log line: `Rain sheets: t <s>, outflow|session wind from <deg> at <m/s>, gusts <m/s>, travel <m> (near, far), curtain depth, cells, bend`.

## Checks

- `python3 -I Tools/rain/check_rain_sheets.py`: the shader text the ports mirror, RGBA wiring, C++ constants = material
  defaults, mean 0.55 at every depth, p95/p5 2.8 at depth 0.5, whole over the repeat, soft (no steps), travels downwind,
  bent, flat at depth 0, spacing. `check_rain_shafts.py` and `check_rain.py` still pass.
- `SailingSim.Visual.RainV2`: the same properties on the C++ mirror, and the sheets' clock.

## Mac and PC (to do, Tue Dec 15 slot)

1. Rebuild `M_RainCurtain` (`MATERIALS_ONLY=build_rain_curtain`), cook log: no "Failed to compile Material".
2. Proof (check A): `-SailingDebugRainSheets`, camera looking across the wind over open water at the lake thunderstorm,
   stills 2 s apart for 60 s plus a 20 s fixed-step clip. Bands must show, travel downwind at about the log's wind speed,
   uneven, bent. If not: stop, send stills.
3. Look (check B): same camera, debug off, `-SailingRainSheets=0` beside on; a ladder of depth and cells.
4. Other views, cost (main vs head, storm view High and Medium, fair-weather slip pair), PC stripe measure of #929.

Results go here when measured.

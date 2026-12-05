# Rain v2: layered, lit rain that sweeps in sheets with each gust

Storm plan item 1 (the "Storm visuals: deep dive and improvement plan" doc), Dec 18 release, Mac slot Dec 8.
Code: `RainV2.h` (the numbers), `ASailingEnvironment::UpdateRain` / `UpdateRainLight`, `M_Rain` in
`scripts/make_materials.py` (`RAIN_CODE`, `RAIN_GLINT_CODE`). Tests: `SailingSim.Visual.RainV2`,
`python3 -I Tools/rain/check_rain.py` (no engine).

## What was there

Two cylinders round the camera, 4 m and 14 m out, both drawing the same 180 columns of thin streaks at one density. The
far one scrolled at about 29 m/s (three times a raindrop's fall) so it kept up with the near one, which killed the
parallax. In stills the rain read as a few thin, even lines. Rain took the light and the flash in #891 (kept).

## What it does now

**Layers.** Each tier draws a set of rain cylinders, near to far (the deep dive's tier table):

| Layer | Radius | Columns | Streak | Fall | Ink | Tiers |
|---|---|---|---|---|---|---|
| Near | 4 m | 150 (17 cm apart) | 0.9 m | 7.5 m/s | 0.32 | all |
| Body | 12 m | 420 | 0.7 m | 7.5 m/s | 0.26 | all |
| Far | 30 m | 900 | 0.6 m | 6 m/s | 0.20 | High, Ultra |
| Mist | 60 m | 1400 | 0.5 m | 6 m/s | 0.14 | Ultra |

Every layer falls at a raindrop's real speed (the material's scroll is worked out from the layer's height), so near
rain sweeps past fast and far rain drifts: that is where the depth comes from. Streaks wander across their column
(`Jitter`) so they no longer line up like a comb.

**Gust sheets.** Each frame the wind field is sampled 40 m out in eight compass sectors round the camera. A sector whose
wind is over the mean gets thicker rain (more columns carry a streak), a lull gets thinner: density x (1 + 1.6 (gust
ratio - 1)), held to 0.45-1.8. A gust coming down the lake thickens the upwind side first, then all round as it lands,
then thins as it passes. On top, a slow band pattern (55 m and 148 m waves) travels downwind at the wind's speed, so the
thickening visibly moves across the view. `-SailingNoRainSheets` turns the sheets off.

**Light.** `RainColor` is still `SailingLightning::RainGlow` (ambient plus the comfort-limited flash, #891). New: a steady
forward-scatter glint, so rain between you and a low, visible sun goes silver (power 8, about 0.6 of full at 20 deg
off the sun, gone by 60 deg; scaled by the sun's visibility through the clouds; nothing at night). It carries no flash,
so the lightning comfort limits are unchanged.

**No smear.** A streak is never drawn thinner than 1.5 pixels: the material widens it from the screen-space derivative
and lowers its ink to match, so far streaks don't flicker or smear under TAA. The cylinder's UV seam is ignored.

## Switches

- `-SailingClassicRain`: the old two cylinders, old sizes, old look (every new material parameter's default is the old
  formula; `Tools/rain/check_rain.py` holds that at 40,000 samples).
- `-SailingNoRainSheets`: layers and glint, no gust sheets.
- `-SailingClassicRainLight`: the fixed grey of before #891 (also drops the glint).

## Cost (estimate, unmeasured)

See-through layers that fill the screen are paid per pixel, so the layer count is the dial. Medium draws the same two
cylinders as before (net about 0). High adds one (+0.1 to 0.2 ms), Ultra two. The CPU side is eight wind samples a
frame. If the storm gate is short on High, drop High to two layers in `SailingRain::LayerCount`.

## Checks for the Mac (slot Dec 8) and PC

- Mac: `MATERIALS_ONLY=build_rain scripts/make-content.sh` (only M_Rain changes), build, `scripts/test.sh
  SailingSim.Visual.RainV2`, `SailingSim.Visual.LightningComfort`, Smoke. Storm gate (`scripts/gate.sh --scope clouds`).
- Clips (10 s, Medium and High, helm and chase): `-SailingWeather=Thunderstorm -SailingWeatherTime=<in the core>` at
  15, 25 and 35 kn (`-SailingWind=`), with and without `-SailingClassicRain`. Look for: depth (near streaks fast, far
  slow), sheets moving across with the gusts, no smear or shimmer on far streaks, the rain still falling downward.
- One low-sun still into the sun in rain (`-SailingHour=19`, a rain shower facing west) with and without the glint
  (`-SailingClassicRainLight`).
- PC: MSVC build, Visual tests, the same stills on Ultra (4 layers).

## Not in this PR (next steps in the plan)

- The box of real drops near the camera (High and Ultra): a few thousand GPU-placed drops passing your face.
- Cover (Ultra): rain stopped under the boom tent or below decks.
- Painted streak textures: the streaks are still drawn from a formula (no new assets in this PR).

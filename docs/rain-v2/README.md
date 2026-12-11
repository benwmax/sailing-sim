# Rain v2: layered, lit rain that sweeps in sheets with each gust

Storm plan item 1 (the "Storm visuals: deep dive and improvement plan" doc), Dec 18 release, Mac slot Dec 8.
Code: `RainV2.h` (the numbers), `ASailingEnvironment::UpdateRain` / `UpdateRainLight`, `M_Rain` and `M_RainDrops` in
`scripts/make_materials.py` (`RAIN_CODE`, `RAIN_GLINT_CODE`, `RAIN_DROPS_WPO`, `RAIN_DROPS_CODE`; builders `build_rain`,
`build_rain_drops`). Tests: `SailingSim.Visual.RainV2`,
`python3 -I Tools/rain/check_rain.py` (no engine).

## What was there

Two cylinders round the camera, 4 m and 14 m out, both drawing the same 180 columns of thin streaks at one density. The
far one scrolled at about 29 m/s (three times a raindrop's fall) so it kept up with the near one, which killed the
parallax. In stills the rain read as a few thin, even lines. Rain took the light and the flash in #891 (kept).

## What it does now

**Layers.** Each tier draws a set of rain cylinders, near to far: Low and Medium two, High three, Ultra four (see Cost).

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
then thins as it passes. On top, a slow band pattern (55 m and 148 m waves) travels downwind at the wind's speed on the sim
clock (its phase wraps at 1485 m, where both bands repeat), so the thickening visibly moves across the view.
`-SailingNoRainGust` turns the sheets off. (The brief suggested `FWindField::GustFactorAt` at the camera; sampling the
wind's speed in eight sectors 40 m out gives the same gust plus which side it is on, so the far layers show it first.)

**Drop box (Medium and High 1,000 drops, Ultra 2,000; see Follow-up for the look as built).** Real drops passing your face: one instanced quad per drop in a 12 m box
round the camera. `M_RainDrops` places each one from three seeds (set once, a fixed stream) and the sim clock (the fall
at 7.5 m/s plus the wind's drift, wrapped on the CPU), the copy nearest the camera, stretched 18 cm along its motion,
3 mm wide near and widened to 1.5 px further out (ink lowered to match), faded inside 80 cm and at the box's edge. No
CPU work per drop. It takes the same `RainColor` (light and limited flash) as the layers. `-SailingNoRainDrops`.

**Ends of the tubes.** At 35 kn the rain leans about 70 deg, so each layer fades out over its top and bottom 12%
(`EdgeFade`): no rim against the sky.

**Draw order.** The layers draw far to near (`TranslucencySortPriority` 4 down to 1) and the drops after them (5), so
the order never flickers between tubes that all sit on the camera. Rain curtains, the rain wall and spray keep the
engine's default (0), so they draw before the rain round you. Scud cards (batch 1) should stay at 0 or below.

**Light.** `RainColor` is still `SailingLightning::RainGlow` (ambient plus the comfort-limited flash, #891). New: a steady
forward-scatter glint, so rain between you and a low, visible sun goes silver (power 8, about 0.6 of full at 20 deg
off the sun, gone by 60 deg; scaled by the sun's visibility through the clouds; nothing at night). It carries no flash,
so the lightning comfort limits are unchanged.

**No smear.** A streak is never drawn thinner than 1.5 pixels: the material widens it from the screen-space derivative
and lowers its ink to match, so far streaks don't flicker or smear under TAA. The cylinder's UV seam is ignored.

## Switches

- `-SailingClassicRain`: the old two cylinders, old sizes, old look (every new material parameter's default is the old
  formula; `Tools/rain/check_rain.py` holds that at 40,000 samples).
- `-SailingNoRainGust`: layers and glint, no gust sheets.
- `-SailingNoRainDrops`: no drop box.
- `-SailingRainLayers=<n>`: draw n layers (1-4) whatever the tier, to measure the cost per layer.
- `-SailingRainDrops=<n>`: draw n drops (0-6,000) whatever the tier (`-SailingNoRainDrops` still wins).
- `-SailingDebugRain`: logs once a sim second the rain at the camera, whether the layers draw, their strength, the
  ambient and the flash (`Rain debug:` lines). `-SailingRainGain=<f>` (0-20) multiplies the rain's strength, for
  diagnostic stills only.
- `-SailingClassicRainLight`: the fixed grey of before #891 (also drops the glint).
- `-SailingRainLift=<f>` (default 2), `-SailingRainVeil=<f>` (default 0.3): how much light a streak adds and how much it
  dims what is behind it (see "Streaks add light"). `-SailingRainOldBlend`: v2's layers with the old, darkening wiring.
- `-SailingDebugRainFat`: every layer drawn as 24 full-height bands a turn (a check that the layers draw at all); with
  `-SailingDebugRain` each layer also logs `Rain debug layer` lines (registered, visible, offset from the camera, scale,
  material and the parameter values read back).
- `-SailingDebugRainOpaque`: the engine's plain grey on the v2 layers (culling reversed): a grey wall round the camera
  means the layers draw and M_Rain gives nothing; no wall means the layer isn't drawn. The layer lines also give the time
  since each was last on screen.
- `-SailingRainBoldNear`: the near layer's first look (150 columns, half filled, ink 0.32); the default since Dec 6 is
  two thirds as wide and as bright (225 columns, a third filled, ink 0.21), as many streaks, the same length.
- `-SailingDebugRainSheets`: the travelling gust bands alone, deep (0.95; sectors held at the mean, every layer half
  filled), to see them march downwind before judging their strength.
- `-SailingRainLate`: the layers use `M_RainLate`, drawn after motion blur, to test whether the temporal AA averages thin
  moving streaks into a faint veil. Compare with `-SailingAA=0` (no AA) on the same view.

## Why no rain drew (Dec 6)

The eye check saw no rain, v2 or classic, while the layers were registered, visible and fed (an opaque test material on
them drew a wall). M_Rain's Custom nodes read `.w` of vector parameters (`SheetA`, `SheetB`, `SheetWind`, `SunGlint`;
`DropShift` in M_RainDrops) that were wired by their default output, which is RGB (the project's gotcha: vector parameters
go into Custom nodes by their RGBA output). The shader didn't compile and the material drew nothing. Classic rain uses the
same M_Rain with its defaults, so it vanished too. Now they are wired by RGBA (`check_rain.py` checks the wiring).

## Sized for the lean (Dec 6)

Each layer is a cylinder centred on the camera and leaned with the wind (about 61 deg at 25 kn, 69 at 35, 73 at 45). A
level sight line along the wind meets the wall R x tan(lean) along the axis: past the half height, less EdgeFade's ends,
it leaves through the end and sees no rain, so the wide layers showed only across the wind (the storm research thread's
read). v2 now draws every layer tall enough for 72 deg (`RainV2.h SizedHeightM`, `DrawnLayer`): 4 m 38 m tall, 12 m
113 m, 30 m 270 m, 60 m 526 m, with Stretch scaled so the streaks keep their length and fall speed in metres. Seen level
the frame's cover is unchanged; only looking steeply up or down shows more wall.

## Streaks add light (Dec 6 eye check)

The Mac's first eye check (WeatherTime 330, helm view, 25 and 35 kn) saw no streaks with v2 or with classic rain. Cause
(the storm research thread's read, checked against the code): M_Rain is translucent and unlit, with emissive = colour x
streak and opacity = streak, and Unreal's translucent blend multiplies the emissive by the opacity again. A streak of
coverage c over a background b gave colour x c^2 + b x (1 - c): with c at most 0.35 and the colour near the haze's grey,
a slightly darker line, never a lighter one. Real drops are small wide-angle lenses that show the bright sky: a streak is
a light line on anything darker (hull, shore, dark water, cloud base) and nearly vanishes against bright sky.

Now (`RAIN_EMIT_CODE`, `RAIN_OPACITY_CODE`, `AddLight` 1 on v2) a streak gives RainColor x Lift x c + b x (1 - Veil x c).
`AddLight` 0, the material's default and classic rain, is the old wiring exactly (`check_rain.py` holds both). Lift and
Veil are starting values for the eye check. Judge on a dark backdrop within 30 m (sail and hull from the cockpit, a dark
shore) as well as the helm view toward the horizon: light streaks clearly seen against dark, a soft veil against sky.

## Cost (estimate, unmeasured)

Measured on the Mac (storm view of the gate, three alternating runs in one session, mean GPU ms):

| Setting | High | Medium |
|---|---|---|
| `-SailingClassicRain` | 20.79 | 15.91 |
| 2 layers, no drops | 20.55-20.77 | 15.79 |
| 1 layer | | 15.87 |
| 3 layers, no drops (High's default) | 20.66 | |
| 2 layers + 1,000 drops | 20.98 (+0.21) | |
| 2 layers + 2,000 drops | 21.44 (+0.67, 44.7 fps) | |
| 3 layers + 2,000 drops | 21.56 (+0.77, 44.5 fps) | 16.26 (+0.35) |

The layers are free; the whole cost is the drop box. So (storm budget call, Dec 6): Medium two layers, High three, both
without drops; Ultra four layers and 6,000 drops. 1,000 drops on High (`HighDrops`, `-SailingRainDrops=1000`) is the first
extra to come back once plants and foam are measured. The CPU side is eight wind samples a frame.

## Checks for the Mac (slot Dec 8) and PC

- Mac: `MATERIALS_ONLY=build_rain,build_rain_drops scripts/make-content.sh` (M_Rain changes, M_RainDrops is new), build, `scripts/test.sh
  SailingSim.Visual.RainV2`, `SailingSim.Visual.LightningComfort`, Smoke. Storm gate (`scripts/gate.sh --scope clouds`).
- Clips (10 s, Medium and High, helm and chase): `-SailingWeather=Thunderstorm -SailingWeatherTime=<in the core>` at
  15, 25 and 35 kn (`-SailingWind=`), with and without `-SailingClassicRain`. Look for: depth (near streaks fast, far
  slow), sheets moving across with the gusts, no smear or shimmer on far streaks, the rain still falling downward.
- One low-sun still into the sun in rain (`-SailingHour=19`, a rain shower facing west) with and without the glint
  (`-SailingClassicRainLight`).
- PC: MSVC build, Visual tests, the same stills on Ultra (4 layers).

## Not in this PR (next steps in the plan)

- Cover (Ultra): rain stopped under the boom tent or below decks.
- Painted streak textures: the streaks are still drawn from a formula (no new assets in this PR).

## Follow-up (Dec 8): gust sheets you can see, near drops you can see

After the merge (#897), from the storm research thread's read of real footage:

- Gust sheets: +-45% by sector was under what the eye picks out in falling rain. `SheetGain` 3 (was 1.6, held to
  0.35-2.2) and `SheetBandDepth` 0.5 (was 0.35): about 3 to 1 between thick and thin, in gusts and in the bands that march
  downwind. Judge in a clip looking across the wind at a dark shore, after `-SailingDebugRainSheets` shows the bands.
- Near drops: the drop box was measured nearly free on High (1,000-2,000 drops about 0.04 ms) but nobody could see a drop.
  Each was its real 3 mm with the ink lowered to match. A drop by the lens is a thin, bright, long line that shows
  against dark things. Now the box is 8 m (the count within 1-4 m), each drop is 2.5 px wide inside 2 m and 1.5 px by
  4 m at full ink (same add-light blend and Lift as the layers), gone by 6 m (`RainV2.h DropPixelsAt`, `DropInkAt`).
  Judge in a clip while the camera pans (parallax is the reason for the box), then measure again: wider quads cost fill.
  High keeps none until the look passes.

Mac result (Dec 8, 6d4fdfa): the drops read as rain close to the boat in a panning clip (1,000 more natural than 2,000)
and cost nothing measurable on the storm view (High, main vs head x3: 20.52/20.58 default, 20.57/20.47 with 1,000,
20.59/20.60 with 2,000 ms). So High now draws 1,000 by default (`RainV2.h HighDrops`).
The gust sheets at 3 to 1 still don't read as bands, even with `-SailingDebugRainSheets`: the layers sit within 4-60 m of
the camera, inside one 55 m band, so a band passing shows as the whole shower thickening and thinning, not as a sheet
crossing the water. Left there for Dec 18 (the storm research thread's call); a visible marching sheet needs the far
curtains (M_RainCurtain) to carry the bands.

Mac result (Dec 8, bfb0a72, cook clean): Medium with 1,000 drops reads as near rain over hull and sails and costs nothing
measurable (storm view, main vs head x3: 16.19 vs 16.24 ms), so Medium draws 1,000 too (`MediumDrops`; both tiers sit
about 1 fps over the 60 floor on that view). Ultra on the Mac runs about 62 ms a frame at any count, so the count was
chosen by eye: 1,000 and 2,000 read as heavy wind-driven rain, 6,000 as a wall of parallel white streaks that hides the
boat. Ultra draws 2,000 (`UltraDrops`); `-SailingRainDrops=6000` still draws the old count. A 15 s High clip's frame
brightness held steady (85-90 of 255, apart from a lightning flash; two slow ~5% swells 10 s apart): the stronger
sheets read as a steady shower, no pulse or breathing haze, so they stay.

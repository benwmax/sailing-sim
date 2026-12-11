# Rain at dusk: the streaks dim with the light

Storm extra for the Dec 18 release, built Dec 11 2026 (brief: the storm research thread's `extra-rain-dusk-brightness.md`). Code only: no
material change, no label. Stacked on the rain light of `docs/lightning-comfort/rain-light.md`.

## What was wrong

In a storm near sunset the rain glowed. The Mac's stills of main `69b4042b4` on the gate's storm view at hour 17.67
(sun 5.2 degrees below the horizon on Dec 10, lightning off): the scene nearly dark (mean luma 49.7 against 105.6 by day; the
water 17.7 against 71.7) and every streak drawn full white.

`M_Rain`'s `RainColor` is `RainGlow(SceneAmbient, Flash)`. `SceneAmbient` (closed deck x storm darkness x night) has one
time-of-day term, the night ramp `1 - smoothstep(-12, -2, sun elevation)`, written for a clear sky that stays bright
through civil twilight. The rain keeps `lerp(1, 0.08, Night)` of its day glow: 0.97 at -3 degrees (Night 0.03) and 0.78
at hour 17.67's -5.2 (Night 0.24), while the sky behind it lost its light, and the exposure, opening about 3 stops for the dark scene (to the night floor), made the undimmed streaks
brighter still.

A rough check that the game's own light model describes the scene: by the illuminance model (`SceneIlluminanceLux`,
no direct beam) the light under the deck falls about 7.6 stops from +13 to -3 degrees. From the stills: the water's
luma 71.7 -> 17.7 is about 4.4 stops in linear light (gamma 2.2), plus the 3.3 stops the exposure opened, so about
7.7 stops. In step, so the dusk term follows that model with no fitted shape (power 1).

## The change

`LightningComfort.h`:

- `RainDuskLight(SkyLux, RefSkyLux, Power)`: the sky's light now over the same sky's at `RainDuskRefElevationDeg`
  (10 degrees), held to 0..1.
- `RainGlowAtDusk(SceneAmbient, DuskLight, Flash, Floor)`: `RainGlow` with the ambient scaled by the dusk term. The floor
  and the flash's share are applied as before, so a strike still lights the rain by day, at dusk and at night.
- `RainGlow` takes an optional floor (default `RainAmbientFloor`).
- **`RainAmbientFloor` is 0.04 (was 0.08)**, at every hour: the storm research thread's pick from the Mac's ladder (below).

## The look change

Rain at dusk and at night under cloud is now dim: faint streaks that still read as rain in front of a lit shore, and
white only in a lightning flash. From sun 10 degrees up it is exactly as before. Below 10 degrees it already dims under
the deck (0.67 of the day glow at +5, 0.30 at +1), as the light does. The term follows `CloudDarkness`, so the same dimming
applies under a fair sky's rain at a low sun; on a moonlit night only the floor holds the rain (the model's moon term is
tiny against the 10-degree reference). Light rain and Steady rain at
dusk improve the same way.

`ASailingEnvironment::UpdateSun` sets `RainDuskLight` each frame from `SceneIlluminanceLux(elevation, 0, darkness)` over
the same at 10 degrees (the diffuse sky and twilight: the light under a deck). `UpdateRainLight` feeds it to every rain
layer and the near drops. The sky light, `SceneAmbient`, the far curtains and the exposure are not changed.

Model values under the Thunderstorm's deck (darkness 0.85):

| Sun (deg) | Dusk light | Rain glow (share of day grey) | Main |
|---|---|---|---|
| +13 (hour 16) and up | 1 | 1 | 1 |
| +5 | 0.67 | 0.67 | 1 |
| +1 | 0.30 | 0.30 | 1 |
| -1 | 0.03 | 0.04 (floor) | 0.99 |
| -3 | 0.005 | 0.04 (floor) | 0.97 |
| -5.2 (hour 17.67, Dec 10) | ~0.0005 | 0.04 (floor) | 0.78 |
| night | ~0 | 0.04 (floor) | 0.08 |

So from 10 degrees up nothing moves, and from about 1 degree below the horizon the rain sits at its floor, as at night.
The model has no night level of its own (moonless about 5e-7 of the reference, a high full moon about 1e-4), so the
floor is a chosen number.

## Switches

- `-SailingClassicRainDusk`: the light as on main (SceneAmbient alone, floor 0.08).
- `-SailingClassicRainLight`: M_Rain's fixed grey (as before).
- `-SailingRainFloor=<f>`: the dimmest glow (default 0.04). It binds from about -1 degree.
- `-SailingRainDuskPower=<k>`: shapes the term (1: in step with the light; under 1 dims less) for fitting to stills.
- `-SailingDebugRainDusk`: one log line every 2 s: sun elevation, scene ambient, dusk light, floor, flash, the rain's
  colour now and as main would have it.

## Tests

`SailingSim.Visual.RainDusk`: dusk light 1 from 10 degrees up (storm and fair), the storm rain colour there equal to
main's; monotone fall from +13 to -20 degrees under the deck; under a quarter at -3 degrees, at the floor at hour 17.67 (-5.2); the floor at
night as before; the flash's glint the same at dusk as by day; power and clamps.

## Checks (Mac; the storm research thread sees the stills before the PR is marked ready)

1. Dusk ladder on the gate's storm view (High, no demo, TWA 100 held, still after 12 s, `-SailingNoLightning`), main
   beside head: hours for sun +13 (16), +5, +1, -1, -3 (17.67), -6, -10 and full night. Per still: mean luma of a band
   of sky just above the horizon and the 99th percentile in that band. Target: streak/sky within about a quarter of its
   day value at every step; hour 16 identical to main. If the -1 to -6 steps are still too bright, the same steps with
   `-SailingRainFloor=0.03` and `0.02`, and the night still with each.
2. Held flash (`-SailingFlashHold`) at dusk and at night: the rain lights up as on main.
3. Light rain and Steady rain cards: one dusk still each, main beside head.
4. Medium and Ultra: one dusk pair each.
5. Cost: one same-session pair on the storm view, High (one scalar per frame; none expected).

## Results

### Ladder and floor pick (Mac, Dec 11, job p932: main 69b4042b4 vs head 2e064ea38, floor 0.08 and overrides; gate storm view, High, lightning off, stills at 12 s)

Stills page: https://claude.ai/artifact/UscU5d3XQK23RfRhLifBDK

- Sun +12.9: the same as main (the rain colour identical, G 0.58). At +4.4 and +0.3 the rain is dimmed by design (0.67 and
  0.30 of the day glow); the sky band and whole-frame means stay within 0.2 luma of main there only because thin streaks
  hardly move a frame mean, so that is not evidence those steps are unchanged.
- Whole-frame p99, main vs head at floors 0.08 / 0.02 / 0: -1.6 deg 246 vs 165 / 160 / 160; -3.7 deg 245 vs 161 / 106 / 105;
  -6.7 deg 235 vs 125 / 103 / 102; -10.6 deg 185 vs 107 / 104 / 104; night 162 vs 106 / 104 / 104; night, lit marina
  175 vs 116 / 104 / 103.
- Floor pick (storm research thread, from the 1:1 crops, p99 of a water box): at -3.7 deg the brightest streaks over the
  water are 239 on main, 146 at 0.08, 97 at 0.04, 77 at 0.02, 55 at 0, against a sky band mean of about 95 (rain can't be
  brighter than the sky that lights it). Night 73 / 39 / 32 / 5; lit marina 100 / 61 / 46 / 20. At 0.04 the rain is faint
  but reads as rain; at 0.02 it nearly vanishes; at 0 it reads as stopped. Streak-to-sky ratio in the sky band 1.35 at
  -3.7 (1.25 by day).
- Held flash (`-SailingFlashHold`) at hour 17.67 and at night: head = main at every floor (the rain white in the flash).
- Light rain and Steady rain at hour 17.67 (floor 0.08): whole frame p99 128 -> 119 and 125 -> 122 (dark views, thin streaks).
- Ultra at hour 17.67 (floor 0.08): frame mean 65.9 -> 50.6, p99 244 -> 178. Medium pair to be retaken (bright bars on the
  water in the head still: a capture artefact).
- Cost, storm view hour 16, High, same session: 52.3 / 52.2 fps warm, 50.8 / 51.9, 52.0 / 52.1 (main / head): none.

### Final head (00d96151a, floor 0.04)

- Mac (job p932g, page https://claude.ai/artifact/Rxe79vbZZ4M5NTgL8AqMqA): build clean, Visual 194/194 (LightningComfort and
  RainDusk pass), Smoke 41/41, full package with no failed materials; the log shows floor 0.040. Hour 17.67 (Dec 10), main vs
  head, whole-frame mean/p99: Light rain 34.8/129 vs 33.2/119; Steady rain 34.9/125 vs 33.9/121; Medium storm view 51.7/229
  vs 47.8/104 (taken twice, the same to 0.2; no bars); Ultra 57.7/247 vs 48.9/138. Streaks still visible on every still, dim.
  Storm research thread: look PASS.
- PC (job W932, page https://claude.ai/artifact/P5hPkXTNPNbHXF8NcepRB3): MSVC 0 warnings, RainDusk and LightningComfort pass,
  Visual 194, Smoke 41, package clean; dusk stills High and Ultra with no bars, water band luma main to head High 17.9 to
  14.7, Ultra 25.1 to 18.5.

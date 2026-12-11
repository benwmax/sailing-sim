# Rain at dusk: the streaks dim with the light

Dec 18 storm extra (brief: the storm research thread's `extra-rain-dusk-brightness.md`, Dec 11 2026). Code only: no
material change, no label. Stacked on the rain light of `docs/lightning-comfort/rain-light.md`.

## What was wrong

In a storm near sunset the rain glowed. The Mac's stills of main `69b4042b4` on the gate's storm view at hour 17.67
(sun about 3 degrees below the horizon, lightning off): the scene nearly dark (mean luma 49.7 against 105.6 by day; the
water 17.7 against 71.7) and every streak drawn full white.

`M_Rain`'s `RainColor` is `RainGlow(SceneAmbient, Flash)`. `SceneAmbient` (closed deck x storm darkness x night) has one
time-of-day term, the night ramp `1 - smoothstep(-12, -2, sun elevation)`, written for a clear sky that stays bright
through civil twilight. At -3 degrees it is about 0.03, so the rain kept 0.99 of its day glow while the sky behind it lost
its light, and the exposure, opening about 3 stops for the dark scene (to the night floor), made the undimmed streaks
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
  (0.08) and the flash's share are applied exactly as before, so a strike still lights the rain by day, at dusk and at night.
- `RainGlow` takes an optional floor (default `RainAmbientFloor`, unchanged).

`ASailingEnvironment::UpdateSun` sets `RainDuskLight` each frame from `SceneIlluminanceLux(elevation, 0, darkness)` over
the same at 10 degrees (the diffuse sky and twilight: the light under a deck). `UpdateRainLight` feeds it to every rain
layer and the near drops. The sky light, `SceneAmbient`, the far curtains and the exposure are not changed.

Model values under the Thunderstorm's deck (darkness 0.85):

| Sun (deg) | Dusk light | Rain glow (share of day grey) | Main |
|---|---|---|---|
| +13 (hour 16) and up | 1 | 1 | 1 |
| +5 | 0.67 | 0.67 | 1 |
| +1 | 0.30 | 0.30 | 1 |
| -1 | 0.03 | 0.08 (floor) | 0.99 |
| -3 (hour 17.67) | 0.005 | 0.08 (floor) | 0.99 |
| night | ~0 | 0.08 (floor) | 0.08 |

So from 10 degrees up nothing moves, and from about 1 degree below the horizon the rain sits at its floor, as at night.

## Switches

- `-SailingClassicRainDusk`: the light as on main (SceneAmbient alone).
- `-SailingClassicRainLight`: M_Rain's fixed grey (as before).
- `-SailingRainFloor=<f>`: the dimmest glow (0.08). The floor now binds from about -1 degree: at -3 the exposure is open
  about 3.3 stops over the day's, so a streak at the floor reads about as bright on screen as by day while the water is
  about 4 stops darker. If the dusk stills still show the rain too bright against the sky, this is the knob; judge any
  change on the night still too (the rain must not vanish as if it stopped).
- `-SailingRainDuskPower=<k>`: shapes the term (1: in step with the light; under 1 dims less) for fitting to stills.
- `-SailingDebugRainDusk`: one log line every 2 s: sun elevation, scene ambient, dusk light, floor, flash, the rain's
  colour now and as main would have it.

## Tests

`SailingSim.Visual.RainDusk`: dusk light 1 from 10 degrees up (storm and fair), the storm rain colour there equal to
main's; monotone fall from +13 to -20 degrees under the deck; under a quarter at -3 degrees (at the floor); the floor at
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

(To be filled from the Mac's run.)

# Night flash (Dec 6 2026)

## What the Mac saw

The Mac ran a night strike for the rain v2 check (p897o on 8c6795c): Hour 22, WeatherTime 260, chase camera.

- On the first flash frame, 8.7% of the pixels clipped. Nearly all of them were on the sails and the hull, which went
  white for one frame. The sky stayed grey.
- On the next frame, nothing clipped.
- A softer, later strike clipped 0%.
- A held flash (`-SailingFlashHold`) clipped 0.8%.

## Why

The flash fades at 3.5 a second, about 6% a frame at 60 fps, so its first frame is its brightest. The sails and the
hull are near-uniform white surfaces under one directional light, so the share of clipped pixels is a cliff: a few
percent less light takes it from 8.7% to 0%. At night the exposure is open for the dark scene, and the flash light (22 at
full) is the same as by day, so only the peak frame crosses into white.

A first try (PR #916's first head, 7503b01) pulled the exposure band closed while a flash was up. The QA review showed
it could not reach the first frame. Eye adaptation moves the exposure toward its clamp at about 1 EV a second, which is
about 0.02 EV a frame. Under a storm the band is only about 0.36 EV wide anyway. That change was reverted.

## The fix

The flash light is scaled with the night (`SailingLightning::FlashLightScale`, from
`ASailingEnvironment::NightAmount`, the sun's elevation):

- It is unchanged by day, storm or not.
- At full night it is down to `NightFlashLightScale` (0.5), the value set and the value lit.
- Through twilight it is in between.

(The first cut of this head scaled by the scene's ambient share, which a night storm never takes below about 0.04, so
"0.75" lit at about 0.82; QA round 2.)

The change takes effect on the frame it is set and does not depend on eye adaptation. These are unchanged:

- the cloud glow
- the bolt and its light
- the rate cap
- Reduce lightning flashes
- the classic look (`-SailingClassicLightning`)

`-SailingNightFlash=<scale>` overrides the night scale for stills. `-SailingNightFlash=1` is the old light; held-flash
night stills (`-SailingFlashHold`) are now dimmer too, so add `-SailingNightFlash=1` to compare with the old 0.8%.

## Mac sweep (Dec 6, 62e14a4, same strike, 10 fps)

| Night scale | First frame clipped | +0.1 s | Mean luma, first frame |
|---|---|---|---|
| 1 (old) | 8.63% | 1.87% | 140.4 |
| 0.9 | 7.54% | 0.88% | 140.5 |
| 0.75 | 5.08% | 0.22% | 139.5 |
| 0.6 | 2.30% | 0.06% | 139.3 |
| 0.5 | 0.72% | 0.03% | 138.8 |
| 0.4 | 0.04% | 0.01% | 138.1 |

The bolt alone clips 0%. By eye the four stills (1, 0.6, 0.5, 0.4) look nearly the same, a big white burst with sky and
water unchanged. Only the sails change: flat white at 1, cloth shading and a readable sail number at 0.5. 0.5 is the
largest scale under 1%, so it is the default.

## Check

The Mac reruns the same night strike with `-SailingNightFlash` at 1 (old), 0.9, 0.75 and 0.6. For every frame from the
strike to 1 s after, it records the share of clipped pixels and the mean luma.

- Keep the largest scale whose first frame clips no more than about 1%.
- Also run the bolt alone (`-SailingFlashParts=4`) on the same strike: its point light is unscaled, and it should clip 0%.
- If that scale is under 0.6, the night flash becomes visibly dimmer. That is a look call for Bean.

`SailingSim.Visual.LightningComfort` holds the rule.

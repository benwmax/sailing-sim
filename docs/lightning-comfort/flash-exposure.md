# Night flash exposure (Dec 6 2026)

## What the Mac saw

In a night strike (Hour 22, WeatherTime 260, chase camera, rain v2 check p897o on 8c6795c), the first flash frame clipped
8.7% of the pixels. Nearly all of the clipping was on the sails and the hull, which went white for one frame. The sky
stayed grey. The next frame clipped nothing, a softer later strike clipped 0%, and a held flash (`-SailingFlashHold`)
clipped 0.8%.

## Why (read from the code; the Mac's rerun confirms or refutes it)

The exposure follows the scene's own light (VisualPipeline's incident meter, `CameraEV100`). Around that meter the
histogram may move it within a band: a fifth of the band darker, or the whole band brighter (docs/exposure-band). On a
dark night frame the histogram opens the exposure to the bright side of the band. The flash light (22 at full) then
lands on that open exposure, so the white sails clip. Within a frame or two the histogram reads the lit frame and closes
the exposure to the band's dark side, which is where a held flash settles (0.8%).

The flash light is not part of the meter, so nothing closed the exposure before the first frame was drawn. There is
also an order problem: `UpdateSun` sets the band before `UpdateLightning` starts a strike in the same tick.

## The fix

`ASailingEnvironment::ApplyFlashExposure` runs after `UpdateLightning` in the same tick. While a flash is up, it pulls
the band's bright limit (`AutoExposureMinBrightness`) toward its dark limit:

- `SailingLightning::FlashExposureMin` does the pull.
- The pull is complete from a flash level of 0.2 up (`FlashExposureFullLevel`). Every strike's peak is at least 0.35, so
  the first frame is drawn at the exposure a held flash settles to.
- As the flash fades below 0.2, the band opens again, and the histogram brings the night back at its usual speed.
- Below decks the cabin keeps its own open exposure. A fixed EV (`-SailingEV`, capture mode) is left alone.

Nothing else changes: the flash's brightness, the rate limit, the reduced setting and the cloud glow all stay as #887
left them. The fix costs nothing, because it sets one post-process value per frame.

Compare against the old behaviour with `-SailingClassicFlashExposure`, or `-SailingClassicLightning` for the whole old
flash. `-SailingDebugFlash` logs the exposure band on each flash's first frame.

## Check

1. Rerun the Mac's night strike with and without `-SailingClassicFlashExposure`, and record the clipped share on each
   frame from the strike to 1 s after.
2. Target: the first frame clips no more than the held flash (about 1%).
3. Run `SailingSim.Visual.LightningComfort` to cover the rule.

If the first frame still clips with the fix, the engine is applying the exposure a frame late. The fallback is to cap
the flash light by how far the exposure is open (scale it by 2^(MinEV - MaxEV) on the onset frame). That fallback is
also code only.

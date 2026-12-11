# Rain takes the light and the flash

Dec 11 storm item B (Bean, Dec 4 2026: as much storm work by Dec 11 as possible). Stacked on #887 (lightning comfort).

## What was wrong

`M_Rain` (the near and far rain cylinders) is unlit and see-through; its glow is the vector parameter `RainColor`
(0.55, 0.58, 0.62) times the streaks times `Rain`. Code only set `Rain`, so the streaks were the same grey in any light:
right under a storm deck by day (where they were tuned), glowing against the sky at dusk and at night, and blind to a
lightning flash.

## The change (`LightningComfort.h` `RainGlow`, `ASailingEnvironment::UpdateRainLight`)

Each frame, after `UpdateLightning`, `RainColor` is

    base grey x clamp(SceneAmbient / 0.12, 0.08, 1)  +  cool tint x Flash x 0.6 x 0.62

- `SceneAmbient` is the sky light's share of a clear day (closed deck, storm darkness, night), the same product that
  sets the sky light. From a storm deck's daylight (0.12) up the rain keeps today's grey; below it the glow dims, to
  8% on a moonless night.
- `Flash` is #887's comfort-limited flash level: the rain's glint has no pulse of its own, follows the reduced curve
  when Reduce lightning flashes is on, and adds at most 0.37 (0.12 reduced) to the brightest channel.
- `-SailingClassicRainLight` keeps the fixed grey.
- The far rain curtains (`M_RainCurtain`) are not changed.

`SailingSim.Visual.LightningComfort` holds it: rain glints rise at most 3 a second (1 reduced), only with the flash,
within the cap; grey kept at storm daylight and up, dimmer at dusk, a trace at night.

## Checks

Flash stills (storm High, `-SailingFlashHold`) with and without `-SailingClassicRainLight`, plus a dusk rain still
(`-SailingWeather=Thunderstorm -SailingHour=19`); storm gate together with #887 (`scripts/gate.sh --merge`).

## Dusk (Dec 11 2026)

`SceneAmbient`'s night ramp starts 2 degrees below the horizon, so under a storm deck at dusk the rain kept its day glow
while the scene went dark. The glow now also follows the sky's light through sunset: `docs/rain-dusk/`
(`-SailingClassicRainDusk` compares). The floor is now 0.04 (was 0.08).

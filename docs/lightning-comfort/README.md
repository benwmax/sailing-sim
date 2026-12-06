# Lightning comfort: fewer, softer flashes

Bean, Dec 4 2026 (storm visuals plan, question 4): "yes, before" the Dec 11 release. Code only (`Source/`, `docs/`).

## What was wrong

- **Flicker at about 15 Hz.** A strike's flash light was scaled by `0.6 + 0.4 |sin(47 t)|`, a dip every 67 ms, so one
  strike was four or five flashes. The flash light is a directional light, so each dip changes the whole frame.
  Photosensitivity guidance (WCAG 2.3.1; Ofcom and ITU-R BT.1702 for broadcast) allows at most three general flashes a
  second.
- **The bolt's light blinked at 8 Hz.** A ground strike showed its bolt three times in 0.35 s (on 80 ms, off 40 ms),
  and its point light (20 km reach) blinked with it.
- **The flash lit the fog.** `LightningFlash` kept the engine's default `VolumetricScatteringIntensity` of 1. In rain the
  volumetric fog is thick, so the flash whited out the frame (`docs/storm-lumen/stills/flash-new.jpg`).
- **No setting** for players who are sensitive to flashing light.

## The change (`LightningComfort.h`, `ASailingEnvironment::UpdateLightning`)

| | Before | Now | Reduce lightning flashes |
|---|---|---|---|
| Pulses per strike | 4-5 (15 Hz flicker) | 1 | 1, rising over 0.15 s |
| Flashes per second, most | no limit | 2.5 (a strike lights the scene 0.4 s after the last flash at the earliest) | 1 |
| Flash peak | 22 lux x strength (14 with `-SailingClassicStormGrade`) | same | a third |
| Fade | 0.3 s | 0.3 s | about 0.8 s |
| Bolt | 3 blinks in 0.35 s, with its light | shown once, 0.25 s, with its light | shown once, glow half, no light of its own |
| Flash in the fog | full | none | none |
| Cloud glow (M_CloudLayers `Flash`) | follows the flash | follows the flash | a third |

Thunder is unchanged: every strike still rumbles at its own delay, including strikes that don't flash because one did
less than 0.4 s before.

## Setting

Settings > Accessibility > **Reduce lightning flashes** (off by default). Save: `settings.display.reduceFlashes`
(`docs/save/`); an older file reads it off. Command line `-SailingReduceFlashes=0|1` beats the setting (stills); benches
and other measured runs ignore the player's setting.

## Comparing

- `-SailingClassicLightning`: the old flicker, the blinking bolt and the fog glow.
- `-SailingFlashHold` (stills): the first strike held at full flash (a third with reduced flashes).
- `SailingSim.Visual.LightningComfort` steps the rules through a strike every 50 ms at 30, 60 and 144 fps and counts the
  flash's rises: at most 3 in any second, 1 reduced; the classic flicker counts 15-20, so the check would catch it.
- `SailingSim.Save.RoundTrip` holds the new save field.

Diagnosis args: `-SailingFlashHold=<level>` holds the flash at a level (0..1); `-SailingFlashParts=<mask>` keeps only
part of it (1 the flash light, 2 the cloud's glow, 4 the bolt and its light); `-SailingDebugFlash` logs every strike as
"flash" or "held back (comfort gap)", for counting flashes a second over a storm run.

## PC first pass (Dec 4, tree 2c3700d4 + main b0ef20c34)

The held-flash stills of main, #887 and #891 were the same white-out (mean luma 234.7 / 235.6 / 235.6). A held frame
can't show the rate or the length of a flash, but it also shows the fog's scattering of the flash light was not what
whites the frame out (it is off in #887 and the frame did not change). Next: held stills by part (`-SailingFlashParts=1`,
`=2`, `=4`) and by level (`-SailingFlashHold=0.33`, `=0.5`), to find which part and what level whites it out, and a
`-SailingDebugFlash` storm run for the rate.

## The cloud glow (PC, Dec 4, 0337d6f8f)

Held stills by part: flash light only 109.7, cloud glow only 235.5, bolt only 104.8, no flash 105.9 (mean luma). The
cloud's own glow (`M_CloudLayers` `Flash.w`, emission linear in it) is the white-out. Sweep of the glow's level
(`-SailingFlashHold=<level>`, everything and cloud only alike): 0.03 125, 0.06 147, 0.1 167, 0.15 182, 0.2 193.
The glow is now held to `CloudGlowShare` 0.06 of the flash (about +40%, contrast kept; reduced flashes a third of that);
`-SailingCloudFlash=<share>` overrides for stills, `-SailingClassicLightning` keeps the full glow. Bean picks the level.

Night flash exposure (Dec 6): a strike closes the exposure from its first frame, so sails and hull no longer clip white for a frame at night: [flash-exposure.md](flash-exposure.md).

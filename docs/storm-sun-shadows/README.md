# No sun shadows under a closed storm deck

Storm plan extra (brief: the storm thread's `dec18-briefs/extra-storm-sun-shadows.md`, Dec 5 and Dec 10 2026). Code only:
no material, no asset.

## The problem

The sun light keeps an intensity floor of 0.35 so the storm sky stays grey, and `ASailingEnvironment::UpdateSun` takes
the direct light off the scene with the light's diffuse scale (`Direct = CloudShade / Intensity`, specular = Direct
squared). Since Perf 2 that scale moves in steps of 0.04, because each change rebuilds the light and its shadow cache.
Coming down from sunshine it can rest one step above what is wanted: on the gate's lake storm view (weather time 200)
the Mac read applied diffuse 0.04 with cloud shade 0.00 (Dec 10, main 79074a1df).

So the light kept casting full shadows. The Mac's stills show a near-black, hard-edged shadow of the sails and hull on
the water in a thunderstorm with heavy rain. A real storm deck casts no shadow at all. The shadow on the water is far
darker than 4% of the sun could make it, so the water's shading probably darkens by the shadow term more than the
diffuse scale lights it (to be confirmed on the Mac with `-SailingStormSunShadows=1`, below).

Cost on the gate's storm view with every shadow off (`-SailingCVars=r.ShadowQuality=0`, Dec 10, warm-up + 5 alternating
rounds): High 45.3 -> 52.4 fps (-3.08 ms), Medium about 63 -> 72.6 fps (about -2.2 ms). This PR turns off only the sun's
shadows, so its own saving has to be measured.

## The change (`StormSunShadows.h`)

1. **Snap to 0.** `SailingSunShadows::NextDiffuse`: when the wanted Direct is under 0.01 the applied scale goes to
   exactly 0, the way it already snaps to exactly 1 in sunshine. Otherwise the 0.04 steps are unchanged.
2. **Shadows follow the light.** `SailingSunShadows::FRule`: the sun's shadows go off once the applied scale has been
   exactly 0 for 3 s (sim clock), and at least 5 s after they last came on. They come back the frame the wanted Direct
   passes 0.02, and the applied scale is held at 0 on that frame, so the shadows exist before any sunlight shows. Coming
   back is never delayed: there is no frame with sunlight and no shadows (the tests count them).
3. `UpdateSun`: `bShadows = Elevation > 2.0 && SunShadowRule.bOn` (the horizon rule is unchanged).
4. **Fresh start.** The sun's smoothed visibility used to start at full sun and take about 4 s to fall, so a session
   that began under the deck (the gate's storm view, a weather card) lit the boat and cast the hard shadow for about 7 s
   (the Mac's first run logged OFF at sim 7.17 s in every storm round). It now starts from the cloud map's first real
   sample, and again after a weather-time jump of more than 2 s; on that frame (`bFresh`) the rule turns the shadows off
   at once when nothing is wanted, and the scale snaps to 0 the same frame.

It follows the light, not the weather's name: Direct is the cloud map's transmittance toward the sun, so it rises when
the deck breaks or a low sun shines in under the shelf. Lightning, moon and bolt lights never cast shadows and are
untouched. A gale under a clear sky gets nothing from this.

Each change logs one line: `Storm sun shadows OFF|ON at sim <s>: wanted direct, applied diffuse, cloud shade, sun
elevation`.

## Switches

| Argument | What it does |
|---|---|
| (none) / `-SailingStormSunShadows=2` | Snap to 0 and the shadow rule |
| `-SailingStormSunShadows=1` | Snap to 0 only; the sun keeps its shadows (does the water's shadow follow the diffuse scale?) |
| `-SailingClassicSunShadows` or `-SailingStormSunShadows=0` | As before this change |

## Tests

`SailingSim.Visual.StormSunShadows.Snap`, `.Rule`, `.NoFlicker`, `.ClockBack`, `.FreshStart`: the old rule rests above 0 and the new
one reaches 0; the shelf arriving turns the shadows off about 3 s after the light goes; the deck breaking brings them
back on the frame Direct passes 0.02 with the scale still 0; a ragged shelf edge (light every 2 s) never turns them
off; at 20, 60 and 144 fps no frame is lit without shadows; a session that starts (or jumps) under the deck turns them
off on its first sample.

## Measured (Mac job p930, head 495bb6f58, before the fresh start)

Gate storm view (DEMO=1, J/22, 12 s), warm-up + 5 alternating rounds in one session; fps / GPU ms:

| View | main 79074a1df | head | head classic |
|---|---|---|---|
| Storm High | 45.3 / 21.15 | 48.9 / 19.34 | 45.2 / 21.12 |
| Storm Medium | 62.2 / 15.86 | 68.9 / 14.28 | 63.5 / 15.55 |
| Slip High | 44.3 / 21.71 | 44.0 / 21.78 | |

The OFF line came at sim 7.17 s, inside the 12 s window; after it the frame traces give about -2.8 ms on High and
-2.3 ms on Medium, as with every shadow off (Dec 10: -3.08 / -2.48). The fresh start (item 4) moves OFF to the first
cloud-map sample.

Stills, same frame (TWA 100 held, 6 s warm-up, High, no HUD, no lightning), the Mac's read: main shows the hard,
near-black shadow of sails and hull on the water; this change removes it (water evenly lit, sails flat); with
`-SailingStormSunShadows=1` (scale exactly 0, shadows kept) the shadow is still there, as dark as main's. So the
water's darkening follows the sun's shadow map, not the diffuse scale: switching the shadows off is what fixes the
look. No visible change in the fog round the boat.

## The switches pop, and why no fade fixes it (Mac p930b, p930d, p930e)

The Mac's clips show both switches as a pop: the boat's shadow on the water vanishes in one frame at OFF and comes
back at full darkness after ON. Two fades were built and measured on a held `-SailingCloudShade=0.05` frame and
then taken out again, because neither changed the water's shadow at all (shadow box about 40, lit water about 82
in every case): the light's `ShadowAmount` (051f4f2c3) and a widening source angle up to 20 deg (505851988).

p930e found the reason. The dark patch is Single Layer Water's own sun scattering: the engine's water shader lights
the in-water scatter with the view's main directional light colour (intensity times colour, the storm's 0.35 floor),
multiplied by the raw shadow term. `DiffuseScale` only scales the deferred lighting of opaque surfaces, and
`ShadowAmount` and the source angle don't reach that term. Only `r.ShadowQuality=0` (or `CastShadows` off) removes
the patch; volumetric fog, Lumen reflections, VSM, ray tracing and the SLW reflection modes don't. Any fade on this
path changes the lit lake too (the light's intensity, which also lights the storm sky, or M_WaterV4's scattering):
that is a change to the storm look, kept out of this PR.

## Accepted for Dec 18, and what waits for Jan 15

Bean chose on Dec 10 (card "Ship the storm shadow fix on Dec 18 with its two blinks?") to ship this as built. The two
blinks are known and accepted: the boat's shadow on the water vanishes in one frame when the shadows go off as the deck
closes, and comes back full-dark in one frame when they come on as it breaks (the PC's real-time clips, W930V).
Turning the shadows back on costs one slow frame on the PC: 34.6 ms on High, up to 67.4 ms on Ultra (two frames over
33 ms); turning them off is clean on both machines.

Measured on the gate's storm view (Mac p930f, main 79074a1df vs 1d701cafb, warm-up + 5 alternating, shadows off at
sim 0.45 s): High 45.6 to 52.6 fps (-3.03 ms GPU), Medium 63.2 to 73.2 fps (-2.12 ms). Three deck-breaking traces on
each showed no hitch added by this change.

Jan 15 notes:
- A water-side fade (M_WaterV4's in-water sun scattering, or the light's intensity with the sky's share moved
  elsewhere). It changes the lit lake under every storm, so it is a look change for Bean to judge with stills.
- In thunderstorms, wait up to about 15 s for the next lightning flash and switch on the flash frame, which hides the
  blink (nothing for storms without lightning or with flashes reduced).

## Post-launch water fade

`-SailingStormWaterFade` enables an experiment on V4 water using the default full shadow rule.
Classic and snap-only modes keep the original water. Shadow scheduling and the sun's intensity stay unchanged.

As direct sunlight drops from 25% to 2%, the material transfers the water body's scattering to a diffuse
approximation driven by the cloud-dimmed sunlight and local water colour. At full fade the raw shadow has
no body scattering to multiply. Foam, reflections and extinction keep their existing paths. The transfer
reverses over at least one simulation second after shadows resume and fades out near the horizon.
The diffuse coefficient of 0.06 is an initial estimate. Check overall brightness and shallow water as well
as the boat's shadow. The cost of restoring the shadow map on Windows still needs measurement.

Regenerate `build_water_v4` with the rest of the post-launch water changes. Run
`SailingSim.Visual.StormSunShadows.WaterFade` and the [standalone checks](../gpu-spray/README.md#post-launch-fixes).
Capture identical storm arrivals and clearings with the flag off and on. Compare the hull shadow, nearby
open water, deck and sky on both machines. Use the shadow ON/OFF log's water fade value to locate the frames.

## Still to measure (Mac)

- Gate storm view, High and Medium, main against this head and the head with `-SailingClassicSunShadows`, warm-up + 5
  alternating rounds. One fair-weather view (High slip): no change expected.
- The log line on the gate's storm view: shadows OFF within the warm-up.
- Same-frame stills (TWA 100 held, 6 s warm-up, High, no HUD, no lightning): main, head, head with
  `-SailingStormSunShadows=1`.
- Clips: the shelf arriving (no visible change when the shadows go) and the deck breaking (shadows back before the
  light, no pop). Frame time at each change: no hitch over 33 ms.
- Fog round the boat (the sun keeps a 0.05 volumetric scattering floor under the deck), night, and the horizon rule.
- `gate.sh --scope all`: no view but storm and rain views should change.

Results go here once measured.

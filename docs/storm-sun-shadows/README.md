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

5. **Fade.** The Mac's clips of 495bb6f58 (p930c) showed both switches as a pop: the water's shadow kept full darkness
   until OFF and vanished at once, and after ON it came back at full darkness about 2 s later under a storm-dark sky,
   because it ignores the diffuse scale. The sun's `ShadowAmount` now follows the wanted Direct (`ShadowAmountFor`:
   Direct / 0.3, full from 0.3; steps of 0.05, snapping to exactly 0 and 1), so the shadow thins to nothing before OFF
   and grows in with the light after ON. `-SailingNoSunShadowFade` compares.
   The Mac's p930b (051f4f2c3, held `-SailingCloudShade=0.05`, weight about 0.5) found `ShadowAmount` alone does
   **not** lighten the water's shadow (shadow box 40.6 with the fade, 40.4 without, 40.7 on main; lit water about 84).
   So the same weight now also widens the sun's source angle (`SourceAngleFor`: the light's own angle at weight 1, up to
   20 deg at 0, exact at both ends so sunshine never rebuilds the light): a softer, wider penumbra that should thin the
   hard shadow before OFF. `-SailingSunShadowFade=<mask>` picks the levers (1 amount, 2 angle, 3 both: the default).
   Each step logs `Storm sun shadow fade at sim <s>: weight, shadow amount, source angle, wanted direct, mask`.
   Whether the water honours the source angle is the next Mac check.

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
| `-SailingNoSunShadowFade` | No fade at all (= `-SailingSunShadowFade=0`) (the switch alone, as on 495bb6f58 and 51766e801) |
| `-SailingSunShadowFade=1` / `=2` / `=3` | Fade the shadow amount only / the source angle only / both (default) |

## Tests

`SailingSim.Visual.StormSunShadows.Snap`, `.Rule`, `.NoFlicker`, `.ClockBack`, `.FreshStart`, `.Fade`: the old rule rests above 0 and the new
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

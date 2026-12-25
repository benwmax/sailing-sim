# Rain hits on the water: rings, stipple and two gentler rains

Bean, Dec 8 2026: "visible raindrop hits on the water surface, especially when the weather is rainy but not stormy."
Plan: the Claude Doc "Raindrop hits on water: research and plan" (approved Dec 8, both steps). This is step 1.
Code: `RainHits.h` (the numbers), `RAIN_HITS_CODE` in `scripts/make_materials.py` (spliced into `V4_SHADE`, the water's
pixel code), `AWaterSurface` (the `RainHits` and `RainHitsP` parameters), `FWeatherSystem::SetRainRate`, `ESailSky::LightRain`
and `SteadyRain`. Tests: `SailingSim.Visual.RainHits`, `SailingSim.UI.RainSkies`,
`python3 -I Tools/rain/check_rain_hits.py` (no engine).

**Not compiled and not seen yet.** This was written in the cloud. The Mac has to rebuild `M_WaterV4`
(`MATERIALS_ONLY=build_water_v4`), read the cook log, and look at it before any number here counts.

## What was there

`M_WaterV4` drew one size of ring in 40 cm cells out to 80 m, lit by the rain's 0-1 amount: about 3 rings per square metre
per second in a sprinkle and 14 in the Rain preset, where real rain lands hundreds to thousands of drops. The rings were
added before the glassy calm's smoothing, which then took 85% of them away, so a mirror (where rings show best) showed
them least. They were the same in a calm and a gale. Far off the water took a flat grey tint by the rain's amount. The
only steady rain in the game was the Rain preset: 18 mm/h in 14 kn, which is heavy rain on chop.

## What it does now

Everything is counted from the rain's rate with Marshall and Palmer's drop sizes (`SailingRainHits::HitsPerM2S`):

| Rain | Drops over 1 mm, per m2 per s | Drops over 2 mm |
|---|---|---|
| 1 mm/h (sprinkle) | 153 | 4 |
| 5 mm/h (steady) | 728 | 56 |
| 18 mm/h (the Rain preset) | 1,989 | 295 |
| 50 mm/h (a storm's core) | 3,953 | 882 |

**Rings (near).** Each drop over about 2 mm leaves a ring of capillary waves (ripples a few centimetres apart) that
spreads for about a second. Two or three sizes of cell (0.35, 0.6 and 1 m; lives 0.8, 1.1 and 1.4 s), a ring in a new
place in its cell each life, as many cells lit as the rate asks for until every cell has one. Slopes only (no colour).
They fade with the local wind, read from the gust map so a lull shows more than a puff: full on a calm, half at 7 kn, a
fifth at 14 kn. They are added after the calm's smoothing, and hidden where a boat's wake has broken the surface.

**Stipple (near).** Each drop over about 1 mm throws up a pale speck (its crown and jet) for 70 ms and leaves a pock, in
6 cm cells, each layer on its own turned grid. Specks are 4 to 12 mm across, most of them small, a tenth to a half as
bright as foam, and dimmed by the share of the pixel they fill. This is the fizz of steady rain. It keeps most of its
strength in a breeze. (The first build drew every speck as a 14 mm full-white disc: on the Mac's stills of 2dc9f6e it
read as hail at 18 mm/h and up, and the discs fell into rows on Medium where the pixels were long.)

**Fizz (middle distance).** Past the near specks the big drops' splashes are drawn as dots in the eye's own frame
(bearing and drop below the horizon, cells about six pixels wide), because a splash stands up off the water and stays
about as tall as wide however flat the view. The camera position they hang from moves in 2 m blocks, so a moving boat
does not drag them over the water. Cells light as often as big drops land in their patch of water, up to a share that
grows with the rate (5% in light rain, 30% in a downpour), in any wind, out to the tier's stipple reach. The small
drops' pocks also roughen the water whatever the wind. (Second build, 6633385, had only the near specks: on the Mac's
stills windy water in 18 and 50 mm/h looked dry past 10 m and nothing read as a hit from the helm.)

**Far.** Once a pixel is wider than a ring's crests (about 1 to 3 cm) the rings stop being drawn and their mean square
slope goes to the roughness instead: rained-on water goes matte and loses its mirror. Once a pixel is as long as a speck's
cell (4 to 9 cm along its longer side) the specks stop, and a pale veil by their count (12% at most, 40% of it under
drawn specks) takes the old flat tint's place. Half the rings' roughness stays under drawn rings, so the water does not
change from mirror to matte in a band at the rings' reach. Both handovers go
by the pixel's footprint, so nothing smaller than a pixel is drawn (no shimmer by design; the Mac's panning clip checks).

| Tier | Ring sizes | Rings to | Stipple layers | Stipple to |
|---|---|---|---|---|
| Low | (keeps `M_Water`) | | | |
| Medium | 2 | 12 m | 1 | 30 m |
| High | 3 | 15 m | 2 | 40 m |
| Ultra | 3 | 20 m | 2 | 60 m |

Nothing runs in dry weather: the block branches on the rain amount.

## Two gentler rains

The Sky row now reads Clear, Fair, Overcast, **Light rain**, **Steady rain**, Rain, Storms, Fog, and there are two new day
cards. Both run the Rain preset held at their own rate (`FWeatherSystem::SetRainRate`), under a paler, higher deck with a
longer view:

| Sky | Rate | Card | Visibility | Deck darkness |
|---|---|---|---|---|
| Light rain | 1.5 mm/h | 3 kn SW, 09:00 | about 9.7 km | 0.36 |
| Steady rain | 5 mm/h | 7 kn E, 11:00 | about 7.8 km | 0.41 |
| Rain (unchanged) | 18 mm/h | (the Sky row) | 4 km | 0.5 |

Old saves keep their meaning (the new skies are last in `ESailSky`; saves name skies).

## Switches

- `-SailingClassicRainHits`: the old rings and flat tint (the material's defaults).
- `-SailingRainHits=<gain>`: the new hits' strength (1: true to life, the default).
- `-SailingRainHitsPlan=<ring sizes>,<ring reach m>,<stipple layers>,<stipple and fizz reach m>`: a tier's plan from the
  command line, for pricing each part (0 sizes: no rings; 0 layers: no near specks; reach 0.01: no specks or fizz).
- `-SailingDebugRainHits`: draws them without the wind and footprint fades (is it drawing at all), and logs the counts
  every 120 frames ("Rain hits: ...").
- `-SailingRainRate=<mm/h>`: holds the Rain preset at a rate (with `-SailingWeather=Rain`), for the look grid:
  `-SailingWeather=Rain -SailingRainRate=5 -SailingWind=6`.

## Checks still owed (Mac and PC)

1. Rebuild `M_WaterV4`, cook, and grep the package log for "Failed to compile Material" (the editor does not show it).
2. By eye, from the helm, the chase camera and a low camera: rain 1.5 / 5 / 18 / 50 mm/h by wind 0 / 6 / 14 / 25 kn.
   Rings clear on the calm at 1.5 and 5; fizz at 5 and 18; no rings worth the name at 25 kn; no lattice, no shimmer when
   panning; caps and wakes stay clean. `-SailingDebugRainHits` first if nothing shows.
3. Cost, main against head and `-SailingClassicRainHits`, alternating, three runs, one session: the gate's lake storm view
   and the fair-weather slip view, Medium and High. Budget: 0.10 ms Medium, 0.15 ms High in rain; nothing in dry weather.
4. PC: MSVC build, the tests, Ultra stills at 4K, the two cards and the Sky row from the menu.

## Post-launch rain fronts and spray

`-SailingRainFront` makes rain on V4 water follow a moving thunderstorm or squall.
The fit samples a 6 km line through the camera along the front direction four times per simulation second.
It refines the 10%, 50% and 90% crossings, then moves the edge at the front speed between fits for synthetic weather.
A camera jump over 25 m or a rewind forces a fresh fit. One straight transition approximates the strongest
edge. Curved radar cells and multiple rain bands can disagree with the result. Uniform rain keeps its normal coverage.

The spray is a pale contribution to the water surface in heavy rain, strongest looking across the water.
It builds over about 30 m. It adds no airborne particles.

| Switch | Comparison |
|---|---|
| `-SailingNoRainLine` | Keep the spray with uniform coverage |
| `-SailingRainMist=0` | Remove the spray. Gain defaults to 1 with the front enabled and 0 otherwise |
| `-SailingRainProbe=1` | Show local rain amount on the water |
| `-SailingRainProbe=2` | Show only the spray contribution, scaled to full contrast before foam saturation |
| `-SailingDebugRainHits` | Log hits and front geometry. This also changes hit visibility, so omit it from final captures |

Both probes log the sampled and fitted camera rain, signed edge offset along travel, half width and bearings.
Use bearings only when the line is on. From dry water look toward the wet bearing and reverse from inside the rain.

### Verification

From the repository root, run `python3 -I Tools/rain/check_rain_hits.py` and the standalone profile check.

```sh
out=$(mktemp -d)/weather
clang++ -std=c++17 -ISource/SailingPhysics/Public -ISource/SailingSim/Public \
  Tools/rain/check_weather.cpp Source/SailingPhysics/Private/{Storm,Waterspout,WaterspoutLook}.cpp -o "$out" && "$out"
```

After the launch jobs finish, regenerate in the weather checkout with
`MATERIALS_ONLY=build_water_v4,build_cloud_layers,build_cloud_cache,build_rain_late,build_rain_drops_late`.
Run `SailingSim.Visual.RainWeather.Materials`, `SailingSim.Visual.RainLine`, `SailingSim.Visual.RainBlur`,
`SailingSim.Visual.WaterspoutLook.Below` and `SailingSim.Visual.StormUnderside`.
Check both cooks for shader failures. Capture the same thunderstorm arrival from helm and raised cameras
with each probe, then with probes off and each effect disabled in turn. Check the moving edge against the curtain,
the near drops against sunlit water and the cloud horizon for seams. Compare frame times at matched quality and weather.

## Later

Splash sprites from the near drop box, bubbles, and tuning for the open sea.

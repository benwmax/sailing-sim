# Hurricane weather (storm plan O7)

Storm visuals plan item O7, early start for the Jan 15 2027 update (Bean, Dec 4 2026: the Dec 18 release goes out without
it). Bean's answer on the storm deep dive: "a then b": the hurricane as free weather on the open sea first, outer bands
Force 9-10, switchable from the Conditions screen like the other weather; a frigate set piece later. Waterspouts are a
separate item (O9). This first version runs on today's Gulf and coast maps, not the coming Miami-Bimini-Nassau map.

## In plain words (for Bean)

- **What you get.** Pick the **Hurricane** card (or the Hurricane sky) on any open-sea world. A category 1 hurricane sits
  about 120 km (75 miles) away in the Gulf, slowly coming closer. You start in its outer bands: 45 kn (Force 9) from the
  east-southeast, gusting to about 56.
- **What happens.** A rain band sweeps over within a few minutes: the sky goes dark, the rain closes the view to under a
  mile, the wind picks up a few knots and gusts harder. Ten minutes later it passes and the gap between bands is grey and
  windy but you can see again. Another band comes about every 45 minutes. Over an hour the storm comes some 10 km closer
  and the wind builds to about 49 kn; over two hours, 51 kn.
- **The sea.** Real outer-band seas are 6-7 m. With big seas on (the default since #949) the cap is 12 m
  (`ASailingGameMode::kBigSeasHurricaneCapM`) and never binds: about 6 m at the start, about 8 m at the eyewall. With big
  seas off (the classic 480 m ocean draws about 5 m well) it stays 5 m.
- **The wind speed slider** picks how close the storm is: 35 kn puts you farther out, 60 kn much closer in. The **wind
  direction slider** turns the whole storm around you so that the start has that wind. The gusts slider is only a label:
  the storm makes its own gusts.
- **The eye.** The storm has a real calm eye and an eyewall (75 kn, torrential rain). You only meet them in the test set
  piece for now (`-SailingHurricaneEye=<minutes>`): the storm is sped up so its eye passes over you in that many minutes,
  the wind dies to nothing in the eye, then comes back from the other side. That is the seed of the frigate set piece.
- **Sound.** A rushing sound follows each rain band; the eyewall has a deeper roar that fades in the eye
  (`HurricaneSound.h`, `-SailingNoHurricaneRoar`). See [the audio checks](../natural-sound/README.md#hurricane-rain-bands-and-eyewall).
- **What's not in yet:** lightning (hurricanes have little), storm surge, waterspouts (their own item), a ship-sized set
  piece, sky clouds beyond the 64 km weather map.

## How to turn it on

| Where | What |
|---|---|
| Conditions screen | **Hurricane** card ("45 kn ESE · outer rain bands · very big seas"), open-sea worlds only (Galveston Bay, the Gulf passage, Marseille, the Texas coast). The Sky row gets **Hurricane** on those worlds too. On the lake it falls back to the lesson day, like the Ocean gale. |
| Command line | `-SailingWeather=Hurricane` (start 45 kn from 115 deg unless `-SailingWind=` / `-SailingWindFrom=` say otherwise) |
| Set piece test | `-SailingHurricaneEye=<minutes>`: the start on the storm's track, the eye reaching her then (time-compressed) |
| Sea cap | `-SailingHurricaneSeaCap=<m>` (default 5; 0 = none) |
| Sky | `-SailingClassicHurricaneSky` keeps the plain stratus deck (no bands or eye in the sky) |

The HUD and the logbook name where you are: "Hurricane, outer bands", "Hurricane, rain band", "Hurricane, eyewall",
"Hurricane, eye". The game log has one `Hurricane zone:` line per change (time, wind, rain, distance from the centre).

## The model (`Source/SailingPhysics/Public/Hurricane.h`, `FHurricane`)

Plain functions of place and time in the map frame (+X north, +Y east, metres). Its offline twin is
`Tools/weather/hurricane_profile.py`: the same formulas, a table, a picture (`--map out.ppm`), `--self-test` and
`--golden` (the numbers `SailingSim.Physics.Hurricane.Golden` holds the C++ to; they agree to the printed decimals).

- **Wind** (10 m, 10-minute mean). Holland (1980): `V(r) = Vmax sqrt((Rmax/r)^B e^(1-(Rmax/r)^B))`, with Vmax given at
  the surface. Default storm Vmax 75 kn (about 81 kn as the National Hurricane Center's 1-minute wind: category 1),
  Rmax 30 km, B 1.4 (Holland's pressure drop for these: 33 hPa). Cyclonic (counterclockwise seen from above); surface
  inflow 22 deg outside 1.5 Rmax (Zhang and Uhlhorn 2012's mean), easing to 10 deg at the eyewall. The track adds
  0.55 x its speed x V/Vmax along the track (the right-hand side is the stronger). A rain band adds 8% to the mean.
- **Gusts.** 3 s gust over the mean 1.25 at sea (WMO 2010's at-sea conversion, 1.23), 1.35 in a band. The weather sets
  `GustIntensity` from it; the puffs are steady (rolls in a shallow, 600 m boundary layer).
- **Rain bands.** Three trailing logarithmic spirals, pitch 15 deg (observed 10-20), from 1.8 to 8 Rmax, turning once in
  three hours, with convective cells strung along them (strengths 1, 0.75, 0.6). At a fixed point in the outer bands a
  band passes about every 48 minutes and lasts about 10 (measured with the script). Eyewall: a ring at 1.05 Rmax,
  60 mm/h. Bands up to 25 mm/h. Central dense overcast to 3.5 Rmax (4 mm/h), showers to 10 Rmax (1 mm/h). Clear eye
  inside 0.6 Rmax.
- **Sky.** `DeckPresence`: the eyewall, the bands (solid wherever they rain), the central overcast, and a broken deck (0.45)
  between the outer bands; zero in the eye. `FWeatherMap::DeckPresence` (a hook, quarter resolution) makes the stratus
  layer's presence follow it, so bands and the eye show in the volumetric clouds. Low deck (base 450 m, top 4 km), scud
  under it, outflow cirrus over it. Cost on the worker: about +55 ms per 2 s repaint (875 to 930 ms standalone).
- **Sea.** Wind sea: JONSWAP fetch-limited growth on an equivalent fetch of about the distance to the centre (50-300 km;
  waves in a moving storm stay under its wind: Young 1988), capped at fully developed. Swell: Hsu et al. (2000),
  Hmax = 0.2 dp (hPa), falling off as sqrt(2 Rmax / d), Tp 11-14 s, from the centre's direction. Both are scaled together
  under `kSeaCapM` (5 m), and rounded (0.25 m, 0.5 s, 5 deg) so the FFT ocean is not reconfigured every frame. They go
  through the existing `FWeatherState::WindSeaHsM/WindSeaTpS/SwellHsM/SwellTpS/SwellFromDeg` into `FOceanParams`
  (`ASailingGameMode::UpdateOcean`): the same path the mistral uses. The FFT seas thread keeps that interface and will
  say when the cap can rise (its design target: Hs to 15 m, Tp to 17 s). It did (#934/#949): 12 m with big seas on.
- **Placement** (`PlaceForWind`). The storm is put so the start has the chosen wind (speed and direction, solved through
  the asymmetry and the band boost), with the boat 45 deg right of the track ahead of the centre (the right-front quadrant:
  the storm closes in over the hours and the wind builds), and the bands' phase picked so a band reaches her about four
  minutes in. The eye set piece puts her dead ahead on the track and sets `TimeScale` so the centre arrives on time; the
  asymmetry keeps the real 5 m/s track speed.

### Numbers along a line east-west through the default storm (script output, uncapped sea)

| east km | kn | from | rain mm/h | wind sea Hs | swell Hs |
|---|---|---|---|---|---|
| -113 | 43.6 | 336 | 9.9 (band) | 3.9 | 4.8 |
| -30 | 69.7 | 349 | 59 (eyewall) | 4.1 | 6.7 |
| 0 | 0 | | 0 (eye) | | |
| 30 | 80.3 | 171 | 59 (eyewall) | 4.7 | 6.7 |
| 113 | 48.2 | 159 | 1.0 | 4.3 | 4.8 |
| 240 | 29.9 | 159 | 0.3 | 3.9 | 3.3 |

## How it plugs in

- `EWeatherPreset::Hurricane` / `ESailingWeather::Hurricane` (last, so saves and int uses keep their meaning).
  `FWeatherSystem::SetHurricaneStart(knots, from, eyeMinutes)` places the storm (Configure keeps the values).
  `FWeatherState::Hurricane` carries it; `LocalizeHurricane(X, Y, T, cap)` sets the single values (wind, gusts, rain,
  cloud, darkness, visibility, the sea) to the boat's; `RainRateAt` reads the storm anywhere (rain curtains follow the
  bands with no change of their own).
- `FWindField::SetHurricane`: where active, the mean wind at each point is the storm's (`HurricaneMean`), on the same
  height profile, with the puffs, turbulence and shifts riding on it; `ReadableAt` and `MeanSurfaceRoughnessAt` too, so the
  wind maps on the water show the bands' stronger wind. `ApplyToWind` copies it from the state.
- Game mode: `ApplyWeatherSettings` places the storm from the session's wind and direction (or the command line, or
  45 kn from 115 deg). `UpdateWeather` shifts the storm's T0 onto the sim clock and localizes at the boat before the wind
  field is set; the session's wind, direction and gust label are not laid over it; Easy mode's gentler gusts still apply.
  The spray haze (`SprayHaze.h`) takes the horizon at these winds as it does in a gale.
- Front end: `ESailSky::Hurricane` (after Gale), the Hurricane card (`bOceanOnly`), the Sky row on open-sea worlds,
  `IsOceanOnlySky`, `FitConditionsToWorld` (back to the lesson day on the lake). The open sea's slider tops are now 60 kn
  and 75 kn gusts (were 40 and 50 for the Ocean gale; the lake keeps 30 and 40). Loading look Grey. "What to expect" says
  what it is and what to do in plain words.

## Tests

`SailingSim.Physics.Hurricane.{Golden, Profile, Placement, RainAndSea, Weather, WindField}`,
`SailingSim.Visual.HurricaneDeck`, `SailingSim.UI.Hurricane.Card` (card, sliders, lake fallback, expect text, save by
name). `SailingSim.UI.SessionFlow` counts eight presets. Offline: `python3 -I Tools/weather/hurricane_profile.py
--self-test`. The physics tests were also run in the cloud against a stand-in for the automation framework (all pass); the
Unreal build and the UI test need the Mac.

## Checks asked of the machines

- Mac: build (0 warnings), `scripts/test.sh SailingSim.Physics.Hurricane`, `SailingSim.Visual.HurricaneDeck`,
  `SailingSim.UI.Hurricane`, `SailingSim.UI`, `SailingSim.Save`, `SailingSim.Smoke`; stills of the Conditions screen with
  the card (Gulf); `-SailingWorld=Gulf -SailingWeather=Hurricane` stills at 0, 4 and 15 min (gap, band, gap) from the
  chase and helm-eye views; the eye set piece (`-SailingHurricaneEye=20`) at 15, 19, 20, 21 min; storm-view fps on
  Medium and High against the Ocean gale; then a long Gulf soak in the hurricane (J/22 demo, 1 h: no crash, memory, fps,
  the boat's state at the end).
- PC: MSVC build and the same tests; a 1 h Gulf hurricane soak; Ultra stills of a band arriving.

## Open questions and next steps

1. The sea cap rises when the FFT seas layout lands (that thread sends the number its checks support).
2. Band frequency (every ~48 min) and strength are first numbers: tune against the stills and Bean's eye
   (`kBandPeriodS`, `kBandArms`, `kBandMmH`).
3. AI traffic still sails in a hurricane; real boats would be in harbour. Decide whether the card turns traffic off.
4. The frigate set piece (b): the eye set piece's time compression plus a scripted scene.
5. The big Miami-Bimini-Nassau map: move the default storm to its waters when it ships.
6. Sounds (the band's roar), lightning in the eyewall, and the storm's own loading still.

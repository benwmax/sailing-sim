# Ocean gale pack

Dec 2026, for the Dec 11 slice release. Bean, Dec 4 2026 (storm visuals deep dive, question 6): "let users turn this
storm on on the ocean like they can other weather settings". Plan: the Claude Doc "Storm visuals: deep dive and
improvement plan", the storm switch and item O3. Source and docs only.

## A1. The Ocean gale card

The Conditions screen has a seventh card, **Ocean gale**: 35 kn gusting 45 from the south-southeast (160 deg), November,
13:00. It runs the prologue's gale, `EWeatherPreset::Mistral` (a 3.3 m wind sea on a 1.2 m older sea, Hs about 3.5 m,
light rain from a low deck and a squall line), through a new sky, `ESailSky::Gale` (`WeatherPresetFor` returns
`ESailingWeather::Mistral`).

- **Open sea only.** `FSailPreset::bOceanOnly`; `USailSessionSubsystem::PresetAvailable(Preset, World)` gates it the way
  `bGalvestonOnly` gates the bay's sea breeze. A world is open sea when its bake says `"ocean": true`
  (`SailCatalog::FWorld::bOcean`, `SailCatalog::IsOceanWorld`): Galveston Bay, the Gulf passage, Marseille and the Texas
  coast; not Lake Ray Hubbard. On the lake the card reads "Open sea only" and can't be chosen.
- **Sky row.** On the open sea the Sky row has a seventh choice, Gale (after Fog). Picking it in a breeze (under 28 kn)
  brings the card's 35 gusting 45.
- **Sliders.** The wind slider's top is 40 kn on the open sea (30 on the lake) and the gust slider's 50 (40 on the lake),
  so the card's wind shows as it is (`WindMaxKn`, `GustMaxKn`).
- **A gale never reaches the lake.** `FitConditionsToWorld` puts conditions a world can't sail (the Gale sky, carried over
  from the sea) back to the lesson day, keeping the lake level, and holds the wind under the world's slider tops. The
  Conditions screen calls it when it opens and `StartSession` before a session starts.
- **Direction.** The mistral's own wind is from 320 deg: on the Texas coast that is off the land, and the ocean mask
  (`docs/gulf-swell/`) shuts the big sea out. The card blows from 160 deg, onshore on the Texas coast and on Marseille's.
  The game mode sets the card's direction as the weather's prevailing wind (`FWeatherSystem::SetPrevailingFrom`), so the
  mistral's sea (`SwellFromDeg`) comes with it.
- **It holds.** Uncued, the mistral's squall line arrives at 4 minutes and the gale clears from 5.5 minutes (the wind
  eases 12%, the deck breaks, visibility opens to 25 km). Outside the prologue (`!bScene`) the game mode cues the clearing
  for never (`CueClearing(1e18)`): the squall line still comes through, then the gale stays as the player chose it.
- **What to expect** says: "A gale at sea: waves of 3 to 4 m (10 to 13 ft), flying spray, rain, and a squall line about
  four minutes in. Small boats can capsize and keelboats can be knocked flat: reef (make the sail smaller) before you
  go out." The loading screen uses the grey look.
- **Saves.** `Gale` is the last value of `ESailSky` and the save file writes skies by name (`"sky": "Gale"`), so older
  saves load unchanged and a gale save loads back to the gale. (An older build reading a gale save falls back to Fair.)

The game mode knows the card by the applied conditions' sky (`bOceanGale`, set from a session and from in-game Apply and
previews, put back with a preview). Only then does the mistral hold and take the card's direction for its sea; the HUD
and the logbook call it "Gale", not "Mistral" (`GetWeatherDisplayName`). `-SailingClassicOceanGale` keeps the uncued mistral
(its own direction for the sea, clearing at 5.5 minutes) for comparisons. The prologue and `-SailingWeather=Mistral` runs
are unchanged.

## A2. Spray haze (plan item O3)

In a gale at sea the wind tears spray off the crests and the horizon goes white: the WMO's Beaufort table has spray that
"may affect visibility" at Force 9 and visibility "affected" at Force 10. Ours kept a clear horizon at 35 to 40 kn.

`SailingSprayHaze::VisibilityKm(mean wind)` (`Source/SailingSim/Public/SprayHaze.h`) is the visibility the spray allows.
The game mode puts it under the weather's own in `UpdateWeather` (after the storm's rain), so the fog
(`FHaze::FogDensity`), the far lights and the HUD agree. The thicker of rain and spray wins (a minimum).

| Mean wind | Visibility the spray allows |
|---|---|
| under 30 kn | no limit |
| 30 kn | 60 km (no change in any storm or gale) |
| 33 kn | 10 km |
| 35 kn (the card) | 4 km |
| 40 kn | 2 km |
| 48 kn (Force 10) | 1 km |
| 64 kn and up | 300 m |

Log-linear between the points. Starting numbers, to be tuned against stills; not measured. Keyed on the **mean** wind (a
sea's haze builds over minutes, not in a gust) and on **open sea worlds only** (`FLakeData::bOcean`), so the lake
thunderstorm, its look and its storm gate are untouched. The mistral's own 6.5 km under its deck becomes about 4 km at the
card's 35 kn. `-SailingClassicSprayHaze` turns it off.

Cost: none on the GPU (it moves fog that is already drawn).

## Tests

- `SailingSim.UI.OceanGale.Card`: the card, its worlds, the sliders, fitting to the lake, the session's weather, the
  caption and the loading look.
- `SailingSim.Save.OceanGale`: a gale session round-trips; every older sky loads as it was; the enum's numbers.
- `SailingSim.UI.OceanGale.Weather`: the mistral with the card's direction and the clearing never cued holds its wind and
  its sea's direction half an hour on; the uncued one clears.
- `SailingSim.Visual.SprayHaze`: the curve, never rising with the wind, and how it is applied.
- `SailingSim.UI.SessionFlow` now counts seven presets.

## Checks asked (Mac and PC)

- Mac: build, `SailingSim.UI`, `.Save`, `.Career`, `.Smoke`, `.Physics` quick, the new tests. Conditions screen stills at
  100% and 130% on the lake (card disabled) and on the Texas coast (card on). A 5 minute free sail in the gale on the Gulf
  passage, J/22 and one small boat (Sunfish or Hobie 16), stills from the helm and the air with and without
  `-SailingClassicSprayHaze`. A lake storm still with and without it (identical). Storm gate. Gale fps is a record, not a
  gate (no ocean storm gate yet).
- PC: MSVC build, UI and Save tests.
- Known risk: the first time players can take any boat into a 3.5 m sea in free sail. Capsizing is expected; a crash, a
  boat flung into the air or a stuck boat is a blocker.

# Invented names in player-facing text

Bean, Dec 3 2026: "we do need to avoid real business / boat names for now." He picked plain descriptive names.
Players see the names below; code, save files, dev arguments and file lookups keep the real ones, so saves and scripts
don't break. If a licence lands later, the boat names are one function (`Sailing::BoatDisplayName`).

## Boats

| Code name (`BoatTypeName`, `EBoatType`, save id) | Player name (`BoatDisplayName`) |
|---|---|
| J/22 (`J22`) | Club Keelboat 22 |
| Sunfish (`Sunfish`) | Club Dinghy 14 |
| ILCA 7 (`ILCA7`) | Racing Dinghy 14 |
| Catalina 22 (`Catalina22`) | Weekender 22 |
| Catalina 30 (`Catalina30`) | Cruiser 30 |
| Hobie 16 (`Hobie16`) | Beach Cat 16 |
| Corsair 880 (`Corsair880`) | Trimaran 29 |
| Leopard 45 (`Lagoon42`, the legacy save id) | Cruising Cat 45 |
| Maxi 100, Bluebonnet, Commonwealth, Lacewing 11 | unchanged (already invented); Bluebonnet's card says "Racing yacht · 1937", never "J-Class" (a 2024 trademark filing) |

Where the player name shows: the boat screen and showroom (`SailCatalog::Boats`), the pause menu's boat row, race
entries ("Club Keelboat 22 3"), the logbook's boat and "Underway ... in the ..." line, and the spinnaker and reef status
lines. `FBoatConfig::Name` and `BoatTypeName` stay the code names (logs, reference checks, ship-walk files, ship rigs).
`USailingSettings::MatchBoatName` (`-SailingBoat=`) tries the code names first, then the player names.

In lessons, tips and the quiz the boats are "the club keelboat" and "the club dinghy" (or "a small dinghy").

## Places

| Real | Player text | Save id kept |
|---|---|---|
| Rush Creek Yacht Club | Lakeside Yacht Club (in the career: "Lakeside race committee", "Lakeside junior program") | `rush-creek-yacht-club` |
| Off Rush Creek, open water | Off the club, open water | `off-rush-creek-open-water` |
| Chandlers Landing | East shore marina | `chandlers-landing` |
| Galveston beach, Pleasure Pier (Gulf checkpoint) | Galveston beach, the pier | none (checkpoint) |

The lake's launch spots carry an explicit `"id"` in `RayHubbard.json` (written by `Tools/terrain/build_rayhubbard.py`),
which `SailCatalog` reads before deriving one from the name. The map frame's origin and code comments still say Rush
Creek: it is where the origin is, not text a player reads. The Blue Heron Sailing School was invented already.

Logbook files are named by the world's name when the sail began, so sails logged before the rename are files named
`... Lake_Ray_Hubbard__Rush_Creek_YC_.json`. The files are left alone; `FLogbook::ListLabel` shows them as "Lakeside YC".

## Charted names

The chart data keeps the real NOAA, Light List and OSM names. What a player reads goes through
`SailingChart::PlaceName`: the bearing readout (U) and the chart's landmark labels. It swaps the businesses in the
Galveston and Gulf aids (yacht clubs, marinas, a hotel, terminals, a power company) for plain words and shows offshore
platforms charted by operator code ("APACHE-GA-301") as "Platform". Add a business to its list when a new world brings one.

## ASA

The game is not affiliated with ASA: the boat card says "Coastal cruiser", not "ASA 103"; the career says "a basic keelboat
course". The Gallery's lesson-boat tag (dev only) is "Lesson boat".

## Checks

`SailingSim.UI.BoatNames`, `SailingSim.UI.PlaceNames`, `SailingSim.UI.ContentNames` (career, lessons, tips, quiz, world
cards and spots; notes, conventions and id lists are skipped).

Not covered: textures and models (the sail insignia is already made up, `scripts/make_sail_marks.py`), and dev-only
strings (traffic scenarios, reference checks, logs).

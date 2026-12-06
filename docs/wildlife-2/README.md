# Wildlife Phase 2: water life (Dec 2 2026, draft)

Phase 2 of the wildlife plan (Bean's plan doc "Wildlife plan: accurate animals for each sailing area",
https://claude.ai/artifact/CZNpXuF7h14SXZxj6j6MCY). After the Dec 11 release: nothing here merges before it (freeze).
This first part (2a) is the logic, its tests and the standalone check; the drawing (2b) needs the Mac and is listed under
Next.

## What a sailor will see

From each world's table (`Content/TerrainData/<World>.wildlife.json`, Phase 0: the fish, turtle, shark and ray rows):

- **Jumping fish.** Galveston's striped mullet: two or three jumps in a row, 0.3 to 1 m up, often landing on their side
  with a slap, the bay's classic splash. Marseille's thicklip mullet in the harbours. On Ray Hubbard, gar rolling up to
  gulp air (a back and a swirl) and carp and buffalo splashing in the spring shallows. Off Marseille in summer, now and then
  a devil ray's leap and flat landing.
- **Schools.** Shad flickering and flipping at the surface, and boils when white bass drive them up (half the schools).
  Menhaden and anchovy as nervous water, a dark flickering patch. Jacks, Spanish mackerel, tuna and bonito bursting
  through bait, the bait spraying out of the water ahead of them. A school drifts, grows, holds and fades over 30 s to a
  few minutes.
- **Birds over the fish.** Gulls, terns, pelicans and shearwaters passing within 1 km of a boil or nervous water go to it,
  wheel low over it and dip or plunge into it, and move on when the fish go down: the birds give the fish away, as they do
  for real sailors.
- **Fins.** A shark's dorsal fin cruising 10 to 30 s near the Gulf beaches, jetties and passes (rare, Bean Nov 24), and
  now and then a spinner shark's spinning leap instead. Off Marseille in early summer, the ocean sunfish's tall fin
  flopping side to side in calm water.
- **Turtles.** Sliders, cooters and softshells popping a head up by the docks and in the lake's shallows, a few times, a
  few metres apart; a sea turtle's head and the top of its shell near the Texas jetties and off Marseille (rare).
- **Splashes and rings.** Every jump leaves an exit and an entry splash (a flat landing throws a sheet; bait a few tiny
  drops), every surfacing and dive a swirl, and each a ring that creeps out at a few tenths of a metre a second and fades.
  The birds' plunges and landings get the same. Rings show on glassy to light water and are gone by about 16 kn.
- **Reactions.** A boat run through a school scatters it (a last flurry of bait away from her, then gone); bait in the
  shallows scatters off the bow of a boat making 3 kn or more; fins and turtle heads go down when a boat comes close
  (30 m for sharks, 25 m for lake turtles, 20 m for sea turtles).

More at dawn and dusk, in season only, fewer in rain, and hidden by a breeze's chop (whitecaps from about 12 kn); a boil
still shows through it, mostly by its birds.

## How it works

- `Sailing::FWaterLife` (`WaterLife.h`, plain C++ on the sim clock, map frame like `FBirdFlocks`). Each table animal makes
  events as a Poisson process at `FWaterProfile::EventsPerKm2Hour` per km^2 of its habitat inside its seeing range
  (`SeeM`: 2,200 times its length up to 1.5 km for jumpers, 300 m for a lake turtle's head), times the month's weight,
  `ActivityAt` (jumpers and schools 1.6 times at dawn and dusk) and the weather. An event is one fish's run of jumps, one
  school, one fin's cruise or one turtle's surfacings. Profiles are by species (`WaterProfileFor`): start values from the
  plan, to tune against video as the birds were.
- Output for the renderer: `Draw()` (bodies: a fish in the air pitched along its parabola and rolled when it lands flat,
  a rolling back, a fin, a head, a shell; nearest in view first within `WaterLifeBudgetForTier`: Low 4 bodies and 24
  rings, Medium 8 and 48, High 16 and 96, Ultra 24 and 160; each body keeps its `Key` while it lives, for the instance
  pools and motion vectors), `Splashes()` (new this frame, by kind, for the spray system's presets) and `Rings()`.
- `Feeds()` hands the schools feeding hard enough to `FBirdFlocks::SetFeedingSpots`; `FBirdFlocks::StepFeeding` sends a
  passing flock of a feeding style to the nearest one within 1 km (terns 9 in 10, gulls 8, shearwaters 7, pelicans 6),
  circles it low (5 to 12 m by style) and dives three times as often as a tern's usual circle. The circle stays over the
  fish (it used to drift downwind with the wind like a thermal's, 300 m off them in five minutes); a boat coming into it
  breaks it up (#867's `CircleAwayFromBoats`) and the flock leaves those fish to her (`FeedSkipped`) instead of wheeling
  straight back and breaking off again round and round her (`SailingSim.Wildlife.WaterFeeds` sails a boat up and lies
  to on the fish).
- Water checks use the habitat map's 50 m cells and, through `FWaterLife::SetHeightAt`, the terrain itself: without it
  5 to 10% of the Vieux-Port's mullet splashes landed on the quays.
- Its own random stream (`HashCombine(seed, ...)`): adding water life moves no bird.

Fixed on the way: terns and ospreys circling over a shore dove into the dry ground (wildlife-check found 448 of 860
splashes ashore at Clear Lake in October once they were counted). A plunge now needs water under the bird.

## Birds by the day, the season and the weather (2c)

Bean, Dec 2: "do animal behaviors change seasonally and with storms? and time of day". The counts already did (each
bird's months, its activity by the sun, rain and wind, soaring only in thermals). Now what the birds do changes too:

- **Roost flights at dawn and dusk** (`RoostCommuteAt`, `CommutesToRoost`). From about an hour before sunset into dusk
  most new flocks of cormorants, pelicans, gulls, herons, egrets and terns are on their way to the roost; from first
  light to an hour after sunrise, out from it. Each bird's roost lies one way in a world (`RoostBearingOf`: a place, the
  same every day). They cross the band in lines and vees at 8 to 90 m, bigger than by day (up to twice), and half the
  gulls' evening flights come down on the water on their way and stay the night as a raft. Lone hunters (ospreys) and
  dusk feeders (skimmers) don't commute; swallows, soarers, shearwaters and rafting ducks stay where they are.
- **Shelter ahead of a storm** (`StormWarning`, `SeekShelter`; the game passes the gust front's distance, speed and
  heading in `FWildlifeConditions`). The warning rises from 20 minutes before the front to full at 5 minutes and eases
  off as its rain goes by (gone 6 km behind it). The anvil ends the thermals half an hour ahead: soaring birds go first.
  Each flying flock turns for the nearest shore or harbour the way the front travels at its own moment, low and fast,
  and drops into cover there; fewer arrive. Swallows come out low just ahead of the front (insects brought down by the
  outflow) and go once it is through. Rafts on the water and herons on the bank sit it out. Migrants fly on.
- **Migrant passes in spring and fall** (`MigrationPassage`, `MigrationBearing`). In a bird's first and last months
  (weight 0.5 or more beside a month of 0.2 or less) big flocks pass high over, north from February to June, south from
  July to January, on the day's own heading within 35 deg: pelicans at 150 to 450 m (half kettle up in a thermal first
  on a sunny day in light wind, then glide off in a line), cormorants and ducks in vees, gulls loose. About 1.5 an hour
  a bird by day (`MigrantPassesPerHour`, by the month's weight), over the expected flocks and numbered apart
  (`MigrantFlockIds`) so the rest come and go as before. A sky-only bird (Franklin's gulls) is all passage.
- The trips' random numbers are hashes of the flock's seed (`TripRand`) and births' of the run's and the frame's, so a
  flock that makes no trip is laid exactly as before, and noon in a month with no passage is unchanged.
- Tests (`WildlifeTests.cpp`): `SailingSim.Wildlife.RoostFlights` (94% of airborne cormorants within 45 deg of the roost
  at dusk, 93% the other way at dawn, 32% at noon; 67 gull flocks down on the water on their way),
  `.StormShelter` (gulls in the air 621 to 21 in the front's last 3 minutes; soarers gone; swallows 705 to 1,020; ducks
  on the water 456 to 188 as fewer arrive; every bird back to its expected flocks after), `.MigrantPasses` (April north,
  October south, every pelican pass over 60 m and on the heading, kettles, none in July). Over six more seeds each the
  same checks pass. `scripts/wildlife-check.sh all` passes on all five worlds.

## Running it

- `scripts/wildlife-check.sh` now runs water life beside the birds (`--no-water` leaves it out) and fails a run whose
  events stray from the table's rate (a Poisson count: 4 sigma or 35%), whose bodies or rings pass the budget, with more
  than 1 in 100 splashes (or 2) on dry land, or anything not finite. `--species` lists each animal's events against its
  rate here now. All five worlds pass, moored (January, April, July, October, 10 am) and sailing (April and July).
- Tests: `SailingSim.Wildlife.WaterTables`, `.WaterJumps`, `.WaterWhen`, `.WaterReactions`, `.WaterFeeds`,
  `.WaterBudget` (`Source/SailingSimTests/Private/WaterLifeTests.cpp`). The bird tests are unchanged and pass.

## Numbers (wildlife-check, July, 10 am, 9 kn, moored, 10 minutes a spot)

| World | Events an hour round the camera | Mostly | Water update |
|---|---|---|---|
| Ray Hubbard | 45 to 125 | gar rolls and carp splashes 45 to 107, shad schools 2 to 4, turtle heads 6 to 21 by the docks | under 0.01 ms |
| Galveston Bay | 1,200 to 2,700 | mullet runs (one every 1.3 s within 900 m off the open bay), menhaden 1 to 21, jacks 0.5 to 4, sea turtles and fins 0.1 to 0.5 | under 0.01 ms |
| Gulf passage | about 2,850 | as the bay, more jacks (5.6) | under 0.01 ms |
| Marseille | 100 to 130 in the harbours, under 2 offshore | thicklip mullet; sunfish and devil rays rare offshore | under 0.01 ms |

## Next (2b, the drawing: Mac, after the release)

- Bodies: `Tools/blender/build_water_life.py` (mullet, gar back, shad, jack, tuna, devil ray, shark fin, sunfish fin,
  turtle head and shell; 100 to 400 triangles, measured lengths), imported like the birds to `/Game/Wildlife/Water`
  (`M_WaterLifeMid`: body flex in the vertex shader from `Flex`, a wet sheen).
- `AWildlifeActor` runs `FWaterLife` beside the flocks (`SetFeedingSpots` before the flocks' update, `AddBirdSplashes`
  after), with an instance pool per shape keyed by `Key` as the birds' are.
- Splashes through the spray system's drops, sheets and mist at fish sizes; rings as a ring decal or in `M_WaterV4`
  like the rain rings; inside the wake grid round the player's boat, splashes as small pressure patches.
- Still to do in Phase 2: perched birds on markers and pilings, the near birds' animation (the plan's AnimToTexture check
  on Metal). Stills at 3, 15 and 60 m on the Mac, Ultra stills on the PC.

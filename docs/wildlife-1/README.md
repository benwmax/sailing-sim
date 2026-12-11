# Wildlife Phase 1: the distant birds (Nov 25 2026)

Phase 1 of the wildlife plan (Bean's plan doc "Wildlife plan: accurate animals for each sailing area",
https://claude.ai/artifact/CZNpXuF7h14SXZxj6j6MCY). Bean put it in the Dec 11 release (Nov 25, "we can do it!"); the
near birds, fish, dolphins, sharks and the fin whale stay after it.

## What a sailor sees

Birds within 2 km of the camera, from each world's table (`Content/TerrainData/<World>.wildlife.json`, Phase 0): the
right birds for the month, more at dawn and dusk for the ones that feed then, fewer in rain or over 20 kn, none at
night. Each flies its style: pelicans in lines just over the waves, gulls hanging in the wind and resting on the water,
terns and gannets circling and plunging, cormorants fast and low, shearwaters banking over the wave tops, vultures and
raptors circling high, herons standing in the shallows, swallows and swifts zigzagging low, ducks and coots in rafts.
Resting birds take off when a boat comes inside their flush distance and land again 200 to 400 m on. A raft whose stay
runs out while a boat is sailing at it (inside 500 m, headed to pass within its flush distance plus 60 m) waits for her,
so sailing at a raft ends in a flush: at 2.5 kn a raft 400 m off used to leave on its own first about 4 times in 10 (the
Nov 26 reel rehearsal sailed 680 s at rafts without one flush). About a third of
the travelling flocks fly past within 40 to 120 m of your boat (the games players praise for wildlife put it near the
player); when you arrive, the ones on their way are already partway in, 80 m to 1 km out, so the first comes by within
seconds at most spots, not after the two or three minutes a flock from 2 km takes.

## How it works

- `Sailing::FBirdFlocks` (`Wildlife.h`, plain C++ on the sim clock): spawns and retires flocks so each bird's count in
  view follows the table (the expected number from its habitat's area inside 2 km, the month, the hour and the
  weather, steered by how long its flocks stay), steps leaders and members (each bird follows the path of the one ahead
  in lines and vees), flushes resting flocks, and returns what to draw within the tier's budget: birds in the camera's
  view first (out of view a bird ranks as if four times farther), then nearest first. The nearest inside 400 m get the
  bodies' budget; every other bird, a big flock's overflow close by included, is a quad within the far budget.
- `Sailing::FWildlifeHabitatMap`: 50 m cells over 8 km round the camera, classed from the terrain into open water,
  channel, offshore, far offshore, shallows, shore, harbour and cliffs, with each cell's highest ground or tree top
  (a 5 x 5 grid over the cell plus half its steepest step: Marseille's cliffs climb 30 m between corners).
- `AWildlifeActor` (game): builds the map on a worker when the camera is 1.5 km from its centre (or the tide moves
  0.3 m), feeds the flocks the month, local hour, sun, rain and wind at the camera and every boat (sailboats and power
  vessels flush birds), and draws them:
  - quads (far birds, and any bird under 12 pixels across): the engine's 1 m plane turned to the camera, x along the
    span as the camera sees it, `M_BirdFar` drawing the silhouette (body, wings bent at the wrist, the style's dihedral
    and crank, the wingbeat), every stroke held half a pixel fatter so a far gull's wing doesn't average away. A bird
    under two pixels keeps a two-pixel quad (both ways: a bird crossing the view is drawn in the middle of a widened
    quad) and thins its dithered cover by the same share. Far birds are drawn bigger than life
    (`Sailing::BirdSeenScale`): a pixel of a 1920-wide view at 90 degrees spans about 3.6 arcmin where the eye resolves
    about 1, so a gull 500 m off that a sailor sees plainly would draw under 2 pixels. The scale runs from life size
    under about 100 m to twice past about 600 m (the distances scale with the pixel: less on a finer screen), as flight
    sims enlarge far aircraft; bodies take it too, so a bird keeps its size as it turns from a quad into a body, and its
    size on screen never shrinks as it comes closer (Mac stills of Nov 26: unscaled, the nearest birds in view at 180 to
    330 m were 1 to 2 pixel specks at 1440 x 1080).
  - bodies (birds inside 400 m within the bodies' budget and 12 pixels or more across): `SM_Bird_<Style>`, 136 to 152
    triangles (`Tools/blender/build_birds.py`),
    `M_BirdMid` beating the wings about the shoulder in the vertex shader, folding them along the back when resting,
    swinging a heron's legs down to stand. Until the bodies are imported every bird is a quad.
  - plumage per species: `Sailing::BirdLookFor` (back, underside, wingtips; field-guide tones).

Budgets (far / mid / near): Low 100 / 20 / 4 (all quads), Medium 200 / 40 / 6, High 300 / 60 / 12, Ultra 500 / 100 / 20.
Instanced (components at an identity transform, instances placed in the render's world, as the spray and drip pools
do: each frame only the ones drawn this frame or the last, the parked rest again after a 500 m move), unshadowed, out of
the distance-field, Lumen and ray-tracing scenes. Sending every instance of every pool each frame cost the PC up to
0.85 ms of game thread at Ultra 4K on the lake (540 quads; Nov 26, 50cc95bc), GPU +0.12 to 0.23 ms. Plan budget 0.5 ms GPU and
0.3 ms game thread on High; the logic's update is 0.05 to 0.25 ms at the 99th percentile in `scripts/wildlife-check.sh`.

Each bird keeps its instance (`AWildlifeActor::FBirdPool`, by `FBirdDraw::Key`, its flock's id and its place in the
flock) for as long as a pool draws it, and each instance is sent with what it held the frame before, so TSR and motion
blur see the bird's own motion. A new bird takes the lowest free instance and is sent as a jump (its previous transform
its own), as is every instance when the render's origin moves. Before (Nov 27 reel take, Ultra, TSR): instances were
handed out nearest first each frame, so they jumped between birds, had no motion vectors, and TSR left every near bird
fuzzy with smeared wings; with AA off the same frames were hard-edged. Moving the instances alone made no visible
difference (Mac stills of Nov 27, main against it at 30 to 80 m): the smear is the wings, which beat in the vertex
shader. So a body also sends its wing phase, amplitude and fold of the frame before (`AWildlifeActor::MidPrevWing`), and
`M_BirdMid` beats the wings from them for the previous frame (`PreviousFrameSwitch`), so the wings' own motion is in the
motion vectors. The far quads stay as before: no previous transforms, and `M_BirdFar` not marked Has Pixel Animation.
With both (b49b7af4), the PC's 4K film take of a far pelican lift (Nov 29, inputs 954eb483) drew the far birds soft and
blotchy with dark speckled halos, and speckle on the water where they rose; main's were crisp. A bird flies to its slot in the flock no faster
than 1.5 times the flock's speed (opening out of a circle, joining the line after a take-off): before, birds 60 m from
their slots crossed at 40 to 160 m/s.

## Flight fixes (Dec 2 2026, for the Dec 11 release)

Bean, Dec 2: flapping had long gaps, birds just over the water glided farther than they could, some flapped too fast and
robotically, all in step or nearly, and circling flocks circled for ever, like vultures. On the same hour of December
at Ray Hubbard (a stand-in round lake, a boat at 2 m/s, every bird drawn), before and after:

| | Before | After |
|---|---|---|
| Pelicans' glides starting under 2 m | 5.9 s on average, 6.0 s longest | 0.4 s on average, 1.5 s longest |
| Pelicans' glides from 2 to 5 m | 5.8 s, 6.0 s | 0.9 s, 3.0 s |
| Pelicans' glides circling over 40 m (thermals) | 5.7 s, 6.0 s | 11.3 s, 24.8 s |
| Gulls' flapping bouts | always 3.0 s | 2 to 5.5 s (6 to 16 beats) |
| Biggest change of a wingbeat's depth in one frame | 1.0 (a full beat to held wings at once) | 0.18 |
| Two cormorants of a flock, wing phase drift in 8 s | none (one rate for all) | a quarter of a beat on average |
| Longest spell of circling, an hour moored | 16 minutes and still circling at the end | 3.5 minutes, then they broke off |

- **Glides by height.** A bird flaps in bouts of its own number of beats (`BeatsMin` to `BeatsMax`), then glides
  `GlideMinS` to `GlideMaxS`, each bout and glide drawn afresh. A glide sinks at the bird's speed over its glide ratio
  (`GlideRatio`: pelicans 12, gulls 10, terns 9, swallows 6), less in ground effect (McCormick's factor on the induced
  half of the drag; brown pelicans skimming the water saved about half their induced drag, Hainsworth 1988), less for
  shearwaters riding a breeze over the waves (a fifth of it by 22 kn), and ends before the bird is down to 0.2 m plus a
  quarter of its span over the water; a glide the height won't allow is another bout. The sag shows (the bird drops
  under its slot as it glides and climbs back flapping). Circling high (40 m and up, once a bird is past 15 m) they ride
  rising air: glides five times as long and no sag; vultures and other soarers never sag.
- **Wingbeats.** A bird's rate is its style's at a reference span scaled by span^-1/2 (`BirdBeatHz`: Pennycuick 1996's fit
  for birds of one shape), so a Forster's tern beats faster than an osprey and a yellow-legged gull slower than a
  Franklin's. Each bird's own rate is within 6% of that, each beat within 4% and its depth within 8%, so no two birds
  stay in step. The downstroke takes 58% of a cruising beat (52% taking off: `StrokePhase` warps the even beat clock the
  materials read, no material change). Bouts ease in and out over about a third of a beat: no snap between a full beat
  and held wings, and the previous-frame wing in the motion vectors stays smooth. A take-off flaps 15% faster at full
  depth for 4 s, then each bird starts its own bouts. Cruising depth by style (`StrokeAmp`): shearwaters and soarers 0.6
  of the drawn full beat, pelicans 0.7, gulls 0.75, cormorants 0.8, terns and ducks 0.85, herons and swallows 0.9.
- **Lines pass the flapping back.** In a line or vee each bird takes up the bout of the bird ahead about where it began
  (its delay from their distance apart, 0.05 to 0.35 s late) with about as many beats, as pelicans do.
- **Circling spells.** A circling flock (not one over fish) circles for `CircleMinS` to `CircleMaxS` (gulls 30 to 150 s,
  terns 30 to 120, pelicans 60 to 240, swallows 20 to 90, soarers 120 to 480), then breaks off together
  (`FBirdFlocks::BreakOff`): the bird out in front leads off toward a new goal 0.8 to 2.5 km away, the rest fall in
  behind it in the order they are strung out and ease into their line, vee or loose places over about 15 s, and a high
  flock glides down to its travelling height at no more than 2 m/s. At the goal it may circle again, land or fly on.
  Flocks leaving the 2 km band at the end of their stay break off the same way. Circling flocks also climb no faster than
  2 m/s now (a thermal), not 20 m/s.
- Each bird's wing and glide numbers come from its own random stream (`WingRand`), and the spells' and break-off slots'
  from hashes of the flock's seed: the flocks' own stream is drawn as before.
- Tests: `SailingSim.Wildlife.WingBeats` (the stroke warp, rates by span, no snap, glides from under 3 m at most 3 s,
  cormorants' beats drifting apart, gulls' bouts varying), `SailingSim.Wildlife.CircleBreakOff` (no spell past its
  style's longest, break-offs, 46 of 47 flocks on one heading 25 s after breaking off). `scripts/wildlife-check.sh all`
  passes, update time unchanged.
- **Riding the water** (Bean, Dec 2: "birds on the water do not bob but they should a bit. they look fixed in place").
  Sitting birds were drawn at the still water level, flat, each on its slot. Now `Sailing::FloatOnWater` (called by
  `AWildlifeActor::DrawBirds`, so the flocks' logic is unchanged) puts each one on the waves as drawn: up and down with
  the surface (`FWaveField::Sample` at the render time, as the buoys), pitched and rolled with 0.8 of its slope along and
  across the bird; the waves only within 600 m, easing out from 300 m (past that the heave is under a pixel). Each bird
  also paddles on its own time from its key: a slow drift round its place (a quarter of its span, 25 to 45 s round), a turn
  of up to 14 deg either way (10 to 18 s) and a 1 to 2 cm bob (1.4 to 2.2 s), so on glassy water too no two sit still
  together. Landing, diving and taking-off birds ride the surface over their last 1.5 m (`WaterRide`), so nothing jumps
  as they touch down or lift. Standing herons are left on the bank. Test: `SailingSim.Wildlife.FloatOnWater`.
- **Keeping clear of boats** (Bean, Dec 2: "when birds flying low come near a boat they should behave realistically,
  reacting to the boat and veering off. i've seen them fly right through the sails several times"). The flocks knew the
  boats only to flush rafts and follow the player; flying ones went straight through them (a mixed test lake with four
  boats moving: 240 birds inside a boat in 16 minutes). Now each boat has a room no bird flies through
  (`BoatKeepOutRadius`, `BoatSideClearance`): a capsule round her centreline from bow to stern, `SideM` out (half her
  beam, her boom eased right out, a square rig's yards) and up to `TopM` (masthead plus 0.5 m; power vessels by kind,
  3 m for a powerboat to 45 m for a ship), filled in by `AWildlifeActor::GatherObservers` from the boat's config.
  - A flying flock lower than 3 m over her top that would come within its passing distance of that room in the next 8 s
    (or is within 12 m of it) turns away by the least turn that clears her (`FBirdFlocks::AvoidBoats`: the arc of
    headings that hit the capsule as she moves, its edge plus 3 deg), at up to twice its usual turn rate, keeping the side
    it chose while it turns. The passing distance is a third of its kind's flush distance (5 to 25 m: gulls and terns
    about 9 m, pelicans and herons 24, cormorants 15, ducks 18; swallows 3, they hawk right round a boat), each flock its
    own 0.7 to 1.3 of it, plus the flock's spread. Under way she would rather be passed astern than across her bow (that
    side counts 0.6 rad more turning), and her room is stretched ahead by the water she covers before the flock's tail
    reaches where the leader is (a long line crossing ahead of a ship crosses far enough ahead that its last bird is over
    before she arrives). Inside the margin a flock heads out of it, along its rim from the rim, straight out from deep in.
  - A low circling flock she comes into (her room now and 8 s on) breaks off together and flies off away from her course
    (`CircleAwayFromBoats`), down to its travelling height.
    Birds wheeling over feeding fish leave those fish to her (they skip that boil after); a roost flight, a flight to
    shelter or a migrant pass keeps its way and height and only turns round her.
  - Gulls following the player stay astern of her at 35 m or clear of her room by their passing distance.
  - The last resort: a bird still inside a room under its top is set back out of it before its heading is worked out
    (`KeepOutOfBoats`, `FStats::BoatNudges`); in the test it never happens (six more seeds: 128 of 126 million bird steps).
  - A raft is flushed by its distance from her nearest part along her centreline, not her middle (a ship's bow ran over
    rafts before they lifted), flies off out from her side, and a bird still waiting its turn to take off paddles out of
    her way.
  - Not yet: boats moored in the marinas and on the coast's moorings (they are many: the boats list needs a cheap way to
    find the near ones first), so a bird crossing a marina low can still pass a moored mast.
  - Test: `SailingSim.Wildlife.BoatAvoidance` (the room's shape; the mixed lake for 2 x 8 minutes: no bird ever in a room
    under its top, 83 turns, no bird set back, 173 birds still within 25 m of a boat).

## Busy spells and quiet stretches (Dec 5 2026)

Bean, Dec 5: "the amount of birds flying around on the lake and ocean seems excessive. i see flocks flying by the ship in
galveston every few minutes. randomize it more, make it more natural." Source only; every number is a constant at the top
of `Wildlife.cpp` (or `MakeStyle`'s `FlocksPerKm2`), a knob to turn after a look in the game.

- **Fewer flocks.** The start densities are cut to about half (gulls 1.2 to 0.5 a km^2, pelicans 0.25 to 0.12, terns 0.5
  to 0.25, cormorants 0.4 to 0.2, shearwaters 0.3 to 0.18, soaring birds 0.1 to 0.06, swallows 0.8 to 0.4; the birds that
  sit or stand, waders 0.8 to 0.6 and rafts 0.4 to 0.3, less).
- **Fewer come by the boat, at irregular gaps.** A travelling flock is sent past her side 30% of the time (was 35%), 50 to
  180 m off (was 40 to 120), and only once the gap since the last one has run out: 120 s plus an exponential spell, 360 s
  on average (`kPassGapMinS`, `kPassGapMeanS`). Some come a few minutes apart, some half an hour.
- **Busy spells and lulls.** `FBirdFlocks::Tide` multiplies each bird's expected flocks by a slow tide on the local clock:
  three waves (25 to 50, 10 to 20 and 4 to 8 minutes, periods and phases drawn from the run's seed), 65% shared by every
  bird and 35% its own, so the whole sky goes quiet or busy together and the mix of kinds changes. It averages 1, is under
  0.3 about an eighth of the day (stretches of several minutes with next to nothing about) and over 1.5 about a fifth.
  In a lull, a bird 1.35 times over its count sends its farthest flying flock off about every 40 s (`kDrainOver`,
  `kDrainSeconds`, `FStats::Drained`), so the sky empties instead of waiting out every stay. The tide keys off the local hour
  and the month, so sessions started at other times meet other spells; `ExpectedNow` includes it, `ExpectedFlocks` (the
  climate) does not; `SetBusySpells(false)` turns it off for tests of other behaviour.
- **Thinner away from the shore.** A bird whose table doesn't name offshore water counts its habitat 2 km and more off the
  shore at half, 5 km and more at a quarter (`kOffshoreAreaWeight`, `kFarOffshoreAreaWeight`); gannets and shearwaters count
  in full. The middle of Galveston Bay is quieter than its shores.
- Time of day, season and weather work as before (`ActivityAt`, the tables' months, `WeatherFactor`); group sizes are still
  drawn log-normal from each table's usual and 9-in-10 counts.

`scripts/wildlife-check.sh GalvestonBay --months 12,4 --minutes 20 --sail` (the hour held at 10, so one tide a run), before
and after: flocks in the 2 km band 14 to 34 (Dec) and 9 to 18 (Apr) before, 0 to 16 and 0.4 to 13 after; birds 218 to 463
(Dec) before, 0 to 208 after; a flying bird within 250 m 16 to 71% of the time before, 0 to 24% after; passes inside
150 m 1 to 8 a run before (about one every 5 min), 0 to 3 after (about one every 15 min). Every world's counts still match
what's expected. Tests: `SailingSim.Wildlife.Passes` (rewritten: some come by, not every few minutes, gaps irregular and
never under 120 s), `SailingSim.Wildlife.Spells` (new); Counts, RaftWaits, CircleBreakOff and BoatAvoidance raise their
density to what they had (and the last three turn the spells off).

## Running it

- `scripts/wildlife-check.sh [World|all] [--months 1,4,7,10] [--hour 10] [--sail] [--tier 2] [--spot N] [--species]`
  builds the physics standalone and runs every launch spot on the real terrain: counts against the tables, birds drawn
  per band against the budget, flushes, birds under the ground (fails), update time, and `close`: when a flying bird
  first came within 150 m (s), the share of the time one was within 250 m, and the passes (back within 150 m after
  none inside 250 m). All five worlds pass. Ray Hubbard in November at 9 am, moored: first close bird at 0 to 12 s
  (was 0 to 372 s before the passing flocks were placed partway in), one within 250 m 48 to 72% of the time.
  `WILDLIFE_DEBUG=1` prints each bird found under the ground.
  A run's count passes within 40% of what the table expects, 1.5 flocks, or 1.5 sd of chance (sqrt of the expected
  count), whichever is widest: since the Dec 5 thinning a spot expects 2 to 5 flocks, and one 10-minute run wanders by
  about its square root (Texas City Dike in October read 2.6 against 4.5 on main while the world as a whole read 1.01x).
  Each world's runs are then summed and must land within 15% of the sum expected (`COUNT DRIFT`): that is where a real
  undercount shows. Dec 8 2026, all five worlds: 1.01x to 1.08x.
- `scripts/make-birds.sh` (Mac, after `build.sh` and `make-content.sh`): Blender builds the bodies, the editor builds
  `M_BirdFar` and `M_BirdMid` and imports the bodies to `/Game/Wildlife/Birds` (`scripts/import_birds.py`).
  `BLENDER=<a python with the bpy module>` works in place of Blender. On the PC the same two steps run by hand:
  `blender -b --factory-startup -noaudio -P Tools/blender/build_birds.py -- <out>` (or `python build_birds.py <out>`
  with bpy), then `UnrealEditor-Cmd.exe <SailingSim.uproject> -run=pythonscript -script="scripts/import_birds.py <out>"
  -unattended -nosplash -nosound -stdout`, which ends with `Birds: done`. `/Game/Wildlife` is in
  `Config/DefaultGame.ini`'s `DirectoriesToAlwaysCook` (loaded by path: without it a package draws no birds).
- Tests: `SailingSim.Wildlife.Tables`, `.Habitats`, `.Day`, `.Counts`, `.Flush`, `.Repeatable`, `.Keys`, `.View`,
  `.Passes`, `.RaftWaits`, `.Sprites`, `.WingBeats`, `.CircleBreakOff`.
- Args: `-SailingNoWildlife` leaves the birds out; `-SailingWildlifeScale=<f>` scales every bird's density;
  `-SailingDebugBirds[=<k>]` draws every bird k times its size (10) and whole, to find them in a still, and pins three
  quads (30, 60, 120 m ahead, 3 deg up) and three bodies (40, 80, 160 m, just over the horizon) in the view whatever the
  flocks do; `-SailingDebugBirdsPlain` draws every bird with the engine's default material (grey squares and bodies
  wherever the instances are), to tell the drawing from `M_BirdFar` and `M_BirdMid`. With either, a `Wildlife debug:`
  line every 10 s gives the camera, each component's instances, bounds, mesh size and material, and the pinned quad's
  place and size as the engine holds them.
- The log's `Wildlife:` line every 10 s gives the birds drawn in view and the nearest one on screen (species, distance,
  compass bearing and elevation from the camera): aim a still with `-SailingCamYaw`/`-SailingCamPitch` from it.
- `-SailingBirdRaft=<bird id>,<north m>,<east m>[,<count>]` (quote it: it has commas) puts one resting flock of a table's
  bird (`american_white_pelican`, `double_crested_cormorant`, `lake_waterfowl`, ... from `<World>.wildlife.json`) at a
  map spot in the same metres as `-SailingStartAt`, `count` birds (up to 40; a usual flock without it). It is laid right
  after the first fill (the other birds are where they would be without it), is there from the first frame and stays
  until a boat flushes it; flushed, it settles 200 to 400 m on and stays there. The log says `Wildlife: placed a raft of
  ...`, or why not (on land, or too deep for a wader). For films and checks of the flush: put it about 250 m ahead on her
  course. The first fill is laid round the camera's first position, so the natural rafts move with the camera's start
  (a scout from another camera place or height does not find the take's rafts); a placed raft does not.

## Open

- Tune by eye against video (the plan's method): wingbeat rates and depths, bout and glide lengths, flock spacing, the far quads' lighting (`SkyFill` on
  `M_BirdFar`), how many birds a sunny July afternoon shows.
- Splashes for plunges and landings are returned (`FBirdFlocks::Splashes`) but not drawn until Phase 2.
- A crew remark when dolphins or a whale show is Bean's call (scenery only for now).

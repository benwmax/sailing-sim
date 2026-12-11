# Ocean gale extras: smoking sea, slam plumes, driving spray, the boat in the storm

Dec 2026, batch 6 of the Dec 18 release (storm visuals plan items O1 without the GPU spray, and O8). Plan: the Claude Doc
"Storm visuals: deep dive and improvement plan". Builds on the Ocean gale card (#892, `docs/ocean-gale/`) and the bow crash
kit (#889, `docs/bow-crash/`). Source and docs only: no material, asset, script or config change.

Everything here is keyed on the air's **mean** wind over **open-sea worlds only** (`FLakeData::bOcean`, as the spray haze),
so the lake, its thunderstorm and the storm gate are untouched, and below about 29 kn nothing changes anywhere. The numbers
are `GaleSpray.h`'s: starting values, to be tuned against stills, not measured.

## What you would see

- **Smoking sea (O1).** From about 30 kn the wind takes the tops off the breaking crests near the boat, so the sea seems to
  smoke downwind. `SailingGaleSpray::SmokeFor`: 0 below 29 kn, 0.74 at the Ocean gale card's 35 kn, 1 from 38 kn.
  `AWaterSurface::UpdateSpray` tries up to 48 crests a frame between 10 and 80 m from the camera (30-250 m until Dec 8) (area-uniform), with the
  near crests' fold test (the long trains' Jacobian times the chop's, under the solved cap threshold), and tears a streamer
  of spume off each one that breaks: a low streak carried at 0.65-0.9 of the wind, lifting at 0.15-0.6 m/s, living 2.5-4.5 s,
  1.5-3 m across and up to 3.5 times that far out (fewer pixels each, never fewer streamers). They are M_Spray's spume quads
  (`ESprayKind::Spume`, `FDroplet::bSmoke`), held to 30% of the spray pool (`SmokePoolShare`: 360 on High, 900 on Ultra).
  The near crests' spindrift now starts with the smoke (30 kn), not at 33 (`NearSpindrift`).
- **Slam plumes (O1).** In a gale at sea the hardest entry at a bow's first three stations (the bow crash strip) with
  closing past 1.4 m/s throws a plume: 2 m over the sea at 1.4 m/s, 4 m at 2.4 m/s and up, times sqrt of the hull's size (a
  J/22 is 1; held under 5 m x sqrt(size)), so it clears her cabin and freeboard and stays under a J/22's spreaders. Sheets
  and drops launched at the speed that reaches that height against the spray's own drag (`DropTop`/`LaunchFor`: dv/dt = -g -
  1.2 v), and 1-4 mist puffs from 30-80% of its height that hang 4-7 s as they blow downwind. One plume a boat every 0.6 s,
  inside the bow crash's 45% of the pool. AI boats throw half.
- **Driving spray (O1 and O8).** Fine drops (3-8 cm quads) torn off the sea's upper half 4-15 m upwind of the player's boat,
  up to 150 a second at full smoke (x the pool's density), 0.3-1.4 m over the sea, carried flat at 0.7-0.95 of the wind. They
  cross her deck and the camera: the lens takes them through the existing check (a drop within 2 m), so in a gale the
  lens bursts with spray, not only with rain.
- **Spray on the deck (O1).** A drop that lands in a boat near the camera is counted (`AWaterSurface::GetDeckSprayHits`,
  a second, smoothed). The pawn rings the wet deck with them through the rain's rings and beads (`MPC_Boat.Rain` = the
  larger of the rain and `DeckRainFor(hits)`: 1 - exp(-hits / 40)); the puddles still fill from the rain alone.
- **Green water (O8).** When the sea comes over her sheer (`GreenWaterOn`), a full gale throws 2.5 times the sheets, 1.4
  times as big and long-lived, and the deck film (`Wash`) drains 1.8 times slower (`GreenFor`).
- **Flogging (O8).** A slack panel's flog was capped at 24 kn of apparent wind (amplitude clamp(AWS / 15, 0.2, 1.6)) at a
  fixed 4 Hz. At sea it now grows to 2.4 by 44 kn (`FlogFor`), still at 4 Hz, on a phase the cloth carries from substep
  to substep (`FSailCloth::FlogPhase`). A faster beat (4 to 6 Hz by 48 kn) was tried and dropped: the flog is a push per
  substep, so a faster beat moved the cloth less (the PC's GaleExtras.Cloth, Dec 5: 13% less at 40 kn). Up
  to 24 kn, and off the sea, it is exactly the old flog. Reefing is the player's (the Reef key); a reefed main is the
  smaller cloth it already was.

Not in this batch: the GPU spray (a Niagara system for many more and finer drops: the Jan 15 update, with the GPU water
work), a bunt of reefed sail drawn along the boom, AI boats reefing in a gale, and far streaks to white-out (O2, batch 4).

## Switch

Console `sailing.GaleSpray` (default 1: `GGaleSpray` in `GaleSpray.cpp`, the one line to ship it off) and the one-run
`-SailingClassicGaleSpray`. Off, the spray, the deck and the sails are as before.

Tuning args: `-SailingSmokeAlpha=<f>` scales the streamers' opacity; `-SailingSprayOnly=smoke` draws only the streamers
(`spume` no longer includes them); `-SailingDebugSprayLog` now logs the smoke share, live streamers and deck hits a second.

## Tests

`SailingSim.Visual.GaleExtras.*`:
- `Smoke`: none on the lake or below 29 kn, the card's 35 kn between 0.6 and 0.9, all of it at 42 kn, only growing; the
  band's edges and area-uniform median; streamers growing with distance; spindrift from the smoke.
- `Plume`: `DropTop` agrees with the spray's own flight stepped at 600 Hz; `LaunchFor` reaches its height; no plume without
  smoke or under 1.4 m/s; 4 m at a hard hit; over 2 m (a J/22's cabin top is about 1.3 m) at a light one; held under
  5 m x sqrt(size); the mist's life; counts inside the bow crash's 80-a-frame cap.
- `Boat`: driving spray only with smoke; the deck's rings grow with hits and never pass rain's 1; green water as before
  without a gale; the flog the old one off the sea and up to 24 kn, harder and bounded past it.
- `Cloth`: a luffing J/22 jib at 18 kn flogs within 5 mm of the old flog with the gale flog on; at 40 kn it moves more, its
  sharpest fold stays within the old flog's x 1.5 + 5 deg, and no vertex runs a metre from its shape.

## Checks to ask (Mac High, PC Ultra)

- Mac: build, `SailingSim.Visual.GaleExtras`, `SailingSim.Visual.GaleSpray`, `SailingSim.Visual.BowCrash`,
  `SailingSim.Visual.SailClothSeaway`, Smoke.
- The Ocean gale gate (J/22 first, then a small boat: Sunfish or Hobie 16): the Gulf with the card's conditions
  (`-SailingWorld=2 -SailingWeather=Mistral -SailingWind=35 -SailingWindFrom=160`, or the card through `-SailingUIScript`),
  5 minutes, with and without `-SailingClassicGaleSpray`:
  - stills from the helm, the chase camera, ahead of the bow at 4 m and from 25 m above, upwind and downwind;
  - a 10 s clip from the chase camera into the sea (the plumes and their mist) and one from the helm (driving spray, lens);
  - `-SailingDebugSprayLog`: live streamers, deck hits a second, and whether the pool's share is full;
  - frame rate and `water_cpu_ms` with and without (a record: there is no ocean storm gate yet).
- A lake storm still with and without the switch: must be the same.
- `--scope water` and `--scope boats` gates (the lake views: should be unchanged).
- PC: MSVC build, the same tests, Ultra stills of the gale (the pool is 3000 there).

## What to look for

- Streamers reading as steam or tan veils (the spray-backlit lesson): lower `-SailingSmokeAlpha` and say what value looked
  right; smaller or fewer is in `StreamerFor` and `SmokeSamples`.
- Plumes too tall or too regular: `PlumeFor`'s 2-4 m and the 1.4-2.4 m/s band.
- The deck's rings when the boat is in the lee of a wave (they should come and go with the spray).

## Medium and the smoke share (Dec 5 follow-up)

Medium draws no spray (UpdateSpray runs on High and up). Bean wants storms impressive from Medium up, and the smoking sea
is what the ocean storm lacks most, so Medium can run the smoke streamers alone: `sailing.MediumSpray` or
`-SailingMediumSpray=<n>` gives Medium a pool of n quads (at most 1200) used only by the streamers (no bow, slam, crest or
driving spray there). The default is 300: the Mac (Dec 6, Ocean gale view, Medium, fps / GPU ms) measured 0 at
72.6 / 13.59, 150 at 72.6 / 13.59 and 300 at 72.4 / 13.63, under 0.1 ms, close to High's 360 streamer quads. Medium runs
the spray update only while the sea smokes (29 kn and up on the open sea) or its last streamers live, so fair weather and
the lake pay nothing; `-SailingMediumSpray=0` turns it off.

Main against this branch, three alternating runs each (Mac, Dec 6, fps / GPU ms): gale High 48.8 / 19.52 vs 48.7 / 19.60,
gale Medium 72.6 / 13.60 both, slip High 46.2 / 20.64 vs 46.2 / 20.78, slip Medium 71.1 / 13.90 vs 71.6 / 13.79, helm High
53.1 / 17.85 vs 53.2 / 17.84, helm Medium 81.5 / 12.05 vs 81.5 / 12.00: all within 0.14 ms (those Medium runs had the pool
at 0).

On High the streamers' share of the 1,200 pool is 30% (360 quads); `-SailingSmokeShare=<0..1>` changes it for the judge
clips (helm and air views at 0.3 and 0.5).

## Streamers fixed (Dec 6, after the Mac's eye check)

The Mac's look check at e2b041dc5 found no smoking sea on either tier. Its spray log showed why:

- High: `smoke 0.74: 0 streamers` in every line. The streamers are emitted after the bow and crest spray, which kept the
  1,200 pool full every frame at 35 kn. The other emitters now stop short of the streamers' share (`SmokeShare()` of the
  pool, less the streamers already alive), so the streamers always get it.
- Medium: 300 streamers alive, but drawn as the spume's camera-facing quad: seen from behind the boat, looking downwind,
  their level motion across the view is small, so each was a faint round smudge (peak opacity 0.08 x a short envelope).
  Streamers are now drawn by `SailingGaleSpray::SmokeQuadFor`: a soft streak 3 to 6 times its size long along the wind,
  a third to two thirds of its size wide, turned about the wind line to face the camera (it keeps its length from any
  side), held through mid-life. `-SailingSmokeAlpha=<f>` scales it for the judge stills; the
  low-sun tan that spume and mist showed at 0.18 (docs/spray-backlit/) is the thing to watch.

The cost numbers before this fix measured a pool that drew no streamers on High and faint ones on Medium, so the main
against head pairs are run again.

Dec 8 (Mac on 2d6f2c75b): the streamers now spawn on both tiers (High 356-360, Medium 294-300) at no measured cost (gale
High 19.95 vs 19.93 ms, Medium 13.91 vs 13.89, slip High 21.18 vs 21.34), but at 0.16 they could not be picked out:
M_Spray's mist covers 0.131 of its quad per unit opacity, so that was about 2% cover. `kSmokeAlpha` is now 0.5 at full
smoke and half of it where the smoke starts (29 kn), about 6.5% cover at full smoke.

Dec 8 (Mac on 05308d3a9): about 359 streamers alive and still nothing seen, even smoke-only at four times the opacity.
Changes: the band is 10-80 m (out at 30-250 m a gale sea is mostly foam, and the torn crests that read in storm footage are
within some tens of metres, crossing the dark back of the next wave); each streak's root now sits at the crest it was torn
from and the streak runs downwind of it (it was centred on the crest, half of it upwind). `-SailingDebugSprayLog` adds, every
5 s, a line for five live streamers: map position, distance to the camera, length x width, opacity, height above the wave,
and where they land on screen (on/off, pixels, half length in pixels), to tell off-screen, sub-pixel, under-water and
drawn-but-unseen apart.

Dec 8 (Mac on 724974665): drawn at four times the opacity they show (white tapered streaks 10-20 m long, pale, not tan,
softer than the caps), but the log showed why they were hard to find: left at their birth height, the next crest passed
over them (many 1-1.5 m under the water), and ones passing the lens drew as bright shards. Now each streamer rides the sea:
its root 0.15 m over the long waves and chop under it, rising at its lift to 0.6 m more at most (`SmokeRootAbove`), its tail
over the sea where it ends (the streak follows the slope), carried at its own share of the wind; it fades out within 5-15 m
of the lens (`SmokeNearFade`, nearest point of the streak). `kSmokeAlpha` is 0.8 (was 0.5). The log gives root and tail on
screen separately (a point behind the camera reads "off").

Dec 8 (Mac on 424c4d32b): every logged streamer now 0.25-0.75 m over the wave; at 0.8 they were still hard to pick out
and at 1.5 read as a pale veil and smudges, not streaks. They now take M_Spray's torn-sheet look (`kSmokeGrain` 0.6: strands
along the quad's length, broken where torn) instead of its smooth mist. The log's "on" now means inside the viewport.

Dec 8 (Mac on 3ec33b38b): the streamers read as streamers: fine grainy white streaks on the water along the wind, subtle
at 0.8, clear at 1.5 (the Mac's sweet spot 1.0-1.2), white-grey, never brighter than the caps, no flicker in the clip.
Cost: main against head alternating three times, High 19.95 vs 20.10 ms, Medium 13.89 vs 14.04 (about +0.15 ms each tier,
slower in all six pairs). With the viewport check in the log, only 1 of 20 logged streamers had both ends in a chase
frame, so they are now tried only in the camera's view plus 25 degrees either side (`SmokeConeHalfDeg`): the same pool,
about three times as many in view.

Dec 8 (Mac on b8d577341): opacity 0.8 picked (0.6 almost gone, 1.2 busy); nothing pops at the view cone's edge in the
card's helm clips. But drawn in view the cost rose: gale High 20.67 vs 19.92 ms (46.0 vs 47.6 fps, three alternating
runs), Medium 14.17 vs 13.88. The streamers' share of the pool is now 0.15 (180 on High, 450 on Ultra) and Medium's pool
150, about 1.5 times the density seen on 3ec33b38b. The flash and low-sun checks do not arise in play: the streamers start at
29 kn mean, reached only on the Ocean gale card, whose squall has no lightning and whose deck hides the sun.

Dec 8 (Mac on 977918626): gale High 20.39 vs 19.86 ms (+0.53, 46.8 fps), Medium 14.06 vs 13.88 (+0.18); from the helm on
the card it reads as spume in the gusts, from chase at 45 kn it is thin. High's budget on that view is about 0.3 ms, and the
cost is fill (about 0.003 ms a streamer on High, 0.0012 on Medium), so High's band now starts at 20 m (`SmokeNearMHigh`; a
streamer at 10 m covers about four times the pixels of one at 20 m); Medium and Ultra keep 10 m. If that is not enough:
share 0.1 on High, then streamers on Ultra only. The Gulf Mistral (32 kn mean under its deck) smokes until the squall line
clears; behind it the gale eases to 28 kn, under the threshold, so the streamers do not meet the low sun there.


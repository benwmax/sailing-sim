# Frigate teeth: the water beside a long hull (Dec 9 2026)

Bean, Dec 9: "the bow wave/waves along the side of the frigate are odd and too large in many cases, and too repetitive
looking often too. they look like teeth running along it at many angles", and at her zoom "the water has lots of
stutters, the ship wake stutters". Diagnosis and plan: the Claude Doc "Frigate wave teeth and water stutter: diagnosis
and fix plan". Bean approved "Dec 18 fixes now, rest Jan 15": the five code-only fixes below, each behind its own
switch. The structural work (a fine water patch that follows the boat, mesh snapping in the shader, chop and wake read
at the mesh's detail level, blended foam, a per-pixel hull cut) is the Jan 15 update's.

## Root

The water round a boat is built for a camera about 15 m away. The water mesh follows the camera: 0.5 m squares within
32 m of it, then 1, 2 and 4 m squares. The frigate is watched from 47 to 75 m, so her waterline lies on 1 and 2 m
squares, and her 55 m hull overdrives systems tuned on 7 to 10 m boats. Three things stacked up along her side, all
lined up with the mesh and not with the ship, which is why the pattern changed with her heading; and because the mesh's
squares are fixed to the world and she sails through them at 4.6 m/s, the pattern crawled along her several times a
second, which read as stutter.

## The five fixes

| | Fix | Switch (console, default 1) | Off for one run | What it is for |
|---|---|---|---|---|
| P1 | Wake push sized to the solver | `sailing.WakeFit` | `-SailingClassicWakePush` | the raised shelf of water beside her |
| P2 | No pit under the hull in the drawn wake | (with P1) | `-SailingNoWakeFill` | the step in the wake at her skin |
| P3 | Hull cut sized to the mesh | `sailing.HullClipFit` | `-SailingClassicHullClipEdge` | the notches beside her waterline |
| P4 | Bow curl sheet for long hulls | `sailing.BowSheetFit` | `-SailingClassicBowSheet` | the stretched, repeated crest at her bow |
| P5 | Smoother wash | `sailing.FoamWashFit` | `-SailingClassicFoamWash` | the stair-stepped, jumping foam edge astern |
| P6 | Ring snap leaves no velocity (added Dec 9, see below; counted on the PC) | `sailing.RingSnapCalm` | `-SailingClassicRingSnap` | one smeared frame of sea and wash at every ring snap |

Boats under 20 m and with a shallow canoe (the J/22, both Catalinas, the Hobie 16, the Sunfish, the Moth) are untouched
by all five: their wake's heights and foam are bit for bit the same with the switches on and off (tested).

### P1 Wake push sized to the solver (`FWakeGrid::bFitPush`)

`FWakeGrid` presses each hull into the surface as a pressure of 0.7 times its draft, counted up to 2.3 m, and holds its
state within 0.6 m. That fits a hull up to the Catalina 30 (0.44 m of head). The frigate and Bluebonnet pressed 1.61 m:
the state under them sat at -0.6 m and the water beside them at +0.6 m all round the ship (85% of the cells within 8 m
of the frigate's side at 9 kn), a shelf with a 1.2 m step at her skin. The test log already said it: "9 kn: largest wave
0.60 m".

Fitted, a hull whose head would pass `FWakeGrid::kFitHead` (0.45 m) presses her own section, all of its depth, scaled
so its deepest point presses 0.45 m (`FitScale`: 1 for the J/22, 0.11 for the frigate). Her waves keep their shape and
lose the shelf. The stir, slick and foam logic still read the counted draft (`Depth`), so they are unchanged. The fitted
surface no longer thrashes her lane white, so a fitted hull lays her lane astern as its own foam (`LaneFoam`: stamped
under her, whiter, wider and up to four times as long-lived for the deepest hulls).

The state's 0.6 m limit stays where it was. The plan said to move it onto the drawn copy; once the push fits nothing
reaches it, and leaving it keeps the capsize water and every small boat exactly as they were.

Four boats change: the frigate, Bluebonnet, the maxi and the Lagoon 42 (head 0.60 m). Ships and tugs in traffic do not
use this grid.

`-SailingWakeFitHead=<0.3..1.2>` sets the head for a run of stills (the state's limit rises with it, the drawn wake
stays within 0.6 m): 0.45 gives the frigate a 9 cm bow crest at 9 kn, 0.7 gives 14 cm, 0.9 gives 19 cm.

### P2 No pit under the hull in the drawn wake (`FWakeGrid::bFillFitted`, `DrawnHeight`)

The wake texture carried the solver's state, so the water under a hull was drawn pressed down by her own pressure, and
the mesh joined that pit to the water outside across her skin. For a fitted hull the drawn copy gives her own
depression back (`Fill`), so the drawn wake is nearly level across her skin. The solver is untouched. The bow curl
reads the same drawn copy (`AWaterSurface::DrawnWakeHeightAt`): it used to read -0.6 m beside the frigate's bow and
stand 0.6 m too tall on it.

### P3 Hull cut sized to the mesh (`FHullClipMap::Fitted`)

`M_WaterV4` drops the sea under the player's hull at the mesh's vertices so it does not show inside her. On 1 and 2 m
squares a vertex just inside her skin drops 1.7 m beside a neighbour that stays on the sea: a notch a square.

Fitted, a texel of the clip map under her waterline that lies within one and a half squares of her waterline's outline
reads its sheer as its bottom, so the sea keeps its level there: every vertex that still drops has all its neighbours
inside her, and the slope between them is hidden in her hull. How coarse the mesh is over each part of her is worked
out each frame from the rings (`FitBlocks`, per block of 8 by 8 texels); the texture is sent again only when a block
changes, a few times a second under way.

- Only for a hull of 20 m or more (`FitsMesh`: the frigate, Bluebonnet, the maxi). These are decked ships: the sea left
  level inside her skin is under her decks.
- Under the finest squares it applies only while the camera is off the ship (`IsAboard`). Aboard, the map is what it
  was. `-SailingHullClipFitCoarseOnly` keeps the finest squares as built whatever the camera, to compare.
- The side and end margins, the sheer and every texel whose bottom is above the waterline are untouched: the waterline
  foam, the transom's churn and the dark band along her side read those.

The margins are held steady (`FHullClipMap::HoldMargins`). A ring's edge jumps two of its squares with every snap of
the camera, and she yaws through it, so the margins as needed changed on most frames (1,036 times in a 20 s chase-camera
run), each change a fitted copy of the map and the texture sent again: about half a millisecond of game thread and of
render thread on the PC. A held margin stays while it is no less than what is needed and no more than a roomier set
(each coarser ring taken to start 2.5 squares further in), and changes 65 times in the same run; it is never under what
is needed, and on average 0.10 m wider. `-SailingHullClipFitExact` is the margins exactly as needed, to compare the cost.

Two differences from the plan: the margin is 1.5 times the square (the plan said 1.5 times the square less 0.5 m), which
is what it takes for no dropped vertex to have a neighbour outside her; and the finest squares are fitted too when the
camera is off the ship, because a ship seen from 15 to 30 m still showed notches on a quarter of her waterline.

What is left: heeled hard, the lee topsides that are above the waterline upright go under, and the cut there is as
before (their texels carry the waterline foam). The maxi at 15 degrees is unchanged for that reason. The per-pixel hull
cut (Jan 15) is the real fix.

### P4 Bow curl sheet for long hulls (`BowSheet.h`)

`ASailboatPawn::UpdateBowWave` lays the bow's curl over 35% of the bow's length: 1.2 m on the J/22, 9.4 m on the
frigate, with the same 20 by 8 points and the same pattern numbers in `M_BowWave`. On a hull of 20 m or more:

- the crest pattern runs in metres along her (UV's t counts 1.4 m lengths, the J/22's sheet; it was 0 to 1 over the
  whole sheet, so the crest's streaks and gaps were seven times as long: a row of white blocks along her bow);
- the wake's crest beside her is read one and two whole cells off her skin (her grid's cells are 0.75 to 1.5 m; 15 and
  30 cm out is the cell under her);
- the sheet starts at her stem (below).

The first three heads also gave a long hull 32 by 10 points, and the Mac's frigate bench read 0.4 ms more game thread
on the third (3.80 ms on main, 4.18). The count went back to 20 by 8 and the next bench read main's number. That was
taken as the cost of 368 more reads of the sea a frame. It cannot have been: the frigate drew no sheet at all (below),
so the point count changed nothing on that bench. The 0.4 ms between those two packages is unexplained; two later
60 s runs of main alone differed by 0.19 ms. 20 by 8 stays: 20 stations over 9.4 m are already closer together than
her wake grid's cells.

**The sheet from her stem** (fifth head, after the PC's stills from low and dead ahead). In those stills the default
frigate had no bow wave at all at her stem at 7.9 kn: the hull sat in flat water, and `-SailingClassicWakePush` looked
better from there (streaked water pushed outward, soft white at her shoulders). The cause is the sheet's start. It runs
from 80% to 45% of `BowX`, and 80% is where the J/22's raked stem meets the water (81%). The frigate's stem is plumb:
her keel line meets the sea at 96% of `BowX` (25.9 of 26.8 m), and at 80% she is already 4.8 m wide a side. So her curl
began on her shoulder, 4.4 m aft of her cutwater, standing straight abeam. On main the wake's shelf at its limit had
covered that; with P1 the shelf is gone and nothing was left at her stem. (The wake grid's own bow foam needs a length
Froude number over 0.3; she sails at 0.2.)

On a long hull the sheet now

- starts where her keel line meets the sea at rest (`SailingBowSheet::StemX`) and keeps its length (`Span`);
- roots a station whose keel is clear of the sea on her centreline (it rooted at the deck's edge, metres out beside a
  flared bow);
- stands out along her waterline's normal (`OutwardBody`, from the roots of the stations either side): 53 degrees
  forward of abeam a station aft of her stem, 9 degrees at the sheet's aft end, 72 at the most, so it wraps her bluff
  bow from the cutwater. The bow's spray peels from the same sheet, so it starts at her stem too.

A shorter hull's sheet is the same to the bit. `-SailingBowSheetAtShoulder` keeps the old start (the rest of P4 stays
on); `-SailingClassicBowSheet` turns all of P4 off.

**The frigate drew no sheet at all** (sixth head). The PC shot her stem on the fifth head from four views with the
default, `-SailingBowSheetAtShoulder`, `-SailingClassicBowSheet`, `-SailingClassicWakePush` and `-SailingNoBowWave`: no
bow wave in any, and the default the same picture as `-SailingNoBowWave`. The reason is in `ASailboatPawn`'s tick, not
in the sheet: `UpdateBoatWetness` (which calls `UpdateBowWave`) ran only `if (ModelHull)`, the hull part of a boat
built from `ModelMeshesFor`. The frigate is a ship's outside model (`bShipOutsideModel`, docs/frigate-import/): her
hull is among `ShipOutsideParts` and `ModelHull` is null. So she has never had a bow curl, on main either, and none of
P4 had reached her; main's wake shelf at its limit was the only bow wave she had. (P4's pattern and wake reads did
reach the other two hulls of 20 m and more, the maxi and the J-Class yacht, which no still has looked at yet.)

Now, with the fit on, a ship's outside model draws the curl too (her topsides' wetness, the other half of
`UpdateBoatWetness`, stays off: her materials have never been looked at wet). And the curl is sized for her bow:

- its crest is a share of the speed head V²/2g: 40% on every boat, which is a fine entry parting the water. Against a
  bluff entry the water all but stops, and the whole head is the most a steady flow can stand. `EntranceSlope` is how
  fast her waterline widens from her stem (its half beam 5% of her length aft, over that distance): the maxi 0.11, the
  J-Class yacht 0.56, the J/22 0.66, the frigate 1.40. `HeadShare` goes from 40% under 0.7 to 80% from 1.2, on a sheet
  from her stem only. The frigate at 7.9 kn: 0.67 m, where 40% gave 0.34 m (on a hull 13 m wide and 5 m high at the
  bow). The caps are the curl's own (0.75 m for her below a length Froude number of 0.25);
- its white builds in over the first metre from her stem (`CrestIn`). It built in over the sheet's first third, which
  on her 9.4 m sheet left the crest, 1.4 m aft of her stem, with a tenth of its white.

`-SailingBowSheetHead=<share>` sets the share for stills (0.2 to 2). `-SailingDebugBowSheet` logs the sheet's numbers
once a second (hulls, points, head, the most it adds over the drawn water, the wake beside her, its span and width).
`-SailingClassicBowSheet` is main again: no curl on the frigate.

Seen on both machines (seventh head, "What the machines found"): a thin white curl from her cutwater, running aft along
the waterline on both bows, never standing off her skin or cutting through it; none with `-SailingClassicBowSheet`. With
her bow's slam pulses the head reaches its 0.90 m cap from about 3 m/s, so `-SailingBowSheetHead=1.2` is only a little
taller and brighter than the default, and 0.4 is close to it too.

Her curl costs what every boat's does: 400 reads of the sea a frame (20 stations by 8 points and two root reads a
station, each side), the same translucent sheet, and the bow's spray, which peels from it. On the Mac at 8.2 to 8.5 kn
that is +0.27 ms of game thread and 0.9 fps (54.3 against 55.2 with `-SailingClassicBowSheet`, main 55.5), p99 +1.0 ms,
GPU +0.06 ms; nothing measurable at 3 to 5 kn. Kept: it is the price the other boats have always paid for theirs.

Not fixed here: across the sheet the pattern is still stretched with its width. The material uses the same coordinate
for the sheet's shape, so that needs a material change.

### P5 Smoother wash (`FFoamMemory::WashAt`, `WashStepSeconds`)

The foam memory took the boats' wash from the wake grid's nearest cell (blocks of 0.75 to 1.5 m behind a long hull) and
stepped at 10 Hz, so at 9 kn the wash's edge moved 0.46 m a step. It now reads between the cells.

The 30 Hz step behind a long hull (`WashStepSeconds`) is built but off (`sailing.FoamWashFast`, default 0). The PC measured
it (Dec 9, 4K High, frigate, 120 s): 72.3 fps with it, 76.2 at 10 Hz, 78.7 with all five classic flags; the foam step ran
2,978 times against 1,161. Three times the texture uploads cost 4 fps, and the PC's stutter count was the same with the
whole layer off, so the faster step did not buy what Bean saw.

### P6 Ring snap leaves no velocity (`AWaterSurface::RingSnapMode`), added Dec 9 after the PC's clips

Not one of the five approved fixes: it is the plan's Part 2 (the stutter from the rings' snap), done in code. The PC's
fixed-step clips of main (page "Frigate Teeth Check") counted frames whose change from the frame before was over twice
the median:

| Clip | Water | Wash | Whole frame |
|---|---|---|---|
| as is, High, 20 s | 56 | 84 | 0 |
| no foam memory | 56 | 84 | 0 |
| TAA, no hull clip, classic wake blend (Ultra, 15 s) | 36 to 40 | 63 to 66 | 0 |
| `r.Water.SingleLayer.VelocityOutputPass=0` | 1 | 3 | 0 |

About every 22 frames one frame smears the sea's texture and flares the wash, and the next is sharp. A water ring follows
the camera in whole steps (`RingSnapM`: 1 m on the finest ring). The sea it draws does not move, because the material
works from world positions, but the engine's velocity pass sees the component move a step and writes that as the water's
motion for one frame; motion blur and the anti-aliasing's history smear it. With the water's velocity output off the
steps are gone, so the picture, not the frame rate, was stepping.

The fix keeps the engine setting alone (`r.Water.SingleLayer.VelocityOutputPass` is read-only, so it would be a
`Config/` line with Bean's label and a shader compile, and with it off the PC saw the whole sea go a little softer).
Switch `sailing.RingSnapCalm` (default 1), `-SailingClassicRingSnap`; `-SailingRingSnapMode=<0|1|2|3>`:

| Mode | On a snap | By the PC's read of the 5.8 source |
|---|---|---|
| 0 | nothing, as before | the snap is drawn as a metre of motion |
| 1 | `ResetSceneVelocity()` | does nothing: the same frame's move re-adds the entry with the old transform (`RendererScene.cpp` 6258) |
| 2 | mode 1 and the ring's proxy remade | works (a new proxy's previous transform is its own), and pays a ray-tracing rebuild of the ring each snap |
| 3 (default) | the ring is given its new place as its previous transform (`FMotionVectorSimulation::SetPreviousTransform`) | wins over the proxy's old transform (the override loop runs after the transform update), expires by itself next frame |

Mode 3 needs `r.MotionVectorSimulation` on when the scene reads the transform. Left on, that cvar keeps motion blur
through camera cuts in the whole game (`PostProcessing.cpp` 776), so `AWaterSurface::HoldSnapSimulation` turns it on for
the frame of a snap only, and never on a frame the camera itself jumped more than 8 m (a cut or an origin shift, which
the engine handles its own way).

**Checked on the PC (second head, 4K High, the same 20 s fixed-step run and the same crops and rule as the count of
main above):**

| Clip | Water | Wash | Whole frame |
|---|---|---|---|
| main | 56 | 84 | 0 |
| main, `r.Water.SingleLayer.VelocityOutputPass=0` | 1 | 3 | 0 |
| mode 0 | 56 | 89 | 0 |
| mode 1 | 52 | 88 | 0 |
| mode 2 | 1 | 8 | 0 |
| mode 3 (default) | 1 | 7 | 0 |
| mode 0 with `VelocityOutputPass=0` | 1 | 4 | 0 |
| mode 3 with `r.MotionVectorSimulation=1` held on | 1 | 8 | 0 |

Mode 0 reproduces main, mode 1 does nothing (as the source read said), and modes 2 and 3 bring the stepping down to the
engine setting's level without the setting. In 120 s real-time runs the four modes are within noise of each other (74.6
to 75.4 fps), and a photo-mode camera cut shows the same single step with mode 0 and mode 3: no smear is carried across
a cut. Mode 3 stays the default (no proxy rebuild). The counts are numbers from clips; nobody has judged the clips by eye
yet.

## Numbers (cloud, the game's own code built standalone)

Frigate at 9 kn, heeled 6 degrees, 25 s, 256 cells:

| | as before | fitted |
|---|---|---|
| Cells within 8 m of her side at the 0.6 m limit | 85% | 0% |
| Bow crest beside her | 0.60 m (the limit) | 0.09 m |
| Step in the drawn wake across her skin | 1.20 m | 0.17 m |
| Foam in her lane astern | 0.56 | 0.42 |
| Foam on the sea beside her | 0.00 | 0.00 |
| Wave spread 3 to 20 m astern | 0.14 m | 0.05 m |

Bluebonnet: step at her skin 0.91 to 0.08 m. Maxi: 0.62 to 0.18 m.

Hull cut on the real ring layout, frigate upright, share of her waterline with a notch deeper than 25 cm:

| Camera | as before | fitted |
|---|---|---|
| 47 m astern | 54 to 64% | 0% |
| 75 m astern | 65 to 79% | 0% |
| 50 m abeam | 55 to 72% | 0% |
| 16 m abeam | 28 to 49% | 0% |

Heeled 6 degrees: 0 to 1%. Heeled 15 degrees: 2 to 6% (the lee topsides, see P3).

## Tests

`SailingSim.Visual.FrigateTeeth.WakeFit`, `.HullClipFit`, `.BowSheet`, `.FoamWash`. `SailingSim.Visual.WakeGridAhead`
now sails the frigate both ways (fitted, her wake astern is smaller: 2 cm of spread is asked, 5 cm with the push as
before). `SailingSim.Visual.WakeGridShip` and `SailingSim.Visual.HullClip` are unchanged and pass.

## What the machines found (Dec 9 and 10)

- PC stills of the first head (page "Frigate Teeth Fix Stills", 4K High, 7.7 kn, heel 11 degrees): the default has a
  clean waterline; `-SailingClassicHullClipEdge` brings the dark stair-step teeth back; `-SailingClassicWakePush` raises
  a grey-white sheet that climbs her side; the other switches show no change in a still. In the gale the default is
  clean too. The J/22 and the Hobie 16 look the same with and without the five classic flags.
- PC cost of the first head: 72.3 fps against 78.7 with the classic flags (game thread +1.4 ms, render thread +1.1 ms,
  GPU flat). Two causes, both fixed in the next head: the 30 Hz foam step (now off) and the hull clip's margins changing
  on most frames (now held). To be measured again.
- PC stills of the first head, more views: her bow at `-SailingWakeFitHead=0.45`, `0.7`, `0.9` and `1.2` and with the
  classic push: a broad white wash fans out from her bow at 0.45 and 0.7, thinner at 0.9, and at 1.2 and with the classic
  push the water against her side is dark and glassy. The head stays 0.45. Heeled 18 degrees (wind 20, TWA 120) her lee
  waterline is smooth by default and notched its whole length with `-SailingClassicHullClipEdge`. An olive patch on her
  port quarter astern is in every variant including all classic and no foam memory: it is main's (it reads as her sails'
  reflection), as are a few small square flecks by her bow and white streaks at her lee quarter.
- PC on the second head: MSVC clean, Smoke 40 and the four FrigateTeeth tests without a failure; the stutter count above.
  The cost, default against the classic flags run back to back three times (4K High, 120 s): 69.2, 66.4, 72.5 fps
  against 66.8, 71.8, 67.7; means 69.4 against 68.8, game thread 10.81 against 10.80 ms, water CPU 3.68 against 3.70 ms,
  GPU flat. The PC swings 5 to 6 fps run to run on its render thread, so this says no measurable cost, not a tight number.
- Mac on the third head (c15560c): build, the four tests, Visual 178, Smoke 40 and the water gate on all views green. The
  frigate bench (12 s, three rounds): main 52.7 fps, game thread 3.80 ms, p99 20.4 to 20.9 ms; this PR 51.5 fps, 4.18 ms,
  p99 21.0, 32.6 and 36.6 ms. The game thread time is the bow sheet's extra points (taken out in the fourth head). The
  p99 is not explained yet: 60 s traced runs are asked for.
- Mac on the fourth head (25b5bf0), 60 s traced frigate runs, two rounds: main 54.1 and 52.7 fps, game thread 3.79 and
  3.98 ms, 1 and 5 frames over 30 ms (a render-thread burst to 200 ms in the second); this PR 53.8 and 54.0 fps, 3.85 and
  3.83 ms, 0 and 1 frames over 30 ms. The slow frames are main's own, and the game thread is back to main's. The four
  tests, Visual 178 and Smoke 40 green; the water gate did not run (a harness fault, an empty test log) and is run again.
- PC on the fourth head: MSVC without an error, Smoke 40, the four tests, a clean package, and the waterline still
  unchanged.
- PC stills from low and dead ahead (first head's package): no bow wave at her stem by default. See P4, "The sheet from
  her stem".
- Mac on the fifth head (9f0ec5b): build, all 607 tests, a full cook and the water gate on every view green (storm High
  45.9, Medium 61.4). Frigate bench, three rounds each: main 52.9 fps, game thread 3.85 ms, p99 20.6 ms; this PR 53.1,
  3.83, 20.7.
- PC on the fifth head: 24 stills of her stem (7.7 to 7.9 kn, heel 11 degrees) and a 10 s clip. No bow wave with any
  switch. See P4, "The frigate drew no sheet at all".
- Mac on the first head: tests and the water gate green, the frigate bench 53.0 fps against main's 53.1.

- The sixth head (32fa2fe) did not build on the PC: its unity build puts files in different batches from GitHub's MSVC
  job, and two files this PR does not touch lost a name they had been borrowing from a neighbour (`CannonBattery.cpp`
  bare `CmPerMeter`, `SailingHUD.cpp` no `Camera/CameraComponent.h`). The seventh head (5d59d02) takes the same two-file
  fix as #899 (411b745), byte for byte, so the two merge without a clash there. No game change.
- Mac on the sixth head's game code: build, the four tests, all 607 tests, a full cook and the forced water gate on every
  view green (storm High 46.0, Medium 63.2). The debug line shows the sheet (25.87 to 16.48 m of a bow at 26.83 m, 40 lip
  points). The frigate's demo holds TWA 70 and makes 2 to 5 kn, where the curl costs nothing measurable (52.9 fps, game
  thread 3.83 ms; classic sheet 52.8, 3.90; main 52.9, 3.79). On a broad reach at 8.2 to 8.5 kn, three alternating
  rounds: main 55.5 fps, game thread 3.66 ms, p99 19.4 ms; this PR 54.3, 3.92, 20.6; `-SailingClassicBowSheet` 55.2, 3.65,
  19.6. By eye at 4.9 and 9.3 kn: the curl starts at the cutwater and runs aft along the bow, a thin band.
- PC on the seventh head (5d59d02, page section E): MSVC without an error, the four tests, Smoke 40 (one old warning,
  optional sound samples, the same on main) and a clean package. Her stem at 7.9 kn from low and dead ahead and off the
  bow, five ways: by default a thin white curl hugs her stem and runs aft along the waterline on both bows; none with
  `-SailingClassicBowSheet`; `-SailingBowSheetHead=1.2` a little taller and brighter; the shoulder start and 0.4 close to
  the default from these views. The debug line: 20 by 8 points, 3.56 m wide, the head at its 0.90 m cap from about 3 m/s,
  the wake beside her 0 to 0.13 m. From 75 m her sides are clean with and without the curl (no sheet climbing her, no
  teeth, one smooth dark line from stem to quarter). Two 10 s clips (wind 16 and 20): the white stays at her stem
  throughout.
- PC, the other two long hulls (5d59d02 package, camera aimed at the bow, default against `-SailingClassicBowSheet`).
  The maxi at 10.1 kn, heel 8 degrees: her sheet now starts at her plumb stem (14.86 to 9.61 m of a bow at 15.00 m;
  main's began at 12.00), head 0.52 m, 2.07 m at its widest. A white feather peels off each side where the water meets
  her stem and lies back along her topsides; no fin ahead of the stem, no flat white blob, nothing standing off. Classic
  shows only a small streak on one side and nothing at the stem. The J-Class yacht at 9.0 kn, heel 7 to 8 degrees: her
  bow overhangs her waterline, so the sheet keeps main's span (14.96 to 8.41 m of a bow tip at 18.70 m: 80% of it is
  aft of where her keel line meets the sea), head 0.55 m steady and 0.91 m in a slam, 2.54 m at its widest. By default
  a clean white bow wave rolls back from her stem on both sides; classic is lower and flatter and from off the bow
  shows a flat pale slab to port. The default is the better picture on both.

## Before the switches stay on

- Every check asked of the two machines is in and green on the game code of 5d59d02. All six switches stay on.
- Had anything not been green on both by the queue's close on Dec 14, its switch would have been set to 0 to wait for
  Jan 15 (for P4 that leaves the frigate with no bow curl, as on main). The switches remain for that.

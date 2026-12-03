# Rope sim (rope physics)

Plan: the Claude Doc "Sheet rope physics plan" (Dec 2 2026), https://claude.ai/artifact/3ptg43acovMTDABnwvibgh.
Bean's ask: sheets that lie on the boat's shapes without sticking out or clipping, and that swing and move like real
rope when the jib is trimmed, eased, tacked or let fly. Dec 3: "i want the new rope physics added before dec 11" and
"ropes on all boats should be updated (for the frigate this can be adjusted as needed for performance)".

Two parts. **The solver** (phase A, `RopeSim.h`): one rope, its checks, and a page to tune its feel in a browser.
**The loose rope layer** (`RopeLoose.h`, below): every rope the player's boat draws, on every boat, goes through it,
and the slack ones are solver ropes. `-SailingNoRopeSim` keeps today's ropes (the lay alone).

Feel preview (the same solver, ported to the browser): https://claude.ai/artifact/5E2A8baG4BHa69xLg89QYx, and
`docs/rope-sim/preview.html` here (one file, open it in any browser).

## What is in it

- `Source/SailingPhysics/Public/RopeSim.h`: `Sailing::RopeSim::FRope`, plain C++ with no Unreal headers, header only.
- `Source/SailingPhysics/Public/RopeLoose.h`: `FLooseRopes` (the layer), `FHeightField` (the boat as a rope meets it),
  `FCapsule` (the mast, the crew). Plain C++ too.
- `Source/SailingPhysics/Private/RopeSimChecks.inl`, `RopeLooseChecks.inl` and `RopeLayChecks.h/.cpp`: seventeen checks,
  run by `scripts/rope-check.sh` standalone (a few seconds) and as `SailingSim.Visual.RopeSim.*` in the editor.
- `Source/SailingSim/Private/BoatModelVisuals.cpp`: the hookup (`LayFineRopes` step 3, `BakeRopeField`,
  `FRopeLooseState`, the call in `UpdateModelRig`).
- `docs/rope-sim/preview.html`: the bench Bean tunes with.

## The loose rope layer (in the game)

The game already lays every rope of the player's boat along a clean path each frame (`RopeLay.h`: straight under load,
sagged when slack, lifted over the boat, bent round blocks). The layer sits right after that. Each **piece** of rope
(a sheet from clew to lead, the part from lead to winch, a tail, each part of the mainsheet tackle, the vang, a
spinnaker sheet or guy) is handed over with its laid path and the slack the rig gives it, and comes back either as it
was (tight: today's rope, untouched) or as a loose rope. The rest of the drawing is unchanged: 25 rings a line, the
same vertex count, the same braid.

No rope has code of its own, so it works from any boat's rig. The rules:

- **Slack makes a rope loose.** More than 0.4% of slack and the piece becomes a solver rope; back under 0.2%, and its
  length caught up, it is the lay again. The drawn rope turns from one into the other over a quarter of a second.
- **A rope let go falls from where it was.** A piece that turns loose starts from the path it was drawn on the frame
  before, not the new one. At a tack the old working sheet is a straight line one frame and a slack rope falling from
  that line the next. Nothing is redrawn somewhere else (the pop the lay had).
- **Hands move rope at the speed of hands.** A loose piece's length follows the lay's: in at 1.7 m/s, out at 1.5 m/s,
  never shorter than the straight line between its ends. So the lazy sheet is pulled round the front of the mast by
  the clew, lies on the cabin top, and the new working sheet comes tight hand over hand.
- **A piece keeps who it is.** A jib sheet is one piece working and lazy (`FRigLine::Loose`, 10 + its colour), though
  the lines it is drawn with change. Other lines are known by name, colour and place.
- **It lies on the boat.** The boat is a height field baked when the boat changes (`BakeRopeField`: asks
  `CrewInsideBoat`, the same solid boat the lay and the crew use, down each column of a 2 cm grid, 3.5 cm on the
  biggest boats; on a worker, the lay alone until it is there). The mast is a capsule from the config (the one
  `SailingSim.Visual.SheetClearance` checks), the crew's flesh the lay's capsules; the arm of the hand that holds a
  rope is left out.
- **It feels the boat.** Gravity as felt aboard (`FBoatTelemetry::AccelBody`, eased over 0.08 s, 3 g at most), her
  turning (`AngularVelocity`, `AngularAccelBody`) and 0.6 of the apparent wind.
- **It stays the lay where it cannot be right.** Pieces under 15 cm, pieces laid under an overhang (a point more than
  6 cm under the height field: the field has no undersides), knots, coils and winch turns (baked paths), a
  self-tacker's sheets, and anything past 900 loose points aboard.
- **It is given rope, not laid again.** Hauling slows as a rope stretches past 1.5% (hauling itself stretches it 1 to
  2%) and stops at 3%: a rope lying round something is drawn snug to it and no further. Stretched past 3% (a lazy
  sheet dragged by a fast clew, a tail over an edge, a lay that goes through the mast) it gets the rope it is short
  of. Only a rope that cannot come home is laid again: one whose lay is tight (a working sheet) with more rope out
  than its lay that will not be hauled for half a second; one whose lay is slack with a quarter more rope out than
  its lay and 20 cm that will not be hauled for 1.5 s; and one the solver gave up on. A jump (the boat put somewhere
  else, a restart, the clock set, or the lay's own: the J/22's traveller car changes sides in a frame when the main
  flogs through a tack, and her 29 cm tail goes with it) starts the rope again from its lay that frame.
- **Round the mast it waits for the sail.** The mast is a post (`FCapsule::bPost`): a rope cannot pass over its ends,
  so it is one side of it or the other (`TurnsRound` counts how often the loop out along the rope and back along the
  lay goes round the mast). In a tack the game changes the sheets over when the jib goes aback, before its clew is
  across: the new working sheet's lay is then the straight line to the clew on the far side, behind the mast or
  through it, while the rope lies round the mast's front. Such a rope is not hauled (hands cannot bring it round, the
  sail does) and is given what the clew pulls out of it; once the clew has brought it round it is hauled as any
  other. If nothing brings it round in 1.5 s (`CaughtSeconds`: an overlapping genoa's lazy sheet when the clew comes
  aft of the mast and the lay changes its way, or a clew through the mast) it is laid again, the lay's side. A lay that
  stays through the mast holds its rope for 1.5 s and no longer. The rope is also kept 1 to 2.5 cm further off the
  mast than its skin, because the drawn rope's rings cut a bend's corner.
- **A lazy sheet crosses in front of the mast.** In a tack the clew goes round the mast's front and takes its sheets
  with it, so a real lazy sheet lies round the front of the mast. A model whose `LazySheetVia` is behind the mast
  (the hero J/22's, 35 cm aft of it) had its rope wound once round the mast by every tack: both sheets were laid
  again, and until they were the new working sheet lay round the mast's foot (2.3 cm into it in
  `SailingSim.Visual.SheetClearance` on the PC at 34ed8a9). With rope physics on, such a boat's lazy sheet is laid
  in front of the mast instead (`RopeSim::LazySheetFront`: far enough forward for its run to the lead to pass the
  mast by 3 cm, 14.9 cm in front of the J/22's mast's middle, a hand over the deck there), wherever the clew is. The
  lay alone (AI boats, `-SailingNoRopeSim`, Low) keeps the model's way, and so do boats whose via is already forward
  of the mast.
- **A boat put down settles.** A boat that has just been put down (a start, a drill, the R key, another launch spot:
  `ASailboatPawn::ResetBoat`) has her jib where the reset left it, and its clew swings out to its side behind the
  mast, where nothing takes the lazy sheet round the front as a tack does. The rope lay behind the mast with its lay
  round the front, and the mast's fail-safe laid it again 1.5 s after every start (frame 75 of the Mac's J/22 run at
  b30f67c, frame 94 at 47b63e0). Now `ResetBoat` starts the ropes again from the lay, and for 3 s after they start
  (`FLooseSettings::SettleSeconds`) a rope the wrong side of the mast goes straight back to its lay, in the frames
  the boat is put down in. It is not a fail-safe and is counted apart ("settled after a start" in the debug line).
- **Pulled on, it runs out.** A rope that is still easing to its lay's length and is stretched more than 0.2% gets
  the rope it is short of at once, up to the lay's length: a lazy sheet runs through its block as fast as the clew
  takes it, not at the speed of hands.
- **It holds still when the world does.** The same clock gives the same ropes to the bit (photo mode), and the same
  run gives the same ropes (no dice).
- **Who gets it.** The player's boat on Medium and up. AI boats, the ghost, Low and `-SailingClassicRopes` are as
  before. `-SailingDebugRopeSim` logs the pieces, loose, awake, points and fail-safes by cause once a second, and every rope
  that starts again from its lay by name and why (the solver, caught stretched, the mast, a jump), and every rope put
  back on its lay while the boat settles after a start; the bake logs its size and time once.

**The frigate.** Her running rigging is part of her model (`ShipModelVisuals.cpp`: rope runs as mesh parts), not live
lines, so nothing here touches it and it costs her nothing. Live rope on her means rebuilding those runs as live
lines: after the release.

## How the rope works

A rope is a row of points with a fixed length of rope between neighbours, stepped 240 times a second off the game's
clock (so it is the same at 30, 45, 60 and 120 frames a second, and stops when the clock is held).

- **Fittings cut it into spans.** A fitting is Held (a clew, a cleat), Running (a block or fairlead: rope passes
  through) or Free (the bitter end). A ledger says how far along the rope each fitting is, so trimming a metre at the
  cleat makes the sheet a metre shorter, the tail a metre longer and the braid run a metre through the cleat.
- **It keeps its length.** All of a span's lengths are solved at once (a Newton step on a tridiagonal system), with
  point-by-point sweeps where that does not help, and one hard limit: no point is ever further from a held end than
  the rope between them is long. A rope hung between two points takes the catenary's sag and a hanging one swings at a
  hanging chain's period.
- **It bends like rope, not chain.** A soft bending limit and friction inside the bend: wriggles die in about a second,
  long swings carry on. Rope fed straight down onto a deck opens into loops, the same way every time (no dice).
- **It lies on the boat.** The boat is a distance field (anything that answers "how far outside am I, and which way is
  out"). Points and the middles of segments are kept a rope's radius outside, with friction along the surface.
- **It feels what the boat does.** Gravity as felt in the boat's frame (heel, pitch, roll rates), and the wind's drag.
- **A block lets rope run to the side that pulls.** Only a stretched side pulls; slack does not find its own way
  through a block.
- **A loaded sheet is still the drawn lay.** Each span can be held to the rope lay's path (`RopeLay.h`) from 0 (loose)
  to 1 (the lay itself), so a sheet under load is exactly today's rope and lets go into the sim without a jump.
- **It sleeps.** A rope that has stopped moving costs nothing until its fittings, its feed or the boat move.
- **It cannot blow up the game.** A bad number, a hitch or a reset lays the rope again from its fittings.

## Checks (`scripts/rope-check.sh`, Dec 3 2026, clang -O2; gcc and -O0 pass too: 29 of 29)

| Check | Measured | Pass mark |
| --- | --- | --- |
| Hang | sag 60.13 cm against the catenary's 60.09 cm (0.06% off) | under 2% |
| Swing | period 2.374 s against a hanging chain's 2.359 s (0.63% off) | under 5% |
| Length | 4 m tail whipped at 5 m/s: 0.038% off; sheet flogged and snapping tight: 0.24% on average, 5.1% at the worst instant | under 1% (average), 20% (instant) |
| Over a curve | lies 1.02 mm off a spar's surface, 0 mm into it | under 2 mm |
| Stays out | lazy sheet flogged over the trunk in a rolling boat: 0.00 mm into the boat, never laid again | under half its radius |
| Tight and steady | loaded: 0.000 mm off the lay; sheeted in from flying: 13.8 cm a frame at most | under 2 mm; no jump |
| Comes to rest | dropped tail asleep in 2.15 s; 12 of 12 hanging ropes asleep (3 m and 1 m, 0.1% to 15% of slack) | under 3 s; all |
| Trim | 1 m trimmed moves exactly 100.00 cm; through a block the total changes by 0.000000 cm; flogged slack creeps 0.10 cm | exact; under 1 cm |
| Frame rates | 30, 45 and 60 fps end within 0.16 cm of 120 fps after 2 s | under 2 cm |
| Fail-safe | held clock unchanged to the bit; a 2 s hitch runs 12 steps, not 480; a bad number is laid again once | all true |
| Cost | 87 to 112 ns a point a step here (it varies run to run): 648 points cost 0.23 to 0.29 ms a frame at 60 fps | reported, not a pass mark |
| End feed | a rope hauled 330 to 305 cm and eased to 345 through its far fitting: on its ledger to 0.00% throughout | under 1% |
| Field | the baked boat against the model it was baked from: the same within 0.000 cm over deck and roof, never lets a rope into the model, reaches 2.5 cm past it at edges | 0.1 cm; 0; under 3.5 cm |
| Loose tack | both jib sheets through a tack as the game hands them over: 1.9 mm into boat or mast at most; no place on a drawn sheet moves more than 7.0 cm in a frame; the sheet let go passes 22.0 cm clear of the mast's middle, round its front; the new sheet is tight 0.17 s after; no fail-safe | half the radius; 12 cm; over 5 cm; 2.5 s; 0 |
| Loose caught | a tack with the sheets changing over 1.2 s before the clew is across (a clew that sheets aft of the mast): the new working sheet is stretched 2.2% at most, no place moves more than 8.5 cm in a frame, no fail-safe, tight 0.55 s after. A genoa's lay changing its way round the mast: the rope waits unstretched (0.37%) and is laid again once after 1.57 s, never into the mast; with the lay itself through the mast, or through a post 12 cm in radius (6% further round than through), it is not laid again: it keeps the rope it needs, stretched 3.8% at most (at 47b63e0: laid again through the post, 9.6 cm deep) | under 5%; 12 cm; 0; 2.5 s; under 1%; under 1.75 s; once; 0; under 4% |
| Loose front | the model boat's tack with the lazy sheet laid 35 cm behind the mast: laid again twice by the mast's fail-safe, a place moving 75.3 cm in a frame. Laid in front of the mast (18.4 cm in front of its middle here, its run to the lead passing the mast by 3.00 cm): nothing laid again, 7.2 cm in a frame at most, 0.00 mm into the mast, the new working sheet tight 0.55 s after, the sheet let go crossing 20.0 cm in front of the mast | 3 cm; 0; under 12 cm; under 2.25 mm; under 2.5 s; over 6.5 cm |
| Loose settle | a boat put down, her jib's clew out to its side behind the mast (the lazy sheet's lay round the front). As it was: laid again once by the mast's fail-safe, a place moving 72.8 cm in a frame a second and a half after the start. Settling, put down twice: no fail-safe, back to its lay in the frames she is put down in (the last 0.38 s after), 4.9 cm in a frame at most after the first second, crossing 17.9 cm in front of the mast at the end. The clew from the centreline (its lay through the mast at first): the same, 4.5 cm. A tack 4 s after the start is not touched: no settling, no fail-safe, 7.5 cm in a frame, tight 0.55 s after | 0; under 1 s; under 12 cm; over 6.5 cm; 0 and 0; under 2.5 s |
| Loose rules | tight, short and under-the-roof pieces stay the lay; the point budget holds; a piece not handed over is forgotten; a held clock and a second run match to the bit; a 2 m jump of the ends or the clock set back is on the new lay that frame (0.05 cm) | all true |
| Loose cost | ten pieces, 522 points, all awake in a rolling boat: 0.37 to 0.40 ms a frame at 45 fps on one thread here | reported, not a pass mark |

## What the preview found

Building the bench (two jib sheets on a boat the size of a J/22, a crew that trims, tacks and lets fly) showed five
faults the first checks had not, each now fixed in `RopeSim.h`:

1. **Slack crept through a block.** The block passed rope by comparing the two sides' lengths as they lay, which for
   slack rope is noise. Now only a stretched side pulls, and it takes what it is short by.
2. **A nearly tight span never rested.** The last few millimetres of slack are where the length solve is at its worst.
   Within `TautBand` (0.5%) a span is solved as a rope a little shorter than it is, and is the straight line for the
   last tenth of the band.
3. **A still rope on long segments buzzed.** The first solve was skipped while the error was inside the tolerance, so
   the rope fell freely, was pulled back, and fell again. The first step is now always taken.
4. **A nearly tight span bounced 2 cm.** The hard limit was applied from one end and then the other, which hardly
   moves a point across a thin span. It is now the exact nearest place inside both limits.
5. **A still rope on short segments trembled.** One solve left a little of gravity's pull each step, which added up and
   was put back all at once 20 to 50 times a second. A rope at rest now takes two whole steps.

The checks now hang ropes from nearly tight to deep on long and short segments (faults 2 to 5) and flog slack rope at
a block (fault 1). That last check also passes under the old rule, so it records the behaviour without proving the fix;
the bench is what shows it.

## Known limits

- **Not gated or looked at yet.** The game builds and passes its tests with it on the Mac (below), but the boats and
  crew frame-rate gates, the PC's MSVC build of the game code and a look at stills are still to come.
- **Wires are not felt.** Shrouds, stays and lifelines are too thin for a rope's points to find. A loose sheet can
  cross a shroud, as the lay can.
- **No undersides.** The height field is the boat from above. A rope cannot run under a bimini, a
  bridgedeck or a side deck: such pieces stay the lay.
- **Ropes do not feel one another.** The parts of a mainsheet tackle swing side by side and can cross when the sheet
  is slack (worth a look in the Mac's stills).
- **A genoa's lazy sheet** (a boat whose via is forward of the mast and whose clew sheets aft of it: the game moves
  the lay aft with the clew) lies round the front of the mast, as a real one does, for 1.5 s after the clew has come
  aft of the mast; then it is laid again the lay's side (across the boat aft of the mast), which shows as one redraw.
  Laying it round the front like the J/22's needs the shrouds as things a rope meets (a genoa's sheets lead outside
  them): after the release.
- **Fail-safes in a tack.** The Mac's J/22 run at 47b63e0 (`Inputs/pr869/mac-47b63e0/game`) named them: the lazy
  jib sheet "caught stretched" three times in the tack and the mainsheet tail once (the rule then: stretched 3% for
  half a second), five "jumps" of the mainsheet tail (the traveller car's own, above) and the lazy sheet once at the
  start, the wrong side of the mast for 1.5 s. The J/22's sheets were wound round the mast by the tack ("A lazy sheet
  crosses in front of the mast"): laid in front they are not, and "given rope, not laid again" covers a rope that is
  only dragged. The Mac's run at b30f67c (`Inputs/pr879/mac-b30f67c`): no jib sheet line in the tack; the mainsheet
  tail's three jumps (the traveller car's own) remain, and the lazy sheet's line at the start, which was the boat
  settling ("A boat put down settles").
- **25 rings a line.** A loose rope's shape is drawn with the lay's ring count; tight coils on deck are smoothed.
- **Wind on deck.** 0.6 of the apparent wind everywhere; no shelter in the cockpit yet.
- **Segments under 2 cm** can tremble by a fraction of a millimetre when nearly tight; the layer builds at 5 cm and
  rebuilds between 2.5 and 10.
- **Snap instants.** A span snapping tight is up to 5% off its length for one step (a straight span, so it does not
  show).
- **Cost** is measured on a cloud machine, on one thread: 0.4 ms a frame at 45 fps for ten awake pieces. In the game
  the pieces run side by side (`ParallelFor`), tight and sleeping ropes cost nothing, and the bake is off the game
  thread. The Mac's High crew view (about 46.5 against 45) is the judge. If it costs too much: lower
  `FLooseSettings::PointBudget`, lengthen `SegmentCm`, or leave the mainsheet tackle the lay (`kNeverLoose`).
- **Feel.** The game's ropes use Bean's settings from the preview (`RopeSim::GameFeel()`, Dec 2 2026: "Rope feel:
  swing 0.10, wriggle 14, limp 4.00, grip 0.40, settle 5, wind 45%, block 0.005", the preview's Lively). The solver's
  own defaults stay as the eleven solver checks' reference rope; the layer's checks (Loose tack, rules, cost) run on
  Bean's. With his feel on the solver checks, three pass marks set for the stiffer rope are missed, as a livelier rope
  would: a dropped rope sleeps in 3.5 s (mark 3), a sheet snatched in moves 18.5 cm in a frame (mark 15), and the same
  rope at 30 and 120 fps ends 7 cm apart after two seconds of flogging (mark 2; it looks the same, it is not the same
  to the centimetre). Every rope still comes to rest and sleeps (hanging ones within 4.5 s).

## On the Mac (c46263d, Dec 3 2026, `Inputs/pr869/mac-c46263d` on the inputs branch)

Built clean with Unreal (0 warnings). `SailingSim.Visual` 129 of 129, with RopeSim 16 of 16, RigClearance,
SheetClearance, TrimmerTailsJib, SailShrouds and CrewHullClearance. SheetClearance took 42.3 s against 38.5 s on main
and RigClearance 34.3 s against 32.2 s (the tests bake each boat's shape at once). Loose cost on the Mac: 0.13 ms a
frame for ten awake pieces on one thread. SheetClearance lists 14 kinds of light contact against main's 9, each one or
two samples and none failed: a sheet 1.2 to 1.3 cm into the mast once on the J/22 and Bluebonnet, a lazy sheet by the
Catalina 22 helm's head once in a tack, the maxi's lazy sheet 7.4 cm into a rail sailor's back against 5.1 to 6.6 on
main. That was with the solver's default feel; Bean's came after.

On the PC (4be7ae9, `Inputs/pr869/pc-4be7ae9`): MSVC clean, Rope 26 of 26, Smoke passes, but SheetClearance failed:
Bluebonnet's lazy jib sheet 1.5 cm into the mast in three samples, reaching on port (one sample of 1.0 cm on the Mac,
which passes). The contact is 19 cm in front of the mast's middle on a mast 18.75 cm in radius: the rope's centre lay
on the mast's skin at its foot, drawn tight round the front of it. Fixed by the mast's rule and margin above (a rope
round the mast is not hauled, and stands 1 to 2.5 cm off it).

At 47b63e0, the head that merged as #869 (`Inputs/pr869/mac-47b63e0`, `pc-47b63e0`): Mac build clean, Visual 130 of
130, no "through the mast" line on any boat, SheetClearance 13 kinds of light contact; PC MSVC clean, Rope 27 of 27,
SheetClearance, RigClearance and Smoke pass. The Mac's gates at that head stopped at a test main was failing then
(`SailingSim.Drills.DinghyContent`) before they benched anything, so the frame rates first written here were an older
run's and are withdrawn. Measured after the merge, on main 4f07c3bb with the rope physics on (`Inputs/mac-main/
4f07c3bbf/gates-nt`: the boats and crew gates without their tests, High at full resolution): boats gate beam8 55.9,
beat15 50.8, marina 54.3, helm-eye 55.0 (38.9 on its first launch, 55.0 on the rerun beside main: a flap), slip 47.0,
crew 46.4 fps; crew gate beat15 50.5, helm-eye 54.9, slip 46.6, crew 46.1 (floor 45). The sweep of main before the
ropes (dfe29020) had crew 46.0 and slip 46.4: the ropes cost nothing these views can measure. In the game the J/22
had 13 pieces, 7 loose, 124 to 183 points; the restarts in her tack are under "Fail-safes in a tack" above.

## Running it

    scripts/rope-check.sh                 # all 29 rope checks (10 lay, 19 sim), a few seconds
    scripts/test.sh SailingSim.Visual.RopeSim
    scripts/test.sh SailingSim.Visual     # with RigClearance, SheetClearance, TrimmerTailsJib: they read the drawn ropes
    scripts/run-game.sh 20 -SailingDemo -SailingDebugRopeSim      # and with -SailingNoRopeSim to compare

## Next

The Mac's gates (boats, crew), stills of a tack with and without `-SailingNoRopeSim`, and the PC's build. After the release: the boat as a
true distance field (undersides, phase B), ropes that feel wires and one another, the frigate's running rigging as live
lines, hand over hand, coils, dock lines.

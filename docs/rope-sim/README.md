# Rope sim (rope physics, phase A)

Plan: the Claude Doc "Sheet rope physics plan" (Dec 2 2026), https://claude.ai/artifact/3ptg43acovMTDABnwvibgh.
Bean's ask: sheets that lie on the boat's shapes without sticking out or clipping, and that swing and move like real
rope when the jib is trimmed, eased, tacked or let fly. Phase A is the solver alone, with its checks and a page to tune
its feel in a browser. **Nothing in the game uses it yet** (that is phase C), so this change cannot move a frame rate or
a picture. No merge before Dec 11.

Feel preview (the same solver, ported to the browser): https://claude.ai/artifact/5E2A8baG4BHa69xLg89QYx, and
`docs/rope-sim/preview.html` here (one file, open it in any browser).

## What is in it

- `Source/SailingPhysics/Public/RopeSim.h`: `Sailing::RopeSim::FRope`, plain C++ with no Unreal headers, header only.
- `Source/SailingPhysics/Private/RopeSimChecks.inl` and `RopeLayChecks.h/.cpp`: eleven checks, run by
  `scripts/rope-check.sh` standalone (about a second) and as `SailingSim.Visual.RopeSim.*` in the editor.
- `docs/rope-sim/preview.html`: the bench Bean tunes with.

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

## Checks (`scripts/rope-check.sh`, Dec 3 2026, clang -O2; gcc and -O0 pass too)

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

## Known limits (for phase C)

- **Segments under 2 cm** (two rope diameters) can still tremble by a fraction of a millimetre when a span is nearly
  tight, and such a span stays awake. Nothing is seen, it only costs. Phase C keeps segments at 2.5 cm or more.
- **Thin things and long segments.** A rope round the 6 cm mast on 9 cm segments cut up to 4 cm into it for a step or
  two in a fast tack in the preview. Segments must be no longer than the radius of what they wrap, or contact must
  test the segment against the mast as a capsule.
- **Snap instants.** A span snapping tight is up to 5% off its length for one step (a straight span, so it does not
  show).
- **Wind on deck.** The bench puts the open-air wind on the whole rope. A rope lying in the cockpit needs the boat's
  shelter in phase C.
- **Cost** is measured on a cloud machine: 0.31 to 0.39 ms a frame at 45 fps for 648 moving points, against the plan's
  0.3 ms. The Mac's number comes with phase C; sleeping ropes cost nothing.
- **Not built with MSVC or Unreal yet.** The checks build with clang and gcc with warnings as errors; the PC and Mac
  builds are for after Dec 11.

## Running it

    scripts/rope-check.sh                 # all 21 rope checks (10 lay, 11 sim), about a second
    scripts/test.sh SailingSim.Visual.RopeSim

## Next

Phase B: the boat as a distance field (hull, deck, cockpit, trunk, spars) from the physics geometry. Phase C: the
player's J/22 sheets on the solver, blended with the lay by load. Bean's settings from the preview become `FSettings`.

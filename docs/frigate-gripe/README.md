# The frigate griping into sternway at TWA 70 (sailing-feedback #39)

**Found Dec 9 2026** on the PC (job FT922, the frigate water PR's build): with `-SailingDemo -SailingHoldTWA=70` the
frigate *Commonwealth* drifted astern, about -0.2 kn in 22 kn of wind and -1.1 kn in 30 kn, heeled 13 and 32 degrees.
At TWA 120 she sailed normally.

## What happens

Her physics, trimmer and autopilot sail her fine at TWA 70 in a steady wind (offline, standalone: 8.8 kn in 22 kn,
11.2 kn in 30 kn, heel 8 and 14). The game's wind is gusty and shifty (the Mann tile and the slow shifts). Offline with
the game's own turbulence tile, the demo's setup reproduces the PC's numbers: gusty 22 kn from a standing start averaged
-0.6 kn, gusty 30 kn -2.4 kn, TWA 120 13.5 kn.

Two things put her there:

1. **She starts with her yards square.** The game starts a boat at 3 kn on her course with default controls; for a
   square-rigger that is every yard square, so on a close reach every sail is aback from the first second. The trimmer
   braces at the crew's 2 degrees a second, and in a fresh breeze she lost her way before the yards were round.
2. **She gripes.** Under all plain sail in the gusts her weather helm grows faster than the rudder's grip (worst at low
   speed). With the helm hard up (the demo's helmsman gives 0.8 of it) she still comes up past 50 degrees, the yards go
   aback and she makes a stern board she never recovers from.

## The fix (game code only)

- `BraceYardsForCourse` (`ShipSailPlans.h`): `ASailboatPawn::ResetBoat` braces a square-rigger's yards for the course
  she starts on (as `SailShipPlan` does before a polar run), on the controls and the state. Every frigate start that is
  under way (not `-SailingMooring`, not at 0 kn), the player's too: a start with every sail aback is a bug, not a feel.
- `DemoShipStartYawDeg` (`ShipSailPlans.h`), demo only: without `-SailingTWA` the demo starts her on the launch's heading,
  and a Gulf launch pointing near the wind's eye had her in irons from the first second (Mac, c670ead, Gulf demo with
  `-SailingHoldTWA=70` only: astern from 20 s at 22 and 30 kn, restarted twice; offline from TWA 20: 47 to 158 s astern
  in 300 s). A launch closer to the wind than 70 deg is turned off it to 70 deg on the same tack (the stuck restarts too).
- `DemoShipSailPlan` (`ShipSailPlans.h`): the demo carries the sail her officers would for the wind and her course. The
  table is what `SailShipSteady` picks as fastest under her heel cap at the polar's angles (run Dec 9 2026):

  | course | plan |
  |---|---|
  | TWA under 80 | topgallants in below 19 kn, double-reefed topsails from 19 |
  | TWA 80 to 110 | all plain sail below 10 kn, royals in below 22, single-reefed below 26, double-reefed above |
  | TWA 110 and larger | all plain sail below 34 kn, topgallants in above |

  Within 2 kn of a change she keeps what she carries. The close-reefed plan (5) is left out: in the gusts it lost
  steerage on a beam reach. Log: `Demo: <n> kn of wind, the ship carries <plan>`.
- `FShipGripeEase` (`ShipHandling.h`): the backstop. If she still gripes, the demo's crew ease the after sails as the
  officer of the watch did: 8 degrees or more inside the course with the helm at 0.9 of the helmsman's limit for 3 s,
  on a course held 20 s and not turning toward it (her TWA's 5 s mean rate under 0.25 deg/s: a bear-away has the helm
  hard over too), the spanker is brailed and the mizzen's sails clewed up (the sails abaft her pivot are what turn her
  up). They are set again after 2 minutes at least, with the helm's mean under half and no gripe, once the 2-minute
  mean wind is under 0.8 of what it was, or after 10 minutes whatever the wind (one more try). Set again in the same
  wind she gripes again as they draw, so they are not set again on an easy helm alone. Only sails this ease took in are
  set again, and the spanker only if no order set it since. The pawn feeds it the boat's clock, so a held world
  (photo mode) counts nothing. The log says `Demo: griping at ... spanker brailed, mizzen clewed up (n)`.

Only the demo (`-SailingDemo`, `-SailingHoldTWA`, soaks and bench views) eases her sails or chooses her plan; the
player's sail orders stay theirs. Each `ResetBoat` (default controls: all plain sail) starts the demo's plan and ease
again.

## Numbers (offline, the game's physics standalone with `Content/TerrainData/Wind.mann`, gusts 0.12, shifts 8 deg)

From the game's 3 kn start, 600 s, mean forward speed and slowest one-second mean after the first two minutes:

| gusty, 5 wind seeds each | before | fixed: mean | fixed: slowest second | seconds astern |
|---|---|---|---|---|
| 16 kn, TWA 70 | | 6.2 to 6.6 kn | 4.7 | 0 |
| 22 kn, TWA 70 | -0.6 kn (seed 1, from rest) | 7.7 to 8.6 kn | 5.6 | 0 |
| 22 kn, TWA -70 | | 7.7 to 8.2 kn | 5.5 | 0 |
| 22 kn, TWA 90 | | 10.9 to 11.6 kn | 9.6 | 0 |
| 30 kn, TWA 70 | -3.0 kn (seed 1) | 9.4 to 10.7 kn | 5.8 | 0 |
| 30 kn, TWA 90 | | 12.7 to 13.3 kn | 9.5 | 0 |
| 30 kn, TWA 120 | | 14.1 to 14.7 kn | 11.3 | 0 |
| 34 kn, TWA 70 | | 10.1 to 11.1 kn | 5.1 | 0 |

Without the tile (the slow shifts only): 22 kn 8.6 kn, 30 kn 10.6 kn. In a steady 22 kn she sails 8.6 kn with no ease.
A bear-away from 70 to 130 in 16 and 22 kn eases nothing. In a 1500 s gusty 30 kn run the ease cleared once (the
10-minute retry) and she kept way on.

Tighter than her six points (67.5 deg) she is still marginal in a gusty gale: QA's 30 kn at TWA -65, seed 8, averaged
5.9 kn but had 37 s astern (without the fix -1.9 kn and 367 s), and 26 kn at TWA 60 averages about 5 kn. QA's own seeds
6 to 10 at 18, 22, 26 and 30 kn, TWA 70 and 75 on both tacks, never went astern.

(The PC saw -0.2 kn at 22 kn in the game: where the gusts fall decides whether 22 kn tips her over; 30 kn always did.)

## Tests

- `SailingSim.Physics.ShipGripeEase`: gusty 30 kn, TWA 70 seed 1 and TWA -70 seed 7 (before the fix -3.0 and -2.3 kn;
  seed 7 needs the ease, not only the plan), never astern after two minutes and over 7 kn on average; a bear-away 70 to
  130 eases nothing. About 1,100 s of simulated sailing (40 s standalone at -O2).
- `SailingSim.Physics.ShipGripeEaseSails`: held 30 deg inside the course with the helm hard up, not eased at 20 s, eased at
  24 s, the spanker and mizzen only; `Reset` sets them again; a J/22 is never eased.
- `SailingSim.Physics.DemoShipSailPlan`: the table and its 2 kn hold, and the demo's start heading.

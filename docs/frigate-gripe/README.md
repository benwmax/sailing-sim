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
  under way (not `-SailingMooring`, not at 0 kn).
- `FShipGripeEase` (`ShipHandling.h`): the demo's crew ease the after sails when she gripes, as the officer of the watch
  did: 8 degrees or more inside the course with the helm at 0.9 of the helmsman's limit for 3 s, the spanker is brailed
  and the mizzen's sails clewed up (the sails abaft her pivot are what turn her up). They are set again once the breeze
  has eased (in 2 minutes at least, the 2-minute mean wind under 0.8 of what it was, the helm's mean under half, not
  griping). Set again in the same wind she gripes again as they draw, and offline at 30 kn that caught her aback before
  they were in again, so they stay in while the wind holds. The log says `Demo: griping at ... spanker brailed, mizzen
  clewed up (n)`.
- `DemoShipSailPlan` (`ShipSailPlans.h`): in a whole gale (32 kn and up, 2 kn either side kept) the demo carries
  double-reefed topsails with the wind forward of 100 degrees and the light sails in abaft it. Log:
  `Demo: <n> kn of wind, the ship carries <plan>`.

Only the demo (`-SailingDemo`, `-SailingHoldTWA`, soaks and bench views) eases her sails or chooses her plan; the
player's sail orders stay theirs. The braced start is every start.

## Numbers (offline, the game's physics standalone with `Content/TerrainData/Wind.mann`, gusts 0.12, shifts 8 deg)

Mean forward speed after the first two minutes, from the game's 3 kn start unless noted:

| TWA 70, 600 s | before (yards square) | braced start | braced start + ease |
|---|---|---|---|
| steady 22 kn, from 4 kn | 8.6 kn | 8.6 kn | 8.6 kn (no ease) |
| gusty 22 kn | 6.9 kn (-0.6 from rest) | 7.3 kn | 7.4 kn |
| gusty 30 kn | -2.5 kn | -2.3 kn | 9.6 kn, slowest second 7.3 |

(The PC saw -0.2 kn at 22 kn in the game: where the gusts fall decides whether 22 kn tips her over; 30 kn always did.)

From a standing start with the ease (no braced start): 16 to 30 kn at TWA 70, 90 and 120 made no sternway (5 to 14 kn).
At 34 and 40 kn all plain sail still made sternway with the ease; double-reefed topsails held 10.6 kn (34 kn) and
10.2 kn (40 kn) close-hauled, the light sails in 15.5 kn at TWA 120 in 40 kn.

## Tests

`SailingSim.Physics.ShipGripeEase` (steady 22 kn untouched; gusty 22 and 30 kn never astern after two minutes and 5 kn
or more; a reset sets the sails again), `SailingSim.Physics.DemoShipSailPlan`.

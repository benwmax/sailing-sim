# Demo autopilot out of irons (Dec 4 2026)

**What happened.** On main a50d93d0 the PC's 30-minute Hobie 16 soak (`Inputs/soak/hobie-a50d93d0`) spent the whole run head to wind. She drifted astern about 660 m at 0.7 kn. The Lagoon 42's 1 h soak also ended in irons.

**Why the stuck guard never fired.** It tested `|SpeedThroughWater| < 0.5 kn`. That speed is signed, so sternway at 0.5 kn or more read as moving, and the 20 s timer kept resetting.

**Why she never got out.** The irons recovery (`FEasyHelm`) runs only in Easy mode, which is off in the demo. A catamaran head to wind doesn't fall off on the helm alone, and the demo's forced tack every 12 s is a likely way in.

## The fix

**The guard** (`ASailboatPawn`, demo block):
- Stuck now means aground, or under 0.5 kn *ahead*, so sternway counts.
- Aground restarts after 20 s as before. No way on restarts after 60 s, which leaves the recovery time to work.
- The log says why: `Demo: stuck at ... (in irons): restarting from the launch (n)`.

**The crew** (`FDemoIrons`, `EasyAssists.h`), on boats with a jib:
- **Recovery.** `FEasyHelm`'s irons recovery runs on its own, as `RecoverIrons`, in the physics step (`FBoatStepJob::DemoIrons`). After 3 s inside 45 deg under 1 kn, the crew back the jib, put the tiller over and let the main run. They stop once she is 60 deg off the wind.
- **Building way.** After a recovery the helm's target ramps from 75 deg down to the leg's angle as she reaches 0.4 x the true wind (4 kn at most). She stays on the tack she is on, so a forced tack waits until she is moving. The main is held out with it.
- **Logging.** Each recovery logs `Demo: in irons at ... backing the jib (n)`.

**Unchanged:**
- Easy mode's helm. `Update` is bit-identical: Easy irons and tack runs give the same numbers before and after.
- Una-rigged dinghies (Sunfish, ILCA, Moth). Letting the main run held a Sunfish in irons longer, so the dinghy is left to its helm.
- Players. The demo runs only for benches, soaks and recordings.

## Standalone results

The runs below use `RunDemoIrons`: head to wind with no way on, the demo pilot on a 45 deg leg, and the trim assist, for 120 s. "Filled" means past 40 deg and over 1.5 kn ahead. "Moving" is the share of the run spent that way.

```
J22          6 kn  fix: filled  38.4 s moving 0.68 end    45   4.0 kn | none: filled  47.3 moving 0.48 end    45   4.0 kn
J22         10 kn  fix: filled  21.3 s moving 0.82 end    45   5.4 kn | none: filled  26.4 moving 0.71 end    45   5.4 kn
J22         14 kn  fix: filled  15.3 s moving 0.82 end    44   6.0 kn | none: filled  26.7 moving 0.78 end    44   6.0 kn
J22         18 kn  fix: filled  12.4 s moving 0.85 end    45   6.2 kn | none: filled  18.6 moving 0.85 end    45   6.2 kn
Hobie16      6 kn  fix: filled  27.7 s moving 0.46 end    46   4.3 kn | none: filled  -1.0 moving 0.00 end     1  -1.1 kn
Hobie16     10 kn  fix: filled  14.5 s moving 0.88 end    45   7.2 kn | none: filled  -1.0 moving 0.00 end     3  -1.5 kn
Hobie16     14 kn  fix: filled  10.5 s moving 0.91 end    47  10.9 kn | none: filled  -1.0 moving 0.00 end     1  -2.1 kn
Hobie16     18 kn  fix: filled   9.2 s moving 0.92 end    46  11.6 kn | none: filled  -1.0 moving 0.00 end     2  -2.6 kn
Lagoon42     6 kn  fix: filled  -1.0 s moving 0.00 end    58   0.5 kn | none: filled  -1.0 moving 0.00 end     1  -1.1 kn
Lagoon42    10 kn  fix: filled  -1.0 s moving 0.00 end    47   1.1 kn | none: filled  -1.0 moving 0.00 end     1  -1.9 kn
Lagoon42    14 kn  fix: filled  44.1 s moving 0.13 end    63  -0.5 kn | none: filled  -1.0 moving 0.00 end     4  -2.4 kn
Lagoon42    18 kn  fix: filled  32.3 s moving 0.17 end    26   0.9 kn | none: filled  -1.0 moving 0.00 end     4  -3.1 kn
Sunfish      6 kn  fix: filled  63.9 s moving 0.47 end    43   2.9 kn | none: filled  63.9 moving 0.47 end    43   2.9 kn
Sunfish     10 kn  fix: filled  33.8 s moving 0.72 end    43   4.6 kn | none: filled  33.8 moving 0.72 end    43   4.6 kn
Sunfish     14 kn  fix: filled  24.9 s moving 0.79 end    43   5.9 kn | none: filled  24.9 moving 0.79 end    43   5.9 kn
Sunfish     18 kn  fix: filled  16.3 s moving 0.86 end    43   6.7 kn | none: filled  16.3 moving 0.86 end    43   6.7 kn
C22          6 kn  fix: filled  35.3 s moving 0.71 end    46   3.5 kn | none: filled  61.2 moving 0.33 end    46   3.4 kn
C22         10 kn  fix: filled  19.6 s moving 0.84 end    46   5.0 kn | none: filled  35.9 moving 0.60 end    46   5.0 kn
C22         14 kn  fix: filled  14.5 s moving 0.80 end    44   5.3 kn | none: filled  21.8 moving 0.73 end    44   5.3 kn
C22         18 kn  fix: filled  11.9 s moving 0.90 end    46   5.4 kn | none: filled  24.8 moving 0.79 end    46   5.4 kn
Corsair      6 kn  fix: filled  34.8 s moving 0.71 end    46   4.7 kn | none: filled  62.5 moving 0.12 end     3   0.4 kn
Corsair     10 kn  fix: filled  20.2 s moving 0.83 end    45   7.3 kn | none: filled  40.9 moving 0.66 end    45   7.3 kn
Corsair     14 kn  fix: filled  15.0 s moving 0.87 end    45   9.8 kn | none: filled  28.1 moving 0.77 end    45   9.8 kn
Corsair     18 kn  fix: filled  12.2 s moving 0.90 end    46  11.0 kn | none: filled  21.3 moving 0.82 end    46  11.0 kn
```

## Round 2: the multihulls' beat

**What the Mac found.** The Mac's 25 min Hobie 16 lake demo on d5bab0b showed the recovery working: 41 spells in irons, a median of 10 s each, and no restarts. But she went straight back into irons about every 37 s. She spent 28% of the run in irons, at a mean of 2.4 kn.

**Why.** The demo tacked every 12 s at 45 deg. A catamaran loses her way in each tack and never rebuilt it before the next one.

**The fix.** `FDemoBeat::For` now gives a multihull 60 s legs at 50 deg, used by the pawn and by the shoal guard's beat. Keelboats keep the old 12 s legs at 45 deg, which the bench views depend on.

**Standalone check.** `RunDemoBeat` runs 600 s in a steady wind from a close-hauled start. "Old" is the keelboat schedule.

```
Hobie       6 kn beat 50/60s: irons  0.0%  3.92 kn rec 0 | old irons 21.7%  1.10 kn rec 12
Hobie       8 kn beat 50/60s: irons  0.0%  5.52 kn rec 0 | old irons 25.4%  1.48 kn rec 13
Hobie      12 kn beat 50/60s: irons  0.0%  8.74 kn rec 0 | old irons  0.0%  5.62 kn rec 0
Hobie      16 kn beat 50/60s: irons  0.0% 11.21 kn rec 0 | old irons  0.0%  7.97 kn rec 0
Hobie      20 kn beat 50/60s: irons  9.5%  9.76 kn rec 10 | old irons 31.7%  2.16 kn rec 32
Corsair     6 kn beat 50/60s: irons  0.0%  3.89 kn rec 0 | old irons  3.7%  2.48 kn rec 2
Corsair     8 kn beat 50/60s: irons  0.0%  5.11 kn rec 0 | old irons 13.6%  2.18 kn rec 8
Corsair    12 kn beat 50/60s: irons  0.0%  8.03 kn rec 0 | old irons  9.9%  3.28 kn rec 7
Corsair    16 kn beat 50/60s: irons  0.0% 10.43 kn rec 0 | old irons  9.1%  4.25 kn rec 8
Corsair    20 kn beat 50/60s: irons  0.0% 11.28 kn rec 0 | old irons 11.9%  4.46 kn rec 12
J22         6 kn beat 45/12s: irons  0.7%  1.78 kn rec 1 | old irons  0.7%  1.78 kn rec 1
J22         8 kn beat 45/12s: irons  0.0%  3.98 kn rec 0 | old irons  0.0%  3.98 kn rec 0
J22        12 kn beat 45/12s: irons  0.0%  5.09 kn rec 0 | old irons  0.0%  5.09 kn rec 0
J22        16 kn beat 45/12s: irons  0.0%  5.37 kn rec 0 | old irons  0.0%  5.37 kn rec 0
J22        20 kn beat 45/12s: irons  0.0%  4.69 kn rec 0 | old irons  0.0%  4.69 kn rec 0
C22         6 kn beat 45/12s: irons  0.0%  1.84 kn rec 0 | old irons  0.0%  1.84 kn rec 0
C22         8 kn beat 45/12s: irons  1.1%  2.29 kn rec 4 | old irons  1.1%  2.29 kn rec 4
C22        12 kn beat 45/12s: irons  0.0%  3.72 kn rec 0 | old irons  0.0%  3.72 kn rec 0
C22        16 kn beat 45/12s: irons  0.0%  4.21 kn rec 0 | old irons  0.0%  4.21 kn rec 0
C22        20 kn beat 45/12s: irons  0.0%  3.91 kn rec 0 | old irons  0.0%  3.91 kn rec 0
Sunfish     6 kn beat 45/12s: irons 40.1%  0.67 kn rec 0 | old irons 40.1%  0.67 kn rec 0
Sunfish     8 kn beat 45/12s: irons  0.0%  2.55 kn rec 0 | old irons  0.0%  2.55 kn rec 0
Sunfish    12 kn beat 45/12s: irons  0.0%  4.46 kn rec 0 | old irons  0.0%  4.46 kn rec 0
Sunfish    16 kn beat 45/12s: irons  0.0%  4.79 kn rec 0 | old irons  0.0%  4.79 kn rec 0
Sunfish    20 kn beat 45/12s: irons  6.1%  2.84 kn rec 0 | old irons  6.1%  2.84 kn rec 0
```

The Lagoon 42 was pulled from Dec 11 (Bean, Dec 4). Her round-1 note below stands for her remodel.

**The Lagoon 42 is not solved.** The recovery gets her off to 60 deg in 30-40 s. Then she rounds up again at about 2 kn, with the pilot's tiller hard over and the main eased, which is her low-speed balance. The Lagoon thread owns that. Until it is fixed, the guard restarts her from the launch after a minute with no way on.

Test: `SailingSim.Physics.DemoIrons` (the recovery, and the multihull beat at 8 and 12 kn).

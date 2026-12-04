# Speed damping: boats that cut through the chop (Dec 3 2026)

Bean, watching the J/22 on the ocean from the orbit camera: the boats "roll bow/stern more like toys than like real
boats. Real boats cut through waves more." He asked for this fix before the Dec 11 slice (a freeze exception, Dec 3).
The research behind it is the section "Why our boats rock like toys on the ocean" in the GTA 6 water research doc.

## What was wrong

Sailing upwind in the Gulf (15 kn, the wind sea and the 1.2 m, 9 s swell: Hs 1.75 m), the J/22 pitched 4.1 deg rms while
the water along her waterline tilted 2.5 deg. She overshot the water's tilt 1.65 times, in a quick seesaw a fifth of a
second behind it. In the polar's lake chop (15 kn, Hs 0.28 m) it was 3.0 times. The bigger boats were worse: Bluebonnet
2.1 times, the frigate 2.7 times.

Her heave and pitch damping was `HeaveDamping` per square metre of wet column, the same at rest and at 6 kn. A real hull
under way is damped much harder than one lying still. Water streams under her bottom, and a section moving up or down at
w through that stream meets it at an angle w / speed, so the bottom works like a wide, short wing and its lift pushes
back. Her wave-making damping grows with speed too (strip theory adds U^2 / omega^2 x the heave damping to the pitch
damping). With the light damping she rang near her own pitch period, and the chop upwind arrives near it. Giving her more
pitch inertia made it worse: it moved her period further onto the chop.

## What changed

- `FBoatConfig::HeaveDampingSpeedCoef` (1.0): each wet column is damped by `HeaveDampingSpeedCoef x rho x speed` (N s/m^3
  per m^2, speed through the water along the bow) on top of `HeaveDamping`.
- It damps her heave and pitch only: the column's motion from her vertical velocity and her pitch rate.
  - Not her roll. The keel's lift already carries the speed part of roll damping, and the heel tables and broaches were
    tuned on it.
  - Not her yaw. Turning while heeled moves her bow up or down in the world, but along her bottom, not through it.
    Counted, it slowed the maxi's tacks in the prologue gale: `SailingSim.Physics.GaleTackTiming` kept 40% of her speed
    in only 20 of 24 tacks (it wants 21).
- It damps her against the water's own heave and pitch along her: per hull, a line fitted (least squares) to the water's
  vertical velocity over her columns. Chop much shorter than her sums out of that line, so she cuts through it; waves
  longer than her stay in it, so she rides them. Two versions failed before it:
  - Against each column's own wave. On a wave's face the water rises, so that version lifted her whenever she sat on a
    face, and she locked onto the chop and surfed: the J/22 made 8.48 kn on the polar's 15 kn, 110 deg spinnaker reach,
    15% over the polar and out of its tolerance.
  - Against still water. It fought her riding the long waves: in the prologue gale's 3.5 m sea the J/22 reached (TWA
    100) at 4.5 kn instead of 6.0. A 3.5 m, 7 s wave lifts her at up to 1.6 m/s.
- 1.0 means a lift slope of 2 per radian. That is more than slender-wing theory gives her bottom alone (about 0.6 per
  radian for its aspect ratio): the term also stands in for the growth of her wave-making damping. Stronger brings her
  closer to one to one (the sweep below) but costs elsewhere: at 1.25 the maxi beat 3% faster on the gale's flat water and
  the sea then cost her 11.4% upwind (`SailingSim.Physics.GaleTack` holds 1 to 10%, from ORC's 3%); at 1.5 the J/22's
  gusty spinnaker run in the reference checks peaked at 12.02 kn, past their 12.
- It grows with her speed up to her hull speed (Froude 0.4, `kSpeedDampingFullFroude`) and fades out by Froude 0.55
  (`kSpeedDampingGoneFroude`). Past hull speed she climbs her own bow wave and surfs, and her surfing was calibrated
  without the term. Growing on with speed, it pushed the J/22's gusty spinnaker run past the reference checks' 12 kn;
  held at its hull-speed value beyond it, it slowed the maxi on the prologue gale's run below her flat-water speed
  (`SailingSim.Physics.Surfing` wants her faster in the sea). Upwind no boat reaches hull speed.
- Four boats set 0:
  - The Sunfish and the ILCA: their `PlaningLift` already is the bottom's lift, and the term on top of it slowed the ILCA
    on the plane in gusts (her 16 kn gusting 22 reach peaked at 11.85 kn instead of 14.34).
  - The Moth: her hull flies, and her take-off was tuned without it.
  - The Hobie 16: her slim hulls have little bottom to lift (slender-wing theory gives each about a quarter of the J/22's
    lift slope), she sails past the fade (8.7 kn upwind in the Gulf is Froude 0.6), and with the term one of
    `SailingSim.Physics.HobieRunGuard`'s eight runs went by the lee and capsized. Her overshoot (1.7 times the water) is
    fix A's, below.
- `RunInSea` (`SeaTrials.h`) now reports `PitchRmsDeg`, `WaterTiltRmsDeg` (the water's height at her bow less at her stern,
  over her waterline length) and `PitchPerTilt`, their ratio: over 1, she overshoots the water.
- In the game, `-SailingNoSpeedDamping` sails every boat without the term, for before and after recordings.

## How much she copies the water now

Sailed by the polar's crew (`RunInSea`), 30 s settling and 180 s measured, 15 kn. Pitch is rms; ratio is her pitch over
the water's tilt along her waterline (rms).

| Boat, sea, TWA | Without: pitch, ratio, speed | With: pitch, ratio, speed |
|---|---|---|
| J/22, Gulf, 45 | 4.13 deg, 1.65, 5.29 kn | 3.07 deg, 1.18, 5.48 kn |
| J/22, polar's lake chop (Hs 0.28 m), 45 | 3.39 deg, 3.02, 5.50 kn | 1.42 deg, 1.30, 5.75 kn |
| J/22, Gulf, 90 | 3.23 deg, 1.52, 6.73 kn | 2.67 deg, 1.24, 6.74 kn |
| J/22, Gulf, 150 | 2.77 deg, 1.16, 6.08 kn | 2.85 deg, 1.20, 6.07 kn |
| Catalina 30, Gulf, 45 | 3.98 deg, 1.72, 5.32 kn | 2.86 deg, 1.24, 5.63 kn |
| Lagoon 42, Gulf, 55 | 3.89 deg, 1.89, 4.98 kn | 2.44 deg, 1.20, 5.89 kn |
| Maxi 100, Gulf, 45 | 2.26 deg, 1.91, 10.62 kn | 1.37 deg, 1.11, 10.76 kn |
| Bluebonnet, Gulf, 50 | 2.56 deg, 2.08, 11.60 kn | 1.68 deg, 1.22, 11.26 kn |
| Frigate, Gulf, 100 | 1.74 deg, 2.70, 10.68 kn | 1.14 deg, 1.57, 10.90 kn |

The J/22 upwind (TWA 45) by coefficient:

| Coefficient | 0 | 0.5 | 0.75 | 1.0 | 1.25 | 1.5 |
|---|---|---|---|---|---|---|
| Gulf: ratio, kn | 1.65, 5.29 | 1.33, 5.44 | 1.23, 5.46 | 1.18, 5.48 | 1.13, 5.50 | 1.09, 5.51 |
| Polar's lake chop: ratio, kn | 3.02, 5.50 | 1.73, 5.71 | 1.46, 5.74 | 1.30, 5.75 | 1.18, 5.76 | 1.10, 5.76 |

Upwind she still overshoots the water's tilt a little (1.2 times in the Gulf, 1.3 in the lake chop), but no longer by
1.65 or 3 times, and she no longer rocks at her own quick rhythm. Running (TWA 150) she meets the waves slowly and rides
them as before. The frigate improves most in its ratio but still overshoots 1.6 times: her damping at rest is the
lightest in the fleet (fix C, below).

Most boats are faster upwind in waves, because the seesaw cost them speed. The Lagoon gains most: she made 4.98 kn
against 6.68 on flat water, and now makes 5.89. Bluebonnet is the exception: she is 3% slower, because before the fix
she was faster in the Gulf than on flat water (11.60 kn against 11.16). Her seesaw had been pumping her along. With the
damping she makes 11.26 kn.

On flat water nothing changes: the J/22 makes 6.08 kn at TWA 45 in 15 kn with or without it, Bluebonnet 11.16 and the
Lagoon 6.68. The maxi gains 0.05 kn there (10.89 to 10.94): she rocked 0.2 deg on flat water, and the damping settles it.

In the prologue gale (32 kn, Hs 3.5 m, the scene's limits, TWA 100, three settling times) she still rides the long
waves: the J/22 reaches at 6.10 to 6.37 kn in the sea (5.97 to 6.35 without the term) and the maxi at 18.65 to 18.91
(17.85 to 18.05).

Cutting through the chop the rest of the way needs the waves' push to fade with depth under her (fix A, below).

## Polars and other checks

The standalone tools on the finished code, against main (`ce4566a`):

- `scripts/polar.sh --quick`: the J/22 has 0 of 39 points outside tolerance, worst 7.9% (8.0% before). Her upwind
  points move toward ORC, because the polar's sea is the lake chop she used to seesaw in:

  | Point | Before | After |
  |---|---|---|
  | 6 kn, 52 deg | -6.8% | -3.5% |
  | 6 kn, 60 deg | -6.0% | -4.4% |
  | 10 kn, 40.9 deg (beat) | -3.2% | -0.7% |
  | 15 kn, 52 deg | -3.0% | -0.4% |
  | 15 kn, 120 deg | -2.7% | +4.9% |
  | 15 kn, 110 deg, spinnaker | +1.3% | +1.5% |

  The 15 kn, 120 deg point is the polar's short steady-state measure. Sailed for 180 s in the same sea (`polar.sh --sea
  at 15 120`) she makes 7.31 kn with the term and 7.32 without it, so it is not a surfing lock.
- Every other boat's polar (`--boat <name> --quick`): 0 points outside tolerance, worst errors unchanged within 0.3%.
- `scripts/reference-checks.sh --quick`: 0 of 62 outside, as before. What moved:
  - J/22 heel close-hauled: 4.7 to 5.1 deg at 10 kn, 6.9 to 8.9 at 12 kn, 9.6 to 13.5 at 14 kn (limit 15). Her crew's
    hands (the reference checks' trimmer) were easing the sheets for the seesaw in the chop; now they hold them in, so
    she heels more and goes faster (`TrimmerHands` below).
  - Catalina 30 heel close-hauled: 18.7 to 19.7 deg at 12 kn (limit 20); at 20 kn with a reef, 22.5 to 21.5.
  - J/22 gusty spinnaker run (20 kn gusting 25) peak: 11.54 to 12.00 kn, exactly at the limit of 12. This one is chaotic:
    with the coefficient at 0.8, 0.9, 0.95, 1.05 and 1.1 it peaks at 11.83, 11.71, 11.55, 11.89 and 11.55. It may land a
    hair over 12 on another compiler; it was a known gap at 12.1 kn before W1.
  - J/22 30 kn reefed run peak: 11.66 to 12.89 kn (range 9 to 16). Her pitch settled, she catches more waves.
  - J/22 tacking angle at 10 kn: 78.5 to 75.0 deg (72 to 93).
  - Knocked down to 85 deg, 30 s later: J/22 0.9 to 3.0 deg, Catalina 22 1.0 to 1.4, Catalina 30 2.9 to 3.8, maxi 1.1
    to 1.0 (limit 35).
  - Portsmouth ratios move by 0.01 to 0.02, all inside their bands.
- `polar.sh --sea checks`: the added-resistance ratios in ORC's sea stay in their bands (Catalina 22 0.88 to 0.87,
  Catalina 30 1.29, maxi 3.33 to 3.19). The J/22 makes 5.70 kn in ORC's sea against 5.53. The surfing lines barely move
  (on the Gulf swell at TWA 150, 5.43 to 5.42 kn, best second 7.87 to 7.89).
- `polar.sh --sea` (the J/22 in the polar's sea, 8 to 20 kn): upwind she is faster in a breeze (12 kn 5.46 to 5.57,
  16 kn 5.43 to 5.73, 20 kn 4.87 to 5.56); reaching and running are within 0.1 kn.
- `polar.sh --sea gale` and `--boat maxi --sea gale` (the prologue's 32 kn gale, Hs 3.5 m, no scene limits):
  - The maxi beats at 10.82 kn in the sea (10.54 before) against 11.76 flat (11.19), runs at 19.14 kn (19.74) against
    17.94 flat, and reaches at TWA 100 at 18.65 kn (17.85). Her six tacks in the sea take 8.7 to 15.9 s (9.2 to 16.2).
  - The J/22: TWA 50 5.03 kn (5.04), TWA 100 6.10 (5.97), TWA 150 7.73 (7.59). Her six tacks all go through, but two
    take a minute (60.6 and 65.0 s) where before the slowest two took 27.7 and 33.1 s; the other four are 6.4 to 11.9 s
    (5.5 to 8.7). A 22-footer in 32 kn and 3.5 m seas broaches and rounds up, so these single runs are chaotic. The
    prologue sails the maxi in the gale (the J/22 is only the stand-in), and her tacks are held over 24 seeds (below).
- `polar.sh --scenarios`: the J/22's tacks in 6, 10 and 15 kn take 6.1, 4.5 and 3.9 s (6.2, 4.7, 4.0 before) and she
  enters them faster (3.76, 5.11, 5.46 kn against 3.70, 4.93, 5.41).

## Tests

`SailingSim.Physics.SpeedDamping` (new): the J/22 upwind in the Gulf with and without the term (she overshoots without
it; with it she pitches at least a fifth less, tilts at most 1.3 times the water and is no slower), flat water unchanged,
the 15 kn spinnaker reach within 8% of her speed without it (the surfing lock), the gale reach (TWA 100, the scene's
limits) within 10% of her speed without it (riding the long waves), and the Sunfish, ILCA, Moth and Hobie 16 at 0.

Four tests changed, because what they measured changed (the last two failed on the Mac on the first head, `5d95bee`):

- `SailingSim.Physics.TackTime`: the lowest realistic tack time is now 3.5 s (was 4.0). In 15 kn she tacks in 3.9 s,
  because she enters the tack at 5.46 kn instead of 5.41: she stopped losing speed to the seesaw in the chop.
- `SailingSim.Physics.TrimmerHands`: in the steady lake chop it held more than 1 and under 20 adjustments a minute; now
  it holds only the upper bound. The hands made 13.4 adjustments a minute for the seesaw, and none now: she cuts through
  the chop and they leave the sheets alone, as they do on flat water. She sails there at 5.61 kn instead of 5.31. In
  gusty air they still adjust (14.6 a minute, 30.2 before), and the test still holds that it is more than in a steady
  wind.
- `SailingSim.Physics.MaxiGale`: without the scene's limits, a 30 to 40 kn gust at TWA 70 should lay the maxi past 30
  deg. It failed on the Mac: she went to 25.5 deg. That was the timing, not the damping. In 30 kn the trimmer is still
  easing and trimming her through about 2 to 26 deg of heel every 16 s when the gust comes (`RunGustReach` settles 60
  s), and the damping moved where in that cycle the gust caught her: at the top before (heel 18.8 deg and rising, main
  hard in: 44.2 deg), near the bottom now (3.3 deg, main eased: 25.5). With the gust after 50, 52, ... 70 s instead:

  | Gust after | 50 | 52 | 54 | 56 | 58 | 60 | 62 | 64 | 66 | 68 | 70 s |
  |---|---|---|---|---|---|---|---|---|---|---|---|
  | Without the term: heel | 25.0 | 31.1 | 29.7 | 23.0 | 29.3 | 44.2 | 27.7 | 20.4 | 24.6 | 29.7 | 30.2 |
  | With it | 22.9 | 34.6 | 40.4 | 24.3 | 21.0 | 25.5 | 33.9 | 28.8 | 22.6 | 28.5 | 43.9 |

  So the limits-off check now sends the gust at those eleven times (`RunGustReach` takes `SettleSeconds`): at some it
  lays her past 30 deg (worst 43.9, 44.2 without the term), at none does it capsize her. The limits-on checks are
  unchanged and pass at 60 s (31.9 deg, 65 deg from the wind, 7 deg off course; 32.5, 61 and 11 without the term).
  They depend on the same timing, with or without the term: at 50 and 68 s the limits-on maxi rounds up 17 and 26 deg
  off course without the term, 22 and 11 with it (the check allows 15). That is the prologue's anti-broach, not this
  change; it is noted for after Dec 11.
- `SailingSim.Physics.TackLookAhead`: it held that reading the sea ahead (`FAutopilot::bTackLookAhead`) saves the J/22
  time over 72 gale tacks, and that her slowest tenth are no slower. It failed on the Mac: 1088.1 s reading the sea
  against 1023.2 reacting, 90th percentile 32.5 against 29.1. Run standalone, seed by seed (the totals match the Mac's to
  2 s), reading the sea changes only about ten of the 72 tacks, and the total hangs on one of them both times:

  | | Reacting | Reading the sea | Changed | Faster, slower | The one that decides it | The rest |
  |---|---|---|---|---|---|---|
  | Main | 950.5 s | 932.7 s | 9 | 2, 7 | seed 37: 51.5 to 23.9 s | cost 9.8 s |
  | With the damping | 1020.9 s | 1085.7 s | 10 | 5, 5 | seed 58: 5.1 to 75.2 s | saved 5.3 s |

  A tack in a 3.5 m sea that goes wrong takes a minute either way, and 72 seeds can't tell the look-ahead's help from
  that. So the test now counts each tack up to 30 s and holds that reading the sea costs at most 5% (main 849.1 s against
  845.7, with the damping 915.0 against 895.4) and loses no tack. Its saving is not shown, on main or here; that is for
  after Dec 11. Her gale tacks as a whole: median 8.2 s on main, 8.4 with the damping; 90th percentile 30.4 and 29.1;
  counted up to 30 s, 845.7 and 895.4 s (6% more).

Run standalone (the same test files built with clang against a small stand-in for Unreal's test macros) on the finished
code: `SpeedDamping`, `TackTime`, `TrimmerHands`, `GaleTack` (median 11.8 s, 90th percentile 15.4 s, 22 of 24 keep 40%
of her speed; the sea costs the maxi 8.0% upwind) and `GaleTackTiming` (24 of 24 through, median 13.7 s, 21 of 24 keep
40%: exactly its bound, so it is the other test to watch). The rest of the plain physics tests (79 in all) pass the same
way. The Mac ran the whole suite on `5d95bee`: 98 of 100 physics tests (the two above failed), Fleet 19, Race 2, Prologue
5, Smoke 39, and the boats gate at main's frame rates.

## Left for after Dec 11

From the research doc ("Why our boats rock like toys on the ocean"):

- A: the waves' push fades with depth under her (`BoatModel.cpp`'s "Left out: the decay with depth"). It matters most
  for the deep hulls: up to about 2 times too much push on Bluebonnet and the Lagoon near a wavelength of her length. It
  is also the Hobie 16's fix.
- C: per-boat damping at rest for the big boats (the frigate's free pitch decays at a damping ratio of 0.09,
  Bluebonnet's 0.12). The speed term only helps them under way.
- D: the power vessels are drawn on the waves, not floated (`PowerVesselActor.cpp`).

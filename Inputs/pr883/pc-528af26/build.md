# #883 speed-dependent heave and pitch damping at 528af263 on the PC (Dec 3 2026, 21:33-23:51 local)

**Source:** branch `claude/project-thread-4nr560` tip 528af263 (the Apple clang fix, with main a50d93d08 already merged). Merging origin/main a50d93d08 adds nothing, so HEAD is 528af263. Not pushed. The 5d95beeb run before the pause had built clean but ran no tests.

| Step | Result |
|---|---|
| MSVC build | **Succeeded, 0 project warnings, 0 errors**; no C4251/C4458/C4459/link lines (new locals in `FBoatModel::Step`, `SpeedDampingTests.cpp`, the `FCachedFlag` in SailboatPawn.cpp) |
| `SailingSim.Physics` | 100: 93 clean, 7 with warnings, **0 failed** (101 min) |
| `SailingSim.Fleet` | 19: 12 clean, 7 with warnings, **0 failed** |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning, 0 failed |
| `SailingSim.Race` | 2: 2 clean |
| `SailingSim.Prologue` | 5: 5 clean |

All the warnings are environmental: missing sound samples, the HTTP probe timing out, and the git-ignored `.detail` files that aren't on the PC.

## The two checks that sat at their bounds: both pass, both exactly at the bound

- **`GaleTackTiming`:** "Median 13.7 s, 90th percentile 15.9 s, **21 of 24 keep 40%**; outliers: seed 4: 15.9 s, 38%; seed 13: 14.4 s, 33%; seed 19: 20.9 s, 39%". This is the same 21 of 24 as on the Mac.
- **ReferenceChecks, J/22 gusty spinnaker peak:** "Top speed J/22 spinnaker run, 20 kn gusting 25: peak **12.00 kn** [8.00 .. 12.00] ok". Exactly at the limit, the same as on the Mac.

Neither was rerun.

## The other heavy tests (inside Physics and Fleet)

- **`PolarGate`:** passes, worst error **8.0%** (6 kn TWA 110: polar 4.12, model 4.44).
- **`GaleTack`:** median 11.8 s, 90th percentile 15.4 s, 22 of 24 keep 40%. Outliers: sea seed 4 (15.9 s, 38%) and flat seed 8 (16.0 s, 37%). Beating at TWA 50: 10.82 kn in the sea, 11.76 flat.
- **`TackLookAhead`:** 72 seeds, 1023.2 s reacting and 1088.1 s reading the sea; 90th percentiles 29.1 and 32.5 s.
- **ReferenceChecks:** the full list all reads "ok". Notable values:
  - J/22 heel 4.00-13.45 deg (6-14 kn);
  - tacking angle 75.0 deg;
  - roll period 1.71 s [1.70 .. 2.30];
  - capsize recovery 2.99 deg after 30 s;
  - spinnaker 135 deg 9.82 kn;
  - reefed run peak 12.89 kn;
  - ILCA peak 14.34 kn;
  - Moth peak 30.31 kn, flying share 1.00.
- **`Fleet.Polar.*`:** all 10 boats pass.

## The new test: `SailingSim.Physics.SpeedDamping` (passes)

| Case | Without | With |
|---|---|---|
| Gulf upwind pitch | 4.19 deg rms, water tilt 2.58, ratio 1.62, 5.28 kn | **3.10 deg rms**, water tilt 2.65, ratio 1.17, 5.48 kn |
| Flat water at 60 deg | 6.526 kn | 6.526 kn |
| 15 kn 110 deg spinnaker, the polar's sea | 7.48 kn | 7.50 kn |
| Gale reach (TWA 100, Hs 3.5 m) | 5.97 kn | 6.10 kn |

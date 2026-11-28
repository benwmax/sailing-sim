# Moth physics, phase 1: lifting foils, the wand, flight

The Lacewing 11 (`EBoatType::Moth`, the invented foiling moth of `docs/moth-1`) now flies in the standalone physics.
This page is what phase 1 added, how it was checked, and what is still open. It follows the spec in
`docs/moth-1/physics.md` (on the model's branch, PR #832). The boat isn't in the game yet: phase 2 wires her in once
her model is imported.

## What she does now

| | Model | Reference |
| --- | ---: | --- |
| Take-off, wind rising 4 to 14 kn, flat water | 8.5 kn boat speed in 9.1 kn of wind | 6-8 kn boat speed in 7-9 kn of wind |
| Upwind, 12 kn of wind (45 deg) | 15.2 kn (best VMG at 40 deg: 14.1 kn) | 15-20 kn foiling (North Sails) |
| Upwind, 16 kn of wind (45 deg) | 15.9-16.1 kn | 15-20 kn |
| Beam reach, 12 kn of wind | 21.4 kn | about 20 kn |
| Broad reach, 16 kn of wind (120 deg) | 26.0 kn | 25-30 kn downwind |
| 18 kn gusting 24, 130 deg: peak (1 s GPS mean) | 29.5 kn | about 30 kn peaks; class records about 36 |
| Ride height, 5 min in 12 kn and the lake's chop | 0.50 m mean (0.39-0.60), flying the whole time | 0.4-0.6 m |
| Crashes: nosedive, leeward capsize, windward capsize | all three reached, and she sails again after each | spec (a), (b), (c) |

The reference polar (`FleetReferencePolar(EBoatType::Moth)`) holds 14 points at 8, 12 and 16 kn. The 12 and 16 kn
rows are inside 7%. The 8 kn row is the thinnest of the three (see below). Run `scripts/polar.sh --boat lacewing` (the
name's first word) and `scripts/reference-checks.sh` (group `Moth`).

The brief's upwind target was 10-12 kn of boat speed in 12 kn of wind. The published foiling figure is 15-20 kn
(North Sails' guide, `specs_moth.json`), so the reference holds that, and the reference check's low end is 12 kn.

## The model

**Lifting foils.** `FLiftingFoilParams` and `ComputeLiftingFoil` (`Foil.h`) define a wing lying flat in the boat's frame,
with span along Y and lift along body Z. Its lift lives in the body's XZ plane, so heeled to windward the lift leans with
her and pulls her to windward, as on the water.
- **Lift slope:** Helmbold's, the same as the fins'.
- **Drag:** a section drag bucket (`ProfileDragPerCL2`) plus induced drag. Past the stall it keeps the flat plate's drag.
- **Flap:** a 30% chord flap shifts the zero-lift angle by 0.6 per degree. Thin-aerofoil theory gives 0.66; real flaps
  reach 0.55-0.6 at small angles.

The struts are ordinary `FFoilDef`s (Board, Rudder). On a foiler only the wet part of a strut works, and it piercing
the surface costs spray drag (Hoerner's 0.24 q t²).

**The surface.** The lift falls near the surface by Hough and Moran's image-vortex fit, (16h²+1)/(16h²+2) with h in
chords: half at the surface, 97% at two chords. The Southampton moth VPP uses the same fit.

**Ventilation.** Once either tip comes within 2 cm of the surface (heeled, the high tip rises first), the lift falls to
15% of itself in 0.03 s. It comes back only when the whole span is a chord deep again, over 0.25 s. `LiftingVent`
holds that state on the model. This is where crashes start.

**The wand.** `FWandDef` is 0.93 m long, pivoted on the bow. Its angle is acos(h / L), with h the pivot's height over
the water under its tip (`FWaveField::Height`, so it reads the chop). The flap is 3 deg + 0.45 × (wand − 30 deg),
clamped to −5..+15, through a 0.04 s lag.
- At the 30 deg set point the bow flies with the pivot 0.80 m up, the hull's bottom half a metre clear.
- The gearing was sized from the spec's "about 1,000 N per 10 cm at 15 kn".
- `FBoatControls::RideHeight` (−1..1) moves the set point ±10 deg, for the game's ride-height setting.

**The elevator and the twist grip.** The elevator sits on the rudder's foot at its rigged incidence, plus
`FBoatControls::ElevatorTrim` × 3 deg. Plus means more lift aft, bow down.

**The hull in the air.** Nothing new was needed. The hull's columns leave the water as she rises, so the buoyancy,
friction and wave drag fade by themselves. `FBoatTelemetry` gains these fields:
- `bFoiling`: the hull clear
- `RideHeight`: the bottom's height over the water under the main foil
- `FlapDeg`, `ElevatorDeg`, `WandDeg`
- `MainFoilLift` and `ElevatorLift`
- `MainFoilDepth` and `bVentilated`

**Roll damping.** The spread of the wing's lift along its span when she rolls gives a damping of
ρ/2 V a S (b²/12) p. The point model at the centre has none of it.

## The sailor (`FAutoTrim`, `FAutopilot`)

Flying, a moth has no roll stiffness. The CG sits about 1.8 m above the foil that holds her up, so she falls like an
inverted pendulum in under half a second. The polar crew had to learn two things before she would stay up past 12 kn.

1. **Body balance.** The hike is set on the heel and its rate, in metres across the boat, plus a slow trim for the
   breeze. It replaces the keelboat crew's rate-only hike, which swung her 15 deg either way every 2 s. The gains
   are 0.10 m/deg, 0.04 m per deg/s and a 0.05 m/deg/s integral (`kFoilHike*` in `AutoTrim.cpp`). Knocked over, the
   trim resets to the middle.
2. **Steering under the rig.** `FAutopilot::FoilSteerGain` (1.5 tiller per radian of heel error, 0.3 s of roll rate
   lead) makes her bear away when heeled to leeward and head up when heeled to windward, as a cyclist steers under a
   fall. Without it every flying start in 16 kn or a gust rolled her over.

The sailor also flies her level with the twist grip, aiming half a degree bow up (`ElevatorTrim`, at most its whole
travel a second). `FoilingWindwardHeelDeg` (8 deg) is the heel the crew treat as upright once she flies.

The ILCA's airborne-tiller limit is off for a foiler: her rudder strut always pierces the surface.

## Checked

- `scripts/polar.sh` (the J/22) is byte-identical to origin/main, as are the other fleet boats' polars. Every change
  outside the moth is behind `FBoatConfig::HasLiftingFoils()`, and `ComputeFoil` is untouched.
- The polar starts a foiler flying (`FBoatModel::ResetFlying`, at about her own speed: `FoilerStartRatio`), as a VPP
  solves for her steady state. Taking off is its own check.
- `MothTrials.h` (`RunMoth`): wind ramps, slow or flying starts, flat water or the lake's chop, and the three forced
  crashes.
  - **Nosedive:** the ride height wound far up. She climbs until the main foil breaks the surface and ventilates.
  - **Leeward capsize:** the sailor slips in off the wing.
  - **Windward capsize:** the sheet let go while hiked out.
  - After each, the sailor rights her on the board.

## Known gaps

- **8 kn row.** In 8 kn she holds 12.8-13.6 kn upwind in steady flight. Sailors report staying up down to about 6 kn of
  wind once flying, so steady flight there is plausible. The 8 kn row was still raised from 10/12/14/14 to
  12/13.5/15/15 after the first runs: a judgment, said here so it can be argued with.
- **Take-off is late.** It comes about half a knot later than the published band's top (8.5 against 8). The hump is the
  hull's dinghy residuary table, not a moth hull's.
- **Righting is fast.** After a capsize she is sailing again 3 to 6 s after the sailor starts to right her, which is
  quick for a real moth (10-20 s). The righting itself is the dinghies' generic one, with the sheet free.
- **No foiling tacks or gybes.** The autopilot does not try them yet. The spec leaves them for later.
- **No game wiring.** No pawn, crew pose, HUD, hull clip or wake following her height yet. That is phase 2, with the
  automation tests (`SailingSim.Physics.MothTakeoff`, `MothRideHeight`, `MothCrash`) and the boats gate.
- **No game assets.** `EBoatType::Moth` exists, but the game has no mesh, save id or catalogue entry for her yet (phase 2).

## Sources

- International Moth class rules (2017) and moth-sailing.org: sizes, weights, take-off.
- North Sails, International Moth speed guide (Rob Greenhalgh): upwind 15-20 kn foiling, downwind 25-30 kn.
- Findlay and Turnock (2010), the Southampton moth VPP: the free-surface fit, the shape of the polar.
- Day et al. (2019), the Strathclyde T-foil tank tests: foil sizes.
- Hough and Moran (1969): lift near a free surface.
- Abbott and von Doenhoff, *Theory of Wing Sections*: plain flap effectiveness.
- Hoerner, *Fluid-Dynamic Drag*, ch. 10: spray drag of surface-piercing struts.

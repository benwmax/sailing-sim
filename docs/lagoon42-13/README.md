# Lagoon 42 rebuild, slice 12: she sails on the new model

Slice 12 gives the game's Lagoon 42 the rebuilt boat's own hulls, keels, rudders, saildrives and sail plan, so the
boat the player sails is the boat the player will see. The model itself is slices 0 to 8 (`docs/lagoon42-1` to
`docs/lagoon42-8`, PR #831). Slice 13 imports it into the game.

## Words used here

- **Polar:** a table of how fast a boat sails at each wind speed and angle. The game holds each boat to a reference
  polar within a tolerance. The Lagoon's is 20%, because her reference is a third-party cruising polar.
- **Canoe body:** a hull without its keel and rudder.
- **Centre of buoyancy (CB):** the centre of the water the hulls push aside. The boat's weight has to sit over it, or
  she floats bow-down or stern-down.
- **Saildrive:** an engine leg that goes straight down through the hull to a propeller.

## What changed

| | Before | Now |
|---|---|---|
| Hulls | a formula fitted to her sizes | the model's sections, 61 a hull (`hull_lagoon42.section`), canoe depth 0.856 m (was 1.269) |
| Waterplane | 24.3 m² | 30.3 m²: she is stiffer (10 deg righting moment 344 kN m against 277) and quicker to pitch |
| Floats | her weight 0.17 m aft of her centre of buoyancy | level on her drawn waterline (the hull and rig's weight placed over the model's CB) |
| Wetted area | coefficient 3.0 | each hull's own girth, 23.9 m² (coefficient 2.49) |
| Keels | 2.2 m² at x +0.3, foot at the 1.26 m draft | the model's: 2.0 m² each, centre of pressure (quarter chord) at x +0.93, foot 1.377 m down (Lagoon's light 1.26 m plus her load's 11.7 cm sink) |
| Rudders | 0.5 m² at x -5.4 | 0.475 m² each, on stocks at x -5.35, centre of pressure 5 cm aft of them, tip 1.12 m down |
| Engines | x -3.3, 1.0 m down | the propellers' axes, x -3.5, 1.087 m down |
| Propellers under sail | no drag | the fixed three-blade propellers and saildrive legs drag (new: `FEngineDef::SailingDragCdA`) |
| Mast | x -0.40, masthead 20.6 m | x -0.42, truck 20.483 m (Lagoon's 20.6 m air draft from the light waterline) |
| Main | foot 3.2 m, head 1.8 m wide, luff x -0.45, foot 5.8 m | tack 4.70 m on the boom (gooseneck 4.55), head 1.592 m, luff x -0.614 on the track, foot 5.626 m; 59 m² |
| Jib | foot level at 3.15 m, 4.2 m chord, tack x 4.65 | the rebuild's: tack on the furler at (5.92, 1.85), head (-0.11, 17.75), clew x 0.82, 35 m². The physics' strips are level, so its foot sits at 3.45 m, 10 cm over the car on the roof's track, with its luff on the stay there (x 5.32). |
| Code 0 | foot 2.4 m, tack x 6.4, head 19.5 m | tack on the drum at (6.73, 1.71), head (-0.23, 19.3), foot 7.15 m; 78 m² |
| Boom stop | comment said the lowers at 81° | the caps at 67° (`rig_lagoon42.boom_stop`); the 65° her mainsheet allows still comes first |

## How it's made

`Tools/shipkit/lagoon42/physics_inl_lagoon42.py` reads the rebuild's own scripts (`hull_lagoon42`,
`appendages_lagoon42`, `rig_lagoon42`, `sails_lagoon42`, and `export_physics_lagoon42`'s stations) and writes
`Source/SailingPhysics/Private/Lagoon42HullData.inl`. `Fleet.cpp`'s `Lagoon42()` builds her from it, as the Catalina
22's slice 10 did. Edit the slice's JSON or the script, never the `.inl`. `physics_inl_lagoon42.py --check` says
whether the `.inl` is up to date.

The physics already floats a hull drawn by stations (the maxi, the C22). A catamaran's two hulls share one set of
sections, each about its own centreline, set 2.9 m either side.

The fleet model (`SM_Lagoon42_*`, `build_fleet.py` from BoatExport) is built from the physics hull. `build_fleet.py`
now builds every hull on the exported sections when there are some, not only the first. Before this it built only the
Catalina 22's single hull that way. Built in Blender: canoe 14.762 m³, CB (-0.194, -0.304), LOA 12.79, beam 7.68, as
the physics. Its forestay now comes down to the rebuild's tack (x 6.05, 1.56 m up) on a short centre beam from the
crossbeam, and its self-tacking track is at the rebuild's x 0.62, so the stay runs down the jib's luff and the sheet
leads to the car. The re-imported meshes are in `Content/Boats/Lagoon42`.

## The propellers' drag

Light air was the problem. On the new hulls, with their smaller wetted area, she sailed 22 to 25% over her reference
at 6 kn (60° and 90°), outside the 20% band. On main she was already 15 to 19% over. Nothing in the physics slowed
her for what the model draws under each hull: a saildrive leg with a fixed three-blade bronze propeller (0.43 m
across).

`FEngineDef::SailingDragCdA` is that drag. It acts at the propeller, along the flow, while the engine is off, and fades
out as the engine takes up the load. The Lagoon's is 0.045 m² a drive:

- a freewheeling propeller at Cd 0.5 on its 0.073 m² of projected blade, about half what a locked one drags (Larsson &
  Eliasson, *Principles of Yacht Design*, ch. 7);
- plus the leg and pod.

A locked propeller (0.08 m²) made her 13 to 17% slower than the reference everywhere, and 23% slower at 10 kn and
120°. No other boat has the drag: a raised outboard and a folding propeller drag nothing.

## Measured (standalone, `scripts/polar.sh --boat "Lagoon 42"`)

All 12 points are inside 20%. The worst is 17.0%; on main the worst was 19.3%.

| TWS | TWA | reference | main | now |
|---|---|---|---|---|
| 6 | 60 | 2.75 | 3.28 (+19.3%) | 3.08 (+12.1%) |
| 6 | 90 | 3.41 | 3.94 (+15.5%) | 3.74 (+9.6%) |
| 6 | 120 | 3.63 | 3.43 (-5.6%) | 3.27 (-10.0%) |
| 6 | 150 | 2.64 | 2.83 (+7.2%) | 2.73 (+3.5%) |
| 10 | 60 | 4.51 | 5.15 (+14.1%) | 4.83 (+7.1%) |
| 10 | 90 | 5.61 | 6.27 (+11.8%) | 5.95 (+6.1%) |
| 10 | 120 | 6.27 | 5.43 (-13.4%) | 5.21 (-17.0%) |
| 10 | 150 | 4.73 | 4.54 (-4.0%) | 4.39 (-7.1%) |
| 16 | 60 | 7.15 | 7.48 (+4.6%) | 7.06 (-1.3%) |
| 16 | 90 | 7.81 | 8.74 (+11.8%) | 8.53 (+9.3%) |
| 16 | 120 | 8.36 | 7.96 (-4.8%) | 7.65 (-8.5%) |
| 16 | 150 | 7.37 | 6.90 (-6.4%) | 6.74 (-8.5%) |

- **At 120° she is slow, as she was on main.** Her self-tacking jib's track stops it at 45°, and the reference has no
  Code 0 there. The propellers widen the gap from 13% to 17% at 10 kn.
- **Upwind she makes 6.5 to 8.3° of leeway and carries 6.5 to 7° of rudder** (5.4 to 5.9° on main). The model's keels
  are a little smaller than the old ones, and their quarter chord is further forward.
- **Her tacks are slower:** 21.9 s at 6 kn (18.7 on main), 14.2 s at 10 kn (12.0), 10.6 s at 16 kn (8.7). She comes
  out of them slower because she was going slower going in. `--scenarios` now runs the Lagoon's own tacks; the J/22's
  ran before, whatever boat was named. At 25 kn the tack doesn't finish, on main as here.
- **Reference checks** (`scripts/reference-checks.sh --quick`): one line moves. Inverted, 60 s later, she reads 179.27°
  against 179.88°, inside its 150 to 180° band.

## Tests

`Source/SailingSimTests/Private/L42PhysicsTests.cpp`:

- `SailingSim.Physics.L42Hull`: sizes, mass, volume, centre of buoyancy, level trim and the rig.
- `SailingSim.Physics.L42Appendages`: keels, rudders and propellers where the model has them. Her keels touch in
  1.25 m of water and clear 1.6 m.
- `SailingSim.Physics.L42PropellerDrag`: the drag costs her speed on a beam reach, and no other boat has any.

`SailingSim.Fleet.PolarLagoon42` holds the polar as before.

## The helm

The rebuild's helm is raised and on the port side, with the seated helmsman's eye at (-2.36, -2.40, 3.20). The game's
crew helm and cockpit camera still sit at the fleet model's starboard station, because the fleet model the player
sees until slice 13 still has its helm there, with its saloon running aft to x -2.4. Moved now, the helmsman would sit
inside that saloon's aft wall. Slice 13 imports the rebuild and moves the crew helm and the camera with it.
`Lagoon42HullData.inl` already carries the helm's deck, seat, wheel and eye (`kL42Helm*`, `kL42Wheel*`) for that.

## Reproduce

```
python3 -I Tools/shipkit/lagoon42/physics_inl_lagoon42.py
scripts/polar.sh --boat "Lagoon 42"
scripts/polar.sh --boat "Lagoon 42" --scenarios
scripts/reference-checks.sh --quick
Artifacts/boat-export lagoon42 Artifacts/models/lagoon42.json
blender -b --factory-startup -noaudio -P Tools/blender/build_fleet.py -- Artifacts/models/lagoon42.json Lagoon42 Artifacts/models
UnrealEditor-Cmd SailingSim.uproject -run=pythonscript -script="scripts/import_boats.py fleet only=Lagoon42"
scripts/test.sh SailingSim
scripts/gate.sh --scope boats
```

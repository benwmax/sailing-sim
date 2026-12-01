# Hobie 16 rebuild, slice 9: she sails on the rebuilt boat

Slice 9 of the Hobie 16 rebuild (plan: <https://claude.ai/artifact/QKsLR7Kyeh9uk9AWraasNC>) puts the rebuilt boat into
the physics: the game now floats and sails her on the hulls, rudders and sails drawn in slices 1 to 7, not on the old
formula shape. It follows the Catalina 22's slice 10 ([docs/c22-11](../c22-11/README.md)). The page is
`docs/hobie16-10` because each slice's page is numbered one past the slice.

Nothing is imported into Unreal yet (slice 10: the PC's import). The AI boats' fleet model is rebuilt from the same
hulls on the Mac (`scripts/make-boat-models.sh`).

## Words used here

- **Sections (stations):** slices across a hull at 31 places along her length. The physics reads her shape from them.
- **Canoe body:** the hull without its rudders, the part that floats her.
- **Wetted area:** how much of the hull is under water. The water's friction on it is most of her drag.
- **Polar:** her speed at each wind angle and strength. Hers is the 1978 *Hobie Hotline* curve for 10 kn; the 6 kn row
  is scaled from it.
- **Portsmouth (D-PN):** US Sailing's handicap numbers, from real race results: how long she takes round a course
  against other classes. The game checks her lap time against the ILCA's in three wind bands.

## What she gets from the rebuild

The exporter (`Tools/shipkit/hobie16/export_physics_hobie16.py`) writes `Source/SailingPhysics/Private/Hobie16HullData.inl`
from the model's own geometry. `--check` says whether the file is current.

| | Old physics | Rebuilt |
| --- | --- | --- |
| Hulls | formula shape, deck 0.45 m over the water | the drawn sections, both hulls; deck 0.17 m over the water amidships with two crew, as the broadside photo shows |
| Keel under the waterline | 0.30 m | 0.33 m (empty 0.253 m, the card's 10 in) |
| Wetted area, one hull | 1.98 m² | 2.84 m², from the faces' girth |
| Rudders | fixed, 0.10 m², 0.61 m draft | kick-up, 0.137 m², 0.75 m down, turned 85° up about their pins as drawn |
| Rig | mast and luff upright | mast raked 11.6° aft by its wires; every sail corner where it is drawn |

The drawn hulls are asymmetric (flatter inboard). The physics floats each hull on its two faces averaged, about a
centre 1.7 cm outboard of the drawing's, so the volume and centre of buoyancy are the drawing's: 0.295 m³, centre of
buoyancy x -0.369 m, z -0.090 m. Over both hulls the physics is 2.36 m wide; the card says 2.41 m and the drawn model
is 2.44 m. `SailingSim.Visual.FleetMesh` allows the Hobie 6 cm there and says why.

## What changed to sail her

The new hulls are lower and their bows finer, and the friction is 43% more. Four changes, each from how the boat is
really sailed or from a real number:

1. **The crew move aft on a fast reach** (`CrewAftRange` 0.7 m). On a 14 kn beam reach the sails pressed her bows in
   7° and she pitchpoled on the 14 kn gusty run. H16 crews slide back toward the rear crossbar as she speeds up; now
   she sails 3.5° by the bow there.
2. **The righting stance** (`RightingLever` 1.8). The crew stand on the down hull by its keel and lean back on the
   righting line. The old number put their weight only 7 cm past the keel. It righted the old, taller hull, but the
   drawn hull lies deeper on her side and stayed down.
3. **Wave drag refitted to her beam** (`AddedResistanceCoef` 27, was 18). Wave drag goes as beam squared over
   waterline length, which the drawn hulls make two thirds of the old. 27 keeps what the Portsmouth bands were fitted
   to. At 18 she was too quick in 15 kn.
4. **Rolled to windward on a run, the crew slide in** (`FAutoTrim`, every multihull). Downwind a cat's crew sit on the
   windward hull. In a 1.2 m sea that weight rolled her over to windward. Now, once she heels 2° to windward, they move
   in across the trampoline toward its middle. They still keep off the leeward hull, where the mainsheet runs.

## Checks (standalone, the same code the Unreal tests run)

| Check | Old | Rebuilt |
| --- | --- | --- |
| Portsmouth lap / ILCA, 4-7 kn (band 0.78-0.92) | 0.86 | 0.88 |
| Portsmouth lap / ILCA, 8-11 kn (0.75-0.88) | 0.86 | 0.84 |
| Portsmouth lap / ILCA, 12+ kn (0.74-0.87) | 0.85 | 0.79 |
| Flies a hull in 15 kn upwind | yes | yes, 55% of the time |
| Righted from her side (H16-C-001: 10-30 s) | 9.8 s | 11.0 s |
| Tacking angle, 10 kn (87-103°) | 92.8° | 92.9° |
| Gusty 14 kn run, 8 runs with the guard (`Physics.HobieRunGuard`) | upright | upright |
| AI run, 14 kn gusting (`Traffic.HobieUprightOnAGustyRun`) | there | there in 803 s, upright |
| Running in a 1.2 m sea, 16 kn (`Physics.WaveSteering`) | upright | upright, 10.6 kn |
| `scripts/reference-checks.sh` | 2 out | 2 out (Sunfish and Catalina 30, not the Hobie: both on main too) |

**The polar.** On her real wetted area she reaches 12-31% under the 1978 curve. That curve puts her at 1.2 times the
wind speed on a 10 kn beam reach, and its own article calls it optimistic and says it doesn't scale to other winds.
Upwind she is 3-10% under it. The Portsmouth checks above come from real race results, and they now set her upwind
and downwind speed. So the polar points off the wind (90° and wider) keep a 35% band and the beat keeps 20%. Worst
point: 10 kn at 120°, 31% under.

| TWS | TWA | Hotline | Old | Rebuilt |
| --- | --- | --- | --- | --- |
| 10 | 45 | 7.0 | 7.26 | 6.52 |
| 10 | 60 | 9.1 | 8.85 | 8.21 |
| 10 | 90 | 12.0 | 10.20 | 9.71 |
| 10 | 120 | 10.3 | 8.74 | 7.10 |
| 10 | 150 | 6.4 | 5.79 | 5.64 |
| 6 | 90 | 7.4 | 6.06 | 5.66 |

## New tests

`Source/SailingSimTests/Private/Hobie16PhysicsTests.cpp`:

- `SailingSim.Physics.Hobie16Hull`: both hulls on their sections, the card's length and beam, volume and centre of
  buoyancy, she floats level, the raked sail plan.
- `SailingSim.Physics.Hobie16KickUpRudder`: in half a metre of water the blades kick up, she sails on, and they drop
  back down in deep water.
- `SailingSim.Physics.Hobie16CrewAft`: on a 14 kn beam reach the crew go aft and keep her within 5° of level.

## The fleet model

BoatExport now marks each hull drawn by the same sections (`"stations": true`). `build_fleet.py` builds both of the
Hobie's hulls on them. Built in the cloud: LOA 5.040 m, beam 2.359 m, canoe volume 0.298 m³ (physics 0.295), centre
of buoyancy within 4 mm. The Mac's `make-boat-models.sh` rebuilds and imports `SM_Hobie16_*`.

**Still to do (slice 10):** the fleet model's mast stands upright while her sails are raked, so on AI boats the upper
main would sit aft of the mast. Slice 10 rakes it with the import.

## Still on the Mac

Build, `scripts/test.sh` (the Hobie's tests and the fleet's), `scripts/gate.sh --scope boats`, and
`make-boat-models.sh` for the fleet meshes (Git LFS, so from the Mac).

# Leopard 45 · Cruising Cat 45

Select Cruising Cat 45 in the full game. The command line accepts `-SailingBoat=Leopard45`. The old Lagoon42 enum, save key, asset names and command-line alias are compatibility identifiers. The regular boat chooser uses the new display name. The separate release slice still has its own roster.

Press End to go to the helm, then V to enter On Deck. Walk with WASD. At a stair, E takes the indicated flight and W continues across it. Use E to go up from the narrow hull passage. F returns to the helm. Cabins share the hull mesh and the map follows the rigid body. The five links connect both side decks, the forward cockpit and both hulls to the main level. Doors are modeled open. Furniture is fixed.

## Evidence and limits

* [Leopard range brochure, 45 specifications and options](https://www.leopardcatamarans.com/wp-content/uploads/2024/04/Leopard-Range-Brochure-Web-EN.pdf#page=18) gives LOA 13.72 m, beam 7.36 m, draft 1.50 m, displacement 16,400 kg, twin 45 hp drives and 124.9 square metres under sail. The square top option is 78.1 square metres. We assign the remaining 46.8 to the genoa. Reference load includes crew. Actual cruising load varies.
* [Owner specifications](https://imgs.yachthub.com/3/2/4/6/4/1/1._Expedition_Barefoot_for_Sale_feb2025.pdf#page=5) give a 13.07 m waterline and 21.34 m mast height. These are dimension references only.
* [Cruising World trial](https://www.cruisingworld.com/leopard-45/) reports 6.1 knots closehauled and 7.7 reaching in 10 knots of breeze. Use 55 and 90 degrees true as proxies. Neither exact angles nor load were logged in that account. The other 13 table entries are estimates. The two reported points are calibration inputs, so the sweep measures fit, not independent sea-trial validation.
* Sailing Sisu, [walkthrough](https://commons.wikimedia.org/wiki/File:-32t_Leopard_45_Catamaran_Walk_Through_of_the_Sisu_Specs_-_Sailing_Sisu_in_Cape_Town_South_Africa.webm) and [shakedown](https://commons.wikimedia.org/wiki/File:-33m_Leopard_45_Shake_Down_Cruise_-_Sailing_Sisu_in_Cape_Town_South_Africa.webm), [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). Reference links only. No third-party footage, scans, texture crops, CAD or plans are distributed.

The hull is an approximation based on the project's round-bilge sections. The actual offsets, inertia tensor, appendage sections, propulsion curve, Code 0, furniture dimensions and drag coefficients are unknown. The generator fits waterline length separately from the aft platform, sets the beam and keel depth, solves immersion for the reference volume in fresh water, then integrates wetted girth. The game computes buoyancy from 61 sections per hull. The standing rig and spar pivots share the mesh transforms. The model uses a raised starboard helm, covered forward cockpit and four sleeping areas. It is not a construction plan or a training reference for operating a real vessel.

## Rebuilding and checking

1. Run `python3 Tools/shipkit/leopard45/geometry.py` from the project root to regenerate the C++ station table after changing dimensions. Recompile the editor. Use `--check` to verify the table without writing it. Blender checks this before export and rejects meshes over their per-part material budget. The previous hull table is retained as the source template.
2. The Mac and Windows boat build scripts stage the shared cruising cat parts using the existing shipkit generator, then invoke `build_leopard45.py` on the staged scene. The second stage builds the new superstructure, rig, furniture, deck hardware and sockets. It bakes the walk map from the assembled scene with the Bluebonnet clearance tests. Only the second stage is imported. For a single boat use the following commands from the project root, with the Unreal Python importer in fleet mode filtered to the stored tag.

       mkdir -p Artifacts/leopard45
       blender -b --factory-startup --python-exit-code 1 -P Tools/shipkit/lagoon42/build_lagoon42.py -- "$PWD/Artifacts/leopard45"
       blender -b --factory-startup Artifacts/leopard45/lagoon42.blend --python-exit-code 1 -P Tools/shipkit/leopard45/build_leopard45.py -- "$PWD/Artifacts/models" "$PWD/Content/TerrainData/Ships/Leopard45.walk"
       source scripts/env.sh
       "$EDITOR_CMD" "$PROJECT" -run=pythonscript -script="$REPO_ROOT/scripts/import_boats.py fleet only=Lagoon42" -unattended -nosplash -nosound -NoP4

3. Run `scripts/polar.sh --boat Leopard` and the Unreal automation groups `SailingSim.ShipWalk.Leopard45`, `SailingSim.Physics.L42`, `SailingSim.Fleet.Polar.Lagoon42`, `SailingSim.Fleet.Engines`, `SailingSim.Visual.FleetMesh` and `SailingSim.UI.SessionFlow`. The walk test starts a real walker in the cockpit for each route and checks the return trip, including passage through the forward and aft cabin doors in both hulls.

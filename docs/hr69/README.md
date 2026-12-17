# Ocean Cruiser 69 (internal id HR69): model notes

Internal notes. In the game she is the **Ocean Cruiser 69** (short **Cruiser 69**; Bean, Dec 17 2026): no builder's name in
player-facing text or on the model. The sources below are what she was modelled from and stay here, with their attribution.

![The Ocean Cruiser 69 under sail in the game](side.jpg)

[Compare the two models](compare.html) with a draggable divider across eight matched game views. The [assembly notes](#assembly-notes) link to the individual images.

Choose **Ocean Cruiser 69** in Free Sail. Use the cockpit view binding (default `\`) to cycle from chase to helm, to the companionway landing and back to chase. At the landing, use the mouse to look around and WASD to walk. These are the mainsheet and steering bindings, so reassigning those keys also changes the walking controls. Sailing continues. The wheel returns to centre and the sheets keep their trim unless an assist adjusts them.

![Plan of the walkable interior with the landing marked between the stairs and saloon](plan.png)

The port passage leads aft past the engine room to the owner's cabin. The galley is to starboard of the stairs. Go forward between the easy chairs and the dining bench to reach the bunk room, double guest cabin and forward berth. The interior is one level. Doors are open and the fittings are static. The view switch takes you between the cockpit and the landing. The stairs, lockers and external decks are outside the walk area.

| [Cockpit and aft deck](stern.jpg) | [Saloon from the landing](interior.jpg) |
| --- | --- |
| ![Twin wheels behind the hardtop](stern.jpg) | ![Saloon facing forward](interior.jpg) |

| [Owner's cabin](aft.jpg) | [Galley](galley.jpg) |
| --- | --- |
| ![Double berth, lockers and settee](aft.jpg) | ![Starboard galley with stove, refrigerator and twin sinks](galley.jpg) |

## Assembly notes

I used the same process as the Sunfish and J/22 passes. For each assembly I compared game close-ups with the builder’s photos and plan, revised the geometry in Blender and inspected the result in Unreal. The comparison uses the same camera settings for each pair, with Ultra quality and the HUD hidden. Small changes in waves, crew poses and reflections occur between runs.

| Assembly | First pass | Revised | Details to check |
| --- | --- | --- | --- |
| Coachroof and hardtop | [Before](before/roof.jpg) | [After](roof.jpg) | Raked window openings and inset vents, rounded roof edges, wipers, framing, grab rails and twin glazed roof apertures |
| Primary winch | [Before](before/winch.jpg) | [After](winch.jpg) | Scaled Winch70 in a moulded plinth, caulked teak cap, switches, four turns on the drum and a hanging coil |
| Stem | [Before](before/bow.jpg) | [After](bow.jpg) | Folded anchor flukes, shank, rollers, chain, windlass, bobstay and pulpit |
| Rig | [Before](before/mast.jpg) | [After](mast.jpg) | Mast winches, halyard coils, turning blocks, furling gear and rigid vang pivoting with the boom |
| Transom | [Before](before/transom.jpg) | [After](transom.jpg) | Rounded quarters, stern gate, stowed platform with hinge line, lettering and hydraulic backstay tensioners |
| Saloon | [Before](before/interior.jpg) | [After](interior.jpg) | Cased doorway, oak grain, upholstered seams, cushions, draped throw, recessed lights and lift-out bar lid |
| Galley | [Before](before/galley.jpg) | [After](galley.jpg) | Recessed sinks, shared mixer, worktop fiddles, oven controls, induction rings, spice rail and fridge drawers |
| Owner’s cabin | [Before](before/aft.jpg) | [After](aft.jpg) | Headboard pads, reading lamps, layered pillows, blanket and under-berth lighting |

The [full rig](rig.jpg) has three spreader pairs and twin backstays. Both [helm displays](helm.jpg) show heading in degrees and speed over ground in knots. Both wheels turn with the simulated rudders. Three turns from lock to lock is an estimate. Hands stay near the rim as the wheels turn. The wipers, compass cards, winch wraps and the [navigation desk](nav.jpg) chart are decorative. The chart depicts an invented coast. The [view back to the stairs](dining.jpg) shows the handrails and step lights.

The stanchions, cleats, primary winches, clutches, jib tracks, turnbuckles, padeyes, deck plates, scuppers and traveller use the shared hardware kit. The pedestals, wheel, hardtop, winch bases and accommodation are specific to this boat. A single wheel mesh is instanced twice. The cabin and glazing are loaded for the player.

### Geometry checks

I compared the exports from the two passes. All 32 rig sockets have the same coordinates and parent meshes. Hull length (20.960 m), beam (5.890 m), submerged canoe volume (45.748 m³) and centre of buoyancy (−1.118, 0.000, −0.408 m) are unchanged at full export precision. The visual changes leave the sailing model and the shared floor plan intact.

| Blender mesh | Triangles | Material slots |
| --- | ---: | ---: |
| Hull and deck | 301,793 | 3 |
| Interior | 242,106 | 3 |
| Mast | 13,682 | 3 |
| Wheel, per instance | 11,124 | 1 |
| Boom and vang | 1,404 | 1 |
| Glazing | 814 | 1 |
| Rudder, per instance | 432 | 2 |

## References and choices

* [Hallberg-Rassy's specification and galleries](https://www.hallberg-rassy.com/yachts/hallberg-rassy-69) give a 20.96 m hull, 22.22 m with sprit, 19.70 m waterline, 5.89 m beam, 2.70 m draught, 18.1 t keel, 31.3 m air draught and single 300 hp shaft drive.
* The [builder's photo brochure](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/downloads/Hallberg-Rassy69colour.pdf) shows the swept hardtop, dark blue stripe and glazing on pages 1–13. Pages 14–29 show the oak interior, upholstery, galley, bunks and engine room. The profile and four-cabin plan on page 33 locate bulkheads, sole, propeller, foils and rig.
* The [general arrangements](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/content/Hallberg-Rassy69-GA_2026-12-01-all-layouts.pdf) and [overhead deck plan](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/downloads/HR69syntheticimage-018.jpg) locate the twin wheels, winches, mast and hatches. The project includes original geometry. Reference photos and drawings are not bundled.
* The [Frers D1396 speed predictions](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/downloads/HR69-Boatspeeds.jpg) use 48 t sailing displacement, a 136 m² main, 122 m² jib and 409 m² A2. This is the simulated configuration. The builder also lists a lighter empty boat of 46.5 t and a standard 216 m² sail plan. The catalogue weight excludes the three simulated crew.

The sections are a reconstruction. The drawings give the profile and arrangement but no complete lines plan. The hull uses a loft of 97 half-sections with a broad stern and progressively finer entry. BoatExport transfers the sections from the hydrostatic model to Blender at the solved flotation depth. Rig and foil geometry, inertia, centres of mass, engine thrust, reef fractions, hydrodynamic coefficients and trim limits are estimates for gameplay. The twin wheels share one steering input. The cockpit and accommodation simplify the mouldings, systems, machinery and joinery.

The speed check compares 45°, 60°, 90°, 120° and 150° at 6, 10, 12 and 16 kn, with the A2 from 120°. The test starts at 60% of true wind speed, allows 150 seconds for the boat to settle and averages the next 15 seconds. The designer specifies masthead wind. The game uses its normal wind profile and calibration sea at the same nominal speeds. These comparisons are approximate.

The Mac editor check returned a mean absolute speed difference of 3.5% across 20 points. The largest was +8.8% in 6 kn of wind at 45° (5.94 kn simulated against 5.46 kn predicted). The table shows signed differences in speed. Positive values mean the simulation ran faster.

| Wind | 45° | 60° | 90° | 120° | 150° |
| --- | ---: | ---: | ---: | ---: | ---: |
| 6 kn | +8.8% | +2.7% | -3.0% | -2.8% | +7.5% |
| 10 kn | +4.4% | -2.8% | -3.1% | -1.6% | +7.6% |
| 12 kn | +0.6% | -2.8% | -3.1% | -2.2% | +4.0% |
| 16 kn | -3.4% | -3.4% | -2.1% | -1.7% | +3.2% |

## Regeneration

On Mac, build the editor with `bash scripts/build.sh`, then use `bash scripts/make-boat-models.sh --hr69` for just this boat. Add `--no-import` to stop after the FBX export. Set `HR69_PREVIEW=1` to also save the assembled Blender source scene under `Artifacts/models/HR69.blend`. The game adds the sailcloth, live lines, colours, lights and crew at runtime. On Windows the fleet generator accepts `-Parts fleet -Fleet HR69`. The cabin combines the shared metal and deck finishes with a dedicated material. `Tools/blender/hr69_cabin.json` sets the colour and roughness of its eight finishes. Keep their order in sync with `Tools/blender/hr69_cabin.hlsl`. The importer builds the material, including the oak grain, fabric weave, chart and accent lighting. The panes use the hero J/22 glass parent.

The shared floor plan is in `Source/SailingSim/Public/HR69Layout.inl`. Each rectangle is in metres in the boat frame, positive X forward and positive Y starboard. Update that file to move partitions and furniture. The Blender generator and walking code both read it. The free-space test floods the plan in 5 cm steps and checks each room. The model tests compare the imported hull with the same hydrostatics used at runtime.

Use `-SailingBoat=HR69` for the yacht, `-SailingCockpit` for the helm or `-SailingCabin` for the saloon. The automated checks include `SailingSim.Fleet.Polar.HR69`, `SailingSim.Fleet.HR69Walk`, `SailingSim.Visual.FleetMesh`, `SailingSim.Visual.HullClip` and `SailingSim.Visual.BoatBudget`.

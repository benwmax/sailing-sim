# Shore plants in the wind, blown leaves and the wet world

Storm plan item 4 (cloud work list Dec 5, Mac slot Dec 9), for the Dec 18 release. Plan doc: "Storm visuals: deep dive
and improvement plan".

## What it does, in plain words

- **Reeds and grass bend in gust waves.** A gust is a patch of faster air a few tens of metres across that the wind
  carries downwind. Over a reed bed or a grassy bank you now see it as a wave of bending running downwind, and the bent
  blades show their paler backs, so the waves read as light rippling across the grass even far off. In a breeze the
  cattails sway a little; in a gale they lie over about 50 degrees. Each blade turns about its foot, so it keeps its
  length and the tip drops as it leans.
- **Trees thrash.** Below a fresh breeze the trees sway exactly as before. Above that the gust waves rock each tree as
  they pass, and from about 21 knots the crowns whip about (more at the limb tips, across the wind too) and the leaves
  flutter harder. A gale on the shore now looks violent. From about 14 knots each gust wave turns the leaves over: the crowns it
  crosses go about a third paler for a moment, each crown as a whole (`TREE_FLIP`, worked out per vertex and carried to
  the leaf cards and the far opaque crowns, `FLIP_TONE`), so a gust is seen running along a tree line even where the
  motion is under a pixel. The crowns already sit bent downwind in a gale (`TREE_SWAY`'s lean, up to 1.1 m) and thrash
  about that bent pose.
- **Blown leaves.** From about 25 knots (all of them by about 40 knots) leaves are torn off the trees and bank upwind of
  you and fly downwind at nearly the wind's speed, tumbling, lifted a little by the gusts. Over the water they land, float
  and drift slowly, then sink. Only near a shore with land upwind: out in open water there are none.
- **The land goes dark and glossy in rain, then dries.** Three numbers, kept by the weather code where the camera is:
  - the film of water (gloss on flat ground, decks, roads and roofs) comes in within seconds of rain and runs off within a
    minute or two after it stops;
  - the soaked dark colour comes in over about a minute of rain and dries over several minutes (faster in sun and wind,
    slower at night in still air);
  - puddles gather in the low spots of bare flat ground (never on the lawn or under trees' leaf litter) after a few
    minutes of steady rain, mirror-smooth, and are the last to dry. A drizzle wets the ground but never makes puddles.
  Real ground can take hours to dry; a session is short, so drying is sped up so you see a shower come and go (the same
  choice as the shore wash's 12 s drying band). Slopes shed water and stay damp and dull (the rule from feedback #29's
  cream glow), only near-flat ground goes glossy.
  Wet: the land (`M_Ground`, and `M_Terrain` on Low and Marseille), docks, decks, roads, roofs and walls
  (`M_WorldSurface`: rough wood, concrete and asphalt darken; gloss paint, glass and metal don't), tree bark (nearly
  black) and leaves (a sheen), the reeds and grass.

## Where it lives

| Part | File |
|---|---|
| Shader text shared by every material (gust waves, bend, sheen, tree thrash, wet ground, wet surfaces, bark) | `Tools/envloop/wet-world/wet_world.py` |
| Offline checks (runs the shader text itself on numpy, and the wetness timeline from the header's numbers) | `Tools/envloop/wet-world/check_wet_world.py` |
| Wetness and leaf flight (plain C++) | `Source/SailingPhysics/Public/WetWorld.h` (`FGroundWetness`; blown leaves `FLeafLook`, `FLeafPiece`, `LeafBurst`: [blown-leaves.md](blown-leaves.md)) |
| Game side: steps the wetness, sets `MPC_World.Wetness` and `PlantWind`, flies the leaves | `Source/SailingSim/Private/BlownLeaves.cpp` (called from `ASailingEnvironment::Tick`) |
| Wind twins for the plants | `Source/SailingSim/Public/ShorePlants.h`, `ShorePlants.cpp`; used by `ALakeTerrainActor::PlaceReeds` (cattails, rushes, bank grass), `PlaceShoreEdges` (the reed coves' cattails and rushes, Dec 8: the Track C cove pieces' baked stand-in reeds never bent, so `Tools/envloop/shore-edges/export_edges.py` leaves them out and Track B's clumps stand on each cove; rerun `scripts/make-shore-edges.sh`) and `AMarinaActor` (the club's grass and ferns) |
| Materials | `scripts/make_materials.py`: `build_shore_plants` (new: `M_ShorePlant` + `MI_PlantWind_Reed/ReedHead`, `M_ShoreFoliageWind` + one `MI_ShoreWind_<x>` twin per Poly Haven foliage instance, `M_BlownLeaf`), `TREE_WIND_CODE` (trees), `build_terrain`, `WORLD_SURFACE_CODE` (via `WET_SURFACE`), `build_far_weed` (sheen only), `build_trees_materials` (bark and leaves wet). `M_Ground`: `Tools/envloop/ground/ground_hlsl.py` -> `M_Ground.hlsl`, `scripts/import_ground.py` (new `Wetness` input) |
| Gust tempo | The gust waves' position is a run summed on the CPU (`FGustTravel`, `MPC_World.GustTravel`), never wind speed x time in the shader: with speed x time every puff jumps the phase by dU x T and the whole bed whips. Tree sway frequencies are fixed; wind changes only their size. |
| MPC_World | new vector `Wetness` (x film, y soaked, z puddles; 0 by default), new scalar `PlantWind` (1 by default), new scalar `GustTravel` (the gust waves' run downwind in m, summed by `Sailing::FGustTravel`, wrapped at 140 m) |
| Tests | `SailingSim.Visual.WetWorld`, `SailingSim.Visual.BlownLeaves`, `SailingSim.Visual.GustTravel`, `SailingSim.Visual.ShorePlantTwins` |

The still materials are untouched: a plant swaps to its wind twin only when the twin was built, so a build without the
material rebuild looks exactly as before.

## Switches (for compared stills)

- `-SailingStillPlants`: reeds, grass and trees hold still (still materials, `PlantWind` 0).
- `-SailingNoCoveReeds`: no cattail and rush clumps on the reed coves; `-SailingCoveReedShadows=0`: those clumps cast no shadow (measuring).
- `-SailingClassicWet`: the land stays dry in any weather.
- `-SailingWet=<0..1>`: holds the land at that wetness (film, soaked and puddles alike), for stills of the wet look in fair
  weather.
- `-SailingNoBlownLeaves`; `-SailingDebugLeaves` and the blown leaves' other switches: [blown-leaves.md](blown-leaves.md) (second design, Dec 11).
- `-SailingDebugFlip`: every tree crown that takes the leaf flip turns magenta (the value reaches the pixels); cyan means the
  flag reaches the pixel shader but the vertex-interpolated flip does not; still green means neither (the flag or the material).
- `-SailingPlantWindRange=<m>`: how far the shore plants move (0 keeps them still), instead of the tier's range.
- `-SailingLeafBudget=<n>`: the most blown leaves at once, instead of the tier's count (see blown-leaves.md).
- `-SailingPuddles=0|1`: puddles on bare flat ground (Ultra only by default: on High they cost 1.02 ms GPU, all
  Lumen, on the club beach, Dec 12, #937 closed). Docks, decks, roads and roofs never get puddles on any tier
  (`M_WorldSurface`'s SURFACE reads only the film and soak). The film and the dark soaked ground show on every tier from Medium.

## Cost (estimates: to be measured on the Mac's world gate)

- Plants: a short vertex function on the reeds, bank grass and the club's grass within the tier's range (Low 0, i.e. still;
  Medium 150 m, High and Ultra 300 m: `SailingPlants::WindRangeM`, `MPC_World.PlantWindRange`; the components stop the
  vertex offset at the range, the shader fades it out over 69-94% of it so nothing pops), and a few pixel instructions.
  `-SailingPlantWindRange=<m>` overrides it for measuring. Measured Dec 8 on the Mac at a reed stand 60 m off in the storm
  (High, three alternating pairs): 80 m 22.08 ms against 200 m 22.03 ms, noise, so the ranges went up from 80/80/200. High at 300 m then cost +0.28 ms on the gate's
  slip view in fair weather (main 21.23 ms, 45.2 fps, at the floor) and +0.19 ms at the reed stand, so High went to 150 m; after #907 (about 0.4 ms back on that view) the
  four-way rerun, three rounds, High slip at 14:00 in the afternoon breeze, read main 20.48 ms (46.9 fps), 80 m 21.15, 150 m 20.78,
  300 m 20.92 (Medium main 13.69, 80 m 13.76, 150 m 13.64): the ranges are noise, #901 as a whole costs 0.3-0.7 ms on High
  and nothing on Medium, so High is 300 m. The reed
  meshes are Nanite: a material with a vertex offset takes Nanite's slower programmable path inside that distance. This
  is the cost to watch: estimate 0.2-0.5 ms on High at a reedy shore view (slip, g5-shore), less on Medium.
- Their shadows stay put (the components are `ShadowCacheInvalidationBehavior::Static`): moving shadows would redraw the
  virtual shadow pages every frame. If the stills show it, that is a later choice with its own cost.
- Trees: the same vertex function as before plus a few sines. Bounds grew from 1.2 m to 2.2 m of possible movement.
- Wet world: a few pixel instructions on the ground, the generated world and the bark; no textures. Estimate under
  0.1 ms.
- Leaves (v2, blown-leaves.md): 80 pieces of 24 cm on Medium and up, none on Low, a gust's burst downwind of trees; the
  mesh is hidden when nothing flies. Measured on 6f1a540e: idle 0.00, burst High +0.03 ms, Medium +0.08 ms (Mac).
- Storm budget: High 45, Medium 60. The lake storm gate had about 1 ms spare (Dec 4): watch the storm view on both.

## Checks this needs (Mac slot Dec 9, PC alongside)

Mac:
1. `scripts/make-content.sh` (or `MATERIALS_ONLY=build_shore_plants,build_trees_materials,build_world_surface,build_terrain,build_far_weed`
   with `make_materials.py`), then `scripts/import_ground.py` with `GROUND_MATERIAL_ONLY=1` (give the editor its absolute path:
   a relative `-script=` resolves against `Engine/Binaries/Mac`), then the asset commit
   (cloud can't push LFS). Check the log for `Shore plants: M_ShoreFoliageWind and N MI_ShoreWind_* twins` (N > 0).
   Python names not tried offline: `unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL/WORLD` and the
   `transform_source_type`/`transform_type` properties of `MaterialExpressionTransformPosition` (the plants' pivot).
2. Build, then tests `SailingSim.Visual.WetWorld`, `BlownLeaves`, `GustTravel`, `ShorePlantTwins`, `SailingSim.Visual`, `SailingSim.Smoke`.
3. `scripts/gate.sh --scope world` and the storm view (Medium and High).
   Plant cost (storm research thread, Dec 5): in one session, alternating runs with the effect on and off, on Medium then
   High, on two views: the gate's storm view and its nearest shore or marina view (slip). Off = `-SailingStillPlants
   -SailingNoBlownLeaves -SailingClassicWet`; on = the defaults; then the High fallbacks back on one at a time
   (`-SailingPlantWindRange=160`, `-SailingLeafBudget=150`, `-SailingPuddles=1`) at 35 kn in a thunderstorm. GPU slices
   for each; numbers to the storm research thread's ledger (`/mnt/project-files/storm/frame-budget-ledger.md`).
4. Clips, 10 s each, High, with and without `-SailingStillPlants`:
   - a reedy bank in 15 kn and in 35 kn (`-SailingWind=35`), camera 20 m off: the gust waves and the lean;
   - the club's grass from the dock in 30 kn;
   - trees on the shore in 12 kn (should look as before) and in a thunderstorm's gust front;
   - the leaves: `-SailingWeather=Thunderstorm` near a wooded shore, `-SailingDebugLeaves`.
5. Stills, the same shore view: `-SailingWet=0`, `0.5`, `1`, and a thunderstorm before, during and 2 and 10 min after
   its rain (`-SailingWeatherTime=`).

PC: MSVC build and the three tests.

## Not in this

- The shore edges' own material (`M_ShoreEdge`) keeps its swash wetness only; the rain doesn't wet it yet.
- `ground_material.py` (the offline ground renderer) doesn't draw rain.
- Leaves only come from land upwind of the camera; they don't pile up on decks.
- Plant shadows don't move with the plants (see Cost).
- Reeds and grass read the open wind (MPC Wind), not the local one: in a wind shadow they move as in open air while the
  trees beside them follow the far wind map. If the Mac clip shows it, the fix is to read the far map as the trees do
  (`BindTreeWind`'s pattern).
- Trees in a gale: from about 21 kn a faster, smaller whip at its own fixed frequencies fades in over the slower sway
  (`TREE_SWAY`'s `whip`, amplitude from the wind). The gusts' pale leaf undersides are `TREE_FLIP`
  (from 14 kn, full by 25 kn; 0.15 between gusts, all of it in a gust's core; the whole crown together, read off a
  70 m gust wave so a pale wash spans several crowns and takes 7-9 s to pass (the reeds' 14 m wave flickered tree by tree); at most 0.75 of
  the way to an underside 1.45x as bright that keeps some green, about a third brighter in sun; driven by at least 0.8 of
  the open wind). History: raised twice on Dec 6 to be seen under the storm (the magenta debug, p901j, showed it reached
  every crown; under the closed deck the crowns' own light is a small share of what the eye gets, so it can't show there
  except in a lightning flash), then on Dec 8 the fair-weather check (20 kn sun) read it as grey leopard spots on every
  tree, so it went crown-wide and to about a third. `-SailingDebugFlip` paints every crown drawn by
  `M_TreeLeaves`/`M_TreeCrown` magenta (it sets `PlantWind` to 2, which the trees read as a flag; the reeds and grass bend
  twice as far in it, and their wind materials draw magenta too): a check that the flip and the plants' bend reach the pixels.

## Eye check, Dec 6 (Mac, 6216513)

- Rain gloss shows: the club beach goes from grey 78 dry to 73 at half wet and 68 soaked; puddles mirror the sky. Soaked
  grass read as a flat silver sheet, because the film's 0.30 roughness reached the lawn too. Now only bare ground takes the
  film's gloss and grass keeps its own wet roughness (0.55 to 0.6; `check_wet_world.py` holds it).
- Blown leaves: none seen at 60 on High, nor 200 flying on Ultra at 45 kn even at four times their size, so no tier has
  them by default; the code stays, and `-SailingLeafBudget=<n>` runs them.
- Puddles cost 0.06 ms on High's storm view: the first High extra to come back if the storm budget has room after foam.
- Trees moved about as on main (crown sway 2.19 against 1.93 at 35 kn), so a gust front did not show on a tree line: the
  leaf flip above was added for it. Judge it from 150 m and 400 m off a tree line at 35 kn, main against head.
- The reeds' gust wave and the range: the views tried had no reeds within 80 m, so they are still to judge from a boat at
  60, 120 and 200 m off a reed bank.


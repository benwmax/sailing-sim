# Shared running rigging

The live line renderer and fixed deck hardware use the same 24-carrier cover, normal map and tracer table. The game supplies the sagging spans between fittings. The model supplies all turns in contact with a drum or sheave, the eye splice, stowed coils and short tails. Place each socket on the centreline of the rope at the handoff. Check diameter and tangent on both tacks.

## Fit a line

Use `Tools/blender/ropework.py` from a fleet builder. Points are in boat metres, with X forward, Y to starboard and Z up. Pass **diameter** in metres. The older fitting helpers take radius. For example, a 14 mm halyard on a rounded lead uses

```python
import ropework as rope

lead = rope.fair([exit_point, fairlead, clutch])
rope.braid(hull, lead, .014, 'white_blue_fleck')
```

Use circular arcs on sheaves. Reserve `fair` for free bends. The optional `radii` list gives the outside radius at each point for a taper. Use `seal=True` at a visible cut end. For another connected length pass the first sweep’s return value as `phase`.

* `winch70` follows the shared winch’s taper, lower lip and jaw groove. Supply the base, unit shaft axis, local zero direction, scale, sheet diameter, entry angle, release angle and turns. Angles are radians about the shaft in boat space. Start both upright drums clockwise. A reflected installation still needs a clockwise lead.
* `hank` returns a continuous hanging coil. Its first point sits one line radius plus the keeper radius above the keeper. Supply perpendicular directions across the coil, along the stack and down. Leave space for all the bights.
* `stopper` continues a supplied lead through a figure eight and finishes the tail with whipping. `whipping` also fits independently around a straight segment.
* `eye_splice` returns the point where the standing part leaves the tapered bury. Use that point for the first live fall. The eye and seizing belong on the moving block.

Use the boat’s inventory recorder around the assembly. Preserve both UV layers when copying faces. The Veyrholm examples are in `hr69.py` and `hr69_rig.py`.

## Materials and budgets

* UV0 advances by one repeat per five diameters along the line and wraps once around the section. A transported frame keeps the seam stable through bends. Whole repeats are subtracted from long runs for half-precision UVs.
* Fixed lines use `PackFit`’s existing `Rope` entry. Pack U selects the slot. Pack V encodes the palette column plus two. The shader accepts the FBX V flip. Zero and one still select ordinary unmarked rope. The suede wheel has its own surface type.
* Moving lines use the red vertex channel for the same column. Append colours to `Tools/rope/make_rope_textures.py` and preserve the existing order. The lookup texture has sixteen columns. `Inputs/rope/colourways.json` and `rope_swatches.png` are generated with it.
* `Tools/rope/cover.hlsl` is included in both `M_RigRope` and `M_BoatPacked`. The fine yarn glints fade first as the line recedes. The larger crossings and then the mipmapped cover carry the remaining detail. No material instance or extra draw is needed for each colour.

If changing the source maps, regenerate them with `python3 Tools/rope/make_rope_textures.py`. Import the rope textures with `scripts/import_boat_detail.py` in Unreal, then rebuild `build_boat_library` in `scripts/make_materials.py` so both parents pick up any shader changes. Rebuild affected boat meshes for geometry changes. Inspect the Gallery under studio light and check `SailingSim.Visual.HR69Rig`, `SailingSim.Visual.HR69Fallback`, `SailingSim.Visual.BoatBudget`, `SailingSim.Visual.SheetClearance` and `SailingSim.UI.Gallery.Veyrholm`.

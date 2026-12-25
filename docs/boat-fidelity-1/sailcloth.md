# Shared sailcloth

The moving sails and the Veyrholm Gallery samples both use `/Game/Materials/M_SailCloth`. Full-size sails use the mesh from `FSailCloth`. The sailmaker details follow its rest coordinates as it changes shape. They add no extra mesh sections or forces.

## Applying the material

Use the existing main, jib or spinnaker instance. Set the cut in `SailboatPawn.cpp` in `LayoutFor`. The main and jib take their own height from the simulation. Widths and distances in the shader are metres.

| Setting | Effect |
| --- | --- |
| Layout 0–3 | Crosscut, striped, colored or radial panels. Leech lean sets the crosscut angle. |
| Layout 4 | The maxi's dark carbon film and load fibers. |
| Layout 5 | Spinnaker nylon with a radial head. |
| Layout 6 | Taffeta-faced furling sail with draft stripes and curved bundles under the faces. Full pockets run parallel to the mast. Short jib pockets follow the forestay. |
| PanelWidth | Distance between overlaps. |
| Battens, JibBattens | Pocket counts for the main and jib in the boat configuration. |
| Pennant | Optional Veyrholm mark. Defaults to off. |
| Detail | High and Ultra add thread normals, woven masks, zigzag stitching, patch layers and raised pocket edges. |

UV0 measures distance from the luff along the chord and height above the foot. UV1 holds the normalized plan. UV2 stores distance from the leech and the constant unreefed foot chord. The fixed chord prevents the vertical pockets from converging at the head. For static Gallery previews, use `Tools/blender/sail_samples.py` with the exported sail strips. Preserve all three UV sets during import.

## Regeneration

1. Run `python3 Tools/boats/make_detail_textures.py --sailcloth-only` with NumPy and Pillow. The normal and linear masks share a 40 mm repeat. Red tracks yarn brightness, green tracks which yarn crosses on top, and blue marks paired reinforcing threads.
2. Run `scripts/import_boat_detail.py` in Unreal before rebuilding `build_sail_cloth` in `scripts/make_materials.py`. This imports the two maps into the vehicle texture groups. The same normal also serves stowed cloth in the boat material library.
3. Rebuild the Veyrholm models if the cut or the Gallery crops change. The five pieces share two instances derived from the live main and jib. The Gallery supplies its own lighting and a fixed billow for inspection.
4. Check `SailingSim.Visual.Sail`, `SailingSim.UI.Gallery.Veyrholm` and `SailingSim.Visual.BoatTextureBudget`. Inspect the overlaps against the sun and from the lit side. A grazing angle should reveal the raised pockets. From chase distance the individual stitches should disappear into the seam.

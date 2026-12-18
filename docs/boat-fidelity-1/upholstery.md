# Shared boat upholstery

The [cockpit](../hr69/compare.html#cloth-piped), [recliner](../hr69/compare.html#cloth-recliner) and [forward berth](../hr69/compare.html#cloth-forward) use one set of yarn maps. Their cut patterns, dye colours, padding and response to light vary. The Gallery uses the same meshes and materials as the boat.

## Choose how much detail to use

| Surface | Suggested implementation | Example |
| --- | --- | --- |
| Canvas cover, bag or distant cushion | Set surface 11 on the existing boat material. It projects the shared weave normal in local space. | `MI_J22H_Cushion` and the `SailCover` entry in `MI_Boat_PackCanvas` |
| Covered seat with a visible edge | Use `upholstery.cushion` to generate the shaped pad, welt and stitch coordinates. Use the cloth shader on its fabric slots. | `hr69_helm.py` calls `Joinery.pad` for cockpit benches and helm seats |
| Soft interior upholstery | Use the same generator with a larger roll, tie positions and a higher fuzz amount. | `hr69_joinery.py` builds the recliners and berths |
| Draped blankets and loose pillows | Supply a grid following the silhouette. Use `drape` or `panel_grid` to orient the yarn through the folds. | `hr69.py` and `hr69_joinery.py` |

Keep sailcloth on surface 10. Leave vinyl, leather, rubber and hard trim on their own finishes. Check the reference for each boat before choosing a weave, cord colour or seam placement.

## Regenerate the shared maps

Run `python3 Tools/boats/make_detail_textures.py --canvas-only` from the project root with NumPy and Pillow. This writes just the two 1024 × 1024 PNGs under `Inputs/boat-detail`. The yarn pattern repeats over 50 mm at its native scale. Warp and weft alternate at crossings. Each yarn has its own gauge, dye value and twist.

Import both maps with `scripts/import_boat_detail.py` before building the yacht materials. The normal uses the vehicle normal group with green flipped at import. The linear mask uses the vehicle group. Its channels store yarn brightness, gaps and subtle changes in dye colour. The existing fleet canvas uses only the normal. The detailed materials also use the mask to vary colour and roughness. Both maps live in `/Game/Boats/Detail`, so a new boat can reference the existing assets.

## Fit a panel

`Tools/blender/upholstery.py` works with the fleet mesh builder and its `Fittings` helper. Supply the centre, two perpendicular unit vectors and dimensions in metres. Their cross product points towards the upholstered face. The optional `fit` callback adapts the edge before sweeping the cord. Keep fitting rules in the boat builder.

```python
from upholstery import cushion
from rig_hardware import X, Y

cushion(mesh, fittings, centre, X, Y, .60, .52, .08,
        slot=canvas_slot, welt=cord_slot, roll=.021)
```

UV0 is the cut pattern in metres. On the side band, U runs around the perimeter and V measures distance from the cord. Ten stitches span 45 mm. The perimeter is fitted to a whole number of stitches, and short UV repeats preserve precision. Keep this pitch and the 45 mm repeat in `upholstery.hlsl` in sync. The sweep is geometry. Thread, needle holes and compression beside the cord are shaded details that fade with the pixel footprint.

UV1.x stays the library slot. The spare UV1.y identifies the face, side band, throw or pillow. Preserve both layers when copying Gallery components. Untagged surfaces keep their original mapping. No extra mesh material slot or UV channel is needed.

`scripts/import_boats.py` shows how to attach the two texture objects with `upholstery_sources`, expand the shared shader into a custom node and connect the Substrate fuzz inputs. The parent supplies tile size, softness, wetness and hem width. Use `hr69_helm.hlsl` for the outdoor example and `hr69_cabin.hlsl` for the indoor example.

Check both the assembled boat and an isolated Gallery piece under grazing light. Look for stretched yarn, discontinuities at corners and shimmer as the camera retreats. Check fallback triangle counts, tangent frames and the boat material budget after changing the geometry.

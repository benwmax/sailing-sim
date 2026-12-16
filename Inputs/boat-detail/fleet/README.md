# Fleet deck visibility

Each PNG matches one imported rigid boat mesh in its own local frame. Red stores
visibility at 7.5 cm, green at 48 cm and blue the height of the topmost surface.
The texture is linear. A height mismatch, a vertical face or the underside of a
deck falls back to the existing distance-field shading. The projection cannot
resolve a second deck beneath a roof. Moving spars and sails cast live shadows.

The game uses the visibility maps on High and Ultra. The three shared boat
materials also use the J/22 photos in `Inputs/j22-hero/finishes`. Credits are in
`CREDITS.md`. The J/22 hero retains its own UV bake. The J22 map here is for
the classic model.

## Rebuild after changing a hull

From the repository root in Bash, after importing the revised meshes, run

```bash
source scripts/env.sh
"$EDITOR_CMD" "$PROJECT" -run=pythonscript -script="$REPO_ROOT/scripts/export_fleet_visibility.py" -unattended -nosound -NoP4
blender -b --factory-startup -P Tools/boats/bake_fleet_visibility.py
MATERIALS_ONLY=build_fleet_visibility "$EDITOR_CMD" "$PROJECT" -run=pythonscript -script="$REPO_ROOT/scripts/make_materials.py" -unattended -nosound -NoP4
```

Append `-- C22Hero` to the Blender invocation to render only that mesh. Exported
FBXs under `Artifacts/fleet-visibility` are intermediate files. Keep the PNGs and
the corresponding assets in `Content/Boats/Detail/Fleet` together.

The Blender camera and `Source/SailingSim/Private/FleetDeck.h` use the same
centered 2:1 frame. The width in meters is the ceiling of the larger of twice
the longitudinal extent and four times the transverse extent from the origin,
with 20 cm added before rounding. The material decodes height in centimeters.
If changing the framing or height scale, update the bake and the runtime
together and check the deck at the mast foot, cockpit corners and under roofs.

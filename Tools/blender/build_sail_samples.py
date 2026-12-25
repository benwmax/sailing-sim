from pathlib import Path
import sys
import json

import bpy

sys.path.insert(0, str(Path(__file__).parent))
from sail_samples import export_sail


def export(obj):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(filepath=str(out / (obj.name + ".fbx")), use_selection=True,
                             axis_forward="X", axis_up="Z", apply_unit_scale=True,
                             apply_scale_options="FBX_SCALE_UNITS", mesh_smooth_type="FACE",
                             use_mesh_modifiers=True, add_leaf_bones=False, bake_space_transform=True)


out = Path(sys.argv[sys.argv.index("--") + 1])
bpy.ops.wm.read_factory_settings(use_empty=True)
entries = {}
for key, tag in (("catalina22", "C22Hero"), ("bluebonnet", "Bluebonnet")):
    plan = json.loads((out / (key + ".json")).read_text())
    for sail, slot, part, crop in [
        ("main", "SailMain", "Mainsail", None),
        ("jib", "SailJib", "Genoa", None),
        # width, lower and upper height above the foot, offset from luff (negative from leech)
        *([("main", "SailMain", "TackPatch", (.39, .0, .32, 0.)),
           ("main", "SailMain", "BattenPocket", (.64, 1.39, 1.92, -.64))] if tag == "C22Hero" else
          [("main", "SailMain", "ClewPatch", (1.53, .0, 1.20, -1.53)),
           ("main", "SailMain", "ClothSeam", (.16, 1.5, 1.62, -.55))])
    ]:
        name = f"SM_{tag}_{part}"
        strips = plan[sail]
        export_sail(strips, name, slot, export, entries, crop)
        a, b = strips[0], strips[-1]
        dz = .5 * (b["z_top"] + b["z_bottom"] - a["z_top"] - a["z_bottom"])
        dx = (b["luff_x"] - b["chord"]) - (a["luff_x"] - a["chord"])
        entries[name].update(boat=tag, folder="Sails", lean=max(0., min(1.2, dx / dz)))
(out / "sail_samples.json").write_text(json.dumps(entries, indent=2))
print("Exported sail samples:", len(entries))


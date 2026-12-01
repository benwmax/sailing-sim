"""The moth's light copy (slice 7, docs/moth-11): a lighter twin of every part, for distant and AI boats and the
showroom's far views, made by the J-Class's tool (Tools/shipkit/jclass/light.py, docs/jclass-12) with the moth's
settings (light_moth.json).

    python light_moth.py -- <build dir>     # on a built moth.blend (Blender's Python): adds the twins, saves it,
                                            # writes <build dir>/light.json

Every mesh but the film sail and its luff sleeve (light_moth.json's skip: drawn detailed at every distance) gets a twin
'<name>_Light', hidden, in the collection Light, with 'light_of' naming its part (light.py's
rules: specks dropped, ropes, wires and round tubes built again with fewer sides, the rest collapsed, its paint and
normals carried, each held to a pixel of a 4K screen from 50 m). She has one state for now: sailing, sail up, foils
down (a foils-up launching state comes with the physics, docs/moth-1/physics.md).
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "jclass"))
import bpy  # noqa: E402
import light as L  # noqa: E402

L.LC = json.load(open(os.path.join(HERE, "light_moth.json")))
L.SUITS = {"Sailing": {"sails": ["MOTH_Sail"]}}


def outside(objs=None):
    """Every mesh but the twins and the parts light_moth.json skips (drawn detailed at every distance)."""
    objs = objs if objs is not None else bpy.context.scene.objects
    return [o for o in objs if o.type == "MESH" and o.get("light_of") is None and o.name not in L.LC["skip"]]


def shown_in(o, suit, tack="starboard"):
    """Every part shows when she sails."""
    return True


L.outside = outside
L.shown_in = shown_in


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    d = os.path.abspath(args[0])
    bpy.ops.wm.open_mainfile(filepath=os.path.join(d, "moth.blend"))
    rep = L.build()
    kept = {n: sum(len(p.vertices) - 2 for p in bpy.data.objects[n].data.polygons) for n in L.LC["skip"]}
    for st in rep["suits"].values():          # what the game draws far off: the twins plus the skipped parts as they are
        st["skipped_triangles"] = sum(kept.values())
        st["drawn_share"] = round((st["light_triangles"] + st["skipped_triangles"])
                                  / (st["hero_triangles"] + st["skipped_triangles"]), 4)
    rep["skipped"] = kept
    rep["ok"] = rep["ok"] and max(st["drawn_share"] for st in rep["suits"].values()) <= L.LC["budget_share"]
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(d, "moth.blend"))
    with open(os.path.join(d, "light.json"), "w") as f:
        json.dump(rep, f, indent=1)
    print(json.dumps({k: v for k, v in rep.items() if k != "parts"}, indent=1))

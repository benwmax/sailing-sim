"""Use Bluebonnet's period bronze blocks on the game boom and counter."""
import bpy
import numpy as np

from running import Lead, RN
from spars import SparPart


def mesh_object(part):
    mesh = bpy.data.meshes.new(part.name)
    # Part points are starboard-positive. Blender's port-positive frame flips the winding.
    mesh.from_pydata([(x, -y, z) for x, y, z in part.V], [], [list(f)[::-1] for f in part.F])
    for slot in dict.fromkeys(part.slot):
        mesh.materials.append(bpy.data.materials.get(slot) or bpy.data.materials.new(slot))
    indices = {m.name: i for i, m in enumerate(mesh.materials)}
    mesh.polygons.foreach_set("material_index", [indices[name] for name in part.slot])
    mesh.shade_smooth()
    mesh.set_sharp_from_angle(angle=np.radians(35.0))
    ob = bpy.data.objects.new(part.name, mesh)
    bpy.context.scene.collection.objects.link(ob)
    ob.hide_render = True
    bpy.context.view_layer.update()
    ob.hide_set(True)


def build_tackle(rig, running):
    """Install the two boom blocks and two counter blocks on their existing eyes."""
    ends = rig["boom"]["eyes"]
    padeyes = running["padeyes"]
    sockets = {}
    specs = RN["blocks"]
    rope_d = RN["ropes"]["mainsheet"]["d"]
    for role, part_name, owner, eyes, sense in (
        ("Boom", "GameBoomBlocks", "SM_Bluebonnet_Boom",
         [(ends[f"mainsheet_{i}"]["hole"], ends[f"mainsheet_{i}"]["axis"], specs["boom"]) for i in range(2)], -1),
        ("Counter", "GameCounterBlocks", "SM_Bluebonnet_Hull",
         [(padeyes[specs[f"Mainsheet{end}"]["name"] + " padeye"]["hole"], (0, 1, 0), specs[f"Mainsheet{end}"])
          for end in ("Aft", "Fwd")], 1),
    ):
        part = SparPart(part_name)
        for index, (hole, axis, spec) in enumerate(eyes):
            lead = Lead(hole, axis, spec["sheave_d"], rope_d, part_name, becket=spec.get("becket", False))
            lead.ax = np.array([0., 0., float(sense)])
            lead.e = np.cross(lead.n, lead.ax)
            block = lead.build(part)
            sockets[f"{role}Sheet{'Aft' if index == 0 else 'Fwd'}"] = (owner, list(map(float, block.C)))
            if block.becket is not None:
                sockets["CounterSheetBecket"] = (owner, list(map(float, block.becket)))
        mesh_object(part)
    return sockets

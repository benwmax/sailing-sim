"""Export the shipkit Lagoon's four runtime parts after build_lagoon42.py.

blender -b lagoon42.blend -P export_game_lagoon42.py -- Artifacts/models
Keep the game's live sails, moving boom, rudders and running rig independent.
"""
import json
import sys
from pathlib import Path

import bpy
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "blender"))
from boat_packs import pack_slots

src = Path(bpy.data.filepath).parent
out = Path(sys.argv[sys.argv.index("--")+1]).resolve()
out.mkdir(parents=True, exist_ok=True)
meta = json.loads((src / "Lagoon42_sockets.json").read_text())
mapping = {
    "Trampoline":"Rubber", "Spar":"Aluminium", "CastBronze":"Brass", "Cushion":"SailCoverTan",
    "Galvanised":"Aluminium", "NonSkidGrey":"NonSkid", "Floor":"Teak", "Joinery":"Wood",
    "Liner":"Deck", "Counter":"CarbonMatte", "Upholstery":"SailCoverTan", "Linen":"Deck",
    "Screen":"CabinWindow", "Bulb":"WhitePlastic", "SailBag":"SailCover", "Webbing":"BlackPlastic",
}
fixed = """Hull HullWindows Bridgedeck Deck Coamings Hatches Crossbeam Bowsprit Trampolines
Saloon Roof Cockpit Keels Saildrives Prop_P Prop_S Rails DeckGear DeckLines Anchor Davits
SwimLadder_Stowed RigFittings SaloonSole SaloonFurniture Galley HullStairs HullCabins""".split()


def export(part, objects):
    name = "SM_Lagoon42_"+part
    origin = meta["origins"][name]
    pivot = Vector((origin[0], -origin[1], origin[2]))/100
    bpy.ops.object.select_all(action="DESELECT")
    for source in objects:
        ob = bpy.data.objects["L42_"+source]
        ob.hide_set(False)
        ob.select_set(True)
        for slot in ob.material_slots:
            old = slot.material.name
            target = mapping.get(old,old)
            # Only the two canoe shells count toward hydrostatic mesh measurements.
            if source != "Hull" and part == "Hull":
                target = {"Topsides":"Deck","Antifouling":"Keel"}.get(target,target)
            if part == "Mast" and target == "PaintedAluminium":
                target = "Aluminium"
            slot.material = bpy.data.materials.get(target) or bpy.data.materials.new(target)
    active = bpy.context.view_layer.objects.active = bpy.data.objects["L42_"+objects[0]]
    assert (active.location-pivot).length < .001, (name,active.location,pivot)
    if len(objects)>1:
        bpy.ops.object.join()
    active.name = name
    active.location = (0,0,0)
    mesh = active.data
    assert len(mesh.uv_layers)==1
    mesh.set_sharp_from_angle(angle=.65)
    slots = pack_slots(mesh, keep=("Aluminium",) if part=="Mast" else ())
    assert all(s.startswith("Pack") or s=="Aluminium" for s in slots), slots
    print(name, len(mesh.loop_triangles),slots)
    bpy.ops.export_scene.fbx(filepath=str(out/(name+".fbx")), use_selection=True, axis_forward="X",
                             axis_up="Z", apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS",
                             mesh_smooth_type="FACE", add_leaf_bones=False, bake_space_transform=True)


for part, objects in (("Hull",fixed),("Rudder",["Rudder_P"]),("Mast",["Mast"]),("Boom",["Boom"])):
    export(part,objects)
(out/"Lagoon42_sockets.json").write_text(json.dumps(meta,indent=1))

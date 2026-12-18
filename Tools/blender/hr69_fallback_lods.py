"""The Veyrholm 69's fallback meshes (run by scripts/make-boat-models.sh after build_fleet.py's HR69 export).
Blender -b --factory-startup -P hr69_fallback_lods.py -- <models dir> [SM_name ...]

Nanite's own fallback is a multithreaded simplification of the full mesh with tangents solved again on the coarse
result, and it differs from one build to the next: now and then a sliver with no UV area keeps a zero tangent frame
(SailingSim.Visual.HR69Fallback). For the dense parts this writes <name>_LOD0.fbx instead, a seedless collapse of the
exported mesh that comes out the same every time. scripts/import_boats.py imports it as LOD0 (the fallback and ray
tracing mesh, built by Unreal's ordinary path) and scripts/import_hr69_hires.py adds the full mesh as the Nanite source,
so Nanite keeps every triangle."""
import math
import os
import sys

import bmesh
import bpy

# Share of each part's triangles the fallback keeps (its seams and fittings legible), under the test's 40,000 budget.
TARGETS = {"SM_HR69_Boom": .6, "SM_HR69_Interior": .07, "SM_HR69_Cockpit": .24,
           "SM_Veyrholm_MastWinchesAndHalyardOrganisers": .60}
BUDGET = 39000
# The exporter's own settings (build_fleet.py export_fbx), so the round trip keeps her frame.
AXES = dict(axis_forward="X", axis_up="Z", bake_space_transform=True)

args = sys.argv[sys.argv.index("--") + 1:]
models, names = args[0], args[1:] or sorted(TARGETS)
for name in TARGETS:
    stale = os.path.join(models, name + "_LOD0.fbx")
    if os.path.exists(stale):
        os.remove(stale)


def load(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path, use_custom_normals=True, **AXES)
    obs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for o in obs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = obs[0]
    if len(obs) > 1:
        bpy.ops.object.join()
    return bpy.context.view_layer.objects.active


def stats(ob):
    me = ob.data
    me.calc_loop_triangles()
    w = [ob.matrix_world @ v.co for v in me.vertices]
    lo = [min(p[i] for p in w) for i in range(3)]
    hi = [max(p[i] for p in w) for i in range(3)]
    return len(me.loop_triangles), sorted({p.material_index for p in me.polygons}), lo, hi


for name in names:
    frac = TARGETS[name]
    src = os.path.join(models, name + ".fbx")
    ob = load(src)
    tris, slots, lo, hi = stats(ob)
    target = min(int(tris * frac), BUDGET)
    ratio = target / tris
    for _ in range(12):
        mod = ob.modifiers.new("Fallback", "DECIMATE")
        mod.decimate_type = "COLLAPSE"
        mod.use_collapse_triangulate = True
        mod.ratio = ratio
        evaluated = ob.evaluated_get(bpy.context.evaluated_depsgraph_get())
        coarse = evaluated.to_mesh()
        coarse.calc_loop_triangles()
        n = len(coarse.loop_triangles)
        evaluated.to_mesh_clear()
        if n <= BUDGET:
            break
        ob.modifiers.remove(mod)
        ratio *= .97
    bpy.ops.object.modifier_apply(modifier="Fallback")
    me = ob.data
    if me.has_custom_normals:
        bpy.ops.mesh.customdata_custom_splitnormals_clear()
    # A collapsed triangle whose UVs closed up gets them again by the exporter's box projection (finish()), so no
    # vertex of the fallback has to solve its tangents from a triangle with no UV area.
    bm = bmesh.new()
    bm.from_mesh(me)
    uv = bm.loops.layers.uv.active
    fixed = 0
    for f in bm.faces:
        a, b, c = (l[uv].uv for l in f.loops[:3])
        if abs((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y)) < 1e-10:
            ax = max(range(3), key=lambda i: abs(f.normal[i]))
            for l in f.loops:
                co = l.vert.co
                l[uv].uv = (co.y, co.z) if ax == 0 else ((co.x, co.z) if ax == 1 else (co.x, co.y))
            fixed += 1
    bm.to_mesh(me)
    bm.free()
    try:
        bpy.ops.object.shade_auto_smooth(angle=math.radians(35.0))
    except Exception:
        pass
    out = os.path.join(models, name + "_LOD0.fbx")
    bpy.ops.export_scene.fbx(filepath=out, use_selection=True, use_tspace=False, apply_unit_scale=True,
                             apply_scale_options="FBX_SCALE_UNITS", mesh_smooth_type="FACE", use_mesh_modifiers=True,
                             add_leaf_bones=False, **AXES)
    lod_tris, lod_slots, llo, lhi = stats(load(out))
    shift = max(max(abs(llo[i] - lo[i]), abs(lhi[i] - hi[i])) for i in range(3))
    print(f"HR69 LOD0: {name} {tris} -> {lod_tris} triangles, slots {len(slots)} -> {len(lod_slots)}, "
          f"UVs re-projected {fixed}, bounds moved {shift * 1000:.1f} mm")
    if lod_tris > BUDGET or lod_slots != slots or shift > .05:
        raise SystemExit(f"HR69 LOD0: {name} failed its checks")

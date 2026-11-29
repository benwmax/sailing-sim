"""The Hobie 16 rebuild's game parts (docs/hobie16-11, slice 10): the build cut into the parts the game hangs a boat on.

    blender -b --factory-startup -noaudio -P Tools/shipkit/hobie16/export_game_hobie16.py -- <build dir> <out dir>
    python Tools/shipkit/hobie16/export_game_hobie16.py <build dir> <out dir>          (the bpy module)

Reads <build dir>/hobie16.blend and hobie16_sockets.json (build_hobie16.py) and writes
<out>/SM_Hobie16Hero_{Hull,Mast,Boom,Rudder,RudderBlade,TillerBar,Car}.fbx with <out>/Hobie16Hero_sockets.json in
scripts/import_boats.py's form (sockets in cm in the body frame, each one's part, the parts' origins), as
game_hobie16.json says: which loose pieces of the build's objects go in each part (or stay out: the game draws the wires,
sheets and sails live), the game slot of each material, and the sockets the game reads beyond the build's own. Each part
is joined, moved to its pivot, given box-projected UVs (the boat library's tangent frame) and its slots folded into the
packs (Tools/blender/boat_packs.py), as export_game_c22.py does. <out> is normally Artifacts/models;
`import_boats.py hobie16hero` imports it to /Game/Boats/Hobie16Hero.

Checks, each stopping the export: every material has a game slot; every build object is placed (a part or out); every
socket the game reads is there; the mast's part (not Nanite, bent by M_BoatMast) is under its triangle cap. The canoe as
exported (the hull part's canoe slots, cut at the design waterline) is printed with her length, beam and draft beside the
build's report: SailingSim.Visual.Hobie16HeroMesh holds them to the physics once imported. Prints lines starting
"Hobie16Hero:" for the scripts' logs.
Frames: the body frame (X forward, Y starboard, Z up, metres, origin on the design waterline) is the physics'; Blender's
has Y to port (build_hobie16.py's frame).
"""
import json
import os
import sys
from collections import Counter

import bpy
import bmesh
import numpy as np
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "Tools", "blender"))
sys.path.insert(0, HERE)
from boat_packs import pack_slots  # noqa: E402 (pc/boat-slots)
import rudder_hobie16 as RU  # noqa: E402

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
if len(ARGS) < 2:
    raise SystemExit(__doc__)
BUILD, OUT = ARGS[0], ARGS[1]
os.makedirs(OUT, exist_ok=True)
G = json.load(open(os.path.join(HERE, "game_hobie16.json")))
TAG = "Hobie16Hero"
CANOE = ("Topsides", "Bootstripe", "CoveStripe", "Antifouling")   # boat_packs.json PackCanoe: what the tests measure


def B(p):
    """Body frame to Blender (and back: the same flip)."""
    return Vector((p[0], -p[1], p[2]))


def cm(p):
    return [round(float(v) * 100.0, 2) for v in p]


# ------------------------------------------------------------------------------------------------------------- geometry

def body_tris(ob):
    """An object's triangles in the body frame (n x 3 x 3) and each one's slot name."""
    me = ob.data
    me.calc_loop_triangles()
    n = len(me.loop_triangles)
    idx = np.empty(n * 3, dtype=np.int64)
    me.loop_triangles.foreach_get("vertices", idx)
    mat = np.empty(n, dtype=np.int64)
    me.loop_triangles.foreach_get("material_index", mat)
    co = np.empty(len(me.vertices) * 3)
    me.vertices.foreach_get("co", co)
    M = np.array(ob.matrix_world)
    p = co.reshape(-1, 3) @ M[:3, :3].T + M[:3, 3]
    p[:, 1] *= -1.0
    names = [m.name.split(".")[0] if m else "" for m in me.materials]
    return p[idx.reshape(-1, 3)], [names[k] for k in mat]


def volume_below(tris):
    """The volume a closed-below-the-waterline surface holds under z = 0, and its moment (triangles clipped at the plane)."""
    vol, mom = 0.0, np.zeros(3)
    for t in tris[(tris[:, :, 2] <= 0.0).any(axis=1)]:
        poly = []
        for k in range(3):
            p, q = t[k], t[(k + 1) % 3]
            if p[2] <= 0.0:
                poly.append(p)
            if (p[2] <= 0.0) != (q[2] <= 0.0):
                poly.append(p + (q - p) * (-p[2] / (q[2] - p[2])))
        for k in range(1, len(poly) - 1):
            vv = float(np.dot(poly[0], np.cross(poly[k], poly[k + 1]))) / 6.0
            vol += vv
            mom += vv * (poly[0] + poly[k] + poly[k + 1]) / 4.0
    return vol, mom


# ---------------------------------------------------------------------------------------------------------------- pieces

def show(ob):
    if ob.name not in bpy.context.view_layer.objects:
        bpy.context.scene.collection.objects.link(ob)
    ob.hide_set(False)
    ob.hide_viewport = False
    ob.hide_select = False
    ob.hide_render = False


def slot_material(name):
    return bpy.data.materials.get(name) or bpy.data.materials.new(name)


def islands(ob):
    """The object's loose pieces (face islands) as lists of face indices, each with its body-frame bounds, centre and
    commonest material."""
    me = ob.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    W = np.array(ob.matrix_world)
    names = [m.name.split(".")[0] if m else "" for m in me.materials]
    seen, out = set(), []
    for f in bm.faces:
        if f.index in seen:
            continue
        stack, comp = [f], []
        seen.add(f.index)
        while stack:
            a = stack.pop()
            comp.append(a.index)
            for e in a.edges:
                for g in e.link_faces:
                    if g.index not in seen:
                        seen.add(g.index)
                        stack.append(g)
        co = np.array([v.co[:] for i in comp for v in bm.faces[i].verts])
        co = co @ W[:3, :3].T + W[:3, 3]
        co[:, 1] *= -1.0
        mat = Counter(names[bm.faces[i].material_index] for i in comp).most_common(1)[0][0]
        out.append({"faces": comp, "lo": co.min(axis=0), "hi": co.max(axis=0), "c": co.mean(axis=0), "mat": mat})
    bm.free()
    return out


def matches(rule, isl):
    if "material" in rule and isl["mat"] != rule["material"]:
        return False
    if "max_z_below" in rule and not isl["hi"][2] < rule["max_z_below"]:
        return False
    if "max_z_above" in rule and not isl["hi"][2] > rule["max_z_above"]:
        return False
    if "min_z_above" in rule and not isl["lo"][2] > rule["min_z_above"]:
        return False
    if "abs_cy_below" in rule and not abs(isl["c"][1]) < rule["abs_cy_below"]:
        return False
    if "x_below" in rule and not isl["c"][0] < rule["x_below"]:
        return False
    return True


def split_by_rules(name, rules):
    """Copies of `name`, one a part its rules send pieces to: {part: object}. Pieces sent 'out' are dropped. Each copy keeps
    its own copy of the mesh with the other pieces deleted."""
    ob = bpy.data.objects[name]
    show(ob)
    isl = islands(ob)
    dest = []
    for i in isl:
        for r in rules:
            if matches(r, i):
                dest.append(r["part"])
                break
        else:
            raise SystemExit(f"{name}: a piece matches no rule (game_hobie16.json objects)")
    out = {}
    for part in sorted(set(dest) - {"out"}):
        keep = set(f for i, d in zip(isl, dest) if d == part for f in i["faces"])
        cp = ob.copy()
        cp.data = ob.data.copy()
        cp.name = f"{name}:{part}"
        bpy.context.scene.collection.objects.link(cp)
        bm = bmesh.new()
        bm.from_mesh(cp.data)
        bm.faces.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.index not in keep], context="FACES")
        bm.to_mesh(cp.data)
        bm.free()
        out[part] = cp
    counts = Counter(dest)
    bpy.data.objects.remove(ob, do_unlink=True)
    return out, counts


def game_slots(ob, override):
    """Each of the object's slots to its game slot (the part's own "materials" first, then game_hobie16.json's); stops on
    one without."""
    me = ob.data
    missing = []
    for i, m in enumerate(me.materials):
        src = m.name.split(".")[0] if m else ""
        tgt = override.get(src) or G["materials"].get(src)
        if tgt is None:
            missing.append(src)
            continue
        me.materials[i] = slot_material(tgt)
    if missing:
        raise SystemExit(f"{ob.name}: no game slot for {sorted(set(missing))} (game_hobie16.json materials)")


def box_uvs(me):
    """UV0 projected on the axis nearest each face's normal, in metres (build_fleet.py's: the boat library's tangent
    frame); the build's own UV sets go."""
    for name in [u.name for u in me.uv_layers]:
        me.uv_layers.remove(me.uv_layers[name])
    uv = me.uv_layers.new(name="UVMap")
    n = len(me.polygons)
    nrm = np.empty(n * 3)
    me.polygons.foreach_get("normal", nrm)
    ax = np.abs(nrm.reshape(-1, 3)).argmax(axis=1)
    total = np.empty(n, dtype=np.int64)
    me.polygons.foreach_get("loop_total", total)
    lax = np.repeat(ax, total)
    vi = np.empty(len(me.loops), dtype=np.int64)
    me.loops.foreach_get("vertex_index", vi)
    co = np.empty(len(me.vertices) * 3)
    me.vertices.foreach_get("co", co)
    lc = co.reshape(-1, 3)[vi]
    u = np.where(lax == 0, lc[:, 1], lc[:, 0])
    v = np.where(lax == 2, lc[:, 1], lc[:, 2])
    uv.data.foreach_set("uv", np.c_[u, v].ravel())


def join_part(name, obs, pivot):
    """One game part: the objects joined, the transforms applied, the origin moved to the pivot (body frame)."""
    for ob in obs:
        show(ob)
        ob.parent = None
    bpy.ops.object.select_all(action="DESELECT")
    for ob in obs:
        ob.select_set(True)
    bpy.context.view_layer.objects.active = obs[0]
    if len(obs) > 1:
        bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    ob.name = ob.data.name = name
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    pv = B(pivot)
    ob.data.transform(Matrix.Translation(-pv))
    ob.location = pv
    return ob


def export_part(ob, keep):
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    box_uvs(ob.data)
    slots = pack_slots(ob.data, keep=tuple(keep))
    tri = ob.modifiers.new("Triangulate", "TRIANGULATE")   # (n-gons triangulated here, not by the importer's guess)
    tri.min_vertices = 5
    loc = ob.location.copy()
    ob.location = (0, 0, 0)
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, ob.name + ".fbx"), use_selection=True, axis_forward="X",
                             axis_up="Z", apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS",
                             mesh_smooth_type="FACE", use_mesh_modifiers=True, add_leaf_bones=False, bake_space_transform=True)
    ob.location = loc
    return slots


def tri_count(ob):
    return sum(len(p.vertices) - 2 for p in ob.data.polygons)


# ---------------------------------------------------------------------------------------------------------------- sockets

def sockets(build):
    """The build's sockets (hobie16_sockets.json, cm, body frame) with their parts renamed, plus game_hobie16.json's.
    Body metres."""
    S = {n: (build["owner"][n].replace("SM_Hobie16_", f"SM_{TAG}_"), Vector(p) / 100.0) for n, p in build["sockets"].items()}
    L = RU.layout()
    # The port arm's forward end on the crossbar (rudder_hobie16.build: the arm ends 2 cm short of tiller_x, at the
    # crossbar's end, tiller_y out; Blender's +Y is port, so the body frame's -Y).
    S["TillerBarJoint"] = (f"SM_{TAG}_Rudder", Vector((L["tiller_x"] - 0.02, -L["tiller_y"], L["tiller_z"])))
    S["TillerBarMid"] = (f"SM_{TAG}_Hull", Vector((L["tiller_x"], 0.0, L["tiller_z"])))
    missing = [f"{part}: {n}" for part, names in G["required_sockets"].items() if part != "note"
               for n in names if n not in S or S[n][0] != part]
    if missing:
        raise SystemExit("sockets the game reads are missing (or on another part):\n  " + "\n  ".join(missing))
    return S


# ----------------------------------------------------------------------------------------------------------------- main

def main():
    bpy.ops.wm.open_mainfile(filepath=os.path.join(BUILD, "hobie16.blend"))
    if not hasattr(bpy.ops.export_scene, "fbx"):
        bpy.ops.preferences.addon_enable(module="io_scene_fbx")
    build = json.load(open(os.path.join(BUILD, "hobie16_sockets.json")))
    report = json.load(open(os.path.join(BUILD, "hobie16_report.json")))
    S = sockets(build)
    O = bpy.data.objects
    meshes = sorted(o.name for o in O if o.type == "MESH" and "light_of" not in o)
    rules = {k: v for k, v in G["objects"].items() if k != "note"}
    unplaced = [n for n in meshes if n not in rules]
    if unplaced:
        raise SystemExit(f"build objects game_hobie16.json doesn't place: {unplaced}")
    pieces, counts = {}, {}
    for name in meshes:
        got, counts[name] = split_by_rules(name, rules[name])
        for part, ob in got.items():
            pieces.setdefault(part, []).append(ob)
    origins, tris, slots, done, meas = {}, {}, {}, [], {}
    for name, part in G["parts"].items():
        obs = pieces.get(name, [])
        if not obs:
            raise SystemExit(f"{name}: no pieces of the build go in it")
        for ob in obs:
            game_slots(ob, part.get("materials", {}))
        pv = part["pivot"]
        pv = Vector(pv) if isinstance(pv, list) else S[pv][1]
        ob = join_part(name, obs, pv)
        tris[name] = tri_count(ob)
        if "max_tris" in part and tris[name] > part["max_tris"]:
            raise SystemExit(f"{name}: {tris[name]} triangles, over its {part['max_tris']} (not Nanite)")
        bpy.context.view_layer.update()
        if name == f"SM_{TAG}_Hull":
            t, sl = body_tris(ob)
            canoe = t[np.array([s in CANOE for s in sl])]
            vol, mom = volume_below(canoe)
            cb = mom / vol          # (the body frame's Y flip turns the winding over: the sign goes with both sums)
            vol = abs(vol)
            pts = canoe.reshape(-1, 3)
            meas.update({"loa": float(np.ptp(pts[:, 0])), "beam": float(np.ptp(pts[:, 1])), "hull_bottom": float(pts[:, 2].min()),
                         "canoe_volume_m3": round(vol, 4), "cb": [round(float(v), 3) for v in cb]})
        if name == f"SM_{TAG}_RudderBlade":
            meas["blade_tip"] = float(body_tris(ob)[0].reshape(-1, 3)[:, 2].min())
        origins[name] = pv
        slots[name] = export_part(ob, part.get("keep", ()))
        done.append(name)
    socks = {n: (o, p) for n, (o, p) in S.items() if o in done}
    meta = {"sockets": {n: cm(p) for n, (o, p) in socks.items()},
            "owner": {n: o for n, (o, p) in socks.items()},
            "origins": {n: cm(p) for n, p in origins.items()},
            "measures": dict(meas, tris=tris, slots=slots, pieces={n: dict(c) for n, c in counts.items()}, build_report=report),
            "live": {"standing rigging": "FRigLine from the sockets (forestay, a shroud a side, the trapezes)",
                     "ropes": "the jib sheets and mainsheet from the sockets", "sails": "FSailCloth from the physics strips"},
            "left_out": G["left_out"]}
    with open(os.path.join(OUT, f"{TAG}_sockets.json"), "w") as f:
        json.dump(meta, f, indent=1)
    for n, c in counts.items():
        print(f"Hobie16Hero: {n}: " + ", ".join(f"{k} {v}" for k, v in sorted(c.items())))
    print(f"Hobie16Hero: LOA {meas['loa']:.3f} beam {meas['beam']:.3f} hull bottom {meas['hull_bottom']:.3f} blade tip "
          f"{meas['blade_tip']:.3f}; canoe {meas['canoe_volume_m3']:.4f} m^3 at ({meas['cb'][0]:.3f}, {meas['cb'][1]:.3f}, "
          f"{meas['cb'][2]:.3f}) (build {report.get('canoe_volume_m3')}); tris {tris}; {len(socks)} sockets")


main()

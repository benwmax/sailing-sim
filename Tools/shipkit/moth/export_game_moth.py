"""The moth's game parts (slice 9, docs/moth-13): her build cut into the parts the game hangs her on, each with its light twin.

    python -I Tools/shipkit/moth/export_game_moth.py -- <build dir> <out dir>      (a Python with the bpy module)
    blender -b --factory-startup -noaudio -P Tools/shipkit/moth/export_game_moth.py -- <build dir> <out dir>

Reads <build dir>/moth.blend after light_moth.py has added the twins (and its light.json), and <build dir>/Moth_sockets.json
(build_moth.py). Writes <out>/SM_Moth_<Part>.fbx and SM_Moth_<Part>_Light.fbx for each part of game_moth.json, and
<out>/Moth_sockets.json in scripts/import_boats.py's form: sockets in cm in the body frame, each one's part, the parts'
origins and Nanite flags, and each twin's switch size (the smallest of its objects' ue_screen_size in light.json, so
every piece of it holds the pixel). Each part is joined, moved to its pivot, given box-projected UVs (the boat library's
tangent frame) and its slots folded into the packs (Tools/blender/boat_packs.py). <out> is normally Artifacts/models;
`import_boats.py moth` imports it to /Game/Boats/Moth.

Checks, each stopping the export: every material has a game slot; every socket the parts need is there; the mast (not
Nanite, bent by M_BoatMast) is under its triangle cap; every part has its twin. Her canoe as exported (the Topsides
triangles below the design waterline), length, beam and draft are printed beside the build's hydrostatics. Prints lines
starting "MothGame:" for the scripts' logs.
Frames: the body frame (X forward, Y starboard, Z up, metres, origin on the design waterline) is the physics'; Blender's
has Y to port (build_moth.py's frame).
"""
import json
import os
import sys

import bpy
import bmesh
import numpy as np
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "Tools", "blender"))
from boat_packs import pack_slots  # noqa: E402 (pc/boat-slots)

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
if len(ARGS) < 2:
    raise SystemExit(__doc__)
BUILD, OUT = ARGS[0], ARGS[1]
DRY = "--dry" in ARGS
os.makedirs(OUT, exist_ok=True)
G = json.load(open(os.path.join(HERE, "game_moth.json")))
TAG = "Moth"


def B(p):
    """Body frame to Blender (and back: the same flip)."""
    return Vector((p[0], -p[1], p[2]))


def cm(p):
    return [round(float(v) * 100.0, 2) for v in p]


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
    """The volume a surface closed below the waterline holds under z = 0, and its moment (triangles clipped at the plane:
    the plane's own cap adds nothing, since z = 0 on it)."""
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


def show(ob):
    if ob.name not in bpy.context.view_layer.objects:
        bpy.context.scene.collection.objects.link(ob)
    ob.hide_set(False)
    ob.hide_viewport = False
    ob.hide_select = False
    ob.hide_render = False


def slot_material(name):
    return bpy.data.materials.get(name) or bpy.data.materials.new(name)


def game_slots(ob):
    """Each of the object's slots to its game slot (game_moth.json "materials"); stops on one without."""
    me = ob.data
    missing = []
    for i, m in enumerate(me.materials):
        src = m.name.split(".")[0] if m else ""
        tgt = G["materials"].get(src)
        if tgt is None or src == "note":
            missing.append(src)
            continue
        me.materials[i] = slot_material(tgt)
    if missing:
        raise SystemExit(f"{ob.name}: no game slot for {sorted(set(missing))} (game_moth.json materials)")


def loose_parts(ob):
    """The object's loose parts as lists of vertex indices."""
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bm.verts.ensure_lookup_table()
    seen, parts = set(), []
    for v in bm.verts:
        if v.index in seen:
            continue
        stack, comp = [v], []
        seen.add(v.index)
        while stack:
            a = stack.pop()
            comp.append(a.index)
            for e in a.link_edges:
                b = e.other_vert(a)
                if b.index not in seen:
                    seen.add(b.index)
                    stack.append(b)
        parts.append(comp)
    bm.free()
    return parts


def seg_dist(c, a, b):
    """Distance from c to the segment a-b, and how far along it (0..1) the nearest point is."""
    ab = b - a
    t = float(np.clip(np.dot(c - a, ab) / max(np.dot(ab, ab), 1e-12), 0.0, 1.0))
    return float(np.linalg.norm(c - (a + t * ab))), t


def split_object(name, lines, base=None):
    """Splits `name` (a detailed object or its twin) into <name>:<line> for each line of game_moth.json's split (its loose
    pieces whose centre is nearest that line, within its reach, past `above_m` of its start) and <name>:hull (the rest).
    Returns {side: object or None}."""
    ob = bpy.data.objects[name]
    show(ob)
    W = np.array(ob.matrix_world)
    co = np.array([v.co for v in ob.data.vertices])
    co = co @ W[:3, :3].T + W[:3, 3]
    co[:, 1] *= -1.0                                   # (body frame, as the sockets)
    side_of = np.full(len(co), "hull", dtype=object)
    for comp in loose_parts(ob):
        c = co[comp].mean(axis=0)
        best, bd = "hull", 1e9
        for ln, (a, b, rule) in lines.items():
            if "objects" in rule and (base or name) not in rule["objects"]:
                continue                               # (a line kept to some objects: the rudder's to its head)
            d, t = seg_dist(c, a, b)
            if d <= rule["within_m"] and t * np.linalg.norm(b - a) >= rule["above_m"] and d < bd:
                best, bd = rule.get("side", ln), d
        side_of[comp] = best
    out = {}
    for side in ["hull"] + list(dict.fromkeys(r.get("side", ln) for ln, (_, _, r) in lines.items()
                                              if "objects" not in r or (base or name) in r["objects"])):
        keep = side_of == side
        if not keep.any():
            out[side] = None
            continue
        cp = ob.copy()
        cp.data = ob.data.copy()
        cp.name = f"{name}:{side}"
        bpy.context.scene.collection.objects.link(cp)
        bm = bmesh.new()
        bm.from_mesh(cp.data)
        bm.verts.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=[bm.verts[i] for i in np.nonzero(~keep)[0]], context="VERTS")
        bm.to_mesh(cp.data)
        bm.free()
        for k, v in ob.items():
            cp[k] = v
        out[side] = cp
    bpy.data.objects.remove(ob, do_unlink=True)
    return out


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
    if DRY:
        return slots
    loc = ob.location.copy()
    ob.location = (0, 0, 0)
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, ob.name + ".fbx"), use_selection=True, axis_forward="X",
                             axis_up="Z", apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS",
                             mesh_smooth_type="FACE", use_mesh_modifiers=True, add_leaf_bones=False, bake_space_transform=True)
    ob.location = loc
    return slots


def tri_count(ob):
    return sum(len(p.vertices) - 2 for p in ob.data.polygons)


def sockets():
    """The build's sockets (Moth_sockets.json: cm, body frame) in metres, each given its part (game_moth.json
    socket_parts; the rest are the hull's)."""
    raw = json.load(open(os.path.join(BUILD, "Moth_sockets.json")))["sockets"]
    owner = {}
    for part, names in G["socket_parts"].items():
        if part != "note":
            for n in names:
                owner[n] = part
    S = {n: (owner.get(n, f"SM_{TAG}_Hull"), Vector(p) / 100.0) for n, p in raw.items()}
    missing = [n for n in G["required_sockets"]["names"] if n not in S]
    if missing:
        raise SystemExit(f"sockets the game parts need are missing from Moth_sockets.json: {missing}")
    return S


def main():
    bpy.ops.wm.open_mainfile(filepath=os.path.join(BUILD, "moth.blend"))
    if not DRY and not hasattr(bpy.ops.export_scene, "fbx"):
        bpy.ops.preferences.addon_enable(module="io_scene_fbx")
    light = json.load(open(os.path.join(BUILD, "light.json")))
    if not light.get("ok"):
        raise SystemExit(f"light.json is not ok (failing {light.get('failing')}): run light_moth.py again")
    hydro = json.load(open(os.path.join(BUILD, "moth_report.json"))) if os.path.exists(os.path.join(BUILD, "moth_report.json")) else {}
    S = sockets()
    O = bpy.data.objects
    twin_of = {o["light_of"]: o.name for o in O if o.type == "MESH" and o.get("light_of")}

    # Split the shared fittings, and their twins the same way.
    lines = {ln: (np.array(S[r["from"]][1]), np.array(S[r["to"]][1]), r) for ln, r in G["split"]["lines"].items()}
    screen = {k: v.get("ue_screen_size") for k, v in light["parts"].items()}
    for name in G["split"]["objects"]:
        tw = twin_of.get(name)
        for side, cp in split_object(name, lines).items():
            if cp is not None:
                screen[cp.name] = screen.get(name)
        if tw:
            for side, cp in split_object(tw, lines, base=name).items():
                if cp is not None:
                    twin_of[f"{name}:{side}"] = cp.name

    used = {n for part in G["parts"].values() for n in part["objects"]}
    lost = [o.name for o in O if ":" in o.name and o.get("light_of") is None and o.name not in used]
    if lost:
        raise SystemExit(f"split pieces no part takes (game_moth.json parts): {lost}")

    meta = {"parts": {}, "sockets": {}, "owner": {}, "origins": {}, "light": {}}
    tris, light_tris, slots, absent_all = {}, {}, {}, {}
    canoe = None
    for name, part in G["parts"].items():
        names = [n for n in part["objects"] if n in O]
        absent = [n for n in part["objects"] if n not in O]
        if absent:
            absent_all[name] = absent              # (a split side with no pieces: nothing of that object rides this part)
        if not names:
            raise SystemExit(f"{name}: none of its objects are in the build")
        twins = [twin_of.get(n) for n in names]
        if None in twins:
            raise SystemExit(f"{name}: no light twin for {[n for n, t in zip(names, twins) if t is None]} (light_moth.py)")
        sizes = [screen.get(n) for n in names]
        pv = part["pivot"]
        pv = Vector(pv) if isinstance(pv, list) else S[pv][1]
        for n in names + twins:
            game_slots(O[n])
        lt_ob = join_part(name + "_Light", [O[t] for t in twins], pv)
        light_tris[name] = tri_count(lt_ob)
        export_part(lt_ob, part.get("keep", ()))
        ob = join_part(name, [O[n] for n in names], pv)
        tris[name] = tri_count(ob)
        if "max_tris" in part and tris[name] > part["max_tris"]:
            raise SystemExit(f"{name}: {tris[name]} triangles, over its {part['max_tris']} (not Nanite)")
        if name == f"SM_{TAG}_Hull":
            bpy.context.view_layer.update()
            t, sl = body_tris(ob)
            hull = t[np.array([s == "Topsides" for s in sl])]
            vol, mom = volume_below(hull)
            cb = mom / vol           # (the body frame's Y flip turns the winding over: the sign goes with both sums)
            canoe = {"loa": round(float(np.ptp(hull[:, :, 0])), 4), "beam": round(float(np.ptp(hull[:, :, 1])), 4),
                     "draft": round(float(-hull[:, :, 2].min()), 4), "canoe_volume_m3": round(abs(vol), 4),
                     "cb": [round(float(v), 3) for v in cb]}
        slots[name] = export_part(ob, part.get("keep", ()))
        meta["origins"][name] = cm(pv)
        meta["parts"][name] = {"nanite": part.get("nanite", True), "slot_map": G.get("slot_map_on_import", {}).get(name, {}),
                               "objects": names}
        meta["light"][name] = {"mesh": name + "_Light", "screen_size": round(min(s for s in sizes if s is not None), 4),
                               "tris": light_tris[name]}
    for n, (part, p) in S.items():
        meta["sockets"][n] = cm(p)
        meta["owner"][n] = part
    meta["measures"] = {"canoe": canoe, "tris": tris, "light_tris": light_tris, "slots": slots, "build_hydrostatics": hydro,
                        "split_sides_empty": absent_all}
    meta["left_out"] = G["left_out"]
    if not DRY:
        with open(os.path.join(OUT, f"{TAG}_sockets.json"), "w") as f:
            json.dump(meta, f, indent=1)
    total, ltotal = sum(tris.values()), sum(light_tris.values())
    print(f"MothGame: {len(tris)} parts, {total:,} triangles, twins {ltotal:,} ({100.0 * ltotal / total:.1f}%); "
          f"{len(meta['sockets'])} sockets; canoe {canoe}")
    for name in tris:
        print(f"MothGame:   {name:20s} {tris[name]:7,d}  twin {light_tris[name]:6,d}  switch {meta['light'][name]['screen_size']}")
    if absent_all:
        print(f"MothGame: split sides with nothing on them: {absent_all}")


main()

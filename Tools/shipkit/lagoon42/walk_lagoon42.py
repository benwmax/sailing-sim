"""Bakes the Lagoon 42's walk map (docs/ship-walk/, her rebuild's slice 9: docs/lagoon42-10): where you can stand on her
decks, in her cockpit and saloon and in her hulls below, and the ways between them.

The game walks the player about a boat in her own frame (Sailing::FShipWalker, Source/SailingPhysics/Public/ShipWalk.h)
with no physics collision, on a baked map. This is Bluebonnet's bake (Tools/shipkit/jclass/walk_bluebonnet.py: the same
rays, wall test, stand mask and file, imported from it) for the cat, whose 'decks' are:

* Deck: the hulls' decks, the foredeck and the trampolines (the first upward face of those objects), less what is
  inside the saloon's walls (the ledges over the hulls there are furniture's backs, not a deck);
* Saloon: the saloon's floor, the cockpit's sole and the sugar scoops' landings, all at the cockpit's level (an upward
  face within 8 cm of it);
* Below: the hulls' floors (within 8 cm of interior_lagoon42.json hull.sole_z).

The ways (WAYS): the stairs down into each hull from the saloon's aft corners, and the moulded step from each landing
up to its side deck. The raised helm is not walked: under the roof it has 1.1 m of headroom except through the helm's
opening, which the seat fills, so its seat is reached from the helm view. The Helm spot is on the cockpit's sole at the
foot of the helm's steps, facing forward. Lamp spots (file version 3) at the saloon's and the hulls' ceiling lights.

    python -I Tools/shipkit/lagoon42/walk_lagoon42.py <build dir with lagoon42.blend> <out .walk> [--summary <json>]

Writes the game's map (FWalkMap::Parse's format, version 3), for Content/TerrainData/Ships/Lagoon42.walk when slice 13
imports her: until her meshes are in the game the map would not match the boat it walks. Needs Blender's Python (the
bpy module).
"""

import importlib.util
import json
import math
import os
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
JC = os.path.join(os.path.dirname(HERE), "jclass")
sys.path.insert(0, JC)
_spec = importlib.util.spec_from_file_location("walk_bluebonnet", os.path.join(JC, "walk_bluebonnet.py"))
W = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(W)

import interior_lagoon42 as I  # noqa: E402
import saloon_lagoon42 as S  # noqa: E402
import hull_lagoon42 as H  # noqa: E402

CELL = W.CELL
SOLE = I.SOLE_Z
BELOW = I.HU["sole_z"]
DECK_OBJECTS = ["L42_Deck", "L42_Bridgedeck", "L42_Trampolines"]
DECKS = [
    {"name": "Deck", "objects": DECK_OBJECTS, "also": []},
    {"name": "Saloon", "rooms": True, "sole": SOLE, "also": []},
    {"name": "Below", "rooms": True, "sole": BELOW, "also": []},
]

_st = I.ST
_top_x = (_st["landing_x"][0] + _st["landing_x"][1]) / 2
_foot_x = I.stair_foot_x() + 0.3
_hw = json.load(open(os.path.join(HERE, "hardware_lagoon42.json")))["steps"]
_step_y = H.HULL_Y + sum(_hw["y_off"]) / 2
# (name, kind 0 ladder / 1 steps, upper, lower, top x, y, foot x, y), body frame; the ends are moved to the nearest
# place a body fits, away from the way.
WAYS = [
    ("Stairs_S", 1, "Saloon", "Below", _top_x, 2.3, _foot_x, 2.45),
    ("Stairs_P", 1, "Saloon", "Below", _top_x, -2.3, _foot_x, -2.45),
    ("SideDeck_S", 1, "Deck", "Saloon", H.SCOOP_END + 0.25, _step_y, H.SCOOP_END - 0.6, _step_y),
    ("SideDeck_P", 1, "Deck", "Saloon", H.SCOOP_END + 0.25, -_step_y, H.SCOOP_END - 0.6, -_step_y),
]
HELM = {"deck": "Saloon", "x": -2.6, "y": -0.4, "yaw": 0.0}
LAMPS = [(x, y, S.ceiling_z(y) - 0.02) for x, y in I.LIGHTS]       # the downlights interior_lagoon42 draws
LAMP_BELOW = [(x, s * H.HULL_Y, H.sheer_z(x) - 0.04) for s in (1, -1) for x in (-3.2, -1.0, 0.6, 2.9)]


WALK_SKIP = ["L42_Wires"]


def load(build):
    import bpy
    bpy.ops.wm.open_mainfile(filepath=os.path.join(build, "lagoon42.blend"))
    # what is drawn at her mooring (the sails furled, the bag zipped, the ladder up): shown objects only
    for ob in bpy.data.objects:
        if ob.type == 'MESH':
            ob.hide_render = ob.get("shown", True) is False
    # the shrouds lean in over the side decks from their chainplates: a sailor goes round them, a hand on the wire
    # (Bluebonnet's bake leaves her runners out the same way), so the wires are left out of the rays
    for name in WALK_SKIP:
        if name in bpy.data.objects:
            bpy.data.objects[name].hide_render = True
    return bpy


def inside_saloon(X, Y):
    """Whether each plan point is inside the saloon's walls (S.saloon_plan()'s loop)."""
    loop = [(x, y) for x, y, _ in S.saloon_plan()]
    inside = np.zeros_like(X, dtype=bool)
    n = len(loop)
    for k in range(n):
        x0, y0 = loop[k]
        x1, y1 = loop[(k + 1) % n]
        cross = ((y0 > Y) != (y1 > Y))
        with np.errstate(divide='ignore', invalid='ignore'):
            xi = x0 + (Y - y0) * (x1 - x0) / (y1 - y0)
        inside ^= cross & (X < xi)
    return inside


def main(argv, *, stair_half_width=.4):
    if len(argv) < 2:
        print(__doc__)
        return 2
    build, out = argv[0], argv[1]
    summary_path = argv[argv.index("--summary") + 1] if "--summary" in argv else None
    t0 = time.time()
    bpy = load(build)
    V, P, owner, names = W.gather(bpy)
    print(f"{len(names)} objects, {len(P)} triangles")
    sel = np.isin(owner, [names.index(n) for n in ("L42_Hull",)])
    pts = V[np.unique(P[sel])]
    x0, x1 = math.floor(pts[:, 0].min() / CELL) * CELL - 0.5, math.ceil(pts[:, 0].max() / CELL) * CELL + 0.5
    y1 = math.ceil(np.abs(pts[:, 1]).max() / CELL) * CELL + 0.5
    xs = np.round(np.arange(x0, x1 + CELL / 2, CELL), 4)
    ys = np.round(np.arange(-y1, y1 + CELL / 2, CELL), 4)
    z_top = S.ROOF["top_z"] + 0.5      # under the boom: the roof is not walked
    z_bottom = BELOW - 0.5
    print(f"grid {len(xs)} x {len(ys)} at {CELL} m, x {xs[0]}..{xs[-1]}, y +-{y1}; shooting...")
    hits, tree = W.shoot(V, P, xs, ys, z_top, z_bottom)
    print(f"  {sum(len(c) for r in hits for c in r)} hits, {time.time() - t0:.0f} s")
    X, Y = np.meshgrid(xs, ys)
    in_saloon = inside_saloon(X, Y)
    baked = []
    for d in DECKS:
        rooms = {"all": {"x": [-99.0, 99.0], "sole": d["sole"]}} if d.get("rooms") else {}
        floor, over = W.bake_deck(d, hits, owner, names, xs, ys, rooms)
        if d["name"] == "Deck":
            floor[in_saloon] = np.nan
            over[in_saloon] = np.inf
        thin = W.walls(tree, floor, xs, ys)
        floor, over = W.quantize(floor, over)
        stand = W.stand_mask(floor, over)
        baked.append({"name": d["name"], "floor": floor, "over": over, "stand": stand, "also": d["also"]})
        print(f"  {d['name']}: floor {np.isfinite(floor).sum() * CELL * CELL:.1f} m2, stand {stand.sum() * CELL * CELL:.1f} m2"
              f" ({thin} cells under thin walls)")
    if summary_path:   # the decks' plans first, so a way that finds no room can be looked into
        np.savez_compressed(os.path.splitext(summary_path)[0] + ".npz", xs=xs, ys=ys,
                            **{f"{b['name']}_{k}": b[k] for b in baked for k in ("floor", "over", "stand")})
    order = [b["name"] for b in baked]
    for b in baked:
        b["also_mask"] = sum(1 << order.index(a) for a in b.pop("also"))
    links = []
    for name, kind, up, low, tx, ty, fx, fy in WAYS:
        U, L = baked[order.index(up)], baked[order.index(low)]
        d = np.array([tx - fx, ty - fy])
        d /= np.linalg.norm(d)
        top = W.nearest_stand(U["stand"], U["floor"], xs, ys, tx, ty, d)
        foot = W.nearest_stand(L["stand"], L["floor"], xs, ys, fx, fy, -d)
        if top is None or foot is None:
            raise SystemExit(f"way {name}: no room at its {'top' if top is None else 'foot'}")
        links.append({"name": name, "kind": kind, "half_width": stair_half_width if low == "Below" else .4, "upper": order.index(up), "lower": order.index(low),
                      "top": [float(v) for v in top], "foot": [float(v) for v in foot]})
        print(f"  {name}: {up} ({top[0]:.2f}, {top[1]:.2f}, {top[2]:.2f}) to {low} ({foot[0]:.2f}, {foot[1]:.2f}, {foot[2]:.2f})")
    Hd = baked[order.index(HELM["deck"])]
    at = W.nearest_stand(Hd["stand"], Hd["floor"], xs, ys, HELM["x"], HELM["y"], np.array([0.0, 1.0]))
    if at is None:
        raise SystemExit("no room for the Helm spot")
    spots = [{"name": "Helm", "deck": order.index(HELM["deck"]), "x": float(at[0]), "y": float(at[1]), "yaw": HELM["yaw"]}]
    print(f"  spot Helm: {HELM['deck']} ({at[0]:.2f}, {at[1]:.2f}, {at[2]:.2f})")
    for deck, lamps in (("Saloon", LAMPS), ("Below", LAMP_BELOW)):
        for x, y, z in lamps:
            spots.append({"name": "Lamp", "deck": order.index(deck), "x": float(x), "y": float(y), "z": float(z)})
    size = W.write(out, baked, links, xs, ys, spots)
    print(f"wrote {out}: {size} bytes, {time.time() - t0:.0f} s")
    if summary_path:
        summary = {
            "cell_m": CELL, "x_m": [float(xs[0]), float(xs[-1])], "y_m": [float(ys[0]), float(ys[-1])],
            "decks": [{"name": b["name"], "floor_m2": round(float(np.isfinite(b["floor"]).sum()) * CELL * CELL, 1),
                       "stand_m2": round(float(b["stand"].sum()) * CELL * CELL, 1),
                       "least_headroom_m": round(float(np.nanmin(np.where(b["stand"], b["over"] - b["floor"], np.nan))), 3)}
                      for b in baked],
            "ways": links, "spots": spots,
        }
        with open(summary_path, "w") as fh:
            json.dump(summary, fh, indent=1)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

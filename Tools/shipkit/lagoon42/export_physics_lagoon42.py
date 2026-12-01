"""The Lagoon 42 rebuild's hull sections for the physics (slice 12): the maxi's sections.json format, one hull.

The physics floats her on FHullShape; a hull given as stations (FHullShape::Stations, as the maxi's
Tools/boats/maxi/sections.json -> MaxiHullData.inl) floats, heels and drags on the model's own shape, which is what
CLAUDE.md asks for below the waterline. This writes one hull's stations, from the transom to the stem, each a half
section about the hull's own centreline (the hulls are mirrored about it and set hull_center_y either side of the
boat's), from the keel (y 0) up the canoe body, through the knuckle, to the shell's top on the outboard side.

    python3 -I export_physics_lagoon42.py <out.json> [--stations 61] [--points 25]

Frame: the game's body frame (X forward, Y starboard, Z up, metres), origin amidships on the game's waterline; the
canoe depth is solved as build_lagoon42.py solves it (the game's 15.5 m^3 less the appendages' volume).
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import hull_lagoon42 as H  # noqa: E402


def half_wl(x):
    """One hull's half-breadth on the waterline (z 0) at station x; 0 where the keel is above it."""
    if H.keel_z(x) >= 0:
        return 0.0
    prev = H.section(x, 0.0)
    for k in range(1, 801):
        cur = H.section(x, k / 800)
        if prev[1] < 0 <= cur[1]:
            t = -prev[1] / (cur[1] - prev[1])
            return prev[0] + (cur[0] - prev[0]) * t
        prev = cur
    return 0.0


def station_xs(n):
    """n stations from the transom to the stem, closer together at both ends (as hull_lagoon42.stations, without
    the scoop's paired risers: the physics wants the canoe body, and the scoop is above the water)."""
    out = []
    for i in range(n):
        t = i / (n - 1)
        t = 0.5 * (0.5 - 0.5 * math.cos(math.pi * t)) + 0.5 * t
        out.append(H.TRANSOM_X + (H.STEM_X - H.TRANSOM_X) * t)
    return out


def girths(m):
    """m girth fractions: bunched toward the keel below the knuckle, even above it, the knuckle exactly on one."""
    mb = round((m - 1) * 0.65)
    below = [H.KNUCKLE_F * (k / mb) ** 1.6 for k in range(mb + 1)]
    above = [H.KNUCKLE_F + (1 - H.KNUCKLE_F) * k / (m - 1 - mb) for k in range(1, m - mb)]
    return below + above


def main(argv):
    out = argv[0]
    n = int(argv[argv.index("--stations") + 1]) if "--stations" in argv else 61
    m = int(argv[argv.index("--points") + 1]) if "--points" in argv else 25
    depth = H.solve_depth()
    hs = H.hydrostatics()
    stations = []
    for x in station_xs(n):
        pts = [H.section(x, f) for f in girths(m)]
        stations.append({"x": round(x, 4),
                         "half_section": [[round(y, 4), round(z, 4)] for y, z in pts],
                         "sheer": round(pts[-1][1], 4),
                         "half_wl": round(half_wl(x), 4)})
    doc = {"tag": "Lagoon42",
           "frame": "metres, X forward, Y starboard, Z up, origin on the game's waterline amidships; one hull, "
                    "half sections about its own centreline (outboard side), mirrored and set hull_center_y either "
                    "side of the boat's",
           "hull_center_y": H.HULL_Y,
           "canoe_depth_m": round(depth, 4),
           "hydrostatics": {"volume_both_hulls_m3": round(hs["volume_m3"], 4),
                            "appendage_volume_m3": H.BOT["appendage_volume_m3"],
                            "cb_x": round(hs["cb"][0], 4), "cb_z": round(hs["cb"][2], 4),
                            "lwl_m": round(hs["lwl"], 4), "waterline_x": [round(v, 4) for v in hs["waterline_x"]],
                            "beam_wl_one_hull_m": round(hs["beam_wl_one_hull"], 4)},
           "stations": stations}
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, "w") as fh:
        json.dump(doc, fh, indent=1)
    print(f"{out}: {n} stations x {m} points, canoe depth {depth:.4f} m, both hulls {hs['volume_m3']:.4f} m^3 "
          f"+ appendages {H.BOT['appendage_volume_m3']:.3f}, CB x {hs['cb'][0]:.4f} z {hs['cb'][2]:.4f}, "
          f"LWL {hs['lwl']:.3f}, one hull's WL beam {hs['beam_wl_one_hull']:.3f}")


if __name__ == "__main__":
    main(sys.argv[1:])

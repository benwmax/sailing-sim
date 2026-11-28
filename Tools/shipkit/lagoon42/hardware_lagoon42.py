"""The Lagoon 42's deck hardware from hardware_lagoon42.json, her rebuild's slice 8 (docs/lagoon42-9): pure geometry, no
Blender. Parts are rig_lagoon42's kinds (rings, cyl, torus, box, kit); build_lagoon42.py meshes them as these objects:

  L42_Rails             the guard rails: stanchions, guard wires, bow pulpits; the roof's grab rails
  L42_Coamings          the caps on the quarters' walls
  L42_DeckGear          mooring cleats, deck fills, the quarter winches and the clutch, the Code 0's padeye, the steps up
                        from the landings, the cockpit's drains and locker lids
  L42_Anchor            the windlass, the chain along the centre beam, the bow roller and the stowed anchor
  L42_Davits            the tender's davit arms under the hard top's aft end, their tackles and cleats
  L42_DeckLines         the jib's furling line led aft to the starboard quarter winch, and the quarters' rope bags
  L42_SwimLadder_Stowed / L42_SwimLadder_Down   the starboard scoop's ladder folded on the platform / hanging into the
                        water (hidden: shown=False)

The Code 0's sheet (sails_lagoon42.py) turns through its block on the port coaming to the port quarter winch: code0_lead()
gives it the block's place, the winch and the bag.

    python3 -I hardware_lagoon42.py      prints the layout and its clearance checks, writes nothing

Frame: the game's body frame (X forward, Y starboard, Z up, metres), origin amidships on the game's waterline.
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bridgedeck_lagoon42 as B  # noqa: E402
import hull_lagoon42 as H  # noqa: E402
import rig_lagoon42 as R  # noqa: E402
import saloon_lagoon42 as S  # noqa: E402
from rig_lagoon42 import add, sub, mul, dot, cross, norm, unit, lerp, ring, circle, rrect, tube, kit  # noqa: E402

HW = json.load(open(os.path.join(HERE, "hardware_lagoon42.json")))
COCKPIT = json.load(open(os.path.join(HERE, "cockpit_lagoon42.json")))
TAU = 2 * math.pi
OBJECTS = {"rails": "L42_Rails", "coaming": "L42_Coamings", "gear": "L42_DeckGear", "anchor": "L42_Anchor",
           "davits": "L42_Davits", "lines": "L42_DeckLines", "ladder_up": "L42_SwimLadder_Stowed",
           "ladder_down": "L42_SwimLadder_Down"}
HIDDEN = ("L42_SwimLadder_Down",)
SOLE_Z = COCKPIT["sole"]["z"]
RISER_X = H.SCOOP_END                       # the landing's riser up to the side deck
STANCHION_H = HW["rails"]["height"]


def obj(p, o):
    p["obj"] = o
    return p


def rope(points, r, o="lines", mat="Rope", sides=8):
    return {"kind": "rings", "rings": tube(points, r, sides), "mat": mat, "smooth": True, "obj": o}


def cyl(a, b, r, mat, o, seg=12):
    return {"kind": "cyl", "a": a, "b": b, "radius": r, "mat": mat, "segments": seg, "obj": o}


def torus(c, axis, Rr, r, o, mat="Stainless", n=16, m=6):
    return {"kind": "torus", "centre": c, "axis": unit(axis), "R": Rr, "r": r, "mat": mat, "n": n, "m": m, "obj": o}


def plate(c, u, v, w, size, mat, o, rnd=0.004, smooth=False):
    """A rounded box centred at c: size[0] along u, size[1] along v (its rounded outline), size[2] along w."""
    prof = rrect(size[0], size[1], min(rnd, size[0] / 2 - 1e-4, size[1] / 2 - 1e-4))
    return {"kind": "rings", "mat": mat, "smooth": smooth, "obj": o,
            "rings": [[add(c, add(add(mul(w, z), mul(u, a)), mul(v, b))) for a, b in prof] for z in (-size[2] / 2, size[2] / 2)]}


# ---- where things stand ----

def hull_cy(s):
    return s * H.HULL_Y


def edge_y(x, s):
    """The outboard sheer's y at x on hull side s (1 starboard, -1 port)."""
    return s * (H.HULL_Y + H.half_beam(x))


def deck_at(x, y):
    """A hull's deck height at (x, y) (forward of the landing's riser)."""
    cy = math.copysign(H.HULL_Y, y)
    return S.deck_z(x, max(-1.0, min(1.0, (y - cy) / H.half_beam(x))))


def wall_top(x, s):
    """The quarter's outboard wall's top aft of the riser: (y, z) of the shell's outboard top edge."""
    yh, z = H.section(x, 1.0, 1)
    return s * (H.HULL_Y + yh), z


def coaming_top(x, s):
    """The middle of the coaming's top at x: over the wall, the cap's width in from its outer edge less 8 mm."""
    c = HW["coaming"]
    y, z = wall_top(x, s)
    return (x, y - s * (c["width"] / 2 - 0.008), z - 0.004 + c["height"])


# ---- the guard rails ----

def stanchion_foot(x, s):
    y = edge_y(x, s) - s * HW["rails"]["inset"]
    return (x, y, deck_at(x, y))


def stanchion_eyes(foot):
    h = STANCHION_H
    return add(foot, (0, 0, h - 0.008)), add(foot, (0, 0, h * 0.52))


def stanchions(s):
    """The stanchions' feet from forward aft, the aft post last."""
    return [stanchion_foot(x, s) for x in HW["rails"]["stanchion_x"] + [HW["rails"]["aft_post_x"]]]


def pulpit_feet(s):
    """The bow pulpit's feet (out_aft, out_fwd, stem, in) on the deck of hull side s."""
    bp, inset = HW["bow_pulpit"], HW["rails"]["inset"]
    lx = bp["legs_x"]
    cy = hull_cy(s)
    out = []
    for key, side in (("out_aft", 1), ("out_fwd", 1), ("stem", 0), ("in", -1)):
        x = lx[key]
        y = cy + s * side * max(H.half_beam(x) - inset, 0.0) if side else cy
        out.append((x, y, deck_at(x, y)))
    return out


def catmull(pts, n=8):
    """A Catmull-Rom curve through pts, n points a span (ends repeated)."""
    P = [pts[0]] + list(pts) + [pts[-1]]
    out = []
    for i in range(1, len(P) - 2):
        p0, p1, p2, p3 = P[i - 1], P[i], P[i + 1], P[i + 2]
        for k in range(n):
            t = k / n
            out.append(tuple(0.5 * ((2 * p1[j]) + (-p0[j] + p2[j]) * t + (2 * p0[j] - 5 * p1[j] + 4 * p2[j] - p3[j]) * t * t
                                    + (-p0[j] + 3 * p1[j] - 3 * p2[j] + p3[j]) * t ** 3) for j in range(3)))
    out.append(P[-2])
    return out


def bend_down(top_path, foot, r_bend=0.07, n=6):
    """A rail's end turned down into its leg: the leg from foot up to r_bend under the rail's height, an arc, then the
    rail. top_path starts at the leg's top."""
    t0 = top_path[0]
    d = unit((top_path[1][0] - t0[0], top_path[1][1] - t0[1], 0.0))
    c = (foot[0] + d[0] * r_bend, foot[1] + d[1] * r_bend, t0[2] - r_bend)
    arc = [add(c, add(mul(d, -r_bend * math.cos(a)), (0, 0, r_bend * math.sin(a)))) for a in
           (0.5 * math.pi * k / n for k in range(n + 1))]
    return [foot] + arc + [p for p in top_path if dot(sub(p, t0), d) > r_bend + 0.01]


def foot_base(foot, o, r=0.022):
    """A cast round base under a rail's leg."""
    return {"kind": "rings", "mat": "Stainless", "smooth": True, "obj": o,
            "rings": [[add(foot, (rr * math.cos(a), rr * math.sin(a), z)) for a in (TAU * k / 16 for k in range(16))]
                      for z, rr in ((-0.003, r + 0.012), (0.004, r + 0.012), (0.008, r), (0.032, 0.0155))]}


def pulpit(s):
    """The bow pulpit of hull side s: its rail (as one tube from the out_aft foot round the stem to the in foot), the two
    middle legs, the outboard middle rail; and the guard wires' end eyes on its aft leg (top, mid)."""
    bp = HW["bow_pulpit"]
    r = bp["tube"] / 2
    fa, ff, fs, fi = pulpit_feet(s)
    ztop = max(f[2] for f in (fa, ff, fs, fi)) + bp["height"] - 0.02
    tops = [(f[0], f[1], ztop) for f in (fa, ff, fs, fi)]
    # the stem's top swings forward of its leg in a round nose
    nose = (fs[0] + 0.06, fs[1], ztop)
    path = catmull([tops[0], tops[1], nose, tops[3]], 10)
    # the forward run from out_aft to in, both ends turned down into their legs, joined at the path's middle
    mid_i = len(path)
    fwd_part = bend_down(path, fa)
    aft_part = bend_down(list(reversed(path)), fi)
    # trim both at the path's middle point so they meet in one tube
    pm = path[mid_i // 2]
    a_idx = min(range(len(fwd_part)), key=lambda k: norm(sub(fwd_part[k], pm)))
    b_idx = min(range(len(aft_part)), key=lambda k: norm(sub(aft_part[k], pm)))
    full = fwd_part[:a_idx + 1] + list(reversed(aft_part[:b_idx]))
    P = [{"kind": "rings", "rings": tube(full, r, 12), "mat": "Stainless", "smooth": True, "obj": "rails"}]
    for f in (ff, fs):
        top = min(full, key=lambda p: (p[0] - f[0]) ** 2 + (p[1] - f[1]) ** 2)
        P.append(rope([f, (f[0], f[1], top[2])], r, "rails", "Stainless", 12))
    for f in (fa, ff, fs, fi):
        P.append(foot_base(f, "rails"))
    zm = fa[2] + bp["mid"]
    mid = [(fa[0], fa[1], zm), (ff[0], ff[1], zm), (fs[0] + 0.01, fs[1] + s * 0.012, zm)]
    P.append(rope(catmull(mid, 6), r * 0.9, "rails", "Stainless", 10))
    eyes = (add(fa, (0, 0, ztop - fa[2] - 0.11)), add(fa, (0, 0, STANCHION_H * 0.52)))
    for e in eyes:
        P.append(torus(add(e, (-0.018, 0, 0)), (0, 1, 0), 0.01, 0.003, "rails", n=12))
    return P, eyes, ztop


def rails_parts():
    P = []
    for s in (1, -1):
        pp, eyes, _ = pulpit(s)
        P += pp
        feet = stanchions(s)
        for f in feet:
            P.append(kit("Stanchion", f, (1, 0, 0), (0, 0, 1), obj="rails", light=0.35))
        w = HW["rails"]["wire"] / 2
        for k, start in enumerate(eyes):
            pts = [add(start, (-0.028, 0, 0))] + [stanchion_eyes(f)[k] for f in feet]
            P.append(rope(pts, w, "rails", "Stainless", 6))
            # swaged ends: at the pulpit, and a lanyard's eye at the aft post
            a, b = pts[0], pts[1]
            P.append(cyl(a, lerp(a, b, 0.05 / norm(sub(b, a))), w * 2.2, "Stainless", "rails", 8))
            e = pts[-1]
            P.append(cyl(e, add(e, (0.06, 0, 0)), w * 2.2, "Stainless", "rails", 8))
    P += grab_rails()
    return P


def grab_rails():
    gr = HW["grab_rails"]
    P = []
    r = 0.0127
    for s in (1, -1):
        y = s * gr["y"]
        z = S.roof_top_z(y)
        x0, x1 = gr["x"]
        feet = [(x0 + (x1 - x0) * k / (gr["legs"] - 1), y, z) for k in range(gr["legs"])]
        top = [(x0 + (x1 - x0) * k / 20, y, z + gr["height"]) for k in range(21)]
        a = bend_down(top, feet[0], 0.035, 5)
        b = bend_down(list(reversed(top)), feet[-1], 0.035, 5)
        mid = top[10]
        ia = min(range(len(a)), key=lambda k: abs(a[k][0] - mid[0]) + (1 if a[k][2] < mid[2] - 1e-6 else 0))
        ib = min(range(len(b)), key=lambda k: abs(b[k][0] - mid[0]) + (1 if b[k][2] < mid[2] - 1e-6 else 0))
        path = a[:ia + 1] + list(reversed(b[:ib]))
        P.append({"kind": "rings", "rings": tube(path, r, 10), "mat": "Stainless", "smooth": True, "obj": "rails"})
        mf = feet[len(feet) // 2]
        P.append(rope([mf, (mf[0], mf[1], z + gr["height"])], r, "rails", "Stainless", 10))
        for f in feet:
            P.append(foot_base(f, "rails", 0.016))
    return P


# ---- the coamings ----

def coaming_parts():
    c = HW["coaming"]
    w, h = c["width"], c["height"]
    P = []
    xs = [c["from_x"] + (RISER_X + 0.02 - c["from_x"]) * k / 40 for k in range(41)]
    for s in (1, -1):
        rings = []
        for x in xs:
            y, z = wall_top(x, s)
            yc = y - s * (w / 2 - 0.008)
            prof = rrect(w, h + 0.008, 0.012)
            rings.append([(x, yc + a, z - 0.008 + (h + 0.008) / 2 + b) for a, b in prof])
        P.append({"kind": "rings", "rings": rings, "mat": "Topsides", "smooth": True, "obj": "coaming"})
    return P


# ---- the deck gear ----

def cleats():
    """The six mooring cleats: [(name, kit part, the horn's top)]."""
    cl = HW["cleats"]
    out = []
    for s, tag in ((1, "S"), (-1, "P")):
        cy = hull_cy(s)
        b = cl["bow"]
        p = (b["x"], cy + s * b["y_off"], deck_at(b["x"], cy))
        out.append(("Cleat_Bow_" + tag, p))
        m = cl["mid"]
        y = edge_y(m["x"], s) - s * m["in_from_edge"]
        out.append(("Cleat_Mid_" + tag, (m["x"], y, deck_at(m["x"], y))))
        st = cl["stern"]
        wy, _ = wall_top(st["x"], s)
        out.append(("Cleat_Stern_" + tag, (st["x"], wy - s * st["in_from_wall"], SOLE_Z)))
    k = int(cl["length"]) / 150.0
    return [(n, kit("HornCleat", p, (1, 0, 0), (0, 0, 1), obj="gear", light=0.4, size=cl["length"]), add(p, (0, 0, 0.048 * k)))
            for n, p in out]


def quarter_winch(s):
    q = HW["quarter_winch"]
    y = s * (H.HULL_Y + q["y_off"])
    c = (q["x"], y, deck_at(q["x"], y) - 0.002)
    bag = bag_mouth(s)
    return kit("Winch70", c, unit((bag[0] - c[0], bag[1] - c[1], 0.0)), (0, 0, 1), obj="gear", size=q["size"])


def winch_k():
    return R.KIT_SIZE[("Winch70", HW["quarter_winch"]["size"])]


def clutch():
    q = HW["quarter_winch"]
    y = H.HULL_Y + q["y_off"]
    return kit("Clutch", (q["clutch_x"], y, deck_at(q["clutch_x"], y) - 0.002), (-1, 0, 0), (0, 0, 1), obj="gear", light=0.5)


def code0_padeye():
    """The Code 0 block's padeye on the port coaming: (the plate's parts, the eye's centre)."""
    x = HW["code0_block"]["x"]
    wy, _ = wall_top(x, -1)
    c = (x, wy + 0.02, coaming_top(x, -1)[2])          # on the coaming's outer half, so the sheet stays outside the rails
    P = [plate(add(c, (0, 0, 0.003)), (1, 0, 0), (0, 1, 0), (0, 0, 1), (0.07, 0.04, 0.006), "Stainless", "gear", 0.012)]
    eye = add(c, (0, 0, 0.022))
    P.append(torus(eye, (0, 1, 0), 0.013, 0.0045, "gear", n=12))
    return P, eye


def steps_parts():
    st = HW["steps"]
    P = []
    for s in (1, -1):
        y0, y1 = sorted((s * (H.HULL_Y + st["y_off"][0]), s * (H.HULL_Y + st["y_off"][1])))
        lo = (RISER_X - st["depth"], y0, SOLE_Z - 0.01)
        hi = (RISER_X + 0.01, y1, SOLE_Z + st["rise"] - 0.012)
        P.append({"kind": "box", "lo": lo, "hi": hi, "round": 0.03, "mat": "Topsides", "obj": "gear"})
        P.append({"kind": "box", "lo": (lo[0] + 0.01, y0 + 0.01, hi[2] - 0.004), "hi": (hi[0] - 0.005, y1 - 0.01, hi[2] + 0.012),
                  "round": 0.006, "mat": "Teak", "obj": "gear"})
    return P


def sole_parts():
    so = HW["sole"]
    P = []
    for x, y in so["drains"]:
        P.append(kit("Scupper", (x, y, SOLE_Z - 0.001), (1, 0, 0), (0, 0, 1), obj="gear"))
    li = so["lids"]
    g = li["groove"]
    z = COCKPIT["aft_bench"]["top_z"]
    (x0, x1), (ya, yb) = li["x"], li["y"]
    for s in (1, -1):
        y0, y1 = sorted((s * ya, s * yb))
        for lo, hi in (((x0, y0, z - 0.003), (x1, y0 + g, z + 0.0008)), ((x0, y1 - g, z - 0.003), (x1, y1, z + 0.0008)),
                       ((x0, y0, z - 0.003), (x0 + g, y1, z + 0.0008)), ((x1 - g, y0, z - 0.003), (x1, y1, z + 0.0008))):
            P.append({"kind": "box", "lo": lo, "hi": hi, "round": 0.0, "mat": "Rubber", "obj": "gear"})
        # a flush finger pull at the lid's middle
        P.append({"kind": "box", "lo": ((x0 + x1) / 2 - 0.05, (y0 + y1) / 2 - 0.02, z - 0.004),
                  "hi": ((x0 + x1) / 2 + 0.05, (y0 + y1) / 2 + 0.02, z + 0.0008), "round": 0.008, "mat": "Stainless",
                  "obj": "gear"})
    return P


def gear_parts():
    P = []
    for _, k, _ in cleats():
        P.append(k)
    for s in (1, -1):
        for x, yo in HW["deck_fills"]["at"]:
            y = s * (H.HULL_Y + yo)
            P.append(kit("DeckPlate", (x, y, deck_at(x, y) - 0.001), (1, 0, 0), (0, 0, 1), obj="gear"))
        P.append(quarter_winch(s))
    P.append(clutch())
    P += code0_padeye()[0]
    P += steps_parts()
    P += sole_parts()
    return P


# ---- the anchor ----

def chain_path():
    """The chain's centreline: off the windlass's gypsy, forward over the foredeck's front edge, along the centre beam's
    top, across to roller_y on the crossbeam and over the roller."""
    wl, ch = HW["windlass"], HW["chain"]
    x = wl["x"]
    z0 = B.deck_z(x, 0.0)
    zg = z0 + 0.06 + 0.035
    d = ch["d"]
    beam_top = B.CBM["z"] + B.CBM["depth"] / 2 + d * 0.75
    xn = B.NOSE["top_x"]
    zn = B.deck_z(xn - 0.02, 0.0) + d * 0.75
    xr = HW["roller"]["x"]
    yr = ch["roller_y"]
    rz = roller_axle()[2] + 0.03 + d * 0.75
    pts = [(x + wl["gypsy_d"] / 2, 0.0, zg), (x + 0.16, 0.0, zg - 0.01), (xn - 0.08, 0.0, zn + 0.01), (xn, 0.0, zn - 0.005),
           (xn + 0.12, 0.0, beam_top + 0.01), (xn + 0.3, 0.0, beam_top)]
    xb = B.CB["x"] - B.CB["chord"] / 2
    pts += [(xb - 0.45, 0.0, beam_top), (xb - 0.15, yr * 0.5, beam_top + 0.005), (xb + 0.02, yr, B.CB["z"] + B.CB["depth"] / 2 + d * 0.75),
            (xr - 0.05, yr, rz - 0.004), (xr, yr, rz)]
    return pts


def resample(pts, step):
    """Points every step along a polyline (by arc length), with their tangents."""
    seg = [norm(sub(b, a)) for a, b in zip(pts, pts[1:])]
    L = sum(seg)
    out = []
    s, i, acc = 0.0, 0, 0.0
    while s <= L:
        while i < len(seg) - 1 and acc + seg[i] < s:
            acc += seg[i]
            i += 1
        t = (s - acc) / seg[i] if seg[i] else 0.0
        a, b = pts[i], pts[i + 1]
        out.append((lerp(a, b, t), unit(sub(b, a))))
        s += step
    return out


def chain_link(c, t, turn, d):
    """One link at c along t, its plane turned by 'turn' about t: a stadium of wire d, inside 3 d long and 1.4 d wide."""
    u0 = unit(cross(t, (0, 0, 1))) if abs(t[2]) < 0.95 else unit(cross(t, (1, 0, 0)))
    v0 = cross(u0, t)
    v = add(mul(v0, math.cos(turn)), mul(u0, math.sin(turn)))
    rc = 0.7 * d + d / 2
    ls = 3 * d - 2 * (rc - d / 2)
    pts = []
    for end, sgn in ((ls / 2, 1), (-ls / 2, -1)):
        for k in range(7):
            a = -math.pi / 2 + math.pi * k / 6
            pts.append(add(c, add(mul(t, sgn * (end * sgn + rc * math.cos(a))), mul(v, sgn * rc * math.sin(a)))))
    pts.append(pts[0])
    return {"kind": "rings", "rings": tube(pts, d / 2, 6), "mat": "Galvanised", "smooth": True, "obj": "anchor"}


def roller_axle():
    xr = HW["roller"]["x"]
    yr = HW["chain"]["roller_y"]
    return (xr, yr, B.CB["z"] + B.CB["depth"] / 2 + 0.045)


def windlass_parts():
    wl = HW["windlass"]
    x = wl["x"]
    z0 = B.deck_z(x, 0.0)
    rb, rg = wl["base_d"] / 2, wl["gypsy_d"] / 2
    c = (x, 0.0, z0)
    P = []
    prof = [(-0.004, rb + 0.02), (0.006, rb + 0.02), (0.01, rb), (0.05, rb * 0.92), (0.058, rg * 0.8), (0.062, rg),
            (0.075, rg), (0.08, rg * 0.7), (0.11, rg * 0.7), (0.115, rg), (0.128, rg), (0.132, rg * 0.55),
            (0.15, rg * 0.55), (0.175, rg * 0.62), (0.19, rg * 0.58), (wl["height"], rg * 0.2)]
    rings = [[add(c, (r * math.cos(a), r * math.sin(a), z)) for a in (TAU * k / 32 for k in range(32))] for z, r in prof]
    P.append({"kind": "rings", "rings": rings, "mat": "Stainless", "smooth": True, "obj": "anchor"})
    # the gypsy's teeth between its flanges
    for k in range(7):
        a = TAU * k / 7
        u = (math.cos(a), math.sin(a), 0.0)
        P.append(plate(add(c, add(mul(u, rg * 0.78), (0, 0, 0.095))), u, cross((0, 0, 1), u), (0, 0, 1), (0.02, 0.012, 0.03),
                       "Stainless", "anchor", 0.004))
    # the deck switch's cover beside it and the chain stripper's arm forward
    P.append(plate(add(c, (-0.2, 0.18, 0.01)), (1, 0, 0), (0, 1, 0), (0, 0, 1), (0.08, 0.06, 0.02), "BlackPlastic", "anchor", 0.01))
    P.append(plate(add(c, (rg + 0.03, -0.05, 0.075)), (1, 0, 0), (0, 1, 0), (0, 0, 1), (0.07, 0.025, 0.012), "Stainless", "anchor", 0.004))
    return P


def roller_parts():
    a = roller_axle()
    yr = a[1]
    top = B.CB["z"] + B.CB["depth"] / 2
    P = []
    for sgn in (1, -1):
        y = yr + sgn * 0.04
        prof = [(-0.18, 0.0), (0.06, 0.0), (0.075, 0.03), (0.06, 0.075), (0.0, 0.085), (-0.18, 0.02)]
        P.append({"kind": "rings", "mat": "Stainless", "smooth": False, "obj": "anchor",
                  "rings": [[(a[0] + px, y + o, top + pz) for px, pz in prof] for o in (-0.003, 0.003)]})
    P.append(cyl((a[0], yr - 0.034, a[2]), (a[0], yr + 0.034, a[2]), 0.03, "BlackPlastic", "anchor", 20))
    P.append(cyl((a[0], yr - 0.05, a[2]), (a[0], yr + 0.05, a[2]), 0.006, "Stainless", "anchor", 10))
    kp = (a[0] - 0.12, yr, top + 0.07)
    P.append(cyl((kp[0], yr - 0.05, kp[2]), (kp[0], yr + 0.05, kp[2]), 0.005, "Stainless", "anchor", 10))
    P.append({"kind": "box", "lo": (a[0] - 0.2, yr - 0.045, top - 0.004), "hi": (a[0] + 0.05, yr + 0.045, top + 0.004),
              "round": 0.004, "mat": "Stainless", "obj": "anchor"})
    return P


def anchor_geom():
    """(the shank's aft end, the crown, the fluke's tip, the fluke's frame (along, across, toward the shank)).

    Stowed as a plough sits in a bow roller: the shank lies in the roller sloping down forward, the crown hangs just
    past it, and the fluke turns back from the crown under the shank, its tip aft and down, at hang_deg to the shank."""
    an = HW["anchor"]
    a = roller_axle()
    over = (a[0], a[1], a[2] + 0.03 + 0.012)
    dip = math.radians(15)
    d = (math.cos(dip), 0.0, -math.sin(dip))
    s0 = sub(over, mul(d, 0.25))
    crown = add(s0, mul(d, an["shank"]))
    back = math.radians(an["hang_deg"]) - dip      # the fluke's slope below level, pointing aft
    f = (-math.cos(back), 0.0, -math.sin(back))
    tip = add(crown, mul(f, an["fluke"][0]))
    toward = sub(mul(d, -1.0), mul(f, dot(mul(d, -1.0), f)))
    return s0, crown, tip, (f, (0, 1, 0), unit(toward))


def anchor_parts():
    an = HW["anchor"]
    s0, crown, tip, (f, ac, up) = anchor_geom()
    P = []
    # the shank: a flat bar on edge, deepest at the crown where it meets the fluke's ridge
    d = unit(sub(crown, s0))
    nrm = unit(cross(d, (0, 1, 0)))
    rings = []
    for t in (0.0, 0.06, 0.5, 0.9, 1.0):
        c = lerp(s0, crown, t)
        h = 0.04 + 0.03 * t
        rings.append([add(c, add(mul((0, 1, 0), a_), mul(nrm, b_))) for a_, b_ in rrect(0.024, h, 0.006)])
    P.append({"kind": "rings", "rings": rings, "mat": "Galvanised", "smooth": False, "obj": "anchor"})
    P.append(torus(add(s0, mul(d, 0.03)), (0, 1, 0), 0.018, 0.006, "anchor", "Galvanised", 12, 6))
    # the fluke: a plough's inverted V, its ridge toward the shank and its wings drooping away, widest at the heel
    # (the crown) and coming to a point at the tip
    L, W, D = an["fluke"]
    th = 0.01
    rings = []
    n = 10
    for k in range(n + 1):
        t = k / n
        c = lerp(add(crown, mul(f, -0.03)), tip, t)
        w = max(W * (0.82 + 0.18 * min(t / 0.15, 1.0)) * (1 - t) ** 0.85 if t < 0.15 else W * (1 - (t - 0.15) / 0.85) ** 0.85, 0.004)
        dd = D * (1.0 - 0.6 * t)
        outer = [(-w / 2, -dd), (-w * 0.2, -dd * 0.25), (0.0, 0.0), (w * 0.2, -dd * 0.25), (w / 2, -dd)]
        top = [add(c, add(mul(ac, a_), mul(up, b_))) for a_, b_ in outer]
        under = [add(c, add(mul(ac, a_ * max(1 - th / max(w / 2, th), 0.2)), mul(up, b_ - th))) for a_, b_ in reversed(outer)]
        rings.append(top + under)
    P.append({"kind": "rings", "rings": rings, "mat": "Galvanised", "smooth": False, "obj": "anchor"})
    return P


def anchor_all():
    ch = HW["chain"]
    P = windlass_parts() + roller_parts() + anchor_parts()
    links = resample(chain_path(), ch["pitch"])
    for i, (c, t) in enumerate(links):
        P.append(chain_link(c, t, (math.pi / 2) * (i % 2), ch["d"]))
    # the last link to the shank's shackle
    s0 = anchor_geom()[0]
    P.append(rope([links[-1][0], add(s0, (0.03, 0, 0))], ch["d"] / 2, "anchor", "Galvanised", 6))
    return P


# ---- the davits ----

def davit(s):
    dv = HW["davits"]
    y = s * dv["y"]
    root = (dv["root_x"], y, S.roof_under_z(dv["root_x"], y) - dv["tube"] / 2 - 0.012)
    mid = (S.ROOF["aft_x"], y, min(S.roof_under_z(S.ROOF["aft_x"] + 0.05, y), 2.95) - dv["tube"] / 2 - 0.07)
    tip = (dv["tip_x"], y, dv["tip_z"])
    return root, mid, tip


def davit_parts():
    dv = HW["davits"]
    P = []
    k = R.KIT_SIZE[("Fiddle40", "57")]
    sock = {}
    for s, tag in ((1, "S"), (-1, "P")):
        root, mid, tip = davit(s)
        path = catmull([root, mid, tip], 8)
        r = dv["tube"] / 2
        P.append({"kind": "rings", "rings": tube(path, r, 16), "mat": "Stainless", "smooth": True, "obj": "davits"})
        under = S.roof_under_z(root[0], root[1])
        P.append(plate((root[0] + 0.03, root[1], under - 0.006), (1, 0, 0), (0, 1, 0), (0, 0, 1), (0.22, 0.12, 0.012),
                       "Stainless", "davits", 0.02))
        P.append(cyl(add(root, (0.0, 0, -0.01)), (root[0], root[1], under - 0.01), r * 1.05, "Stainless", "davits", 16))
        # the tip's end cap with a sheave slot and the upper block's padeye under it
        d = unit(sub(path[-1], path[-2]))
        P.append(cyl(path[-1], add(path[-1], mul(d, 0.04)), r * 1.12, "Stainless", "davits", 16))
        eye = add(tip, (0.0, 0.0, -r - 0.012))
        P.append(torus(eye, (0, 1, 0), 0.012, 0.0045, "davits", n=12))
        up = kit("Fiddle40", add(eye, (0, 0, -0.012)), (1, 0, 0), (0, 0, 1), obj="davits", light=0.25, size="57")
        P.append(up)
        lo_head = add(eye, (0, 0, -0.012 - dv["tackle_drop"] - 0.0965 * k * 2))
        lo = kit("Fiddle40", lo_head, (1, 0, 0), (0, 0, -1), obj="davits", light=0.25, size="57")
        P.append(lo)
        hook = add(lo_head, (0, 0, -0.025))
        P.append(kit("ShackleD", add(lo_head, (0, 0, -0.004)), (1, 0, 0), (0, 0, -1), obj="davits", light=0.2, size="8"))
        P.append(torus(add(hook, (0, 0, -0.03)), (0, 1, 0), 0.022, 0.006, "davits", n=14))
        sock["Davit_" + tag] = add(hook, (0, 0, -0.05))
        # the tackle's four parts, as the mainsheet's
        R_, r2 = 0.02 * k, 0.013 * k
        rm = 0.005
        ta, ta2 = up["expect"]["Axle"], up["expect"]["Axle2"]
        la, la2 = lo["expect"]["Axle"], lo["expect"]["Axle2"]
        for a, b, off in ((ta2, la2, -r2), (ta2, la2, r2), (ta, la, -R_), (ta, la, R_)):
            P.append(rope([add(a, (off, 0, 0)), add(b, (off, 0, 0))], rm, "davits"))
        # the fall: up into the arm's tip (inside it to the root), out under the root and down to a cleat on the post
        po = COCKPIT["posts"]
        pc = (po["x"], s * po["y"])
        exit_ = add(root, (0.08, 0, -r))
        toward = unit((exit_[0] - pc[0], exit_[1] - pc[1], 0.0))
        cz = 2.25
        on_post = (pc[0] + toward[0] * po["diameter"] / 2, pc[1] + toward[1] * po["diameter"] / 2, cz)
        P.append(kit("HornCleat", on_post, (0, 0, 1), toward, obj="davits", light=0.3))
        P.append(rope([add(ta, (R_, 0, 0)), add(ta, (R_ + 0.012, 0, 0.03)), add(tip, (0.0, 0, -0.01))], rm, "davits"))
        horn = add(on_post, mul(toward, 0.045))
        P.append(rope([exit_, add(exit_, (0, 0, -0.05)), add(horn, (0, 0, 0.05)), horn,
                       add(horn, (0, 0, -0.06)), add(on_post, add(mul(toward, 0.02), (0, 0, -0.35)))], rm, "davits"))
    return P, sock


# ---- the swim ladder ----

def ladder(down):
    sl = HW["swim_ladder"]
    cy = H.HULL_Y + sl["y_off"]
    pz = H.LINES["scoop"]["platform_z"]
    hx = H.TRANSOM_X + 0.03
    w = sl["width"]
    o = "ladder_down" if down else "ladder_up"
    P = []
    r = 0.0127
    # the hinge bracket on the platform's aft edge
    for sgn in (1, -1):
        y = cy + sgn * (w / 2 + 0.01)
        P.append(plate((hx + 0.03, y, pz + 0.003), (1, 0, 0), (0, 1, 0), (0, 0, 1), (0.08, 0.05, 0.006), "Stainless", o, 0.008))
        P.append(cyl((hx, y - 0.015, pz + 0.025), (hx, y + 0.015, pz + 0.025), 0.012, "Stainless", o, 12))
    hinge = (hx, cy, pz + 0.025)
    if down:
        rake = math.radians(8)
        d = (-math.sin(rake), 0.0, -math.cos(rake))
        L = sl["rungs"] * sl["pitch"] + 0.08
        for sgn in (1, -1):
            y = cy + sgn * w / 2
            a = (hinge[0] - 0.02, y, hinge[2])
            P.append(rope([a, add(a, (-0.01, 0, 0.0)), add(a, mul(d, L))], r, o, "Stainless", 10))
            P.append(cyl(add(a, mul(d, L)), add(a, mul(d, L + 0.012)), r * 1.1, "BlackPlastic", o, 10))
        for k in range(sl["rungs"]):
            c = add((hinge[0] - 0.02, cy, hinge[2]), mul(d, 0.2 + k * sl["pitch"]))
            P.append(plate(add(c, (-0.02, 0, 0)), (0, 1, 0), (1, 0, 0), (0, 0, 1), (w - 0.01, 0.065, 0.022), "BlackPlastic", o, 0.01))
    else:
        # folded flat in two: the upper section on the platform, the lower folded back on top of it
        for sgn in (1, -1):
            y = cy + sgn * w / 2
            z1 = hinge[2]
            P.append(rope([(hinge[0], y, z1), (hinge[0] + 0.36, y, z1)], r, o, "Stainless", 10))
            P.append(rope([(hinge[0] + 0.36, y, z1), (hinge[0] + 0.38, y, z1 + 0.014), (hinge[0] + 0.36, y, z1 + 0.028),
                           (hinge[0] + 0.03, y, z1 + 0.028)], r, o, "Stainless", 10))
        for k in range(2):
            P.append(plate((hinge[0] + 0.12 + 0.18 * k, cy, hinge[2] + 0.004), (0, 1, 0), (1, 0, 0), (0, 0, 1),
                           (w - 0.01, 0.065, 0.018), "BlackPlastic", o, 0.01))
            P.append(plate((hinge[0] + 0.1 + 0.18 * k, cy, hinge[2] + 0.034), (0, 1, 0), (1, 0, 0), (0, 0, 1),
                           (w - 0.01, 0.065, 0.018), "BlackPlastic", o, 0.01))
    return P, hinge


# ---- the lines and bags ----

def bag_mouth(s):
    """The middle of a quarter's rope bag's mouth (on the wall's inboard face, under the winch)."""
    rb = HW["rope_bag"]
    x = rb["x"]
    wy, _ = wall_top(x, s)
    return (x, wy - s * (0.035 + rb["size"][2] / 2), rb["z_top"])


def rope_bag(s):
    rb = HW["rope_bag"]
    w, h, dpt = rb["size"]
    m = bag_mouth(s)
    wy, _ = wall_top(m[0], s)
    back = wy - s * 0.022
    P = []
    rings = []
    for k, t in enumerate((0.0, 0.08, 0.5, 0.88, 1.0)):
        z = m[2] - h * t
        bulge = dpt * (1.0 if 0.1 < t < 0.95 else 0.8)
        ww = w * (1.0 - 0.1 * t * t)
        cy = back - s * bulge / 2
        rings.append([(m[0] + a, cy + b, z) for a, b in rrect(ww, bulge, min(0.03, bulge / 2 - 1e-3))])
    rings.append([(p[0], p[1] + s * 0.0, p[2] + 0.001) for p in rings[-1]])
    P.append({"kind": "rings", "rings": rings, "mat": "Webbing", "smooth": True, "obj": "lines"})
    # its rim (a stiffened top edge) and two snaps on the wall
    P.append({"kind": "rings", "mat": "SailBag", "smooth": True, "obj": "lines",
              "rings": [[(m[0] + a, back - s * dpt / 2 + b, z) for a, b in rrect(w + 0.012, dpt + 0.012, 0.035)]
                        for z in (m[2] - 0.03, m[2] + 0.004)]})
    for sgn in (1, -1):
        P.append(cyl((m[0] + sgn * (w / 2 - 0.03), back, m[2] - 0.015), (m[0] + sgn * (w / 2 - 0.03), back - s * 0.008, m[2] - 0.015),
                     0.008, "Stainless", "lines", 10))
    return P


def bag_tail(start, s, r):
    """A tail from a winch's stripper arm down into the quarter's bag, a few coils showing in its mouth."""
    m = bag_mouth(s)
    pts = [start, add(start, (-0.05, 0.0, 0.0)), (lerp(start, m, 0.5)[0], lerp(start, m, 0.5)[1], start[2] - 0.05),
           (m[0] + 0.06, m[1], m[2] + 0.06), (m[0] + 0.05, m[1], m[2] - 0.02)]
    # coils inside the mouth
    cr = 0.07
    for k in range(18):
        a = TAU * 1.5 * k / 17
        pts.append((m[0] + 0.05 * math.cos(a) * 1.4, m[1] + s * 0.03 * math.sin(a), m[2] - 0.03 - 0.03 * k / 17))
    return pts


def fairlead_on(foot, toward, o="lines"):
    """A bullseye on a stanchion's (or a pulpit leg's) base clamp, its hole on the line's run 'toward' (unit): (parts,
    the hole's centre)."""
    hole = add(foot, (0, 0, 0.06))
    side = unit(cross((0, 0, 1), toward))
    inb = mul(side, 1.0 if dot(side, (0, -math.copysign(1, foot[1]), 0)) > 0 else -1.0)
    hole = add(hole, mul(inb, 0.038))
    origin = sub(hole, mul(toward, 0.008))
    P = [kit("Fairlead", origin, (0, 0, 1), toward, obj=o, light=0.5)]
    P.append(torus(add(foot, (0, 0, 0.06)), (0, 0, 1), 0.016, 0.004, o, n=12))
    P.append(cyl(add(foot, add((0, 0, 0.06), mul(inb, 0.018))), add(hole, mul(inb, -0.014)), 0.004, "Stainless", o, 8))
    return P, hole


def lead_block(eye_c, come_from, go_to, r, o="lines"):
    """A 40 mm block on an eye strap at eye_c (on a deck), the line from come_from round its sheave toward go_to."""
    P = []
    eye = add(eye_c, (0, 0, R.STRAP + 0.012))
    u_in, u_out = unit(sub(come_from, eye)), unit(sub(go_to, eye))
    pull = unit(add(u_in, u_out))
    axle = unit(cross(u_in, u_out))
    blk = kit("Block40", eye, cross(axle, mul(pull, -1.0)), mul(pull, -1.0), obj=o, light=0.25)
    P.append(blk)
    for q in R.eye_strap(eye_c, unit((pull[0], pull[1], 0.0))):
        q["obj"] = o
        P.append(q)
    C = blk["expect"]["Axle"]
    arc = R.wrap(come_from, C, axle, 0.02 + r - 0.002, go_to)
    return P, arc


def jib_furl_parts():
    jf = HW["jib_furl"]
    r = jf["line"] / 2
    P = []
    _, g1, gdir = R.furl_guide()
    top = B.CB["z"] + B.CB["depth"] / 2
    # through an eye strap on the crossbeam's top
    es = (B.CB["x"] - 0.03, jf["crossbeam_fairlead_y"], top)
    for q in R.eye_strap(es, (0, 1, 0)):
        q["obj"] = "lines"
        P.append(q)
    through = add(es, (0, 0, R.STRAP + 0.009))
    beam_end = (B.CB["x"] - 0.03, 1.75, top + r)
    bx, by = jf["bow_block"]
    bc = (bx, H.HULL_Y + by, deck_at(bx, H.HULL_Y + by))
    pf = pulpit_feet(1)[0]
    feet = [pf] + stanchions(1)[:-1]
    first = add(feet[0], (0, -0.038, 0.06))
    bp, arc = lead_block(bc, beam_end, first, r)
    P += bp
    pts = [add(g1, mul(gdir, 0.01)), add(g1, (-0.02, 0.06, -0.06)), (es[0], 0.35, top + r + 0.004), through, beam_end] + arc
    for i, f in enumerate(feet):
        nxt = feet[i + 1] if i + 1 < len(feet) else (HW["quarter_winch"]["clutch_x"], f[1], f[2])
        prv = feet[i - 1] if i else bc
        toward = unit(sub((nxt[0], nxt[1], 0), (prv[0], prv[1], 0)))
        fp, hole = fairlead_on(f, toward)
        P += fp
        pts.append(hole)
    cl = clutch()
    lin, lout = clutch_lines(cl)
    pts += [add(lin, (0.15, 0, 0.0)), lin, lout]
    w = quarter_winch(1)
    wr, tail0 = winch_wraps(w, lout, r)
    pts += wr[1:]
    P.append(rope(pts, r))
    P.append(rope(bag_tail(tail0, 1, r), r))
    return P


def clutch_lines(cl):
    """The clutch's line in and out (game frame): the kit's LineIn (-0.07, 0, 0.032) and LineOut (0.07, 0, 0.032)."""
    to_game = lambda l: add(cl["origin"], add(add(mul(cl["ax"], l[0]), mul(cl["ay"], l[1])), mul(cl["az"], l[2])))
    return to_game((-0.07, 0, 0.032)), to_game((0.07, 0, 0.032))


def winch_wraps(w, come_from, r, turns=3.0):
    """R.winch_wraps for the quarter winches' size."""
    hl = R.HL["winch_size"]
    R.HL["winch_size"] = HW["quarter_winch"]["size"]
    try:
        return R.winch_wraps(w, come_from, r, turns)
    finally:
        R.HL["winch_size"] = hl


def code0_lead():
    """For sails_lagoon42's Code 0 sheet: (the block's padeye eye on the port coaming, the port quarter winch, a function
    giving the tail from the winch's arm into the port bag)."""
    _, eye = code0_padeye()
    return eye, quarter_winch(-1), (lambda start, r: bag_tail(start, -1, r)), winch_wraps


def lines_parts():
    P = jib_furl_parts()
    for s in (1, -1):
        P += rope_bag(s)
    return P


# ---- all of it ----

def parts():
    P = rails_parts() + coaming_parts() + gear_parts() + anchor_all() + lines_parts()
    dp, _ = davit_parts()
    P += dp
    P += ladder(False)[0] + ladder(True)[0]
    return P


def sockets():
    """The hardware's sockets for the game (name -> (point, owner)): the mooring cleats' horns, the davits' hooks, the
    swim ladder's hinge, the anchor's roller, the quarter winches."""
    hull = "SM_Lagoon42_Hull"
    so = {n: (top, hull) for n, _, top in cleats()}
    _, dsock = davit_parts()
    so.update({n: (p, hull) for n, p in dsock.items()})
    so["SwimLadder"] = (ladder(True)[1], hull)
    a = roller_axle()
    so["AnchorRoller"] = ((a[0], a[1], a[2] + 0.03), hull)
    for s, tag in ((1, "S"), (-1, "P")):
        w = quarter_winch(s)
        so["QuarterWinch_" + tag] = (add(w["origin"], (0, 0, 0.13 * winch_k())), hull)
    return so


# ---- checks ----

def seg_dist(p, a, b):
    ab = sub(b, a)
    t = max(0.0, min(1.0, dot(sub(p, a), ab) / max(dot(ab, ab), 1e-12)))
    return norm(sub(p, lerp(a, b, t)))


def poly_dist(P, Q):
    """Least distance between two polylines (sampled)."""
    best = float("inf")
    for p in P:
        for a, b in zip(Q, Q[1:]):
            best = min(best, seg_dist(p, a, b))
    return best


def densify(pts, step=0.02):
    out = [pts[0]]
    for a, b in zip(pts, pts[1:]):
        n = max(1, int(norm(sub(b, a)) / step))
        out += [lerp(a, b, k / n) for k in range(1, n + 1)]
    return out


def checks(verbose=True):
    """Clearances: the anchor's fluke from the bowsprit, the chain from the forestay's tang, the davits from the roof, the
    guard wires from the cap shrouds' turnbuckles. Returns (all ok, [lines])."""
    out = []
    ok = True
    # the anchor's fluke and shank against the bowsprit's surface
    s0, crown, tip, (f, ac, up) = anchor_geom()
    an = HW["anchor"]
    pts = []
    for t in [k / 10 for k in range(11)]:
        c = lerp(crown, tip, t)
        w = an["fluke"][1] * (0.55 + 1.35 * t) * (1 - t) ** 0.8 if t < 1 else 0.0
        for a_ in (-w / 2, 0.0, w / 2):
            pts.append(add(c, mul(ac, a_)))
    pts += [lerp(s0, crown, k / 10) for k in range(11)]
    least = float("inf")
    for p in pts:
        # bowsprit: axis from (CB x, 0, CB z) to (tip_x, 0, CB z + rise), radius root..tip
        best = float("inf")
        for k in range(41):
            x, z, rr = B.bowsprit_axis(k / 40)
            best = min(best, math.hypot(p[0] - x, math.hypot(p[1], p[2] - z)) - rr)
        least = min(least, best)
    good = least > 0.02
    ok &= good
    out.append(f"anchor: least gap to the bowsprit {least * 100:.1f} cm {'ok' if good else 'TOO CLOSE'}")
    # the anchor's lowest point over the waterline
    low = min(p[2] for p in pts)
    out.append(f"anchor: lowest point {low:.2f} m over the game's waterline")
    # davits: the arm's top under the roof's underside
    worst = float("inf")
    for s in (1, -1):
        root, mid, tip = davit(s)
        for p in catmull([root, mid, tip], 8):
            if p[0] > S.ROOF["aft_x"] + 0.02:
                worst = min(worst, S.roof_under_z(p[0], p[1]) - (p[2] + HW["davits"]["tube"] / 2))
    good = worst > -0.002
    ok &= good
    out.append(f"davits: arms {worst * 100:.1f} cm under the roof's underside {'ok' if good else 'INTO THE ROOF'}")
    # guard wires against the caps' and lowers' wires near the deck
    for s in (1, -1):
        feet = stanchions(s)
        _, eyes, _ = pulpit(s)
        for k, nm in ((0, "top"), (1, "middle")):
            wire = densify([eyes[k]] + [stanchion_eyes(f)[k] for f in feet])
            for name, (cx, cy) in (("cap", R.CP["cap"]), ("lower", R.CP["lower"])):
                foot = (cx, s * cy, deck_at(cx, s * cy))
                # the shroud leans inboard about 8 cm a metre near the deck
                shroud = [add(foot, (0, -s * 0.08 * z, z)) for z in (0.05, 0.4, 0.8)]
                g = poly_dist(wire, shroud)
                if g < 0.03:
                    ok = False
                    out.append(f"guard wire ({nm}, {'starboard' if s > 0 else 'port'}) {g * 100:.1f} cm from the {name} shroud: TOO CLOSE")
    out.append("guard wires clear the shrouds' bottoms" if ok else "guard wires: see above")
    if verbose:
        for line in out:
            print(line)
    return ok, out


if __name__ == "__main__":
    H.solve_depth()
    P = parts()
    print(f"{len(P)} parts: " + ", ".join(f"{sum(1 for p in P if p['obj'] == k)} {k}" for k in OBJECTS))
    for n, (p, _) in sockets().items():
        print(f"  {n:18s} ({p[0]:.3f}, {p[1]:.3f}, {p[2]:.3f})")
    ok, _ = checks()
    print("pass" if ok else "FAIL")

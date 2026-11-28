"""The Lagoon 42's saloon you can walk into, her rebuild's slice 9 (docs/lagoon42-10): pure geometry, no Blender.

interior_lagoon42.json holds the numbers and this turns them into parts (hardware_lagoon42's kinds: rings, box, cyl);
build_lagoon42.py meshes them as OBJECTS and cuts the stairs' openings (cuts()) through the hulls' decks and inboard
sides. The saloon's floor is at the cockpit's level (the placeholder lid at the sheer that slices 2 to 8 drew inside the
saloon is gone); the hulls' decks stay inside it as a ledge 0.5 m up along each side, and the hulls' cabins are under
them.

    python3 -I interior_lagoon42.py      prints the layout's checks (clear ways, headroom) and writes nothing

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
import saloon_lagoon42 as S  # noqa: E402

IN = json.load(open(os.path.join(HERE, "interior_lagoon42.json")))
SAL, DIN, SOFA, NAV, GAL, ST, HU = (IN[k] for k in ("saloon", "dinette", "sofa", "nav", "galley", "stairs", "hull"))
SOLE_Z = S.SOLE_Z
AFT_X = S.SAL["aft"][0]
OBJECTS = {"sole": "L42_SaloonSole", "furniture": "L42_SaloonFurniture", "galley": "L42_Galley",
           "stairs": "L42_HullStairs", "cabins": "L42_HullCabins"}
LIGHTS = [(-0.9, 0.0), (0.9, 0.9), (0.9, -0.9), (-0.9, 1.2), (-0.9, -1.2), (0.3, 0.0)]   # the ceiling's downlights
FLOOR_HATCHES = [(-0.9, -0.3, -0.45, 0.45), (0.0, 0.6, -0.45, 0.45)]   # x0, x1, y0, y1: the floor's locker hatches
HEADROOM = 1.25            # the walker's least headroom (ShipWalk.h FWalkMap::MinHeadroom)
BODY = 0.44                # the walker's shoulders (2 x BODY_RADIUS)


def box(lo, hi, mat, o, rnd=0.01):
    return {"kind": "box", "lo": tuple(lo), "hi": tuple(hi), "round": rnd, "mat": mat, "obj": o}


def cyl(a, b, r, mat, o, seg=16):
    return {"kind": "cyl", "a": a, "b": b, "radius": r, "mat": mat, "segments": seg, "obj": o}


def mirror(p):
    """A part mirrored to port (y -> -y)."""
    q = dict(p)
    if p["kind"] == "box":
        q["lo"] = (p["lo"][0], -p["hi"][1], p["lo"][2])
        q["hi"] = (p["hi"][0], -p["lo"][1], p["hi"][2])
    elif p["kind"] == "cyl":
        q["a"] = (p["a"][0], -p["a"][1], p["a"][2])
        q["b"] = (p["b"][0], -p["b"][1], p["b"][2])
    elif p["kind"] == "rings":
        q["rings"] = [[(x, -y, z) for x, y, z in r] for r in p["rings"]]
    elif p["kind"] == "layer":
        q["rows"] = [[(x, -y, z) for x, y, z in r] for r in p["rows"]]
        q["probe"] = (p["probe"][0], -p["probe"][1], p["probe"][2])
        q["face"] = (p["face"][0], -p["face"][1], p["face"][2])
    elif p["kind"] == "torus":
        q["centre"] = (p["centre"][0], -p["centre"][1], p["centre"][2])
    return q


# ---- where things are ----

def inner_hw(x, z):
    """A hull's half-breadth at station x, height z (about its own centreline; 0 under the keel)."""
    prev = H.section(x, 0.0)
    if z <= prev[1]:
        return 0.0
    for k in range(1, 401):
        cur = H.section(x, k / 400)
        if prev[1] <= z <= cur[1]:
            t = (z - prev[1]) / (cur[1] - prev[1]) if cur[1] > prev[1] else 0.0
            return prev[0] + (cur[0] - prev[0]) * t
        prev = cur
    return prev[0]


def wall_y(x):
    """The saloon's starboard wall at station x, at its foot (the plan's outermost y there), or 0 outside it."""
    pts = [(px, py) for px, py, _ in S.saloon_half()]
    best = 0.0
    for (x0, y0), (x1, y1) in zip(pts[:-1], pts[1:]):
        if min(x0, x1) - 1e-9 <= x <= max(x0, x1) + 1e-9 and abs(x1 - x0) > 1e-9:
            best = max(best, y0 + (y1 - y0) * (x - x0) / (x1 - x0))
    return best


def floor_edge(x):
    """The saloon floor's half-width at x: to the hulls' inboard sides at its height, inside the walls."""
    w = wall_y(x)
    return min(B.span(x, SOLE_Z), w - 0.01) if w > 0 else B.span(x, SOLE_Z)


def tread(k):
    """Stair tread k (1..treads): (x0, x1, top z)."""
    x0 = ST["landing_x"][1] + ST["going"] * (k - 1)
    return x0, x0 + ST["going"], SOLE_Z - ST["rise"] * k


def stair_foot_x():
    return tread(ST["treads"])[1]


def stair_y(x, z):
    """The stairs' width at station x and height z: their width from y[0] or the hull's inboard side there (2 cm off),
    whichever is further out, so the lower treads step outboard as the hull narrows; never past its outboard side."""
    hw = inner_hw(x, z) - 0.02
    lo = max(ST["y"][0], H.HULL_Y - hw)
    return lo, min(lo + ST["y"][1] - ST["y"][0], H.HULL_Y + hw)


def wall_segments(x0, x1, off=0.02):
    """The starboard wall's plan segments between x0 and x1, moved off inboard: [((xa, ya), (xb, yb))]."""
    pts = [(px, py) for px, py, _ in S.saloon_half()]
    out = []
    for (xa, ya), (xb, yb) in zip(pts[:-1], pts[1:]):
        if max(xa, xb) < x0 or min(xa, xb) > x1 or abs(xb - xa) < 1e-6 or ya < 1.5 or yb < 1.5:
            continue
        seg = ((xa, ya - off), (xb, yb - off))
        if out:
            (pa, pb) = out[-1]
            d0 = math.atan2(pb[1] - pa[1], pb[0] - pa[0])
            d1 = math.atan2(seg[1][1] - seg[0][1], seg[1][0] - seg[0][0])
            if abs(d0 - d1) < 1e-3:
                out[-1] = (pa, seg[1])
                continue
        out.append(seg)
    return out


def cuts():
    """The holes slice 9 makes in the hulls' decks and inboard sides, starboard (build_lagoon42 mirrors them):
    [(object, x0, x1, inboard y limit function, z range, wall segments to cut along)]: a face of that object goes when
    its centre is between x0 and x1, inboard of y_hi(x), within the z range, and in the starboard hull (y over 1.5)."""
    x0, x1 = ST["landing_x"][0], stair_foot_x() + 0.04
    return [("L42_Deck", x0, x1, lambda x: wall_y(x) - 0.02, (1.2, 1.9), wall_segments(x0, x1)),
            ("L42_Hull", x0, ST["landing_x"][1], lambda x: H.HULL_Y, (SOLE_Z - 0.005, 1.9), [])]


# ---- the saloon's floor ----

def sole_parts():
    o = "sole"
    n = 48
    xs = [AFT_X + (SAL["front_x"] - AFT_X) * i / n for i in range(n + 1)]
    rows = []
    for x in xs:
        e = floor_edge(x) + 0.004
        rows.append([(x, -e + 2 * e * j / 24, SOLE_Z) for j in range(25)])
    P = [{"kind": "layer", "rows": rows, "probe": (0.0, 0.0, SOLE_Z + 1), "face": (0, 0, 1), "mat": "Teak", "obj": o}]
    # the plinth under the foredeck's aft edge, from the floor up to the front wall's foot
    fx = SAL["front_x"]
    hw = min(floor_edge(fx), S.SAL["corner"][1] - 0.02)
    P.append(box((fx, -hw, SOLE_Z - 0.01), (S.SAL["corner"][0] + 0.03, hw, H.sheer_z(fx) + 0.02), "Topsides", o, 0.004))
    # the skirt between the floor and the walls' feet where the walls stand over the bridge deck (the front corners)
    for s in (1, -1):
        rows = []
        xs = [fx + (S.SAL["corner"][0] - fx) * i / 6 for i in range(7)]
        for z in (SOLE_Z - 0.01, H.sheer_z(fx) + 0.02):
            rows.append([(x, s * (floor_edge(x) - 0.003), z) for x in xs])
        P.append({"kind": "layer", "rows": rows, "probe": (fx, 0.0, SOLE_Z + 0.3), "face": (0, -s, 0), "mat": "Topsides",
                  "obj": o})
    return P


# ---- the saloon's furniture ----

def split(a, b, size):
    """[a, b] cut into equal pieces about size long, 1 cm apart: [(lo, hi)]."""
    n = max(1, round((b - a) / size))
    w = (b - a) / n
    return [(a + w * k + (0.005 if k else 0.0), a + w * (k + 1) - (0.005 if k < n - 1 else 0.0)) for k in range(n)]


def settee(xr, yr, back_side, o="furniture"):
    """A settee: a wooden base with a locker lid's groove in its front, seat cushions about 0.6 m long and back cushions
    along back_side ('x+' the front, 'y+' outboard), piped along their front edges."""
    seat, cush = SOLE_Z + DIN["seat"], DIN["cushion"]
    bt, bh = DIN["back"]
    P = [box((xr[0], yr[0], SOLE_Z), (xr[1], yr[1], seat), "Joinery", o, 0.012)]
    along_x = back_side == "y+"
    pieces = split(*(xr if along_x else yr), 0.62)
    for a, b in pieces:
        if along_x:
            lo, hi = (a + 0.01, yr[0] + 0.01, seat), (b - 0.01, yr[1] - bt + 0.02, seat + cush)
            blo, bhi = (a + 0.01, yr[1] - bt, seat + cush - 0.01), (b - 0.01, yr[1] - 0.005, seat + cush + bh)
            pa, pb = (a + 0.03, yr[0] + 0.012, seat + cush - 0.012), (b - 0.03, yr[0] + 0.012, seat + cush - 0.012)
        else:
            lo, hi = (xr[0] + 0.01, a + 0.01, seat), (xr[1] - bt + 0.02, b - 0.01, seat + cush)
            blo, bhi = (xr[1] - bt, a + 0.01, seat + cush - 0.01), (xr[1] - 0.005, b - 0.01, seat + cush + bh)
            pa, pb = (xr[0] + 0.012, a + 0.03, seat + cush - 0.012), (xr[0] + 0.012, b - 0.03, seat + cush - 0.012)
        P.append(box(lo, hi, "Upholstery", o, 0.035))
        P.append(box(blo, bhi, "Upholstery", o, 0.045))
        P.append(cyl(pa, pb, 0.006, "Upholstery", o, 8))
    # the base's toe kick (a dark recess along its open side) and the locker lid's groove over it
    if along_x:
        P.append(box((xr[0] + 0.03, yr[0] - 0.004, SOLE_Z), (xr[1] - 0.03, yr[0] + 0.04, SOLE_Z + 0.07), "BlackPlastic", o, 0.0))
        P.append(box((xr[0] + 0.05, yr[0] - 0.003, SOLE_Z + 0.12), (xr[1] - 0.05, yr[0] + 0.001, SOLE_Z + 0.125),
                     "BlackPlastic", o, 0.0))
    else:
        P.append(box((xr[0] - 0.004, yr[0] + 0.03, SOLE_Z), (xr[0] + 0.04, yr[1] - 0.03, SOLE_Z + 0.07), "BlackPlastic", o, 0.0))
        P.append(box((xr[0] - 0.003, yr[0] + 0.05, SOLE_Z + 0.12), (xr[0] + 0.001, yr[1] - 0.05, SOLE_Z + 0.125),
                     "BlackPlastic", o, 0.0))
    return P


def fiddle(x0, x1, y0, y1, z, h, mat, o, t=0.018):
    """A raised rim round a top's edge (so things stay on it at sea)."""
    return [box((x0, y0, z), (x1, y0 + t, z + h), mat, o, 0.006), box((x0, y1 - t, z), (x1, y1, z + h), mat, o, 0.006),
            box((x0, y0, z), (x0 + t, y1, z + h), mat, o, 0.006), box((x1 - t, y0, z), (x1, y1, z + h), mat, o, 0.006)]


def downlight(x, y, z, o):
    """A ceiling downlight: a stainless bezel and its lens (the game lights a lamp at each: walk_lagoon42 LAMPS)."""
    return [cyl((x, y, z), (x, y, z - 0.008), 0.045, "Stainless", o, 24),
            cyl((x, y, z - 0.008), (x, y, z - 0.011), 0.032, "Bulb", o, 24)]


def furniture_parts():
    o = "furniture"
    P = settee(DIN["front"]["x"], DIN["front"]["y"], "x+") + settee(DIN["side"]["x"], DIN["side"]["y"], "y+")
    P += settee(SOFA["x"], SOFA["y"], "y+")
    t = DIN["table"]
    zt = SOLE_Z + t["top"]
    P.append(box((t["x"][0], t["y"][0], zt - t["thick"]), (t["x"][1], t["y"][1], zt), "Joinery", o, 0.015))
    cx, cy = (t["x"][0] + t["x"][1]) / 2, (t["y"][0] + t["y"][1]) / 2
    P.append(cyl((cx, cy, SOLE_Z), (cx, cy, zt - t["thick"]), t["post"], "Stainless", o, 20))
    P.append(cyl((cx, cy, SOLE_Z), (cx, cy, SOLE_Z + 0.012), 0.16, "Stainless", o, 24))
    P += fiddle(t["x"][0], t["x"][1], t["y"][0], t["y"][1], zt, 0.012, "Joinery", o, 0.014)
    P.append(box((t["x"][0] + 0.02, cy - 0.002, zt - 0.003), (t["x"][1] - 0.02, cy + 0.002, zt + 0.0005), "BlackPlastic", o, 0.0))
    P.append(cyl((cx, cy, zt - t["thick"] - 0.012), (cx, cy, zt - t["thick"]), 0.12, "Stainless", o, 24))
    # the navigation desk (port): its top, a cabinet under the outboard end, a plotter and a switch panel, the seat
    d = NAV["desk"]
    zd = SOLE_Z + d["top"]
    P.append(box((d["x"][0], d["y"][0], zd - d["thick"]), (d["x"][1], d["y"][1], zd), "Joinery", o, 0.01))
    P.append(box((d["x"][0] + 0.04, d["y"][0], SOLE_Z), (d["x"][1], d["y"][0] + 0.42, zd - d["thick"]), "Joinery", o, 0.01))
    for k in range(3):
        z0 = SOLE_Z + 0.08 + k * 0.2
        P.append(box((d["x"][0] + 0.035, d["y"][0] + 0.03, z0), (d["x"][0] + 0.045, d["y"][0] + 0.39, z0 + 0.17),
                     "Joinery", o, 0.004))
    sw, sh = NAV["screen"]
    xs = d["x"][1] - 0.08
    ys = (d["y"][0] + d["y"][1]) / 2
    P.append(box((xs - 0.03, ys - sw / 2, zd), (xs, ys + sw / 2, zd + sh), "BlackPlastic", o, 0.006))
    P.append(box((xs - 0.032, ys - sw / 2 + 0.015, zd + 0.015), (xs - 0.029, ys + sw / 2 - 0.015, zd + sh - 0.015),
                 "Screen", o, 0.0))
    P.append(box((xs - 0.02, d["y"][0] + 0.06, zd), (xs, d["y"][0] + 0.36, zd + 0.22), "BlackPlastic", o, 0.004))
    # the switch panel's breakers (two rows) and a VHF set with its handset on the panel's side
    for r in range(2):
        for c in range(7):
            yb = d["y"][0] + 0.09 + c * 0.036
            zb = zd + 0.05 + r * 0.08
            P.append(box((xs - 0.026, yb, zb), (xs - 0.02, yb + 0.018, zb + 0.03), "WhitePlastic" if r else "RedPlastic", o, 0.002))
    P.append(box((xs - 0.2, d["y"][0] + 0.06, zd), (xs - 0.05, d["y"][0] + 0.26, zd + 0.06), "BlackPlastic", o, 0.006))
    P.append(box((xs - 0.21, d["y"][0] + 0.08, zd + 0.015), (xs - 0.2, d["y"][0] + 0.2, zd + 0.045), "Screen", o, 0.0))
    P.append(box((xs - 0.17, d["y"][0] + 0.27, zd + 0.005), (xs - 0.11, d["y"][0] + 0.31, zd + 0.13), "BlackPlastic", o, 0.012))
    P += fiddle(d["x"][0], d["x"][1], d["y"][0], d["y"][1], zd, 0.015, "Joinery", o, 0.014)
    # the seat: a box with a cushion and a low back
    s = NAV["seat"]
    zs = SOLE_Z + DIN["seat"]
    P.append(box((s["x"][0], s["y"][0], SOLE_Z), (s["x"][1], s["y"][1], zs), "Joinery", o, 0.012))
    P.append(box((s["x"][0] + 0.01, s["y"][0] + 0.01, zs), (s["x"][1] - 0.01, s["y"][1] - 0.01, zs + DIN["cushion"]),
                 "Upholstery", o, 0.035))
    P.append(box((s["x"][0], s["y"][0] + 0.02, zs + DIN["cushion"] - 0.01), (s["x"][0] + 0.08, s["y"][1] - 0.02,
                 zs + DIN["cushion"] + 0.3), "Upholstery", o, 0.035))
    # the ceiling's downlights and the hand rails on the ceiling either side of the middle
    for x, y in LIGHTS:
        P += downlight(x, y, S.ceiling_z(y) - 0.002, o)
    for y in (0.62, -0.62):
        zc = S.ceiling_z(y) - 0.002
        x0, x1 = -1.2, 1.0
        for px in (x0, (x0 + x1) / 2, x1):
            P.append(cyl((px, y, zc), (px, y, zc - 0.06), 0.012, "Stainless", o, 12))
        P.append(cyl((x0 - 0.03, y, zc - 0.06), (x1 + 0.03, y, zc - 0.06), 0.014, "Stainless", o, 16))
    # the floor's hatches to the bridge deck's lockers: grooves and a flush ring pull each
    for hx0, hx1, hy0, hy1 in FLOOR_HATCHES:
        for a, b in (((hx0, hy0), (hx1, hy0 + 0.004)), ((hx0, hy1 - 0.004), (hx1, hy1)), ((hx0, hy0), (hx0 + 0.004, hy1)),
                     ((hx1 - 0.004, hy0), (hx1, hy1))):
            P.append(box((a[0], a[1], SOLE_Z - 0.002), (b[0], b[1], SOLE_Z + 0.0008), "BlackPlastic", o, 0.0))
        P.append(cyl((hx1 - 0.06, (hy0 + hy1) / 2, SOLE_Z - 0.001), (hx1 - 0.06, (hy0 + hy1) / 2, SOLE_Z + 0.0012), 0.022,
                     "Stainless", o, 16))
    return P


def galley_parts():
    o = "galley"
    g = GAL
    x0, x1 = g["x"]
    y0, y1 = g["y"]                     # port: y0 outboard (the ledge), y1 the galley's front
    zt = SOLE_Z + g["top"]
    P = [box((x0, y0, SOLE_Z + 0.08), (x1, y1, zt - g["slab"]), "Joinery", o, 0.006),
         box((x0, y1 - 0.06, SOLE_Z), (x1, y1 - 0.02, SOLE_Z + 0.08), "BlackPlastic", o, 0.0),
         box((x0 - 0.01, y0, zt - g["slab"]), (x1 + 0.01, y1 + 0.03, zt), "Counter", o, 0.008)]
    # the doors' gaps and handles along the front
    fx0, fx1 = g["fridge"]["x"]
    cuts_x = [fx1] + [fx1 + (x1 - fx1) * k / 4 for k in range(1, 4)]
    for cx in cuts_x:
        P.append(box((cx - 0.002, y1 - 0.004, SOLE_Z + 0.1), (cx + 0.002, y1 + 0.001, zt - g["slab"] - 0.02), "BlackPlastic", o, 0.0))
    for a, b in zip([fx1] + cuts_x[1:], cuts_x[1:] + [x1]):
        hx = (a + b) / 2
        P.append(cyl((hx - 0.06, y1 + 0.012, zt - g["slab"] - 0.06), (hx + 0.06, y1 + 0.012, zt - g["slab"] - 0.06),
                     0.006, "Stainless", o, 8))
    # a stainless fiddle rail on posts along the top's front edge
    for px in (x0 + 0.05, (x0 + x1) / 2, x1 - 0.05):
        P.append(cyl((px, y1 - 0.01, zt), (px, y1 - 0.01, zt + 0.05), 0.006, "Stainless", o, 8))
    P.append(cyl((x0 + 0.03, y1 - 0.01, zt + 0.05), (x1 - 0.03, y1 - 0.01, zt + 0.05), 0.008, "Stainless", o, 10))
    # the drawers in the bay forward of the fridge: three fronts' gaps
    dx0, dx1 = cuts_x[0], cuts_x[1]
    for k in range(1, 3):
        dz = SOLE_Z + 0.1 + k * (zt - g["slab"] - SOLE_Z - 0.12) / 3
        P.append(box((dx0 + 0.004, y1 - 0.004, dz - 0.002), (dx1 - 0.004, y1 + 0.001, dz + 0.002), "BlackPlastic", o, 0.0))
    # the fridge's door (stainless) at the aft end
    P.append(box((fx0 + 0.01, y1 - 0.002, SOLE_Z + 0.1), (fx1 - 0.008, y1 + 0.012, SOLE_Z + g["fridge"]["front"]),
                 "Stainless", o, 0.008))
    # the sink: a recess in the top with a tap
    sx, (sl, sw), sd = g["sink"]["x"], g["sink"]["size"], g["sink"]["depth"]
    syc = (y0 + y1) / 2 + 0.03
    P.append(box((sx - sl / 2, syc - sw / 2, zt - sd), (sx + sl / 2, syc + sw / 2, zt + 0.002), "Stainless", o, 0.03))
    P.append(box((sx - sl / 2 + 0.01, syc - sw / 2 + 0.01, zt - sd + 0.01), (sx + sl / 2 - 0.01, syc + sw / 2 - 0.01,
                 zt + 0.003), "BlackPlastic", o, 0.025))
    ty = syc - sw / 2 - 0.05
    P.append(cyl((sx, ty, zt), (sx, ty, zt + 0.3), 0.014, "Stainless", o, 12))
    P.append(cyl((sx, ty, zt + 0.3), (sx, ty + 0.2, zt + 0.27), 0.011, "Stainless", o, 12))
    # the hob: a glass top with two burners' rings, the oven's door under it
    hx, (hl, hw) = g["hob"]["x"], g["hob"]["size"]
    P.append(box((hx - hl / 2, syc - hw / 2, zt - 0.004), (hx + hl / 2, syc + hw / 2, zt + 0.006), "BlackPlastic", o, 0.01))
    for k in (-1, 1):
        P.append({"kind": "torus", "centre": (hx + k * hl / 4, syc, zt + 0.007), "axis": (0, 0, 1), "R": 0.08, "r": 0.004,
                  "mat": "Stainless", "n": 24, "m": 6, "obj": o})
    P.append(box((hx - hl / 2, y1 - 0.004, SOLE_Z + 0.14), (hx + hl / 2, y1 + 0.012, zt - g["slab"] - 0.12), "BlackPlastic",
                 o, 0.01))
    P.append(cyl((hx - hl / 2 + 0.05, y1 + 0.03, zt - g["slab"] - 0.15), (hx + hl / 2 - 0.05, y1 + 0.03, zt - g["slab"] - 0.15),
                 0.008, "Stainless", o, 8))
    return P


# ---- the stairs ----

def stair_parts():
    """Starboard; mirrored to port."""
    o = "stairs"
    P = []
    lx0, lx1 = ST["landing_x"]
    # the landing at the floor's level over the hull, on a riser down to the first tread
    ya, yb = floor_edge(lx0) - 0.01, ST["y"][1]
    P.append(box((lx0, ya, SOLE_Z - 0.04), (lx1, yb, SOLE_Z), "Teak", o, 0.004))
    for k in range(1, ST["treads"] + 1):
        x0, x1, z = tread(k)
        y0, y1 = stair_y((x0 + x1) / 2, z - ST["tread"])
        P.append(box((x0 - 0.02, y0, z - ST["tread"]), (x1, y1, z), "Teak", o, 0.006))
    # the stringers on both sides, from the landing down to the hull's floor
    for side in (0, 1):
        rings = []
        for k in range(0, ST["treads"] + 2):
            x = lx1 + ST["going"] * k
            z = SOLE_Z - ST["rise"] * k
            y = stair_y(min(x, stair_foot_x()), max(z - 0.05, HU["sole_z"]))[side]
            dy = -0.022 if side == 0 else 0.022
            yy = y + (0.0 if side == 0 else -0.022)
            zb = max(z - 0.26, HU["sole_z"])
            rings.append([(x, yy, zb), (x, yy + 0.022, zb), (x, yy + 0.022, z + 0.01), (x, yy, z + 0.01)])
            del dy
        P.append({"kind": "rings", "rings": rings, "mat": "Joinery", "smooth": False, "obj": o})
    # the hand rail on the hull's inboard side, between the floor and the stair well
    ry = B.span(lx1, SOLE_Z) + 0.03
    zr = SOLE_Z + ST["rail_h"]
    xa, xb = lx1 + 0.05, stair_foot_x() - 0.1
    for px in (xa, (xa + xb) / 2, xb):
        P.append(cyl((px, B.span(px, H.sheer_z(px)) + 0.03, H.sheer_z(px)), (px, ry, zr), 0.0125, "Stainless", o, 12))
    P.append(cyl((xa - 0.02, ry, zr), (xb + 0.02, ry, zr), 0.016, "Stainless", o, 16))
    return P


# ---- the hulls' cabins ----

def section_ring(x, z0, z1, n=40):
    """The hull's inside at station x between heights z0 and z1, as a closed loop (inboard side, then outboard), 1 cm in."""
    pts = []
    for k in range(n + 1):
        z = z0 + (z1 - z0) * k / n
        pts.append((x, H.HULL_Y - inner_hw(x, z) + 0.01, z))
    for k in range(n, -1, -1):
        z = z0 + (z1 - z0) * k / n
        pts.append((x, H.HULL_Y + inner_hw(x, z) - 0.01, z))
    return pts


def bulkhead(x, o="cabins"):
    """A bulkhead across the hull at x from its floor to the deck, a doorway in its middle: three solids (the two
    sides and the head over the door)."""
    t = HU["bulkhead_t"]
    zf, zt = HU["sole_z"], H.sheer_z(x) - 0.01
    dh, dtop = HU["door"]["half_width"], HU["sole_z"] + HU["door"]["top"]
    P = []
    n = 24
    for side in (-1, 1):
        # from the doorway's edge out to the hull's side, floor to deck
        rings = []
        for a in (x - t / 2, x + t / 2):
            loop = []
            for k in range(n + 1):
                z = zf + (zt - zf) * k / n
                loop.append((a, H.HULL_Y + side * dh, z))
            for k in range(n, -1, -1):
                z = zf + (zt - zf) * k / n
                loop.append((a, H.HULL_Y + side * (inner_hw(x, z) - 0.008), z))
            if side < 0:
                loop.reverse()
            rings.append(loop)
        P.append({"kind": "rings", "rings": rings, "mat": "Joinery", "smooth": False, "obj": o})
    P.append(box((x - t / 2, H.HULL_Y - dh - 0.01, min(dtop, zt - 0.02)), (x + t / 2, H.HULL_Y + dh + 0.01, zt),
                 "Joinery", o, 0.0))
    # the doorway's trim
    for side in (-1, 1):
        P.append(box((x - t / 2 - 0.012, H.HULL_Y + side * dh - 0.02, zf), (x + t / 2 + 0.012, H.HULL_Y + side * dh + 0.02,
                     min(dtop, zt - 0.02)), "Joinery", o, 0.005))
    return P


def berth(xr, top, mattress, o="cabins"):
    """A berth across the hull's width between xr, its top at top, a mattress on it."""
    P = []
    n = 10
    xs = [xr[0] + (xr[1] - xr[0]) * i / n for i in range(n + 1)]
    for z0, z1, mat, inset in ((HU["sole_z"], top, "Joinery", 0.008), (top, top + mattress, "Upholstery", 0.03)):
        rings = []
        for x in xs:
            hw0 = inner_hw(x, z0) - inset
            hw1 = inner_hw(x, z1) - inset
            rings.append([(x, H.HULL_Y - hw0, z0), (x, H.HULL_Y + hw0, z0), (x, H.HULL_Y + hw1, z1), (x, H.HULL_Y - hw1, z1)])
        P.append({"kind": "rings", "rings": rings, "mat": mat, "smooth": False, "obj": o})
    return P


def hull_floor(o="cabins"):
    n = 80
    rows = []
    for i in range(n + 1):
        x = HU["x"][0] + (HU["x"][1] - HU["x"][0]) * i / n
        hw = inner_hw(x, HU["sole_z"]) + 0.004
        rows.append([(x, H.HULL_Y - hw + 2 * hw * j / 8, HU["sole_z"]) for j in range(9)])
    return {"kind": "layer", "rows": rows, "probe": (0.0, H.HULL_Y, HU["sole_z"] + 1), "face": (0, 0, 1), "mat": "Teak",
            "obj": o}


def cabin_parts():
    """Starboard hull; mirrored to port."""
    P = [hull_floor()]
    for bx in HU["bulkheads_x"]:
        P += bulkhead(bx)
    P += berth(HU["berth_fwd"]["x"], HU["sole_z"] + HU["berth_fwd"]["top"], HU["berth_fwd"]["mattress"])
    P += berth(HU["berth_aft"]["x"], HU["sole_z"] + HU["berth_aft"]["top"], HU["berth_aft"]["mattress"])
    for xr, fwd in ((HU["berth_fwd"]["x"], True), (HU["berth_aft"]["x"], False)):
        b = HU["berth_fwd"] if fwd else HU["berth_aft"]
        zt = HU["sole_z"] + b["top"] + b["mattress"]
        px = xr[0] + 0.25                      # the pillows at the berth's wider, after end
        hw = inner_hw(px, zt) - 0.08
        for k in (-1, 1):
            yc = H.HULL_Y + k * hw / 2
            P.append(box((px - 0.17, yc - min(0.3, hw / 2 - 0.02), zt), (px + 0.17, yc + min(0.3, hw / 2 - 0.02), zt + 0.11),
                         "Linen", "cabins", 0.05))
        # a shelf with a fiddle along the hull's outboard side over the berth
        zs = zt + 0.45
        yo = H.HULL_Y + inner_hw((xr[0] + xr[1]) / 2, zs) - 0.02
        P.append(box((xr[0] + 0.1, yo - 0.14, zs), (xr[1] - 0.1, yo, zs + 0.018), "Joinery", "cabins", 0.004))
        P.append(box((xr[0] + 0.1, yo - 0.14, zs + 0.018), (xr[1] - 0.1, yo - 0.125, zs + 0.06), "Joinery", "cabins", 0.004))
    for x in (-3.2, -1.0, 0.6, 2.9):
        P += downlight(x, H.HULL_Y, H.sheer_z(x) - 0.012, "cabins")
    lk = HU["locker"]
    zt = HU["sole_z"] + lk["top"]
    yo = H.HULL_Y + min(inner_hw(lk["x"][0], zt), inner_hw(lk["x"][1], HU["sole_z"])) - 0.02
    P.append(box((lk["x"][0], lk["y_in"], HU["sole_z"]), (lk["x"][1], yo, zt), "Joinery", "cabins", 0.008))
    P.append(box((lk["x"][0] + 0.02, lk["y_in"] - 0.004, HU["sole_z"] + 0.05), ((lk["x"][0] + lk["x"][1]) / 2 - 0.002,
                 lk["y_in"], zt - 0.05), "Joinery", "cabins", 0.004))
    P.append(box(((lk["x"][0] + lk["x"][1]) / 2 + 0.002, lk["y_in"] - 0.004, HU["sole_z"] + 0.05), (lk["x"][1] - 0.02,
                 lk["y_in"], zt - 0.05), "Joinery", "cabins", 0.004))
    return P


def door_parts():
    """The sliding door in the aft bulkhead, open: its two leaves slid apart behind the fixed glass either side (the
    bulkhead's door glazing is cut out: door_cut()), each a framed pane with a handle."""
    o = "sole"
    dw = S.SAL["sliding_door_half_width"]
    x = AFT_X + 0.035
    z0, z1 = SOLE_Z + 0.005, S.SAL["aft_glass_top_z"] - 0.01
    P = []
    for s in (1, -1):
        y0, y1 = s * (dw - 0.02), s * (2 * dw + 0.01)
        ya, yb = min(y0, y1), max(y0, y1)
        f = 0.035
        for lo, hi in (((x - 0.015, ya, z0), (x + 0.015, yb, z0 + 0.06)), ((x - 0.015, ya, z1 - f), (x + 0.015, yb, z1)),
                       ((x - 0.015, ya, z0), (x + 0.015, ya + f, z1)), ((x - 0.015, yb - f, z0), (x + 0.015, yb, z1))):
            P.append(box(lo, hi, "BlackPlastic", o, 0.004))
        P.append(box((x - 0.006, ya + f, z0 + 0.06), (x + 0.006, yb - f, z1 - f), "CabinWindow", o, 0.0))
        hy = s * (dw + 0.04)
        P.append(box((x + 0.015, hy - 0.012, SOLE_Z + 0.85), (x + 0.04, hy + 0.012, SOLE_Z + 1.2), "Stainless", o, 0.008))
    # the track in the floor
    P.append(box((AFT_X + 0.01, -2 * dw - 0.02, SOLE_Z - 0.003), (AFT_X + 0.06, 2 * dw + 0.02, SOLE_Z + 0.004),
                 "Aluminium", o, 0.002))
    return P


def door_cut():
    """The bulkhead's door glazing to take out of L42_Saloon (the leaves stand open in door_parts()): faces whose centre
    is aft of x0, within y_half of the centreline and under z1."""
    return "L42_Saloon", AFT_X + 0.01, S.SAL["sliding_door_half_width"] - 0.001, S.SAL["aft_glass_top_z"] - 0.01


def parts():
    P = sole_parts() + furniture_parts() + door_parts()
    P += [p for p in galley_parts()]
    for p in stair_parts() + cabin_parts():
        P += [p, mirror(p)]
    return P


# ---- checks ----

def checks(verbose=True):
    """The ways a body must fit through: the walk from the door to the stairs on each side, round the table, past the
    galley; the headroom down the stairs. Returns (all ok, [lines])."""
    out, ok = [], True

    def say(text, good):
        nonlocal ok
        ok = ok and good
        out.append(f"{text} {'ok' if good else 'TOO NARROW'}")

    lx0, lx1 = ST["landing_x"]
    say(f"port stairs' way in past the galley: {GAL['x'][0] - lx0:.2f} m", GAL["x"][0] - lx0 >= BODY)
    say(f"starboard stairs' way in past the sofa: {SOFA['x'][0] - lx0:.2f} m", SOFA["x"][0] - lx0 >= BODY)
    say(f"saloon's middle between the galley and the sofa: {SOFA['y'][0] - GAL['y'][1]:.2f} m",
        SOFA["y"][0] - GAL["y"][1] >= 2 * BODY)
    t = DIN["table"]
    say(f"forward between the dinette's table and the navigation desk: {t['y'][0] - NAV['desk']['y'][1]:.2f} m",
        t["y"][0] - NAV["desk"]["y"][1] >= BODY)
    worst = 9.0
    for k in range(1, ST["treads"] + 1):
        x0, x1, z = tread(k)
        y0, y1 = stair_y((x0 + x1) / 2, z - ST["tread"])
        worst = min(worst, y1 - y0)
    say(f"the stairs' least width: {worst:.2f} m", worst >= BODY)
    # headroom down the stairs: over each tread, the deck where it still is (outboard of the wall), or the ceiling
    least = 9.0
    for k in range(1, ST["treads"] + 1):
        x0, x1, z = tread(k)
        for x in (x0, x1):
            y0, y1 = stair_y(x, z - ST["tread"])
            w = wall_y(x) - 0.02
            over = H.sheer_z(x) if y1 > w else S.ceiling_z(1.5)
            least = min(least, over - z)
    say(f"the stairs' least headroom where a body passes: {least:.2f} m", least >= HEADROOM)
    zf = HU["sole_z"]
    say(f"the hull's headroom under the deck: {H.sheer_z(0.0) - zf:.2f} m, through the doorways "
        f"{HU['door']['top']:.2f} m", HU["door"]["top"] >= HEADROOM + 0.1)
    say(f"the hull's floor at its narrowest (x {HU['x'][0]} to {HU['x'][1]}): "
        f"{2 * min(inner_hw(x, zf) for x in (HU['x'][0], HU['bulkheads_x'][1], HU['bulkheads_x'][0], HU['x'][1])):.2f} m",
        2 * min(inner_hw(x, zf) for x in HU["bulkheads_x"]) >= 2 * HU["door"]["half_width"])
    if verbose:
        print("\n".join(out))
    return ok, out


if __name__ == "__main__":
    H.solve_depth()
    P = parts()
    print(f"{len(P)} parts: " + ", ".join(f"{sum(1 for p in P if p['obj'] == k)} {k}" for k in OBJECTS))
    ok, _ = checks()
    print("pass" if ok else "FAIL")

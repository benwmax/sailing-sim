"""Game detail on the J's existing castings. All stations come from her two hardware plans."""
import numpy as np

import deck
from hardware import HW, SIDES, X, UP, deck_z, plan_dir
from spars import SparPart
from winches import RN, W


def centre(x, y):
    return np.array([x, y, deck_z(x, y)])


def turned(part, origin, profile, slot="Gilt", n=32, ring=False):
    part.add(*deck.revolve(profile, origin, UP, X, n, ring=ring), slot)


def screw(part, c, radius, angle):
    """Low slotted head with a dark seat. Vary the driver orientation round each flange."""
    r = radius
    turned(part, c, [(r * 1.1, -.003), (r * 1.1, .0004)], "Black", 16)
    turned(part, c, [(r, 0), (r, .0006), (.81 * r, .0015)], n=16)
    a = plan_dir(angle)
    slot = np.array([[-.74, -.10], [.74, -.10], [.74, .10], [-.74, .10]]) * r
    part.add(*deck.slab(slot, c, a, np.cross(UP, a), UP, .0012, .0017), "Black")


def mooring_base(part, o, heading):
    """Four-hole base on a thin bedding layer following the local sheer and camber."""
    u = plan_dir(heading)
    v = np.cross(UP, u)
    def surface(p):
        return centre(p[0], p[1])
    for slot, levels in (("Black", [(-.004, 1.04), (.003, 1.04)]),
                         ("Bronze", [(.002, 1), (.009, 1), (.012, .95)])):
        rings = []
        outline = deck.rrect(0, 0, .226, .104, .026, n=5)
        for height, scale in levels:
            rings.append(np.array([surface(o + scale * (a * u + b * v)) + height * UP for a, b in outline]))
        part.add(*deck.loft_rings(rings), slot)
    for i in (-1, 1):
        for j in (-1, 1):
            screw(part, surface(o + i * .072 * u + j * .036 * v) + .012 * UP,
                  .008, heading + 30 * i + 12 * j)


def deck_cap(part, c, chain=False):
    """Bolted flange, dark parting line, bright rolled edge and two key sockets."""
    if chain:
        spec = HW["chain_pipe"]
        r, shoulder, crown = spec["neck_r"] + .004, spec["height"] - .025, spec["height"]
        bolt_circle, bolt_z = spec["flange_r"] - .015, .012
    else:
        spec = HW["cowls"]
        r, shoulder, crown = spec["pipe_r"] + .016, .021, .039
        bolt_circle, bolt_z = spec["flange_r"] - .013, .0145
    for j in range(6):
        a = 60 * j + 15
        screw(part, c + bolt_circle * plan_dir(a) + bolt_z * UP, .005, a + 31 * j)
    edge = c + shoulder * UP
    turned(part, edge, [(r-.002, -.003), (r+.001, -.003), (r+.001, .001), (r-.002, .001)],
           "Black", 48, ring=True)
    turned(part, edge, [(r-.002, .001), (r+.002, .001), (r+.002, .004),
                        (r+.001, .006), (r-.002, .006)], n=48, ring=True)
    # Flat raised centre gives the key a square seat on the domed cap.
    flat = c + crown * UP
    turned(part, flat, [(.045, -.010), (.045, .0005), (.042, .003)], "Bronze", 48)
    for sign in (-1, 1):
        socket = flat + sign * .027 * X
        turned(part, socket, [(.009, .002), (.009, .004), (.008, .005), (.006, .005), (.006, .002)],
               n=20, ring=True)
        turned(part, socket, [(.0062, .002), (.0062, .0033)], "Black", 20)


def winch_trim(part, c, size):
    """A replaceable bright pawl band, four radial retainers and a polished socket bezel."""
    sz = W["sizes"][size]
    r = sz["drum_r"] + sz["lip"] + .012
    band = c + sz["skirt_h"] * UP
    turned(part, band, [(r-.002, 0), (r+.002, 0), (r+.002, .018), (r-.002, .018)], "Black", 48, True)
    turned(part, band, [(r, .002), (r+.004, .002), (r+.005, .004), (r+.005, .014),
                        (r+.004, .016), (r, .016)], n=48, ring=True)
    for a in range(45, 360, 90):
        axis = plan_dir(a)
        pin = band + .009 * UP + (r + .005) * axis
        part.add(*deck.revolve([(.004, -.001), (.004, .001), (.003, .002)], pin, axis, UP, 8), "Bronze")
    cap = band + (.018 + sz["drum_h"] + .010 + sz["cap_h"]) * UP
    turned(part, cap, [(.024, -.004), (.032, -.004), (.031, .002), (.029, .003),
                       (.024, .003)], n=32, ring=True)


def port_trim():
    """Bronze keeper, dark bedding and six flush slotted heads on the doghouse rim."""
    d = deck.DK["doghouse"]
    x, L, W, r = d["x"], d["length"], d["width"], d["corner"]
    k = np.tan(np.radians(d["tumblehome_deg"]))
    shape = deck.rshape_dense(x, 0., L, W, r, 8)
    walls = deck.HouseWalls(shape, x, L, W, r, d["door_width"]+.005,
                            lambda zz: -k * (np.asarray(zz) - deck.centre_z(x)))
    trim = SparPart("GamePortTrim")
    sample = SparPart("GamePortSample")
    for i, (station, z, size, _) in enumerate(deck.doghouse_openings(d, walls)):
        o, u, v, n = walls.frame(station, z)
        w, h, radius = size
        def rim(a):
            return deck.rrect(0., 0., w+2*a, h+2*a, radius+a, 4)
        def put(data, slot):
            trim.add(*data, slot)
            if not i:
                sample.add(*data, slot)
        if not i:
            sample.add(*deck.slab(rim(.004), o, u, v, n, -.004, .002), "CabinWindow")
            sample.add(*deck.ring_slab(rim(.018), rim(0.), o, u, v, n, -.004, .007), "Bronze")
        put(deck.ring_slab(rim(.001), rim(-.004), o, u, v, n, .001, .005), "Black")
        profile = [(.004,.006),(.004,.008),(.002,.009),(-.0005,.009),(-.0015,.007),(-.0015,.004)]
        rows = [o + a[:, :1]*u + a[:, 1:]*v + b*n for a,b in [(rim(t), depth) for t,depth in profile]]
        put(deck.loft_rings(rows, closed=True), "Gilt")
        for side in (-1, 1):
            for j in (-1, 0, 1):
                c = o + u*j*(w*.5-radius) + side*v*(h*.5+.011)
                put(deck.revolve([(.004,.006),(.004,.0075),(.003,.008)], c, n, u, 12), "Gilt")
                a = .57*(j+side)
                blade = np.cos(a)*u + np.sin(a)*v
                slot = np.array([[-3.,-.45],[3.,-.45],[3.,.45],[-3.,.45]])*.001
                put(deck.slab(slot, c, blade, np.cross(n,blade), n, .0078, .0082), "Black")
    return trim, sample


def trim_parts():
    yield from port_trim()
    part = SparPart("GameDeckTrim")
    for sd, _ in SIDES:
        for spec in HW["cleats"]["places"].values():
            x, y = spec["at"]
            mooring_base(part, centre(x, sd * y), sd * spec["deg"])
        for spec in HW["cowls"]["places"].values():
            x, y = spec["at"]
            deck_cap(part, centre(x, sd * y))
    deck_cap(part, centre(*HW["chain_pipe"]["at"]), chain=True)
    yield part
    part = SparPart("GameCapstanTrim")
    for name, spec in RN["winches"].items():
        if name == "note" or spec["size"] == "reel":
            continue
        x, y = spec["at"]
        for sign in ((1, -1) if spec.get("both_sides") else (1,)):
            winch_trim(part, centre(x, sign * y) + spec["pad"] * UP, spec["size"])
    yield part


def build_deck_detail():
    from bluebonnet_tackle import mesh_object
    for part in trim_parts():
        mesh_object(part)

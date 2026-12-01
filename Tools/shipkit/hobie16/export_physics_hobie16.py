"""Writes Source/SailingPhysics/Private/Hobie16HullData.inl from the rebuilt Hobie 16 (slice 9, docs/hobie16-10): the
game's physics floats, heels, drags and steers on the model's own hulls, kick-up rudders and sail plan.

    python3 -I Tools/shipkit/hobie16/export_physics_hobie16.py          writes the .inl and prints what it measured
    python3 -I Tools/shipkit/hobie16/export_physics_hobie16.py --check  writes nothing; exits non-zero if the .inl on
                                                                        disk is not what this script writes

Edit the slice's JSON (lines_hobie16, rudder_hobie16, rig_hobie16, sails_hobie16, specs_hobie16) or this script, never
the .inl. It only reads the other scripts here, so their inputs stay theirs. Needs numpy (no Blender).

What it writes (game body frame: X forward, Y starboard, Z up, metres, origin amidships on the design waterline with
her two crew aboard):
  kH16Sections        one hull's half sections, transom to stem, keel (Y 0) to the deck edge. The physics' sections are
                      symmetric about the hull's centreline and the rebuild's are not (the inboard face is narrower,
                      straighter and fuller: hull_hobie16.section), so each is the two faces averaged at every height:
                      the section's breadth, and so its area, volume and waterplane, are the drawing's at every height.
                      The faces' offset moves the hull's centre out by kH16HullOffset (the waterline's mean). Above
                      the greatest breadth the crowned deck becomes a wall of the same area (the physics' sections
                      can't narrow again), so a buried bow holds the drawing's volume too.
  hull particulars    LWL, waterline beam, a hull's canoe volume and the boat's centre of buoyancy, the wetted area
                      coefficient (each face's girth under the waterline), the stand-in fit the water's hull clip and
                      BoatExport read, and the hull's lateral plane (its centroid)
  kH16RudderKick      a kick-up rudder from down (0) to kicked up (1, rudder_hobie16.json blade.kick_up_deg about its
                      pin through the castings): the blade's area under the waterline, its centre and its lowest point
  rig and sails       the mast's heel and head, the main and jib's corners and areas as sails_hobie16 solves them
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
OUT = os.path.join(ROOT, "Source", "SailingPhysics", "Private", "Hobie16HullData.inl")

import numpy as np  # noqa: E402

import hull_hobie16 as H  # noqa: E402

N_STATIONS = 31
N_GIRTH = 16            # 17 points keel to greatest breadth, then the deck edge: 18 a section
N_KICK = 11
GRID = 0.003            # m: the raster the kick table's areas are measured on


def fmt(v, digits=4):
    s = ("%%.%df" % digits) % float(v)
    s = s.rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


# ------------------------------------------------------------------ hull

def superellipse_quadrant(p):
    """Area of the quadrant |y|^p + |z|^p <= 1 (y, z >= 0)."""
    return math.gamma(1 + 1 / p) ** 2 / math.gamma(1 + 2 / p)


def faces(x, n=N_GIRTH):
    """The bottom from the keel to the greatest breadth, as hull_hobie16.section draws it: z, the outboard face's
    half breadth and the inboard face's, at the same girth parameter (both faces share their heights)."""
    zk, zm = H.keel_z(x), H.max_beam_z(x)
    a, a_in = H.half_beam(x), H.inboard_plan(x)
    py, pz = H.bottom_power(x), H.SEC["bottom_power_z"]
    th = np.linspace(0.0, math.pi / 2, n + 1)
    z = zm - (zm - zk) * np.cos(th) ** (2 / pz)
    y_out = a * np.sin(th) ** (2 / py)
    y_in = a_in * np.sin(th) ** (2 / (py * H.SEC["inboard_power"]))
    return z, y_out, y_in


def deck_wall(x):
    """The deck edge's height: the crown over the greatest breadth as a wall of the same area (both faces' deck is a
    superellipse of power deck_power from the greatest breadth to the top)."""
    zm, zt = H.max_beam_z(x), H.top_z(x)
    return zm + (zt - zm) * superellipse_quadrant(H.SEC["deck_power"])


def sections():
    out = []
    for x in H.stations(N_STATIONS):
        z, yo, yi = faces(x)
        ys = list(0.5 * (yo + yi))
        zs = list(z)
        ys.append(ys[-1])
        zs.append(deck_wall(x))
        for i in range(1, len(ys)):          # never decreasing, as FHullShape wants
            ys[i] = max(ys[i], ys[i - 1])
            zs[i] = max(zs[i], zs[i - 1] + 1e-5)
        out.append((float(x), zs[-1], ys, zs))
    return out


def offset_at_waterline():
    """The faces' mean offset (outboard positive) where the hull meets the waterline, weighted by its breadth there:
    how far the symmetric hull's centreline sits outboard of the drawing's."""
    lo, hi = H.waterline_ends(0.0)
    s = w = 0.0
    for x in np.linspace(lo, hi, 161)[1:-1]:
        z, yo, yi = faces(x, 400)
        if z[0] >= 0.0 or z[-1] <= 0.0:
            continue
        o, i = float(np.interp(0.0, z, yo)), float(np.interp(0.0, z, yi))
        s += 0.5 * (o - i) * (o + i)
        w += o + i
    return s / w if w else 0.0


def section_volume(secs, zcut=0.0, n=600):
    """One hull's volume below zcut from the exported half sections (straight between stations, as the physics reads
    them), and its centre (x, z)."""
    xs = [s[0] for s in secs]
    vol = mx = mz = 0.0
    grid = np.linspace(xs[0], xs[-1], n + 1)
    for x in (grid[:-1] + grid[1:]) / 2:
        i = max(0, min(int(np.searchsorted(xs, x)) - 1, len(xs) - 2))
        t = (x - xs[i]) / (xs[i + 1] - xs[i])
        ys = np.array(secs[i][2]) * (1 - t) + np.array(secs[i + 1][2]) * t
        zs = np.array(secs[i][3]) * (1 - t) + np.array(secs[i + 1][3]) * t
        a = m = 0.0
        for k in range(len(ys) - 1):
            z0, z1 = zs[k], min(zs[k + 1], zcut)
            if z0 >= zcut:
                break
            if z1 <= z0:
                continue
            y1 = ys[k] + (ys[k + 1] - ys[k]) * (z1 - z0) / (zs[k + 1] - z0)
            da = (z1 - z0) * (ys[k] + y1)          # both sides
            a += da
            m += da * 0.5 * (z0 + z1)
        dx = grid[1] - grid[0]
        vol += a * dx
        mx += a * dx * x
        mz += m * dx
    return vol, (mx / vol, mz / vol) if vol else (0.0, 0.0)


def wetted_area(n=500):
    """One hull's wetted area: both faces' girth under the design waterline, integrated along her (m^2). The transom's
    immersed face is left out (no flow along it)."""
    lo, hi = H.waterline_ends(0.0)
    xs = np.linspace(lo, hi, n + 1)
    total = 0.0
    for x in (xs[:-1] + xs[1:]) / 2:
        p = H.section(x, 96)
        g = 0.0
        for k in range(len(p)):
            (y0, z0), (y1, z1) = p[k], p[(k + 1) % len(p)]
            if z0 >= 0.0 and z1 >= 0.0:
                continue
            if z0 > 0.0:
                t = z1 / (z1 - z0)
                y0, z0 = y1 + (y0 - y1) * t, 0.0
            elif z1 > 0.0:
                t = z0 / (z0 - z1)
                y1, z1 = y0 + (y1 - y0) * t, 0.0
            g += math.hypot(y1 - y0, z1 - z0)
        total += g * (xs[1] - xs[0])
    return total


def lateral_plane(n=400):
    """A hull's immersed profile (keel line to the waterline): its area and centroid (x, z)."""
    lo, hi = H.waterline_ends(0.0)
    xs = np.linspace(lo, hi, n + 1)
    a = mx = mz = 0.0
    for x in (xs[:-1] + xs[1:]) / 2:
        d = -H.keel_z(x)
        if d <= 0:
            continue
        a += d
        mx += d * x
        mz += d * (-0.5 * d)
    return a * (xs[1] - xs[0]), mx / a, mz / a


def stand_in(secs, cy):
    """The parametric hull fit (FHullShape's formula fields) that the hull clip and BoatExport read with stations."""
    xs = np.linspace(H.TRANSOM_X, H.STEM_X, 401)
    hb = [0.5 * (H.half_beam(x) + H.inboard_plan(x)) for x in xs]
    i_max = int(np.argmax(hb))
    sh = [deck_wall(x) for x in xs]
    i_low = int(np.argmin(sh))
    return {
        "MaxHalfBeam": hb[i_max], "MaxBeamX": float(xs[i_max]), "AftLength": float(xs[i_max] - H.TRANSOM_X),
        "TransomBeamLoss": hb[i_max] - 0.5 * (H.half_beam(H.TRANSOM_X + 0.01) + H.inboard_plan(H.TRANSOM_X + 0.01)),
        "SheerZ": sh[i_low], "SheerRise": deck_wall(H.STEM_X - 0.05) - sh[i_low], "SheerRiseFromX": float(xs[i_low]),
        "OutsideHalfBeam": max(cy + H.half_beam(x) for x in xs),
    }


# ------------------------------------------------------------------ rudders

def inside(poly, x, z):
    c = False
    n = len(poly)
    for i in range(n):
        (x0, z0), (x1, z1) = poly[i], poly[(i + 1) % n]
        if (z0 > z) != (z1 > z):
            if x < x0 + (z - z0) * (x1 - x0) / (z1 - z0):
                c = not c
    return c


def raster(poly, keep):
    """Area, centroid and centre of pressure x of the part of `poly` where keep(x, z), on a GRID raster. The centre of
    pressure is each row's quarter chord, weighted by the row's chord."""
    x0, x1 = min(p[0] for p in poly), max(p[0] for p in poly)
    z0, z1 = min(p[1] for p in poly), max(p[1] for p in poly)
    a = mx = mz = cp = 0.0
    nx, nz = int((x1 - x0) / GRID) + 1, int((z1 - z0) / GRID) + 1
    for j in range(nz):
        z = z0 + (j + 0.5) * GRID
        row = [x0 + (i + 0.5) * GRID for i in range(nx)]
        row = [x for x in row if keep(x, z) and inside(poly, x, z)]
        if not row:
            continue
        a += len(row)
        mx += sum(row)
        mz += z * len(row)
        cp += (max(row) - 0.25 * (max(row) - min(row))) * len(row)
    if a == 0:
        return 0.0, (0.0, 0.0), 0.0
    return a * GRID * GRID, (mx / a, mz / a), cp / a


def turn(poly, ang, about):
    """Turn the (x, z) outline by ang (radians) about the pin: positive swings the blade (below the pin) aft and up."""
    c, s = math.cos(-ang), math.sin(-ang)
    px, pz = about
    return [(px + (x - px) * c - (z - pz) * s, pz + (x - px) * s + (z - pz) * c) for x, z in poly]


def rudders():
    import rudder_hobie16 as RU
    B = RU.R["blade"]
    L = RU.layout()
    rings = RU.blade_rings(B, L["ax"])
    le = [(float(r[:, 0].max()), float(r[0, 2])) for r in rings]
    te = [(float(r[:, 0].min()), float(r[0, 2])) for r in rings]
    outline = le + te[::-1]
    pin = (L["ax"] - 0.02, L["uc"][0] + 0.01)          # the kick-up pin through both castings (rudder_hobie16.build)
    up = math.radians(B["kick_up_deg"])
    rows = []
    for k in range(N_KICK):
        f = k / (N_KICK - 1)
        p = turn(outline, f * up, pin)
        area, (_, cz), cx = raster(p, lambda x, z: z < 0.0)
        if area == 0.0 and rows:              # clear of the water: keep the last centre (the physics lerps to it)
            cx, cz = rows[-1][2], rows[-1][3]
        tx, tz = min(p, key=lambda q: q[1])
        rows.append((f, area, cx, cz, tx, tz))
    wet = [r for r in rings if r[0, 2] < 0.0]
    chord = float(np.mean([r[:, 0].max() - r[:, 0].min() for r in wet]))
    return {"rows": rows, "pin": pin, "axis_x": L["ax"], "y": L["yr"], "chord": chord, "kick_up_deg": B["kick_up_deg"],
            "span": -B["tip_z"]}


# ------------------------------------------------------------------ rig and sails

def rig_and_sails():
    import rig_hobie16 as RG
    import sails_hobie16 as SA
    Sv = SA.solve()
    S = Sv["rig"]
    out = {"mast_x": float(S["heel"][0]), "heel_z": float(S["heel"][2]),
           "masthead": [float(v) for v in S["heel"] + RG.G["mast"]["length_m"] * RG.axis(S["rake"])],
           "mast_chord": RG.G["mast"]["chord_m"], "mast_width": RG.G["mast"]["width_m"], "rake_deg": math.degrees(S["rake"])}
    for name in ("main", "jib"):
        s, spec = Sv[name], SA.SA[name]
        head = s["tack"] + s["luff"] * s["luff_dir"]
        rows = s["rows"]
        top = rows[-1][0]
        # The physics' strips: chord = lerp(foot, head, h) + roach x foot x sin(pi h); the roach fitted to the drawing's
        # chords at its battens (least squares)
        foot, hc = spec["foot_m"], spec["head_chord_m"]
        num = den = 0.0
        for v, c, *_ in rows[1:-1]:
            h = v / top
            b = foot * math.sin(math.pi * h)
            num += b * (c - (foot + (hc - foot) * h))
            den += b * b
        out[name] = {"tack": [float(v) for v in s["tack"]], "head": [float(v) for v in head], "foot": foot, "head_chord": hc,
                     "roach": num / den if den else 0.0, "area": float(s["area"]), "ce": [float(v) for v in s["ce"]]}
    return out


# ------------------------------------------------------------------ main

def build():
    depth = H.solve_depth()
    hy = H.hydrostatics()
    secs = sections()
    off = offset_at_waterline()
    cy = H.CARD["game"]["hull_center_y_m"] + off
    vol1, (cbx, cbz) = section_volume(secs)
    wet = wetted_area()
    lo, hi = hy["waterline_x"]
    lwl = hi - lo
    wcoef = wet / math.sqrt(vol1 * lwl)
    fit = stand_in(secs, cy)
    lat = lateral_plane()
    ru = rudders()
    rs = rig_and_sails()
    stock_to_cp = ru["axis_x"] - ru["rows"][0][2]

    L = [
        "// Generated by Tools/shipkit/hobie16/export_physics_hobie16.py from the rebuilt Hobie 16 (docs/hobie16-10): do not edit.",
        "// Body frame metres (X forward, Y starboard, Z up, origin amidships on the design waterline, her two crew aboard).",
        "// One hull's half sections (both hulls take them), transom to stem, keel (Y 0) to the deck edge: the drawing's two",
        "// faces averaged at every height (hull_hobie16.section is asymmetric), the crowned deck as a wall of the same area.",
        "// hull_hobie16: keel depth %.4f m, both hulls %.4f m^3, CB x %.3f z %.3f, LWL %.3f (x %.3f to %.3f), waterline breadth %.3f."
        % (depth, hy["volume_m3"], hy["cb"][0], hy["cb"][1], lwl, lo, hi, hy["beam_wl_hull"]),
        "// The sections: a hull %.4f m^3 (both %.4f), CB x %.3f z %.3f." % (vol1, 2 * vol1, cbx, cbz),
        "",
        "constexpr int kH16Stations = %d;" % len(secs),
        "constexpr int kH16SectionPoints = %d;" % len(secs[0][2]),
        "constexpr double kH16HullCenterY = %s;    // the drawing's 0.935 plus the faces' mean offset at the waterline, %s" % (fmt(cy), fmt(off)),
        "constexpr double kH16CanoeVolume = %s;    // m^3 under the DWL, one hull" % fmt(vol1, 5),
        "constexpr double kH16BuoyancyX = %s; constexpr double kH16BuoyancyZ = %s;" % (fmt(cbx), fmt(cbz)),
        "constexpr double kH16WaterlineMidX = %s; constexpr double kH16WaterlineHalfLength = %s;" % (fmt(0.5 * (lo + hi)), fmt(0.5 * lwl)),
        "constexpr double kH16WaterlineBeam = %s;  // one hull's breadth at the waterline" % fmt(hy["beam_wl_hull"], 3),
        "constexpr double kH16LengthOverall = %s; constexpr double kH16Beam = %s;   // outside the hulls"
        % (fmt(H.STEM_X - H.TRANSOM_X, 3), fmt(2 * fit["OutsideHalfBeam"], 3)),
        "// Wetted area: a hull's two faces' girth under the DWL, %.3f m^2 = coef x sqrt(volume x LWL)." % wet,
        "constexpr double kH16WettedAreaCoef = %s;" % fmt(wcoef, 3),
        "// The formula's stand-in fit (the hull clip's and BoatExport's): widest at x %.2f, deck edge lowest at x %.2f." % (fit["MaxBeamX"], fit["SheerRiseFromX"]),
        "constexpr double kH16MaxHalfBeam = %s; constexpr double kH16MaxBeamX = %s; constexpr double kH16AftLength = %s; constexpr double kH16TransomBeamLoss = %s;"
        % (fmt(fit["MaxHalfBeam"]), fmt(fit["MaxBeamX"], 3), fmt(fit["AftLength"], 3), fmt(fit["TransomBeamLoss"])),
        "constexpr double kH16SheerZ = %s; constexpr double kH16SheerRise = %s; constexpr double kH16SheerRiseFromX = %s;"
        % (fmt(fit["SheerZ"]), fmt(fit["SheerRise"]), fmt(fit["SheerRiseFromX"], 3)),
        "// A hull's immersed profile, keel line to the DWL: %.3f m^2, its centroid x %.3f z %.3f." % lat,
        "constexpr double kH16ProfileArea = %s; constexpr double kH16ProfileX = %s; constexpr double kH16ProfileZ = %s;"
        % (fmt(lat[0]), fmt(lat[1], 3), fmt(lat[2], 3)),
        "",
        "// Kick-up rudders on the transoms' middles (y %s), the pintles' line x %s: each blade turned aft and up about its pin"
        % (fmt(ru["y"], 3), fmt(ru["axis_x"], 3)),
        "// (x %s, z %s) through %s deg, 0 down to 1 kicked up: its area under the DWL (m^2), its centre (x at the quarter"
        % (fmt(ru["pin"][0]), fmt(ru["pin"][1], 3), fmt(ru["kick_up_deg"])),
        "// chord, z the centroid), the lowest point. Mean wet chord %s m; the centre of pressure %s m aft of the pintles."
        % (fmt(ru["chord"], 3), fmt(stock_to_cp, 3)),
        "constexpr double kH16RudderY = %s; constexpr double kH16RudderChord = %s; constexpr double kH16RudderStockToCP = %s; constexpr double kH16RudderKickDeg = %s;"
        % (fmt(ru["y"], 3), fmt(ru["chord"], 3), fmt(stock_to_cp, 3), fmt(ru["kick_up_deg"])),
        "struct FH16RudderKick { double Kick, Area, X, Z, TipX, TipZ; };",
        "constexpr int kH16RudderKickPoints = %d;" % len(ru["rows"]),
        "const FH16RudderKick kH16RudderKick[kH16RudderKickPoints] = {",
    ]
    for r in ru["rows"]:
        L.append("\t{ %s }," % ", ".join(fmt(v) for v in r))
    m, j = rs["main"], rs["jib"]
    L += [
        "};",
        "",
        "// Rig (rig_hobie16): the rotating mast's heel on the step's ball, its head raked %.1f deg aft (solved from the wire" % rs["rake_deg"],
        "// lengths), its section %s x %s m. Sails (sails_hobie16): each corner as drawn, the main's roach fitted to its battens."
        % (fmt(rs["mast_chord"], 3), fmt(rs["mast_width"], 3)),
        "constexpr double kH16MastX = %s; constexpr double kH16MastHeelZ = %s; constexpr double kH16MastheadX = %s; constexpr double kH16MastheadZ = %s;"
        % (fmt(rs["mast_x"], 3), fmt(rs["heel_z"], 3), fmt(rs["masthead"][0], 3), fmt(rs["masthead"][2], 3)),
        "constexpr double kH16MastChord = %s; constexpr double kH16MastWidth = %s;" % (fmt(rs["mast_chord"], 3), fmt(rs["mast_width"], 3)),
        "constexpr double kH16MainTackX = %s; constexpr double kH16MainTackZ = %s; constexpr double kH16MainHeadX = %s; constexpr double kH16MainHeadZ = %s;"
        % (fmt(m["tack"][0], 3), fmt(m["tack"][2], 3), fmt(m["head"][0], 3), fmt(m["head"][2], 3)),
        "constexpr double kH16MainFoot = %s; constexpr double kH16MainHeadChord = %s; constexpr double kH16MainRoach = %s; constexpr double kH16MainArea = %s;"
        % (fmt(m["foot"], 3), fmt(m["head_chord"], 3), fmt(m["roach"], 3), fmt(m["area"], 3)),
        "constexpr double kH16JibTackX = %s; constexpr double kH16JibTackZ = %s; constexpr double kH16JibHeadX = %s; constexpr double kH16JibHeadZ = %s;"
        % (fmt(j["tack"][0], 3), fmt(j["tack"][2], 3), fmt(j["head"][0], 3), fmt(j["head"][2], 3)),
        "constexpr double kH16JibFoot = %s; constexpr double kH16JibHeadChord = %s; constexpr double kH16JibArea = %s;"
        % (fmt(j["foot"], 3), fmt(j["head_chord"], 3), fmt(j["area"], 3)),
        "",
        "struct FH16Section { double X, Sheer; double Y[kH16SectionPoints], Z[kH16SectionPoints]; };",
        "const FH16Section kH16Sections[kH16Stations] = {",
    ]
    for x, sh, ys, zs in secs:
        L.append("\t{ %s, %s, { %s }, { %s } }," % (fmt(x), fmt(sh), ", ".join(fmt(v) for v in ys), ", ".join(fmt(v) for v in zs)))
    L.append("};")
    report = {"depth": depth, "hydro": hy, "vol1": vol1, "cb": (cbx, cbz), "offset": off, "cy": cy, "wet": wet,
              "wcoef": wcoef, "fit": fit, "lat": lat, "rudders": ru, "stock_to_cp": stock_to_cp, "rig": rs}
    return "\n".join(L) + "\n", report


def main():
    text, r = build()
    if "--check" in sys.argv:
        cur = open(OUT).read() if os.path.exists(OUT) else ""
        if cur != text:
            print("Hobie16HullData.inl is stale: rerun Tools/shipkit/hobie16/export_physics_hobie16.py")
            return 1
        print("Hobie16HullData.inl is current")
        return 0
    with open(OUT, "w") as f:
        f.write(text)
    hy = r["hydro"]
    print("wrote", os.path.relpath(OUT, ROOT))
    print("drawing: keel depth %.4f, both hulls %.4f m^3, CB x %+.3f z %+.3f, LWL %.3f"
          % (r["depth"], hy["volume_m3"], hy["cb"][0], hy["cb"][1], hy["lwl"]))
    print("sections: a hull %.4f m^3 (both %.4f, %+.2f%%), CB x %+.3f z %+.3f; centre y %.4f (offset %+.4f)"
          % (r["vol1"], 2 * r["vol1"], 100 * (2 * r["vol1"] / hy["volume_m3"] - 1), r["cb"][0], r["cb"][1], r["cy"], r["offset"]))
    print("wetted %.3f m^2 a hull (coef %.3f); profile %.3f m^2 at x %.3f z %.3f" % (r["wet"], r["wcoef"], *r["lat"]))
    f = r["fit"]
    print("fit: half beam %.3f at x %.2f, outside beam %.3f, deck edge %.3f rising %.3f" % (f["MaxHalfBeam"], f["MaxBeamX"], 2 * f["OutsideHalfBeam"], f["SheerZ"], f["SheerRise"]))
    ru = r["rudders"]
    print("rudders: chord %.3f, stock to CP %.3f, pin %s" % (ru["chord"], r["stock_to_cp"], [round(v, 3) for v in ru["pin"]]))
    for k in ru["rows"]:
        print("  kick %.1f  area %.4f at (%.3f, %.3f)  tip (%.3f, %.3f)" % k)
    rs = r["rig"]
    print("rig: mast x %.3f heel %.3f head %s; main %s; jib %s" % (rs["mast_x"], rs["heel_z"], [round(v, 3) for v in rs["masthead"]],
          {k: v for k, v in rs["main"].items() if k != "ce"}, {k: v for k, v in rs["jib"].items() if k != "ce"}))
    return 0


if __name__ == "__main__":
    sys.exit(main())

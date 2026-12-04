"""Writes Source/SailingPhysics/Private/Lagoon42HullData.inl from the rebuilt Lagoon 42 (slice 12, docs/lagoon42-13):
the game's physics floats, heels, drags and steers on the model's own hulls, keels, rudders and sail plan, as the
Catalina 22's slice 10 did (Tools/shipkit/catalina22/export_physics_c22.py).

    python3 -I Tools/shipkit/lagoon42/physics_inl_lagoon42.py          writes the .inl and prints what it measured
    python3 -I Tools/shipkit/lagoon42/physics_inl_lagoon42.py --check  writes nothing; exits non-zero if the .inl
                                                                       on disk is not what this script writes

Edit the slice's JSON (lines, appendages, rig, sails, cockpit) or this script, never the .inl. It only reads the other
scripts here (hull, appendages, rig, sails, and export_physics_lagoon42's stations), so their inputs stay theirs.

What it writes (game body frame: X forward, Y starboard, Z up, metres, origin amidships on the game's waterline with
her 15.5 t aboard):
  kL42Sections        one hull's half sections, transom to stem, keel (Y 0) to the shell's top on its outboard side,
                      about the hull's own centreline (the physics sets two at +/- kL42HullCenterY): the stations and
                      girth fractions export_physics_lagoon42.py hands the physics thread, at the solved canoe depth
  hull particulars    LWL, one hull's waterline beam, both hulls' canoe volume and centre of buoyancy, one hull's
                      wetted area coefficient, and the parametric stand-in fit the water's hull clip and BoatExport read
  keels and rudders   each keel's and rudder's area under its hull, its centre of pressure (each row's quarter chord)
                      and centroid height, its lowest point, the rudder stock; the appendages' fixed volume and centre
  engines             the saildrives' propeller axes
  rig and sails       the mast, the gooseneck, the main between the boom and the head, the self-tacker's and the
                      Code 0's corners and areas, the boom stop (the caps)
  helm                the seated helmsman's eye at the raised port helm (cockpit_lagoon42.json)
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
OUT = os.path.join(ROOT, "Source", "SailingPhysics", "Private", "Lagoon42HullData.inl")

import hull_lagoon42 as H  # noqa: E402
import export_physics_lagoon42 as EX  # noqa: E402

N_STATIONS = 61          # export_physics_lagoon42's defaults: the sections the physics thread was handed
N_POINTS = 25
GRID = 0.004             # m: the raster the foils' areas are measured on


def fmt(v, digits=4):
    s = ("%%.%df" % digits) % v
    s = s.rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


# ------------------------------------------------------------------ hull

def sections():
    out = []
    fs = EX.girths(N_POINTS)
    for x in EX.station_xs(N_STATIONS):
        pts = [H.section(x, f) for f in fs]
        ys = [p[0] for p in pts]
        for i in range(1, len(ys)):          # never decreasing, as FHullShape wants
            ys[i] = max(ys[i], ys[i - 1])
        zs = [p[1] for p in pts]
        out.append((x, zs[-1], ys, zs))
    return out


def wetted_area_one_hull(n=400, m=240):
    """One hull's girth under the waterline, both sides, integrated along her (m^2); the transom's face left out."""
    total = 0.0
    dx = (H.STEM_X - H.TRANSOM_X) / n
    for i in range(n):
        x = H.TRANSOM_X + (i + 0.5) * dx
        if H.keel_z(x) >= 0:
            continue
        g = 0.0
        prev = H.section(x, 0.0)
        for k in range(1, m + 1):
            cur = H.section(x, H.girth(k, m))
            (y0, z0), (y1, z1) = prev, cur
            prev = cur
            if z0 >= 0.0:
                break
            if z1 > 0.0:
                t = -z0 / (z1 - z0)
                y1, z1 = y0 + (y1 - y0) * t, 0.0
            g += math.hypot(y1 - y0, z1 - z0)
        total += 2.0 * g * dx
    return total


def stand_in():
    xs = [H.TRANSOM_X + (H.STEM_X - H.TRANSOM_X) * i / 400 for i in range(401)]
    hb = [H.section(x, 1.0)[0] for x in xs]
    i_max = max(range(len(xs)), key=lambda i: hb[i])
    sh = [H.sheer_z(x) for x in xs]
    i_low = min(range(len(xs)), key=lambda i: sh[i])
    return {
        "MaxHalfBeam": hb[i_max], "MaxBeamX": xs[i_max], "AftLength": xs[i_max] - H.TRANSOM_X,
        "TransomBeamLoss": hb[i_max] - H.section(H.TRANSOM_X + 0.01, 1.0)[0],
        "SheerZ": sh[i_low], "SheerRise": H.sheer_z(H.STEM_X - 0.01) - sh[i_low], "SheerRiseFromX": xs[i_low],
    }


# ------------------------------------------------------------------ foils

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
    """Area, centroid z, centre of pressure x (each row's quarter chord, weighted by its chord) and the lowest row's
    leading and trailing x, of the part of `poly` where keep(x, z)."""
    x0, x1 = min(p[0] for p in poly), max(p[0] for p in poly)
    z0, z1 = min(p[1] for p in poly), max(p[1] for p in poly)
    a = mz = cp = 0.0
    nx, nz = int((x1 - x0) / GRID) + 1, int((z1 - z0) / GRID) + 1
    low = None
    for j in range(nz):
        z = z0 + (j + 0.5) * GRID
        row = [x0 + (i + 0.5) * GRID for i in range(nx)]
        row = [x for x in row if keep(x, z) and inside(poly, x, z)]
        if not row:
            continue
        if low is None and max(row) - min(row) > 0.25 * (x1 - x0):
            low = (max(row), min(row))     # the flat bottom's ends, past the rounded corners
        a += len(row)
        mz += z * len(row)
        cp += (max(row) - 0.25 * (max(row) - min(row))) * len(row)
    return a * GRID * GRID, mz / a, cp / a, low


def foils():
    import appendages_lagoon42 as A
    ko = A.keel_outline()
    k_area, k_z, k_cp, k_low = raster(ko, lambda x, z: z < H.keel_z(x))
    k_root = sum(H.keel_z(x) for x in A.KEEL["root_x"]) / 2
    ro = A.rudder_outline()
    gap = A.RUD["gap"]
    r_area, r_z, r_cp, _ = raster(ro, lambda x, z: z < H.keel_z(x) - gap)
    nb = A.numbers()
    kv, rv, sv = nb["keel"]["volume"], nb["rudder"]["volume"], nb["saildrive_volume"]
    sd_x = A.SD["le_x"] - 0.5 * A.SD["chord"]
    sd_z = 0.5 * (H.keel_z(sd_x) + A.sd_axis_z())
    kx = nb["keel"]["centroid_x"]
    rx = nb["rudder"]["centroid_x"]
    app_v = 2 * (kv + rv + sv)
    app_x = 2 * (kv * kx + rv * rx + sv * sd_x) / app_v
    app_z = 2 * (kv * k_z + rv * r_z + sv * sd_z) / app_v
    return {
        "keel_area": k_area, "keel_x": k_cp, "keel_z": k_z, "keel_tip_z": A.TIP_Z, "keel_root_z": k_root,
        "keel_lead_x": k_low[0], "keel_trail_x": k_low[1],
        "rudder_area": r_area, "rudder_x": r_cp, "rudder_z": r_z, "rudder_tip_z": A.RUD["tip_z"],
        "rudder_stock_x": A.RUD["stock_x"], "rudder_top_z": H.keel_z(A.RUD["stock_x"]) - gap,
        "app_v": app_v, "app_x": app_x, "app_z": app_z,
        "prop_x": A.SD["prop"]["x"], "prop_z": A.sd_axis_z(), "prop_d": A.SD["prop"]["diameter"],
    }


# ------------------------------------------------------------------ rig and sails

def rig_and_sails():
    import rig_lagoon42 as R
    import sails_lagoon42 as S
    jt, jh, jc, _, _ = S.jib_corners()
    ct, ch, cc, _, _ = S.code0_corners()
    foot = lambda a, b: math.sqrt(sum((float(a[i]) - float(b[i])) ** 2 for i in range(3)))
    return {
        "mast_x": R.MAST_X, "masthead_z": R.TRUCK_Z, "mast_chord": R.MS["chord"],
        "boom_z": R.PIN_Z, "gooseneck_x": R.PIN_X,
        "main_tack_z": S.TACK_Z, "main_head_z": S.MS["head_z"], "main_luff_x": S.LUFF_X, "main_e": S.E_M,
        "main_head": S.HB, "main_roach": S.MS["roach"], "main_area": S.MS["area"], "reefs": S.MS["reefs"],
        "jib_tack": [float(v) for v in jt], "jib_head": [float(v) for v in jh], "jib_clew": [float(v) for v in jc],
        "jib_foot": foot(jt, jc), "jib_area": S.JB["area"],
        "code0_tack": [float(v) for v in ct], "code0_head": [float(v) for v in ch], "code0_clew": [float(v) for v in cc],
        "code0_foot": foot(ct, cc), "code0_area": S.C0["area"],
        "boom_stop_deg": R.boom_stop()[0],
        "jib_lead_z": R.sockets()[0]["JibLead_P"][0][2],
    }


def helm():
    import json
    ck = json.load(open(os.path.join(HERE, "cockpit_lagoon42.json")))["helm"]
    seat, wheel = ck["seat"], ck["wheel"]
    return {"seat_x": 0.5 * sum(seat["x"]), "seat_y": 0.5 * sum(seat["y"]), "seat_z": seat["top_z"],
            "deck_z": ck["deck"]["top_z"], "wheel": wheel["centre"], "wheel_d": wheel["diameter"],
            "eye": (-2.36, -2.40, 3.20)}   # build_lagoon42's report: helm_eye_m, the seated helmsman's eye


# ------------------------------------------------------------------ main

def build():
    depth = H.solve_depth()
    hy = H.hydrostatics()
    secs = sections()
    one_v = 0.5 * hy["volume_m3"]
    wet = wetted_area_one_hull()
    wcoef = wet / math.sqrt(one_v * hy["lwl"])
    fit = stand_in()
    fo = foils()
    rs = rig_and_sails()
    hm = helm()
    wl0, wl1 = hy["waterline_x"]
    p = lambda v: "Vec3(%s, %s, %s)" % tuple(fmt(c, 3) for c in v)

    L = [
        "// Generated by Tools/shipkit/lagoon42/physics_inl_lagoon42.py from the rebuilt Lagoon 42 (docs/lagoon42-13): do not edit.",
        "// Body frame metres (X forward, Y starboard, Z up, origin amidships on the game's waterline, her 15.5 t aboard).",
        "// One hull's half sections about its own centreline (the physics sets the two at +/- kL42HullCenterY), transom to stem,",
        "// each from the keel (Y 0) to the shell's top outboard; hull_lagoon42 at the solved canoe depth %.4f m:" % depth,
        "// both hulls %.4f m^3, CB x %.3f z %.3f, LWL %.3f (x %.3f to %.3f), one hull's waterline beam %.3f."
        % (hy["volume_m3"], hy["cb"][0], hy["cb"][2], hy["lwl"], wl0, wl1, hy["beam_wl_one_hull"]),
        "",
        "constexpr int kL42Stations = %d;" % len(secs),
        "constexpr int kL42SectionPoints = %d;" % N_POINTS,
        "constexpr double kL42HullCenterY = %s;" % fmt(H.HULL_Y),
        "constexpr double kL42CanoeVolume = %s;     // m^3 under the DWL, both hulls" % fmt(hy["volume_m3"]),
        "constexpr double kL42BuoyancyX = %s; constexpr double kL42BuoyancyZ = %s;" % (fmt(hy["cb"][0]), fmt(hy["cb"][2])),
        "constexpr double kL42WaterlineMidX = %s; constexpr double kL42WaterlineHalfLength = %s;" % (fmt(0.5 * (wl0 + wl1)), fmt(0.5 * (wl1 - wl0))),
        "constexpr double kL42WaterlineBeam = %s;   // one hull" % fmt(hy["beam_wl_one_hull"], 3),
        "constexpr double kL42HullLength = %s; constexpr double kL42Beam = %s;" % (fmt(H.STEM_X - H.TRANSOM_X, 3), fmt(2 * (H.HULL_Y + fit["MaxHalfBeam"]), 3)),
        "// Wetted area: one hull's girth under the DWL, %.2f m^2 = coef x sqrt(its volume x LWL)." % wet,
        "constexpr double kL42WettedAreaCoef = %s;" % fmt(wcoef, 3),
        "// The formula's stand-in fit (the hull clip's and BoatExport's): widest at x %.2f, sheer lowest at x %.2f." % (fit["MaxBeamX"], fit["SheerRiseFromX"]),
        "constexpr double kL42MaxHalfBeam = %s; constexpr double kL42MaxBeamX = %s; constexpr double kL42AftLength = %s; constexpr double kL42TransomBeamLoss = %s;"
        % (fmt(fit["MaxHalfBeam"]), fmt(fit["MaxBeamX"], 3), fmt(fit["AftLength"], 3), fmt(fit["TransomBeamLoss"])),
        "constexpr double kL42SheerZ = %s; constexpr double kL42SheerRise = %s; constexpr double kL42SheerRiseFromX = %s;"
        % (fmt(fit["SheerZ"]), fmt(fit["SheerRise"]), fmt(fit["SheerRiseFromX"], 3)),
        "",
        "// Each keel (appendages_lagoon42): its side area under the hull, centre of pressure (quarter chord), centroid, foot.",
        "constexpr double kL42KeelArea = %s; constexpr double kL42KeelX = %s; constexpr double kL42KeelZ = %s;" % (fmt(fo["keel_area"], 3), fmt(fo["keel_x"], 3), fmt(fo["keel_z"], 3)),
        "constexpr double kL42KeelRootZ = %s; constexpr double kL42KeelTipZ = %s; constexpr double kL42KeelLeadX = %s; constexpr double kL42KeelTrailX = %s;"
        % (fmt(fo["keel_root_z"], 3), fmt(fo["keel_tip_z"], 3), fmt(fo["keel_lead_x"], 3), fmt(fo["keel_trail_x"], 3)),
        "// Each spade rudder: area under the hull's gap, centre of pressure, centroid, tip; the stock.",
        "constexpr double kL42RudderArea = %s; constexpr double kL42RudderX = %s; constexpr double kL42RudderZ = %s;" % (fmt(fo["rudder_area"], 3), fmt(fo["rudder_x"], 3), fmt(fo["rudder_z"], 3)),
        "constexpr double kL42RudderTopZ = %s; constexpr double kL42RudderTipZ = %s; constexpr double kL42RudderStockX = %s;"
        % (fmt(fo["rudder_top_z"], 3), fmt(fo["rudder_tip_z"], 3), fmt(fo["rudder_stock_x"], 3)),
        "// Keels, rudders and saildrives of both hulls: fixed volume under the hulls and its centre.",
        "constexpr double kL42AppendageVolume = %s; constexpr double kL42AppendageX = %s; constexpr double kL42AppendageZ = %s;" % (fmt(fo["app_v"]), fmt(fo["app_x"], 3), fmt(fo["app_z"], 3)),
        "// The saildrives' propeller axes (each hull's centreline).",
        "constexpr double kL42PropX = %s; constexpr double kL42PropZ = %s; constexpr double kL42PropDiameter = %s;" % (fmt(fo["prop_x"], 3), fmt(fo["prop_z"], 3), fmt(fo["prop_d"], 3)),
        "",
        "// Rig (rig_lagoon42): the mast's foot and truck, the gooseneck's pin; the caps stop the boom at %.1f deg." % rs["boom_stop_deg"],
        "constexpr double kL42MastX = %s; constexpr double kL42MastheadZ = %s; constexpr double kL42MastChord = %s;" % (fmt(rs["mast_x"], 3), fmt(rs["masthead_z"], 3), fmt(rs["mast_chord"], 3)),
        "constexpr double kL42BoomZ = %s; constexpr double kL42GooseneckX = %s; constexpr double kL42BoomStopDeg = %s;" % (fmt(rs["boom_z"], 3), fmt(rs["gooseneck_x"], 3), fmt(rs["boom_stop_deg"], 1)),
        "// The square-top main (sails_lagoon42): tack on the boom, luff on the track, foot E, head width solved for the area.",
        "constexpr double kL42MainTackZ = %s; constexpr double kL42MainHeadZ = %s; constexpr double kL42MainLuffX = %s;" % (fmt(rs["main_tack_z"], 3), fmt(rs["main_head_z"], 3), fmt(rs["main_luff_x"], 3)),
        "constexpr double kL42MainE = %s; constexpr double kL42MainHeadChord = %s; constexpr double kL42MainRoach = %s; constexpr double kL42MainArea = %s;"
        % (fmt(rs["main_e"], 3), fmt(rs["main_head"], 3), fmt(rs["main_roach"], 3), fmt(rs["main_area"], 2)),
        "// The self-tacking jib on the furler and the Code 0 on the bowsprit: tack, head, clew (starboard tack, clew to port).",
        "constexpr double kL42JibTackX = %s; constexpr double kL42JibTackZ = %s; constexpr double kL42JibHeadX = %s; constexpr double kL42JibHeadZ = %s;"
        % (fmt(rs["jib_tack"][0], 3), fmt(rs["jib_tack"][2], 3), fmt(rs["jib_head"][0], 3), fmt(rs["jib_head"][2], 3)),
        "constexpr double kL42JibClewX = %s; constexpr double kL42JibClewY = %s; constexpr double kL42JibClewZ = %s; constexpr double kL42JibFoot = %s; constexpr double kL42JibArea = %s;"
        % (fmt(rs["jib_clew"][0], 3), fmt(rs["jib_clew"][1], 3), fmt(rs["jib_clew"][2], 3), fmt(rs["jib_foot"], 3), fmt(rs["jib_area"], 2)),
        "constexpr double kL42JibLeadZ = %s;   // the self-tacking track's car (rig_lagoon42's JibLead), over the roof's front" % fmt(rs["jib_lead_z"], 3),
        "constexpr double kL42Code0TackX = %s; constexpr double kL42Code0TackZ = %s; constexpr double kL42Code0HeadX = %s; constexpr double kL42Code0HeadZ = %s;"
        % (fmt(rs["code0_tack"][0], 3), fmt(rs["code0_tack"][2], 3), fmt(rs["code0_head"][0], 3), fmt(rs["code0_head"][2], 3)),
        "constexpr double kL42Code0ClewX = %s; constexpr double kL42Code0ClewY = %s; constexpr double kL42Code0ClewZ = %s; constexpr double kL42Code0Foot = %s; constexpr double kL42Code0Area = %s;"
        % (fmt(rs["code0_clew"][0], 3), fmt(rs["code0_clew"][1], 3), fmt(rs["code0_clew"][2], 3), fmt(rs["code0_foot"], 3), fmt(rs["code0_area"], 2)),
        "",
        "// The raised helm at the saloon's port aft corner (cockpit_lagoon42.json): deck, seat, wheel, the seated helmsman's eye.",
        "constexpr double kL42HelmDeckZ = %s; constexpr double kL42HelmSeatX = %s; constexpr double kL42HelmSeatY = %s; constexpr double kL42HelmSeatZ = %s;"
        % (fmt(hm["deck_z"], 3), fmt(hm["seat_x"], 3), fmt(hm["seat_y"], 3), fmt(hm["seat_z"], 3)),
        "constexpr double kL42WheelX = %s; constexpr double kL42WheelY = %s; constexpr double kL42WheelZ = %s; constexpr double kL42WheelDiameter = %s;"
        % (fmt(hm["wheel"][0], 3), fmt(hm["wheel"][1], 3), fmt(hm["wheel"][2], 3), fmt(hm["wheel_d"], 3)),
        "constexpr double kL42HelmEyeX = %s; constexpr double kL42HelmEyeY = %s; constexpr double kL42HelmEyeZ = %s;" % tuple(fmt(c, 3) for c in hm["eye"]),
        "",
        "struct FL42Section { double X; double Sheer; double Y[kL42SectionPoints]; double Z[kL42SectionPoints]; };",
        "constexpr FL42Section kL42Sections[kL42Stations] = {",
    ]
    for x, sheer, ys, zs in secs:
        L.append("\t{ %s, %s, { %s }, { %s } }," % (fmt(x), fmt(sheer), ", ".join(fmt(v) for v in ys), ", ".join(fmt(v) for v in zs)))
    L.append("};")
    text = "\n".join(L) + "\n"
    summary = {"depth": depth, "hy": hy, "wet": wet, "wcoef": wcoef, "fit": fit, "foils": fo, "rig": rs, "helm": hm}
    return text, summary


def main(argv):
    text, s = build()
    if "--check" in argv:
        cur = open(OUT).read() if os.path.exists(OUT) else ""
        if cur != text:
            print("Lagoon42HullData.inl is not current: run physics_inl_lagoon42.py")
            return 1
        print("Lagoon42HullData.inl is current")
        return 0
    with open(OUT, "w") as f:
        f.write(text)
    hy, fo, rs = s["hy"], s["foils"], s["rig"]
    print("wrote", os.path.relpath(OUT, ROOT))
    print(f"canoe depth {s['depth']:.4f}, both hulls {hy['volume_m3']:.4f} m^3 + appendages {fo['app_v']:.3f}, CB x {hy['cb'][0]:.3f} z {hy['cb'][2]:.3f}")
    print(f"wetted (one hull) {s['wet']:.2f} m^2, coef {s['wcoef']:.3f}; beam {2 * (H.HULL_Y + s['fit']['MaxHalfBeam']):.3f}")
    print(f"keel {fo['keel_area']:.3f} m^2 CP x {fo['keel_x']:.3f} z {fo['keel_z']:.3f}, root {fo['keel_root_z']:.3f} tip {fo['keel_tip_z']:.3f}, foot x {fo['keel_trail_x']:.2f}..{fo['keel_lead_x']:.2f}")
    print(f"rudder {fo['rudder_area']:.3f} m^2 CP x {fo['rudder_x']:.3f} z {fo['rudder_z']:.3f}, top {fo['rudder_top_z']:.3f} tip {fo['rudder_tip_z']:.3f}")
    print(f"rig: mast x {rs['mast_x']}, truck {rs['masthead_z']:.3f}, boom {rs['boom_z']:.3f} stop {rs['boom_stop_deg']:.1f}; main tack {rs['main_tack_z']:.3f} luff x {rs['main_luff_x']:.3f} E {rs['main_e']:.3f} head {rs['main_head']:.3f}")
    print(f"jib tack {rs['jib_tack']} head {rs['jib_head']} clew {rs['jib_clew']} foot {rs['jib_foot']:.3f}")
    print(f"code0 tack {rs['code0_tack']} head {rs['code0_head']} clew {rs['code0_clew']} foot {rs['code0_foot']:.3f}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

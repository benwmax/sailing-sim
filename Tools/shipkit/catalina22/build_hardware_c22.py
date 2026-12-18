"""The Catalina 22's deck hardware and running rigging as meshes (docs/c22-7), from hardware_c22. Imported by
build_c22.py (needs Blender's Python). Built in the game's frame and written with Y mirrored to Blender's port-positive
Y, as the rest of her is (build_deck_c22.Mesh).

Objects:
  C22_Hardware        the deck's kit fittings (winches and their cleats, the genoa's and jib's tracks, fairleads and
                      padeyes, the traveller on its moulded bridge, the mooring cleats, handrails, vents, the fore
                      hatch on slice 2's curb, the bow eye, scuppers, the handle's pocket) and the folding stern ladder
  C22_LidRails        the pop-top lid's teak handrails, closed; C22_LidRailsRaised the same raised with the lid (hidden)
  C22_Lifelines       the bow pulpit, stern rail, stanchions and the lifeline wires
  C22_HalyardCleats   the three mast cleats that carry the halyard coils
  C22_MastHardware    the halyards' exit plates, the pole lift's padeye and cam: the mast's, they lower with it
  C22_Halyards        the halyards' falls and hitches (in every state)
  C22_HalyardCoils    the three hung coils with whipped ends
  C22_Lines_<State>   each state's sheets, tackles (with their blocks), turning blocks, tails and coils: Rest, Up
                      (main and genoa), Jib, Reef and Run (main and spinnaker). Only Rest is shown.

build_all returns the objects and the hardware's sockets in the game's sockets file shape, for slice 9 (the live
ropes' ends) and c22_check.py. It checks every kit socket hardware_c22.py copies against the part it builds and fails
if one moved by more than a millimetre.
"""
import math

import bpy

import build_deck_c22 as BD
import build_keel_c22 as BK
import build_rig_c22 as BR
import build_sails_c22 as BS
import deck_c22 as D
import hardware_c22 as HC
import rig_c22 as RC

ROPE_N, COIL_N, WIRE_N = 8, 6, 6     # sides of a working line, of a coil's rope, of a lifeline's wire
SIMPLIFY = 0.0015                   # a line's points kept where it bends more than this (m) off the straight
SHOWN = ("C22_HalyardCleats", "C22_HalyardCoils", "C22_BowRail", "C22_SheetStation", "C22_TravellerCar", "C22_Hardware", "C22_StemFittings", "C22_SternLadder", "C22_LidRails", "C22_Lifelines", "C22_MastHardware", "C22_Halyards", "C22_Lines_Rest")
STATE_OB = {"rest": "Rest", "up": "Up", "jib": "Jib", "reef": "Reef", "run": "Run"}
SLOT_RGB = {"RopeSheet": (0.55, 0.64, 0.78), "RopeHalyard": (0.85, 0.84, 0.78), "RopeSpin": (0.75, 0.18, 0.15),
            "RopeControl": (0.2, 0.25, 0.45), "Lifeline": (0.85, 0.86, 0.87)}


class Mats(dict):
    """The boat's materials, with any slot the kit or the ropes name and the boat lacks made on first use."""

    def __missing__(self, name):
        m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
        m.diffuse_color = (*SLOT_RGB.get(name, (0.6, 0.6, 0.6)), 1.0)
        self[name] = m
        return m


def simplify(pts, tol=SIMPLIFY):
    """Douglas-Peucker: the polyline's points that stand more than tol off the chord of their neighbours kept."""
    if len(pts) < 3:
        return list(pts)
    a, b = pts[0], pts[-1]
    ab = b - a
    L2 = max(ab.length_squared, 1e-12)
    best, k = -1.0, 0
    for i in range(1, len(pts) - 1):
        t = max(0.0, min(1.0, (pts[i] - a).dot(ab) / L2))
        d = (pts[i] - (a + ab * t)).length
        if d > best:
            best, k = d, i
    if best <= tol:
        return [a, b]
    return simplify(pts[:k + 1], tol)[:-1] + simplify(pts[k:], tol)


def rope(m, ln):
    pts = [p.copy() for p in ln["pts"]]
    pts = [p for i, p in enumerate(pts) if i == 0 or (p - pts[i - 1]).length > 1e-5]
    if len(pts) < 2:
        return
    n = {"coil": COIL_N, "wire": WIRE_N}.get(ln["kind"], ROPE_N)
    if ln["kind"] != "coil":
        pts = simplify(pts)
    BS.tube(m, [tuple(p) for p in pts], ln["d"] / 2, ln["slot"], n)


MISMATCH = []
TALLY = {}                          # each placed part's triangles, for the report


def place(m, f):
    """A kit fitting merged into m; its sockets, and any hardware_c22 copy of them that moved, noted."""
    kw = dict(f.kw)
    if f.size is not None:
        kw["size"] = f.size
    first = len(m.bm.faces)
    socks = BR.kit_frame(m, f.kit, tuple(f.o), tuple(f.X), tuple(f.Y), tuple(f.Z), light=f.light, **kw)
    m.bm.faces.ensure_lookup_table()
    TALLY[f.name] = sum(len(fc.verts) - 2 for fc in m.bm.faces[first:])
    if f.local is HC.KIT.get(f.kit + (f.size or "") if f.kit == "HornCleat" else f.kit):
        for k, loc in f.local.items():
            if k in socks:
                d = (HC.V(socks[k]) - f.p(loc)).length
                if d > 0.001:
                    MISMATCH.append(f"{f.name}.{k} {d * 1000:.1f} mm")
            else:
                MISMATCH.append(f"{f.name}.{k} missing")
    return socks


def bedding(m, f):
    """Bed the cleats on resilient pads and the plain drum on a bolted alloy flange."""
    def turn(centre, radius, levels, slot, sides=24):
        BR.loft(m, BR.circle(radius, sides), levels,
                lambda u, v, h: centre + u * f.X + v * f.Y + h * f.Z, slot)
    if f.kit == "HornCleat":
        half = float(f.size) * 0.00024
        r = float(f.size) * 0.000105
        outline = [(s * (half - r) + r * math.cos(a), r * math.sin(a))
                   for s, start in ((1, -0.5), (-1, 0.5))
                   for a in (math.pi * (start + j / 10) for j in range(11))]
        BR.loft(m, outline, [(-0.004, 1), (0.001, 1), (0.002, 0.95)],
                lambda u, v, h: f.o + u * f.X + v * f.Y + h * f.Z, "Rubber")
    elif f.kit == "WinchPlain":
        turn(f.o, .067, [(-.005, 1), (.001, 1), (.002, .98)], "Rubber", 48)
        turn(f.o, .065, [(.0015, 1), (.004, 1), (.006, .97)], "Aluminium", 48)
        for i in range(5):
            a = math.tau * i / 5
            c = f.o + .057 * (math.cos(a) * f.X + math.sin(a) * f.Y)
            turn(c, .0048, [(.005, 1), (.0068, 1), (.0076, .78)], "Stainless", 16)
            turn(c, .0019, [(.0074, 1), (.0078, 1)], "BlackPlastic", 6)


def build_hardware(mats, F):
    m = BK.Mesh("C22_Hardware")
    c, h = HC.bridge()
    BR.plank(m, tuple(c), (1, 0, 0), (0, 1, 0), (0, 0, 1), h.x, h.y, h.z, "Deck")
    stem = BK.Mesh("C22_StemFittings")
    station = BK.Mesh("C22_SheetStation")

    def assembly(f):
        if f.name in ("ForeHatch", "BowEye", "BowCleat"):
            return stem
        if f.name in ("Winch_S", "WinchCleat_S", "GenoaTrack_S"):
            return station
        return m

    for f in F:
        if f.group == "fittings":
            bedding(assembly(f), f)
    for mesh in (m, stem, station):
        mesh.seal()
    socks = {}
    for f in F:
        if f.group == "fittings" and f.kit not in ("BowPulpit", "Pushpit", "Stanchion", "HandrailTeak"):
            if f.name == "Traveller":
                f.kw["assembly"] = "track"
            if f.kit == "WinchPlain":
                f.kw["branded"] = False
            if f.kit in ("HatchFwd", "JibTrack", "BowEye"):
                f.light = False
            socks[f.name] = place(assembly(f), f)
    return [m.finish(mats), stem.finish(mats), station.finish(mats), build_stern_ladder(mats)], socks


def build_stern_ladder(mats):
    m = BK.Mesh("C22_SternLadder")
    rails, rungs = HC.ladder()
    for r in rails:
        BS.tube(m, [tuple(p) for p in r], 0.0110, "Stainless", 12)
    for a, b in rungs:
        BR.rod(m, tuple(a), tuple(b), 0.0125, "Stainless", 12)
        BR.plank(m, tuple((a + b) / 2 + HC.Vector((0.0, 0.0, 0.006))), (1, 0, 0), (0, 1, 0), (0, 0, 1), 0.030,
                 (b - a).length / 2 - 0.012, 0.006, "BlackPlastic")
    for rail in rails:
        x, y, z = rail[0]
        BR.plank(m, (x, y, z - 0.009), (1, 0, 0), (0, 1, 0), (0, 0, 1),
                 0.031, 0.023, 0.006, "Stainless")
        BR.rod(m, (x, y - 0.019, z + 0.002), (x, y + 0.019, z + 0.002), 0.014, "Stainless", 20)
        for end in (-1, 1):
            BR.rod(m, (x, y + end * 0.017, z + 0.002), (x, y + end * 0.023, z + 0.002),
                   0.008, "Stainless", 12)
        x, y, z = rail[-1]
        BR.rod(m, (x, y, z + 0.018), (x, y, z - 0.003), 0.0118, "Rubber", 16)
    return m.finish(mats)


def build_game_tackle(mats, lines):
    main_upper, _ = lines["rest"]["_mainsheet"]
    vang_upper, vang_lower = lines["rest"]["_vang"]
    parts = []
    for name, fittings in (("C22_BoomBlocks", (main_upper, vang_upper)), ("C22_VangFootBlock", (vang_lower,))):
        mesh = BK.Mesh(name)
        for fit in fittings:
            BR.kit_frame(mesh, fit.kit, fit.o, fit.X, fit.Y, fit.Z, light=0.25 if name == "C22_BoomBlocks" else 0.12, branded=False)
        part = mesh.finish(mats)
        parts.append(part)
    return parts


def build_traveller_car(mats, track, lower):
    """Keep the traveller and its lower fiddle together when the game slides the car."""
    mesh = BK.Mesh("C22_TravellerCar")
    BR.kit_frame(mesh, track.kit, track.o, track.X, track.Y, track.Z, assembly="car")
    # The rest sail plan may move the car off centre. Build the neutral pose on the Car socket.
    body = mesh.finish(mats)
    fiddle = BK.Mesh("C22_TravellerFiddle")
    BR.kit_frame(fiddle, lower.kit, track.s("Car"), lower.X, lower.Y, lower.Z, light=0.28, branded=False)
    return [body, fiddle.finish(mats)]


def build_lid_rails(mats, F, raised=False):
    """The pop-top's handrails, on the lid closed (C22_LidRails) and raised (C22_LidRailsRaised, hidden): they go up
    with it, as C22_PopTop and C22_PopTopRaised do. raised (build_c22.py --raised): only the raised ones, named
    C22_LidRails, as build_deck_c22 names the raised lid C22_PopTop."""
    rails = [f for f in F if f.kit == "HandrailTeak"]
    socks, obs = {}, []
    if not raised:
        m = BK.Mesh("C22_LidRails")
        socks = {f.name: place(m, f) for f in rails}
        obs.append(m.finish(mats))
    up = BK.Mesh("C22_LidRails" if raised else "C22_LidRailsRaised")
    lift = HC.V((0.0, 0.0, D.PT["lift"]))
    for f in rails:
        o = f.o
        f.o = o + lift
        s = place(up, f)
        f.o = o
        if raised:
            socks[f.name] = s
    obs.append(up.finish(mats))
    return obs, socks


def terminal(m, p, toward):
    """A welded eye between two fork cheeks, cross pin, lock nut and swaged sleeve."""
    d = (toward - p).normalized()
    v = HC.V((0, 0, 1)).cross(d).normalized()
    up = d.cross(v)
    eye = p + .025 * d
    BR.plank(m, p + .016 * d, d, v, up, .010, .003, .008, "Stainless")
    BR.rod(m, eye - .003 * v, eye + .003 * v, .008, "Stainless", 16)
    for s in (-1, 1):
        side = s * .005 * v
        BR.plank(m, eye + side + .012 * d, d, v, up, .012, .0016, .0065, "Stainless")
        BR.rod(m, eye + side - .0016 * v, eye + side + .0016 * v, .0065, "Stainless", 16)
    BR.rod(m, eye - .009 * v, eye + .009 * v, .0032, "Stainless")
    BR.rod(m, eye + .007 * v, eye + .010 * v, .0047, "Aluminium", 6, flat=True)
    for a, b, r, n in ((.044, .056, .0078, 16), (.055, .075, .0036, 12),
                        (.068, .076, .006, 6), (.075, .135, .0064, 16),
                        (.132, .144, .005, 16), (.142, .166, .0039, 12)):
        BR.rod(m, p + a * d, p + b * d, r, "Stainless", n, flat=n == 6)
    return p + .164 * d


def build_lifelines(mats, F, L):
    m = BK.Mesh("C22_Lifelines")
    bow = BK.Mesh("C22_BowRail")
    for f in F:
        if f.kit not in ("BowPulpit", "Pushpit"):
            continue
        rail = bow if f.kit == "BowPulpit" else m
        for foot in f.kw["legs"]:
            base = f.p(foot)
            for sx in (-1, 1):
                for sy in (-1, 1):
                    c = base + sx * .021 * f.X + sy * .016 * f.Y
                    BR.rod(rail, c + .005 * f.Z, c + .007 * f.Z, .004, "Stainless")
                    BR.rod(rail, c + .0068 * f.Z, c + .0073 * f.Z, .0018, "BlackPlastic", 6)
            BR.rod(rail, base + .022 * f.Z - .018 * f.Y, base + .022 * f.Z + .018 * f.Y, .0035, "Stainless", 8)
    for name, ln in sorted(L["all"].items()):
        if name.startswith("Lifeline_"):
            pts = list(ln["pts"])
            pts[0] = terminal(bow, pts[0], pts[1])
            pts[-1] = terminal(m, pts[-1], pts[-2])
            rope(m, dict(ln, pts=pts))
    m.seal()
    bow.seal()
    socks = {}
    for f in F:
        if f.kit in ("BowPulpit", "Pushpit", "Stanchion"):
            socks[f.name] = place(bow if f.kit == "BowPulpit" else m, f)
    return [m.finish(mats), bow.finish(mats)], socks


def build_mast_hardware(mats, F, L):
    m = BK.Mesh("C22_MastHardware")
    cleats = BK.Mesh("C22_HalyardCleats")
    for name, ex in sorted(L["all"].items()):
        if name.endswith("Exit"):
            c, h = ex["box"]
            BR.plank(m, tuple(c), (1, 0, 0), (0, 1, 0), (0, 0, 1), abs(h.x), abs(h.y), abs(h.z), ex["slot"])
    m.seal()
    socks = {}
    for f in F:
        if f.group == "mast":
            if f.kit == "HornCleat":
                # Keep the exit plates on the spar when inspecting the coils in the Gallery.
                f.light = .22
                socks[f.name] = place(cleats, f)
            else:
                socks[f.name] = place(m, f)
    return [m.finish(mats), cleats.finish(mats)], socks


def build_halyards(mats, L):
    m = BK.Mesh("C22_Halyards")
    coils = BK.Mesh("C22_HalyardCoils")
    for name, ln in sorted(L["all"].items()):
        if "pts" not in ln or name.startswith("Lifeline_"):
            continue
        if ln["kind"] != "coil":
            rope(m, ln)
            continue
        # The bluewater rig's close-laid whipping, fitted to the small boat's
        # eight millimetre falls. Keep the twine on a straight end of the coil.
        points = list(ln["pts"])
        axis = (points[-1] - points[-2]).normalized()
        end = points[-1] + .021 * axis
        rope(coils, dict(ln, pts=points + [end]))
        u, v = BR.frame(axis)
        r = ln["d"] / 2
        path = []
        for i in range(6 * 14 + 1):
            angle = math.tau * i / 14
            path.append(tuple(end + axis * (.001 * i / 14 - .010)
                              + r * (math.cos(angle) * u + math.sin(angle) * v)))
        BS.tube(coils, path, .00048, "RopeHalyard" if ln["slot"] == "RopeSpin" else "RopeSpin", 6)
    return [m.finish(mats), coils.finish(mats)]


def build_state(mats, state, L):
    """A state's lines and the blocks they run through."""
    m = BK.Mesh("C22_Lines_" + STATE_OB[state])
    blocks = []
    for name, v in sorted(L[state].items()):
        if name.startswith("_"):
            blocks += list(v) if isinstance(v, tuple) else [v]
        elif "pts" in v:
            rope(m, v)
    m.seal()
    socks = {}
    for f in blocks:
        socks[f.name] = place(m, f)
    return m.finish(mats), socks


def sockets(F, L):
    """The hardware's sockets in the game's sockets file shape (centimetres, Y starboard): where the live ropes end."""
    cm = lambda p: [round(c * 100, 2) for c in p]
    s, own = {}, {}
    hull, mast = "SM_Catalina22_Hull", "SM_Catalina22_Mast"
    Fn = HC.by_name(F)

    def put(name, p, owner=hull):
        s[name], own[name] = cm(p), owner
    for sd, t in HC.sides():
        # where the headsails' sheets come onto the drum (from forward: its starboard side, the winches turning
        # clockwise), not the kit's Drum socket, which is on the side a line from aft comes on
        put("JibWinch_" + t, HC.winch_wraps(Fn["Winch_" + t], Fn["GenoaTrack_" + t].s("Sheave"), HC.RP["sheet_d"])[0])
        # Centre of the usable band just above the size-eight drum flare.
        winch = Fn["Winch_" + t]
        put("SheetDrum_" + t, winch.o + .047 * winch.Z)
        put("WinchCleat_" + t, Fn["WinchCleat_" + t].s("Wrap"))
        # the trimmer's tail: where it leaves the drum's top turn (aft side) and, out of a hand, where it lies (the
        # cleat's hitch behind the winch, as the baked lines lay it)
        put("JibTailer_" + t, HC.winch_wraps(Fn["Winch_" + t], Fn["GenoaTrack_" + t].s("Sheave"), HC.RP["sheet_d"])[-1])
        put("JibTailRest_" + t, Fn["WinchCleat_" + t].s("Wrap"))
        put("JibLead_" + t, Fn["GenoaTrack_" + t].s("Sheave"))                 # the genoa's car (today's name)
        put("WorkingJibLead_" + t, Fn["JibTrack_" + t].s("Sheave"))
        put("JibFairlead_" + t, Fn["JibFairlead_" + t].s("Line"))
        put("JibTurn_" + t, Fn["JibTurnPadeye_" + t].s("Eye"))
        put("QuarterBlock_" + t, Fn["QuarterPadeye_" + t].s("Eye"))
        put("SternCleat_" + t, Fn["SternCleat_" + t].s("Wrap"))
        put("PulpitLifeline_" + t, Fn["BowPulpit"].s("Lifeline" + t))
        put("SternRailLifeline_" + t, Fn["SternRail"].s("Lifeline" + t))
    put("LazySheetVia", HC.Vector((1.45, 0.0, HC.surface(1.45, 0.0) + HC.RP["sheet_d"] / 2)))
    tr = Fn["Traveller"]
    put("Traveler_C", tr.s("Car"))
    for sd, t in HC.sides():
        put("Traveler_" + t, tr.p((sd * (HC.HW["traveller"]["length"] / 2 - 0.06), 0.0, 0.04)))   # (its X is athwartships)
    up, dn = L["rest"]["_mainsheet"]
    put("MainsheetBlock", dn.o)
    put("MainsheetCam", dn.s("CamLead"))
    for i, (a, b) in enumerate((("LineIn", "LineIn"), ("LineOut", "LineOut"),
                                ("LineIn2", "LineIn2"), ("LineOut2", "LineOut2"))):
        put(f"SheetUpper{i}", up.s(a), "SM_Catalina22_Boom")
        put(f"SheetLower{i}", dn.s(b))
    vu, vd = L["rest"]["_vang"]
    for i, key in enumerate(("LineIn", "LineOut", "LineIn2")):
        put(f"VangUpper{i}", vu.s(key), "SM_Catalina22_Boom")
        put(f"VangLower{i}", vd.s(key), mast)
    put("BowCleat", Fn["BowCleat"].s("Wrap"))
    put("BowEye", Fn["BowEye"].o)
    put("ForeguyPadeye", Fn["ForeguyPadeye"].s("Eye"))
    for name in ("MainHalyardCleat", "JibHalyardCleat", "SpinHalyardCleat"):
        put(name, Fn[name].s("Wrap"), mast)
    put("PoleLift", Fn["PoleLiftPadeye"].s("Eye"), mast)
    put("PoleLiftCam", Fn["PoleLiftCam"].s("Line"), mast)
    put("VangCam", vd.s("CamLead"), mast)
    return {"sockets": s, "owner": own,
            "note": "Slice 6's hardware sockets (docs/c22-7), Unreal frame, centimetres: where the game's live ropes "
                    "end. JibWinch_* is where the headsails' sheets come onto the drum (its starboard side: the winches turn "
                    "clockwise), JibTailer_* where the tail leaves its top turn for the trimmer's hand and JibTailRest_* where it "
                    "lies out of a hand (the cleat's hitch), JibLead_* the genoa's car's sheave (today's "
                    "name), WorkingJibLead_*, JibFairlead_* and JibTurn_* the working jib's lead over the cabin top, "
                    "Traveler_C the car at the centre and Traveler_S/P its ends' stops, LazySheetVia where the lazy "
                    "sheet crosses forward of the mast, the *Cleat* sockets each cleat's hitch."}


def build_all(mats, raised=False):
    mats = Mats(mats)
    F = HC.fittings()
    L = HC.lines()
    obs, socks = build_hardware(mats, F)
    rails, s = build_lifelines(mats, F, L)
    obs.extend(rails)
    socks.update(s)
    mast, s = build_mast_hardware(mats, F, L)
    obs.extend(mast)
    socks.update(s)
    obs.extend(build_traveller_car(mats, HC.by_name(F)["Traveller"], L["rest"]["_mainsheet"][1]))
    obs.extend(build_game_tackle(mats, L))
    rails, s = build_lid_rails(mats, F, raised)
    obs += rails
    socks.update(s)
    obs.extend(build_halyards(mats, L))
    for st in HC.STATES:
        ob, s = build_state(mats, st, L)
        obs.append(ob)
    for ob in obs:
        if ob.name not in SHOWN:
            ob.hide_render = ob.hide_viewport = True
    if MISMATCH:
        raise SystemExit("build_hardware_c22: kit sockets moved from hardware_c22.KIT: " + ", ".join(MISMATCH))
    tris = {ob.name: sum(len(p.vertices) - 2 for p in ob.data.polygons) for ob in obs}
    print("C22 hardware triangles: " + ", ".join(f"{k} {v}" for k, v in tris.items()) + f"; {sum(tris.values())} in all")
    return obs, sockets(F, L)

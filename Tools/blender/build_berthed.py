"""Visual V7: what a boat in its slip wears, for the marina's neighbours (AMarinaActor): the standing rigging (the
sailing boat draws its own, live), the jib furled on its forestay with its sun strip, the main flaked on the boom under
a sail cover, halyards along the mast, fenders over the side and dock lines to the finger and the dock. Built from the
class model's own sockets (<Tag>_sockets.json from build_j22.py / build_fleet.py) so it fits the hull and mast exactly.

    blender -b --factory-startup -P Tools/blender/build_berthed.py -- <Tag> <boat.json> <models dir> [variant]

Writes <models>/SM_<Tag>_Berthed.fbx (variant 0; also the player's boat tied up) or SM_<Tag>_Berthed_<v>.fbx in the boat
frame (origin at the hull's), slots as SLOTS. Prints "Berthed: <Tag> <variant> <tris>".

Graphics G6: round 7's "all the boats are exactly the same". Variants 1 to 5 each dress a boat differently, the way a club
marina looks: the cover's colour (navy, burgundy, forest green, sun-faded tan), or no cover and the main flaked under sail
ties, or a grey canvas cover tented over the boom; the jib rolled on its stay or bagged on the foredeck; a dodger on the
Catalinas; fenders (two to six, bare or in navy covers, at different heights); and gear: a cooler, a bucket, a boat hook,
a tiller cover, cushions, an outboard on its stern bracket, a burgee on the backstay.
"""
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from boat_packs import pack_slots  # noqa: E402  (pc/boat-slots)

ARGS = sys.argv[sys.argv.index("--") + 1:]
TAG, CFG_PATH, MODELS = ARGS[:3]
V = int(ARGS[3]) if len(ARGS) > 3 else 0
MOORED = "moored" in ARGS[4:]  # Separate assets for opt-in sites, never the player's tied-up boat.
CFG = json.load(open(CFG_PATH))
META = json.load(open(os.path.join(MODELS, f"{TAG}_sockets.json")))
S = {k: Vector(v) / 100.0 for k, v in META["sockets"].items()}       # boat frame, metres (Unreal axes)
SLOTS = ["Stainless", "SailCover", "Deck", "Rope", "BlackPlastic", "Aluminium",
         "SailCoverRed", "SailCoverGreen", "SailCoverTan", "Tarp", "Dacron", "FenderBlue", "CoolerLid", "CabinWindow"]
# Per variant: cover slot (None: main flaked under ties), jib ("roll" or "bag"), fenders per side, covered fenders, tarp.
VARIANTS = [
    dict(cover="SailCover", jib="roll", fenders=2, fcover=False, tarp=False, gear=()),
    dict(cover="SailCoverRed", jib="bag", fenders=1, fcover=True, tarp=False, gear=("cooler", "outboard", "dodger")),
    dict(cover="SailCoverGreen", jib="roll", fenders=3, fcover=False, tarp=False, gear=("tillercover", "boathook", "bucket", "burgee")),
    dict(cover=None, jib="roll", fenders=2, fcover=True, tarp=False, gear=("cushions", "outboard", "dodger")),
    dict(cover="SailCover", jib="bag", fenders=2, fcover=False, tarp=True, gear=("burgee",)),
    dict(cover="SailCoverTan", jib="roll", fenders=2, fcover=False, tarp=False, gear=("cooler", "boathook", "tillercover")),
]
VAR = dict(VARIANTS[V % len(VARIANTS)])
# A furler's sun strip is navy on most boats (faded tan on one); a J/22's hank-on jib is bagged on deck or taken below.
JIB_SLOT = "SailCoverTan" if V == 3 else "SailCover"
if TAG == "J22" and V:
    VAR["jib"] = "bag" if V % 2 else "none"

bm = bmesh.new()
# UV0 encodes maximum travel in cm and phase along each moving panel.
motion = {}


def P(v):
    return (v[0], -v[1], v[2])                                        # Unreal's starboard +Y -> Blender's -Y


def tube(path, radius, slot, sides=6, radius_end=None):
    pts = [Vector(p) for p in path]
    rings = []
    for i, p in enumerate(pts):
        t = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        a = Vector((0, 0, 1)) if abs(t.z) < 0.9 else Vector((1, 0, 0))
        u = t.cross(a).normalized()
        w = t.cross(u).normalized()
        r = radius if radius_end is None else radius + (radius_end - radius) * i / max(len(pts) - 1, 1)
        rings.append([bm.verts.new(P(p + (u * math.cos(2 * math.pi * k / sides) + w * math.sin(2 * math.pi * k / sides)) * r)) for k in range(sides)])
    m = SLOTS.index(slot)
    for a, b in zip(rings, rings[1:]):
        for k in range(sides):
            f = bm.faces.new((a[k], a[(k + 1) % sides], b[(k + 1) % sides], b[k]))
            f.material_index = m
    for ring, rev in ((rings[0], True), (rings[-1], False)):
        f = bm.faces.new(list(reversed(ring)) if rev else ring)
        f.material_index = m


def sag(a, b, droop, n=10):
    a, b = Vector(a), Vector(b)
    return [a + (b - a) * (k / n) - Vector((0, 0, droop * 4 * (k / n) * (1 - k / n))) for k in range(n + 1)]


wire = 0.004 if CFG["rig"]["masthead_z"] < 10 else 0.006
# Standing rigging (straight, under tension).
if "Hounds" in S and "ForestayTack" in S:
    tube([S["ForestayTack"], S["Hounds"]], wire, "Stainless")
    for tag in ("S", "P"):
        up, tip = S.get(f"ChainplateUpper_{tag}"), S.get(f"SpreaderTip_{tag}")
        if up is None:
            continue
        if tip is not None:
            tube([up, tip, S["Hounds"]], wire, "Stainless")
            tube([S[f"ChainplateLower_{tag}"], S["LowerTang"]], wire, "Stainless")
        else:
            tube([up, S["Hounds"]], wire, "Stainless")
    if "BackstayPlate" in S:
        tube([S["BackstayPlate"], S["MastheadAft"]], wire * 0.9, "Stainless")
    # The jib rolled on its forestay: a tapering spiral roll with the sun strip outermost.
    a, b = S["ForestayTack"], S["Hounds"]
    roll = [a + (b - a) * t for t in [0.06 + 0.86 * k / 16 for k in range(17)]]
    if VAR["jib"] == "roll":
        tube(roll, 0.075 if CFG["loa"] > 8 else 0.055, JIB_SLOT, 10, 0.02)
# The mast itself (the sailing boat's bends, so it is not Nanite; at rest a straight tube in this Nanite mesh will do),
# with its spreaders, so the marina draws no non-Nanite masts.
if "MastStep" in S:
    top = CFG["rig"]["masthead_z"]
    d = CFG["rig"]["mast_diameter"]
    tube([S["MastStep"], Vector((S["MastStep"].x, 0.0, top))], 0.5 * d, "Aluminium", 10, 0.35 * d)
    for tag in ("S", "P"):
        if f"SpreaderTip_{tag}" in S:
            tube([Vector((S["MastStep"].x, 0.0, S[f"SpreaderTip_{tag}"].z)), S[f"SpreaderTip_{tag}"]], 0.012, "Aluminium", 6)
# Halyards along the mast, slapping distance off it, cleated at the base.
if "MastStep" in S:
    top = S["MastStep"].z + (CFG["rig"]["masthead_z"] - S["MastStep"].z) * 0.98
    for dy in (0.03, -0.03):
        base = S["MastStep"] + Vector((0.08, dy, 0.6))
        if MOORED:
            # The standing rig stays rigid. Lead each loose return outside the mast.
            side = 1 if dy > 0 else -1
            lead = 0.5 * CFG["rig"]["mast_diameter"] + 0.018
            path = [Vector((S["MastStep"].x + 0.04*(1-t), side*(lead + 0.052*math.sin(math.pi*t)),
                            base.z + t*(top-base.z))) for t in (j/24 for j in range(25))]
            first = len(bm.verts)
            tube(path, 0.005, "Dacron", 5)
            for i, v in enumerate(bm.verts[first:]):
                t = (i//5)/24
                motion[v] = (5.0*math.sin(math.pi*t), 3*t+side)
        else:
            tube(sag(base, Vector((S["MastStep"].x - 0.05, dy, top)), -0.12 if dy > 0 else -0.06, 8), 0.004, "Rope", 4)
# Main flaked on the boom under a cover, from the gooseneck to near the clew.
gx, gz = CFG["rig"]["main_luff_x"], CFG["rig"]["boom_z"]
clew = S.get("Boom_Clew", Vector((gx - CFG["rig"]["main_foot_chord"], 0, gz)))
L = gx - clew.x
cover = [Vector((gx - 0.05 - L * 0.88 * k / 10, 0, gz + 0.1 - 0.05 * k / 10)) for k in range(11)]
big = CFG["loa"] > 8
if MOORED:
    pass  # Fitted cloth uses the hull and cleat functions below.
elif VAR["cover"]:
    tube(cover, 0.15 if big else 0.11, VAR["cover"], 10, 0.07 if big else 0.05)
else:
    # No cover: the main flaked on the boom in folds, lashed with sail ties.
    flake = [Vector((p.x, 0.03 * math.sin(k * 2.1), p.z - 0.01)) for k, p in enumerate(cover)]
    tube(flake, 0.13 if big else 0.095, "Dacron", 8, 0.06 if big else 0.045)
    for k in (2, 5, 8):
        p = cover[k]
        r = (0.13 if big else 0.095) * (1 - 0.55 * k / 10) + 0.012
        tube([p + Vector((0, r * math.cos(2 * math.pi * j / 10), r * math.sin(2 * math.pi * j / 10))) for j in range(11)], 0.008, "SailCoverRed", 4)
# Fenders over both sides (the side against a finger and the side toward the neighbour), on their lines.
H = CFG["hulls"][0]


ST = CFG.get("hull_stations")   # a hull drawn by its sections (the J/22 since docs/shape-loop wave 1): its deck line


def half_beam(x):
    if ST:
        L = ST["list"]
        if x <= L[0]["x"] or x >= L[-1]["x"]:
            return max(L[0 if x <= L[0]["x"] else -1]["y"][-1], 0.02)
        i = max(k for k in range(len(L) - 1) if L[k]["x"] <= x)
        t = (x - L[i]["x"]) / (L[i + 1]["x"] - L[i]["x"])
        return max(L[i]["y"][-1] + (L[i + 1]["y"][-1] - L[i]["y"][-1]) * t, 0.02)
    if x > H["max_beam_x"]:
        u = (x - H["max_beam_x"]) / (H["bow_x"] - H["max_beam_x"] + 0.02)
        return H["max_half_beam"] * math.sqrt(max(0.0, 1 - u * u))
    u = (H["max_beam_x"] - x) / H["aft_length"]
    return max(H["max_half_beam"] - H["transom_beam_loss"] * u * u, 0.02)


sheer = H["sheer_z"]
# ---------------------------------------------------------------- fenders and dock lines (Nov 2026)
# docs/part-detail-loop/docklines.md: twin-eye ribbed fenders (6.5 x 22 in; 8.5 x 27 in on the 30 footer) hung on
# their lines, and three-strand dock lines with a spliced eye round the boat's cleat and a cleat hitch on the dock's.
# In a slip (J/22, Catalina 22: FMarina::Load's berth, bow in) the lines go to real cleats: the bow lines to the two
# on the row's edge ahead of her (MarinaActor RowCleatPoints), the starboard stern line to the starboard finger's end
# cleat and the port quarter's spring to the port finger's middle one, so two neighbours sharing a finger never make
# fast on the same cleat. The Catalina 30 lies alongside a pier the dress can't see: her lines keep their old ends.
# Ropework maths: Tools/boatkit/bk_ropework.py (shared with the kit's DockLineEye, CleatHitch, EyeOnCleat, Fender).
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "boatkit"))
import bk_ropework as RW  # noqa: E402

SLIP = TAG in ("J22", "Catalina22")
LINE_D = 0.0127 if CFG["loa"] > 8 else 0.0095
FENDER = (0.216, 0.686) if CFG["loa"] > 8 else (0.165, 0.559)       # diameter, length incl. the eye lugs
DOCK_Z = 0.45 - 0.02                                                 # MarinaActor FloatingDeckHeight; cleat base
DOCK_CLEAT = dict(L=0.254, h_under=0.047, h_top=0.070, half_w=0.012, foot_x=0.056)   # SM_Dock_Cleat (build_docks.py)
BOAT_CLEAT = dict(L=0.130, h_under=0.026, h_top=0.038, half_w=0.008, foot_x=0.024)   # the J/22's 130 mm horn cleats
# Berth geometry in her own frame (Unreal axes, metres), from FMarina::Load and AMarinaActor::DockKitPlacements:
# the row's edge 0.5 * finger + 0.4 m ahead of her middle, the fingers 0.5 * slip width either side.
ROW_EDGE_X, FINGER_Y, FINGER_LEN = 0.5 * 7.3 + 0.4, 0.5 * 3.6, 7.3
ROW_CLEATS = {s_: Vector((ROW_EDGE_X + 0.15, s_ * 0.9, DOCK_Z)) for s_ in (1, -1)}
FINGER_CLEAT = {1: Vector((ROW_EDGE_X - 0.95 * FINGER_LEN, FINGER_Y, DOCK_Z)), -1: Vector((ROW_EDGE_X - 0.45 * FINGER_LEN, -FINGER_Y, DOCK_Z))}


def deck_z(x):
    """The deck's edge height along her (the hero J/22's moulding for the J/22, which the player's boat is)."""
    if TAG == "J22":
        tab = [(-3.45, 0.79), (-2.5, 0.74), (-1.0, 0.70), (0.5, 0.69), (2.0, 0.73), (3.0, 0.80), (3.45, 0.84)]
        for (x0, z0), (x1, z1) in zip(tab, tab[1:]):
            if x0 <= x <= x1:
                return z0 + (z1 - z0) * (x - x0) / (x1 - x0)
        return tab[0][1] if x < tab[0][0] else tab[-1][1]
    rise = H["sheer_rise"] * max(0.0, (x - H["sheer_rise_from_x"]) / max(0.1, H["bow_x"] - H["sheer_rise_from_x"])) ** 2
    return sheer + rise


def boat_cleats():
    """side -> (bow cleat, stern cleat, stern cleat yaw) in her frame (Unreal axes)."""
    if TAG == "J22":   # the hero's sockets (Inputs/j22-hero/J22H_sockets.json) and kit layout (Tools/boatkit/layouts/j22.json)
        return {s_: (Vector((3.03, s_ * 0.13, 0.8474)), Vector((-3.05, s_ * 0.614, 0.80)), s_ * math.radians(25)) for s_ in (1, -1)}
    bx, sx = H["bow_x"] - 0.40, H["stern_x"] + 0.25
    return {s_: (Vector((bx, s_ * 0.12, deck_z(bx) + 0.01)), Vector((sx, s_ * (half_beam(sx) - 0.12), deck_z(sx) + 0.01)), s_ * math.radians(20))
            for s_ in (1, -1)}


def rope_strands(path, d, sides=4, phase=0.0, swell=None):
    """Three-strand rope (strand tubes) along a path given in her frame."""
    sts, sr = RW.strands([Vector(P(p)) for p in path], d, phase=phase, step=3.3 * d / 8, swell=swell)
    for pts in sts:
        tube_b(pts, sr, "Rope", sides)


def rope_plain(path, d):
    tube(RW.resample(path, 0.04), d / 2, "Rope", 8)


def tube_b(path, radius, slot, sides=6, radii=None):
    """tube() for a path already in Blender's axes (so a right-hand lay stays right-handed)."""
    pts = [Vector(p) for p in path]
    F = RW.frames(pts)
    m = SLOTS.index(slot)
    rings = []
    for i, (p, (t, u, w)) in enumerate(zip(pts, F)):
        r = radii[i] if radii else radius
        rings.append([bm.verts.new(p + (u * math.cos(2 * math.pi * k / sides) + w * math.sin(2 * math.pi * k / sides)) * r) for k in range(sides)])
    for a_, b_ in zip(rings, rings[1:]):
        for k in range(sides):
            f = bm.faces.new((a_[k], a_[(k + 1) % sides], b_[(k + 1) % sides], b_[k]))
            f.material_index = m
    for ring, rev in ((rings[0], True), (rings[-1], False)):
        f = bm.faces.new(list(reversed(ring)) if rev else ring)
        f.material_index = m


def to_frame(pts, origin, yaw):
    """Cleat-frame points (X along the horns) into her frame."""
    c, s_ = math.cos(yaw), math.sin(yaw)
    return [Vector((origin.x + p[0] * c - p[1] * s_, origin.y + p[0] * s_ + p[1] * c, origin.z + p[2])) for p in pts]


def from_frame(v, yaw):
    c, s_ = math.cos(yaw), math.sin(yaw)
    return (v[0] * c + v[1] * s_, -v[0] * s_ + v[1] * c)


def fender(top, dia, length, slot, covered):
    """A twin-eye fender hanging from its top eye at `top` (her frame): ribbed lathe body, an eye lug at each end."""
    R_ = dia / 2
    prof = RW.fender_profile(dia, length, 0.045, 28)
    segs = 10 if covered else 36
    ribs = 0 if covered else 12
    m = SLOTS.index(slot)
    rings = []
    z0 = top.z - (length - 0.017)
    for z, r in prof:
        full = (r / R_) ** 4
        ring = []
        for k in range(segs):
            a = 2 * math.pi * k / segs
            rr = r * (1.06 if covered else 1.0) * (1 + (0.03 * (0.5 + 0.5 * math.cos(ribs * a)) ** 6 * full if ribs else 0))
            ring.append(bm.verts.new(P((top.x + rr * math.cos(a), top.y + rr * math.sin(a), z0 + z))))
        rings.append(ring)
    for a_, b_ in zip(rings, rings[1:]):
        for k in range(segs):
            f = bm.faces.new((a_[k], a_[(k + 1) % segs], b_[(k + 1) % segs], b_[k]))
            f.material_index = m
    for ring, rev in ((rings[0], True), (rings[-1], False)):
        f = bm.faces.new(list(reversed(ring)) if rev else ring)
        f.material_index = m
    for zc in (top.z, z0 + 0.017):      # the eye lugs: a moulded ring round the rope hole, in the fender's XZ plane
        ring = [Vector((top.x + 0.014 * math.cos(2 * math.pi * k / 12), top.y, zc + 0.014 * math.sin(2 * math.pi * k / 12))) for k in range(13)]
        tube(ring, 0.0065, slot, 6)


FX = {1: (H["max_beam_x"] + 0.3,), 2: (H["max_beam_x"] + 0.9, H["max_beam_x"] - 0.6),
      3: (H["max_beam_x"] + 1.3, H["max_beam_x"] + 0.2, H["max_beam_x"] - 0.9)}
if TAG == "J22":   # forward one on the lower shroud's chainplate (its line is hitched to the shroud), the aft one by the jib track
    FX = {1: (0.52,), 2: (0.52, -1.05), 3: (1.4, 0.52, -1.05)}
# Moving boats carry the knots and hanging lines, with separate pendulums pivoted at their eyes.
eyes, spans = [], []
hitches = bmesh.new() if MOORED else None
low_tang = S.get("LowerTang")
for side in (1, -1):
    for i, x in enumerate(FX[VAR["fenders"]]):
        drop = 0.10 + (0.06 * ((V + i) % 3) if V else 0.0)   # tied at different heights on the variants
        dz = deck_z(x)
        hb = half_beam(x)
        top = Vector((x, side * (hb + FENDER[0] / 2 + 0.008), dz - drop))
        if MOORED:
            eyes.append(top)
        else:
            fender(top, FENDER[0], FENDER[1], "FenderBlue" if VAR["fcover"] else "Deck", VAR["fcover"])
        rail = Vector((x, side * (hb + 0.004), dz + LINE_D / 2))
        chain = S.get("ChainplateLower_S" if side > 0 else "ChainplateLower_P")
        if TAG == "J22":
            chain = Vector((0.52, side * 1.0856, 0.686))       # the hero's lower chainplate (J22H_sockets.json)
        if TAG == "J22" and abs(x - 0.52) < 0.01 and chain is not None and low_tang is not None:
            # a clove hitch on the lower shroud, a hand's width above the turnbuckle
            ax = (Vector((low_tang.x, low_tang.y * side if low_tang.y else 0.0, low_tang.z)) - chain).normalized()
            hc = chain + ax * 0.30
            hitch = RW.clove_hitch(hc, ax, 0.0024, LINE_D * 0.85, rail + Vector((0, -side * 0.02, 0.05)), tail=0.10)
            rope_strands(hitch, LINE_D * 0.85)
            rope_plain([hitch[0], rail, rail + Vector((0, side * 0.01, -0.02)), top + Vector((0, 0, 0.012))], LINE_D * 0.85)
        else:
            # hitched round a deck fitting inboard (the jib track's end on the J/22, a stanchion base on the others)
            inb = Vector((x + 0.02, side * (hb - 0.10), dz + 0.012))
            hitch = RW.clove_hitch(inb, (1, 0, 0), 0.010, LINE_D * 0.85, rail, tail=0.05)
            rope_strands(hitch, LINE_D * 0.85)
            rope_plain([hitch[0], rail, rail + Vector((0, side * 0.01, -0.02)), top + Vector((0, 0, 0.012))], LINE_D * 0.85)


def dock_line(cleat, yaw, dock, dock_yaw, droop, eye_len=0.305):
    """A dock line: its spliced eye round her cleat, over the rail, a little slack, and a cleat hitch on the dock's."""
    d = LINE_D
    rail_x = cleat.x + (0.15 if cleat.x < 0 else 0.25)
    rail = Vector((rail_x, math.copysign(half_beam(rail_x) + 0.01, cleat.y if abs(cleat.y) > 0.01 else dock.y), deck_z(rail_x) + d))
    if cleat.x < 0:
        rail = Vector((cleat.x + 0.1, math.copysign(half_beam(cleat.x + 0.1) + 0.01, cleat.y), deck_z(cleat.x + 0.1) + d))
    # the hitch on the dock's cleat, the line leading off towards her rail
    lead_d = from_frame(rail - dock, dock_yaw)
    h = RW.cleat_hitch(DOCK_CLEAT["L"], d, lead_d, DOCK_CLEAT["h_under"], DOCK_CLEAT["h_top"], DOCK_CLEAT["half_w"], DOCK_CLEAT["foot_x"])
    h = to_frame(h, dock, dock_yaw)
    # the eye round her cleat, the throat towards the rail
    lead_b = from_frame(rail - cleat, yaw)
    loop, throat = RW.eye_on_cleat(BOAT_CLEAT["L"], d, lead_b, eye_len, under=d / 2 + 0.001)
    loop = to_frame(loop, cleat, yaw)
    throat = to_frame([throat], cleat, yaw)[0]
    rope_strands(loop, d)
    ld = (rail - throat).normalized()
    splice = 5 * 3.3 * d
    stand_near = RW.smooth([throat, throat + ld * min(0.5 * (rail - throat).length, splice + 0.05)], d * 0.4)
    sl = min(splice, RW.length(stand_near) - 0.01)
    rope_strands(stand_near, d, swell=(0.0, sl))
    for pts, radii in RW.tucks([Vector(P(p)) for p in stand_near], d, 0.0, sl):
        if len(pts) > 2:
            tube_b(pts, 1.0, "Rope", 4, radii=radii)
    # the span: from the splice's end over the rail and down to the hitch's lead (0.5 m out from the dock cleat)
    global bm
    if MOORED:
        rope_plain([stand_near[-1], rail], d)
        spans.append((rail, h[0], droop))
        if V:
            return
        hull_mesh, bm = bm, hitches
    else:
        rope_plain([stand_near[-1], rail] + RW.sag(rail, h[0], droop, 16)[1:], d)
    near = RW.resample(h, 0.004)
    rope_strands(near, d, phase=2.0)
    if MOORED:
        bm = hull_mesh


cleats = boat_cleats()
if SLIP:
    for side in (1, -1):
        bow_c, stern_c, syaw = cleats[side]
        dock_line(bow_c, 0.0, ROW_CLEATS[side], math.pi / 2, 0.06)              # bow lines to the row's edge
        dock_line(stern_c, syaw, FINGER_CLEAT[side], 0.0, 0.10 if side > 0 else 0.16)   # stern line / quarter spring
else:
    bow, stern = H["bow_x"], H["stern_x"]
    for side in (1, -1):
        for a_, b_, dr in (((bow - 0.25, side * 0.2, deck_z(bow - 0.25) + 0.06), (bow + 0.7, side * 1.25, 0.5), 0.12),
                           ((stern + 0.3, side * (half_beam(stern + 0.3) - 0.08), deck_z(stern + 0.3) + 0.05), (stern - 0.35, side * 1.75, 0.5), 0.1),
                           ((bow - 0.6, side * (half_beam(bow - 0.6) - 0.05), deck_z(bow - 0.6) + 0.08), (stern + 1.2, side * 1.75, 0.5), 0.15)):
            if MOORED:
                spans.append((Vector(a_), Vector(b_), dr))
            else:
                rope_plain(RW.sag(a_, b_, dr, 14), LINE_D)

# ---------------------------------------------------------------- Graphics G6: the variants' dress and gear
# The cockpit per class: aft and forward ends, half width, sole height (build_j22.py, build_fleet.py SPECS); the cabin top.
COCKPIT = {"J22": (-3.27, -0.72, 0.62, 0.30), "Catalina22": (-3.05, -0.78, 0.63, sheer + 0.03 - 0.42),
           "Catalina30": (-4.05, -1.32, 0.82, sheer + 0.04 - 0.5)}[TAG]
CABIN_TOP = S["LazySheetVia"].z - 0.065 if "LazySheetVia" in S else sheer + 0.3


def box(c, h, slot, yaw=0.0):
    cs, sn = math.cos(yaw), math.sin(yaw)
    vs = []
    for dz in (-1, 1):
        for dx, dy in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            x, y = dx * h[0], dy * h[1]
            vs.append(bm.verts.new(P((c[0] + x * cs - y * sn, c[1] + x * sn + y * cs, c[2] + dz * h[2]))))
    m = SLOTS.index(slot)
    for q in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
        f = bm.faces.new([vs[i] for i in q])
        f.material_index = m


def sheet(pts, slot):
    """A two-sided panel (canvas, tarp, flag): each side its own face."""
    m = SLOTS.index(slot)
    for seq in (pts, list(reversed(pts))):
        f = bm.faces.new([bm.verts.new(P(v)) for v in seq])
        f.material_index = m


x0, x1, hw, sole = COCKPIT
gear = VAR["gear"]
if not MOORED and VAR["jib"] == "bag" and "ForestayTack" in S:
    # The jib in its bag on the foredeck, lashed down behind the stay.
    a = S["ForestayTack"]
    bag = [Vector((a.x - 0.25 - 1.3 * k / 6, 0.04 * math.sin(k), sheer + 0.12 + 0.02 * math.sin(k * 1.3))) for k in range(7)]
    tube(bag, 0.14 if big else 0.11, JIB_SLOT, 10, 0.09 if big else 0.07)
if not MOORED and VAR["tarp"]:
    # A grey canvas cover tented over the boom from the mast to the stern, tied off to the toe rails.
    for k in range(9):
        xa = gx - 0.2 - (gx - 0.2 - x0) * k / 9
        xb = gx - 0.2 - (gx - 0.2 - x0) * (k + 1) / 9
        za, zb = gz + 0.12 - 0.06 * k / 9, gz + 0.12 - 0.06 * (k + 1) / 9
        for side in (1, -1):
            ya, yb = side * half_beam(xa) * 0.97, side * half_beam(xb) * 0.97
            sheet([(xa, 0, za), (xb, 0, zb), (xb, yb, sheer + 0.12), (xa, ya, sheer + 0.12)], "Tarp")
if "dodger" in gear and TAG != "J22":
    # A dodger over the companionway: canvas on a stainless frame, a clear window across its front.
    dx0 = x1 + 0.05
    hwd = hw + 0.08
    arch = lambda x, rise: [(x, hwd * math.cos(math.pi * k / 10), sheer + 0.05 + rise * math.sin(math.pi * k / 10)) for k in range(11)]
    rise = 0.7 if big else 0.55
    pa, pb = arch(dx0, rise), arch(dx0 + 0.55, rise * 0.92)
    for k in range(10):
        sheet([pa[k], pa[k + 1], pb[k + 1], pb[k]], VAR["cover"] or "SailCover")
    tube(arch(dx0, rise), 0.012, "Stainless", 6)
    tube(arch(dx0 + 0.55, rise * 0.92), 0.012, "Stainless", 6)
    # The window panel across the front, set into the canvas.
    pf = arch(dx0 + 0.552, rise * 0.92)
    for k in (3, 4, 5, 6):
        sheet([(v[0] + 0.004, v[1], v[2] - 0.01) for v in (pf[k], pf[k + 1], (pf[k + 1][0], pf[k + 1][1] * 0.9, pf[k + 1][2] - 0.18), (pf[k][0], pf[k][1] * 0.9, pf[k][2] - 0.18))], "CabinWindow")
if "cooler" in gear:
    cx = x0 + 0.35 * (x1 - x0)
    box((cx, 0.12, sole + 0.17), (0.25, 0.17, 0.17), "Deck", 0.15)
    box((cx, 0.12, sole + 0.355), (0.26, 0.18, 0.025), "CoolerLid", 0.15)
if "bucket" in gear:
    bx = x0 + 0.6 * (x1 - x0)
    tube([(bx, -0.2, sole), (bx, -0.2, sole + 0.3)], 0.13, "BlackPlastic", 12, 0.15)
if "cushions" in gear:
    for side in (1, -1):
        box((0.5 * (x0 + x1), side * (hw - 0.17), sole + 0.2 + 0.03), (0.4 * (x1 - x0), 0.16, 0.03), "SailCoverTan")
if "tillercover" in gear and "TillerEnd" in S and "RudderStock" in S:
    a, b = S["RudderStock"], S["TillerEnd"]
    tube([a + (b - a) * (0.15 + 0.85 * k / 6) + Vector((0, 0, 0.03)) for k in range(7)], 0.04, VAR["cover"] or "SailCover", 8, 0.03)
if "boathook" in gear:
    tube([(x1 + 0.1, 0.35, CABIN_TOP + 0.03), (x1 + 2.0, 0.42, CABIN_TOP + 0.03)], 0.014, "Aluminium", 6)
    box((x1 + 2.05, 0.42, CABIN_TOP + 0.03), (0.06, 0.02, 0.02), "BlackPlastic")
if "outboard" in gear:
    # A Mercury outboard tilted up on its bracket off the transom (port side, clear of the rudder).
    sx = H["stern_x"] - 0.12
    box((sx, -0.42, sheer - 0.05), (0.06, 0.16, 0.12), "Stainless")                         # the bracket
    box((sx - 0.22, -0.42, sheer + 0.18), (0.22, 0.15, 0.17), "BlackPlastic", 0.0)         # the cowl
    tube([(sx - 0.2, -0.42, sheer + 0.02), (sx - 0.62, -0.42, sheer - 0.12)], 0.045, "BlackPlastic", 8, 0.03)  # leg, tilted
    tube([(sx - 0.62, -0.42, sheer - 0.12), (sx - 0.7, -0.42, sheer - 0.14)], 0.05, "Aluminium", 8)            # lower unit
    tube([(sx - 0.05, -0.32, sheer + 0.16), (sx + 0.35, -0.32, sheer + 0.12)], 0.012, "Aluminium", 6)        # tiller arm
burgee = None
if "burgee" in gear and "BackstayPlate" in S and "MastheadAft" in S:
    a, b = S["BackstayPlate"], S["MastheadAft"]
    p = a + (b - a) * 0.25
    if MOORED:
        burgee = p, (b-a).normalized()
    else:
        sheet([(p.x, p.y, p.z + 0.25), (p.x, p.y, p.z), (p.x - 0.4, p.y + 0.04, p.z + 0.11)], "SailCoverRed")

def cloth_line(points, r, slot="Rope", sides=6):
    """Transport the tube frame around bends, including the vertical sides of sail ties."""
    tube_b([Vector(P(v)) for v in points], r, slot, sides)


def fitted_main():
    # Drooping hem, raised collar against the mast and pinched sections at each webbing tie.
    colour = VAR["cover"] or "Dacron"
    edge = "SailCover" if colour in ("Dacron", "SailCoverTan") else "SailCoverTan"
    scale = 1.18 if big else 1.0
    ties = (0.13, 0.37, 0.61, 0.85)
    def ring(t, a, lift=0.0):
        x = gx - 0.046 - 0.962 * L * t
        collar = math.exp(-18*t)
        r = scale*(1.0-0.39*t)
        pinch = min(abs(t-u) for u in ties)
        r *= 1.0-0.11*math.exp(-1600*pinch**2)+0.035*math.sin(49*t+V+2*a)
        ripple = 0.009*math.cos(11*a+4*t) if not VAR["cover"] else 0.
        y = (0.151*r+lift+ripple)*math.cos(a)
        z = gz + 0.092 + 0.16*collar-0.036*t+(0.213*r+lift+0.15*collar+ripple)*math.sin(a)
        return Vector((x,y,z))

    first = len(bm.verts)
    stations = [i/100 for i in range(101)]
    rings = [[bm.verts.new(P(ring(t, j*math.pi/12))) for j in range(24)] for t in stations]
    for a,b in zip(rings,rings[1:]):
        for j in range(24):
            k = (j+1)%24
            f = bm.faces.new((a[j],a[k],b[k],b[j]))
            f.material_index = SLOTS.index(colour)
            f.smooth = True
    for ends in (list(reversed(rings[0])),rings[-1]):
        bm.faces.new(ends).material_index = SLOTS.index(colour)
    for side in (0, math.pi):
        for seam in ((-0.38,0.66) if VAR["cover"] else (-0.55,-0.15,0.24,0.56)):
            cloth_line([ring(t,side+seam*math.cos(side),0.002) for t in stations],
                       0.006 if VAR["cover"] else 0.015, edge if VAR["cover"] else "Dacron")
    # Move the piping with its cover. Pin the mast, end caps and each strap.
    for v in bm.verts[first:]:
        t = max(0., min(1., (gx-0.046-v.co.x)/(0.962*L)))
        gap = min(abs(t-u) for u in (0., *ties, 1.))
        free = math.sin(math.pi*0.5*min(1.,max(0.,(gap-0.012)/0.105)))**2
        motion[v] = (free*(1.9 if VAR["cover"] else 1.1), 12*t+v.co.z*2)
    for t in ties:
        # A flat band follows the actual compressed section rather than cutting through the cover.
        for j in range(24):
            a,b = j*math.pi/12,(j+1)*math.pi/12
            sheet([ring(u,v,0.005) for u,v in ((t-.007,a),(t-.007,b),(t+.007,b),(t+.007,a))],edge)
        for side in (0,math.pi):
            box(ring(t,side,0.012),(0.027,0.008,0.021),"Stainless")
    # Topping lift and an adjustable mainsheet led through blocks at the traveller.
    upper = Vector((gx-L*0.96,0,gz))
    if "MastheadAft" in S:
        cloth_line([upper,S["MastheadAft"]],0.0065)
    if not VAR["tarp"] and V!=5:
        # The three travellers sit at different heights. A cockpit midpoint leaves
        # the lower block hanging in midair, particularly over the Catalina 30 cabin.
        lower = S["Traveler_C"]
        top = S["Boom_Mainsheet"]
        cloth_line([lower-Vector((0,0,0.052)), lower],0.013,"Stainless")
        cloth_line([top, Vector((top.x,0,gz))],0.012,"Stainless")
        for p in (lower,top):
            cloth_line([p-Vector((0,0.048,0)),p+Vector((0,0.048,0))],0.047,"BlackPlastic",10)
        for i in range(4):
            q = Vector((0,(i-1.5)*0.021,0))
            cloth_line([lower+q,top+q],0.006)


def berth_rig():
    # Guards, threaded barrels and swages on each shroud, placed using the class's own sockets.
    for side,tag in ((1,"S"),(-1,"P")):
        for start,end in (("ChainplateUpper_"+tag,"SpreaderTip_"+tag),("ChainplateLower_"+tag,"LowerTang")):
            if start not in S or end not in S:
                continue
            foot = S[start]
            d = (S[end]-foot).normalized()
            for lo,hi,r,slot in [(0.,.065,.017,"Stainless"),(.065,.27,.023,"Deck" if V%2 else "Aluminium"),
                                 (.27,.30,.019,"BlackPlastic"),(.30,.40,.011,"Stainless")]:
                cloth_line([foot+lo*d,foot+hi*d],r,slot,8)
        base = S["MastStep"]+Vector((0.015,side*0.086,0.26))
        crown = S["MastStep"]+Vector((0.,side*0.058,0.7))
        # Loops of spare halyard hang off the mast cleat.
        for j in range(4):
            loop = [base+Vector((0.073*math.cos(a),side*(0.012*j+0.009*math.cos(a)),
                                0.186+(0.184+0.008*j)*math.sin(a))) for a in [k*math.pi/12 for k in range(25)]]
            cloth_line(loop,0.0065,"Rope" if side==1 else "SailCoverRed",5)
        cloth_line([loop[6],crown],0.008)
        cloth_line([crown-Vector((0.055,0,0)),crown+Vector((0.055,0,0))],0.012,"Stainless")
    if VAR["jib"]=="bag":
        # A folded headsail on the foredeck inside a wide zip bag.
        def bag(t):
            x = S["ForestayTack"].x-0.37-t*(1.72 if big else 1.38)
            return Vector((x,0.035*math.sin(6*t),deck_z(x)+0.152))
        pts = [bag(i/24) for i in range(25)]
        tube_b([Vector(P(q)) for q in pts],1.,JIB_SLOT,14,radii=[0.113+0.055*math.sin(i*math.pi/24) for i in range(25)])
        for t in (0.19,0.79):
            q=bag(t)
            y=half_beam(q.x)*0.89
            cloth_line([(q.x,-y,deck_z(q.x)),q+Vector((0,-0.072,0.15)),q+Vector((0,0.072,0.15)),
                        (q.x,y,deck_z(q.x))],0.012,"Rope")


def boom_tent():
    # Sloping panels with a stitched ridge, catenary hems and individual tie-downs.
    colour = "SailCover" if V==4 else "SailCoverTan"
    trim = "SailCoverTan" if V==4 else "SailCover"
    def point(t,u,side):
        xa=gx-0.14 if V==4 else x1-0.04
        xb=max(x0+0.21,clew.x+0.015)
        x=xa+(xb-xa)*t
        wave=math.sin(4*math.pi*t)**2
        y=half_beam(x)*(0.91-0.045*wave)*u
        ridge=gz+(0.465 if big else 0.425)-0.178*t
        z=ridge*(1-u)+(deck_z(x)+0.136+0.044*wave)*u
        z+=(-0.075+0.016*math.sin(41*t+2*u))*math.sin(math.pi*u)
        return Vector((x,side*y,z))
    for side in (1,-1):
        first = len(bm.verts)
        for i in range(40):
            for j in range(10):
                sheet([point(t/40,u/10,side) for t,u in ((i,j),(i+1,j),(i+1,j+1),(i,j+1))],colour)
        cloth_line([point(i/40,1.,side) for i in range(41)],0.015,trim)
        # Hems move with the tent. Ridge, sewn ribs and webbing ties stay fixed.
        a, b = point(0,0,side), point(1,0,side)
        for v in bm.verts[first:]:
            t = (v.co.x-a.x)/(b.x-a.x)
            u = min(1.,abs(v.co.y)/abs(point(t,1,side).y))
            free = math.sin(4*math.pi*t)**2 * (0.6*u+math.sin(math.pi*u))
            motion[v] = (5.2*free, 11*t+2*u+side)
        for t in (0.,.25,.5,.75,1.):
            seam=[point(t,j/10,side) for j in range(11)]
            cloth_line(seam,0.009,trim if t in (0.,1.) else colour)
            q=seam[-1]
            end=Vector((q.x,side*(half_beam(q.x)-0.02),deck_z(q.x)))
            cloth_line([q,end],0.0075)
            box(q,(0.027,0.014,0.018),"Stainless")
    cloth_line([point(i/40,0,1) for i in range(41)],0.019,trim)


if MOORED:
    fitted_main()
    berth_rig()
    if VAR["tarp"] or V==5:
        boom_tent()

style = "Moored" if MOORED else "Berthed"
def export_part(name, bm):
    mesh = bpy.data.meshes.new(f"SM_{TAG}_{name}")
    bm.verts.index_update()
    weights = {v.index: uv for v,uv in motion.items()} if name.startswith("Moored") else {}
    bm.to_mesh(mesh)
    tris = sum(len(f.verts) - 2 for f in bm.faces)
    bm.free()
    for s in SLOTS:
        mesh.materials.append(bpy.data.materials.get(s) or bpy.data.materials.new(s))
    uv = mesh.uv_layers.new(name="UVMap")
    if weights:
        for loop in mesh.loops:
            travel, wave = weights.get(loop.vertex_index, (0., 0.))
            uv.data[loop.index].uv = (travel, 1.-wave)
    pack_slots(mesh)
    obj = bpy.data.objects.new(mesh.name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(filepath=os.path.join(MODELS, mesh.name + ".fbx"), use_selection=True, axis_forward="X", axis_up="Z",
                             apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS", mesh_smooth_type="FACE", add_leaf_bones=False, bake_space_transform=True)
    print(f"Berthed: {TAG} {V} {tris}")


export_part(style + (f"_{V}" if V else ""), bm)
if MOORED:
    if not V and SLIP:
        export_part("Hitches", hitches)
    else:
        hitches.free()
    if V in (0, 1):
        bm = bmesh.new()
        fender(Vector((0, 0, 0)), *FENDER, "FenderBlue" if V else "Deck", bool(V))
        export_part("FenderBlue" if V else "Fender", bm)
    # Export the very same coordinates used by the mesh builder, in centimetres.
    def xyz(v):
        return "FVector(" + ", ".join(f"{x*100:.3f}" for x in v) + ")"
    with open(os.path.join(MODELS, "MooringPoints.inl"), "a") as out:
        if not V:
            out.write(f"case EBoatType::{TAG}:\n")
            for rail, end, sag in spans:
                out.write(f"\tAddLine({xyz(rail)}, {xyz(end)}, {sag*100:.1f});\n")
            out.write("\tswitch (Dress)\n\t{\n")
        if burgee is not None:
            out.write(f"\tcase {V}: B.Burgee = {xyz(burgee[0])}; B.Stay = {xyz(burgee[1]*0.01)}; ")
        else:
            out.write(f"\tcase {V}: ")
        points = ", ".join(map(xyz, eyes[:len(eyes)//2]))
        out.write(f"AddPairs({str(VAR['fcover']).lower()}, {{{points}}}); break;\n")
        if V == 5:
            out.write("\t}\n\tbreak;\n")

"""Visual V7: the other boats of the fleet, built from code in Blender (headless), like the J/22 (build_j22.py).

    blender -b --factory-startup -P Tools/blender/build_fleet.py -- <boat.json> <Tag> <out dir>

<boat.json> comes from Tools/BoatExport (the FBoatConfig the physics floats and sails). As with the J/22, every hull
below the waterline is exactly the physics hull surface (FHullShape::BottomZ at the computed canoe depth, each hull at
its CenterY with its DepthScale and DepthOffset), so the model's displaced volume and centre of buoyancy are the
physics'. Above the water the bow sharpens toward the real boat, and the class's own deck goes on top: cockpits and
cabin trunks, lifelines and pulpits on the keelboats, a trampoline and beams on the Hobie, akas and nets on the Corsair,
a bridgedeck, saloon and bimini on the Lagoon, from the class drawings and photos. Keels and boards reach the physics'
draft. Each class's rig is built from the same numbers (mast, spreaders, boom, the Sunfish's lateen yard) with sockets
only for the fittings that class has (an unstayed ILCA has no shroud plates); the game draws its wires from them.

Writes <out>/SM_<Tag>_Hull.fbx, _Mast, _Boom, _Rudder and <Tag>_sockets.json (Unreal frame, cm), like the J/22.
With FLEET_SHAPE_BLEND=1 (the shape loop, docs/shape-loop) it also saves <out>/<Tag>_shape.blend after the export: the
hull mesh split by the part each face was built in (SHAPE_PARTS) into <Tag>_<Part> objects, beside the rudder, mast and
boom, and <Tag>_shape_report.json (the canoe body's volume and centre of buoyancy with the physics'). The fbx files
are the same either way.
Frames as in build_j22.py: Unreal's body frame (X forward, Y starboard, Z up, metres, origin on the design waterline
amidships); points go into Blender as (x, -y, z).
"""
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from boat_packs import pack_slots  # noqa: E402  (pc/boat-slots)

ARGS = sys.argv[sys.argv.index("--") + 1:]
CFG = json.load(open(ARGS[0]))
TAG = ARGS[1]
OUT = ARGS[2]
os.makedirs(OUT, exist_ok=True)

MAIN_DEPTH = CFG["canoe_depth"]
RIG = CFG["rig"]
HULLS = CFG["hulls"]
DRAFT = CFG["draft"]

SLOTS = ["Topsides", "Bootstripe", "CoveStripe", "Antifouling", "Keel", "Deck", "NonSkid", "CabinWindow",
         "Stainless", "Aluminium", "BlackPlastic", "Wood", "Graphics", "Rubrail", "SailCover", "Rope",   # Rope last: the earlier slots keep their indices
         "Rubber", "PaintedAluminium", "Teak", "Carbon", "CarbonMatte",   # the shared kit's other library slots (place_kit)
         "Webbing",   # the dinghies' hiking strap (kind 14; its own slot, in no pack)
         "SailCoverTan"]  # Catalina 30 cover ties (PackCanvas)
CANOE = ("Topsides", "Bootstripe", "CoveStripe", "Antifouling", "PackCanoe")   # (packed: boat_packs.json's PackCanoe is exactly these)

# Per class: the deck and fittings the physics doesn't describe (metres, body frame), from the class drawings.
SPECS = {
    "HR69": dict(crown=0.06, rig="cruiser"),   # the Veyrholm 69: hull, deck and cabin from Tools/blender/hr69.py
    # (shape wave 5, crown_table: the deck's crown over the sheer along the boat, as fractions of the length from the
    # transom, measured on the TurboSquid 1460907 (Inputs/shape-sunfish on the inputs branch): 12 mm at the transom,
    # 63-65 mm just forward of the well, nothing at the bow; it had been 35 mm everywhere ("crown", kept for the well's sole: sole_z))
    "Sunfish": dict(paint=False, crown=0.035, crown_table=((0.0, 0.012), (0.1, 0.028), (0.2, 0.041), (0.28, 0.0505), (0.5, 0.063),
                                                           (0.6, 0.065), (0.65, 0.065), (0.75, 0.048), (0.85, 0.030), (0.95, 0.013), (1.0, 0.0)),
                    # (shape wave 5, well: the well 0.32-0.44 m further forward, from just behind the trunk, and 12 cm
                    # longer: the TurboSquid 1460907 reference's opening, 1.24-2.04 m from its transom, scaled to her
                    # length; it had been -1.18 to -0.52, aft of the reference's by most of its own length. CrewPose.cpp's
                    # well follows it.)
                    cockpit=(-0.86, -0.08, 0.29, 0.20), trunk=True, rig="lateen", tiller=True),
    "ILCA7": dict(paint=False, crown=0.05, cockpit=(-1.62, -0.22, 0.31, 0.22), trunk=True, rig="una", tiller=True, vang=True),
    "Catalina22": dict(paint=True, crown=0.05, cockpit=(-3.05, -0.78, 0.63, 0.42), cabin=(-0.78, 1.70, 0.62, 0.42), rig="masthead",
                       tiller=True, lifelines=True, outboard=True, spreader=0.62, winch_x=-1.05),
    "Catalina30": dict(paint=True, crown=0.06, cockpit=(-4.05, -1.32, 0.82, 0.5), cabin=(-1.32, 2.85, 0.92, 0.6), rig="masthead",
                       wheel=-3.45, lifelines=True, spreader=0.95, winch_x=-1.65),
    # (the rebuilt Hobie 16, docs/hobie16-10: her drawn deck stands 11 mm over the physics sheer at the centreline, as
    # CrewPose.cpp DeckCrown has it)
    "Hobie16": dict(paint=False, crown=0.011, rig="beachcat", beams=(0.55, -1.75), tiller=True),
    "Corsair880": dict(paint=True, crown=0.05, cockpit=(-3.75, -0.95, 0.62, 0.45), cabin=(-0.95, 2.2, 0.62, 0.48), rig="tri",
                       akas=(1.55, -1.75), tiller=True, outboard=True, spreader=1.1, winch_x=-1.2, bowsprit=1.25),
    "Lagoon42": dict(paint=True, crown=0.04, rig="cruisingcat", bridgedeck=(-4.6, 4.3), spreader=1.6),
}
SPEC = SPECS[TAG]

# The shape loop's sections (docs/shape-loop): every face of the hull mesh remembers the part it was built in, so the
# saved .blend can be split into objects by moulding. Only with FLEET_SHAPE_BLEND=1; the fbx export never carries it.
SHAPE_BLEND = os.environ.get("FLEET_SHAPE_BLEND") == "1"
SHAPE_PARTS = ["Fittings", "Hull", "Deck", "Well", "Board", "Cabin"]
_PART = ["Fittings"]


class shape_part:
    """`with shape_part("Deck"):` tags the faces built inside it (the default is Fittings)."""
    def __init__(self, name):
        self.name = name

    def __enter__(self):
        _PART.append(self.name)

    def __exit__(self, *exc):
        _PART.pop()


# ---------------------------------------------------------------- the physics hulls (FHullShape, BoatModel.cpp)

class Hull:
    def __init__(self, h):
        self.h = h
        self.cy = h["center_y"]

    def deck_half_beam(self, x):
        h = self.h
        if x > h["max_beam_x"]:
            u = (x - h["max_beam_x"]) / (h["bow_x"] - h["max_beam_x"] + 0.02)
            return h["max_half_beam"] * math.sqrt(max(0.0, 1.0 - u * u))
        u = (h["max_beam_x"] - x) / h["aft_length"]
        return max(h["max_half_beam"] - h["transom_beam_loss"] * u * u, 0.02)

    def sheer(self, x):
        h = self.h
        return h["sheer_z"] + h["sheer_rise"] * max(0.0, (x - h["sheer_rise_from_x"]) / max(h["bow_x"] - h["sheer_rise_from_x"], 1e-3))

    def keel_line_depth(self, x):
        h = self.h
        d = MAIN_DEPTH * h["depth_scale"]
        u = (x - h["waterline_mid_x"]) / h["waterline_half_length"]
        if abs(u) <= 1.0:
            return d * (1.0 - u * u) - h["depth_offset"]
        return -(abs(u) - 1.0) * h["waterline_half_length"] * (h["bow_overhang_slope"] if u > 0 else h["stern_overhang_slope"]) - h["depth_offset"]

    def sharp_half_beam(self, x):
        h = self.h
        if x <= h["max_beam_x"]:
            return self.deck_half_beam(x)
        u = (x - h["max_beam_x"]) / (h["bow_x"] - h["max_beam_x"] + 0.02)
        return h["max_half_beam"] * (1.0 - min(u, 1.0) ** 2.2) ** 0.92

    def half_beam(self, x, z):
        # Below the water: the physics. Above it the entry sharpens over the first 0.35 m (scaled to the hull's height).
        k = min(max(z / (0.35 * max(self.h["sheer_z"] / 0.62, 0.4)), 0.0), 1.0)
        k = k * k * (3 - 2 * k)
        return (1 - k) * self.deck_half_beam(x) + k * self.sharp_half_beam(x)

    def section_point(self, x, r):
        d, s = self.keel_line_depth(x), self.sheer(x)
        z = -d + (d + s) * r ** self.h["bilge_power"]
        return (x, self.cy + self.half_beam(x, z) * r, z), z

    def r_at_z(self, x, z):
        d, s = self.keel_line_depth(x), self.sheer(x)
        t = min(max((z + d) / max(d + s, 1e-6), 0.0), 1.0)
        return t ** (1.0 / self.h["bilge_power"])

    def bottom_z(self, x, y):
        d = self.keel_line_depth(x)
        b = max(self.deck_half_beam(x), 1e-3)
        r = min(abs(y - self.cy) / b, 1.0)
        return -d + (d + self.sheer(x)) * r ** self.h["bilge_power"]

    def deck_z(self, x, y):
        b = max(self.sharp_half_beam(x), 1e-3)
        if "crown_table" in SPEC:
            return self.sheer(x) + self.crown_at(x) * max(0.0, 1.0 - ((y - self.cy) / b) ** 2)
        return self.sheer(x) + SPEC["crown"] * max(0.0, 1.0 - ((y - self.cy) / b) ** 2)

    def crown_at(self, x):
        """shape wave 5: the deck's crown over the sheer along the boat, SPEC "crown_table" (fraction of the length
        from the transom, metres), interpolated."""
        tab = SPEC["crown_table"]
        f = (x - self.h["stern_x"]) / (self.h["bow_x"] - self.h["stern_x"])
        f = min(max(f, tab[0][0]), tab[-1][0])
        for (fa, ca), (fb, cb) in zip(tab, tab[1:]):
            if f <= fb:
                return ca + (cb - ca) * (f - fa) / max(fb - fa, 1e-9)
        return tab[-1][1]

    def sole_z(self, x, w, depth):
        """A dinghy well's sole, `depth` under the deck at its side walls (w off the centreline). With crown_table the sole
        stays where the old 35 mm crown put it (0.047 m up: CrewPose.cpp's well SoleZ and the hiking strap), the walls
        growing by the deeper crown."""
        if "crown_table" in SPEC:
            b = max(self.sharp_half_beam(x), 1e-3)
            return self.sheer(x) + SPEC["crown"] * max(0.0, 1.0 - (w / b) ** 2) - depth
        return self.deck_z(x, self.cy + w) - depth


class StationHull(Hull):
    """C22 slice 10 (docs/c22-11): a fleet hull drawn by its sections (the Catalina 22's FHullShape::Stations, from
    Catalina22HullData.inl), which BoatExport writes as "hull_stations". As in build_j22.py the hull is built on them
    exactly as the physics reads them (straight between stations, and between a section's points by index, sunk by
    canoe_depth - station_depth), so the canoe body's volume and centre of buoyancy are the physics'. Without this the
    fleet model took the formula fields, which for a hull with stations are only a stand-in fit (17% short on the C22)."""

    def __init__(self, h, st):
        super().__init__(h)
        self.st = st["list"]
        self.sx = [s["x"] for s in self.st]
        self.sink = MAIN_DEPTH - st["station_depth"]
        self.np = len(self.st[0]["y"])

    def _at(self, x):
        x = min(max(x, self.sx[0]), self.sx[-1])
        i = 0
        while i < len(self.sx) - 2 and x > self.sx[i + 1]:
            i += 1
        return self.st[i], self.st[i + 1], (x - self.sx[i]) / max(self.sx[i + 1] - self.sx[i], 1e-9)

    def _yz(self, x, u):
        """The section at x, u from 0 on the keel to 1 at the sheer (along its points), as (half breadth, z)."""
        a, b, t = self._at(x)
        k = min(max(u, 0.0), 1.0) * (self.np - 1)
        j = min(int(k), self.np - 2)
        f = k - j
        ya = a["y"][j] + (a["y"][j + 1] - a["y"][j]) * f
        yb = b["y"][j] + (b["y"][j + 1] - b["y"][j]) * f
        za = a["z"][j] + (a["z"][j + 1] - a["z"][j]) * f
        zb = b["z"][j] + (b["z"][j + 1] - b["z"][j]) * f
        return ya + (yb - ya) * t, za + (zb - za) * t - self.sink

    def deck_half_beam(self, x):
        if x < self.sx[0] or x > self.sx[-1]:
            return 0.02
        return max(self._yz(x, 1.0)[0], 0.02)

    def sheer(self, x):
        a, b, t = self._at(x)
        return a["sheer"] + (b["sheer"] - a["sheer"]) * t

    def keel_line_depth(self, x):
        return -self._yz(x, 0.0)[1]

    def sharp_half_beam(self, x):
        return self.deck_half_beam(x)   # the sections are the real boat's entry already

    def r_at_z(self, x, z):
        if z <= self._yz(x, 0.0)[1]:
            return 0.0
        if z >= self._yz(x, 1.0)[1]:
            return 1.0
        lo, hi = 0.0, 1.0
        for _ in range(40):
            m = 0.5 * (lo + hi)
            if self._yz(x, m)[1] < z:
                lo = m
            else:
                hi = m
        return 0.5 * (lo + hi)

    def half_beam(self, x, z):
        """The section's half breadth at height z (the formula hull's half_beam is the same near the sheer, where it is used)."""
        return self._yz(x, self.r_at_z(x, z))[0]

    def section_point(self, x, r):
        y, z = self._yz(x, r)
        return (x, self.cy + y, z), z

    def bottom_z(self, x, y):
        """The hull's underside at (x, y), as FHullShape::BottomZ reads the sections (by point index, straight between)."""
        a, b, t = self._at(x)
        ay = abs(y - self.cy)
        py = pz = None
        for k in range(self.np):
            yk = a["y"][k] + (b["y"][k] - a["y"][k]) * t
            zk = a["z"][k] + (b["z"][k] - a["z"][k]) * t
            if py is not None and ay <= yk:
                return pz + (zk - pz) * (ay - py) / max(yk - py, 1e-6) - self.sink
            if py is None and ay <= yk:
                return zk - self.sink
            py, pz = yk, zk
        return pz - self.sink


_ST = CFG.get("hull_stations")
# Every hull BoatExport marks as drawn by the same sections (both of the Hobie 16's, docs/hobie16-10), each about its
# own centre; the rest (amas, the C22's lone hull aside) keep the formula.
HS = [StationHull(h, _ST) if (_ST and (i == 0 or h.get("stations"))) else Hull(h) for i, h in enumerate(HULLS)]
MAIN = HS[0]


# ---------------------------------------------------------------- mesh building (as build_j22.py)

class Mesh:
    def __init__(self, name):
        self.name = name
        self.bm = bmesh.new()
        self.verts = {}
        self.part = self.bm.faces.layers.int.new("shape_part") if SHAPE_BLEND else None

    def v(self, p):
        x, y, z = p
        key = (round(x, 5), round(-y, 5), round(z, 5))
        vert = self.verts.get(key)
        if vert is None:
            vert = self.bm.verts.new((x, -y, z))
            self.verts[key] = vert
        return vert

    def face(self, pts, slot):
        vs = [self.v(p) for p in pts]
        uniq = []
        for v in vs:
            if not uniq or uniq[-1] is not v:
                uniq.append(v)
        if len(uniq) > 2 and uniq[0] is uniq[-1]:
            uniq.pop()
        if len(uniq) < 3 or len(set(uniq)) < len(uniq):
            return None
        try:
            f = self.bm.faces.new(uniq)
        except ValueError:
            return None
        f.material_index = SLOTS.index(slot)
        f.smooth = True
        if self.part is not None:
            f[self.part] = SHAPE_PARTS.index(_PART[-1])
        return f

    def grid(self, rows, slot, flip=False, slot_fn=None):
        for i in range(len(rows) - 1):
            for j in range(len(rows[i]) - 1):
                q = [rows[i][j], rows[i + 1][j], rows[i + 1][j + 1], rows[i][j + 1]]
                if flip:
                    q.reverse()
                self.face(q, slot_fn(i, j) if slot_fn else slot)

    def finish(self, smooth_angle=35.0, origin=(0, 0, 0), keep=()):
        me = bpy.data.meshes.new(self.name)
        bmesh.ops.remove_doubles(self.bm, verts=self.bm.verts, dist=1e-5)
        if TAG == "HR69":
            # Project the tiny radii and folded upholstery triangle by triangle.
            # A bent quad can place one half edge-on to the shared UV plane.
            detail = [f for f in self.bm.faces if len(f.verts)>3 and SLOTS[f.material_index] not in CANOE]
            bmesh.ops.triangulate(self.bm, faces=detail, quad_method="BEAUTY", ngon_method="BEAUTY")
            self.bm.normal_update()
        # Preserve authored UVs on instrument faces. Other surfaces use metre-scale box projection.
        uv = self.bm.loops.layers.uv.get("UVMap")
        authored = uv is not None
        if not authored:
            uv = self.bm.loops.layers.uv.new("UVMap")
        for f in self.bm.faces:
            if authored and any(loop[uv].uv.length_squared for loop in f.loops):
                continue
            n = f.normal
            ax = max(range(3), key=lambda i: abs(n[i]))
            for loop in f.loops:
                co = loop.vert.co
                loop[uv].uv = (co.y, co.z) if ax == 0 else ((co.x, co.z) if ax == 1 else (co.x, co.y))
        self.bm.to_mesh(me)
        self.bm.free()
        obj = bpy.data.objects.new(self.name, me)
        bpy.context.scene.collection.objects.link(obj)
        used = sorted({p.material_index for p in me.polygons})
        remap = {old: new for new, old in enumerate(used)}
        for name in [SLOTS[i] for i in used]:
            me.materials.append(bpy.data.materials.get(name) or bpy.data.materials.new(name))
        for p in me.polygons:
            p.material_index = remap[p.material_index]
        # pc/boat-slots: one slot per pack (a mast keeps its aluminium: M_BoatMast bends it).
        pack_slots(me, keep=keep)
        ox, oy, oz = origin
        me.transform(Matrix.Translation((-ox, oy, -oz)))
        obj.location = (ox, -oy, oz)
        bpy.context.view_layer.objects.active = obj
        obj.select_set(True)
        try:
            bpy.ops.object.shade_auto_smooth(angle=math.radians(smooth_angle))
        except Exception:
            pass
        obj.select_set(False)
        return obj


def box(m, c, size, slot, yaw=0.0):
    cx, cy, cz = c
    sx, sy, sz = size[0] / 2, size[1] / 2, size[2] / 2
    cs, sn = math.cos(yaw), math.sin(yaw)

    def P(dx, dy, dz):
        return (cx + dx * cs - dy * sn, cy + dx * sn + dy * cs, cz + dz)
    p = [P(-sx, -sy, -sz), P(sx, -sy, -sz), P(sx, sy, -sz), P(-sx, sy, -sz),
         P(-sx, -sy, sz), P(sx, -sy, sz), P(sx, sy, sz), P(-sx, sy, sz)]
    # Wound for Unreal's axes: Mesh.v mirrors Y into Blender, which turns each face over, so list them clockwise here
    # (counter-clockwise lists made every box inside out: cockpit seats you could see the water through).
    for f in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
        m.face([p[i] for i in reversed(f)], slot)


def tube(m, path, radius, slot, sides=10, cap=True):
    pts = [Vector(p) for p in path]
    rings = []
    for i, p in enumerate(pts):
        t = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        a = Vector((0, 0, 1)) if abs(t.z) < 0.9 else Vector((1, 0, 0))
        u = t.cross(a).normalized()
        w = t.cross(u).normalized()
        rings.append([tuple(p + (u * math.cos(2 * math.pi * k / sides) + w * math.sin(2 * math.pi * k / sides)) * radius) for k in range(sides + 1)])
    m.grid(rings, slot)
    if cap:
        for ring, rev in ((rings[0], True), (rings[-1], False)):
            r = ring[:-1]
            m.face(list(reversed(r)) if rev else r, slot)


def drail(m, path, height, back, face, slot, corner=0.004, bulge=0.001, flare=0.26, end=0.6, n=4):
    """A vinyl rail's section swept along a path that runs anticlockwise seen from above (the hull on its right): a back
    `back` m out from the path at its top, leaning in by `flare` per metre down to follow the topsides, a flat face out to
    `face` m crowned by `bulge`, `height` m tall, its outer corners rounded to `corner` (n segments each). Both ends are
    capped, their sections scaled by `end` about the back so the rail closes off instead of stopping square."""
    h, rc = height / 2, corner
    prof = [(back - flare * height, -h)]
    prof += [(face - rc + rc * math.cos(a), -h + rc + rc * math.sin(a)) for a in (-math.pi / 2 + math.pi / 2 * k / n for k in range(n + 1))]
    zs = [-h + rc + (2 * h - 2 * rc) * k / 4 for k in (1, 2, 3)]
    prof += [(face + bulge * math.cos(math.pi / 2 * z / (h - rc)), z) for z in zs]
    prof += [(face - rc + rc * math.cos(a), h - rc + rc * math.sin(a)) for a in (math.pi / 2 * k / n for k in range(n + 1))]
    prof += [(back, h)]
    pts = [Vector(p) for p in path]
    rings = []
    for i, p in enumerate(pts):
        t = pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]
        o = Vector((-t.y, t.x, 0.0)).normalized()  # outward: left of the direction of travel
        k = end if i in (0, len(pts) - 1) else 1.0
        ring = [p + o * (back + (u - back) * k) + Vector((0, 0, h - (h - z) * k)) for (u, z) in prof]
        rings.append([tuple(q) for q in ring + [ring[0]]])
    m.grid(rings, slot)
    # (Mesh.v mirrors y, which turns every face over: the grid's quads come out facing outward, so the caps go the
    # other way round from the rings' own order)
    for ring, rev in ((rings[0], False), (rings[-1], True)):
        r = ring[:-1]
        m.face(list(reversed(r)) if rev else r, slot)


def ttube(m, path, radii, slot, sides=12):
    """A tube whose radius changes along its path (radii per point), capped at both ends (pc/lagoon-fidelity)."""
    pts = [Vector(p) for p in path]
    rings = []
    for i, p in enumerate(pts):
        t = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        a = Vector((0, 0, 1)) if abs(t.z) < 0.9 else Vector((1, 0, 0))
        u = t.cross(a).normalized()
        w = t.cross(u).normalized()
        rings.append([tuple(p + (u * math.cos(2 * math.pi * k / sides) + w * math.sin(2 * math.pi * k / sides)) * radii[i]) for k in range(sides + 1)])
    m.grid(rings, slot)
    for ring, rev in ((rings[0], True), (rings[-1], False)):
        r = ring[:-1]
        m.face(list(reversed(r)) if rev else r, slot)


def naca_loop(chord, thickness, n=20):
    pts = []
    for i in range(n + 1):
        t = 0.5 * (1 - math.cos(math.pi * i / n))
        y = 5 * thickness * (0.2969 * math.sqrt(t) - 0.1260 * t - 0.3516 * t * t + 0.2843 * t ** 3 - 0.1036 * t ** 4)
        pts.append((t * chord, y * chord))
    return pts + [(x, -y) for (x, y) in reversed(pts[1:-1])]


def foil(m, sections, slot, thickness=0.12, y0=0.0, outward=False):
    """A vertical foil through (z, leading edge x, chord[, thickness ratio]) sections. `outward` winds its faces to look
    out (shape wave 5: the Sunfish's board; the others have always been wound inward, drawn two-sided)."""
    rings = []
    for sec in sections:
        z, le_x, chord = sec[:3]
        loop = naca_loop(chord, sec[3] if len(sec) > 3 else thickness)
        ring_pts = [(le_x - x, y0 + y, z) for (x, y) in loop] + [(le_x - loop[0][0], y0 + loop[0][1], z)]
        rings.append(list(reversed(ring_pts)) if outward else ring_pts)
    m.grid(rings, slot)
    m.face(rings[0][:-1], slot)
    m.face(list(reversed(rings[-1][:-1])), slot)


def oface(m, pts, slot, out):
    """A face wound to look along `out` (body frame): Mesh.v mirrors Y, so the list goes in with its own normal inward."""
    n = Vector((0, 0, 0))
    for a, b in zip(pts, pts[1:] + pts[:1]):
        n += Vector(a).cross(Vector(b))
    return m.face(list(reversed(pts)) if n.dot(Vector(out)) > 0 else list(pts), slot)


def fan(m, loop, slot, out):
    """A convex planar outline as triangles from its centroid, each wound to look along `out`: an n-gon with collinear
    points (the transom's) can triangulate into zero-area slivers in the importer."""
    c = tuple(sum(p[k] for p in loop) / len(loop) for k in range(3))
    for a, b in zip(loop, loop[1:] + loop[:1]):
        oface(m, [c, a, b], slot, out)


def slab(m, outline, y0, thick, slot):
    """A flat part: a convex outline in the x-z plane [(x, z)], `thick` across y, centred on y0."""
    a = [(x, y0 - thick / 2, z) for (x, z) in outline]
    b = [(x, y0 + thick / 2, z) for (x, z) in outline]
    oface(m, a, slot, (0, -1, 0))
    oface(m, b, slot, (0, 1, 0))
    cx = sum(x for x, _ in outline) / len(outline)
    cz = sum(z for _, z in outline) / len(outline)
    for i in range(len(outline)):
        j = (i + 1) % len(outline)
        mx, mz = 0.5 * (outline[i][0] + outline[j][0]), 0.5 * (outline[i][1] + outline[j][1])
        oface(m, [a[i], a[j], b[j], b[i]], slot, (mx - cx, 0, mz - cz))


def rounded(x0, z0, x1, z1, r, n=4, corners=(1, 1, 1, 1)):
    """A rectangle's outline in the x-z plane with rounded corners (lower left, lower right, upper right, upper left)."""
    pts = []
    for (cx, cz, a0), on in zip(((x0 + r, z0 + r, 180), (x1 - r, z0 + r, 270), (x1 - r, z1 - r, 0), (x0 + r, z1 - r, 90)), corners):
        if not on:
            pts.append((cx + r * math.cos(math.radians(a0 + 45)) * math.sqrt(2), cz + r * math.sin(math.radians(a0 + 45)) * math.sqrt(2)))
            continue
        for k in range(n + 1):
            a = math.radians(a0 + 90.0 * k / n)
            pts.append((cx + r * math.cos(a), cz + r * math.sin(a)))
    return pts


def lathe(m, x, y, profile, slot, sides=16):
    """A turned part about a vertical axis at (x, y): profile [(radius, z)] from the bottom up."""
    rings = [[(x + r * math.cos(2 * math.pi * k / sides), y + r * math.sin(2 * math.pi * k / sides), z) for k in range(sides + 1)] for r, z in profile]
    for i in range(len(profile) - 1):
        dr, dz = profile[i + 1][0] - profile[i][0], profile[i + 1][1] - profile[i][1]
        for k in range(sides):
            a = 2 * math.pi * (k + 0.5) / sides
            oface(m, [rings[i][k], rings[i][k + 1], rings[i + 1][k + 1], rings[i + 1][k]], slot, (dz * math.cos(a), dz * math.sin(a), -dr))


def ring(m, c, axis, radius, r, slot, n=12, sides=5):
    """A torus: a ring of radius `radius` about `axis` through c (lashings, eyes, sail ties)."""
    ax = Vector(axis).normalized()
    u = ax.cross(Vector((0, 0, 1)) if abs(ax.z) < 0.9 else Vector((1, 0, 0))).normalized()
    w = ax.cross(u)
    pts = [tuple(Vector(c) + (u * math.cos(2 * math.pi * k / n) + w * math.sin(2 * math.pi * k / n)) * radius) for k in range(n + 1)]
    tube(m, pts, r, slot, sides, cap=False)


def bar(m, path, sections, slot, n=12, cap=True):
    """A rod of rounded-rectangle section along `path` (roughly horizontal): sections [(width, height)] per point."""
    pts = [Vector(p) for p in path]
    rings = []
    for i, p in enumerate(pts):
        t = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        side = t.cross(Vector((0, 0, 1))).normalized()
        up = side.cross(t).normalized()
        w, h = sections[i]
        loop = []
        for k in range(n + 1):
            a = 2 * math.pi * k / n
            c, s = math.cos(a), math.sin(a)
            # a superellipse (exponent 4): flat faces, rounded edges
            loop.append(tuple(p + side * (0.5 * w * math.copysign(abs(c) ** 0.5, c)) + up * (0.5 * h * math.copysign(abs(s) ** 0.5, s))))
        rings.append(loop)
    for i in range(len(rings) - 1):
        c = 0.5 * (pts[i] + pts[i + 1])
        for k in range(n):
            q = [rings[i][k], rings[i][k + 1], rings[i + 1][k + 1], rings[i + 1][k]]
            mid = sum((Vector(p) for p in q), Vector()) / 4
            oface(m, q, slot, tuple(mid - c))
    if cap:
        oface(m, rings[0][:-1], slot, tuple(pts[0] - pts[1]))
        oface(m, rings[-1][:-1], slot, tuple(pts[-1] - pts[-2]))


SOCKETS, OWNER = {}, {}


def socket(name, p, owner="Hull"):
    SOCKETS[name] = [round(p[0] * 100, 2), round(p[1] * 100, 2), round(p[2] * 100, 2)]
    OWNER[name] = f"SM_{TAG}_{owner}"


def stations(x0, x1, n, bias=1.0):
    return [x0 + (x1 - x0) * ((i / n) ** bias) for i in range(n + 1)]


hull = Mesh(f"SM_{TAG}_Hull")


# ---------------------------------------------------------------- shells

def shell(H):
    """One hull's shell from transom to stem, paint lines split exactly (keelboats: antifouling, boot and cove stripes)."""
    stern, bow = H.h["stern_x"], H.h["bow_x"]
    n = 110
    xs = [stern + (bow - stern) * (0.5 - 0.5 * math.cos(math.pi * (i / n) ** 0.85)) for i in range(n + 1)]
    paint = SPEC["paint"]
    af, bt = (0.05, 0.11) if paint else (0.03, 0.03)
    rows = []
    for x in xs:
        s = H.sheer(x)
        d = H.keel_line_depth(x)
        if TAG == "Sunfish" and rows and -d > af:
            # Shape wave 5, bow: forward of where the forefoot rises past the bottom band's top (from x 1.995 on the Sunfish),
            # the bands' rows clamped onto the keel one after another, each station's set different from the last, and
            # the faces between them stepped like a saw under the stem. The rows keep the last unclamped station's
            # places on the section (r), which run on smoothly to the stem.
            rows.append(list(rows[-1]))
            continue
        # A fixed number of rows per station (the grid needs it): uniform in r across the flat of the bottom, uniform
        # in z through the turn of the bilge, then the paint bands and the topsides.
        r_af = H.r_at_z(x, af)
        levels = [r_af * k / 12 for k in range(12)] + [H.r_at_z(x, -d + (af + d) * k / 16) for k in range(1, 16)]
        for z0, z1, cnt in ((af, bt, 2), (bt, s - 0.07, 9), (s - 0.07, s - 0.05, 1), (s - 0.05, s, 2)):
            for k in range(cnt):
                levels.append(H.r_at_z(x, z0 + (z1 - z0) * k / cnt))
        levels.append(1.0)
        rows.append(sorted(levels))
    nr = len(rows[0])
    pts = [[H.section_point(x, r)[0] for r in rs] for x, rs in zip(xs, rows)]
    for i in range(len(pts) - 1):
        for j in range(nr - 1):
            zc = 0.25 * (pts[i][j][2] + pts[i][j + 1][2] + pts[i + 1][j][2] + pts[i + 1][j + 1][2])
            s = H.sheer(0.5 * (xs[i] + xs[i + 1]))
            if paint and zc < af:
                slot = "Antifouling"
            elif paint and zc < bt:
                slot = "Bootstripe"
            elif paint and s - 0.07 < zc < s - 0.05:
                slot = "CoveStripe"
            else:
                slot = "Topsides"
            q = [pts[i][j], pts[i + 1][j], pts[i + 1][j + 1], pts[i][j + 1]]
            for side in (1, -1):
                qq = [(p[0], H.cy + side * (p[1] - H.cy), p[2]) for p in q]
                if side < 0:
                    qq.reverse()
                hull.face(qq, slot)
    tr = pts[0]
    if TAG == "Sunfish":
        # Shape wave 5, seam: the transom's outline skipped the port sheer point and doubled the keel's (tr runs keel to
        # sheer; the mirror must leave out tr[0], not tr[-1]), so its top edge ran from one sheer corner to 25 mm under
        # the other, and it faced forward: from astern a dark wedge under the deck's after edge. (The other fleet boats
        # share the old outline: a later round, with their rebakes.)
        loop = tr + [(p[0], H.cy - (p[1] - H.cy), p[2]) for p in reversed(tr[1:])]
        fan(hull, loop, "Topsides", (-1, 0, 0))
        # Shape wave 5, bow: the shell's last station (the physics hull's end, 34 mm wide and 18 cm deep, all above the
        # water) was left open, a dark slot at the stem with the inside showing as steps under it. The stem's face.
        st = pts[-1]
        fan(hull, st + [(p[0], H.cy - (p[1] - H.cy), p[2]) for p in reversed(st[1:])], "Topsides", (1, 0, 0))
        return xs
    loop = tr + [(p[0], H.cy - (p[1] - H.cy), p[2]) for p in reversed(tr[:-1])]
    hull.face(list(reversed(loop)), "Topsides")
    return xs


def deck(H, cuts=(), slot="NonSkid", smooth_margin=False):
    """The crowned deck over a hull, leaving out the rectangles in `cuts` (x0, x1, y0, y1), with a smooth margin."""
    stern, bow = H.h["stern_x"], H.h["bow_x"] - 0.003
    xs = set(stations(stern, bow, 48))
    mhb = H.h["max_half_beam"]
    ys = set(H.cy + mhb * (-1 + 2 * k / 20) for k in range(21))
    for (x0, x1, y0, y1) in cuts:
        xs.update((x0, x1))
        ys.update((y0, y1))
    xs, ys = sorted(xs), sorted(ys)

    def P(x, y):
        b = H.sharp_half_beam(x)
        yy = min(max(y, H.cy - b), H.cy + b)
        return (x, yy, H.deck_z(x, yy))
    def clip(poly, f):
        out = []
        for a, b in zip(poly, poly[1:] + poly[:1]):
            fa, fb = f(a), f(b)
            if fa >= 0:
                out.append(a)
            if (fa >= 0) != (fb >= 0):
                t = fa / (fa - fb)
                out.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t))
        return out
    for i in range(len(xs) - 1):
        for j in range(len(ys) - 1):
            cx, cyy = 0.5 * (xs[i] + xs[i + 1]), 0.5 * (ys[j] + ys[j + 1])
            if any(x0 < cx < x1 and y0 < cyy < y1 for (x0, x1, y0, y1) in cuts):
                continue
            quad = [P(xs[i], ys[j]), P(xs[i], ys[j + 1]), P(xs[i + 1], ys[j + 1]), P(xs[i + 1], ys[j])]
            if not smooth_margin:
                edge = abs(cyy - H.cy) > H.sharp_half_beam(cx) - 0.08
                hull.face(quad, "Deck" if edge else slot)
                continue
            # pc/sunfish-fidelity: the non-skid's border follows the sheer 8 cm in (cells split along it), where a whole
            # cell had gone to one side or the other and the border stepped like a staircase.
            e0, e1 = H.sharp_half_beam(xs[i]) - 0.08, H.sharp_half_beam(xs[i + 1]) - 0.08
            if min(e0, e1) < 0.01:
                hull.face(quad, "Deck")
                continue
            inset = lambda x: e0 + (e1 - e0) * (x - xs[i]) / (xs[i + 1] - xs[i])
            up = lambda p: inset(p[0]) - (p[1] - H.cy)
            lo = lambda p: inset(p[0]) + (p[1] - H.cy)
            flat = [(p[0], p[1]) for p in quad]
            for part, s in ((clip(clip(flat, up), lo), slot), (clip(flat, lambda p: -up(p)), "Deck"), (clip(flat, lambda p: -lo(p)), "Deck")):
                if len(part) >= 3:
                    hull.face([(x, y, H.deck_z(x, y)) for (x, y) in part], s)
    if "crown_table" in SPEC:
        # Shape wave 5, seam: the deck's crown stands over the transom's top (12 mm at the centreline on the Sunfish), and
        # the transom ended at the sheer, leaving a slot open under the deck's after edge. The deck moulding's flange
        # closes it, flush with the transom.
        b = H.sharp_half_beam(stern)
        cut = set(ys) | ({H.cy - (b - 0.08), H.cy + (b - 0.08)} if smooth_margin else set())  # (the deck's edge vertices)
        cap = [P(stern, y) for y in sorted(y for y in cut if abs(y - H.cy) < b)]
        cap = [P(stern, H.cy - b)] + cap + [P(stern, H.cy + b)]
        cap = [p for k, p in enumerate(cap) if k == 0 or abs(p[1] - cap[k - 1][1]) > 1e-6]
        # (its ends are on the sheer, where the crown runs out: the arc and its chord along the transom's top)
        fan(hull, cap, "Deck", (-1, 0, 0))
    if "crown_table" in SPEC:
        # Shape wave 5, bow: the deck stops 3 mm short of the stem (bow_x - 0.003) and the shell's stem face reaches it;
        # the deck's forward edge closes to the stem's top, where the crown has run out.
        bx, top = H.h["bow_x"], H.section_point(H.h["bow_x"], 1.0)[0]
        front = sorted({P(bow, y) for y in ys}, key=lambda p: p[1])
        fan(hull, front + [(bx, top[1], top[2]), (bx, H.cy - (top[1] - H.cy), top[2])], "Deck", (0, 0, 1))
    if TAG == "Sunfish":
        # Shape wave 5, rubrail: the Sunfish's vinyl rubrail runs right round the hull-deck joint, across the transom and
        # round the stem; it had stopped 2 cm short of the transom and 6 cm short of the stem on each side, its ends capped
        # like knobs. One length now: along each side 6 mm out from the deck's edge, quarter ellipses at the transom's
        # corners, round the stem 6 mm past it, across the transom to either side of the rudder's fittings.
        st, bw, r = H.h["stern_x"], H.h["bow_x"], 0.011
        zf = lambda x: H.sheer(x) - 0.012
        out = lambda x: H.sharp_half_beam(x) + 0.006
        xa, xb = st + 0.03, bw - 0.02
        # (the sides' stations close up toward the stem, where the deck's edge turns fastest)
        side = [(x, out(x)) for x in (xa + (xb - xa) * math.sin(math.pi / 2 * k / 80) for k in range(81))]
        ya, yb = side[0][1], side[-1][1]
        # (round the stem: a Hermite curve from the side's end, along its own direction, to a point 6 mm past the stem
        # heading straight across, so the rail turns without a knuckle)
        (x1, y1), (x0, y0) = side[-1], side[-2]
        n = math.hypot(x1 - x0, y1 - y0)
        L = math.hypot(bw + 0.006 - x1, y1)
        d0, d1 = ((x1 - x0) / n * L, (y1 - y0) / n * L), (0.0, -L)
        herm = lambda t: tuple((2 * t ** 3 - 3 * t ** 2 + 1) * p0 + (t ** 3 - 2 * t ** 2 + t) * m0 + (-2 * t ** 3 + 3 * t ** 2) * p1
                               + (t ** 3 - t ** 2) * m1 for p0, m0, p1, m1 in zip((x1, y1), d0, (bw + 0.006, 0.0), d1))
        tip = [herm(k / 10) for k in range(1, 11)]
        bowarc = tip + [(x, -y) for (x, y) in reversed(tip[:-1])]
        # (the starboard quarter: from the side's end, 3 cm in from the transom, round to the transom's face)
        corner = [(xa - 0.036 * math.sin(math.pi / 2 * k / 8), (ya - 0.03) + 0.03 * math.cos(math.pi / 2 * k / 8)) for k in range(1, 9)]
        # (across the transom from the quarter to 45 mm off the centreline: the rail stops either side of the rudder's
        # gudgeon and head, which sit on the transom's top on the centreline)
        g = 0.045
        across = [(st - 0.006, g)] + [(st - 0.006, g + 0.012 + (ya - 0.03 - g - 0.012) * k / 4) for k in range(4)]
        # from beside the rudder to starboard, up that side, round the stem, down the port side and back beside it
        path = across + corner[::-1] + side + bowarc + [(x, -y) for (x, y) in reversed(side)] \
            + [(x, -y) for (x, y) in corner] + [(x, -y) for (x, y) in reversed(across)]
        # Shape wave 5, rail 2: a vinyl rail's section 22 mm tall (it was a 22 mm round tube standing about 18 mm proud, its
        # centre 6 mm out): a flat, slightly crowned face about 15 mm proud on the sides (11-12 mm at the stem and across
        # the transom) with 4 mm rounded corners, its back leaning in with the topsides' flare and 1-2 mm inside them, its
        # top 1 mm under the deck's edge so the joint shows as a line; the ends beside the rudder's fittings close off over
        # their last 12 mm.
        drail(hull, [(x, H.cy + y, zf(min(max(x, st), bw))) for (x, y) in path], 0.022, -0.008, 0.0045, "Rubrail")
        return
    # Rubrail along the hull-deck joint.
    for side in (1, -1):
        rail = [(x, H.cy + side * (H.sharp_half_beam(x) + 0.006), H.sheer(x) - 0.008) for x in stations(stern + 0.02, bow - 0.06, 40)]
        tube(hull, rail, 0.011 if H.h["sheer_z"] < 0.8 else 0.02, "Rubrail", 8)


SUNFISH_SPAR_R = 0.019  # Sunfish deck gear: the boom's and yard's 1 1/2 in (38 mm) tube
WELL_CORNER = 0.10      # the Sunfish well's moulded corner radius, metres (pc/sunfish-hero-2)


def cockpit(H, spec):
    """A self-draining well: walls down from the deck to the sole, seats along both sides."""
    x0, x1, w, depth = spec
    if TAG in ("Sunfish","ILCA7"):
        R = WELL_CORNER if TAG == "Sunfish" else .076
        sole = lambda x: H.sole_z(x, w, depth)
        path = []
        for (cx, cy, a0) in ((x1 - R, w - R, 0.0), (x0 + R, w - R, 90.0), (x0 + R, -w + R, 180.0), (x1 - R, -w + R, 270.0)):
            for k in range(7):
                a = math.radians(a0 + 90.0 * k / 6)
                path.append((cx + R * math.cos(a), H.cy + cy + R * math.sin(a)))
        # Roll the gelcoat into the sole with concentric offsets of the well outline.
        mid = (0.5 * (x0 + x1), H.cy)
        loops = [[(x,y,H.deck_z(x,y)) for x,y in path]]
        for k in range(7):
            a = math.pi*k/12
            band = []
            for i,(x,y) in enumerate(path):
                t = math.pi/2*(i//7+(i%7)/6)
                offset = .032*(1-math.cos(a))
                band.append((x-offset*math.cos(t), y-offset*math.sin(t), sole(x)+.032*(1-math.sin(a))))
            loops.append(band)
        for top, bottom in zip(loops,loops[1:]):
            for i in range(len(path)):
                x,y,_ = top[i]
                oface(hull,[top[i-1],top[i],bottom[i],bottom[i-1]],"Deck",(mid[0]-x,mid[1]-y,.04))
        for i,p in enumerate(loops[-1]):
            oface(hull, [(*mid,sole(mid[0])),loops[-1][i-1],p], "NonSkid",(0,0,1))
        lip = [(x,y,z+.003) for x,y,z in loops[0]]
        tube(hull, lip+lip[:1], .014, "Deck", 14, cap=False)
        for i, corner in enumerate(((x1, H.cy + w), (x0, H.cy + w), (x0, H.cy - w), (x1, H.cy - w))):
            arc = path[7 * i:7 * i + 7]
            for (xa, ya), (xb, yb) in zip(arc, arc[1:]):
                oface(hull, [(corner[0], corner[1], H.deck_z(*corner)), (xa, ya, H.deck_z(xa, ya)), (xb, yb, H.deck_z(xb, yb))], "Deck", (0, 0, 1))
        return
    xs = stations(x0, x1, 12)
    for side in (1, -1):
        y = H.cy + side * w
        wall = [[(x, y, H.deck_z(x, y)), (x, y, H.deck_z(x, y) - depth)] for x in xs]
        hull.grid(wall, "Deck", flip=side > 0)
    for x, sgn in ((x0, 1), (x1, -1)):
        pts = [(x, H.cy - w, H.deck_z(x, H.cy - w)), (x, H.cy + w, H.deck_z(x, H.cy + w)), (x, H.cy + w, H.deck_z(x, H.cy + w) - depth), (x, H.cy - w, H.deck_z(x, H.cy - w) - depth)]
        hull.face(pts if sgn < 0 else list(reversed(pts)), "Deck")
    sole = lambda x: H.deck_z(x, H.cy + w) - depth
    hull.face([(x0, H.cy + w, sole(x0)), (x1, H.cy + w, sole(x1)), (x1, H.cy - w, sole(x1)), (x0, H.cy - w, sole(x0))], "NonSkid")  # faces up
    if depth > 0.3 and TAG not in ("Catalina30", "Corsair880"):
        for side in (1, -1):
            seat_w = 0.34 * min(1.0, w / 0.6)
            yc = H.cy + side * (w - seat_w / 2)
            zc = sole(0.5 * (x0 + x1)) + 0.5 * (depth - 0.14)
            box(hull, (0.5 * (x0 + x1) - 0.05, yc, zc), (x1 - x0 - 0.3, seat_w, depth - 0.14), "Deck")


def cabin(H, spec):
    """A cabin trunk: sides from the deck up, a crowned top, a raked front, the companionway hatch aft, windows."""
    x0, x1, hw, h = spec
    xs = stations(x0, x1, 16)
    top = lambda x: H.deck_z(x, H.cy) + h * (1.0 - 0.25 * max(0.0, (x - (x0 + 0.7 * (x1 - x0))) / (0.3 * (x1 - x0))))
    half = lambda x: min(hw, H.sharp_half_beam(x) - 0.3)
    for side in (1, -1):
        wall = [[(x, H.cy + side * half(x), H.deck_z(x, H.cy + side * half(x)) - 0.02), (x, H.cy + side * half(x) * 0.93, top(x) - 0.04)] for x in xs]
        hull.grid(wall, "Topsides", flip=side > 0)
        if TAG == "Catalina22":
            # Smoked windows with rounded aluminium frames.
            for fa, fb in ((0.16, 0.44), (0.5, 0.78)):
                wa, wb = x0 + fa * (x1 - x0), x0 + fb * (x1 - x0)
                zc = lambda x: H.deck_z(x, H.cy) + 0.62 * h   # noqa: E731
                r = 0.16 * h
                loop = []
                for (cx, a0) in ((wb - r, -90.0), (wa + r, 90.0)):
                    for k in range(9):
                        a = math.radians(a0 + 180.0 * k / 8)
                        x = cx + r * math.cos(a)
                        loop.append((x, H.cy + side * (half(x) * 0.968 + 0.006), zc(x) + r * math.sin(a)))
                hull.face(loop if side < 0 else list(reversed(loop)), "CabinWindow")
                tube(hull, loop + loop[:1], 0.008, "Aluminium", 5, cap=False)
            continue
        # Ports: a long dark window band in the trunk side.
        wx0, wx1 = x0 + 0.2 * (x1 - x0), x0 + 0.78 * (x1 - x0)
        for k in range(10):
            xa, xb = wx0 + (wx1 - wx0) * k / 10, wx0 + (wx1 - wx0) * (k + 1) / 10
            za, zb = H.deck_z(xa, H.cy) + 0.45 * h, H.deck_z(xa, H.cy) + 0.8 * h
            ya, yb = H.cy + side * (half(xa) * 0.965 + 0.004), H.cy + side * (half(xb) * 0.965 + 0.004)
            q = [(xa, ya, za), (xb, yb, za), (xb, yb, zb), (xa, ya, zb)]
            hull.face(q if side < 0 else list(reversed(q)), "CabinWindow")
    rows = []
    for x in xs:
        hb = half(x) * 0.93
        rows.append([(x, H.cy + hb * v, top(x) - 0.04 + 0.035 * (1 - v * v)) for v in [-1 + 2 * k / 10 for k in range(11)]])
    hull.grid(rows, "NonSkid", flip=True)
    for x, rev in ((x0, False), (x1, True)):
        hb = half(x)
        pts = [(x, H.cy - hb, H.deck_z(x, H.cy - hb) - 0.02)] + [(x, H.cy + hb * 0.93 * v, top(x) - 0.04 + 0.035 * (1 - v * v)) for v in [-1 + 2 * k / 10 for k in range(11)]] + [(x, H.cy + hb, H.deck_z(x, H.cy + hb) - 0.02)]
        hull.face(list(reversed(pts)) if rev else pts, "Topsides")
    # Companionway hatch and washboard; forward hatch.
    if TAG == "Catalina22":
        # Fleet hero: teak drop boards in the companionway (three, their edges proud), and a teak eyebrow along both
        # edges of the trunk top.
        for k in range(3):
            zk = H.deck_z(x0, H.cy) + 0.1 * h + k * 0.27 * h
            box(hull, (x0 + 0.012, H.cy, zk + 0.13 * h), (0.025, 0.48 - 0.03 * k, 0.24 * h), "Wood")
            box(hull, (x0 + 0.03, H.cy, zk + 0.255 * h), (0.012, 0.47 - 0.03 * k, 0.012), "Wood")
        for side in (1, -1):
            tube(hull, [(x, H.cy + side * half(x) * 0.935, top(x) - 0.035) for x in stations(x0 + 0.02, x1 - 0.02, 14)], 0.01, "Wood", 5, cap=False)
    else:
        box(hull, (x0 + 0.01, H.cy, H.deck_z(x0, H.cy) + 0.5 * h), (0.03, 0.5, h * 0.8), "BlackPlastic")
    box(hull, (x0 + 0.45, H.cy, top(x0 + 0.45) + 0.01), (0.8, 0.62, 0.04), "Deck")
    if TAG in ("Catalina22", "Corsair880"):
        # pc/c22-fidelity (and pc/corsair-fidelity): the kit's low acrylic hatch on the foredeck, and teak handrails with their loops along the cabin
        # top, where they had been a box and two round sticks (class photos: one rail a side, four hand holes).
        kit_part("HatchFwd", x1 + 0.45, H.cy, H.deck_z(x1 + 0.45, H.cy))
        for side in (1, -1):
            pa = (x0 + 0.3, H.cy + side * half(x0) * 0.75)
            pb = (x1 - 0.4, H.cy + side * half(x1) * 0.6)
            mx, my = 0.5 * (pa[0] + pb[0]), 0.5 * (pa[1] + pb[1])
            kit_part("HandrailTeak", mx, my, top(mx) - 0.004, math.atan2(pb[1] - pa[1], pb[0] - pa[0]),
                     length=math.hypot(pb[0] - pa[0], pb[1] - pa[1]),
                     loops=4)
    else:
        box(hull, (x1 + 0.45, H.cy, H.deck_z(x1 + 0.45, H.cy) + 0.04), (0.5, 0.5, 0.06), "CabinWindow")
        # Grab rails on the top.
        for side in (1, -1):
            tube(hull, [(x0 + 0.3, H.cy + side * half(x0) * 0.75, top(x0 + 0.3)), (x1 - 0.4, H.cy + side * half(x1) * 0.6, top(x1 - 0.4))], 0.015, "Wood", 6)
    return top, half


def lifelines(H, x_from, x_to):
    """Stanchions every 0.9 m with two lifelines, a bow pulpit and a stern pushpit."""
    hgt = 0.6 if H.h["sheer_z"] < 0.9 else 0.68
    xs = stations(x_from, x_to, max(2, int((x_to - x_from) / 0.9)))
    for side in (1, -1):
        posts = [(x, H.cy + side * (H.sharp_half_beam(x) - 0.05), H.deck_z(x, H.cy + side * (H.sharp_half_beam(x) - 0.05))) for x in xs]
        for (x, y, z) in posts:
            kit_part("Stanchion", x, y, z, height=hgt)        # the kit's: base plate, socket, tube, mid ring, cap
        for f in (0.52, 1.0 - 0.008 / hgt):                   # through its mid ring and its cap
            tube(hull, [(x, y, z + hgt * f) for (x, y, z) in posts], 0.0035, "Stainless", 4)
    bow = H.h["bow_x"]
    ring = [(x_to + (bow - 0.1 - x_to) * math.sin(math.pi / 2 * k / 8), H.cy + (H.sharp_half_beam(x_to) - 0.05) * math.cos(math.pi / 2 * k / 8), H.deck_z(x_to, H.cy) + hgt) for k in range(9)]
    tube(hull, ring + [(p[0], H.cy - (p[1] - H.cy), p[2]) for p in reversed(ring[:-1])], 0.014, "Stainless", 8)
    st = H.h["stern_x"]
    hb = H.sharp_half_beam(st) - 0.06
    tube(hull, [(x_from, H.cy + hb, H.deck_z(x_from, H.cy) + hgt), (st + 0.05, H.cy + hb, H.deck_z(st, H.cy) + hgt), (st + 0.05, H.cy - hb, H.deck_z(st, H.cy) + hgt),
                (x_from, H.cy - hb, H.deck_z(x_from, H.cy) + hgt)], 0.014, "Stainless", 8)
    for y in (hb, -hb):
        tube(hull, [(st + 0.05, H.cy + y, H.deck_z(st, H.cy)), (st + 0.05, H.cy + y, H.deck_z(st, H.cy) + hgt)], 0.014, "Stainless", 6)


KIT_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "boatkit")
KIT_LAYOUT = os.path.join(KIT_DIR, "layouts", f"{TAG.lower()}.json")


def kit_part(name, x, y, z, yaw=0.0, flip=False, size=None, m=None, xf=None, mount_axis=None, mount_scale=1.0, **kw):
    """One shared-kit fitting (Tools/boatkit/bk_parts.py, the hero quality the J/22 carries) merged into the mesh `m` (the
    hull) before it is finished, so it shares the box UVs, smoothing and packs. Body frame metres, yaw radians about Z;
    flip turns it over (the kit's blocks are built hanging from their head: one standing on deck is flipped). `xf`, a
    Blender-frame matrix, places it instead (a fitting on a sloping spar). Returns the part's sockets, body frame metres."""
    m = m or hull
    sys.path.insert(0, KIT_DIR)
    import bk_parts as KP   # noqa: E402 (needs bpy)
    ob = KP.build(name, size=size, **kw)
    if xf is None:
        xf = Matrix.Translation((x, -y, z)) @ Matrix.Rotation(-yaw, 4, "Z")
        if mount_axis is not None:
            # Tilt the fitting around its base, retaining its yaw about the new axis.
            ax, ay, az = mount_axis
            tilt = Vector((0,0,1)).rotation_difference(Vector((ax,-ay,az)).normalized())
            xf = Matrix.Translation((x, -y, z)) @ tilt.to_matrix().to_4x4() @ Matrix.Rotation(-yaw, 4, "Z")
        if mount_scale != 1.0:
            xf = xf @ Matrix.Scale(mount_scale, 4)
        if flip:
            xf = xf @ Matrix.Rotation(math.pi, 4, "X")
    socks = {}
    for c in list(ob.children):
        if c.name.startswith("SOCKET_"):
            p = xf @ (ob.matrix_world @ c.location)
            socks[c.name[7:].split(".")[0]] = (p.x, -p.y, p.z)
        bpy.data.objects.remove(c)
    me = ob.data
    me.transform(ob.matrix_world)
    me.transform(xf)
    while me.uv_layers:              # (finish() writes the box UVs: a part's own set would come first)
        me.uv_layers.remove(me.uv_layers[0])
    first = len(m.bm.faces)
    m.bm.from_mesh(me)
    m.bm.faces.ensure_lookup_table()
    names = [mt.name.split(".")[0] for mt in me.materials]
    for f in m.bm.faces[first:]:
        f.material_index = SLOTS.index(names[f.material_index])
        f.smooth = True
    bpy.data.objects.remove(ob)
    return socks


def cleat(x, y, z, yaw=0.0, length=0.2):
    """A horn cleat: the kit's cast aluminium one at the nearest catalogue length (it had been two boxes)."""
    kit_part("HornCleat", x, y, z, yaw, size=min(("100", "150", "200", "250"), key=lambda s: abs(int(s) / 1000 - length)))


def place_kit(m):
    """The kit fittings Tools/boatkit/layouts/<tag>.json places (the boats whose fittings aren't placed in code here).
    Body frame metres; on: deck (the deck surface of the nearest hull), sole (the cockpit sole: deck less SPEC cockpit
    depth), z (the entry's own z); dz: raised; mirror: also at -y; yaw degrees about Z; flip (kit_part's); size and kw:
    bk_parts.build's. Returns how many parts were placed."""
    if not os.path.exists(KIT_LAYOUT):
        return 0
    n = 0
    for e in json.load(open(KIT_LAYOUT))["parts"]:
        for s in ((1, -1) if e.get("mirror") else (1,)):
            x, y = e["x"], e["y"] * s
            Hh = min(HS, key=lambda h: abs(h.cy - y))
            if e.get("on") == "z":
                z = e["z"]
            elif e.get("on") == "sole":      # (the well's sole: the old 35 mm crown under a crown_table, Hull.sole_z)
                z = Hh.sole_z(x, y - Hh.cy, SPEC["cockpit"][3])
            else:
                z = Hh.deck_z(x, y)
            yaw = math.radians(e.get("yaw", 0.0)) * (s if e.get("mirror") else 1)
            socks = kit_part(e["part"], x, y, z + e.get("dz", 0.0), yaw, e.get("flip", False), e.get("size"), m, **e.get("kw", {}))
            if "socket" in e:      # ["<the model's socket>", "<the part's socket it sits at>"]
                socket(e["socket"][0], socks[e["socket"][1]])
            n += 1
    return n


def keelboat_deck_detail(H, top, half, cb, mast_x, st, bw):
    """Boats & models 9 (the boats "read flat"): what a keelboat's deck carries that the clean model didn't. An aluminium
    toe rail along the sheer, mooring cleats on the foredeck and both quarters with fairleads at the bow, the halyards
    led from the mast step aft along the cabin top to clutches beside the companionway, and their coiled tails."""
    xs = stations(st + 0.12, bw - 0.3, 48)
    for side in (1, -1):
        rail = []
        for x in xs:
            y = H.cy + side * (H.sharp_half_beam(x) - 0.025)
            rail.append((x, y, H.deck_z(x, y) + 0.018))
        tube(hull, rail, 0.014, "Aluminium", 6)
    for (cx, side) in ((bw - 0.55, 1), (bw - 0.55, -1), (st + 0.35, 1), (st + 0.35, -1)):
        y = H.cy + side * (H.sharp_half_beam(cx) - 0.18)
        cleat(cx, y, H.deck_z(cx, y), 0.0)
    for side in (1, -1):                       # bow fairleads (chocks) on the toe rail
        x = bw - 0.42
        y = H.cy + side * (H.sharp_half_beam(x) - 0.03)
        box(hull, (x, y, H.deck_z(x, y) + 0.035), (0.12, 0.04, 0.035), "Aluminium")
    # Halyards and control lines: three a side, from turning blocks at the mast step aft to clutches by the hatch.
    x0 = cb[0]
    for side in (1, -1):
        for k in range(3):
            dy = side * (0.07 + 0.055 * k)          # (5.5 cm apart: the kit's 29 mm blocks are 54 mm across)
            yc = H.cy + side * ((0.445 if TAG == "Catalina30" else 0.24) + 0.055 * k) * min(1.0, half(x0 + 0.35) / 0.55)
            xm = mast_x - 0.12
            kit_part("Block29", xm, H.cy + dy, top(xm), flip=True)                                  # turning block (the kit's, stood up)
            xs_l = stations(xm - 0.04, x0 + 0.38, 10)
            line = [(x, H.cy + dy + (yc - H.cy - dy) * ((x - xm) / (x0 + 0.38 - xm)) ** 1.5, top(x) + 0.012) for x in xs_l]
            tube(hull, line, 0.005, "Rope", 4)
            kit_part("Clutch", x0 + 0.3, yc, top(x0 + 0.3), math.pi)                                # clutch (the kit's; the line comes from forward)
        # The tails, flaked in a heap on the cabin top beside the hatch.
        for k in range(3):
            c = (x0 + 0.12 - 0.04 * k, H.cy + side * ((0.49 if TAG == "Catalina30" else 0.3) + 0.02 * k), top(x0 + 0.12) + 0.008 + 0.009 * k)
            ring = [(c[0] + 0.09 * math.cos(2 * math.pi * j / 14), c[1] + 0.07 * math.sin(2 * math.pi * j / 14), c[2]) for j in range(15)]
            tube(hull, ring, 0.005, "Rope", 4, cap=False)


def keelboat_cockpit_detail(H, ck, cb, top, half, st, bw):
    """Boats 11: the cockpit, foredeck and stern fittings of a cruising keelboat, from Catalina 22 and 30 photos: seat
    locker lids with hasps, cockpit drains, jib-sheet horn cleats behind the winches, an anchor
    locker hatch and a bow roller, running lights on the pulpit and pushpit, and slide rails where the cabin builder
    does not supply them."""
    x0, x1, w, depth = ck
    sole_z = lambda x: H.deck_z(x, H.cy + w) - depth
    seat_w = 0.34 * min(1.0, w / 0.6)
    seat_top = lambda x: sole_z(x) + depth - 0.14
    if TAG not in ("Catalina30", "Corsair880"):
        side = -1
        lx0, lx1 = x0 + 0.35, x0 + 0.35 + min(0.9, (x1 - x0) * 0.4)
        yc = H.cy + side * (w - seat_w / 2)
        zc = seat_top(0.5 * (lx0 + lx1)) + 0.003
        box(hull, (0.5 * (lx0 + lx1), yc, zc), (lx1 - lx0, seat_w - 0.06, 0.008), "Deck")              # lid
        box(hull, (lx0 + 0.02, yc, zc + 0.008), (0.03, seat_w - 0.1, 0.012), "Stainless")              # hinge line
        box(hull, (lx1 - 0.03, H.cy + side * (w - seat_w + 0.04), zc + 0.01), (0.05, 0.03, 0.015), "BlackPlastic")  # hasp
    drain_y = 0.34 if TAG == "Catalina30" else w - 0.08
    for side in (1, -1):
        tube(hull, [(x0 + 0.08, side * drain_y, sole_z(x0) + 0.001), (x0 + 0.08, side * drain_y, sole_z(x0) + 0.006)], 0.03, "BlackPlastic", 10)
        wx = SPEC["winch_x"]
        y = side * (w + 0.13)
        cleat(wx - 0.28, y, H.deck_z(wx - 0.28, y), 0.0, 0.15)
    # slide-hatch rails either side of the companionway hatch
    if TAG != "Catalina30":
        for side in (1, -1):
            tube(hull, [(cb[0] + 0.02, side * 0.34, top(cb[0] + 0.05) + 0.012), (cb[0] + 0.9, side * 0.34, top(cb[0] + 0.9) + 0.012)], 0.012, "Wood", 6)
    # foredeck: anchor locker lid and a bow roller at the stem
    ax = bw - 0.75
    box(hull, (ax, 0, H.deck_z(ax, 0) + 0.006), (0.42, 0.5, 0.014), "Deck")
    box(hull, (ax - 0.2, 0, H.deck_z(ax - 0.2, 0) + 0.016), (0.03, 0.4, 0.015), "Stainless")
    if TAG not in ("Corsair880", "Catalina22"):   # the Corsair's bowsprit takes the stem; the 22 has the kit's stemhead (c22_hardware)
        box(hull, (bw - 0.22, 0, H.deck_z(bw - 0.22, 0) + 0.03), (0.3, 0.07, 0.05), "Stainless")
    if TAG not in ("Corsair880", "Catalina22"):
        tube(hull, [(bw - 0.12, -0.03, H.deck_z(bw - 0.12, 0) + 0.05), (bw - 0.12, 0.03, H.deck_z(bw - 0.12, 0) + 0.05)], 0.025, "BlackPlastic", 10)
    # running lights: a bicolour on the pulpit, a white stern light on the pushpit
    hgt = 0.6 if H.h["sheer_z"] < 0.9 else 0.68
    box(hull, (bw - 0.35, 0, H.deck_z(bw - 0.35, 0) + hgt + 0.03), (0.07, 0.09, 0.05), "BlackPlastic")
    box(hull, (st + 0.06, 0, H.deck_z(st, 0) + hgt + 0.03), (0.05, 0.06, 0.05), "BlackPlastic")


C22_TURNBUCKLE_TOP = 0.035 + 0.216      # the wire's eye on a turnbuckle stood on a chainplate's pin (bk_parts: Pin, Wire)


def c22_traveller_and_ladder(H, ck, traveler, st):
    """pc/boats-c22-2: the Catalina 22's mainsheet traveller as the boat has it, the kit's track and car on a moulded
    bridge across the cockpit's aft end (it had been a bare bar in the air), and the folding stern boarding ladder on the
    transom's port side, clear of the outboard on the starboard quarter: two stainless rails from the transom top down to
    the water, three treads, and the hinge brackets at the top."""
    x, z, half = traveler
    w = ck[2]
    # the bridge: a moulded beam from coaming to coaming, its top 3 cm under the car's socket (the kit's track and car)
    box(hull, (x, 0.0, z - 0.06), (0.16, 2 * w, 0.06), "Deck")
    kit_part("Traveler", x, 0.0, z - 0.03, math.pi / 2, length=2 * half + 0.06)
    # the ladder, 0.32 m wide, hung 4 cm off the transom from hinges at the sheer, its foot 0.35 m under the water
    y0, lx = -0.36, st - 0.04
    top_z, foot_z = H.sheer(st) - 0.02, -0.35
    for dy in (-0.16, 0.16):
        tube(hull, [(lx, y0 + dy, top_z), (lx - 0.02, y0 + dy, foot_z)], 0.011, "Stainless", 8)
        box(hull, (st + 0.01, y0 + dy, top_z + 0.01), (0.07, 0.03, 0.04), "Stainless")      # hinge bracket on the transom
    for k in range(3):
        zz = top_z - 0.28 - 0.26 * k
        xx = lx - 0.02 * (top_z - zz) / (top_z - foot_z)
        box(hull, (xx - 0.02, y0, zz), (0.09, 0.34, 0.022), "BlackPlastic")                 # tread (moulded, non-slip)


def c22_hardware(H, top, mast_x, st, bw):
    """pc/boats-c22-ilca: the Catalina 22's standing-rigging and deck hardware a tester sees from the helm and the side
    deck, from the shared kit: a stainless chainplate and turnbuckle under each shroud (the wires now end on the
    turnbuckles' eyes: the chainplate sockets below), the cast mast step with its hinge pin on the cabin top, the stemhead
    fitting with its forestay tang at the bow (for the box and roller it had), two mushroom vents on the cabin top
    forward of the hatch and a scupper either side of the cockpit's aft end."""
    for side in (1, -1):
        for (dx, k) in ((-0.05, 1.0), (-0.35, 0.96)):
            x = mast_x + dx
            y = side * (H.sharp_half_beam(mast_x) - 0.08) * k
            z = H.deck_z(x, y)
            kit_part("Chainplate", x, y, z, math.pi / 2)
            kit_part("Turnbuckle", x, y, z + 0.035, math.pi / 2)
    kit_part("MastStep", mast_x, 0.0, top(mast_x))
    # (bow fittings pass, Nov 2026: the kit's Stemhead is now a forestay chainplate down the stem, set at the stem's top)
    sk = kit_part("Stemhead", bw - 0.003, 0.0, H.deck_z(bw - 0.003, 0.0))
    socket("ForestayTack", sk["Forestay"])    # the forestay pins through the tang's hole (the hull-wide default is the old stem)
    for y in (-0.16, 0.16):
        kit_part("VentMushroom", mast_x + 0.45, y, top(mast_x + 0.45))
    for side in (1, -1):
        kit_part("Scupper", st + 0.02, side * 0.25, H.sheer(st) - 0.3, -math.pi / 2)


def winch(x, y, z, r=0.055, plain=False):
    """A sheet winch: the kit's at the catalogue size whose base is nearest 2r (it had been two stainless cylinders).
    plain: a plain-top (WinchPlain) instead of a self-tailer (Winch16), as on boats that came with standard winches."""
    if plain:
        bases = {"6": 0.090, "8": 0.102, "16": 0.120}
        kit_part("WinchPlain", x, y, z, size=min(bases, key=lambda s: abs(bases[s] - 2 * r)))
        return
    bases = {"8": 0.102, "16": 0.121, "20": 0.130, "30": 0.152, "40": 0.175}
    kit_part("Winch16", x, y, z, size=min(bases, key=lambda s: abs(bases[s] - 2 * r)))


# Shape wave 5, board: the Sunfish's daggerboard tip radii (leading, trailing edge), metres.
SUNFISH_BOARD_TIP = (0.08, 0.025)
# Shape wave 5, rudder: the Sunfish's rudder blade's foot radii (leading, trailing edge) and its top aft corner's, metres.
SUNFISH_RUDDER_ROUND = (0.06, 0.02, 0.07)


def board_mid_x(f):
    """Where the board's chord is centred along the boat. board() puts the leading edge a quarter chord ahead of the
    physics' centre; the Sunfish's parts above the deck (board, gasket, splash guard) follow it, so the board is one
    piece through the deck (they had been centred on the physics' centre, 6 cm forward of the board below)."""
    return f["center"][0] - (0.25 * f["chord"] if TAG == "Sunfish" else 0.0)


def board(Hh, f, deepest):
    """A keel or daggerboard: NACA section from inside the hull down to the deepest point."""
    cx, cy, cz = f["center"]
    chord = f["chord"]
    le = cx + 0.25 * chord
    z_top = Hh.bottom_z(cx, cy) + 0.05
    secs = []
    if TAG == "Sunfish" and f["role"] == "board":
        # Shape wave 5, board: the Sunfish's daggerboard tip is rounded, a big radius at the leading edge and a small one
        # at the trailing edge (class photos); it had been cut square. The flat between them stays at the physics' draft.
        rl, rt = SUNFISH_BOARD_TIP
        zc = deepest + rl
        for k in range(7):
            secs.append((z_top + (zc - z_top) * k / 6, le, chord))
        for k in range(1, 17):
            h = rl * (1.0 - math.sin(math.pi / 2 * k / 16))            # height above the tip, clustered toward it
            il = rl - math.sqrt(max(rl * rl - (rl - h) ** 2, 0.0))
            it = rt - math.sqrt(max(rt * rt - (rt - h) ** 2, 0.0)) if h < rt else 0.0
            c = chord - il - it
            secs.append((deepest + h, le - il, c, 0.08 * chord / c))  # (the full 19 mm right to the tip)
        foil(hull, secs, "Keel", 0.08, cy, outward=True)
        return
    else:
        for k in range(9):
            t = k / 8
            z = z_top + (deepest - z_top) * t
            c = chord * (1.0 - 0.25 * t if f["role"] == "keel" else 1.0)
            secs.append((z, le - 0.1 * t * chord if f["role"] == "keel" else le, c))
    foil(hull, secs, "Keel", 0.12 if f["role"] == "keel" else 0.08, cy)
    if f["role"] == "keel" and SPEC["paint"] and deepest < -1.2:
        # A bulb on the deeper fins (the Catalina 30's lead), faired into the tip.
        tube(hull, [(le - 0.05, cy, deepest + 0.08), (le - chord * 1.05, cy, deepest + 0.1)], 0.09, "Keel", 12)


def sunfish_splash_guard(H, trunk_fwd, mast_x):
    """pc/sunfish-fidelity: the Sunfish's V splash guard stands between the daggerboard trunk and the mast, its point
    forward (class photos; it had been behind the trunk, at the well). A white moulded wall 6 mm thick, 7 cm tall at the
    point and 4.5 cm at the arms' ends, a rolled top edge. Returns where a deck line from (x0, y0) to (x1, y1) crosses its
    port arm: (x, y, top z) or None.
    pc/sunfish-hero: the arms reach 0.48 m out (they had stopped at 0.36, a narrow wedge) and bow forward as they go, the
    moulded guard's sweep on the TurboSquid 1460907 reference (1.1 m across); 8 cm tall at the point."""
    apex = (mast_x - 0.2, 0.0)
    ends = {s: (trunk_fwd + 0.08, s * 0.48) for s in (1, -1)}
    height = lambda t: 0.08 - 0.03 * t
    n = 14
    arms = {}
    for s in (1, -1):
        ex, ey = ends[s]
        # a quadratic arc from the point to the arm's end, its control point pushed forward of the straight line
        cx, cy = 0.5 * (apex[0] + ex) + 0.07, 0.5 * (apex[1] + ey)
        pts = []
        for k in range(n + 1):
            t = k / n
            x = (1 - t) ** 2 * apex[0] + 2 * (1 - t) * t * cx + t * t * ex
            y = (1 - t) ** 2 * apex[1] + 2 * (1 - t) * t * cy + t * t * ey
            pts.append((x, y, H.deck_z(x, y) - 0.004, H.deck_z(x, y) + height(t)))
        arms[s] = pts
        for k in range(n):
            (xa, ya, za0, za1), (xb, yb, zb0, zb1) = pts[k], pts[k + 1]
            d = Vector((xb - xa, yb - ya, 0)).normalized()
            nrm = Vector((-d.y, d.x, 0))
            if nrm.x < 0:                                              # out of the V: forward and outboard
                nrm = -nrm
            for sg in (1, -1):
                o = nrm * 0.003 * sg
                oface(hull, [(xa + o.x, ya + o.y, za0), (xb + o.x, yb + o.y, zb0), (xb + o.x, yb + o.y, zb1), (xa + o.x, ya + o.y, za1)], "Deck", tuple(nrm * sg))
        tube(hull, [(x, y, z1) for (x, y, _, z1) in pts], 0.0042, "Deck", 6)
    def hit(x0, y0, x1, y1):
        pts = arms[-1]
        for k in range(n):
            (ax, ay, _, _), (bx, by, _, _) = pts[k], pts[k + 1]
            den = (x1 - x0) * (by - ay) - (y1 - y0) * (bx - ax)
            if abs(den) < 1e-9:
                continue
            t = ((ax - x0) * (by - ay) - (ay - y0) * (bx - ax)) / den
            u = ((ax - x0) * (y1 - y0) - (ay - y0) * (x1 - x0)) / den
            if 0 <= t <= 1 and 0 <= u <= 1:
                x, y = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t
                return (x, y, H.deck_z(x, y) + height((k + u) / n) + 0.004)
        return None
    return hit


STRAP_TOP_ABOVE_SOLE = (0.12, 0.10)      # (at the end walls, at the middle), metres: the crew lane puts the feet under it


def dinghy_hiking_strap(H, ck):
    """pc/sunfish-strap (and pc/ilca-fidelity, the same on the ILCA): the dinghy's hiking strap, flat black webbing 50 mm wide down the well's middle, taut between
    its end walls 12 cm over the sole with 2 cm of sag, so the sailor's feet tuck under it; each end under a screwed
    stainless retainer plate on the wall. (It had been a red tube 36 mm round, 6 cm off the sole, and two red pads.)"""
    x0, x1, w, depth = ck
    sole = lambda x: H.sole_z(x, w, depth)
    end_h, mid_h = STRAP_TOP_ABOVE_SOLE
    xa, xb = x0 + 0.004, x1 - 0.004
    path, secs = [], []
    for k in range(13):
        t = k / 12
        x = xa + (xb - xa) * t
        path.append((x, 0.0, sole(x) + end_h - (end_h - mid_h) * 4.0 * t * (1.0 - t) - 0.0015))
        secs.append((0.05, 0.003))
    bar(hull, path, secs, "Webbing")   # texture loop (docs/texloop-rubber): woven webbing, not the rubber slot it had been
    # Padded sleeve and two stitched borders stop short of the webbing folds. The sleeve is the strap's own black webbing:
    # in SailCover it brought the canvas pack onto the dinghy hulls, a fifth slot (SailingSim.Visual.BoatBudget holds 4).
    for a,b in ((.105,.448),(.552,.895)) if TAG == "ILCA7" else ((.135,.865),):
        sleeve, widths = [], []
        for i in range(25):
            t = a+(b-a)*i/24
            x = xa+(xb-xa)*t
            h = sole(x)+end_h-(end_h-mid_h)*4*t*(1-t)
            sleeve.append((x,0,h+.002))
            f = min(1,i/2,(24-i)/2)
            widths.append((.052+.025*f,.007+.011*f))
        bar(hull,sleeve,widths,"Webbing",n=16)
        for side in (-1,1):
            tube(hull,[(x,side*.031,z+.0075) for x,y,z in sleeve[2:-2]],.0016,"Rope",6)
        for k in (2,-3):
            x,_,z = sleeve[k]
            tube(hull,[(x,-.034,z+.009),(x,.034,z+.009)],.002,"Rubber",8)
    for x, s in ((x0, 1), (x1, -1)):
        z = sole(x) + end_h
        box(hull, (x + s * 0.003, 0.0, z - 0.004), (0.004, 0.066, 0.03), "Stainless")
        for y in (-0.024, 0.024):
            tube(hull, [(x + s * 0.005, y, z - 0.004), (x + s * 0.0065, y, z - 0.004)], 0.004, "Stainless", 8)


def sunfish_board(H, f, mast_x, mast_step_z, plastic=False):
    """pc/sunfish-fidelity: the Sunfish's daggerboard above the deck: varnished wood 19 mm thick, standing 12 cm proud,
    its top corners rounded and its edges eased; the black rubber gasket round the trunk's slot; the shock cord from an eye
    at the board's forward top corner to the mast, which keeps it aboard in a capsize (class photos). pc/ilca-fidelity:
    plastic, the ILCA's: white moulded, 22 mm, a black handle moulding along its top edge."""
    bx, chord = board_mid_x(f), f["chord"]
    dz = H.deck_z(bx, 0)
    hc = 0.5 if TAG == "Sunfish" else 0.46                             # (shape wave 5: the Sunfish's above-deck part is the board's full chord)
    x0, x1 = bx - hc * chord, bx + hc * chord
    th = 0.022 if plastic else 0.019
    slab(hull, rounded(x0, dz - 0.02, x1, dz + 0.12, 0.05, 6, corners=(0, 0, 1, 1)), 0.0, th, "Deck" if plastic else "Wood")
    # (the eased edge: a half-round along the top, a shade wider than the board; the ILCA's black handle moulding)
    if TAG == "Sunfish":
        # (shape wave 5: the eased edge's centreline inset by its radius, so it is the board's own edge and ends inside
        # the wood; it had stood 10 mm proud of both edges with open ends)
        t = 0.0098
        top = [(x, 0.0, z) for (x, z) in rounded(x0 + t, dz - 0.02, x1 - t, dz + 0.12 - t, 0.05 - t, 6, corners=(0, 0, 1, 1))[2:]]
        tube(hull, top, t, "Wood", 8, cap=True)
    else:
        top = [(x, 0.0, z) for (x, z) in rounded(x0, dz - 0.02, x1, dz + 0.12, 0.05, 6, corners=(0, 0, 1, 1))[2:]]
        tube(hull, top, 0.5 * th + 0.004 if plastic else 0.0098, "BlackPlastic" if plastic else "Wood", 8, cap=False)
    # Opposed finger rails with through fasteners on the board head.
    for side in (-1,1):
        yy = side*(th/2+.005)
        bar(hull,[(x0+.035,yy,dz+.077),(x0+.052,yy,dz+.08),(x1-.058,yy,dz+.08),(x1-.039,yy,dz+.077)],
            [(.01,.014),(.022,.026),(.022,.026),(.01,.014)],"BlackPlastic" if plastic else "Wood", n=16)
        for xx in (x0+.056,x1-.06):
            tube(hull,[(xx,yy,dz+.08),(xx,yy+side*.014,dz+.08)],.005,"Stainless",16)
        tube(hull,[(xx,side*.034,H.deck_z(xx,side*.034)+.004) for xx in stations(x0,x1,12)],.004,"Aluminium",10)
    # the slot's gasket
    gl, gw = chord + 0.02, 0.022
    loop = []
    for (cx, a0) in ((bx + 0.5 * gl - gw, -90.0), (bx - 0.5 * gl + gw, 90.0)):
        for k in range(7):
            a = math.radians(a0 + 180.0 * k / 6)
            x = cx + gw * math.cos(a)
            loop.append((x, gw * math.sin(a), H.deck_z(x, 0) + 0.003))
    tube(hull, loop + loop[:1], 0.006, "Rubber", 6, cap=False)
    # the eye and the shock cord to the mast (tied round it above the step collar)
    ex, ez = x1 - 0.02, dz + 0.105
    ring(hull, (ex, 0.0, ez), (0, 1, 0), 0.008, 0.0018, "Stainless", 10, 4)
    mr = 0.5 * RIG["mast_diameter"]
    mz = mast_step_z + 0.1
    cord = [(ex + 0.006, 0.0, ez + 0.002)]
    for k in range(1, 6):
        t = k / 6
        x = ex + (mast_x - mr - 0.004 - ex) * t
        cord.append((x, 0.0, ez + (mz - ez) * t + 0.035 * math.sin(math.pi * t) * 0.3))
    cord.append((mast_x - mr - 0.004, 0.0, mz))
    tube(hull, cord, 0.0028, "BlackPlastic", 5, cap=False)
    ring(hull, (mast_x, 0.0, mz), (0, 0, 1), mr + 0.004, 0.003, "BlackPlastic", 16, 5)


def sunfish_bailer(x, z):
    """pc/sunfish-fidelity: the Sunfish's self-bailer at the aft end of the well: a cast oval rim screwed to the sole and
    the hinged flap closing its scoop (it had been a black box)."""
    a, b = 0.065, 0.032
    rim = [(x + a * math.cos(2 * math.pi * k / 20), b * math.sin(2 * math.pi * k / 20), z + 0.004) for k in range(21)]
    tube(hull, rim, 0.005, "Aluminium", 6, cap=False)
    oface(hull, [(x + 0.9 * a * math.cos(2 * math.pi * k / 20), 0.9 * b * math.sin(2 * math.pi * k / 20), z + 0.002) for k in range(20)], "BlackPlastic", (0, 0, 1))
    slab(hull, [(x - 0.045, z + 0.003), (x + 0.04, z + 0.003), (x + 0.04, z + 0.008), (x - 0.045, z + 0.006)], 0.0, 0.04, "Aluminium")
    for k in (-1, 1):
        lathe(hull, x + k * 0.075, 0.0, [(0.0, z + 0.001), (0.004, z + 0.001), (0.004, z + 0.004), (0.0, z + 0.0055)], "Stainless", 8)


def sunfish_bridle(H, traveler):
    """pc/sunfish-fidelity: the Sunfish's bridle: a stainless wire across the after deck between two padeyes, the
    mainsheet's lower block riding on it (it had been a black rope and two boxes). The traveler sockets are unchanged."""
    # (the parts are built here, light: the kit's hero padeyes and block would put the hull past its 40,000 triangles)
    tx, tz, tw = traveler
    for s in (1, -1):
        dz = H.deck_z(tx, s * tw)
        # an eye strap: a rounded plate on two screws and its stainless loop standing across the wire's line
        slab(hull, rounded(tx - 0.022, dz - 0.003, tx + 0.022, dz + 0.003, 0.0029, 2), s * tw, 0.014, "Stainless")
        loop = [(tx + 0.009 * math.cos(math.pi * k / 8), s * tw, dz + 0.003 + 0.016 * math.sin(math.pi * k / 8)) for k in range(9)]
        tube(hull, loop, 0.0028, "Stainless", 6, cap=False)
        for k in (-1, 1):
            lathe(hull, tx + k * 0.016, s * tw, [(0.0, dz + 0.003), (0.0035, dz + 0.003), (0.0035, dz + 0.0045), (0.0, dz + 0.0055)], "Stainless", 8)
        # the wire's eye round the strap's loop, under a swaged sleeve
        tube(hull, [(tx, s * (tw - 0.012), tz), (tx, s * tw, dz + 0.015)], 0.0024, "Stainless", 6)
        tube(hull, [(tx, s * (tw - 0.045), tz), (tx, s * (tw - 0.02), tz)], 0.0042, "Stainless", 8)
    tube(hull, [(tx, -(tw - 0.012), tz), (tx, tw - 0.012, tz)], 0.0022, "Stainless", 6)
    # Sunfish deck gear (docs/part-detail-loop/sunfish.md): no block on the wire. The class rigs the mainsheet's end to a
    # snap hook clipped over the bridle; the game draws it (the kit's SnapHook) riding the wire with the sheet.


def ilca_traveller(H, traveler):
    """pc/ilca-fidelity: the ILCA's traveller: a rope across the after deck through a fairlead at each quarter, one end
    knotted, the other led forward to a clam cleat; the mainsheet's lower block runs on it (it had been a black rope and
    two boxes). The traveler sockets are unchanged."""
    tx, tz, tw = traveler
    for s in (1, -1):
        fz = H.deck_z(tx, s * tw)
        lathe(hull, tx, s * tw, [(0.0, fz - 0.002), (0.016, fz - 0.002), (0.015, fz + 0.005), (0.011, fz + 0.016), (0.009, fz + 0.021),
                                 (0.006, fz + 0.021), (0.0055, fz + 0.012), (0.0055, fz)], "BlackPlastic", 12)
    tube(hull, [(tx, -tw - 0.02, tz - 0.012), (tx, -tw, tz), (tx, tw, tz), (tx, tw + 0.025, tz - 0.01)], 0.004, "Rope", 6)
    ring(hull, (tx, -tw - 0.028, tz - 0.012), (0, 1, 0), 0.008, 0.0045, "Rope", 10, 5)     # the knot
    # the tail forward along the deck to a clam cleat
    cx, cy = tx + 0.22, tw - 0.04
    tail = [(tx, tw + 0.025, tz - 0.01), (tx + 0.04, tw + 0.01, H.deck_z(tx + 0.04, tw) + 0.006), (cx - 0.03, cy, H.deck_z(cx, cy) + 0.008)]
    tube(hull, tail, 0.004, "Rope", 6, cap=False)
    cz = H.deck_z(cx, cy)
    slab(hull, rounded(cx - 0.035, cz - 0.003, cx + 0.035, cz + 0.016, 0.006, 2), cy - 0.009, 0.006, "BlackPlastic")
    slab(hull, rounded(cx - 0.035, cz - 0.003, cx + 0.035, cz + 0.016, 0.006, 2), cy + 0.009, 0.006, "BlackPlastic")
    box(hull, (cx, cy, cz + 0.002), (0.07, 0.024, 0.004), "BlackPlastic")
    # the mainsheet's lower block on the rope: two cheeks and the sheave, a becket below round the rope
    bz = tz + 0.03
    for k in (-1, 1):
        slab(hull, rounded(tx - 0.02, bz - 0.02, tx + 0.02, bz + 0.02, 0.018, 4), k * 0.008, 0.003, "BlackPlastic")
    ring(hull, (tx, 0.0, bz), (0, 1, 0), 0.013, 0.005, "BlackPlastic", 14, 6)
    tube(hull, [(tx, -0.012, bz), (tx, 0.012, bz)], 0.003, "Stainless", 8)
    ring(hull, (tx, 0.0, tz + 0.002), (1, 0, 0), 0.008, 0.0022, "Stainless", 10, 4)


def dinghy_detail(H, ck, f, mast_x, mast_step_z, traveler):
    """Boats 11: what a Sunfish or ILCA carries on deck that the clean model left out, from class photos. The board
    standing in its trunk with a grip, the self-bailer and drain in the well, the mainsheet's ratchet block and its
    blocks on the traveler, deck control lines to cam cleats, a bow handle and the transom drain plug; the Sunfish's
    V splash guard and halyard cleat, the ILCA's control lines and the shock cord on its hiking strap."""
    x0, x1, w, depth = ck
    # (shape wave 5: with crown_table the bailer and drain sit on the sole itself; they had been taken from the deck's
    # centreline, 8 mm over the sole, which the ILCA keeps)
    sole = (lambda x: H.sole_z(x, w, depth)) if "crown_table" in SPEC else (lambda x: H.deck_z(x, 0) - depth)
    bx, chord = board_mid_x(f), f["chord"]
    dz = H.deck_z(bx, 0)
    # the daggerboard (Sunfish: varnished wood; ILCA: white plastic centreboard) a hand's width proud, with a grip
    xb = x0 + 0.18
    # (pc/ilca-fidelity: the ILCA's board and bailer as the Sunfish's, its board white plastic)
    with shape_part("Board"):
        sunfish_board(H, f, mast_x, mast_step_z, plastic=TAG == "ILCA7")
    sunfish_bailer(xb, sole(xb))
    dx, dy = xb+.2, .12
    sz = H.sole_z(dx,w,depth)
    lathe(hull,dx,dy,[(.04,sz-.008),(.04,sz+.004),(.035,sz+.009),(.026,sz+.009),(.024,sz+.004)],"Stainless",36)
    lathe(hull,dx,dy,[(.026,sz),(.026,sz+.005),(0,sz+.005)],"Rubber",32)
    for off in (-.012,0,.012):
        tube(hull,[(dx-.023,dy+off,sz+.009),(dx+.023,dy+off,sz+.009)],.002,"Stainless",8)
    # mainsheet: blocks on the traveler bridle, a swivel ratchet block in the well (ILCA) or on the aft deck (Sunfish)
    tx, tz, tw = traveler
    if TAG == "ILCA7":
        rx, rz = 0.5 * (x0 + x1), sole(0.5 * (x0 + x1))
        lathe(hull,rx,0,[(.05,rz-.02),(.05,rz+.005),(.026,rz+.018),(.018,rz+.041)],"BlackPlastic",32)
        for j in range(5):
            ring(hull,(rx,0,rz+.042+.013*j),(0,0,1),.018,.003,"Stainless",20,6)
        tube(hull, [(rx, 0, rz), (rx, 0, rz + 0.12)], 0.012, "Stainless", 8)
        # (the ratchet block on the post is the kit's Ratchet57: layouts/ilca7.json)
    # (the Sunfish's mainsheet block on the aft deck is the kit's Block29: layouts/sunfish.json)
    # deck control lines to cam cleats either side of the well's forward end (ILCA: cunningham, outhaul, vang;
    # Sunfish: the halyard to a horn cleat and the sail's bow line)
    if TAG == "ILCA7":
        for side in (1, -1):
            for k in range(3):
                cx, cy = x1 + 0.06, side * (0.09 + 0.05 * k)
                # Backing plates and stainless eyes behind the kit cams.
                z = H.deck_z(cx,cy)
                box(hull,(cx,cy,z+.001),(.076,.046,.006),"BlackPlastic")
                ring(hull,(cx+.029,cy,z+.017),(1,0,0),.013,.0028,"Stainless",20,6)
                line = [(mast_x - 0.08, side * 0.03, mast_step_z + 0.02), (bx + 0.25, side * (0.05 + 0.02 * k), H.deck_z(bx + 0.25, 0) + 0.012),
                        (cx + 0.03, cy, H.deck_z(cx, cy) + 0.02)]
                tube(hull, line, 0.003, "Rope", 4, cap=False)
        # shock cord from the transom holding the hiking strap up off the sole (pc/ilca-fidelity: to the webbing)
        dinghy_hiking_strap(H, ck)
        tube(hull, [(x0 + 0.1, 0, sole(x0) + STRAP_TOP_ABOVE_SOLE[0] - 0.006), (x0 - 0.25, 0, H.deck_z(x0 - 0.25, 0) + 0.005)], 0.003, "BlackPlastic", 4, cap=False)
        # pc/boats-c22-ilca: the ILCA's screw-out inspection ports (the kit's 100 mm deck plate) on the aft deck's centre
        # and the foredeck beside the board, and the moulded collar the mast drops through at the deck.
        for (px, py) in ((H.h["stern_x"] + 0.55, 0.0), (x1 + 0.32, 0.17)):
            kit_part("DeckPlate", px, py, H.deck_z(px, py))
        mr = 0.5 * RIG["mast_diameter"]
        mz = H.deck_z(mast_x, 0)
        lathe(hull, mast_x, 0.0, [(mr + 0.002, mz - 0.004), (mr + 0.030, mz - 0.004), (mr + 0.028, mz + 0.004), (mr + 0.016, mz + 0.012),
                                  (mr + 0.004, mz + 0.014), (mr + 0.002, mz + 0.012)], "Deck", 24)
    else:
        guard = sunfish_splash_guard(H, bx + 0.5 * chord, mast_x)
        # Fleet hero: the well's moulded lip, a rounded rim along its edge (the deck's own gelcoat), and the hiking strap's
        # worn webbing ends screwed to the sole.
        dinghy_hiking_strap(H, ck)
        # (the halyard's horn cleat is the kit's: layouts/sunfish.json) The halyard comes down the mast to a fairlead on
        # deck at its foot, then aft over the splash guard's port arm to the cleat.
        fx, fy = mast_x - 0.11, -0.05
        fz = H.deck_z(fx, fy)
        lathe(hull, fx, fy, [(0.0, fz - 0.002), (0.014, fz - 0.002), (0.013, fz + 0.004), (0.009, fz + 0.012), (0.0075, fz + 0.016),
                              (0.005, fz + 0.016), (0.0045, fz + 0.01), (0.0045, fz)], "Stainless", 12)
        cx, cy = x1 + 0.08, -0.18
        mr = 0.5 * RIG["mast_diameter"]
        line = [(mast_x + mr + 0.012, 0.0, mast_step_z + 0.3), (mast_x + mr + 0.004, -0.012, mast_step_z + 0.12),
                (mast_x, -mr - 0.006, mast_step_z + 0.06), (fx, fy, H.deck_z(fx, fy) + 0.012)]
        hit = guard(fx, fy, cx, cy)
        if hit:
            hx, hy, hz = hit
            line += [(hx + 0.03, hy + 0.004, hz + 0.004), (hx, hy, hz + 0.007), (hx - 0.03, hy - 0.004, hz + 0.004)]
        line += [(cx + 0.12, cy + 0.01, H.deck_z(cx + 0.12, cy) + 0.006), (cx, cy, H.deck_z(cx, cy) + 0.045)]
        tube(hull, line, 0.003, "Rope", 4, cap=False)
    # bow handle (inside the stem so LOA is untouched) and the transom drain plug
    bwx = H.h["bow_x"] - 0.22
    if TAG == "Sunfish":
        # bow fittings pass (Nov 2026, docs/part-detail-loop/bow.md): the kit's cast aluminium BowHandle (it had been a
        # six-sided bent tube); its feet straddle the old tube's ends
        kit_part("BowHandle", bwx + 0.01, 0.0, H.deck_z(bwx + 0.01, 0))
    else:
        tube(hull, [(bwx - 0.06, 0, H.deck_z(bwx - 0.06, 0)), (bwx - 0.03, 0, H.deck_z(bwx, 0) + 0.04),
                    (bwx + 0.05, 0, H.deck_z(bwx, 0) + 0.04), (bwx + 0.08, 0, H.deck_z(bwx + 0.08, 0))], 0.007, "Stainless", 6, cap=False)
    st = H.h["stern_x"]
    tube(hull, [(st + 0.004, 0.0, H.sheer(st) - 0.06), (st - 0.006, 0.0, H.sheer(st) - 0.06)], 0.014, "BlackPlastic", 8)


def hobie_detail(fb, rb, bz, inner, traveler):
    """Boats 11: a Hobie 16's fittings from class photos. The trampoline laced to the beams with shock cord, the dolphin
    striker under the front beam with its wire to the beam ends, the mast ball on its step, the mainsheet car on the
    rear beam, jib cars on short tracks on the tramp, gudgeons and rudder castings on each transom, shroud adjusters at
    the chainplates, inspection ports and drain plugs on each hull."""
    # lacing: a zigzag of shock cord between each beam and the trampoline's hemmed edge
    for bx, ex in ((fb, fb - 0.05), (rb, rb + 0.05)):
        w = inner(bx) - 0.06
        n = int(2 * w / 0.09)
        zig = [(bx if k % 2 == 0 else ex, -w + 2 * w * k / n, bz + 0.035) for k in range(n + 1)]
        tube(hull, zig, 0.003, "Rope", 4, cap=False)
    # dolphin striker: a strut under the front beam's middle and its wire to the beam ends at the hulls
    sz = bz - 0.32
    tube(hull, [(fb, 0, bz - 0.045), (fb, 0, sz)], 0.014, "Aluminium", 8)
    for side in (1, -1):
        tube(hull, [(fb, 0, sz), (fb, side * (inner(fb) - 0.02), bz - 0.03)], 0.003, "Stainless", 4, cap=False)
    # the mast ball on its step
    tube(hull, [(fb, 0, bz + 0.06), (fb, 0, bz + 0.1)], 0.035, "BlackPlastic", 12)
    # mainsheet traveler on the rear beam: pc/hobie-fidelity, the kit's track, car and end stops across the beam's top
    # (they had been four boxes); the traveler sockets are unchanged
    kit_part("Traveler", rb + 0.02, 0.0, bz + 0.042, math.pi / 2, length=2 * traveler[2] + 0.06)
    for Hh, side in ((HS[1], 1), (HS[0], -1)):
        # jib car on a short track at the lead, laid on the tramp
        lx, ly = rb + 0.9, Hh.cy - side * 0.25
        kit_part("JibTrack", lx, ly, bz + 0.034, length=0.45)   # the kit's track and car
        # shroud adjuster: a stainless plate rising from the chainplate at the hull's outer sheer
        cx = mast_x - 0.05
        cy = Hh.cy + side * (Hh.sharp_half_beam(cx) - 0.03)
        box(hull, (cx, cy, Hh.sheer(cx) + 0.07), (0.03, 0.006, 0.14), "Stainless")
        # inspection ports fore and aft of the beams, drain plug on the transom
        for px in (fb + 0.7, rb - 0.45):
            pz = Hh.deck_z(px, Hh.cy)
            tube(hull, [(px, Hh.cy, pz - 0.002), (px, Hh.cy, pz + 0.008)], 0.065, "BlackPlastic", 14)
        st = Hh.h["stern_x"]
        tube(hull, [(st + 0.004, Hh.cy, Hh.sheer(st) - 0.08), (st - 0.006, Hh.cy, Hh.sheer(st) - 0.08)], 0.012, "BlackPlastic", 8)
        # the rudder casting's gudgeons on the transom
        for gz in (Hh.sheer(st) - 0.04, Hh.sheer(st) - 0.24):
            kit_part("Gudgeon", st, Hh.cy, gz, math.pi)        # the kit's, its eye aft
        # Fleet hero: the cast aluminium beam ends (the corner castings bolted to each hull), the hull's coloured stripe
        # along the sheer, and the trapeze shock cords' deck eyes beside the tramp.
        for bx in (fb, rb):
            # pc/hobie-fidelity: the cast corner housing, rounded, its socket collar round the beam's end and four bolt heads
            # on top (it had been a box)
            by = Hh.cy - side * 0.02
            slab(hull, rounded(bx - 0.11, bz - 0.055, bx + 0.11, bz + 0.05, 0.03, 4), by, 0.15, "Aluminium")
            tube(hull, [(bx, by - side * 0.075, bz), (bx, by - side * 0.105, bz)], 0.056, "Aluminium", 16)
            for dx in (-0.07, 0.07):
                for dy in (-0.045, 0.045):
                    lathe(hull, bx + dx, by + dy, [(0.0, bz + 0.05), (0.008, bz + 0.05), (0.008, bz + 0.056), (0.0, bz + 0.058)], "Stainless", 6)
        xs_ = stations(Hh.h["stern_x"] + 0.15, Hh.h["bow_x"] - 0.5, 36)
        stripe = [(x, Hh.cy + side * (Hh.sharp_half_beam(x) + 0.004), Hh.sheer(x) - 0.06) for x in xs_]
        tube(hull, stripe, 0.012, "Graphics", 4, cap=False)
        ex = mast_x - 0.35
        box(hull, (ex, Hh.cy - side * 0.12, bz + 0.03), (0.04, 0.02, 0.02), "Stainless")
    # Fleet hero: the righting line's bag on the front beam's middle.
    box(hull, (fb - 0.08, 0, bz + 0.03), (0.12, 0.3, 0.06), "BlackPlastic")


def corsair_detail(ck, cb, top, half, st, bw):
    """Boats 11: the Corsair 880's own fittings from class photos, besides the keelboat set it shares: the folding akas'
    hinge castings at the main hull and the floats, net lacing along the hull and float edges, and float deck hatches
    with a bow eye on each float."""
    a0, a1 = SPEC["akas"]
    for Hh in HS[1:]:
        for hx in (a0 + 0.6, a1 - 0.5):
            box(hull, (hx, Hh.cy, Hh.deck_z(hx, Hh.cy) + 0.008), (0.42, 0.32, 0.016), "CabinWindow")    # float hatch
        fbx = Hh.h["bow_x"] - 0.12
        tube(hull, [(fbx, Hh.cy, Hh.deck_z(fbx, Hh.cy)), (fbx, Hh.cy, Hh.deck_z(fbx, Hh.cy) + 0.04)], 0.012, "Stainless", 6)


def lagoon_detail(b0, b1, dz, inner, s0, s1, sw, roof):
    """Boats 11: the Lagoon 42's fittings from builder and charter photos. Long hull windows on each hull's outer side,
    mullions on the saloon glazing, the raised helm station at the aft bulkhead's starboard end (wheel, pod, seat), a
    cockpit table, solar panels on the bimini, flush deck hatches and mooring cleats on each hull, and the anchor
    windlass and bow roller on the forward crossbeam."""
    for Hh, side in ((HS[1], 1), (HS[0], -1)):
        # hull windows: three long dark panes along the outer topsides, under the sheer
        for (wx0, wx1) in ((1.6, 3.3), (-0.9, 1.2), (-3.4, -1.3)):
            rows = []
            for x in stations(wx0, wx1, 8):
                zt, zb = Hh.sheer(x) - 0.28, Hh.sheer(x) - 0.48
                rows.append([(x, Hh.cy + side * (Hh.half_beam(x, z) + 0.004), z) for z in (zb, zt)])
            hull.grid(rows, "CabinWindow", flip=side < 0)
        # flush hatches on the foredeck and a cleat at the bow and quarter
        for hx in (b1 + 0.6, b1 + 1.8):
            kit_part("HatchFwd", hx, Hh.cy, Hh.deck_z(hx, Hh.cy))     # pc/lagoon-fidelity: the kit's (it had been a dark box)
        for cx in (Hh.h["bow_x"] - 0.7, Hh.h["stern_x"] + 0.45):
            cy = Hh.cy + side * (Hh.sharp_half_beam(cx) - 0.15)
            cleat(cx, cy, Hh.deck_z(cx, cy), 0.0, 0.3)
    # saloon mullions: dark frames between the side panes
    for side in (1, -1):
        for x in stations(s0 + 0.4, s1 - 0.5, 4):
            tube(hull, [(x, side * (sw + 0.008), dz + 0.55), (x, side * (sw + 0.008), roof - 0.15)], 0.02, "BlackPlastic", 4)
    # helm station (pc/lagoon-helm): raised on the starboard side at the coachroof's aft end, as on the real boat, so the
    # helmsman looks forward over the roof (at the old height, 0.49 m up, the view was the wheel and the bulkhead). A helm
    # deck 0.40 m over the bridgedeck with a step up from the cockpit; the seat on it, its cushion 0.86 m up (a seated eye
    # about 1.66 m, the roof 1.44 there); the pod and wheel out of the bulkhead, the hub 1.19 m up so the rim stays under
    # the eye. Fore and aft the seat and wheel are where they were (seat x s0 - 0.85, wheel s0 - 0.35).
    hx, hy, hz = s0 - 0.35, sw - 0.35, dz + 1.19
    hd = dz + 0.40                                                                              # the helm deck's top
    x0, x1 = hx - 0.85, s0 - 0.02
    box(hull, (0.5 * (x0 + x1), hy, 0.5 * (dz + hd)), (x1 - x0, 0.8, hd - dz), "Topsides")       # helm deck
    box(hull, (0.5 * (x0 + x1), hy, hd + 0.004), (x1 - x0 - 0.04, 0.76, 0.008), "NonSkid")
    box(hull, (x0 - 0.15, hy, dz + 0.10), (0.30, 0.8, 0.20), "Topsides")                        # the step up to it
    box(hull, (x0 - 0.15, hy, dz + 0.204), (0.26, 0.76, 0.008), "NonSkid")
    box(hull, (s0 - 0.12, hy, hz - 0.15), (0.25, 0.5, 0.45), "Topsides")                        # the pod
    box(hull, (s0 - 0.25, hy, hz + 0.12), (0.05, 0.35, 0.15), "BlackPlastic")                  # instruments
    r = 0.36
    rim = [(hx, hy + r * math.cos(2 * math.pi * k / 24), hz + r * math.sin(2 * math.pi * k / 24)) for k in range(25)]
    tube(hull, rim, 0.014, "Stainless", 8, cap=False)
    for k in range(5):
        a = 2 * math.pi * k / 5
        tube(hull, [(hx, hy, hz), (hx, hy + r * math.cos(a), hz + r * math.sin(a))], 0.008, "Stainless", 6)
    tube(hull, [(hx, hy, hz), (s0 - 0.25, hy, hz)], 0.025, "Stainless", 8)
    box(hull, (hx - 0.5, hy, hd + 0.42), (0.45, 0.6, 0.08), "SailCover")                      # helm seat cushion
    box(hull, (hx - 0.5, hy, hd + 0.19), (0.4, 0.55, 0.38), "Topsides")
    # cockpit table between the bimini legs
    tx = 0.5 * (s0 + b0 + 0.4)
    tube(hull, [(tx, 0, dz), (tx, 0, dz + 0.68)], 0.04, "Stainless", 10)
    box(hull, (tx, 0, dz + 0.71), (0.75, 1.1, 0.04), "Wood")
    # solar panels on the bimini
    for y in (-0.62, 0.62):
        box(hull, (0.5 * (b0 + 0.3 + s0), y, roof + 0.08), (1.1, 1.0, 0.03), "CabinWindow")
    # Fleet hero: the charter cat's davits off the stern with the tender hung between them (a grey RIB: two tubes and a
    # floor, its outboard tilted up), and a swim ladder folded on each sugar-scoop step.
    dx0 = min(Hh.h["stern_x"] for Hh in HS[:2]) - 0.45   # hung clear of the sugar scoops
    for y in (-0.95, 0.95):
        tube(hull, [(b0 - 0.1, y, dz + 0.9), (dx0 + 0.45, y, dz + 1.25), (dx0, y, dz + 1.2)], 0.03, "Stainless", 8)
        tube(hull, [(dx0, y, dz + 1.2), (dx0, y * 0.7, dz + 0.85)], 0.004, "Rope", 4, cap=False)
    tz = dz + 0.8    # the tender's tubes, hung across the stern from the davits
    ty0, ty1 = -1.3, 1.3
    # pc/lagoon-fidelity: a RIB, from charter-cat photos (it had been black cylinders, a plank and a box): grey hypalon
    # tubes swept round the bow and tapering to cones past her transom, a rubbing strake along them, a moulded GRP
    # hull under them with its keel line, a bench thwart, and the kit's outboard on her transom.
    bow = [(dx0 + 0.32 * math.cos(math.pi * k / 10), ty0 + 0.28 - 0.26 * math.sin(math.pi * k / 10), tz) for k in range(11)]
    for xo in (-0.32, 0.32):
        ttube(hull, [(dx0 + xo, ty0 + 0.28, tz), (dx0 + xo, ty1 - 0.3, tz), (dx0 + xo, ty1, tz + 0.01), (dx0 + xo, ty1 + 0.12, tz + 0.03)],
              [0.2, 0.2, 0.17, 0.08], "Rubber", 14)
        tube(hull, [(dx0 + xo * 1.6, ty0 + 0.28, tz - 0.06), (dx0 + xo * 1.6, ty1 - 0.25, tz - 0.06)], 0.02, "BlackPlastic", 6)
    tube(hull, bow, 0.2, "Rubber", 14, cap=False)
    tube(hull, [(dx0 + 0.51 * math.cos(math.pi * k / 10), ty0 + 0.28 - 0.45 * math.sin(math.pi * k / 10), tz - 0.06) for k in range(11)], 0.02, "BlackPlastic", 6, cap=False)
    rows = []
    for k in range(9):
        y = ty0 + 0.2 + (ty1 - 0.05 - (ty0 + 0.2)) * k / 8
        bw = 0.42 * (1.0 - 0.55 * max(0.0, (ty0 + 0.6 - y) / 0.4))
        rows.append([(dx0 + bw * v, y, tz - 0.14 - 0.12 * (1.0 - abs(v)) ** 1.5) for v in (-1, -0.5, 0, 0.5, 1)])
    hull.grid(rows, "Deck")          # (gelcoat, not a canoe slot: FleetMesh measures those as her hulls)
    hull.grid(rows, "Deck", flip=True)
    box(hull, (dx0, 0.05, tz - 0.1), (0.5, 2.2, 0.03), "NonSkid")                    # the floor
    box(hull, (dx0, 0.25, tz + 0.02), (0.6, 0.22, 0.03), "Deck")                     # the thwart
    box(hull, (dx0, ty1 - 0.02, tz - 0.05), (0.56, 0.05, 0.22), "Deck")              # her transom
    kit_part("Outboard35", dx0, ty1 + 0.15, tz - 0.62, -math.pi / 2)
    for Hh in HS[:2]:
        st = Hh.h["stern_x"]
        for k in range(3):
            tube(hull, [(st + 0.12, Hh.cy - 0.18, Hh.sheer(st) - 0.3 - 0.18 * k), (st + 0.12, Hh.cy + 0.18, Hh.sheer(st) - 0.3 - 0.18 * k)], 0.012, "Stainless", 6)
        for y in (-0.18, 0.18):
            tube(hull, [(st + 0.12, Hh.cy + y, Hh.sheer(st) - 0.2), (st + 0.12, Hh.cy + y, Hh.sheer(st) - 0.7)], 0.012, "Stainless", 6)
    # windlass and bow roller on the forward crossbeam
    # (pc/lagoon-fidelity: a vertical windlass, from charter photos: its base, the motor housing, the chain gypsy and the
    # warping drum on top, a stripper toward the roller; it had been a box and a cylinder)
    wx = b1 + 0.9
    lathe(hull, wx, 0.0, [(0.0, dz), (0.13, dz), (0.13, dz + 0.02), (0.1, dz + 0.04), (0.09, dz + 0.1), (0.075, dz + 0.11), (0.0, dz + 0.11)], "Stainless", 20)
    lathe(hull, wx, 0.0, [(0.0, dz + 0.11), (0.085, dz + 0.11), (0.07, dz + 0.13), (0.085, dz + 0.15), (0.0, dz + 0.15)], "Stainless", 20)
    lathe(hull, wx, 0.0, [(0.0, dz + 0.15), (0.06, dz + 0.15), (0.05, dz + 0.2), (0.055, dz + 0.22), (0.0, dz + 0.235)], "Stainless", 20)
    box(hull, (wx + 0.1, 0.0, dz + 0.13), (0.1, 0.03, 0.02), "Stainless")


# ---------------------------------------------------------------- the boat

if TAG != "HR69":   # (the 69's hull, keel and rudder come from Tools/blender/hr69.py)
    with shape_part("Hull"):
        for Hh in HS:
            shell(Hh)

boards = [f for f in CFG["foils"] if f["role"] in ("keel", "board")]
with shape_part("Board"):
    for f in (boards if TAG != "HR69" else ()):
        board(HS[f["hull"]], f, -DRAFT)

mast_x = RIG["mast_x"]
jib = CFG["jib"]
main = CFG["main"]
has_jib = len(jib) > 0
hounds_z = (jib[-1]["z_top"] + 0.05) if has_jib else RIG["masthead_z"] * 0.85
if SPEC["rig"] == "masthead":
    hounds_z = RIG["masthead_z"] - 0.05
mast_step_z = MAIN.deck_z(mast_x, MAIN.cy)
traveler = None

extras = []
if TAG == "HR69":
    import hr69
    yacht = hr69.Yacht(sys.modules[__name__])
    mast_step_z, traveler, extras = yacht.build()
elif TAG in ("Sunfish", "ILCA7"):
    ck = SPEC["cockpit"]
    with shape_part("Deck"):
        deck(MAIN, cuts=[(ck[0], ck[1], -ck[2], ck[2])], smooth_margin=TAG in ("Sunfish", "ILCA7"))
    with shape_part("Well"):
        cockpit(MAIN, ck)
    # Daggerboard trunk cap and the mast thwart; hiking strap.
    f = boards[0]
    if TAG != "Sunfish":
        box(hull, (f["center"][0], 0, MAIN.deck_z(f["center"][0], 0) + 0.01), (f["chord"] + 0.06, 0.05, 0.03), "BlackPlastic")
    if TAG not in ("Sunfish", "ILCA7"):    # (the dinghies' is webbing: dinghy_hiking_strap)
        tube(hull, [(ck[0] + 0.1, 0, MAIN.deck_z(ck[0], 0) - ck[3] + 0.06), (ck[1] - 0.1, 0, MAIN.deck_z(ck[1], 0) - ck[3] + 0.06)], 0.018, "Graphics", 6)
    tube(hull, [(mast_x, 0, mast_step_z - 0.02), (mast_x, 0, mast_step_z + 0.03)], RIG["mast_diameter"] * 0.7, "BlackPlastic", 12)
    # (pc/sunfish-hero: the Sunfish's bridle eyes 0.30 m in from the transom and 0.30 m out, the TurboSquid 1460907
    # reference's; they had been 0.18 in and 0.20 out)
    tin = 0.30 if TAG == "Sunfish" else 0.18
    traveler = (MAIN.h["stern_x"] + tin, MAIN.deck_z(MAIN.h["stern_x"] + tin, 0) + 0.02, 0.32 if TAG == "ILCA7" else 0.30)
    if TAG == "Sunfish":
        sunfish_bridle(MAIN, traveler)
    elif TAG == "ILCA7":
        ilca_traveller(MAIN, traveler)
    else:
        tube(hull, [(traveler[0], -traveler[2], traveler[1]), (traveler[0], traveler[2], traveler[1])], 0.006, "Rubrail", 6)  # the traveler rope
        for side in (1, -1):
            box(hull, (traveler[0], side * traveler[2], traveler[1] - 0.005), (0.05, 0.03, 0.02), "Stainless")
    dinghy_detail(MAIN, ck, boards[0], mast_x, mast_step_z, traveler)

elif TAG in ("Catalina22", "Catalina30"):
    ck, cb = SPEC["cockpit"], SPEC["cabin"]
    if TAG == "Catalina30":
        from catalina30 import Catalina30
        cruiser = Catalina30(hull, tube, lathe)
    with shape_part("Deck"):      # (the shape loop's sections for the Catalina 22's rebuild, docs/c22-1)
        deck(MAIN, cuts=[(ck[0], ck[1], -ck[2], ck[2])])
    with shape_part("Well"):
        cockpit(MAIN, ck)
        if TAG == "Catalina30":
            cruiser.well(MAIN, ck, SPEC["wheel"])
    with shape_part("Cabin"):
        top, half = cruiser.cabin(MAIN, cb, kit_part) if TAG == "Catalina30" else cabin(MAIN, cb)
    mast_step_z = top(mast_x) - 0.04 + 0.035
    st, bw = MAIN.h["stern_x"], MAIN.h["bow_x"]
    lifelines(MAIN, st + 0.25, bw - 0.95)
    keelboat_deck_detail(MAIN, top, half, cb, mast_x, st, bw)
    keelboat_cockpit_detail(MAIN, ck, cb, top, half, st, bw)
    if TAG == "Catalina22":
        c22_hardware(MAIN, top, mast_x, st, bw)
        traveler = (ck[0] + 0.35, MAIN.deck_z(ck[0], 0) + 0.04, ck[2] - 0.12)
    else:
        cruiser.ladder(st, MAIN.sheer(st))
        # The 30's traveler on the cabin top just forward of the companionway hatch, sheeted mid-boom, as on most hulls
        # (it had been across the cockpit at the wheel, and an eased sheet swept the helm's back).
        tx = cb[0] + 1.0  # (forward of the slide-hatch rails)
        traveler = (tx, top(tx) + 0.03, half(tx) - 0.15)
    if TAG == "Catalina30":
        # the kit's traveler (track, car with its control sheaves, end stops) across the cabin top: its car at Traveler_C
        kit_part("Traveler", traveler[0], 0.0, top(traveler[0]), math.pi / 2, length=2 * traveler[2] + 0.06)
    elif TAG == "Catalina22":
        c22_traveller_and_ladder(MAIN, ck, traveler, st)
    else:
        tube(hull, [(traveler[0], -traveler[2], traveler[1]), (traveler[0], traveler[2], traveler[1])], 0.012, "Aluminium", 8)
    wx = SPEC["winch_x"]
    for side, tag in ((1, "S"), (-1, "P")):
        y = side * (ck[2] + 0.13)
        # the 30's self-tailing 30s; the 22's standard (plain-top) 16s, the class's usual primaries
        winch(wx, y, MAIN.deck_z(wx, y), 0.076 if TAG == "Catalina30" else 0.06, plain=TAG == "Catalina22")
        socket(f"JibWinch_{tag}", (wx, y, MAIN.deck_z(wx, y) + 0.08))
        clew_x = jib[0]["luff_x"] - jib[0]["chord"]
        lx = clew_x - 0.15
        ly = side * (MAIN.sharp_half_beam(lx) - 0.12)
        kit_part("JibTrack", lx, ly, MAIN.deck_z(lx, ly), length=0.9)          # the kit's T-track and lead car
        socket(f"JibLead_{tag}", (lx, ly, MAIN.deck_z(lx, ly) + 0.05))
    socket("LazySheetVia", (mast_x + 0.4, 0, top(mast_x + 0.4) + 0.05))
    socket("BackstayPlate", (st + 0.04, 0, MAIN.deck_z(st, 0) + 0.02))
    if SPEC.get("outboard"):
        # pc/c22-fidelity: the kit's two-position bracket on the transom's port quarter and its brand-free 3.5 hp four-stroke
        # clamped to it, the prop 16 cm down (they had been three boxes and a cylinder). The physics' engine stays where it was.
        e = CFG["engines"][0]["position"]
        zb = 0.21          # (the anti-cavitation plate 10 cm under: a long shaft's clamp is 0.52 m over it)
        kit_part("OutboardBracket", st, e[1], zb)
        kit_part("Outboard35", st - 0.17 - 0.12, e[1], zb + 0.21 - 0.69)

elif TAG == "Hobie16":
    fb, rb = SPEC["beams"]
    for Hh in HS:
        deck(Hh, slot="Topsides")
    inner = lambda x: HS[1].cy - HS[1].sharp_half_beam(x) + 0.05
    bz = HS[0].sheer(fb) + 0.07
    for bx in (fb, rb):
        tube(hull, [(bx, HS[0].cy - 0.05, bz), (bx, HS[1].cy + 0.05, bz)], 0.045, "Aluminium", 14)
    # Trampoline laced between the beams and the hulls' inner sides.
    rows = [[(x, -inner(x) + 0.02 + (2 * inner(x) - 0.04) * k / 12, bz + 0.03) for k in range(13)] for x in stations(rb + 0.05, fb - 0.05, 10)]
    hull.grid(rows, "BlackPlastic", flip=True)
    hull.grid(rows, "BlackPlastic")
    for side in (1, -1):
        tube(hull, [(rb, side * inner(rb), bz + 0.02), (fb, side * inner(fb), bz + 0.02)], 0.02, "Aluminium", 8)
    mast_step_z = bz + 0.05
    box(hull, (fb, 0, bz + 0.03), (0.12, 0.12, 0.06), "BlackPlastic")
    # Bridles from the bows to the forestay junction, which the game ties the forestay to.
    jx, jz = fb + 1.1, bz + 0.75
    for Hh in HS:
        bx = Hh.h["bow_x"] - 0.1
        tube(hull, [(bx, Hh.cy, Hh.sheer(bx) + 0.02), (jx, 0, jz)], 0.004, "Stainless", 4)
    socket("ForestayTack", (jx, 0, jz))
    for Hh, tag in ((HS[1], "S"), (HS[0], "P")):
        y = Hh.cy + (1 if tag == "S" else -1) * (Hh.sharp_half_beam(mast_x) - 0.02)
        socket(f"ChainplateUpper_{tag}", (mast_x - 0.05, y, Hh.sheer(mast_x)))
        socket(f"ChainplateLower_{tag}", (mast_x - 0.05, y, Hh.sheer(mast_x)))
        lx = rb + 0.9
        socket(f"JibLead_{tag}", (lx, Hh.cy - (0.25 if tag == "S" else -0.25), bz + 0.05))
        socket(f"JibWinch_{tag}", (lx - 0.25, Hh.cy - (0.3 if tag == "S" else -0.3), bz + 0.05))
    socket("LazySheetVia", (fb - 0.6, 0, bz + 0.1))
    traveler = (rb, bz + 0.05, inner(rb) - 0.05)
    tube(hull, [(rb + 0.02, -traveler[2], bz + 0.05), (rb + 0.02, traveler[2], bz + 0.05)], 0.012, "Aluminium", 8)
    hobie_detail(fb, rb, bz, inner, traveler)

elif TAG == "Corsair880":
    ck, cb = SPEC["cockpit"], SPEC["cabin"]
    deck(MAIN, cuts=[(ck[0], ck[1], -ck[2], ck[2])])
    cockpit(MAIN, ck)
    top, half = cabin(MAIN, cb)
    mast_step_z = top(mast_x) - 0.04 + 0.035
    for Hh in HS[1:]:
        deck(Hh)
    # Tapered composite beams with double shear pivot cheeks at each landing.
    a0, a1 = SPEC["akas"]
    for Hh in HS[1:]:
        side = 1 if Hh.cy > 0 else -1
        for ax in (a0, a1):
            yi = side * (MAIN.sharp_half_beam(ax) - .11)
            yo = Hh.cy - side * (Hh.sharp_half_beam(ax) - .16)
            zi, zo = MAIN.deck_z(ax, yi) + .074, Hh.deck_z(ax, yo) + .069
            path, sizes = [], []
            for i in range(33):
                t = i / 32
                path.append((ax, yi+(yo-yi)*t, zi+(zo-zi)*t+.208*math.sin(math.pi*t)))
                sizes.append((.243-.062*t, .18-.052*t+.023*math.sin(math.pi*t)))
            bar(hull, path, sizes, "Deck", n=24)
            for k in (0, -1):
                _, y, z = path[k]
                w = sizes[k][0]/2
                box(hull, (ax,y,z-.059), (2*w+.064,.205,.088), "Aluminium")
                for sign in (-1,1):
                    x = ax+sign*(w+.011)
                    tube(hull, [(x-.013,y,z),(x+.013,y,z)],.071,"Aluminium",32)
                    tube(hull, [(x,y,z),(x+sign*.021,y,z)],.047,"Rubber",24)
                    tube(hull, [(x,y,z),(x+sign*.03,y,z)],.034,"Stainless",24)
                    tube(hull, [(x,y,z),(x+sign*.037,y,z)],.021,"Aluminium",6)

        # Open net with a small catenary, reinforced perimeter and continuous lashing.
        def net(u, v):
            x = a1+.135+(a0-a1-.27)*u
            yi = side*(MAIN.sharp_half_beam(x)+.048)
            yo = Hh.cy-side*(Hh.sharp_half_beam(x)+.048)
            sag = .049*math.sin(math.pi*u)*math.sin(math.pi*v)
            return x, yi+(yo-yi)*v, MAIN.sheer(x)*(1-v)+Hh.sheer(x)*v+.027-sag

        for i in range(62):
            edge = i in (0,61)
            tube(hull, [net(i/61,j/12) for j in range(13)], .015 if edge else .0038, "Rubber", 6)
        for j in range(31):
            edge = j in (0,30)
            tube(hull, [net(i/32,j/30) for i in range(33)], .015 if edge else .0038, "Rubber", 6)
        for edge in (0,1):
            lace = []
            for i in range(63):
                x,y,z = net(i/62,edge)
                lace.append((x,y if i%2 else y+side*(2*edge-1)*.075,z if i%2 else z-.022))
            tube(hull,lace,.005,"Rope",8)
        for edge, ax in ((0,a1),(1,a0)):
            for i in range(1,30,3):
                x,y,z = net(edge,i/30)
                tube(hull,[(x,y,z),(ax,y,z+.085+.16*math.sin(math.pi*i/30))],.006,"Rope",8)
    bw = MAIN.h["bow_x"]
    sp = SPEC["bowsprit"]
    tube(hull, [(bw - 0.3, 0, MAIN.deck_z(bw - 0.3, 0) + 0.05), (bw + sp, 0, MAIN.deck_z(bw, 0) + 0.02)], 0.035, "BlackPlastic", 10)
    # Fleet hero: the sprit's end fitting with the gennaker's tack block, its bobstay down to the stem just above the
    # water, and the self-tacking jib's track across the cabin top where its lead is.
    ez = MAIN.deck_z(bw, 0) + 0.02
    tube(hull, [(bw + sp - 0.06, 0, ez), (bw + sp + 0.03, 0, ez)], 0.042, "Aluminium", 10)
    box(hull, (bw + sp + 0.02, 0, ez - 0.07), (0.05, 0.03, 0.06), "BlackPlastic")
    tube(hull, [(bw + sp - 0.02, 0, ez - 0.03), (bw - 0.02, 0, 0.12)], 0.004, "Stainless", 4, cap=False)
    jx = mast_x + 0.6
    tube(hull, [(jx, y, top(jx) + 0.02) for y in (-0.5, -0.25, 0.0, 0.25, 0.5)], 0.012, "Aluminium", 6)
    box(hull, (jx, 0.3, top(jx) + 0.045), (0.07, 0.05, 0.03), "BlackPlastic")
    lifelines(MAIN, ck[0] - 0.1, bw - 0.9)
    st = MAIN.h["stern_x"]
    traveler = (ck[0] + 0.3, MAIN.deck_z(ck[0], 0) + 0.04, ck[2] - 0.1)
    tube(hull, [(traveler[0], -traveler[2], traveler[1]), (traveler[0], traveler[2], traveler[1])], 0.012, "Aluminium", 8)
    wx = SPEC["winch_x"]
    for side, tag in ((1, "S"), (-1, "P")):
        y = side * (ck[2] + 0.12)
        winch(wx, y, MAIN.deck_z(wx, y), 0.06)
        socket(f"JibWinch_{tag}", (wx, y, MAIN.deck_z(wx, y) + 0.08))
        socket(f"JibLead_{tag}", (mast_x + 0.6, side * 0.45, top(mast_x + 0.6) + 0.04))  # self-tacking track on the cabin top
        Hh = max(HS[1:], key=lambda h: side * h.cy)  # rig clearance: the float on this side (HS[1] is the port one)
        socket(f"ChainplateUpper_{tag}", (mast_x - 0.3, Hh.cy, Hh.deck_z(mast_x - 0.3, Hh.cy)))
        socket(f"ChainplateLower_{tag}", (mast_x - 0.2, side * (MAIN.sharp_half_beam(mast_x) - 0.08), MAIN.deck_z(mast_x, side * 0.5)))
    socket("LazySheetVia", (mast_x + 0.6, 0, top(mast_x + 0.6) + 0.05))
    keelboat_deck_detail(MAIN, top, half, cb, mast_x, st, bw)
    keelboat_cockpit_detail(MAIN, ck, cb, top, half, st, bw)
    corsair_detail(ck, cb, top, half, st, bw)
    if SPEC.get("outboard"):
        # pc/corsair-fidelity: the kit's bracket and outboard, as the C22's (they had been two boxes), on the port quarter
        # clear of the centreline rudder (the physics' engine, on the centreline, is unchanged); the plate 10 cm under.
        zb = 0.21
        ey = -0.45
        kit_part("OutboardBracket", st, ey, zb)
        kit_part("Outboard35", st - 0.17 - 0.12, ey, zb + 0.21 - 0.69)

elif TAG == "Lagoon42":
    b0, b1 = SPEC["bridgedeck"]
    for Hh in HS:
        deck(Hh)
    inner = lambda x: HS[1].cy - HS[1].sharp_half_beam(x)
    dz = HS[0].sheer(0.0)
    under = 0.85                                    # bridgedeck clearance above the water
    # Bridgedeck: a box between the hulls' inner sides, its underside clear of the water.
    xs = stations(b0, b1, 16)
    top_rows = [[(x, -inner(x) + 2 * inner(x) * k / 10, dz + 0.02) for k in range(11)] for x in xs]
    hull.grid(top_rows, "NonSkid", flip=True)
    bot_rows = [[(x, -inner(x) + 2 * inner(x) * k / 10, under) for k in range(11)] for x in xs]
    hull.grid(bot_rows, "Topsides")
    for x, rev in ((b0, False), (b1, True)):
        q = [(x, -inner(x), under), (x, inner(x), under), (x, inner(x), dz + 0.02), (x, -inner(x), dz + 0.02)]
        hull.face(list(reversed(q)) if rev else q, "Topsides")
    # Saloon: walls of glass and gelcoat on the bridgedeck, a cambered roof the mast stands on.
    s0, s1, sw, sh = -2.4, 2.8, inner(0.0) + 0.55, 1.42
    roof = dz + sh
    for side in (1, -1):
        hull.grid([[(x, side * sw, dz), (x, side * sw, roof)] for x in stations(s0, s1, 10)], "Topsides", flip=side > 0)
        hull.grid([[(x, side * (sw + 0.004), dz + 0.55), (x, side * (sw + 0.004), roof - 0.15)] for x in stations(s0 + 0.4, s1 - 0.5, 10)], "CabinWindow", flip=side > 0)
    front = [(s1, -sw, dz), (s1, sw, dz), (s1 - 0.6, sw, roof), (s1 - 0.6, -sw, roof)]
    hull.face(front, "CabinWindow")
    hull.face([(s0, sw, dz), (s0, -sw, dz), (s0, -sw, roof), (s0, sw, roof)], "CabinWindow")
    hull.grid([[(x, sw * v, roof + 0.08 * (1 - v * v)) for v in [-1 + 2 * k / 8 for k in range(9)]] for x in stations(s0 - 0.2, s1 - 0.6, 8)], "Topsides", flip=True)
    mast_step_z = roof + 0.08
    JT_X = 0.62                                     # the self-tacking track's x (rig_lagoon42's JibLead)
    # Bimini over the cockpit aft of the saloon, on stainless legs; the forward trampoline and crossbeam.
    for side in (1, -1):
        for x in (s0 - 0.1, b0 + 0.4):
            tube(hull, [(x, side * (inner(x) - 0.1), dz), (x, side * (inner(x) - 0.1), roof)], 0.02, "Stainless", 8)
    hull.grid([[(x, (inner(x) - 0.05) * v, roof + 0.05) for v in [-1 + 2 * k / 6 for k in range(7)]] for x in stations(b0 + 0.3, s0, 4)], "SailCover")
    tube(hull, [(b1 + 0.9, HS[0].cy, dz - 0.05), (b1 + 0.9, HS[1].cy, dz - 0.05)], 0.11, "Topsides", 12)
    rows = [[(x, -inner(x) + 0.05 + (2 * inner(x) - 0.1) * k / 10, dz - 0.05) for k in range(11)] for x in stations(b1, b1 + 0.9, 3)]
    hull.grid(rows, "BlackPlastic")
    hull.grid(rows, "BlackPlastic", flip=True)
    lifelines(HS[0], b0, HS[0].h["bow_x"] - 1.0)
    lifelines(HS[1], b0, HS[1].h["bow_x"] - 1.0)
    # Slice 12 (docs/lagoon42-13): the physics' self-tacker is the rebuild's, tacked on the furler at x 5.92, so the
    # forestay comes down to the rebuild's tack (rig_lagoon42: ForestayTack x 6.05, 1.56 up) on a short centre beam run
    # forward from the crossbeam; at the crossbeam (x 5.2) the stay passed 0.7 m behind the jib's luff, through its cloth.
    fx, fz = 6.05, 1.56
    tube(hull, [(b1 + 0.9, 0, dz - 0.05), (fx + 0.06, 0, fz - 0.06)], 0.08, "Topsides", 12)
    socket("ForestayTack", (fx, 0, fz))
    for Hh, tag in ((HS[1], "S"), (HS[0], "P")):
        side = 1 if tag == "S" else -1
        socket(f"ChainplateUpper_{tag}", (mast_x - 1.0, Hh.cy + side * (Hh.sharp_half_beam(mast_x) - 0.1), Hh.deck_z(mast_x, Hh.cy)))
        socket(f"ChainplateLower_{tag}", (mast_x - 0.6, Hh.cy + side * (Hh.sharp_half_beam(mast_x) - 0.15), Hh.deck_z(mast_x, Hh.cy)))
        # The self-tacking track across the saloon roof's forward end, under the jib's clew (slice 12: the rebuild's
        # track at x 0.62, its car's ends 1.2 m out; Fleet.cpp's clew at x 0.82, 4.4 m up).
        socket(f"JibLead_{tag}", (JT_X, side * 1.2, roof + 0.08 * (1 - (1.2 / sw) ** 2) + 0.05))
        socket(f"JibWinch_{tag}", (s0 + 0.3, side * (sw - 0.2), roof + 0.06))
        winch(s0 + 0.3, side * (sw - 0.2), roof, 0.0875)
    socket("LazySheetVia", (JT_X, 0, roof + 0.13))
    # The self-tacking track itself: an aluminium rail across the roof's crown, end stops, and its car's blocks.
    track = [(JT_X, y, roof + 0.08 * (1 - (y / sw) ** 2) + 0.02) for y in [-1.3 + 2.6 * k / 12 for k in range(13)]]
    tube(hull, track, 0.018, "Aluminium", 8)
    for y in (-1.3, 1.3):
        box(hull, (JT_X, y, roof + 0.08 * (1 - (y / sw) ** 2) + 0.035), (0.06, 0.04, 0.04), "BlackPlastic")
    traveler = (s0 + 0.2, roof + 0.1, sw - 0.3)
    tube(hull, [(traveler[0], -traveler[2], traveler[1]), (traveler[0], traveler[2], traveler[1])], 0.02, "Aluminium", 8)
    lagoon_detail(b0, b1, dz, inner, s0, s1, sw, roof)

# Common sockets on the hull.
socket("MastStep", (mast_x, 0, mast_step_z))
if traveler:
    socket("Traveler_C", (traveler[0], 0, traveler[1]))
    socket("Traveler_S", (traveler[0], traveler[2], traveler[1]))
if SPEC["rig"] in ("masthead", "tri") and "ForestayTack" not in SOCKETS:    # (the 22's comes off its Stemhead's tang)
    bw = MAIN.h["bow_x"]
    socket("ForestayTack", (bw - 0.04, 0, MAIN.deck_z(bw - 0.04, 0) + 0.02))
if SPEC["rig"] == "masthead":
    for side, tag in ((1, "S"), (-1, "P")):
        y = side * (MAIN.sharp_half_beam(mast_x) - 0.08)
        if TAG == "Catalina22":    # (the 22's wires end on its turnbuckles' eyes: c22_hardware)
            socket(f"ChainplateUpper_{tag}", (mast_x - 0.05, y, MAIN.deck_z(mast_x - 0.05, y) + C22_TURNBUCKLE_TOP))
            socket(f"ChainplateLower_{tag}", (mast_x - 0.35, y * 0.96, MAIN.deck_z(mast_x - 0.35, y * 0.96) + C22_TURNBUCKLE_TOP))
        else:
            socket(f"ChainplateUpper_{tag}", (mast_x - 0.05, y, MAIN.deck_z(mast_x, y)))
            socket(f"ChainplateLower_{tag}", (mast_x - 0.35, y * 0.96, MAIN.deck_z(mast_x - 0.35, y)))


# ---------------------------------------------------------------- mast, boom, rudder

def build_mast():
    m = Mesh(f"SM_{TAG}_Mast")
    top = RIG["masthead_z"]
    d = RIG["mast_diameter"]
    wing = SPEC["rig"] in ("beachcat", "tri")      # rotating wing-section masts
    zs = [mast_step_z + (top - mast_step_z) * k / 30 for k in range(31)]
    rings = []
    for z in zs:
        taper = 1.0 if z < hounds_z else 1.0 - 0.35 * (z - hounds_z) / max(top - hounds_z, 0.1)
        a = 0.5 * d * taper
        b = (0.55 if wing else 0.72) * a
        rings.append([(mast_x + a * math.cos(2 * math.pi * k / 20), b * math.sin(2 * math.pi * k / 20), z) for k in range(21)])
    m.grid(rings, "Aluminium")
    m.face(rings[-1][:-1], "Aluminium")
    stayed = SPEC["rig"] not in ("una", "lateen")
    if stayed:
        socket("Hounds", (mast_x + 0.5 * d, 0, hounds_z), "Mast")
        socket("MastheadAft", (mast_x - 0.6 * d - 0.08, 0, top + 0.02), "Mast")
        if TAG != "HR69":  # The HR 69 crane is built into its masthead assembly.
            box(m, (mast_x - 0.05, 0, top + 0.02), (0.25 * max(1.0, d / 0.1), 0.05, 0.04), "Aluminium")
        if TAG == "HR69":
            yacht.spreaders(m)
        elif SPEC.get("spreader"):
            sz = mast_step_z + 0.5 * (hounds_z - mast_step_z)
            for side, tag in ((1, "S"), (-1, "P")):
                tip = (mast_x - 0.12, side * SPEC["spreader"], sz + 0.04)
                tube(m, [(mast_x - 0.02, side * 0.03, sz), tip], 0.016 * max(1.0, d / 0.09), "Aluminium", 8)
                socket(f"SpreaderTip_{tag}", tip, "Mast")
            socket("LowerTang", (mast_x, 0, sz - 0.05), "Mast")
        else:
            socket("LowerTang", (mast_x, 0, hounds_z - 0.1), "Mast")
    socket("MastBase", (mast_x - 0.06, 0, mast_step_z + 0.2), "Mast")
    if TAG == "Hobie16":
        # Fleet hero: the trapeze wires from the hounds, each to its ring and handle at a crew member's reach over the
        # tramp, and the shock cord down to the deck eye beside it (baked on the mast: they hang from it).
        bzh = MAIN.sheer(mast_x)
        for Hh, side in ((HS[1], 1), (HS[0], -1)):
            ring = (mast_x - 0.35, Hh.cy - side * 0.12, bzh + 1.15)
            tube(m, [(mast_x, side * 0.03, hounds_z - 0.05), ring], 0.002, "Stainless", 4, cap=False)
            tube(m, [ring, (ring[0], ring[1], ring[2] - 0.12)], 0.012, "BlackPlastic", 8)
            tube(m, [(ring[0] - 0.06, ring[1], ring[2] - 0.12), (ring[0] + 0.06, ring[1], ring[2] - 0.12)], 0.012, "BlackPlastic", 8)
            tube(m, [(ring[0], ring[1], ring[2] - 0.12), (ring[0], ring[1], bzh + 0.06)], 0.004, "Rope", 4, cap=False)
    if TAG == "Sunfish":
        # Fleet hero: the Sunfish's masthead is a black halyard cap with its sheave (no wind indicator); the halyard comes
        # down the forward face to the deck.
        # (pc/sunfish-fidelity: a turned cap, its skirt over the tube and a domed top, where it had been a cylinder; the
        # game's masthead fly is off on the Sunfish: SailboatPawn.)
        rc = 0.5 * d + 0.004
        lathe(m, mast_x, 0, [(rc - 0.003, top - 0.035), (rc, top - 0.03), (rc, top + 0.035), (rc * 0.8, top + 0.055),
                             (rc * 0.4, top + 0.064), (0.0, top + 0.066)], "BlackPlastic", 16)
        box(m, (mast_x + rc + 0.006, 0, top + 0.02), (0.016, 0.012, 0.05), "BlackPlastic")
        tube(m, [(mast_x + rc + 0.006, -0.008, top + 0.025), (mast_x + rc + 0.006, 0.008, top + 0.025)], 0.009, "Stainless", 10)
        tube(m, [(mast_x + 0.5 * d + 0.02, 0, top + 0.02), (mast_x + 0.5 * d + 0.012, 0, mast_step_z + 0.3)], 0.003, "Rope", 4, cap=False)
        # Chalky anodising bands where the sail ties and the mast meets the step.
        tube(m, [(mast_x, 0, mast_step_z), (mast_x, 0, mast_step_z + 0.06)], 0.5 * d + 0.004, "BlackPlastic", 14)
    elif TAG == "ILCA7":
        # pc/ilca-fidelity: the top section's moulded cap under the sail's sleeve (the sleeve goes over the masthead, so no
        # wind indicator: the game's fly is off too, SailboatPawn).
        rc = 0.5 * d * 0.65 + 0.003
        lathe(m, mast_x, 0, [(rc - 0.002, top - 0.03), (rc, top - 0.025), (rc, top + 0.012), (rc * 0.75, top + 0.03), (0.0, top + 0.038)], "BlackPlastic", 14)
    else:
        # Wind indicator at the masthead.
        tube(m, [(mast_x, 0, top), (mast_x - 0.25, 0, top + 0.25)], 0.004, "Stainless", 4)
    if TAG == "ILCA7":
        # Fleet hero: the ILCA's two-piece mast. The top section sleeves into the bottom one 2.85 m up, a collar over the
        # joint; the black plastic gooseneck fitting where the boom pins on; the rotating mast's step ring and the
        # cunningham's hook just above the boom.
        jz = min(mast_step_z + 2.85, top - 0.5)
        tube(m, [(mast_x, 0, jz - 0.07), (mast_x, 0, jz + 0.07)], 0.5 * d + 0.004, "Aluminium", 16)
        tube(m, [(mast_x, 0, jz + 0.07), (mast_x, 0, jz + 0.075)], 0.5 * d + 0.006, "Stainless", 16)
        bz = RIG["boom_z"]
        box(m, (mast_x - 0.5 * d - 0.02, 0, bz), (0.05, 0.035, 0.07), "BlackPlastic")
        tube(m, [(mast_x, 0, mast_step_z - 0.01), (mast_x, 0, mast_step_z + 0.025)], 0.5 * d + 0.008, "BlackPlastic", 16)
        box(m, (mast_x + 0.5 * d + 0.012, 0, bz + 0.22), (0.02, 0.012, 0.04), "Stainless")
    # All three HR 69 finishes have bending material instances. A static
    # packed slot would leave the terminals behind as the spar flexes.
    keep = ("Aluminium", "Stainless", "BlackPlastic") if TAG == "HR69" else ("Aluminium",)
    return m.finish(smooth_angle=45.0 if TAG == "HR69" else 60.0, origin=(mast_x, 0, mast_step_z), keep=keep)


def build_boom():
    if TAG == "HR69":
        return yacht.boom()
    m = Mesh(f"SM_{TAG}_Boom")
    gx, gz = RIG["main_luff_x"], RIG["boom_z"]
    length = RIG["main_foot_chord"] + 0.08
    r = 0.025 + 0.012 * min(length, 6.0) / 3.0
    ry = 0.75 * r
    if TAG == "Sunfish":
        # Sunfish deck gear: the class's spars are 1 1/2 in (38 mm) round tube (they had been a 79 x 60 mm oval)
        r = ry = SUNFISH_SPAR_R
    xs = [gx - length * k / 16 for k in range(17)]
    rings = [[(x, ry * math.sin(2 * math.pi * k / 16), gz - 0.02 + r * math.cos(2 * math.pi * k / 16)) for k in range(17)] for x in xs]
    m.grid(rings, "Aluminium", flip=True)
    m.face(rings[0][:-1], "Aluminium")
    m.face(list(reversed(rings[-1][:-1])), "Aluminium")
    sheet_x = traveler[0] if traveler else gx - 0.85 * length
    sheet_x = min(max(sheet_x, gx - length + 0.05), gx - 0.3)
    if TAG == "Sunfish":
        # Sunfish deck gear: the mainsheet's two boom blocks (the end block over the bridle and the middle block over the
        # front of the cockpit, where the sheet goes down to the ratchet block), each the kit's 40 mm block hanging from
        # an eye strap across the boom. The sockets are their axles.
        for sname, bx_ in (("Boom_Mainsheet", sheet_x), ("Boom_MidBlock", SPEC["cockpit"][1])):
            strap = kit_part("SparStrap", bx_, 0.0, gz - 0.02, flip=True, m=m, tube_d=2 * r)
            blk = kit_part("Block40", bx_, 0.0, strap["Eye"][2], m=m)
            socket(sname, blk["Axle"], "Boom")
    else:
        box(m, (sheet_x, 0, gz - 0.02 - r), (0.06, 0.03, 0.03), "Stainless")
        socket("Boom_Mainsheet", (sheet_x, 0, gz - 0.03 - r), "Boom")
    socket("Boom_Clew", (gx - length + 0.06, 0, gz + 0.04), "Boom")
    if SPEC.get("vang", SPEC["rig"] in ("masthead", "tri", "cruisingcat")):
        socket("Boom_Vang", (gx - 0.55, 0, gz - 0.03 - r), "Boom")
    if TAG == "ILCA7":
        # Fleet hero: the ILCA boom's outhaul cleat and fairlead, the clew's tie-down strap round the boom's end and the
        # vang key near the gooseneck.
        box(m, (gx - 0.75, 0, gz - 0.02 + r + 0.012), (0.08, 0.03, 0.02), "BlackPlastic")
        box(m, (gx - length + 0.25, 0, gz - 0.02 + r + 0.008), (0.03, 0.02, 0.016), "Stainless")
        cx = gx - length + 0.09
        tube(m, [(cx, r * 1.05 * math.cos(2 * math.pi * k / 12), gz - 0.02 + r * 1.05 * math.sin(2 * math.pi * k / 12)) for k in range(13)], 0.006, "Graphics", 4, cap=False)
        box(m, (gx - 0.55, 0, gz - 0.02 - r - 0.012), (0.04, 0.02, 0.025), "Stainless")
    if SPEC["rig"] == "lateen":
        # The Sunfish's upper spar (the yard) lies along the sail's luff from the tack to the head.
        lx0, z0 = main[0]["luff_x"], main[0]["z_bottom"]
        lx1, z1 = main[-1]["luff_x"], main[-1]["z_top"]
        a, b = Vector((lx0 + 0.05, 0, z0 - 0.01)), Vector((lx1, 0, z1))
        ry_ = SUNFISH_SPAR_R
        # Sunfish deck gear (docs/part-detail-loop/sunfish.md), from the class rigging manuals: the yard and the boom are
        # joined at the tack by two interlocking eye bolts (it had been a pair of stainless jaw cheeks on a bolt, a fitting
        # the Sunfish doesn't have), and the sail's tack hooks to the boom's eye bolt with an S-hook. The boom's eye bolt
        # stands on its top 4 cm aft of where the yard's end had been; the yard's eye bolt hangs from its underside, its
        # eye turned square to the boom's so the two link, and the yard's foot is raised (5 cm) to sit on them.
        ex = a.x + 0.04
        bolt = kit_part("EyeBolt", ex, 0.0, gz - 0.02, m=m, tube_d=2 * r)
        ac = Vector(bolt["Eye"])
        rho, ez = 0.0068, bolt["Eye"][2] - (gz - 0.02)          # the eye's centreline radius; its centre above the axis
        for _ in range(3):
            u = (b - a).normalized()
            dn = (Vector((0, 0, -1)) + u * u.z).normalized()          # from the yard's axis square down toward the boom
            bc = ac - dn * rho                                          # the yard's eye: on the boom eye's ring, through its hole
            yp = bc - dn * ez                                           # the yard's axis over its eye bolt
            u = (b - yp).normalized()
            a = yp - u * 0.028
        dnb = Vector((dn.x, -dn.y, dn.z))
        xl, zl = Vector((0, 1, 0)), dnb                                 # Blender frame: the eye's plane holds Y and dn
        yl = zl.cross(xl)
        xf = Matrix((xl, yl, zl)).transposed().to_4x4()
        xf.translation = Vector((yp.x, -yp.y, yp.z))
        kit_part("EyeBolt", 0, 0, 0, m=m, xf=xf, tube_d=2 * ry_)
        # the S-hook through the boom's eye, up and aft to the sail's tack grommet
        hd = Vector((-0.55, 0, 0.83)).normalized()
        top = ac + hd * (rho - 0.0052)
        zl = -hd
        xl = Vector((0, 1, 0))
        yl = zl.cross(xl)
        xf = Matrix((xl, yl, zl)).transposed().to_4x4()
        xf.translation = Vector((top.x, -top.y, top.z))
        kit_part("SHook", 0, 0, 0, m=m, xf=xf)
        tube(m, [tuple(a), tuple(b)], ry_, "Aluminium", 12)
        # Fleet hero: black end caps, the yard's halyard eye a third of the way up.
        u = (b - a).normalized()
        tube(m, [tuple(b), tuple(b + u * 0.025)], ry_ + 0.0015, "BlackPlastic", 12)
        tube(m, [tuple(a - u * 0.012), tuple(a)], ry_ + 0.0015, "BlackPlastic", 12)
        eye = a + (b - a) * 0.36
        # pc/sunfish-fidelity, from class photos: the halyard's clamp round the yard (a band and its eye, where the
        # halyard's clip takes it); black plugs in the boom's ends; and the sail laced to both spars with small line ties
        # every 30 cm.
        ring(m, tuple(eye), tuple(u), ry_ + 0.0025, 0.004, "Stainless", 14, 5)
        ring(m, tuple(eye + Vector((0.0, 0.0, ry_ + 0.010))), (0, 1, 0), 0.008, 0.0022, "Stainless", 10, 4)
        tube(m, [tuple(eye + Vector((0.0, 0.0, ry_))), tuple(eye + Vector((0.0, 0.0, ry_ + 0.004)))], 0.006, "Stainless", 8)
        # the tack's ties: a line twice round each spar beside the joint (the manuals' "corner ties")
        for k in (0.0, 0.007):
            ring(m, (ex - 0.035 - k, 0, gz - 0.02), (1, 0, 0), r + 0.0025, 0.0022, "Rope", 16, 5)
            ring(m, tuple(a + u * (0.10 + k)), tuple(u), ry_ + 0.0025, 0.0022, "Rope", 16, 5)
        tube(m, [(gx + 0.002, 0, gz - 0.02), (gx + 0.025, 0, gz - 0.02)], r + 0.0015, "BlackPlastic", 16)
        tube(m, [(gx - length - 0.025, 0, gz - 0.02), (gx - length + 0.002, 0, gz - 0.02)], r + 0.0015, "BlackPlastic", 16)
        n_y = max(int((b - a).length / 0.3), 2)
        for k in range(1, n_y):
            ring(m, tuple(a + (b - a) * (k / n_y) - Vector((0, 0, 0.002))), tuple(u), ry_ + 0.0035, 0.0022, "Rope", 16, 5)
        n_b = max(int((length - 0.25) / 0.3), 2)
        for k in range(1, n_b):
            ring(m, (gx - 0.08 - (length - 0.25) * k / n_b, 0, gz - 0.02 + 0.003), (1, 0, 0), r + 0.003, 0.0022, "Rope", 16, 5)
    return m.finish(smooth_angle=60.0, origin=(gx, 0, gz))


def sunfish_rudder_head(m, Hh, stock_x, cy, st, tz, tl, top_chord, alu_tiller=False, z0=0.10, k=1.0):
    """pc/sunfish-fidelity: the Sunfish's rudder head, from class photos (it had been a white box and a round stick): the
    cast aluminium head, two cheeks round the blade's top on a through-bolt (the blade kicks up about it), a barrel round
    the pintle pin on the pivot axis, split where the transom's gudgeon takes it; the tiller socket on top, the varnished
    tiller deeper than wide and tapering to a rounded grip, held by a bolt. Rudder-side parts (they turn with it); the
    gudgeon is the hull's (sunfish_gudgeon). pc/ilca-fidelity: alu_tiller, the ILCA's: a round aluminium tube, 28 mm,
    its last 15 cm under a black grip. pc/c22-fidelity: z0, the head's foot (the Catalina 22's head is 45 cm tall on her
    high transom), and k, its size (her cheeks 1.4 times the dinghies')."""
    x = stock_x
    half = 0.5 * 0.11 * top_chord + 0.0005          # the blade's half thickness at the top
    for s in (1, -1):
        slab(m, [(x - 0.004, z0), (x - 0.13 * k, z0 + 0.03), (x - 0.15 * k, z0 + 0.07), (x - 0.13 * k, tz - 0.01), (x - 0.004, tz)], cy + s * (half + 0.0035 * k), 0.007 * k, "Aluminium")
    for za, zb in ((z0, z0 + 0.058), (z0 + 0.102, tz)):
        tube(m, [(x, cy, za), (x, cy, zb)], 0.0095 * k, "Aluminium", 12)
    slab(m, rounded(x - 0.125 * k, tz - 0.026, x + 0.004, tz + 0.026, 0.012, 3), cy, 0.046 * k, "Aluminium")
    # the pintle pin with its head, and the blade's pivot bolt with nuts
    tube(m, [(x, cy, z0 - 0.008), (x, cy, tz + 0.03)], 0.0045 * k, "Stainless", 8)
    lathe(m, x, cy, [(0.0, tz + 0.03), (0.008 * k, tz + 0.03), (0.008 * k, tz + 0.036), (0.0, tz + 0.039)], "Stainless", 10)
    bx, bz = x - 0.1 * k, z0 + 0.05
    tube(m, [(bx, cy - half - 0.012 * k, bz), (bx, cy + half + 0.012 * k, bz)], 0.0045 * k, "Stainless", 8)
    for s in (1, -1):
        tube(m, [(bx, cy + s * (half + 0.007 * k), bz), (bx, cy + s * (half + 0.012 * k), bz)], 0.0095 * k, "Stainless", 6)
    if TAG == "Sunfish":
        # pc/sunfish-hero-2: the kick-up's spring pin through both cheeks aft of the pivot, holding the blade down, its
        # pull ring on the port side (the TurboSquid 1460907 reference's)
        px, pz = x - 0.125, 0.5 * (z0 + tz) + 0.01
        tube(m, [(px, cy - half - 0.014, pz), (px, cy + half + 0.016, pz)], 0.0028, "Stainless", 6)
        ring(m, (px, cy + half + 0.016 + 0.009, pz), (0, 0, 1), 0.009, 0.0016, "Stainless", 10, 4)
    # the tiller
    path = [(x - 0.11, cy, tz + 0.001), (x + 0.02, cy, tz + 0.008), (x + 0.22, cy, tz + 0.033), (x + 0.5, cy, tz + 0.06),
            (x + tl - 0.04, cy, tz + 0.078), (x + tl - 0.005, cy, tz + 0.08), (x + tl + 0.012, cy, tz + 0.08)]
    sections = [(w * min(k, 1.2), h * min(k, 1.2)) for (w, h) in ((0.03, 0.042), (0.03, 0.042), (0.028, 0.038), (0.026, 0.032), (0.025, 0.028), (0.022, 0.024), (0.01, 0.012))]
    if alu_tiller:
        tube(m, [(x - 0.11, cy, tz + 0.001), (x + 0.02, cy, tz + 0.008), (x + 0.22, cy, tz + 0.033), (x + 0.5, cy, tz + 0.06), (x + tl - 0.15, cy, tz + 0.075)], 0.014, "Aluminium", 12)
        tube(m, [(x + tl - 0.15, cy, tz + 0.075), (x + tl - 0.005, cy, tz + 0.08)], 0.0165, "BlackPlastic", 12)
    else:
        bar(m, path, sections, "Wood")
    tube(m, [(x - 0.06, cy - 0.027, tz), (x - 0.06, cy + 0.027, tz)], 0.0038, "Stainless", 8)
    for s in (1, -1):
        tube(m, [(x - 0.06, cy + s * 0.023, tz), (x - 0.06, cy + s * 0.028, tz)], 0.0075, "Stainless", 6)


def sunfish_gudgeon(Hh, stock_x, cy, st, z0=0.10):
    """pc/sunfish-fidelity: the transom's gudgeon: a stainless plate screwed to the transom and its barrel round the
    rudder's pintle, between the head casting's two barrels."""
    zc = z0 + 0.08
    box(hull, (st - 0.002, cy, zc), (0.004, 0.06, 0.085), "Stainless")
    tube(hull, [(stock_x, cy, z0 + 0.061), (stock_x, cy, z0 + 0.099)], 0.0105, "Stainless", 12)
    if stock_x < st - 0.012:     # (the ILCA's pivot stands 6 cm off her transom: the gudgeon's arm reaches it)
        box(hull, (0.5 * (st + stock_x), cy, zc), (st - stock_x, 0.014, 0.032), "Stainless")
    for y in (-0.02, 0.02):
        for z in (zc - 0.03, zc + 0.03):
            tube(hull, [(st - 0.004, cy + y, z), (st - 0.0058, cy + y, z)], 0.004, "Stainless", 8)


ext_mesh = None        # #618: the Sunfish's stowed tiller extension, its own part (build_rudder)
ext_origin = [0.0, 0.0, 0.0]


def build_rudder():
    if TAG == "HR69":
        return yacht.rudder()
    rudders = [f for f in CFG["foils"] if f["role"] == "rudder"]
    f = rudders[0]
    m = Mesh(f"SM_{TAG}_Rudder")
    cx, cy, cz = f["center"]
    chord = f["chord"]
    stock_x = cx + 0.25 * chord
    Hh = HS[f["hull"]]
    tillered = SPEC.get("tiller", False)
    st = Hh.h["stern_x"]
    transom = stock_x < st + 0.15
    # Blade: from above the water (transom-hung) or from the hull (spade) down; the boats without a keel or board
    # draw to the physics' draft with the rudder (the beach cat).
    z_top = (Hh.sheer(st) - 0.05) if transom else Hh.bottom_z(stock_x, cy) + 0.03
    z_bot = cz - 0.5 * f["span"]
    if not boards:
        z_bot = min(z_bot, -DRAFT)
    else:
        z_bot = max(z_bot, -DRAFT + 0.06)    # a spade rudder stays shallower than the keels it sails with
    secs = []
    for k in range(9):
        t = k / 8
        z = z_top + (z_bot - z_top) * t
        c = chord * (1.2 - 0.45 * t ** 1.4) if transom else chord * (1.0 - 0.3 * t)
        secs.append((z, stock_x + 0.25 * c - 0.25 * chord + 0.03, c))
    if TAG in ("Sunfish", "ILCA7", "Catalina22", "Corsair880"):
        # pc/sunfish-fidelity (and the ILCA's, the Catalina 22's, the Corsair's): the blade hangs aft of its pintle in the head casting (its leading edge had been ahead of
        # the pivot, inside the transom).
        secs = [(z, stock_x - 0.014, c) for (z, le, c) in secs]
    if TAG == "Hobie16":     # pc/hobie-fidelity: hers too (it stood a centimetre inside the transom)
        secs = [(z, stock_x - 0.014, c) for (z, le, c) in secs]
    if TAG == "Sunfish":
        # Shape wave 5, rudder: the Sunfish's blade has a rounded foot (a big radius at the leading edge, a small one at
        # the trailing edge) and its trailing edge rounds into the top aft of the head's cheeks (class photos); it had
        # been cut square at both ends. Same planform between them, the foot's flat at the same depth; the thickness
        # follows the blade's chord there, not the rounded-off one, and the faces are wound outward.
        le = stock_x - 0.014
        span = z_top - z_bot
        cn = lambda z: chord * (1.2 - 0.45 * ((z_top - z) / span) ** 1.4)
        rl, rt, ra = SUNFISH_RUDDER_ROUND
        zs = [z_top - ra * (1.0 - math.cos(math.pi / 2 * k / 8)) for k in range(8)]  # the top's corner, even round its arc
        zs += [z_top - ra - (span - ra - rl) * k / 8 for k in range(9)]
        zs += [z_bot + rl * (1.0 - math.sin(math.pi / 2 * k / 12)) for k in range(1, 13)]   # the foot, clustered at the tip
        secs = []
        for z in zs:
            hb, ht = z - z_bot, z_top - z
            il = rl - math.sqrt(max(rl * rl - (rl - hb) ** 2, 0.0)) if hb < rl else 0.0
            it = rt - math.sqrt(max(rt * rt - (rt - hb) ** 2, 0.0)) if hb < rt else 0.0
            ia = ra - math.sqrt(max(ra * ra - (ra - ht) ** 2, 0.0)) if ht < ra else 0.0
            c = cn(z)
            secs.append((z, le - il, c - il - it - ia, 0.11 * c / (c - il - it - ia)))
        foil(m, secs, "Topsides", 0.11, cy, outward=True)
    else:
        foil(m, [(z, le, c) for (z, le, c) in secs], "Antifouling" if SPEC["paint"] else "Topsides", 0.11, cy)
    if transom and tillered and TAG in ("Sunfish", "ILCA7", "Catalina22", "Corsair880"):
        tz = Hh.sheer(st) + 0.08
        tl = RIG["tiller_length"]
        big = TAG in ("Catalina22", "Corsair880")     # (pc/corsair-fidelity: the Corsair's kick-up head is the C22's size)
        z0 = tz - 0.45 if big else 0.10
        sunfish_rudder_head(m, Hh, stock_x, cy, st, tz, tl, secs[0][2] * secs[0][3] / 0.11 if len(secs[0]) > 3 else secs[0][2], alu_tiller=TAG == "ILCA7", z0=z0, k=1.4 if big else 1.0)
        sunfish_gudgeon(Hh, stock_x, cy, st, z0)
        if TAG == "Sunfish":
            # pc/sunfish-hero: the tiller extension, as on the TurboSquid 1460907 reference: a black tube on a rubber
            # universal joint at the tiller's end, stowed back along its top (the crew's hand stays on TillerEnd).
            # #618: its own mesh (SM_Sunfish_TillerExt, about the rudder's stock like the blade), so the game shows it only
            # while stowed: with the helm holding the live extension, the baked one had shown as a second.
            global ext_mesh
            ext_mesh = Mesh(f"SM_{TAG}_TillerExt")
            ex, ez = stock_x + tl - 0.012, tz + 0.085
            tube(ext_mesh, [(ex + 0.004, cy, ez - 0.012), (ex, cy, ez + 0.012)], 0.009, "Rubber", 8)
            tube(ext_mesh, [(ex, cy + 0.004, ez + 0.012), (ex - 0.64, cy + 0.024, tz + 0.058)], 0.0085, "BlackPlastic", 10)
            tube(ext_mesh, [(ex - 0.56, cy + 0.0215, tz + 0.0617), (ex - 0.645, cy + 0.0242, tz + 0.0578)], 0.0115, "BlackPlastic", 10)   # its grip
            ext_origin[:] = [stock_x, cy, 0]
        socket("TillerEnd", (stock_x + tl, cy, tz + 0.08), owner="Rudder")
    elif transom and tillered and TAG == "Hobie16":
        # pc/hobie-fidelity: each rudder in its cast aluminium head (the Sunfish's: cheeks on a through-bolt, the pintle's
        # barrels on the pivot axis; class photos show the kick-up casting), its aluminium tiller arm forward to the
        # crossbar, the black end the crossbar's connector (they had been a white box and a wooden stick past the bar).
        # The kit's gudgeons on the transom are the hull's (hobie_detail).
        tz = Hh.sheer(st) + 0.08
        tl = 0.55
        sunfish_rudder_head(m, Hh, stock_x, cy, st, tz, tl, secs[0][2], alu_tiller=True)
        # (the extension, hung from the crossbar's middle, which the game doesn't draw: baked, as before)
        tube(m, [(stock_x + tl, cy, tz + 0.1), (stock_x + tl - 0.8, cy + 0.03, tz + 0.02)], 0.01, "Aluminium", 8)
    elif transom and tillered:
        tz = Hh.sheer(st) + 0.08
        box(m, (stock_x - 0.04, cy, tz - 0.12), (0.18, 0.05, 0.3), "Topsides")
        tl = RIG["tiller_length"]
        tube(m, [(stock_x - 0.02, cy, tz), (stock_x + tl, cy, tz + 0.08)], 0.02, "Wood", 10)
        # Boats & models 9: no extension baked along the tiller. The game draws the live one from this socket (in the helm's
        # hand, or lying back along the tiller; ASailboatPawn::TillerEndCm), so the baked one showed as a second. The Hobie's
        # extension hangs from the middle of its crossbar, which the game doesn't draw: it keeps the baked one.
        if TAG == "Hobie16":
            tube(m, [(stock_x + tl, cy, tz + 0.1), (stock_x + tl - 0.8, cy + 0.03, tz + 0.02)], 0.01, "Aluminium", 8)
        else:
            socket("TillerEnd", (stock_x + tl, cy, tz + 0.08), owner="Rudder")
    socket("RudderPivot", (stock_x, cy, 0))
    for k, g in enumerate(rudders[1:], start=1):
        socket(f"RudderPivot_{k}", (g["center"][0] + 0.25 * g["chord"], g["center"][1], 0))
    if TAG == "Hobie16":
        # The tiller crossbar joining the two tillers (the game turns each rudder; the bar is drawn on the hull).
        tz = Hh.sheer(st) + 0.15
        tube(hull, [(stock_x + 0.55, HS[0].cy, tz), (stock_x + 0.55, HS[1].cy, tz)], 0.016, "Aluminium", 8)
    return m.finish(smooth_angle=45.0, origin=(stock_x, cy, 0))


mast_obj = build_mast()
boom_obj = build_boom()
rudder_obj = build_rudder()
ext_obj = ext_mesh.finish(smooth_angle=45.0, origin=tuple(ext_origin)) if ext_mesh else None
print(f"{TAG}: {place_kit(hull)} kit parts")   # the shared kit's fittings (Tools/boatkit/layouts/<tag>.json)
hull_obj = hull.finish(smooth_angle=35.0, origin=(0, 0, 0))


# ---------------------------------------------------------------- measures

def clip_below(p, z):
    out = []
    for i in range(len(p)):
        a, b = p[i], p[(i + 1) % len(p)]
        ain, bin_ = a.z <= z, b.z <= z
        if ain:
            out.append(a)
        if ain != bin_:
            t = (z - a.z) / (b.z - a.z)
            out.append(a + (b - a) * t)
    return out


def measure(obj):
    me = obj.data
    me.calc_loop_triangles()
    mw = obj.matrix_world
    names = [m.name.split(".")[0] for m in me.materials]
    idx = {i for i, n in enumerate(names) if n in CANOE}
    vol, mom = 0.0, Vector((0, 0, 0))
    box_min, box_max = Vector((1e9, 1e9, 1e9)), Vector((-1e9, -1e9, -1e9))
    for tri in me.loop_triangles:
        if tri.material_index not in idx:
            continue
        p = [mw @ me.vertices[i].co for i in tri.vertices]
        for q in p:
            box_min = Vector(map(min, box_min, q))
            box_max = Vector(map(max, box_max, q))
        poly = clip_below(p, 0.0)
        for k in range(1, len(poly) - 1):
            a, b, c = poly[0], poly[k], poly[k + 1]
            v = a.dot(b.cross(c)) / 6.0
            vol += v
            mom += v * (a + b + c) / 4.0
    cen = mom / vol if abs(vol) > 1e-9 else Vector((0, 0, 0))
    return abs(vol), Vector((cen.x, -cen.y, cen.z)), box_max - box_min


vol, cb, size = measure(hull_obj)
if TAG == "HR69" and os.environ.get("HR69_PREVIEW"):
    # Save just the assembled yacht, without Blender's default cube in the saloon.
    for obj in list(bpy.context.scene.collection.objects):
        if obj not in (hull_obj, mast_obj, boom_obj, rudder_obj, *extras):
            bpy.context.scene.collection.objects.unlink(obj)
    for collection in list(bpy.context.scene.collection.children):
        bpy.context.scene.collection.children.unlink(collection)
    # The three moving parts have local coordinates. Seat them on their
    # sockets for inspection, then export them in the game's local frames.
    moving = {ob.name: ob for ob in extras}
    def seat(name):
        x, y, z = SOCKETS[name]
        return Vector((x, -y, z)) * .01
    car = moving["SM_HR69_Traveler"]
    upper = moving["SM_HR69_SheetBlock"]
    lower = moving["SM_HR69_ReturnBlock"]
    car.location = seat("Traveler_C")
    upper.location = seat("SheetSwivel")
    upper.rotation_euler.x = math.pi
    lower.location = car.location + seat("CarSwivel")
    wheel = moving["SM_HR69_Wheel"]
    other = wheel.copy()
    bpy.context.scene.collection.objects.link(other)
    wheel.location, other.location = (-5.64, -.88, 2.46), (-5.64, .88, 2.46)
    # Mutually exclusive stern states. Preview the yacht under sail.
    platform = moving["SM_HR69_SwimPlatform"]
    platform.hide_viewport = platform.hide_render = True
    bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(os.path.join(OUT, "HR69.blend")))
    platform.hide_viewport = platform.hide_render = False
    bpy.data.objects.remove(other, do_unlink=True)
    wheel.location = (0, 0, 0)
    upper.rotation_euler.x = 0.0
    for part in (upper, lower, car):
        part.location = (0, 0, 0)
print(f"{TAG}: LOA {size.x:.3f} m (physics {CFG['loa']:.3f}), beam {size.y:.3f} m (physics {CFG['beam']:.3f}), canoe volume {vol:.3f} m^3 "
      f"(physics {CFG['design_volume']:.3f}), CB ({cb.x:.3f}, {cb.y:.3f}, {cb.z:.3f}) (physics {CFG['design_cb']})")
print(f"{TAG}: triangles hull {sum(len(p.vertices) - 2 for p in hull_obj.data.polygons)}, mast {len(mast_obj.data.polygons)}, "
      f"boom {len(boom_obj.data.polygons)}, rudder {len(rudder_obj.data.polygons)}")
ORIGINS = {o.name: [round(o.location.x * 100, 2), round(-o.location.y * 100, 2), round(o.location.z * 100, 2)]
           for o in (hull_obj, mast_obj, boom_obj, rudder_obj) + ((ext_obj,) if ext_obj else ()) + tuple(extras)}
json.dump({"sockets": SOCKETS, "owner": OWNER, "origins": ORIGINS, "measures": {"loa": size.x, "beam": size.y, "canoe_volume": vol, "cb": [cb.x, cb.y, cb.z]}},
          open(os.path.join(OUT, f"{TAG}_sockets.json"), "w"), indent=1)

def export_fbx(obj):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    loc = obj.location.copy()
    obj.location = (0, 0, 0)
    # Carry the tangent basis across the FBX boundary for the dense, triangulated
    # fittings. Re-solving it after import can lose the narrow rolled edges.
    tspace = TAG == "HR69" and obj.name not in ("SM_HR69_Hull", "SM_HR69_Glass")
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, obj.name + ".fbx"), use_selection=True, axis_forward="X",
                             use_tspace=tspace,
                             axis_up="Z", apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS",
                             mesh_smooth_type="FACE", use_mesh_modifiers=True, add_leaf_bones=False, bake_space_transform=True)
    obj.location = loc


for obj in (hull_obj, mast_obj, boom_obj, rudder_obj) + ((ext_obj,) if ext_obj else ()) + tuple(extras):
    export_fbx(obj)
if TAG == "HR69":
    yacht.parts.export(OUT, export_fbx)
print(f"{TAG}: exported", ", ".join(o.name for o in (hull_obj, mast_obj, boom_obj, rudder_obj) + ((ext_obj,) if ext_obj else ()) + tuple(extras)))


def save_shape_blend():
    """The shape loop's scene (FLEET_SHAPE_BLEND=1): the hull mesh split into one object per part, then saved. Run it
    from the command line only: it removes the hull object from the scene it saves."""
    me = hull_obj.data
    att = [d.value for d in me.attributes["shape_part"].data]
    counts = {i: att.count(i) for i in range(len(SHAPE_PARTS))}
    for o in [o for o in bpy.data.objects if o.name in ("Cube", "Camera", "Light")]:
        bpy.data.objects.remove(o, do_unlink=True)    # the factory scene's own
    for pid, part in enumerate(SHAPE_PARTS):
        if not counts[pid]:
            continue
        bm = bmesh.new()
        bm.from_mesh(me)
        lay = bm.faces.layers.int["shape_part"]
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if f[lay] != pid], context="FACES")
        m2 = bpy.data.meshes.new(f"{TAG}_{part}")
        bm.to_mesh(m2)
        bm.free()
        for mat in me.materials:
            m2.materials.append(mat)
        ob = bpy.data.objects.new(f"{TAG}_{part}", m2)
        ob.matrix_world = hull_obj.matrix_world
        bpy.context.scene.collection.objects.link(ob)
        # the hull's shading, as Mesh.finish gives it (the export applies it)
        bpy.ops.object.select_all(action="DESELECT")
        bpy.context.view_layer.objects.active = ob
        ob.select_set(True)
        try:
            bpy.ops.object.shade_auto_smooth(angle=math.radians(35.0))
        except Exception:
            pass
        ob.select_set(False)
    bpy.data.objects.remove(hull_obj, do_unlink=True)
    with open(os.path.join(OUT, f"{TAG}_shape_report.json"), "w") as fh:
        json.dump({"canoe_volume_m3": round(vol, 4), "physics_volume_m3": round(CFG["design_volume"], 4),
                   "cb_x": round(cb.x, 3), "cb_z": round(cb.z, 3),
                   "physics_cb": [round(CFG["design_cb"][0], 3), round(CFG["design_cb"][2], 3)]}, fh)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, f"{TAG}_shape.blend"))
    print(f"{TAG}: shape scene", ", ".join(f"{p} {counts[i]}" for i, p in enumerate(SHAPE_PARTS)))


if SHAPE_BLEND:
    save_shape_blend()

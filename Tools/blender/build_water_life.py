"""Wildlife Phase 2b (docs/wildlife-2b/README.md): the water life's low bodies, built in Blender from code (run headless by
scripts/make-water-life.sh), one per drawn shape. 60 to 200 triangles each, X forward, Z up, built at a 1 m animal
(AWildlifeActor::WaterBodyTransform scales each instance):

  SM_WaterLife_Fish     a fish in the air (mullet, shad, jacks, tuna, a spinner shark's leap): 1 m nose to tail fork,
                        origin in the body's middle
  SM_WaterLife_Ray      a devil ray leaping: 1 m across the wings (the table's size is its disc width), origin in the middle
  SM_WaterLife_Back     a fish's back rolling at the surface (gar, carp): the Fish body without its fins, origin at its top
  SM_WaterLife_Fin      a shark's dorsal: 1 m high (scaled to the fin's height over the water plus what stays under it),
                        origin at its tip, base 1 m below
  SM_WaterLife_FinTall  the ocean sunfish's tall, narrow dorsal, as the Fin
  SM_WaterLife_Head     a turtle's head and neck, origin at the top of the head, the neck going down and back under it
  SM_WaterLife_Shell    a sea turtle's shell just awash, 0.7 m long at a 1 m turtle, origin at the top of the dome

Material slot "WaterLife" (M_WaterLifeMid, scripts/import_water_life.py). Its vertex shader bends a fish's tail and a ray's
wings by the instance's Flex, from the vertex colour (binary: the import may sRGB-encode colours): R 1 on a body that
bends side to side about its middle (more toward the tail), G 1 on wings that flap (more toward the tips).
Shapes from field-guide proportions (body depth over length, fin heights), nothing traced. Prints "WaterLife: <name> <tris>".
Usage: blender -b --factory-startup -P build_water_life.py -- <out dir>
"""
import math
import os
import sys

import bpy  # (first: the bpy module provides bmesh and mathutils)
import bmesh  # noqa: E402
from mathutils import Vector  # noqa: E402

if "--" in sys.argv:
    OUT = sys.argv[sys.argv.index("--") + 1]
elif len(sys.argv) > 1:
    OUT = sys.argv[1]
else:
    OUT = os.path.join(os.getcwd(), "water_life")

SIDES = 8   # a body's cross-section


class Builder:
    def __init__(self, name):
        self.name = name
        self.bm = bmesh.new()
        self.col = self.bm.loops.layers.color.new("Col")
        self.flags = {}   # vert -> (bend, flap)

    def vert(self, co, bend=0.0, flap=0.0):
        v = self.bm.verts.new(Vector(co))
        self.flags[v] = (bend, flap)
        return v

    def face(self, vs):
        return self.bm.faces.new(vs)

    def finish(self, shift=(0.0, 0.0, 0.0)):
        bm = self.bm
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        if any(shift):
            bmesh.ops.translate(bm, verts=bm.verts, vec=Vector(shift))
        bm.normal_update()
        for f in bm.faces:
            for loop in f.loops:
                bend, flap = self.flags[loop.vert]
                loop[self.col] = (bend, flap, 0.0, 1.0)
        mesh = bpy.data.meshes.new(self.name)
        tris = len(bm.faces)
        bm.to_mesh(mesh)
        bm.free()
        for p in mesh.polygons:
            p.use_smooth = True
        obj = bpy.data.objects.new(self.name, mesh)
        bpy.context.scene.collection.objects.link(obj)
        mesh.materials.append(bpy.data.materials.get("WaterLife") or bpy.data.materials.new("WaterLife"))
        return obj, tris


def tube(b, rings, nose, tail=None, bend=0.0, flap=0.0):
    """A closed tube through rings (x, z, half width, half height), shut at the first ring (to a point at tail, or fanned)
    and drawn to a point at nose."""
    loops = []
    for x, z, ry, rz in rings:
        loop = []
        for k in range(SIDES):
            a = 2.0 * math.pi * (k + 0.5) / SIDES
            loop.append(b.vert((x, ry * math.cos(a), z + rz * math.sin(a)), bend, flap))
        loops.append(loop)
    for i in range(len(loops) - 1):
        for k in range(SIDES):
            b.face([loops[i][k], loops[i][(k + 1) % SIDES], loops[i + 1][(k + 1) % SIDES], loops[i + 1][k]])
    end = b.vert(tail if tail else (rings[0][0] - 0.005, 0.0, rings[0][1]), bend, flap)
    for k in range(SIDES):
        b.face([loops[0][(k + 1) % SIDES], loops[0][k], end])
    tip = b.vert(nose, bend, flap)
    for k in range(SIDES):
        b.face([loops[-1][k], loops[-1][(k + 1) % SIDES], tip])


def plate(b, outline, half, axis="y", bend=0.0, flap=0.0):
    """A thin closed plate: outline points (u, v) in the plane across axis, half its thickness at each point."""
    def at(u, v, t):
        return (u, t, v) if axis == "y" else (u, v, t)
    top = [b.vert(at(u, v, h), bend, flap) for (u, v), h in zip(outline, half)]
    bot = [b.vert(at(u, v, -h), bend, flap) for (u, v), h in zip(outline, half)]
    n = len(outline)
    b.face(top)
    b.face(list(reversed(bot)))
    for k in range(n):
        b.face([top[k], bot[k], bot[(k + 1) % n], top[(k + 1) % n]])


# A fusiform fish 1 m from the nose to the tail's fork: deepest a little ahead of the middle, about a fifth as deep as long
# (a mullet's or a jack's), a third narrower than deep; a forked tail, the first dorsal fin.
FISH_RINGS = [(-0.33, 0.0, 0.012, 0.022), (-0.22, 0.0, 0.03, 0.05), (-0.06, 0.0, 0.055, 0.088), (0.10, 0.0, 0.056, 0.09),
              (0.25, -0.005, 0.046, 0.072), (0.38, -0.01, 0.03, 0.046)]
FISH_TOP = 0.09


def fish(name, fins=True):
    b = Builder(name)
    tube(b, FISH_RINGS, (0.5, -0.015, -0.005), bend=1.0)
    if fins:
        # The tail: a forked plate behind the peduncle, upright.
        plate(b, [(-0.32, 0.02), (-0.5, 0.11), (-0.42, 0.0), (-0.5, -0.11), (-0.32, -0.02)], [0.006] * 5, "y", bend=1.0)
        # The first dorsal, standing on the back.
        plate(b, [(0.12, FISH_TOP - 0.01), (0.02, FISH_TOP + 0.07), (-0.04, FISH_TOP + 0.065), (-0.02, FISH_TOP - 0.01)],
              [0.004] * 4, "y", bend=1.0)
        # The pectorals, swept back low on the flanks.
        for side in (1.0, -1.0):
            plate(b, [(0.27, side * 0.04), (0.15, side * 0.11), (0.12, side * 0.08), (0.2, side * 0.04)], [0.004] * 4, "z", bend=1.0)
    # A Back's origin is the top of its body (FWaterLifeDraw: Up is its highest point).
    return b.finish((0.0, 0.0, 0.0) if fins else (0.0, 0.0, -FISH_TOP))


def ray(name):
    # A devil ray seen from above: 1 m across the wingtips, the head's two lobes, a thin tail. The wings flap (G).
    b = Builder(name)
    outline = [(0.2, 0.0), (0.24, 0.07), (0.16, 0.12), (0.06, 0.3), (-0.06, 0.5), (-0.12, 0.42), (-0.16, 0.12), (-0.2, 0.03),
               (-0.2, -0.03), (-0.16, -0.12), (-0.12, -0.42), (-0.06, -0.5), (0.06, -0.3), (0.16, -0.12), (0.24, -0.07)]
    half = [0.035 * max(0.15, 1.0 - abs(v) / 0.5) for _, v in outline]
    plate(b, outline, half, "z", flap=1.0)
    tube(b, [(-0.62, 0.0, 0.004, 0.004), (-0.19, 0.0, 0.012, 0.01)], (-0.17, 0.0, 0.0), tail=(-0.63, 0.0, 0.0))
    return b.finish()


def fin(name, outline):
    # A dorsal fin standing up from 1 m below its tip (the tip at the origin), thick at the base, thin at the tip.
    b = Builder(name)
    half = [max(0.006, 0.045 * min(1.0, -v)) for _, v in outline]
    plate(b, outline, half, "y")
    return b.finish()


def head(name):
    # A turtle's head and neck at a 1 m turtle: the neck coming up from under the water, the head reaching forward, its
    # top at the origin. A blunt snout, a little narrower than deep.
    b = Builder(name)
    rings = [(-0.12, -0.30, 0.05, 0.05), (-0.08, -0.14, 0.048, 0.046), (-0.02, -0.06, 0.05, 0.042), (0.05, -0.045, 0.05, 0.04),
             (0.11, -0.05, 0.038, 0.03)]
    tube(b, rings, (0.15, -0.055, 0.0))
    top = max(z + rz for _, z, _, rz in rings)
    return b.finish((0.0, 0.0, -top))


def shell(name):
    # A sea turtle's carapace, 0.7 m long and 0.55 wide at a 1 m turtle: a low dome, the top at the origin, its edge 0.1 m
    # down and a skirt under it (what shows of the body just awash).
    b = Builder(name)
    rings = [(0.35, -0.012), (0.65, -0.035), (0.88, -0.07), (1.0, -0.1), (0.95, -0.16)]
    top = b.vert((0.0, 0.0, 0.0))
    loops = []
    for r, z in rings:
        loop = []
        for k in range(12):
            a = 2.0 * math.pi * k / 12
            loop.append(b.vert((0.35 * r * math.cos(a), 0.275 * r * math.sin(a), z)))
        loops.append(loop)
    for k in range(12):
        b.face([top, loops[0][k], loops[0][(k + 1) % 12]])
    for i in range(len(loops) - 1):
        for k in range(12):
            b.face([loops[i][k], loops[i + 1][k], loops[i + 1][(k + 1) % 12], loops[i][(k + 1) % 12]])
    b.face(list(reversed(loops[-1])))
    return b.finish()


# Fin outlines (x forward, z up), the tip at the origin, the base at z = -1: a requiem shark's dorsal (the leading edge
# curved, the trailing edge concave and the tip swept back) and the sunfish's, tall and narrow.
SHARK_FIN = [(0.62, -1.0), (0.42, -0.62), (0.2, -0.25), (0.0, 0.0), (-0.06, -0.12), (-0.04, -0.4), (0.02, -0.7), (-0.08, -1.0)]
SUNFISH_FIN = [(0.24, -1.0), (0.17, -0.5), (0.07, -0.08), (0.0, 0.0), (-0.07, -0.08), (-0.14, -0.5), (-0.24, -1.0)]


def main():
    os.makedirs(OUT, exist_ok=True)
    built = [fish("SM_WaterLife_Fish"), ray("SM_WaterLife_Ray"), fish("SM_WaterLife_Back", fins=False),
             fin("SM_WaterLife_Fin", SHARK_FIN), fin("SM_WaterLife_FinTall", SUNFISH_FIN), head("SM_WaterLife_Head"),
             shell("SM_WaterLife_Shell")]
    for obj, tris in built:
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, obj.name + ".fbx"), use_selection=True, apply_unit_scale=True,
                                 apply_scale_options="FBX_SCALE_UNITS", axis_forward="X", axis_up="Z", bake_space_transform=True,
                                 mesh_smooth_type="FACE", colors_type="LINEAR")
        label = obj.name
        bpy.data.objects.remove(obj)
        print(f"WaterLife: {label} {tris}")


if __name__ == "__main__":
    main()

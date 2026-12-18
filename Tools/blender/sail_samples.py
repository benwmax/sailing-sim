"""Gallery views of a cut sail. Use the live sail's three UV sets and material,
so the samples follow fabric changes without a second set of baked textures."""
from math import sqrt

import bpy


def export_sail(strips, name, slot, export_fbx, manifest, crop=None):
    """crop is (width, bottom, top, x). A negative x measures from the leech."""
    base = strips[0]["z_bottom"]
    height = strips[-1]["z_top"] - base
    centers = [(s["z_bottom"] + s["z_top"]) * .5 - base for s in strips]
    slope = (strips[-1]["luff_x"] - strips[0]["luff_x"]) / (centers[-1] - centers[0])
    points = list(zip(centers, (s["chord"] for s in strips)))
    points.append((height, .14 if slot == "SailMain" else .04))

    def chord(z):
        # FSailCloth::Init interpolates the strip centres and extrapolates to the foot.
        for (lo, a), (hi, b) in zip(points, points[1:]):
            if z <= hi:
                return a + (b - a) * (z - lo) / (hi - lo)
        return points[-1][1]

    foot = chord(0)
    cols, rows = (12, 20) if crop else (32, 80)
    vertices, coords, faces = [], [], []
    for row in range(rows + 1):
        v = row / rows
        z = crop[1] + (crop[2] - crop[1]) * v if crop else v * height
        width = chord(z)
        for col in range(cols + 1):
            u = col / cols
            x = u * width
            if crop:
                x = crop[3] + u * crop[0] + (width if crop[3] < 0 else 0)
                assert 0 <= x <= width
            u = x / width
            draft = .08 * width * 4 * u * (1-u) * (1.15-.3*u)
            run = x - slope * z
            vertices.append(((-run + draft) / sqrt(2), (run + draft) / sqrt(2), z))
            # FBX flips V at import.
            coords.append(((x, 1-z), (u, 1-z/height), (width-x, 1-foot)))
            i = len(vertices) - 1
            if col and row:
                faces.append((i-cols-2, i-cols-1, i, i-1))

    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    for j, key in enumerate(("UVMap", "Plan", "Leech")):
        layer = mesh.uv_layers.new(name=key)
        for loop in mesh.loops:
            layer.data[loop.index].uv = coords[loop.vertex_index][j]
    mesh.uv_layers.active_index = 0
    for face in mesh.polygons:
        face.use_smooth = True
    mesh.materials.append(bpy.data.materials.get(slot) or bpy.data.materials.new(slot))
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    export_fbx(obj)
    manifest[name] = {"folder": "Deck", "triangles": len(faces)*2, "height": height, "sail": slot}

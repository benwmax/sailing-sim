"""Export isolated views using the same geometry and slot packing as the assembled ship."""
import bpy
import bmesh
from mathutils import Vector


def crop_span(ob, span):
    """Keep the mesh at a discrete fitting's fore-and-aft station."""
    if span is None:
        return
    if len(span) not in (2, 4):
        raise ValueError(f"{ob.name}: expected pairs of X and optional Y limits, got {span}")
    lo, hi = span[:2]
    mesh = bmesh.new()
    mesh.from_mesh(ob.data)
    def outside_box(p):
        # Plans use positive Y to starboard. Blender stores positive Y to port.
        return not (lo <= p.x <= hi
                    and (len(span) == 2 or span[2] <= -p.y <= span[3]))

    outside = [v for v in mesh.verts if outside_box(ob.matrix_world @ v.co)]
    if len(span) == 4:
        excluded = set(outside)
        if any((a in excluded) != (b in excluded) for a, b in (e.verts for e in mesh.edges)):
            raise ValueError(f"{ob.name}: Gallery box {span} cuts through a fitting")
    bmesh.ops.delete(mesh, geom=outside, context="VERTS")
    mesh.to_mesh(ob.data)
    mesh.free()


def export_gallery_parts(tag, groups, game_slots, join_part, export_part):
    """Copy each assembly before the gameplay exporter joins and consumes its source objects."""
    result = {}
    bpy.context.view_layer.update()
    for category, assemblies in groups.items():
        names = []
        for label, sources in assemblies.items():
            spans = sources if isinstance(sources, dict) else dict.fromkeys(sources)
            objects = [bpy.data.objects.get(name) for name in spans]
            if any(ob is None for ob in objects):
                print(f"{tag}: gallery {label} unavailable in this source scene")
                continue
            copies = []
            corners = []
            for ob in objects:
                world = ob.matrix_world.copy()
                copied = ob.copy()
                copied.data = ob.data.copy()
                copied.parent = None
                bpy.context.scene.collection.objects.link(copied)
                copied.matrix_world = world
                crop_span(copied, spans[ob.name])
                if not copied.data.polygons:
                    raise RuntimeError(f"{tag}: no geometry for {label} in {ob.name}")
                if spans[ob.name] is None:
                    corners.extend(world @ Vector(point) for point in ob.bound_box)
                else:
                    corners.extend(world @ vertex.co for vertex in copied.data.vertices)
                game_slots(copied)
                copies.append(copied)
            centre = Vector(tuple((min(p[k] for p in corners) + max(p[k] for p in corners)) / 2 for k in range(3)))
            name = f"SM_{tag}_{label}"
            bpy.context.view_layer.update()
            part = join_part(name, copies, Vector((centre.x, -centre.y, centre.z)))
            export_part(part, ())
            bpy.data.objects.remove(part, do_unlink=True)
            names.append(name)
        if names:
            result[category] = names
    return result

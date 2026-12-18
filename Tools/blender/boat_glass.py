"""Export real apertures and one two-sided pane per opening. All dimensions in metres."""
import os

import bmesh
import bpy


SAMPLES = ('_CabinPortlight', '_BronzePortlight', '_ForecastleSkylight', '_SaloonSkylight')


def pane_uv(points):
    lo = [min(p[k] for p in points) for k in range(3)]
    size = [max(p[k] for p in points)-lo[k] for k in range(3)]
    axes = sorted(range(3), key=lambda k: -size[k])[:2]
    return [tuple((p[k]-lo[k])/size[k] for k in axes) for p in points]


def panes_from(ob, sample=False):
    """Use the existing cutouts in build_cabin_c22 and deck.py. Gallery copies
    keep one face per sheet, the sailing hull hands them off to a separate mesh."""
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bm.normal_update()
    slots = {i for i, m in enumerate(ob.data.materials) if m and m.name.split('.')[0] == 'CabinWindow'}
    faces = [f for f in bm.faces if f.material_index in slots]
    if sample:
        uv = bm.loops.layers.uv[0]
        pack = bm.loops.layers.uv["Pack"]
        code = 5 if ob.name.endswith('Skylight') else 3
    discard = []
    todo = set(faces)
    groups = []
    for seed in faces:
        if seed not in todo:
            continue
        todo.remove(seed)
        island = [seed]
        for face in island:
            for edge in face.edges:
                for other in edge.link_faces:
                    if other in todo:
                        todo.remove(other)
                        island.append(other)
        # Bronze-framed house windows and skylights are closed solids. Retain
        # the outer broad face only so transmission is evaluated exactly once.
        major = max(island, key=lambda f: f.calc_area())
        n = major.normal.copy()
        c = ob.matrix_world @ major.calc_center_median()
        if sample:
            c += ob.location
        if (n.z if abs(n.z) > .65 else n.y*c.y if abs(n.y) > .65 else n.x) < 0:
            n.negate()
        sheet = [f for f in island if f.normal.dot(n) > .88] or island
        if sample:
            loops = [loop for f in sheet for loop in f.loops]
            for loop, point in zip(loops, pane_uv([loop.vert.co for loop in loops])):
                loop[uv].uv = point
                loop[pack].uv = (0, code)
            discard.extend(f for f in island if f not in sheet)
        else:
            groups.append([[ob.matrix_world @ v.co for v in f.verts] for f in sheet])
    bmesh.ops.delete(bm, geom=discard if sample else faces, context='FACES')
    bm.to_mesh(ob.data)
    bm.free()
    return groups


def write_glass(tag, out):
    weekender = tag == 'C22Hero'
    groups = []
    for name in (['C22_Ports'] if weekender else ['Doghouse', 'Skylights']):
        panes = panes_from(bpy.data.objects[name])
        print('Glazing:', name, len(panes), 'panes')
        if not panes:
            raise RuntimeError('Missing panes on ' + name)
        groups.extend((pane, 3 if name == 'Skylights' else 1) for pane in panes)
    name = 'SM_' + tag + '_Glass'
    mesh = bpy.data.meshes.new(name)
    coords, faces, uv, codes = [], [], [], []
    for pane, kind in groups:
        points = [p for face in pane for p in face]
        uv.extend(pane_uv(points))
        indices = {}
        for face in pane:
            poly = []
            for p in face:
                if tuple(p) not in indices:
                    indices[tuple(p)] = len(coords)
                    coords.append(p)
                poly.append(indices[tuple(p)])
                codes.append((0, 2+kind))
            faces.append(poly)
    mesh.from_pydata(coords, [], faces)
    mesh.materials.append(bpy.data.materials.get('BoatGlass') or bpy.data.materials.new('BoatGlass'))
    for layer, values in [('UVMap', uv), ('Pack', codes)]:
        mesh.uv_layers.new(name=layer).data.foreach_set('uv', [x for pair in values for x in pair])
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(obj)
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(filepath=os.path.join(out, name+'.fbx'), use_selection=True, axis_forward='X',
                             axis_up='Z', apply_unit_scale=True, apply_scale_options='FBX_SCALE_UNITS',
                             mesh_smooth_type='FACE', bake_space_transform=True)
    mesh.calc_loop_triangles()
    return name, len(mesh.loop_triangles)

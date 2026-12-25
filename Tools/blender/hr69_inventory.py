"""Record fittings as they are built, including assemblies split across moving meshes.

Capture before material packing. The gallery stage frames the bounds, so keeping
boat-local coordinates also preserves the chart and cabin lighting in the shader.
"""
from contextlib import contextmanager
import json
from pathlib import Path


class Inventory:
    def __init__(self, yacht):
        self.yacht = yacht
        self.parts = {}

    @contextmanager
    def record(self, folder, name, *sources):
        # One example per design, even for handed or repeated fittings.
        if not name or name in self.parts:
            yield
            return
        fleet = self.yacht.f
        part = fleet.Mesh('SM_Veyrholm_' + name)
        self.parts[name] = folder, part
        start = [len(mesh.bm.faces) for mesh in sources]
        yield part
        for source, first in zip(sources, start):
            source.bm.faces.ensure_lookup_table()
            layers = []
            for key in ("UVMap", "Pack"):
                uv = source.bm.loops.layers.uv.get(key)
                if uv is not None:
                    target = part.bm.loops.layers.uv.get(key) or part.bm.loops.layers.uv.new(key)
                    layers.append((uv, target))
            for face in source.bm.faces[first:]:
                # Mesh.face expects body-frame coordinates. Undo Mesh.v's Y reflection.
                copy = part.face([(v.co.x, -v.co.y, v.co.z) for v in face.verts], fleet.SLOTS[face.material_index])
                if copy is not None:
                    for dst, src in zip(copy.loops, face.loops):
                        for uv, target in layers:
                            dst[target].uv = src[uv].uv
        if not len(part.bm.faces):
            raise ValueError('Empty gallery component: ' + name)

    def deck(self, name, build, *args, meshes=None):
        with self.record('Deck', name, *(meshes or [self.yacht.h])):
            return build(*args)

    def cabin(self, name, build, *args, **kwargs):
        with self.record('Cabin', name, self.yacht.m):
            return build(*args, **kwargs)

    def export(self, directory, export_fbx):
        manifest = {}
        for folder, part in self.parts.values():
            obj = part.finish()
            export_fbx(obj)
            manifest[obj.name] = {"folder": folder, "triangles": len(obj.data.loop_triangles)}
        from sail_samples import export_sail
        cfg = self.yacht.f.CFG
        for name, kind, crop in (("FurlingMainsail", "main", None), ("FurlingJib", "jib", None),
                                 ("SailClewReinforcement", "main", (1.52, 0, 1.40, -1.52)),
                                 ("BattenPocket", "main", (.32, 0, .34, .67)),
                                 ("SailclothPanelSeam", "main", (.12, 1.815, 1.935, 2.06))):
            export_sail(cfg[kind], "SM_Veyrholm_" + name, "Sail" + kind.title(), export_fbx, manifest, crop)
        path = Path(directory) / 'HR69_gallery.json'
        path.write_text(json.dumps(manifest, indent=2))
        print('Veyrholm gallery:', len(manifest), 'assemblies')

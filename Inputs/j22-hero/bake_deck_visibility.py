"""Run with blender -b --factory-startup -P Inputs/j22-hero/bake_deck_visibility.py.
Trace the fixed equipment in the exported hull against the deck's existing UV0.
The engine handles rig, crew, tiller and sail shadows as they move.
"""
from pathlib import Path

import bmesh
import bpy


ROOT = Path(__file__).resolve().parent
SIZE = 2048
NAME = "T_J22H_DeckMould_Visibility"


def keep_faces(obj, deck):
    mesh = bmesh.new()
    mesh.from_mesh(obj.data)
    discard = [face for face in mesh.faces
               if (obj.material_slots[face.material_index].name == "J22H_DeckMould") != deck]
    bmesh.ops.delete(mesh, geom=discard, context="FACES")
    mesh.to_mesh(obj.data)
    mesh.free()


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(ROOT / "fbx/SM_J22H_Hull.fbx"), use_image_search=False)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 8
    scene.cycles.use_denoising = False
    hull = bpy.data.objects["SM_J22H_Hull"]
    deck = hull.copy()
    deck.data = hull.data.copy()
    scene.collection.objects.link(deck)
    keep_faces(deck, True)
    keep_faces(hull, False)
    # Occluders only need geometry. The stripped FBX image links point to
    # the export directory, while the material maps live in textures/.
    hull.data.materials.clear()
    assert 6.5 < max(hull.dimensions) < 8.0, "Visibility radii assume metres"
    deck.data.uv_layers.active_index = 0
    deck.data.uv_layers[0].active_render = True
    deck.data.materials.clear()
    mat = bpy.data.materials.new("DeckVisibility")
    mat.use_nodes = True
    deck.data.materials.append(mat)
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    nodes.clear()
    rgb = nodes.new("ShaderNodeCombineXYZ")
    # Cosine-weighted visibility at a fitting, a seat corner and across the well.
    for channel, radius in enumerate((0.055, 0.24, 0.9)):
        ao = nodes.new("ShaderNodeAmbientOcclusion")
        ao.inputs["Distance"].default_value = radius
        ao.samples = 32
        links.new(ao.outputs["AO"], rgb.inputs[channel])
    emit = nodes.new("ShaderNodeEmission")
    links.new(rgb.outputs[0], emit.inputs["Color"])
    links.new(emit.outputs[0], nodes.new("ShaderNodeOutputMaterial").inputs["Surface"])
    image = bpy.data.images.new(NAME, SIZE, SIZE, alpha=False)
    image.colorspace_settings.name = "Non-Color"
    target = nodes.new("ShaderNodeTexImage")
    target.image = image
    nodes.active = target
    bpy.ops.object.select_all(action="DESELECT")
    deck.select_set(True)
    bpy.context.view_layer.objects.active = deck
    bpy.ops.object.bake(type="EMIT", margin=12, margin_type="EXTEND", use_clear=True)
    image.filepath_raw = str(ROOT / "textures" / (NAME + ".png"))
    image.file_format = "PNG"
    image.save()


if __name__ == "__main__":
    main()

"""Bake a top-down view of ambient visibility for each fleet hull.

Run scripts/export_fleet_visibility.py in Unreal first. Then run
blender -b --factory-startup -P Tools/boats/bake_fleet_visibility.py
Optionally append -- C22Hero Lagoon42 to rebuild specific hulls.
"""
from pathlib import Path
import sys

import bpy


REPO = Path(__file__).resolve().parents[2]
SOURCE = REPO / "Artifacts" / "fleet-visibility"
DEST = REPO / "Inputs" / "boat-detail" / "fleet"


def visibility_material(span):
    mat = bpy.data.materials.new("Visibility")
    mat.use_nodes = True
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    nodes.clear()
    rgb = nodes.new("ShaderNodeCombineXYZ")
    for channel, radius in enumerate((0.075, 0.48)):
        ao = nodes.new("ShaderNodeAmbientOcclusion")
        ao.inputs["Distance"].default_value = radius
        ao.samples = 16
        links.new(ao.outputs["AO"], rgb.inputs[channel])
    # Blue records hit height so the shader can reject projections onto
    # lower surfaces, e.g. underneath the Lagoon's coachroof.
    pos = nodes.new("ShaderNodeSeparateXYZ")
    links.new(nodes.new("ShaderNodeNewGeometry").outputs["Position"], pos.inputs[0])
    height = nodes.new("ShaderNodeMath")
    height.operation = "MULTIPLY_ADD"
    height.inputs[1].default_value = 1.0 / max(2.0, span / 7.0)
    height.inputs[2].default_value = 0.08
    links.new(pos.outputs["Z"], height.inputs[0])
    links.new(height.outputs[0], rgb.inputs[2])
    emit = nodes.new("ShaderNodeEmission")
    links.new(rgb.outputs[0], emit.inputs["Color"])
    links.new(emit.outputs[0], nodes.new("ShaderNodeOutputMaterial").inputs["Surface"])
    return mat


def bake(tag):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    for fbx in sorted((SOURCE / tag).glob("*.fbx")):
        bpy.ops.import_scene.fbx(filepath=str(fbx), use_image_search=False)
    # Use Unreal's original bounds even if the exported LOD is smaller.
    # Same centred 2:1 projection as FleetDeck.h. Unreal +Y is Blender -Y.
    span = int((SOURCE / tag / "span_m.txt").read_text())
    print(f"Fleet bake {tag}: {span} m", flush=True)
    material = visibility_material(span)
    for obj in list(scene.objects):
        if obj.type == "MESH":
            obj.data.materials.clear()
            obj.data.materials.append(material)
    bpy.ops.object.camera_add(location=(0, 0, 60))
    scene.camera = bpy.context.object
    scene.camera.data.type = "ORTHO"
    scene.camera.data.ortho_scale = span
    render = scene.render
    render.engine = "CYCLES"
    scene.cycles.samples = 6
    scene.cycles.use_denoising = False
    scene.cycles.max_bounces = 0
    scene.cycles.filter_width = 1.0
    scene.view_settings.view_transform = "Raw"
    render.dither_intensity = 0
    render.resolution_x = 2048 if span >= 14 else 1024
    render.resolution_y = render.resolution_x // 2
    render.resolution_percentage = 100
    render.image_settings.file_format = "PNG"
    render.image_settings.color_mode = "RGB"
    render.filepath = str(DEST / f"T_DeckVisibility_{tag}.png")
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    DEST.mkdir(exist_ok=True)
    tags = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sorted(p.name for p in SOURCE.iterdir() if p.is_dir())
    for tag in tags:
        bake(tag)

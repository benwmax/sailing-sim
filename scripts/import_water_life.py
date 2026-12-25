"""Wildlife Phase 2b (docs/wildlife-2b/README.md): the water life's bodies and their material in /Game/Wildlife/Water. Run by
scripts/make-water-life.sh after scripts/make-content.sh; it imports the bodies Tools/blender/build_water_life.py exported
(Artifacts/models/water_life, or the folder given last). Edit this script, never the assets.

  M_WaterLifeMid  every body (SM_WaterLife_<Shape>): opaque, a wet sheen. Per-instance data (AWildlifeActor::WaterFloats
                  = 12): 0 flex (-1..1: a fish's tail kick, a ray's wingbeat), 1 fade (1; kept for a later dither), 2 wet
                  (0 dry .. 1 just out of the water: the roughness), 3-5 the back's colour, 6-8 the belly's (linear), 9-11 the
                  flex, fade and wet the frame before (AWildlifeActor::WaterPrev, for the velocity pass, as M_BirdMid's wings).
                  The vertex shader bends the body by its flex from the vertex colour (build_water_life.py): R side to side,
                  more toward the tail; G up and down, more toward the wingtips.
Prints "WaterLife: ..." lines; make-water-life.sh checks for "WaterLife: done".
"""
import glob
import os
import re
import sys

import unreal

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = sys.argv[-1] if len(sys.argv) > 1 and os.path.isdir(sys.argv[-1]) else os.path.join(REPO, "Artifacts", "models", "water_life")
FOLDER = "/Game/Wildlife/Water"
ASSETS = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary
LIB = unreal.EditorAssetLibrary
F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3


def node(mat, cls, x, y, **props):
    n = MEL.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def custom(mat, code, inputs, output_type, x, y):
    c = node(mat, unreal.MaterialExpressionCustom, x, y, code=code, output_type=output_type)
    ins = []
    for n in inputs:
        i = unreal.CustomInput()
        i.set_editor_property("input_name", n)
        ins.append(i)
    c.set_editor_property("inputs", ins)
    return c


def connect(a, a_out, b, b_in):
    if MEL.connect_material_expressions(a, a_out, b, b_in):
        return
    # (As import_birds.py: an engine node's input is matched by the name it shows.)
    get = getattr(MEL, "get_material_expression_input_names", None)
    names = [str(n) for n in get(b)] if get else []
    key = b_in.replace(" ", "").lower()
    tries = [n for n in names if n.replace(" ", "").lower() == key] or [re.sub(r"(?<=[a-z0-9])(?=[A-Z])", " ", b_in)]
    for n in tries:
        if n != b_in and MEL.connect_material_expressions(a, a_out, b, n):
            return
    raise RuntimeError(f"connect failed: {a.get_name()}.{a_out} -> {b.get_name()}.{b_in} (inputs: {names or 'unknown'})")


def wire(mat, code, inputs, output_type, x, y):
    c = custom(mat, code, list(inputs.keys()), output_type, x, y)
    for name, n in inputs.items():
        connect(n, "", c, name)
    return c


WPO = r"""
// docs/wildlife-2b: a body built at a 1 m animal (100 cm, X forward, Z up: build_water_life.py). A fish bends side to side
// about its middle, more toward the tail (vertex colour R); a ray's wings flap, more toward the tips (G). Returns the local
// offset (cm).
float tail = saturate(-Local.x / 50.0);
float tip = saturate(abs(Local.y) / 50.0);
return float3(0.0, Flex * 14.0 * VC.r * tail * tail, Flex * 12.0 * VC.g * tip * tip);
"""

COLOUR = r"""
// The back above, the belly below (by the vertex normal: a fish on its side shows its flank, both), countershaded.
float up = saturate(N.z * 1.8 + 0.5);
return lerp(float3(D0, D1, D2), float3(U0, U1, U2), up);
"""


def build_material():
    path = f"{FOLDER}/M_WaterLifeMid"
    if LIB.does_asset_exist(path):
        # Rebuilt in place (AWildlifeActor loads it by path; the bodies are re-set to it below).
        LIB.delete_asset(path)
    mat = ASSETS.create_asset("M_WaterLifeMid", FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    names = ("Flex", "Fade", "Wet", "U0", "U1", "U2", "D0", "D1", "D2", "PrevFlex")
    idx = {"Flex": 0, "Fade": 1, "Wet": 2, "U0": 3, "U1": 4, "U2": 5, "D0": 6, "D1": 7, "D2": 8, "PrevFlex": 9}
    data = {n: node(mat, unreal.MaterialExpressionPerInstanceCustomData, -1400, 70 * k, data_index=idx[n]) for k, n in enumerate(names)}
    local = node(mat, unreal.MaterialExpressionLocalPosition, -1400, -100)
    vc = node(mat, unreal.MaterialExpressionVertexColor, -1400, 800)
    wpo = wire(mat, WPO, {"Local": local, "VC": vc, "Flex": data["Flex"]}, F3, -900, -200)
    wpo_prev = wire(mat, WPO, {"Local": local, "VC": vc, "Flex": data["PrevFlex"]}, F3, -900, 0)
    frame = node(mat, unreal.MaterialExpressionPreviousFrameSwitch, -750, -100)
    connect(wpo, "", frame, "CurrentFrame")
    connect(wpo_prev, "", frame, "PreviousFrame")
    to_world = node(mat, unreal.MaterialExpressionTransform, -600, -100)
    to_world.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL)
    to_world.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    connect(frame, "", to_world, "")
    MEL.connect_material_property(to_world, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    col_ins = {k: data[k] for k in ("U0", "U1", "U2", "D0", "D1", "D2")}
    col_ins["N"] = node(mat, unreal.MaterialExpressionVertexNormalWS, -1150, 900)
    col = wire(mat, COLOUR, col_ins, F3, -700, 300)
    MEL.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    # Wet skin and scales are glossy, a turtle's dry shell less so.
    rough = wire(mat, "return lerp(0.6, 0.22, saturate(Wet));", {"Wet": data["Wet"]}, F1, -700, 600)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    LIB.save_loaded_asset(mat)
    return mat


def import_body(path, mat):
    name = os.path.splitext(os.path.basename(path))[0]
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", False)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    data = ui.get_editor_property("static_mesh_import_data")
    data.set_editor_property("combine_meshes", True)
    data.set_editor_property("auto_generate_collision", False)
    data.set_editor_property("generate_lightmap_u_vs", False)
    data.set_editor_property("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE)
    data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", FOLDER)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    task.set_editor_property("options", ui)
    ASSETS.import_asset_tasks([task])
    mesh = unreal.load_asset(f"{FOLDER}/{name}")
    if not mesh:
        raise RuntimeError(f"import failed: {path}")
    # Under 200 triangles drawn a few dozen times, bent in the vertex shader: plain instancing, not Nanite.
    ns = mesh.get_editor_property("nanite_settings")
    ns.set_editor_property("enabled", False)
    mesh.set_editor_property("nanite_settings", ns)
    mesh.set_material(0, mat)
    LIB.save_loaded_asset(mesh)
    tris = mesh.get_num_triangles(0) if hasattr(mesh, "get_num_triangles") else -1
    unreal.log(f"WaterLife: imported {name} ({tris} triangles)")


def main():
    mat = build_material()
    unreal.log(f"WaterLife: built {mat.get_name()}")
    bodies = sorted(glob.glob(os.path.join(SRC, "SM_WaterLife_*.fbx")))
    if not bodies:
        unreal.log_warning(f"WaterLife: no bodies in {SRC} (run Tools/blender/build_water_life.py): no water life drawn")
    for path in bodies:
        import_body(path, mat)
    unreal.log(f"WaterLife: done ({len(bodies)} bodies)")


main()

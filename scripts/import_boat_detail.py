"""Boat detail pass: braided rope and 1x19 wire for the live rig lines, and the close-up detail textures for the hero
boats' surfaces. Run in the editor after make_materials.py: scripts\\windows\\run-python.ps1 import_boat_detail.py
(or the editor's -ExecutePythonScript).

  /Game/Boats/Rope: T_Rope_Braid24_N/_M, T_Rope_Braid16_N/_M, T_Wire_1x19_N/_M, T_RopeColourways (Inputs/rope, made by
    Tools/rope/make_rope_textures.py), and
    - M_RigRope: the live ropes (FRigLine, BoatModelVisuals.cpp). UV0 U is arc length over one lay of the cover
      (5 diameters), V once round; the vertex colour's red is the rope's look, a column of T_RopeColourways (base colour,
      tracer colour, which tracer mask of T_Rope_Braid24_M). Fade and Dirt are scalar parameters (club boat defaults).
    - M_RigWire: the standing rigging, 1x19 strand normals (U over 11 diameters). Look 255 (the tiller extension, drawn
      with the wires) is a plain black tube.
  /Game/Boats/Detail: T_Detail_NonSkid/_Gelcoat/_TeakWeathered/_Canvas (Inputs/boat-detail, made by
    Tools/boats/make_detail_textures.py), used by import_j22_hero.py's M_J22HeroSurface, and (boat fidelity 1) those
    plus _Metal/_WoodVarnish/_Rubber/_Braid/_Sailcloth, read by make_materials.py's M_BoatSurface: rerun
    `run-python.ps1 make_materials.py -Only build_boat_library` after importing them.
    J-Class 15 (docs/jclass-15): Bluebonnet's own T_JClass_CastBronze/_Manila/_Cotton (Inputs/jclass-detail, made by
    Tools/shipkit/jclass/textures.py) go to the same folder and groups: MI_Boat_CastBronze and MI_Boat_Manila set the first
    two as their own maps (make_materials.py BOAT_OWN_MAPS), the pawn sets the cotton on her sails (M_SailCloth's ClothN/M).

The pawn picks M_RigRope and M_RigWire up at BeginPlay when they exist (-SailingFlatRope keeps the old flat ones).
"""
import os

import unreal

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROPE_SRC = os.path.join(REPO, "Inputs", "rope")
DETAIL_SRC = os.path.join(REPO, "Inputs", "boat-detail")
JCLASS_SRC = os.path.join(REPO, "Inputs", "jclass-detail")
MOTH_SRC = os.path.join(REPO, "Inputs", "moth-detail")
ROPE = "/Game/Boats/Rope"
DETAIL = "/Game/Boats/Detail"
ASSETS = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary


def import_texture(path, dest, kind):
    """kind: N (normal, OpenGL: green flipped), M (linear data), LUT (linear, nearest, no mips, uncompressed)."""
    name = os.path.splitext(os.path.basename(path))[0]
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    ASSETS.import_asset_tasks([task])
    tex = unreal.load_asset(f"{dest}/{name}")
    if kind == "N":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("flip_green_channel", True)
    elif kind == "M":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
    elif kind == "LUT":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("filter", unreal.TextureFilter.TF_NEAREST)
        tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    if dest == DETAIL:
        # Boat texture budget (docs/boat-tex-medium): the Vehicle groups (their device-profile sizes keep the hero boat inside Medium's 24 MB).
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_VEHICLE_NORMAL_MAP if kind == "N" else unreal.TextureGroup.TEXTUREGROUP_VEHICLE)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
    return tex


def new_material(name, folder):
    path = f"{folder}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    return ASSETS.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())


def node(mat, cls, x, y, **props):
    n = MEL.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def custom(mat, code, inputs, output_type, x, y, extra_outputs=()):
    c = node(mat, unreal.MaterialExpressionCustom, x, y)
    c.set_editor_property("code", code)
    c.set_editor_property("output_type", output_type)
    ins = []
    for n in inputs:
        i = unreal.CustomInput()
        i.set_editor_property("input_name", n)
        ins.append(i)
    c.set_editor_property("inputs", ins)
    outs = []
    for n, t in extra_outputs:
        o = unreal.CustomOutput()
        o.set_editor_property("output_name", n)
        o.set_editor_property("output_type", t)
        outs.append(o)
    if outs:
        c.set_editor_property("additional_outputs", outs)
    return c


with open(os.path.join(REPO, "Tools", "rope", "cover.hlsl"), encoding="utf-8") as cover:
    ROPE_CODE = "float look = round(VC.r * 255.0);\n" + cover.read() + "\nreturn c;\n"


def rope_material(tex):
    mat = new_material("M_RigRope", ROPE)
    uv = node(mat, unreal.MaterialExpressionTextureCoordinate, -900, 0)
    vc = node(mat, unreal.MaterialExpressionVertexColor, -900, 150)
    tm = node(mat, unreal.MaterialExpressionTextureObject, -900, 300, texture=tex["T_Rope_Braid24_M"])
    lut = node(mat, unreal.MaterialExpressionTextureObject, -900, 450, texture=tex["T_RopeColourways"])
    fade = node(mat, unreal.MaterialExpressionScalarParameter, -900, 600, parameter_name="Fade", default_value=0.4)
    dirt = node(mat, unreal.MaterialExpressionScalarParameter, -900, 700, parameter_name="Dirt", default_value=0.5)
    # Texture loop: the boat's Age (years, -1 unset: Fade and Dirt above) and Care, as the hull's (BoatModelVisuals sets both).
    age = node(mat, unreal.MaterialExpressionScalarParameter, -1100, 600, parameter_name="Age", default_value=-1.0)
    care = node(mat, unreal.MaterialExpressionScalarParameter, -1100, 700, parameter_name="Care", default_value=0.5)
    nws = node(mat, unreal.MaterialExpressionVertexNormalWS, -900, 800)
    cam = node(mat, unreal.MaterialExpressionCameraVectorWS, -900, 900)
    c = custom(mat, ROPE_CODE, ["UV", "VC", "BraidM", "Lut", "Fade", "Dirt", "N", "V", "NM", "Age", "Care"],
               unreal.CustomMaterialOutputType.CMOT_FLOAT3, -450, 200, [("Rough", unreal.CustomMaterialOutputType.CMOT_FLOAT1),
                                                                         ("NormalOut", unreal.CustomMaterialOutputType.CMOT_FLOAT3)])
    nrm = node(mat, unreal.MaterialExpressionTextureSample, -700, 500, texture=tex["T_Rope_Braid24_N"],
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    MEL.connect_material_expressions(uv, "", nrm, "UVs")
    for src, out, pin in ((uv, "", "UV"), (vc, "", "VC"), (tm, "", "BraidM"), (lut, "", "Lut"), (fade, "", "Fade"), (dirt, "", "Dirt"),
                          (nws, "", "N"), (cam, "", "V"), (nrm, "RGB", "NM"), (age, "", "Age"), (care, "", "Care")):
        MEL.connect_material_expressions(src, out, c, pin)
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(c, "Rough", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(c, "NormalOut", unreal.MaterialProperty.MP_NORMAL)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


WIRE_CODE = r"""
float plain = VC.r > 0.99 ? 1.0 : 0.0;
float cav = Texture2DSample(WireM, WireMSampler, UV).r;
Metal = 1.0 - plain;
Rough = lerp(0.22 + 0.15 * (1.0 - cav), 0.6, plain);
NormalWeight = 1.0 - plain;
if (GetPrimitiveData(Parameters).CustomPrimitiveData[0].x > 0.5 && plain < 0.5)
{
    if (VC.g > 0.5)
    {
        NormalWeight = 0.0;
        Rough = 0.255;
        return float3(0.70,0.39,0.14);
    }
    Rough = 0.135 + 0.19 * (1.0 - cav);
    return float3(0.585,0.643,0.69) * (0.64 + 0.36 * cav);
}
return lerp(float3(0.56, 0.58, 0.60) * (0.75 + 0.25 * cav), float3(0.012, 0.012, 0.012), plain);
"""


def wire_material(tex):
    mat = new_material("M_RigWire", ROPE)
    uv = node(mat, unreal.MaterialExpressionTextureCoordinate, -900, 0)
    vc = node(mat, unreal.MaterialExpressionVertexColor, -900, 150)
    tm = node(mat, unreal.MaterialExpressionTextureObject, -900, 300, texture=tex["T_Wire_1x19_M"])
    c = custom(mat, WIRE_CODE, ["UV", "VC", "WireM"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -450, 150,
               [("Metal", unreal.CustomMaterialOutputType.CMOT_FLOAT1), ("Rough", unreal.CustomMaterialOutputType.CMOT_FLOAT1),
                ("NormalWeight", unreal.CustomMaterialOutputType.CMOT_FLOAT1)])
    for src, pin in ((uv, "UV"), (vc, "VC"), (tm, "WireM")):
        MEL.connect_material_expressions(src, "", c, pin)
    nrm = node(mat, unreal.MaterialExpressionTextureSample, -700, 500, texture=tex["T_Wire_1x19_N"],
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    MEL.connect_material_expressions(uv, "", nrm, "UVs")
    flat = node(mat, unreal.MaterialExpressionConstant3Vector, -700, 700, constant=unreal.LinearColor(0, 0, 1, 1))
    lerp = node(mat, unreal.MaterialExpressionLinearInterpolate, -300, 550)
    MEL.connect_material_expressions(flat, "", lerp, "A")
    MEL.connect_material_expressions(nrm, "RGB", lerp, "B")
    MEL.connect_material_expressions(c, "NormalWeight", lerp, "Alpha")
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(c, "Metal", unreal.MaterialProperty.MP_METALLIC)
    MEL.connect_material_property(c, "Rough", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(lerp, "", unreal.MaterialProperty.MP_NORMAL)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


def main():
    if os.environ.get("FINISHES_ONLY") == "1":
        for suffix in ("M", "N"):
            for finish in ("Gelcoat", "Metal"):
                import_texture(os.path.join(DETAIL_SRC, f"T_Detail_{finish}_{suffix}.png"), DETAIL, suffix)
        unreal.log("Boat detail import done: gelcoat")
        return
    # The 40 mm weave shares the existing normals used on stowed cloth.
    if os.environ.get("SAILCLOTH_ONLY") == "1":
        for suffix in ("M", "N"):
            import_texture(os.path.join(DETAIL_SRC, f"T_Detail_Sailcloth_{suffix}.png"), DETAIL, suffix)
            import_texture(os.path.join(MOTH_SRC, f"T_Moth_Scrim_{suffix}.png"), DETAIL, suffix)
        unreal.log("Boat detail import done: sailcloth")
        return
    # Refresh the running rigging after a palette or cover edit, leaving the wire and deck libraries alone.
    if os.environ.get("SHEET_MATERIAL_ONLY") == "1":
        tex = {n: unreal.load_asset(f"{ROPE}/{n}") for n in ("T_Rope_Braid24_M", "T_Rope_Braid24_N")}
        tex["T_RopeColourways"] = import_texture(os.path.join(ROPE_SRC, "T_RopeColourways.png"), ROPE, "LUT")
        rope_material(tex)
        unreal.log("Boat detail import done: M_RigRope and T_RopeColourways only")
        return
    # ROPE_MATERIAL_ONLY=1 (boat fidelity 4) rebuilds M_RigRope and M_RigWire over the textures already imported, nothing else.
    if os.environ.get("ROPE_MATERIAL_ONLY") == "1":
        tex = {n: unreal.load_asset(f"{ROPE}/{n}") for n in ("T_Rope_Braid24_M", "T_Rope_Braid24_N", "T_RopeColourways", "T_Wire_1x19_M", "T_Wire_1x19_N")}
        rope_material(tex)
        wire_material(tex)
        unreal.log("Boat detail import done: M_RigRope and M_RigWire only")
        return
    # DETAIL_NEW_ONLY=1 imports only the detail textures not yet in /Game/Boats/Detail (the rope and wire stay as they are).
    new_only = os.environ.get("DETAIL_NEW_ONLY") == "1"
    if not new_only:
        tex = {}
        for f in sorted(os.listdir(ROPE_SRC)):
            if f.startswith(("T_Rope_", "T_Wire_")) and f.endswith(("_N.png", "_M.png")):
                tex[f[:-4]] = import_texture(os.path.join(ROPE_SRC, f), ROPE, f[-5])
        tex["T_RopeColourways"] = import_texture(os.path.join(ROPE_SRC, "T_RopeColourways.png"), ROPE, "LUT")
        rope_material(tex)
        wire_material(tex)
    for src, prefix in ((DETAIL_SRC, "T_Detail_"), (JCLASS_SRC, "T_JClass_"), (MOTH_SRC, "T_Moth_Scrim_")):
        for f in sorted(os.listdir(src)):
            if f.startswith(prefix) and f.endswith(("_N.png", "_M.png")):
                if new_only and unreal.EditorAssetLibrary.does_asset_exist(f"{DETAIL}/{f[:-4]}"):
                    continue
                import_texture(os.path.join(src, f), DETAIL, f[-5])
    unreal.log("Boat detail import done: M_RigRope, M_RigWire and the detail textures")


main()

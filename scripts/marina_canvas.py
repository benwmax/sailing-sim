"""Dedicated packed canvas for the moored fleet, leaving all sailing materials intact."""
import unreal


def build_canvas(folder):
    lib = unreal.EditorAssetLibrary
    mel = unreal.MaterialEditingLibrary

    def copy_material(source, dest):
        path = f"{folder}/{dest}"
        if lib.does_asset_exist(path):
            return unreal.load_asset(path)
        return lib.duplicate_asset(f"{folder}/{source}", path)

    mat = copy_material("M_BoatPacked", "M_MarinaCanvas")
    prop = unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET
    node = mel.get_material_property_input_node(mat, prop)
    if not node:
        node = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, -430, 2500)
        node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
        inputs = []
        for name in ("Travel", "North", "East", "Phase"):
            i = unreal.CustomInput()
            i.set_editor_property("input_name", name)
            inputs.append(i)
        node.set_editor_property("inputs", inputs)
        for index, pin in enumerate(inputs):
            kind = unreal.MaterialExpressionPerInstanceCustomData if index else unreal.MaterialExpressionTextureCoordinate
            src = mel.create_material_expression(mat, kind, -850, 2500+index*150)
            if index:
                src.set_editor_property("data_index", 15+index)
            if not mel.connect_material_expressions(src, "", node, str(pin.get_editor_property("input_name"))):
                raise RuntimeError("Missing wind material input")
        if not mel.connect_material_property(node, "", prop):
            raise RuntimeError("Missing canvas displacement")
    node.set_editor_property("code", """
// Per-instance wind components are in map axes. UV0.x pins straps, seams and both ends of each halyard.
float2 windXY = float2(North, East);
float amplitude = length(windXY) * Travel.x;
float phase = Phase - Travel.y;
float ripple = sin(phase) + 0.32*sin(phase*1.93 + Travel.y*0.4);
return float3(windXY * Travel.x * (0.5 + 0.34*ripple), amplitude * (0.16 + 0.26*ripple));
""")
    mel.recompile_material(mat)
    if not lib.save_loaded_asset(mat, False):
        raise RuntimeError("Failed to save canvas material")
    mi = copy_material("MI_Boat_PackCanvas", "MI_Boat_MarinaCanvas")
    mel.set_material_instance_parent(mi, mat)
    mel.update_material_instance(mi)
    if not lib.save_loaded_asset(mi, False):
        raise RuntimeError("Failed to save canvas instance")

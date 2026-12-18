"""Shared two-sided boat glazing. Both importers build the same parent in place."""
import os
import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MEL = unreal.MaterialEditingLibrary
ASSETS = unreal.AssetToolsHelpers.get_asset_tools()
FOLDER = '/Game/Boats/Materials'
NAME = 'M_BoatGlazing'


def surface():
    path = FOLDER + '/' + NAME
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.load_asset(path)
        MEL.delete_all_material_expressions(mat)
    else:
        mat = ASSETS.create_asset(NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('translucency_lighting_mode', unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    mat.set_editor_property('two_sided', True)
    mat.set_editor_property('screen_space_reflections', True)
    mat.set_editor_property('allow_front_layer_translucency', True)

    inputs = {}
    def add(key, category, **args):
        obj = MEL.create_material_expression(mat, getattr(unreal,'MaterialExpression'+category), -980, 145*len(inputs))
        for prop,value in args.items():
            obj.set_editor_property(prop,value)
        inputs[key] = obj
    add('UV','TextureCoordinate',coordinate_index=0)
    add('Pack','TextureCoordinate',coordinate_index=1)
    add('N','VertexNormalWS')
    add('V','CameraVectorWS')
    add('Depth','PixelDepth')
    add('Rain','CollectionParameter',collection=unreal.load_asset('/Game/Boats/MPC_Boat'),parameter_name='Rain')
    for name,density,rgb in (('Screen',.135,(.037,.068,.066)), ('Cabin',.62,(.009,.018,.024)),
                             ('Hull',.49,(.013,.031,.039)), ('Roof',.695,(.014,.021,.026))):
        add(name+'Tint','VectorParameter',parameter_name=name+'Tint',default_value=unreal.LinearColor(*rgb,1))
        add(name+'Density','ScalarParameter',parameter_name=name+'Density',default_value=density)
    add('WipeMap','TextureObjectParameter',parameter_name='WipeHistory',texture=unreal.load_asset('/Game/Materials/T_LinearBlack'),
        sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    add('WipeArc','VectorParameter',parameter_name='WipeArc',default_value=unreal.LinearColor(35,91.5,48,1))
    add('WipeSpan','VectorParameter',parameter_name='WipeSpan',default_value=unreal.LinearColor(31,34.4,0,1))
    add('ClassOverride','ScalarParameter',parameter_name='PaneClass',default_value=-1.0)
    add('Finish','ScalarParameter',parameter_name='GlassRoughness',default_value=.052)
    c = MEL.create_material_expression(mat,unreal.MaterialExpressionCustom,-425,510)
    with open(os.path.join(ROOT,'Tools','boats','glazing.hlsl')) as src:
        c.set_editor_property('code',src.read())
    kinds=unreal.CustomMaterialOutputType
    c.set_editor_property('output_type',kinds.CMOT_FLOAT3)
    def pin(name):
        item=unreal.CustomInput()
        item.set_editor_property('input_name',name)
        return item
    def out(name,kind):
        item=unreal.CustomOutput()
        item.set_editor_property('output_name',name)
        item.set_editor_property('output_type',kind)
        return item
    c.set_editor_property('inputs',[pin(key) for key in inputs])
    c.set_editor_property('additional_outputs',[out('OpacityOut',kinds.CMOT_FLOAT1),out('RoughOut',kinds.CMOT_FLOAT1),
                                                out('NormalOut',kinds.CMOT_FLOAT3)])
    for key,obj in inputs.items():
        if not MEL.connect_material_expressions(obj,'',c,key):
            raise RuntimeError('Missing glass input '+key)
    for key,prop in (('', 'BASE_COLOR'),('OpacityOut','OPACITY'),('RoughOut','ROUGHNESS'),('NormalOut','NORMAL')):
        if not MEL.connect_material_property(c,key,getattr(unreal.MaterialProperty,'MP_'+prop)):
            raise RuntimeError('Missing glass output '+prop)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat,False)
    return mat


def glazing(folder, name, parent, pane_class=-1, **parameters):
    """Use -1 for mixed glass meshes. Standalone sheets can choose a class per instance."""
    path=folder+'/'+name
    mi=unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else ASSETS.create_asset(
        name,folder,unreal.MaterialInstanceConstant,unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi,parent)
    for key,value in dict(PaneClass=pane_class,**parameters).items():
        MEL.set_material_instance_scalar_parameter_value(mi,key,float(value))
    MEL.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi,False)
    return mi


def yacht():
    return glazing('/Game/Boats/HR69','MI_HR69Glass',surface())


def club_boat(mat=None):
    mat=mat or surface()
    return {'PortlightAcrylic':glazing('/Game/Boats/J22Hero','MI_J22H_PortlightAcrylic',mat,1,CabinDensity=.73,GlassRoughness=.089),
            'HatchAcrylic':glazing('/Game/Boats/J22Hero','MI_J22H_HatchAcrylic',mat,3,RoofDensity=.595,GlassRoughness=.083)}

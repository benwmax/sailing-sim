"""The Veyrholm 69's dense parts keep every triangle in Nanite: run in the editor (scripts/make-boat-models.sh, after
import_boats.py) because the StaticMeshEditorSubsystem is not loaded in a commandlet. For each <name>_LOD0.fbx that
Tools/blender/hr69_fallback_lods.py wrote, the asset (its LOD0 imported from that file) gets <name>.fbx as its Nanite
hi-res source, so the fallback is the fixed LOD0 and the engine never simplifies the full mesh itself."""
import glob
import os

import unreal

MODELS = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Artifacts", "models")
try:
    sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if sub is None:
        raise RuntimeError("no StaticMeshEditorSubsystem")
    assets = {}
    for data in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path("/Game/Boats", recursive=True):
        assets.setdefault(str(data.asset_name), []).append(str(data.package_name))
    for lod0 in sorted(glob.glob(os.path.join(MODELS, "SM_*_LOD0.fbx"))):
        name = os.path.basename(lod0)[:-len("_LOD0.fbx")]
        if not name.startswith(("SM_HR69_", "SM_Veyrholm_")):
            continue
        found = assets.get(name, [])
        if len(found) != 1:
            raise RuntimeError(f"{name}: {len(found)} assets")
        mesh = unreal.load_asset(found[0])
        if not sub.import_nanite_hi_res_mesh(mesh, os.path.join(MODELS, name + ".fbx"), False):
            raise RuntimeError(f"{name}: hi-res import failed")
        unreal.EditorAssetLibrary.save_loaded_asset(mesh)
        unreal.log(f"HiRes {found[0]}: LOD0 {mesh.get_num_triangles(0)} triangles")
    unreal.log("HiRes done")
except Exception as e:
    unreal.log_error(f"HiRes failed: {e}")
finally:
    unreal.SystemLibrary.quit_editor()

"""Visual V2: imports the boat models built by Tools/blender (Artifacts/models/*.fbx) into /Game/Boats/<Boat>, with
Nanite on the rigid parts, the MI_Boat_* material library assigned by slot name, and the rig's attachment points as
sockets (from <Boat>_sockets.json). Run by scripts/make-boat-models.sh after scripts/make-content.sh."""
import json
import os
import runpy

import unreal

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MODELS = os.path.join(REPO, "Artifacts", "models")
ASSETS = unreal.AssetToolsHelpers.get_asset_tools()
MATERIALS = "/Game/Boats/Materials"


def import_fbx(path, dest, name):
    asset_path = f"{dest}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(asset_path):
        unreal.EditorAssetLibrary.delete_asset(asset_path)
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", False)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("import_animations", False)
    data = ui.get_editor_property("static_mesh_import_data")
    data.set_editor_property("combine_meshes", True)
    data.set_editor_property("auto_generate_collision", False)
    data.set_editor_property("generate_lightmap_u_vs", False)
    data.set_editor_property("remove_degenerates", True)
    # The Veyrholm 69's dense parts: LOD0 is Blender's fixed fallback (Tools/blender/hr69_fallback_lods.py), its tangents
    # solved here; scripts/import_hr69_hires.py then adds this FBX as the Nanite hi-res source.
    lod0 = os.path.join(MODELS, name + "_LOD0.fbx")
    if name.startswith(("SM_HR69_", "SM_Veyrholm_")) and os.path.exists(lod0):
        path = lod0
    # The Weekender's coil assembly's narrow cleat bevels lose a tangent when regenerated on import: keep the loop
    # tangents built at source precision in Blender.
    tspace = ((name.startswith(("SM_HR69_", "SM_Veyrholm_")) and name not in ("SM_HR69_Hull", "SM_HR69_Glass")
               and path != lod0) or name == "SM_C22Hero_HalyardCoils")
    data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
                             if tspace else unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    task.set_editor_property("options", ui)
    ASSETS.import_asset_tasks([task])
    mesh = unreal.load_asset(asset_path)
    if not mesh:
        raise RuntimeError(f"import failed: {path}")
    return mesh


# A boat's own slot materials, by slot name (the Veyrholm 69's cabin, helm and glazing: import_hr69), taken before the shared
# MI_Boat_* library while that boat is imported.
SLOT_MATERIALS = {}


# Overrides live on the two boats, so their Gallery and sailing meshes share
# the same finishes without changing any other member of the fleet. PnA =
# roughness / metallic / coat / non-skid. PnB = porosity / surface / hull / grain.
# Indices are the append-only entries in Tools/blender/boat_packs.json.
FINISHES = {
    "C22Hero": {
        "PackFit": {
            "P0A": (.22, 1, 0, 0), "P0C": (.70, .72, .74, 1),  # polished rail tubes
            "P1A": (.37, 1, 0, 0), "P1C": (.62, .64, .66, 1),  # satin castings
            "P2A": (.34, 0, 0, 0), "P2C": (.012, .016, .021, 1),
            "P3A": (.25, 0, .78, 0), "P3C": (.265, .085, .029, 1),
            "ClearCoatRoughness": .13, "GrainScale": .78,
        },
        "PackDeck": {
            "P0A": (.26, 0, .86, 0), "P1A": (.72, 0, 0, 1),
            "P2A": (.43, 0, .24, 0), "P5C": (.008, .021, .025, 1),
            "P5A": (.09, 0, 1, 0), "GrainScale": .78,
        },
    },
    "Bluebonnet": {
        # The J has no carbon fittings. Use the spare PackFit entry for
        # blackened iron, separate from rubber, painted fittings and fasteners.
        "PackFit": {"P7A": (.48, .78, 0, 0), "P7B": (0, 4, 0, 0),
                    "P7C": (.105, .116, .124, 1)},
        "PackTrim": {"P2A": (.21, 1, 0, 0), "P2C": (.69, .398, .145, 1),
                     "P3A": (.25, 0, .74, 0), "P3C": (.237, .088, .026, 1),
                     "ClearCoatRoughness": .14, "GrainScale": .84},
        "CastBronze": {"Color": (.446, .205, .069, 1), "Roughness": .30},
        "LaidTeak": {"Grain": .38, "GrainScale": .72, "Roughness": .54, "Porosity": .43,
                     "LaidCaulk": (.018, .015, .011, 1)},
    },
}
FINISH_CACHE = {}


def pane_finish(tag):
    key = (tag, "BoatGlass")
    if key not in FINISH_CACHE:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        try:
            import boat_glazing
        finally:
            sys.path.pop(0)
        parent = boat_glazing.surface()
        density = .69 if tag == "C22Hero" else .47
        FINISH_CACHE[key] = boat_glazing.glazing(
            f"/Game/Boats/{tag}/Finishes", f"MI_Boat_{tag}_Glass", parent,
            CabinDensity=density, RoofDensity=.56, GlassRoughness=.062)
    return FINISH_CACHE[key]


def boat_finish(mesh, slot):
    tag = mesh.get_path_name().split("/")[3]
    if tag in ("C22Hero", "Bluebonnet") and (slot == "BoatGlass" or
            (slot == "CabinWindow" and mesh.get_name().endswith(("_CabinPortlight", "_BronzePortlight", "_ForecastleSkylight", "_SaloonSkylight")))):
        return pane_finish(tag)
    values = FINISHES.get(tag, {}).get(slot)
    parent = f"{MATERIALS}/MI_Boat_{slot}"
    if not values:
        return unreal.load_asset(parent)
    key = (tag, slot)
    if key not in FINISH_CACHE:
        folder = f"/Game/Boats/{tag}/Finishes"
        name = f"MI_Boat_{tag}_{slot}"
        path = f"{folder}/{name}"
        lib = unreal.EditorAssetLibrary
        mi = unreal.load_asset(path) if lib.does_asset_exist(path) else ASSETS.create_asset(
            name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel = unreal.MaterialEditingLibrary
        mel.set_material_instance_parent(mi, unreal.load_asset(parent))
        for param, value in values.items():
            if isinstance(value, tuple):
                mel.set_material_instance_vector_parameter_value(mi, param, unreal.LinearColor(*value))
            else:
                mel.set_material_instance_scalar_parameter_value(mi, param, value)
        mel.update_material_instance(mi)
        lib.save_loaded_asset(mi)
        FINISH_CACHE[key] = mi
    return FINISH_CACHE[key]


def set_detail(mesh, nanite):
    ns = mesh.get_editor_property("nanite_settings")
    ns.set_editor_property("enabled", nanite)
    # Auto reduces the boom to 1.4k triangles and the complete cabin to 13k. Keep their seams and fittings legible in the
    # fallback and ray-tracing meshes. With a LOD0 from Tools/blender/hr69_fallback_lods.py and the full mesh as the
    # hi-res source (scripts/import_hr69_hires.py) the fallback is that LOD0 and these targets no longer apply.
    # (The swim platform's .47 and the bow roller's .38 are now their Blender LOD0s' shares.)
    fraction = {"SM_HR69_Boom": 1.0, "SM_HR69_Interior": 0.067, "SM_HR69_Cockpit": 0.248,
                "SM_HR69_SwimPlatform": .47, "SM_Veyrholm_BowRollerAndAnchor": .38,
                "SM_Veyrholm_MastWinchesAndHalyardOrganisers": .525}.get(mesh.get_name())
    if nanite and fraction:
        ns.set_editor_property("fallback_target", unreal.NaniteFallbackTarget.PERCENT_TRIANGLES)
        ns.set_editor_property("fallback_percent_triangles", fraction)
    mesh.set_editor_property("nanite_settings", ns)


def setup(mesh, nanite, slot_map, sockets, deck=None):
    set_detail(mesh, nanite)
    for index, m in enumerate(mesh.get_editor_property("static_materials")):
        slot = str(m.get_editor_property("material_slot_name")).split(".")[0]
        slot = slot_map.get(slot, slot)
        mi = (deck if deck and slot == "PackDeck" else None) or SLOT_MATERIALS.get(slot) or boat_finish(mesh, slot)
        if not mi:
            raise RuntimeError(f"No boat material for slot {slot}")
        mesh.set_material(index, mi)
    for m in mesh.get_editor_property("static_materials"):
        own = {mi.get_name() for mi in SLOT_MATERIALS.values()} | ({deck.get_name()} if deck else set())
        if "MI_Boat_" not in m.get_editor_property("material_interface").get_name() and m.get_editor_property("material_interface").get_name() not in own:
            raise RuntimeError(f"{mesh.get_name()}: slot {m.get_editor_property('material_slot_name')} kept {m.get_editor_property('material_interface').get_name()}")
    for name, loc in sockets.items():
        sock = unreal.StaticMeshSocket(mesh)
        sock.set_editor_property("socket_name", name)
        sock.set_editor_property("relative_location", unreal.Vector(*loc))
        mesh.add_socket(sock)
    unreal.EditorAssetLibrary.save_loaded_asset(mesh)


def add_lods(mesh, nanite):
    """The prologue's maxi: her Nanite fallback (what draws where Nanite is off, and for ray tracing) at 6% of the
    triangles, about 10k for the hull. The rest are small (the mast, not Nanite since it bends in its material, is 1k
    triangles). A classic LOD chain needs the editor's static mesh subsystem, which a commandlet does not have."""
    if nanite:
        ns = mesh.get_editor_property("nanite_settings")
        # (The target too: left on Auto, the engine falls back by relative error and ignores the percentage, 22k
        # triangles for the hull instead of 1.5k.)
        ns.set_editor_property("fallback_target", unreal.NaniteFallbackTarget.PERCENT_TRIANGLES)
        fraction = 0.06
        if mesh.get_name().startswith(("SM_C22Hero_", "SM_Bluebonnet_")):
            # The original 6% squashed pins and wheel spokes on small parts.
            # Budget each source independently, leaving room for the reducer.
            fraction = min(1.0, 36500.0 / max(1, mesh.get_num_triangles(0)))
        ns.set_editor_property("fallback_percent_triangles", fraction)
        mesh.set_editor_property("nanite_settings", ns)


def import_boat(tag, dest, lods=False, berthed=True, nanite_mast=False, mast_slot="MastAluminium", deck=None):
    """nanite_mast: a mast whose bend the game holds at zero (Bluebonnet's: her standing rigging is in the mast's part, 95k
    triangles, past the 40k a non-Nanite part may have: docs/boat-fidelity-0). M_BoatMast is used_with_nanite.
    mast_slot: the bending material the mast's spar slot (Aluminium) takes (the rebuilt Hobie 16's black spar: CarbonMast)."""
    meta = json.load(open(os.path.join(MODELS, f"{tag}_sockets.json")))
    parts = [("Hull", True), ("Mast", nanite_mast), ("Boom", True), ("Rudder", True)]
    if tag == "HR69":
        parts.extend((part, False) for part in ("Traveler", "SheetBlock", "ReturnBlock"))
    for part, nanite in parts:
        name = f"SM_{tag}_{part}"
        mesh = import_fbx(os.path.join(MODELS, name + ".fbx"), dest, name)
        origin = meta["origins"][name]
        sockets = {s: [p[0] - origin[0], p[1] - origin[1], p[2] - origin[2]] for s, p in meta["sockets"].items() if meta["owner"][s] == name}
        if lods:
            add_lods(mesh, nanite)
        slots = {"Aluminium": mast_slot} if part == "Mast" else {}
        if tag == "HR69" and part == "Mast":
            # Only paint the extrusion. Use the metallic and dark bending
            # finishes on bare terminals and the spreader isolators.
            slots.update(Stainless="MastAluminium", BlackPlastic="CarbonMast")
        setup(mesh, nanite, slots, sockets, deck if part == "Hull" else None)
        b = mesh.get_bounding_box()
        unreal.log(f"Imported {name}: {len(sockets)} sockets, Nanite {nanite}, bounds {b.min} .. {b.max}")
    # #618: a stowed tiller extension of its own (the Sunfish's: build_fleet.py), shown by the game only while stowed. Only
    # when this build made one (its origin in the sockets json), never from a stale FBX left in Artifacts/models.
    ext = f"SM_{tag}_TillerExt"
    if ext in meta["origins"]:
        mesh = import_fbx(os.path.join(MODELS, ext + ".fbx"), dest, ext)
        setup(mesh, True, {}, {})
        unreal.log(f"Imported {ext}")
    # J-Class 14: a wheel of its own (Bluebonnet's: export_game.py), turned by the game with the rudder about the hull's
    # WheelHub/WheelAxis sockets, with its WheelRim socket for the helm's hands. As the extension: only when this build made one.
    wheel = f"SM_{tag}_Wheel"
    if wheel in meta["origins"]:
        mesh = import_fbx(os.path.join(MODELS, wheel + ".fbx"), dest, wheel)
        origin = meta["origins"][wheel]
        sockets = {s: [p[0] - origin[0], p[1] - origin[1], p[2] - origin[2]] for s, p in meta["sockets"].items() if meta["owner"][s] == wheel}
        if lods:
            add_lods(mesh, True)
        setup(mesh, True, {}, sockets)
        unreal.log(f"Imported {wheel}: {len(sockets)} sockets")
    # Catalina 22 rebuild (docs/c22-12): the cabin below as a part of its own (Nanite, same pivot as the hull), drawn by the
    # game on the player's boat only. Only when this build made one (its origin in the sockets json).
    # And her moving appendages (docs/c22-13): the swing keel about the hull's KeelPin and the rudder's blade about the
    # head's RudderBolt, each with the sockets it owns.
    # Hobie 16 rebuild (docs/hobie16-11): her tiller crossbar, which the game keeps on both rudders' arms, and the traveller
    # car it slides along the track, each about its own origin.
    for part in (f"SM_{tag}_Interior", f"SM_{tag}_Keel", f"SM_{tag}_RudderBlade", f"SM_{tag}_TillerBar", f"SM_{tag}_Car"):
        if part not in meta["origins"]:
            continue
        mesh = import_fbx(os.path.join(MODELS, part + ".fbx"), dest, part)
        origin = meta["origins"][part]
        sockets = {s: [p[0] - origin[0], p[1] - origin[1], p[2] - origin[2]] for s, p in meta["sockets"].items() if meta["owner"][s] == part}
        nanite = part != "SM_C22Hero_Car"
        if lods:
            add_lods(mesh, nanite)
        setup(mesh, nanite, {}, sockets)
        unreal.log(f"Imported {part}: {len(sockets)} sockets")
    glass = f"SM_{tag}_Glass"
    if tag in ("C22Hero", "Bluebonnet") and glass in meta["origins"]:
        pane = import_fbx(os.path.join(MODELS, glass + ".fbx"), dest, glass)
        setup(pane, False, {}, {})
        unreal.log(f"Imported {glass}: {pane.get_num_triangles(0)} triangles")
    # Walking (docs/ship-walk/): a deck below in Decks/ (Bluebonnet's cabins, SM_Bluebonnet_Below), in the body frame like
    # the hull, streamed in by the game only when you go below. Only those this build lists under "decks".
    for part in meta.get("decks", []):
        mesh = import_fbx(os.path.join(MODELS, part + ".fbx"), f"{dest}/Decks", part)
        if lods:
            add_lods(mesh, True)
        setup(mesh, True, {}, {})
        unreal.log(f"Imported {dest}/Decks/{part}")
    for category, parts in meta.get("gallery", {}).items():
        for part in parts:
            folder = f"{dest}/Details/{category}"
            mesh = import_fbx(os.path.join(MODELS, part + ".fbx"), folder, part)
            if mesh.get_num_triangles(0) > 40000:
                add_lods(mesh, True)
                setup(mesh, True, {}, {})
            else:
                setup(mesh, False, {}, {})
            unreal.log(f"Imported {folder}/{part}")
    json.dump(meta["origins"], open(os.path.join(MODELS, f"{tag}_origins.json"), "w"))
    if berthed:
        import_berthed(tag, dest)


def import_sail_samples():
    """Showroom panels exported by build_sail_samples.py. Mirror LayoutFor without race markings."""
    root = os.path.join(MODELS, "sails")
    mel = unreal.MaterialEditingLibrary
    with open(os.path.join(root, "sail_samples.json")) as f:
        samples = json.load(f)
    instances = {}
    for name, data in samples.items():
        boat = data["boat"]
        dest = f"/Game/Boats/{boat}/Details/Sails"
        mesh = import_fbx(os.path.join(root, name + ".fbx"), dest, name)
        main = data["sail"] == "SailMain"
        cotton = boat == "Bluebonnet"
        kind = "Main" if main else "Jib"
        key = f"MI_{boat}_Sample{kind}"
        if key not in instances:
            path = f"{dest}/{key}"
            mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else ASSETS.create_asset(
                key, dest, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            mel.set_material_instance_parent(mi, unreal.load_asset("/Game/Materials/MI_Sail_" + kind))
            params = dict(Layout=0, PanelWidth=.42545 if cotton else .9, LeechLean=data["lean"],
                          Cut=2 if cotton else 1, Cloth=int(cotton), Roughness=.72 if cotton else .5,
                          Battens=int(main), BattenCount=(4 if cotton else 3) if main else 0,
                          FullBattens=0, Detail=1, Marks=0, Height=data["height"], Window=int(not main and not cotton))
            for pin, value in params.items():
                mel.set_material_instance_scalar_parameter_value(mi, pin, float(value))
            color = (.621, .562, .426) if cotton else (.70, .68, .63)
            mel.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(*color, 1))
            if cotton:
                for suffix in ("N", "M"):
                    tex = unreal.load_asset("/Game/Boats/Detail/T_JClass_Cotton_" + suffix)
                    mel.set_material_instance_texture_parameter_value(mi, "Cloth" + suffix, tex)
            mel.update_material_instance(mi)
            unreal.EditorAssetLibrary.save_loaded_asset(mi)
            instances[key] = mi
        # The J's UVs reach 43 metres. Half precision loses the seam stitches.
        if not unreal.WorldKitLibrary.set_full_precision_texcoords(mesh):
            raise RuntimeError(f"Cannot set full precision on {name}")
        mesh.set_material(0, instances[key])
        unreal.EditorAssetLibrary.save_loaded_asset(mesh)
        unreal.log(f"Sail sample: {name}")


def import_parts(tag, dest):
    """Moth slice 9 (docs/moth-13): a boat whose export lists its own parts (Tools/shipkit/moth/export_game_moth.py, as
    game_moth.json says): each part with its Nanite flag, its slot map and the sockets it owns (relative to its pivot), and
    its far-off copy beside it as SM_<Tag>_<Part>_Light (not Nanite, the same sockets). The screen size each copy takes
    over at is the export's "light" table, written beside the origins as Artifacts/models/<Tag>_light.json."""
    meta = json.load(open(os.path.join(MODELS, f"{tag}_sockets.json")))
    for name, part in meta["parts"].items():
        origin = meta["origins"][name]
        sockets = {s: [p[0] - origin[0], p[1] - origin[1], p[2] - origin[2]] for s, p in meta["sockets"].items() if meta["owner"][s] == name}
        mesh = import_fbx(os.path.join(MODELS, name + ".fbx"), dest, name)
        if part["nanite"]:
            add_lods(mesh, True)
        setup(mesh, part["nanite"], part.get("slot_map", {}), sockets)
        b = mesh.get_bounding_box()
        unreal.log(f"Imported {name}: {len(sockets)} sockets, Nanite {part['nanite']}, bounds {b.min} .. {b.max}")
        light = meta["light"][name]["mesh"]
        mesh = import_fbx(os.path.join(MODELS, light + ".fbx"), dest, light)
        setup(mesh, False, part.get("slot_map", {}), sockets)
        unreal.log(f"Imported {light}: switch at screen size {meta['light'][name]['screen_size']}")
    json.dump(meta["origins"], open(os.path.join(MODELS, f"{tag}_origins.json"), "w"))
    json.dump(meta["light"], open(os.path.join(MODELS, f"{tag}_light.json"), "w"), indent=1)


def upholstery_sources(mat, x, y):
    """Shared canvas resources for packed yacht materials, including Gallery parts."""
    maps = {}
    for i, (key, suffix, sampler) in enumerate((
            ("ClothN", "N", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL),
            ("ClothM", "M", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS))):
        name = f"/Game/Boats/Detail/T_Detail_Canvas_{suffix}"
        tex = unreal.load_asset(name)
        if not tex:
            raise RuntimeError(f"Missing {name}. Run scripts/import_boat_detail.py before importing upholstery.")
        obj = unreal.MaterialEditingLibrary.create_material_expression(mat, unreal.MaterialExpressionTextureObject, x, y+i*190)
        obj.set_editor_property("texture", tex)
        obj.set_editor_property("sampler_type", sampler)
        maps[key] = obj
    return maps


def yacht_surface(dest, finish, palette, wood, faces=None):
    """Build a packed finish for the cabin or the cockpit and its instrument faces."""
    mel = unreal.MaterialEditingLibrary
    name = "M_HR69" + finish
    path = f"{dest}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:
        mat = ASSETS.create_asset(name, dest, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_nanite", True)

    def node(kind, x, y, **props):
        expr = mel.create_material_expression(mat, kind, x, y)
        for prop, value in props.items():
            expr.set_editor_property(prop, value)
        return expr

    def link(src, out, target, pin):
        if not mel.connect_material_expressions(src, out, target, pin):
            raise RuntimeError(f"{finish} material connection failed from {out} to {pin}")

    art = os.path.join(REPO, "Tools", "blender")
    with open(os.path.join(art, f"hr69_{finish.lower()}.hlsl")) as source, open(os.path.join(art, "upholstery.hlsl")) as cloth:
        code = source.read().replace('#include "upholstery.hlsl"', cloth.read())
    shader = node(unreal.MaterialExpressionCustom, -600, 0, code=code,
                  output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    sources = {"SurfaceUV": node(unreal.MaterialExpressionTextureCoordinate, -980, -400),
               "PackUV": node(unreal.MaterialExpressionTextureCoordinate, -980, -270, coordinate_index=1),
               "LP": node(unreal.MaterialExpressionLocalPosition, -980, -140)}
    for i, (key, (colour, roughness)) in enumerate(palette.items()):
        sources[key] = node(unreal.MaterialExpressionVectorParameter, -980, i*134,
                            parameter_name=key, default_value=unreal.LinearColor(*colour, roughness))
    sources.update(upholstery_sources(mat, -1550, -400))
    sources["Wood"] = node(unreal.MaterialExpressionTextureObject, -1300, -400, texture=wood,
                           sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    if faces:
        sources["DeckWet"] = node(unreal.MaterialExpressionCollectionParameter, -1300, -550,
                                  collection=unreal.load_asset("/Game/Boats/MPC_Boat"), parameter_name="DeckWet")
        sources["Faces"] = node(unreal.MaterialExpressionTextureObject, -980, 1100, texture=faces)
        # Gallery preview values. The player overrides these from the boat telemetry.
        sources["Telemetry"] = node(unreal.MaterialExpressionVectorParameter, -980, 1270,
                                    parameter_name="Telemetry", default_value=unreal.LinearColor(287, 8.4, 14.7, -38))
    inputs = []
    for key in sources:
        arg = unreal.CustomInput()
        arg.set_editor_property("input_name", key)
        inputs.append(arg)
    shader.set_editor_property("inputs", inputs)
    outputs = []
    pins = {"NormalOut": "Normal", "Glow": "Emissive Color", "Rough": "Roughness", "Fuzz": "Fuzz Amount"}
    if faces:
        pins["F0Out"] = "F0"
    for key in pins:
        out = unreal.CustomOutput()
        out.set_editor_property("output_name", key)
        out.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1 if key in ("Rough", "Fuzz")
                                else unreal.CustomMaterialOutputType.CMOT_FLOAT3)
        outputs.append(out)
    shader.set_editor_property("additional_outputs", outputs)
    for key, expr in sources.items():
        link(expr, "RGBA" if key in palette or key == "Telemetry" else "", shader, key)
    slab = node(unreal.MaterialExpressionSubstrateSlabBSDF, -250, 0)
    link(shader, "", slab, "Diffuse Albedo")
    link(shader, "", slab, "Fuzz Color")
    for out, pin in pins.items():
        link(shader, out, slab, pin)
    mel.connect_material_property(slab, "", unreal.MaterialProperty.MP_FRONT_MATERIAL)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return path


def yacht_wood(dest):
    """Linear veneer masks. Red is grain, green is pore depth, blue is signed slope biased by .5."""
    textures = []
    for name in ("T_VeyrholmOak", "T_VeyrholmTeak"):
        task = unreal.AssetImportTask()
        task.filename = os.path.join(REPO, "Tools", "blender", name + ".png")
        task.destination_path = dest
        task.automated = task.replace_existing = True
        ASSETS.import_asset_tasks([task])
        tex = unreal.load_asset(f"{dest}/{name}")
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_VEHICLE)
        unreal.EditorAssetLibrary.save_loaded_asset(tex)
        textures.append(tex)
    return textures


def yacht_deck(dest, teak):
    # Preserve the shared PackDeck slots, livery, age and rain response.
    name = "MI_Boat_HR69Deck"
    path = f"{dest}/{name}"
    mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else ASSETS.create_asset(
        name, dest, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel = unreal.MaterialEditingLibrary
    mel.set_material_instance_parent(mi, unreal.load_asset(f"{MATERIALS}/MI_Boat_PackDeck"))
    with open(os.path.join(REPO, "Tools", "blender", "boat_packs.json")) as source:
        pin = "P" + str(json.load(source)["PackDeck"].index("Teak"))
    mel.set_material_instance_vector_parameter_value(mi, pin+"C", unreal.LinearColor(.44, .29, .165, 1))
    mel.set_material_instance_vector_parameter_value(mi, pin+"A", unreal.LinearColor(.586, 0, 0, 0))
    mel.set_material_instance_vector_parameter_value(mi, pin+"B", unreal.LinearColor(.63, 21, 0, 0))
    mel.set_material_instance_texture_parameter_value(mi, "TeakSheet", teak)
    mel.update_material_instance(mi)
    if mel.get_material_instance_texture_parameter_value(mi, "TeakSheet") != teak:
        raise RuntimeError("Build the updated M_BoatPacked shader before importing the yacht")
    unreal.EditorAssetLibrary.save_loaded_asset(mi)
    return mi


def sail_sample(mesh, entry):
    """A cut from the simulated sail. Safe to import in a headless commandlet."""
    main = entry["sail"] == "SailMain"
    kind = "Main" if main else "Jib"
    folder = "/Game/Boats/Veyrholm69"
    name = "MI_VeyrholmSail" + kind
    path = f"{folder}/{name}"
    mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else ASSETS.create_asset(
        name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel = unreal.MaterialEditingLibrary
    mel.set_material_instance_parent(mi, unreal.load_asset("/Game/Materials/MI_Sail_" + kind))
    # Mirror SailboatPawn::LayoutFor on the showroom mesh. No race numbers on the samples.
    for pin, value in dict(Layout=6, PanelWidth=1.86, Battens=1, BattenCount=6 if main else 4,
                           FullBattens=int(main), Detail=1, Pennant=1, Marks=0, Height=entry["height"]).items():
        mel.set_material_instance_scalar_parameter_value(mi, pin, float(value))
    mel.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(.70, .68, .63, 1))
    mel.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi)
    mesh.set_material(0, mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mesh)


def import_hr69():
    """The yacht uses packed cabin finishes and the shared glazing shader."""
    dest = "/Game/Boats/HR69"
    oak, teak = yacht_wood(dest)
    deck = yacht_deck(dest, teak)
    mel = unreal.MaterialEditingLibrary

    def material(name, parent):
        path = f"{dest}/{name}"
        mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else ASSETS.create_asset(
            name, dest, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        mel.set_material_instance_parent(mi, unreal.load_asset(parent))
        return mi

    with open(os.path.join(REPO, "Tools", "blender", "hr69_cabin.json")) as source:
        cabin = material("MI_HR69Cabin", yacht_surface(dest, "Cabin", json.load(source), oak))
    art = os.path.join(REPO, "Tools", "blender")
    task = unreal.AssetImportTask()
    task.filename = os.path.join(art, "T_VeyrholmHelm.png")
    task.destination_path = dest
    task.automated = task.replace_existing = task.save = True
    ASSETS.import_asset_tasks([task])
    faces = unreal.load_asset(f"{dest}/T_VeyrholmHelm")
    if not faces:
        raise RuntimeError("Missing helm artwork")
    with open(os.path.join(art, "hr69_helm.json")) as source:
        helm = material("MI_HR69Helm", yacht_surface(dest, "Helm", json.load(source), teak, faces))
    # Keep the single wheel draw. The rim uses the rope entry in the mesh,
    # with a dedicated suede response (Surface 20) and a polished stainless hub.
    wheel = material("MI_HR69Wheel", f"{MATERIALS}/MI_Boat_PackFit")
    with open(os.path.join(art, "boat_packs.json")) as source:
        entries = json.load(source)["PackFit"]
    for slot, pin, value in (("Rope", "C", (.402, .253, .129, 1)),
                             ("Rope", "A", (.76, 0, 0, 0)),
                             ("Rope", "B", (.48, 20, 0, 0)),
                             ("Stainless", "A", (.24, 1, 0, 0))):
        mel.set_material_instance_vector_parameter_value(wheel, f"P{entries.index(slot)}{pin}", unreal.LinearColor(*value))
    glass = runpy.run_path(os.path.join(REPO, "scripts", "boat_glazing.py"))["yacht"]()
    for mi in (cabin, glass, helm, wheel):
        mel.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mi)
    SLOT_MATERIALS.clear()
    SLOT_MATERIALS.update({"Glazing": glass, "HR69Cabin": cabin, "HR69Helm": helm})
    try:
        import_boat("HR69", dest, berthed=False, deck=deck)
    finally:
        SLOT_MATERIALS.clear()
    for part, nanite in (("Interior", True), ("Wheel", False)):
        mesh = unreal.load_asset(f"{dest}/SM_HR69_{part}")
        set_detail(mesh, nanite)
        if part == "Wheel":
            # Tint the braided grip locally, preserving the fleet pack and the single wheel draw.
            for i, slot in enumerate(mesh.get_editor_property("static_materials")):
                if str(slot.get_editor_property("material_slot_name")).split(".")[0] == "PackFit":
                    mesh.set_material(i, wheel)
        unreal.EditorAssetLibrary.save_loaded_asset(mesh)

    def component(name, folder, nanite, entry=None):
        mesh = import_fbx(os.path.join(MODELS, name + ".fbx"), folder, name)
        set_detail(mesh, nanite)
        if entry and "sail" in entry:
            sail_sample(mesh, entry)
            return
        overrides = {"PackDeck": deck, "Glazing": glass, "HR69Cabin": cabin, "HR69Helm": helm}
        for i, slot in enumerate(mesh.get_editor_property("static_materials")):
            key = str(slot.get_editor_property("material_slot_name")).split(".")[0]
            mi = overrides.get(key) or unreal.load_asset(f"{MATERIALS}/MI_Boat_{key}")
            if not mi:
                raise RuntimeError(f"No HR 69 material for {key}")
            mesh.set_material(i, mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mesh)
        unreal.log(f"Imported {name}")

    for part in ("Glass", "Cockpit", "Transom", "SwimPlatform"):
        component("SM_HR69_" + part, dest, part in ("Cockpit", "SwimPlatform"))
    # The gallery discovers these in the asset registry. Only import the current
    # export's manifest, never unrelated or stale FBXs in the shared models dir.
    with open(os.path.join(MODELS, "HR69_gallery.json")) as source:
        for name, entry in json.load(source).items():
            group = entry["folder"]
            if not name.startswith("SM_Veyrholm_") or group not in ("Deck", "Cabin"):
                raise ValueError("Unrecognised gallery component: " + name)
            component(name, "/Game/Boats/Veyrholm69/" + group, entry["triangles"] > 40000, entry)


def import_berthed(tag, dest):
    """Visual V7: the boat as she lies in her slip (Tools/blender/build_berthed.py), for the marina's neighbours; Graphics G6:
    and its variants SM_<tag>_Berthed_<v>."""
    for v in range(0, 8):
        name = f"SM_{tag}_Berthed" + (f"_{v}" if v else "")
        berthed = os.path.join(MODELS, name + ".fbx")
        if os.path.exists(berthed):
            mesh = import_fbx(berthed, dest, name)
            setup(mesh, True, {}, {})
            unreal.log(f"Imported {name}")


def import_crew():
    """SK_Sailor (Tools/blender/build_crew.py): a skeletal mesh posed by the game; the MI_Boat_Crew* materials by slot."""
    dest, name = "/Game/Crew", "SK_Sailor"
    for asset in (f"{dest}/{name}", f"{dest}/{name}_Skeleton", f"{dest}/{name}_PhysicsAsset"):
        if unreal.EditorAssetLibrary.does_asset_exist(asset):
            unreal.EditorAssetLibrary.delete_asset(asset)
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", True)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("import_animations", False)
    ui.set_editor_property("create_physics_asset", False)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", os.path.join(MODELS, name + ".fbx"))
    task.set_editor_property("destination_path", dest)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("options", ui)
    ASSETS.import_asset_tasks([task])
    mesh = unreal.load_asset(f"{dest}/{name}")
    if not mesh:
        raise RuntimeError("crew import failed")
    mats = mesh.get_editor_property("materials")
    for m in mats:
        slot = str(m.get_editor_property("material_slot_name")).split(".")[0]
        mi = unreal.load_asset(f"{MATERIALS}/MI_Boat_Crew{slot}")
        if not mi:
            raise RuntimeError(f"No crew material for slot {slot}")
        m.set_editor_property("material_interface", mi)
    mesh.set_editor_property("materials", mats)
    unreal.EditorAssetLibrary.save_loaded_asset(mesh)
    skel = mesh.get_editor_property("skeleton")
    if skel:
        unreal.EditorAssetLibrary.save_loaded_asset(skel)
    unreal.log(f"Imported {name}: {len(mats)} materials, skeleton {skel.get_name() if skel else None}")


def import_gear():
    """Visual V7: the MetaHuman crew's life jacket and cap (Tools/blender/build_crew_gear.py), not Nanite (small, posed)."""
    for name in ("SM_CrewPFD", "SM_CrewCap"):
        path = os.path.join(MODELS, name + ".fbx")
        if os.path.exists(path):
            mesh = import_fbx(path, "/Game/Crew/Gear", name)
            setup(mesh, False, {"PFD": "CrewPFD", "Straps": "CrewStraps", "Buckle": "CrewBuckle", "Reflective": "CrewReflective", "Piping": "CrewPiping", "Cap": "CrewCap", "CapUnder": "CrewCapUnder"}, {})
            # Graphics G3: the shell and the cap's cloth in the crew fabric (scanned weave), where it has been built.
            for index, m in enumerate(mesh.get_editor_property("static_materials")):
                slot = str(m.get_editor_property("material_slot_name")).split(".")[0]
                cloth = {"PFD": "MI_Crew_PFDShell", "Cap": "MI_Crew_CapCloth"}.get(slot)
                if cloth and unreal.EditorAssetLibrary.does_asset_exist(f"/Game/Crew/Fabric/{cloth}"):
                    mesh.set_material(index, unreal.load_asset(f"/Game/Crew/Fabric/{cloth}"))
            unreal.EditorAssetLibrary.save_loaded_asset(mesh)
            unreal.log(f"Imported {name}")


import sys
# Fleet models in Tools/blender/build_fleet.py. HR69 also needs its own glass and cabin.
FLEET = ("Sunfish", "ILCA7", "Catalina22", "Catalina30", "Hobie16", "Corsair880", "Lagoon42")
only_fleet = "fleet" in sys.argv
if "sailsamples" in sys.argv:
    import_sail_samples()
    unreal.log("Import done")
elif "hr69" in sys.argv:
    # The Veyrholm 69 (Tools/blender/hr69.py through build_fleet.py): her parts, cabin and glazing.
    import_hr69()
    unreal.log("Import done")
    if sys.platform != "win32":
        os._exit(0)
elif "moored" in sys.argv:
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from marina_canvas import build_canvas
    build_canvas(MATERIALS)
    # Separate from the player's standard berthed meshes and from non-participating lakes.
    folder = os.path.join(REPO, "Artifacts", "moored")
    for tag in ("J22", "Catalina22", "Catalina30"):
        parts = ["Moored"] + [f"Moored_{i}" for i in range(1, 6)] + ["Fender", "FenderBlue"]
        if tag != "Catalina30":
            parts.append("Hitches")
        for part in parts:
            name = f"SM_{tag}_{part}"
            path = os.path.join(folder, name + ".fbx")
            if not os.path.isfile(path):
                raise FileNotFoundError(path)
            mesh = import_fbx(path, f"/Game/Boats/{tag}", name)
            slots = {"PackCanvas": "MarinaCanvas"} if part.startswith("Moored") else {}
            setup(mesh, True, slots, {})
            unreal.log(f"Imported {name}")
    unreal.WorldKitLibrary.finish_mesh_builds()
    unreal.log("Moored fleet complete")
    if sys.platform != "win32":
        os._exit(0)
elif "fittings" in sys.argv:
    # Only explicitly requested assets. A hull refresh preserves the other moving parts.
    folder = os.path.join(REPO, "Artifacts", "refit12")
    for tag in sys.argv[sys.argv.index("fittings")+1:]:
        if tag.startswith("hull="):
            tag = tag.split("=")[1]
            assert tag in FLEET
            name = f"SM_{tag}_Hull"
            meta = json.load(open(os.path.join(folder, f"{tag}_sockets.json")))
            origin = meta["origins"][name]
            sockets = {s: [p[i] - origin[i] for i in range(3)] for s, p in meta["sockets"].items() if meta["owner"][s] == name}
            assert sockets
            dest = f"/Game/Boats/{tag}"
        else:
            name, sockets, dest = f"SM_{tag}_Fittings", {}, "/Game/Boats/Detail/Fittings"
        path = os.path.join(folder, name + ".fbx")
        if not os.path.isfile(path):
            raise FileNotFoundError(path)
        mesh = import_fbx(path, dest, name)
        setup(mesh, True, {}, sockets)
        unreal.log(f"Refit imported {name} with {len(sockets)} sockets, bounds {mesh.get_bounding_box()}")
elif "c22hero" in sys.argv:
    # The Catalina 22 rebuild (Tools/shipkit/catalina22: build_c22.py, then export_game_c22.py; scripts/make-c22-hero.sh):
    # the player's Catalina 22 (ASailboatPawn::ModelMeshesFor), beside the fleet model, which AI boats keep. Nanite with a
    # fallback under it (her hull is about 250k triangles), no berthed dress (the marina keeps the fleet's).
    import_boat("C22Hero", "/Game/Boats/C22Hero", lods=True, berthed=False)
    unreal.log("Import done")
    if sys.platform != "win32":  # see below: on Windows let -run=pythonscript return
        os._exit(0)
elif "moth" in sys.argv:
    # Moth slice 9 (docs/moth-13): the hydrofoil moth (Tools/shipkit/moth: build_moth.py, light_moth.py, then
    # export_game_moth.py; scripts/make-moth.sh), in the parts game_moth.json lists, each with its far-off copy.
    import_parts("Moth", "/Game/Boats/Moth")
    unreal.log("Import done")
    if sys.platform != "win32":  # see below: on Windows let -run=pythonscript return
        os._exit(0)
elif "hobie16hero" in sys.argv:
    # The Hobie 16 rebuild (Tools/shipkit/hobie16: build_hobie16.py, then export_game_hobie16.py; scripts/make-hobie16-hero.sh):
    # every Hobie 16 once imported (ASailboatPawn::UseHobie16Hero), the fleet model standing in until then. Nanite with a
    # fallback under it, no berthed dress (she is a beach cat), and her black spar bends as CarbonMast.
    import_boat("Hobie16Hero", "/Game/Boats/Hobie16Hero", lods=True, berthed=False, mast_slot="CarbonMast")
    unreal.log("Import done")
    if sys.platform != "win32":  # see below: on Windows let -run=pythonscript return
        os._exit(0)
elif "maxi" in sys.argv:
    # The prologue's maxi (Tools/boats/maxi/build_maxi.py): Nanite with LODs under it, no berthed dress.
    import_boat("Maxi", "/Game/Boats/Maxi", lods=True)
    unreal.log("Import done")
elif "bluebonnet" in sys.argv:
    # J-Class 14: Bluebonnet, our 1937 J (Tools/shipkit/jclass: build_jclass.py, then export_game.py), as the maxi.
    import_boat("Bluebonnet", "/Game/Boats/Bluebonnet", lods=True, berthed=False, nanite_mast=True)
    unreal.log("Import done")
elif "dress" in sys.argv or "gearonly" in sys.argv or "j22only" in sys.argv:
    # Graphics G6: `-- dress` imports only the berthed dresses of the keelboats, `-- gearonly` only the crew's gear.
    if "dress" in sys.argv:
        for tag in ("J22", "Catalina22", "Catalina30"):
            import_berthed(tag, f"/Game/Boats/{tag}")
    if "gearonly" in sys.argv:
        import_gear()
    if "j22only" in sys.argv:
        import_boat("J22", "/Game/Boats/J22")
    unreal.log("Import done")
    if sys.platform != "win32":  # on Windows os._exit crashes the editor on the way out and leaves it hung (docs/windows)
        os._exit(0)
else:
    if not only_fleet or "berthed" in sys.argv:
        import_boat("J22", "/Game/Boats/J22")
        import_crew()
    if not only_fleet or "gear" in sys.argv:
        import_gear()
    # `only=<Tag>,<Tag>` (make-boat-models.ps1 -Fleet): just those classes. Without it every class with an FBX in
    # Artifacts/models was imported, so a narrowed rebuild re-imported the others from whatever stale FBX was left there.
    only = next((a.split("=", 1)[1].split(",") for a in sys.argv if a.startswith("only=")), None)
    for tag in FLEET:
        if only is not None and tag not in only:
            continue
        if os.path.exists(os.path.join(MODELS, f"{tag}_sockets.json")):
            # A narrowed import leaves the berthed dresses alone unless asked (`berthed`): make-boat-models -Fleet rebuilds the
            # sailing model only, and the dresses' FBXs in Artifacts/models can be from an older build (pc/import-boats-only).
            import_boat(tag, f"/Game/Boats/{tag}", berthed=only is None or "berthed" in sys.argv)
    if os.path.exists(os.path.join(MODELS, "HR69_sockets.json")) and (only is None or "HR69" in only):
        import_hr69()
    if not only_fleet and os.path.exists(os.path.join(MODELS, "Maxi_sockets.json")):   # `fleet` is the seven; `maxi` imports her
        import_boat("Maxi", "/Game/Boats/Maxi", lods=True)
    if not only_fleet and os.path.exists(os.path.join(MODELS, "Bluebonnet_sockets.json")):   # `bluebonnet` imports only her
        import_boat("Bluebonnet", "/Game/Boats/Bluebonnet", lods=True, berthed=False, nanite_mast=True)
    unreal.log("Import done")
    if sys.platform != "win32":  # see above: on Windows let -run=pythonscript return
        os._exit(0)

"""Export only fixed geometry to Artifacts for bake_fleet_visibility.py.
Run as an Unreal Python commandlet against the imported game models.
"""
import math
from pathlib import Path

import unreal


OUT = Path(__file__).resolve().parents[1] / "Artifacts" / "fleet-visibility"
HULLS = ("Sunfish", "ILCA7", "C22Hero", "Catalina30", "Hobie16Hero", "Corsair880", "Lagoon42",
         "Maxi", "Bluebonnet", "Moth", "Catalina22", "Hobie16", "J22")
# The frigate's outer deck and its fixed fittings are separate assets in the same frame.
SPAR_DECK = ("SparDeck", "Binnacle", "WheelStandards", "Companion", "Capstan", "Hatches",
             "Skylights", "PinRails", "BreastRails", "Belfry", "BulwarkIn", "BulwarkTop", "Knightheads")


def export(tag, name):
    mesh = unreal.load_asset("/Game/Boats/" + name)
    if not mesh:
        raise RuntimeError(name)
    folder = OUT / tag
    folder.mkdir(parents=True, exist_ok=True)
    task = unreal.AssetExportTask()
    task.object = mesh
    task.filename = str(folder / (mesh.get_name() + ".fbx"))
    task.automated = True
    task.replace_identical = True
    task.prompt = False
    opts = unreal.FbxExportOption()
    opts.level_of_detail = False
    opts.collision = False
    task.options = opts
    if not unreal.Exporter.run_asset_export_task(task):
        raise RuntimeError(task.filename)
    if name.endswith(("_Hull", "_SparDeck")):
        # Exported LODs can omit outlying vertices (notably the Maxi).
        # Match FleetDeck.h using the bounds of the actual runtime mesh.
        box = mesh.get_bounding_box()
        span = math.ceil(max(-2 * box.min.x, 2 * box.max.x, -4 * box.min.y, 4 * box.max.y) / 100.0 + 0.2)
        (folder / "span_m.txt").write_text(str(span))
        unreal.log(f"Fleet visibility: {mesh.get_name()} {span} m")


for tag in HULLS:
    export(tag, f"{tag}/SM_{tag}_Hull")
export("Corsair880", "Detail/Fittings/SM_Corsair880_Fittings")
for part in SPAR_DECK:
    export("Frigate", f"Frigate/Outside/SM_Frigate_{part}")

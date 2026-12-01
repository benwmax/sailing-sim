"""The Lagoon 42's wear views (docs/lagoon42-11): a built lagoon42.blend dressed by weathering_lagoon42.py and rendered
at each of the texture loop's five levels, for the ladders and wear_check_lagoon42.py.

    blender -b -P render_wear_lagoon42.py -- <lagoon42.blend> <out dir> [--res 900] [--samples 32] [--only a,b]
        [--levels L0,L4] [--no-measure]

Writes, for each view and level, wear_<view>_<level>.png (lit), wear_<view>_<level>_albedo.png (each material's colour
alone, no light: what the checks measure) and wear_<view>_id.png (each dressed material in its own flat colour) with
wear_ids.json naming them, and wear_report.json (the cards' coverage, her maps' budget, every level's amounts).
--no-measure skips the albedo and id passes. The boat is shown as at her mooring (the build's 'shown' objects).

Views (Blender's frame: X forward, Y to port, Z up from the game's waterline):
  hull      the starboard hull amidships from a dinghy: topsides, the hull windows, the waterline, the bottom paint
  bottom    low off the starboard bow, under the waterline: the bottom paint, the keel and the saildrive
  deck      over the starboard side deck by the saloon: the non-skid panel, the deck's margins, rails and windows
  foredeck  over the foredeck forward: the trampolines, the foredeck's non-skid, the windlass
  cockpit   from astern and up: the teak sole and seats, the cushions, the stainless
  bag       up on the starboard quarter at the boom: the lazy bag, the boom and the mast
  anchor    over the bow roller: the galvanised anchor and chain
  saloon    inside, looking forward: the upholstery, the joinery, the floor
  galley    inside, looking to port: the counter, the joinery
"""
import json
import math
import os
import sys

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))
import weathering_lagoon42 as WL  # noqa: E402
import interior_lagoon42 as IM  # noqa: E402
import saloon_lagoon42 as SL  # noqa: E402

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
SRC, OUT = ARGS[0], ARGS[1]
RES = int(ARGS[ARGS.index("--res") + 1]) if "--res" in ARGS else 900
SAMPLES = int(ARGS[ARGS.index("--samples") + 1]) if "--samples" in ARGS else 32
ONLY = ARGS[ARGS.index("--only") + 1].split(",") if "--only" in ARGS else None
LEVELS = ARGS[ARGS.index("--levels") + 1].split(",") if "--levels" in ARGS else list(WL.LEVELS)
MEASURE = "--no-measure" not in ARGS
os.makedirs(OUT, exist_ok=True)
bpy.ops.wm.open_mainfile(filepath=SRC)
sc = bpy.context.scene
for o in sc.objects:
    if o.type == "MESH":
        o.hide_render = o.get("shown", True) is False or o.name.endswith("_Light")
    elif o.type != "CURVE":
        o.hide_render = True
OB = {o.name: o for o in sc.objects}
START = {o.name: o.hide_render for o in sc.objects}
DRESSED = WL.dress("L0")
ids = {str(k): m.name for k, m in enumerate(WL.dressed(), 1)}
json.dump(ids, open(os.path.join(OUT, "wear_ids.json"), "w"), indent=1)
json.dump(WL.report(WL.used_materials()), open(os.path.join(OUT, "wear_report.json"), "w"), indent=1)

sc.render.engine = "CYCLES"
sc.cycles.device = "CPU"
sc.cycles.use_denoising = True
sc.cycles.max_bounces = 4
sc.render.use_compositing = sc.render.use_sequencer = False
sc.view_settings.view_transform = "AgX"
world = bpy.data.worlds.new("WearWorld")
sc.world = world
world.use_nodes = True
bg = world.node_tree.nodes.get("Background")
bg.inputs[0].default_value = (0.6, 0.67, 0.76, 1)          # a hazy Gulf-coast sky
bg.inputs[1].default_value = 1.0


def light(name, kind, loc, energy, size=0.1, rot=None):
    d = bpy.data.lights.new(name, kind)
    d.energy = energy
    if kind == "SUN":
        d.angle = math.radians(3)
    else:
        d.shadow_soft_size = size
    o = bpy.data.objects.new(name, d)
    sc.collection.objects.link(o)
    o.location = loc
    if rot is not None:
        o.rotation_euler = Vector(rot).to_track_quat("Z", "Y").to_euler()
    return o


SUN = light("WearSun", "SUN", (0, 0, 10), 3.5, rot=(0.45, -0.55, 0.7))
INSIDE = [light(f"WearLamp{i}", "POINT", (x, -y, SL.ceiling_z(y) - 0.08), 25.0, 0.06) for i, (x, y) in enumerate(IM.LIGHTS)]
cd = bpy.data.cameras.new("WearCam")
cam = bpy.data.objects.new("WearCam", cd)
sc.collection.objects.link(cam)
sc.camera = cam


def setup(inside=False):
    for n, o in OB.items():
        if o.type in ("MESH", "CURVE"):
            o.hide_render = START.get(n, False)
    for li in INSIDE:
        li.hide_render = not inside
    SUN.data.energy = 1.5 if inside else 3.5


VIEWS = {
    "hull": (dict(), (0.6, -8.0, 0.9), (0.2, -3.6, 0.35), 35),
    "bottom": (dict(), (4.5, -6.2, -1.0), (0.6, -3.2, -0.75), 30),
    "deck": (dict(), (-1.0, -4.4, 3.4), (1.6, -3.0, 1.55), 28),
    "foredeck": (dict(), (1.6, 0.6, 4.2), (4.8, -1.0, 1.1), 26),
    "cockpit": (dict(), (-7.2, 0.8, 3.2), (-3.2, 0.0, 1.2), 26),
    "bag": (dict(), (-5.6, -3.4, 5.6), (-2.6, 0.0, 4.9), 30),
    "anchor": (dict(), (7.6, -1.3, 2.3), (6.4, 0.0, 1.35), 32),
    "saloon": (dict(inside=True), (-1.65, 0.0, 2.6), (1.8, -0.25, 1.55), 16),
    "galley": (dict(inside=True), (0.1, -0.2, 2.45), (-0.25, 1.75, 1.85), 20),
}


def frame(loc, target, lens):
    sc.render.resolution_x, sc.render.resolution_y = RES, RES * 2 // 3
    cam.location = loc
    cam.rotation_euler = (Vector(target) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
    cd.type, cd.lens = "PERSP", lens
    cd.clip_start, cd.clip_end = 0.01, 1000


def render(path, samples):
    sc.cycles.samples = samples
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


for view, (state, loc, target, lens) in VIEWS.items():
    if ONLY and view not in ONLY:
        continue
    setup(**state)
    frame(loc, target, lens)
    if MEASURE:
        WL.albedo_mode("id")
        sc.cycles.use_denoising = False
        sc.view_settings.view_transform = "Standard"
        render(os.path.join(OUT, f"wear_{view}_id.png"), 1)
    for lv in LEVELS:
        WL.apply_level(lv)
        if MEASURE:
            WL.albedo_mode("albedo")
            render(os.path.join(OUT, f"wear_{view}_{lv}_albedo.png"), 4)
        WL.albedo_mode(False)
        sc.cycles.use_denoising = True
        sc.view_settings.view_transform = "AgX"
        render(os.path.join(OUT, f"wear_{view}_{lv}.png"), SAMPLES)
        sc.cycles.use_denoising = False
        sc.view_settings.view_transform = "Standard"
print("wear views written to", OUT)

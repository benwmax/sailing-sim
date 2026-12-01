"""The Lagoon 42 rebuild's own views (docs/lagoon42-2 on): her parts in their colours, from where a person sees a cat.

    blender -b -P render_lagoon42.py -- <lagoon42.blend> <out dir> [--res 1200] [--only a,b]

The shape loop's fixed views (Tools/shapeloop/render_set.py) frame a monohull: their close perspective cameras sit on
the centreline, which on a cat is the open water between her hulls. These add the views her slices are judged by,
each in the slot colours build_lagoon42.py gives (white topsides, dark antifouling under the boot top, dark windows)
over a pale blue-grey sea plane at the game's waterline, so the boot top and her trim read as on the water:
  bow_quarter     from off her starboard bow, 8 m up: the one CC BY photo's kind of view (refs.json)
  stern_quarter   from off her port quarter, 4 m up: the sugar scoops, their steps and the raked skirts
  profile         her starboard side, orthographic, at the waterline
  head_on         from ahead, low: the two plumb stems and the knuckle
  bow_close       one bow from outboard and ahead: the stem, the forefoot and the knuckle's run forward
  under           from below and aft of her starboard quarter, without the sea: the canoe bodies
  foredeck        from above and ahead of her starboard bow: the trampolines, crossbeam, centre beam and bowsprit
  bridge_under    from ahead, just over the water between the bows: the bridge deck's nose and underside
  drone           from the CC BY drone photo's solved camera (match_two_canoes.camera.json, 4:3): to lay over the photo
  cockpit         from astern and over her starboard quarter, under the roof's aft edge: the cockpit (slice 4 on)
  helm            from the cockpit's starboard side, at a standing eye: the raised helm to port and its roof opening
  helm_close      close on the helm console from beside the seat: the wheel, plotter, displays, compass and throttles
  plan            from overhead, orthographic, without the roof: the cockpit's plan against Lagoon's (port at the top)
  keel_profile    her starboard side below the water, orthographic, without the sea: the keel, saildrive and rudder
  saildrive       close on the starboard saildrive from outboard, aft and below: the leg, pod, anode and propeller
  rudder          close on the starboard rudder from outboard, aft and below: the blade, its tip and the stock's gap
  rig_profile     her starboard side, orthographic and tall: the mast, spreaders, shrouds, forestay and boom (slice 6 on)
  rig_quarter     from off her starboard bow, well up: the whole rig over the boat
  masthead        close on the masthead from ahead and to starboard: the cap, crane, light, whip and wind instrument
  spreaders       close on the starboard spreader from ahead: its root, tip, end cap, the radar dome and the lights
  gooseneck       close on the gooseneck from aft and to starboard: the boom's fork and pin, the reef horns, the exits
  mast_base       from beside the mast, to starboard: the turning blocks and the lines across the roof to the helm
  helm_winches    from aft and to starboard of the helm: the clutches and both winches with their sheets
  furler          close on the forestay's tack from ahead and to starboard: the tang, toggle, drum and swivel
  traveller       from aft and to starboard, above the roof's aft end: the traveller, the mainsheet's blocks, the boom end
Slice 7's (docs/lagoon42-8) each show a sail state (the build's scene property l42_sail_states: Moored, the default, the
bag zipped and the jib furled; Beat, Reach, Run and Reefed with the main hoisted), the boom and the bags swung to its
main's angle and the boom-amidships mainsheet hidden under a hoisted main:
  sails_beat      Beat from off her starboard bow: the main, its open bag and lazy jacks, the self-tacking jib
  sails_profile   Beat, her starboard side, orthographic and tall: the sail plan
  sails_lee       Beat from off her port quarter: the sails' lee faces, their camber, the lee jacks on the main
  sails_reach     Reach from off her port bow: the eased main and the Code 0, the jib furled
  sails_run       Run from off her starboard quarter: the main squared off on the lee shrouds, both headsails furled
  sails_reefed    Reefed from off her starboard quarter: the first reef in, its bunt in the bag
  main_head       Beat, close on the square head: the headboard, its car and the halyard, the top battens
  main_luff       Beat, close on the luff at the third batten: its car on the track, the slides, the pocket's end
  main_tack       Beat, close on the tack: the gooseneck, the reef cringles, the open bag's front
  jib_clew        Beat, close on the jib's clew: the UV strip, the sheet round the car's block and up to the mast
  jib_furled      Moored, close on the furled jib: the roll, its UV strip, the clew's ring and the car amidships
  lazy_bag        Moored, from aft and to starboard above the roof: the bag zipped over the flaked main, the jacks
  bag_open        Reefed, from aft above the roof: the open bag with the reef's bunt in it
  code0_tack      Reach, close on the bowsprit's end: the Code 0's drum, its line, the tack and the anti-torsion cable
Slice 8's (docs/lagoon42-9) show the deck hardware, at her mooring unless named:
  hw_bow          off her starboard bow: the bow pulpit, the bow cleat, the anchor in its roller, the furling line's lead
  anchor          close on the roller from ahead and to starboard: the roller, the chain, the anchor's shank and fluke
  windlass        from above the foredeck: the windlass and the chain over the nose onto the centre beam
  side_deck       along the starboard side deck from outboard: the stanchions, guard wires and the furling line's leads
  quarter_s       the starboard quarter from over the landing: the winch, the clutch, the rope bag, the step, the cleat
  code0_lead      Reach, the port quarter: the Code 0's sheet outside the rails to its block and on to the winch
  davits          from astern: the davit arms under the hard top, their tackles and the falls to the posts' cleats
  ladder_up       the starboard scoop from astern: the swim ladder folded on the platform
  ladder_down     the same, the ladder let down (L42_SwimLadder_Down, hidden otherwise)
  roof_rails      the roof from forward and to starboard: the grab rails
Slice 9's interior views (the saloon's and the hulls' downlights lit, the sea left out below the waterline):
  saloon_fwd      from the sliding door forward: the galley, the navigation desk, the dinette and the sofa
  saloon_aft      from the dinette aft and to port: the galley and the aft bulkhead
  galley          the galley from the saloon's middle: the sink, the hob, the oven and the fridge
  nav_desk        the navigation desk from aft: the plotter, the switch panel, the VHF and the seat
  stairs          the port stairs from over their landing, down into the hull
  hull_fwd        the starboard hull from the stairs' foot forward: the locker, the doorway, the forward cabin
  hull_aft        the starboard hull from forward aft: the stairs and the aft cabin
The older views show the boat at her mooring.
Cycles on the CPU, as render_set.py. Frame: Blender's (X forward, Y to port, Z up).
"""
import json
import math
import os
import sys

import bpy
from mathutils import Vector

ARGS = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
SRC, OUT = ARGS[0], ARGS[1]
RES = int(ARGS[ARGS.index("--res") + 1]) if "--res" in ARGS else 1200
ONLY = set(ARGS[ARGS.index("--only") + 1].split(",")) if "--only" in ARGS else None
os.makedirs(OUT, exist_ok=True)
bpy.ops.wm.open_mainfile(filepath=SRC)
sc = bpy.context.scene

LOOKS = {"Topsides": ((0.86, 0.86, 0.84), 0.35), "Antifouling": ((0.05, 0.055, 0.07), 0.6),
         "CabinWindow": ((0.02, 0.025, 0.03), 0.08), "Teak": ((0.45, 0.30, 0.17), 0.7),
         "Trampoline": ((0.05, 0.05, 0.055), 0.8), "Spar": ((0.6, 0.61, 0.63), 0.3),
         "Cushion": ((0.62, 0.6, 0.56), 0.9), "Keel": ((0.13, 0.135, 0.15), 0.7), "Stainless": ((0.7, 0.71, 0.73), 0.2), "Galvanised": ((0.42, 0.43, 0.44), 0.55), "Joinery": ((0.5, 0.36, 0.22), 0.45), "Upholstery": ((0.5, 0.47, 0.42), 0.9), "Counter": ((0.12, 0.12, 0.13), 0.25), "Screen": ((0.01, 0.02, 0.03), 0.1), "Bulb": ((1.0, 0.95, 0.85), 0.3), "Linen": ((0.85, 0.84, 0.8), 0.9),
         "Deck": ((0.86, 0.86, 0.84), 0.4), "NonSkidGrey": ((0.66, 0.67, 0.66), 0.8), "Liner": ((0.84, 0.84, 0.81), 0.45),
         "Floor": ((0.52, 0.38, 0.24), 0.45),
         "Aluminium": ((0.55, 0.56, 0.57), 0.5), "Rubber": ((0.015, 0.015, 0.018), 0.9),
         "CastBronze": ((0.6, 0.4, 0.2), 0.3), "PaintedAluminium": ((0.85, 0.85, 0.84), 0.3),
         "WhitePlastic": ((0.88, 0.88, 0.86), 0.4), "BlackPlastic": ((0.03, 0.03, 0.035), 0.5),
         "CarbonMatte": ((0.04, 0.04, 0.045), 0.6), "Rope": ((0.78, 0.76, 0.70), 0.8),
         "RedPlastic": ((0.6, 0.05, 0.04), 0.4), "Graphics": ((0.1, 0.1, 0.12), 0.4),
         "ClothMain": ((0.86, 0.85, 0.81), 0.65), "ClothJib": ((0.86, 0.85, 0.81), 0.65),
         "ClothCode0": ((0.78, 0.79, 0.78), 0.45), "SailTape": ((0.74, 0.73, 0.69), 0.75),
         "SailPatch": ((0.82, 0.81, 0.77), 0.6), "SailUV": ((0.035, 0.05, 0.1), 0.8),
         "SailBag": ((0.035, 0.05, 0.1), 0.85), "Webbing": ((0.04, 0.04, 0.045), 0.85)}
for m in bpy.data.materials:
    if m.name not in LOOKS:
        continue
    m.use_nodes = True
    nt = m.node_tree
    for n in list(nt.nodes):
        nt.nodes.remove(n)
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    b = nt.nodes.new("ShaderNodeBsdfPrincipled")
    col, rough = LOOKS[m.name]
    b.inputs["Base Color"].default_value = (*col, 1)
    b.inputs["Roughness"].default_value = rough
    nt.links.new(b.outputs[0], out.inputs[0])

sea_me = bpy.data.meshes.new("Sea")
sea_me.from_pydata([(-200, -200, 0), (200, -200, 0), (200, 200, 0), (-200, 200, 0)], [], [(0, 1, 2, 3)])
sea = bpy.data.objects.new("Sea", sea_me)
sc.collection.objects.link(sea)
sm = bpy.data.materials.new("SeaLook")
sm.use_nodes = True
p = sm.node_tree.nodes["Principled BSDF"]
p.inputs["Base Color"].default_value = (0.20, 0.30, 0.36, 1)
p.inputs["Roughness"].default_value = 0.25
p.inputs["Alpha"].default_value = 0.82
sea_me.materials.append(sm)

world = bpy.data.worlds.new("L42World")
sc.world = world
world.use_nodes = True
wn = world.node_tree
for n in list(wn.nodes):
    if n.type != "OUTPUT_WORLD":
        wn.nodes.remove(n)
tc = wn.nodes.new("ShaderNodeTexCoord")      # a pale sky over a darker horizon (pip bpy has no sky texture node)
sep = wn.nodes.new("ShaderNodeSeparateXYZ")
ramp = wn.nodes.new("ShaderNodeValToRGB")
ramp.color_ramp.elements[0].position = 0.45
ramp.color_ramp.elements[0].color = (0.30, 0.34, 0.38, 1)
ramp.color_ramp.elements[1].position = 0.8
ramp.color_ramp.elements[1].color = (0.62, 0.74, 0.92, 1)
mr = wn.nodes.new("ShaderNodeMapRange")
mr.inputs["From Min"].default_value, mr.inputs["From Max"].default_value = -1.0, 1.0
bg = wn.nodes.new("ShaderNodeBackground")
bg.inputs[1].default_value = 0.8
wn.links.new(tc.outputs["Generated"], sep.inputs[0])
wn.links.new(sep.outputs["Z"], mr.inputs["Value"])
wn.links.new(mr.outputs[0], ramp.inputs[0])
wn.links.new(ramp.outputs[0], bg.inputs[0])
wn.links.new(bg.outputs[0], [n for n in wn.nodes if n.type == "OUTPUT_WORLD"][0].inputs[0])
sun_d = bpy.data.lights.new("Sun", "SUN")
sun_d.energy = 3.0
sun_d.angle = math.radians(3)
sun = bpy.data.objects.new("Sun", sun_d)
sun.rotation_euler = Vector((0.5, -0.4, 0.75)).to_track_quat("Z", "Y").to_euler()
sc.collection.objects.link(sun)

sc.render.engine = "CYCLES"
sc.cycles.device = "CPU"
sc.cycles.samples = 48
sc.cycles.use_denoising = True
sc.cycles.max_bounces = 4
sc.render.resolution_x = RES
sc.render.resolution_y = int(RES * 0.6)
sc.render.use_compositing = False
sc.view_settings.view_transform = "AgX" if "AgX" in [i.identifier for i in
                                                    sc.view_settings.bl_rna.properties["view_transform"].enum_items] else "Filmic"
cam_d = bpy.data.cameras.new("Cam")
cam = bpy.data.objects.new("Cam", cam_d)
sc.collection.objects.link(cam)
sc.camera = cam
cam_d.clip_start, cam_d.clip_end = 0.05, 500


def look(loc, target, lens=35, ortho=None):
    cam.location = loc
    cam.rotation_euler = (Vector(target) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
    cam_d.type = "ORTHO" if ortho else "PERSP"
    if ortho:
        cam_d.ortho_scale = ortho
    else:
        cam_d.lens = lens


VIEWS = {   # name: camera, target, lens (or ortho width), sea shown
    "bow_quarter": ((17.0, -13.0, 8.0), (0.5, 0.0, 0.6), 40, True),
    "stern_quarter": ((-16.0, 9.0, 4.0), (-4.0, 0.0, 0.5), 38, True),
    "profile": ((0.0, -40.0, 0.7), (0.0, 0.0, 0.7), ("ortho", 14.2), True),
    "head_on": ((24.0, 0.0, 1.2), (0.0, 0.0, 0.5), 50, True),
    "bow_close": ((9.5, -6.2, 1.6), (4.6, -2.9, 0.2), 35, True),
    "under": ((-12.0, -9.0, -5.0), (0.0, 0.0, -0.2), 35, False),
    "foredeck": ((11.0, -4.5, 6.5), (3.5, 0.0, 1.0), 32, True),
    "bridge_under": ((9.0, -1.2, 0.35), (-2.0, 0.0, 0.9), 30, True),
    "cockpit": ((-11.0, -3.2, 4.0), (-3.0, 0.2, 1.6), 30, True),
    "helm": ((-4.7, -1.3, 2.75), (-2.1, 2.3, 2.35), 22, True),
    "helm_close": ((-2.75, 1.45, 3.0), (-1.85, 2.45, 2.42), 26, True),
    "plan": ((-1.5, 0.0, 30.0), (-1.5, 0.0, 0.0), ("ortho", 12.0), True),
    "keel_profile": ((-1.0, -40.0, -0.7), (-1.0, 0.0, -0.7), ("ortho", 11.5), False),
    "saildrive": ((-4.55, -4.35, -1.45), (-3.25, -2.9, -0.95), 45, False),
    "rudder": ((-7.1, -4.6, -1.25), (-5.45, -2.9, -0.7), 40, False),
    "rig_profile": ((-0.3, -60.0, 10.8), (-0.3, 0.0, 10.8), ("ortho", 22.5), True),
    "rig_quarter": ((16.5, -13.0, 12.0), (-0.6, 0.0, 9.5), 30, True),
    "masthead": ((1.6, -2.1, 21.0), (-0.47, 0.0, 20.45), 40, True),
    "spreaders": ((2.4, -4.4, 12.3), (-0.75, -0.95, 11.3), 30, True),
    "gooseneck": ((-1.6, -1.0, 5.2), (-0.6, 0.0, 4.5), 45, True),
    "mast_base": ((-0.5, -2.3, 6.6), (-1.25, 0.75, 3.3), 26, True),
    "helm_winches": ((-3.7, 0.15, 4.5), (-2.3, 1.45, 3.3), 28, True),
    "furler": ((7.7, -1.5, 2.5), (6.05, 0.0, 1.75), 40, True),
    "traveller": ((-6.9, -1.9, 5.2), (-4.8, 0.0, 3.8), 30, True),
}
VIEWS.update({   # slice 7's sail views
    "sails_beat": ((17.5, -13.5, 8.5), (-0.6, 0.0, 9.6), 30, True),
    "sails_profile": ((-0.3, -60.0, 10.8), (-0.3, 0.0, 10.8), ("ortho", 22.5), True),
    "sails_lee": ((-17.0, 15.0, 8.0), (-0.3, 1.5, 9.0), 30, True),
    "sails_reach": ((20.0, 17.0, 7.0), (0.3, 2.0, 8.5), 28, True),
    "sails_run": ((-21.0, -11.0, 9.5), (-1.5, 1.6, 9.6), 30, True),
    "sails_reefed": ((-18.0, -13.0, 8.0), (-1.4, 0.4, 8.4), 32, True),
    "main_head": ((-3.8, -3.6, 21.4), (-1.35, 0.25, 19.85), 35, True),
    "main_luff": ((-1.7, -2.1, 13.3), (-0.62, 0.05, 12.9), 32, True),
    "main_tack": ((-2.0, -2.4, 6.2), (-0.85, 0.15, 5.0), 30, True),
    "jib_clew": ((-1.4, 3.4, 5.5), (0.75, 1.1, 4.3), 35, True),
    "jib_furled": ((7.6, -3.1, 6.6), (4.3, 0.0, 5.0), 32, True),
    "lazy_bag": ((-8.6, -3.3, 7.3), (-3.3, 0.0, 5.0), 30, True),
    "bag_open": ((-8.2, -2.6, 7.8), (-3.4, 0.35, 5.0), 30, True),
    "code0_tack": ((8.7, -1.7, 2.7), (6.7, 0.0, 1.9), 40, True),
})
VIEWS.update({   # slice 8's hardware views
    "hw_bow": ((8.6, -4.4, 3.3), (5.9, -1.5, 1.6), 30, True),
    "anchor": ((7.9, -1.4, 1.95), (6.4, -0.2, 1.35), 38, True),
    "windlass": ((4.4, -1.1, 2.7), (3.5, 0.0, 1.55), 32, True),
    "side_deck": ((3.4, -4.7, 2.7), (-2.5, -3.5, 1.6), 30, True),
    "quarter_s": ((-6.0, -2.3, 2.8), (-4.1, -3.45, 1.5), 28, True),
    "code0_lead": ((-6.7, 1.9, 3.1), (-4.6, 3.55, 1.6), 26, True),
    "davits": ((-9.2, -0.6, 2.7), (-5.3, 0.0, 2.35), 30, True),
    "ladder_up": ((-8.0, -3.7, 1.5), (-6.2, -2.9, 0.5), 32, True),
    "ladder_down": ((-8.0, -3.7, 1.5), (-6.2, -2.9, 0.2), 32, True),
    "roof_rails": ((3.6, -4.6, 5.6), (0.6, -1.6, 3.3), 30, True),
})
STATE = {"code0_lead": "Reach", "sails_beat": "Beat", "sails_profile": "Beat", "sails_lee": "Beat", "sails_reach": "Reach", "sails_run": "Run",
         "sails_reefed": "Reefed", "main_head": "Beat", "main_luff": "Beat", "main_tack": "Beat", "jib_clew": "Beat",
         "jib_furled": "Moored", "lazy_bag": "Moored", "bag_open": "Reefed", "code0_tack": "Reach"}
ASPECT = {"rig_profile": 1.3, "rig_quarter": 1.0, "sails_profile": 1.3, "sails_beat": 0.9, "sails_lee": 0.9,
          "sails_reach": 0.9, "sails_run": 0.9, "sails_reefed": 0.9}   # a view's height over its width (else 0.6)
VIEWS.update({   # slice 9's interior views, lit by the cabin lamps below
    "saloon_fwd": ((-1.65, 0.0, 2.6), (1.8, -0.25, 1.55), 16, True),
    "saloon_aft": ((1.6, -0.6, 2.65), (-1.6, 1.4, 1.45), 16, True),
    "galley": ((0.1, -0.2, 2.45), (-0.25, 1.75, 1.85), 20, True),
    "nav_desk": ((0.2, 0.0, 2.35), (1.6, 1.0, 1.75), 22, True),
    "stairs": ((-1.7, 2.1, 2.7), (0.5, 2.45, -0.2), 14, False),   # down the port stairs from over their landing
    "hull_fwd": ((-0.9, -2.9, 1.2), (3.5, -2.9, 0.35), 16, False),
    "hull_aft": ((1.1, -2.9, 1.2), (-3.5, -2.9, 0.35), 16, False),
})
INTERIOR = {"saloon_fwd", "saloon_aft", "galley", "nav_desk", "stairs", "hull_fwd", "hull_aft"}
LAMPS = []
for k, (lx, ly, lz, watts) in enumerate([(-0.9, 0.0, 3.0, 60), (0.9, 0.9, 3.0, 50), (0.9, -0.9, 3.0, 50),
                                         (-1.3, 2.4, 2.9, 30), (-1.3, -2.4, 2.9, 30)]
                                        + [(x, y, 1.45, 25) for y in (2.9, -2.9) for x in (-3.2, -1.0, 0.6, 2.9)]):
    ld = bpy.data.lights.new(f"Lamp{k}", "POINT")
    ld.energy = watts
    ld.shadow_soft_size = 0.15
    lo = bpy.data.objects.new(f"Lamp{k}", ld)
    lo.location = (lx, ly, lz)
    sc.collection.objects.link(lo)
    LAMPS.append(lo)
HIDE = {"plan": ["L42_Roof"], "ladder_down": ["L42_SwimLadder_Stowed"]}   # a view's objects left out of its render
SHOW = {"ladder_down": ["L42_SwimLadder_Down"]}   # a view's hidden (shown=False) objects drawn in it
SAIL_STATES = json.loads(sc.get("l42_sail_states", "{}"))
STATE_BOOM = json.loads(sc.get("l42_state_boom_deg", "{}"))
SWUNG = [o for o in sc.objects if o.name == "L42_Boom" or o.name.startswith("L42_LazyBag_")]   # origins at the pin


def is_sail(o):
    return o.name.startswith("L42_Sail_") or o.name.startswith("L42_LazyBag_")


VIEWS["drone"] = (None, None, None, True)
for name, (loc, tgt, lens, show_sea) in VIEWS.items():
    if ONLY and name not in ONLY:
        continue
    sea.hide_render = not show_sea
    for lo in LAMPS:
        lo.hide_render = name not in INTERIOR
    state = STATE.get(name, "Moored")
    shown = set(SAIL_STATES.get(state, ()))
    main_up = any(n.startswith("L42_Sail_Main_") for n in shown)
    for o in sc.objects:
        if o.type == "MESH" and o is not sea:
            if is_sail(o):
                o.hide_render = o.name not in shown if SAIL_STATES else not o.get("shown", False)
            else:
                o.hide_render = (o.name in HIDE.get(name, ()) or (o.name == "L42_Mainsheet" and main_up)
                                 or (o.get("shown", True) is False and o.name not in SHOW.get(name, ())))
    for o in SWUNG:
        o.rotation_euler = (0.0, 0.0, -math.radians(STATE_BOOM.get(state, 0.0)))
    sc.render.resolution_y = int(RES * ASPECT.get(name, 0.6))
    if name == "drone":
        c = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "match_two_canoes.camera.json")))
        cam.location = c["location"]
        cam.rotation_mode = "QUATERNION"
        cam.rotation_quaternion = c["rotation_quaternion"]
        cam_d.type, cam_d.lens, cam_d.sensor_fit, cam_d.sensor_width = "PERSP", c["lens_mm"], "HORIZONTAL", 36.0
        sc.render.resolution_y = int(RES * c["resolution"][1] / c["resolution"][0])
    elif isinstance(lens, tuple):
        cam.rotation_mode = "XYZ"
        look(loc, tgt, ortho=lens[1])
    else:
        cam.rotation_mode = "XYZ"
        look(loc, tgt, lens=lens)
    sc.render.filepath = os.path.join(OUT, name + ".png")
    bpy.ops.render.render(write_still=True)
print("render_lagoon42:", sorted(f for f in os.listdir(OUT) if f.endswith(".png")))

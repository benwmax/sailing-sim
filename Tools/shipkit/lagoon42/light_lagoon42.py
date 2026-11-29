"""The Lagoon 42's light copy (slice 11, docs/lagoon42-12): a lighter twin of every part seen from outside, for AI boats,
marina neighbours and the far view, made by the J-Class's tool (Tools/shipkit/jclass/light.py, docs/jclass-12) with her
settings (light_lagoon42.json), her sail states and her parts, as the Catalina's light_c22.py does.

    python light_lagoon42.py -- <build dir>    # on a built lagoon42.blend (Blender's Python): adds the twins, saves
                                               # it, writes <build dir>/light.json

Every mesh but the saloon's and the hulls' insides (BELOW: drawn only from inside or close to, through the glass) gets a
twin '<name>_Light', hidden, in the collection Light, with 'light_of' naming its part (light.py's rules: specks
dropped, ropes and wires built again with fewer sides, the rest collapsed, its paint and normals carried, each held to
a pixel of a 4K screen from 50 m). The states are slice 7's (the scene's l42_sail_states): Moored, Beat, Reach, Run and
Reefed. The four-part mainsheet L42_Mainsheet shows only with the main down (each hoisted main draws its own); the swim
ladder let down shows in no state but still gets its twin, for the game's other states.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "jclass"))
import bpy  # noqa: E402
import light as L  # noqa: E402

L.LC = json.load(open(os.path.join(HERE, "light_lagoon42.json")))
BELOW = ("L42_SaloonFurniture", "L42_SaloonSole", "L42_Galley", "L42_HullCabins", "L42_HullStairs")
SAIL_PARTS = ("L42_Sail_", "L42_LazyBag_")
ALT = ("L42_SwimLadder_Down",)          # other states, in no sail state
STATES = {}


def states():
    """The sail states from the build (slice 7): each state's sail objects."""
    if not STATES:
        STATES.update(json.loads(bpy.context.scene["l42_sail_states"]))
        L.SUITS.clear()
        L.SUITS.update({k: {"sails": list(v)} for k, v in STATES.items()})
    return STATES


def outside(objs=None):
    """Every mesh but the insides and the twins."""
    objs = objs if objs is not None else bpy.context.scene.objects
    return [o for o in objs if o.type == "MESH" and o.name not in BELOW and o.get("light_of") is None]


def shown_in(o, suit, tack="starboard"):
    """Whether a part shows in a state: sails and bags by the state's list, the mainsheet with the main down, the
    swim ladder let down in none."""
    st = states()
    if o.name.startswith(SAIL_PARTS):
        return o.name in st[suit]
    if o.name == "L42_Mainsheet":
        return not any(n.startswith("L42_Sail_Main_") for n in st[suit])
    return o.name not in ALT


_tube_twin = L.tube_twin


def tube_twin(tb, cfg, tol):
    """light.py's tube, refused (so simplified with the solids) where it comes out with points at no place: a line
    doubling straight back on itself (a lashing's or a shackle pin's turn) has no mitre, and its ring's direction is
    0 / 0."""
    import numpy as np
    built = _tube_twin(tb, cfg, tol)
    if built is not None and not np.isfinite(np.asarray(built[0], dtype=float)).all():
        return None
    return built


def find_tubes(me, label, cfg):
    """No tubes rebuilt on her: the only parts with any are the deck gear (the anchor's chain, the davits' falls, the
    lashings) and the rig's fittings (the shackles' and toggles' rods), and their rebuilt tubes turned faces over at
    the tight bends of those short lines (77 and 86 mm wide, the switch's error: docs/lagoon42-12), while collapsed with
    the solids they keep within the tolerance (10.5 and 11.9 mm) in fewer triangles (1,114 and 8,344 against 1,296 and
    9,862)."""
    return {}


L.outside = outside
L.shown_in = shown_in
L.tube_twin = tube_twin
L.find_tubes = find_tubes


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    d = os.path.abspath(args[0])
    bpy.ops.wm.open_mainfile(filepath=os.path.join(d, "lagoon42.blend"))
    states()
    rep = L.build()
    rep["below"] = list(BELOW)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(d, "lagoon42.blend"))
    with open(os.path.join(d, "light.json"), "w") as f:
        json.dump(rep, f, indent=1)
    print(json.dumps({k: v for k, v in rep.items() if k != "parts"}, indent=1))

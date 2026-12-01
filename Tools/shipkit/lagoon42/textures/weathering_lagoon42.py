"""The Lagoon 42's wear (docs/lagoon42-11): how much of each kind of wear a level brings, and where on her it falls.

    import weathering_lagoon42 as wl
    wl.amounts("gelcoat", "topsides", 6.0, 0.5)     # {"gloss": 0.6, ...}, no Blender needed
    wl.dress("L2")                                   # in Blender, on a built lagoon42.blend: finish + wear on every slot
    wl.apply_level("L4")                             # then any level (or (age, care)) without dressing again

    blender -b -P weathering_lagoon42.py -- <lagoon42.blend> <out.blend> [--level L2]

The Catalina 22's wear (Tools/shipkit/catalina22/textures/weathering_c22.py, docs/c22-9) does the work: its terms,
node helpers, finishes, albedo and id modes and its surfaces (gelcoat, non-skid, bottom, teak, canvas, veneer, plastic,
metal, acrylic) are hers too. This module points it at her cards (textures_lagoon42.json) and her maps
(Inputs/lagoon42-detail), sets salt water's full rate and its waterline (a brown-green film of algae and green weed,
not the lake's clay), and adds what the Catalina has not got: the trampolines' mesh, the galley's solid-surface
counter, the galvanised anchor and chain, and the saloon's woven upholstery in place of the Catalina's tweed.

Her parts are built in place in Blender's frame (X forward, Y to port, Z up from the game's waterline), as the
Catalina's are, so the Catalina's height and facing terms read the same on her.
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "Tools", "shipkit", "catalina22", "textures"))
import weathering_c22 as WC  # noqa: E402

CARDS = json.load(open(os.path.join(HERE, "textures_lagoon42.json")))
OWN_DIR = os.path.join(REPO, "Inputs", "lagoon42-detail")
WC.CARDS = CARDS
WC.RATE = CARDS["water"]["rate"]
WC.OWN_DIR = OWN_DIR
# salt water's line (linear): the brown-green film of diatoms and algae a hull takes within weeks, and the green weed
# and slime after it (the Catalina's lake clay and slime terms carry them)
WC.CLAY_LIN = (0.104, 0.090, 0.040)
WC.CLAY_GREY_LIN = (0.150, 0.150, 0.120)
WC.SLIME_LIN = (0.040, 0.075, 0.020)
WC.FILM_LIN = (0.120, 0.140, 0.080)
LEVELS = WC.LEVELS
sat, ramp, refreshed = WC.sat, WC.ramp, WC.refreshed
loop = WC.loop


def map_path(name):
    if name in CARDS["maps"]["own"]:
        return os.path.join(OWN_DIR, f"T_L42_{name}_M.png")
    return os.path.join(REPO, "Inputs", "boat-detail", f"T_Detail_{name}_M.png")


WC.map_path = map_path
_c22_amounts = WC.amounts


def amounts(surface, kind, age, care):
    """Each wear term, 0 to 1: the Catalina's for the surfaces the two share, hers for the rest (the same rules: a
    first season's marks go as the square root of the loop's dirt, what only neglect does starts past a threshold of
    dirt a kept boat never reaches, what the years do follows time)."""
    t, d = loop.time_k(age, care), loop.dirt_k(age, care)
    fresh = 1.0 - 0.85 * refreshed(age, care)
    first = math.sqrt(d) * fresh
    if surface == "trampoline":
        own = WC.renewed_age(age, care, 5.0)              # a charter cat's nets are renewed every ten years or so
        ot, od = loop.time_k(own, care), loop.dirt_k(own, care)
        return {"grey": sat(1.4 * ot),                     # the PVC coating greys in the sun
                "salt": sat(1.3 * math.sqrt(od)) * fresh,  # salt and dirt caked in the weave: hosed off
                "green": WC.RATE * ramp(od, 0.35, 0.9),    # growth where water lies on the net
                "worn": ramp(ot, 0.3, 0.9) * (1.0 - 0.5 * care)}   # the coating worn to the fibres on the paths
    if surface == "counter":
        return {"dull": sat(1.2 * first + 0.5 * t) * (1.0 - 0.5 * refreshed(age, care)),   # sanded back now and then
                "stain": ramp(d, 0.15, 0.85), "grime": ramp(d, 0.3, 0.9)}
    if surface == "galvanised":
        return {"dull": sat(4.0 * t + first),             # the spangle goes matt within a season
                "bloom": WC.RATE * ramp(d, 0.1, 0.7),      # white zinc salts
                "rust": WC.RATE * ramp(d, 0.35, 0.95) + 0.3 * ramp(t, 0.5, 1.0) * (1.0 - care)}   # the zinc worn off
    a = _c22_amounts(surface, kind, age, care)
    if surface == "gelcoat":
        # her gelcoat is a modern isophthalic-NPG one, which yellows far less than the 1970s Catalina's; inside the
        # saloon it hardly sees the sun at all, but hands, damp and the galley's grease work it
        a["yellow"] *= 0.35 if kind == "liner" else 0.5
        if kind == "liner":
            a["grime"] = sat(1.2 * first + 0.6 * ramp(d, 0.4, 0.95))
            a["dingy"] = ramp(d, 0.4, 0.95)                    # a shut-up boat's damp grey film over everything
    # salt water's full rate takes the Catalina's slower growth terms past 1: held at 1 (all there is)
    return {k: min(v, 1.0) for k, v in a.items()}


WC.amounts = amounts


# ------------------------------------------------------------------------------------------------ her surfaces
def trampoline(w, sh, kind):
    pos, up = w.obj(), w.sat(w.up())
    opening, rg, h = WC.detail(w, sh, "Trampoline", pos, 0.0006)
    far = w.fade(*WC.fade_of("Trampoline"))          # 1 near, 0 past the map's fade: then the mesh's mean
    hole = w.lerp(0.45, opening, far)
    sh.col = w.scale(sh.col, w.m("SUBTRACT", 1.0, w.mul(hole, 0.7)))      # the dark under it through the openings
    sh.rough = w.add(sh.rough, w.mul(w.m("SUBTRACT", rg, 0.5), 0.15))
    yarn = w.m("SUBTRACT", 1.0, hole)
    sh.col = w.mix(sh.col, (104, 104, 100), w.mul(w.term("grey"), w.add(0.5, w.mul(up, 0.5)), 0.7, yarn))
    sh.rough = w.lerp(sh.rough, 0.85, w.term("grey"))
    salt = w.mul(w.term("salt"), w.add(0.3, w.mul(w.blot(pos, 0.25, 151.0, detail=1.0), 0.7)), yarn)
    sh.col = w.mix(sh.col, (176, 172, 160), w.mul(w.sat(salt), 0.45))
    worn = w.patches(pos, 0.25, w.mul(w.term("worn"), 0.35), seed=153.0, detail=1.0, soft=0.4, stretch=(4.0, 1.0, 1.0))
    sh.col = w.mix(sh.col, (150, 144, 128), w.mul(worn, yarn, 0.6))
    green = w.mul(w.term("green"), w.add(0.2, w.mul(w.blot(pos, 0.4, 155.0, detail=1.0), 0.8)))
    sh.col = w.mix(sh.col, (58, 70, 40), w.mul(w.sat(green), 0.65))


def counter(w, sh, kind):
    pos = w.obj()
    sh.rough = w.lerp(sh.rough, 0.6, w.term("dull"))
    sh.coat = w.lerp(sh.coat, 0.0, w.term("dull"))
    sh.col = w.mix(sh.col, w.scale(sh.col, 1.7), w.mul(w.term("dull"), 0.7))         # scratched pale, not black
    ring = w.sat(w.m("SUBTRACT", w.patches(pos, 0.05, w.mul(w.term("stain"), 0.2), seed=161.0, detail=1.0, soft=0.1),
                     w.patches(pos, 0.05, w.mul(w.term("stain"), 0.13), seed=161.0, detail=1.0, soft=0.1)))
    sh.col = w.mix(sh.col, (112, 106, 96), w.mul(ring, 0.6))
    scale_ = w.patches(pos, 0.04, w.mul(w.term("stain"), 0.3), seed=163.0, detail=2.0, soft=0.4)   # dried limescale
    sh.col = w.mix(sh.col, (150, 146, 138), w.mul(scale_, 0.7))
    gr = w.mul(w.term("grime"), w.add(0.2, w.crevice(0.03)))
    sh.col = w.mix(sh.col, (78, 70, 58), w.mul(w.sat(gr), 0.5))


def galvanised(w, sh, kind):
    pos = w.obj()
    streak, rg, pits = WC.detail(w, sh, "Metal", pos)
    sh.rough = w.lerp(w.add(sh.rough, w.mul(w.m("SUBTRACT", rg, 0.5), 0.1)), 0.75, w.term("dull"))
    sh.col = w.mix(sh.col, w.scale(sh.col, 0.72), w.term("dull"))
    cr = w.crevice(0.02, 0.35, 0.9)
    bl = w.mul(w.term("bloom"), w.add(0.4, w.mul(cr, 0.7), w.mul(w.blot(pos, 0.05, 171.0), 0.4)))
    sh.col = w.mix(sh.col, (206, 204, 196), w.mul(w.sat(bl), 0.6))
    sh.metal = w.lerp(sh.metal, 0.0, w.mul(w.sat(bl), 0.7))
    rr = w.term("rust")
    r = w.sat(w.add(w.mul(rr, w.edge(0.01), 1.2), w.mul(rr, w.patches(pos, 0.02, w.mul(rr, 0.35), seed=173.0, detail=2.0, soft=0.2))))
    sh.col = w.mix(sh.col, w.mix(WC.RUST, WC.RUST_DARK, w.blot(pos, 0.05, 175.0)), r)
    sh.metal = w.lerp(sh.metal, 0.0, r)
    sh.rough = w.lerp(sh.rough, 0.9, r)


_c22_gelcoat = WC.gelcoat


def gelcoat(w, sh, kind):
    """The Catalina's gelcoat; inside the saloon a neglected, shut-up boat also takes a damp grey film all over."""
    _c22_gelcoat(w, sh, kind)
    if kind == "liner":
        film = w.mul(w.term("dingy"), w.add(0.6, w.mul(w.blot(w.obj(), 0.4, 197.0, detail=1.0), 0.4)))
        sh.col = w.mix(sh.col, w.scale(sh.col, (0.78, 0.77, 0.7)), w.sat(film))


_c22_metal = WC.metal


def metal(w, sh, kind):
    """The Catalina's metals, with salt water's more: tea staining on the stainless runs out of its crevices over the
    whole tube in the spray, and the white-painted mast takes grey grime and salt over its chalk."""
    _c22_metal(w, sh, kind)
    pos = w.obj()
    if kind == "stainless":
        tea = w.mul(w.term("tea"), w.add(0.25, w.mul(w.blot(pos, 0.08, 191.0, detail=1.0, stretch=(1.0, 1.0, 4.0)), 0.6)))
        sh.col = w.mix(sh.col, WC.TEA, w.mul(w.sat(tea), 0.45))
        sh.metal = w.lerp(sh.metal, 0.5, w.mul(w.sat(tea), 0.4))
        bleed = w.mul(w.term("rust"), w.add(0.2, w.mul(w.blot(pos, 0.05, 195.0, detail=1.0, stretch=(1.0, 1.0, 5.0)), 0.6)))
        sh.col = w.mix(sh.col, WC.RUST, w.mul(w.sat(bleed), 0.3))      # neglected: rust bleeding from the welds
    elif kind == "painted":
        gr = w.mul(w.term("grime"), w.add(0.4, w.mul(w.blot(pos, 0.2, 193.0, detail=1.0, stretch=(1.0, 1.0, 6.0)), 0.6)))
        sh.col = w.mix(sh.col, w.scale(sh.col, (0.74, 0.72, 0.66)), w.sat(gr))


def fabric(w, sh, kind):
    """The saloon's woven upholstery: the Catalina's fabric wear over her own melange weave in place of the tweed."""
    pos, up = w.obj(), w.sat(w.up())
    tone, gaps, h = WC.detail(w, sh, "Upholstery", pos, 0.00012)
    far = w.fade(*WC.fade_of("Upholstery"))
    sh.col = w.scale(sh.col, w.add(0.88, w.mul(w.m("SUBTRACT", tone, 0.5), 0.3, far)))
    sh.col = w.scale(sh.col, w.m("SUBTRACT", 1.0, w.mul(gaps, 0.2, far)))
    lm = w.lum(sh.col)
    faded = w.mix(w.mix(sh.col, w.comb(lm, lm, lm), 0.5), (198, 192, 176), 0.35)
    sh.col = w.mix(sh.col, faded, w.mul(w.term("fade"), w.add(0.5, w.mul(up, 0.5))))
    worn = w.mul(w.term("worn"), w.add(0.45, w.mul(w.edge(0.015), 0.6), w.mul(up, 0.25)))
    sh.col = w.mix(sh.col, w.scale(sh.col, (0.8, 0.77, 0.7)), w.mul(w.sat(worn), 0.75))   # pale fabric goes grubby
    sh.rough = w.lerp(sh.rough, 0.7, w.sat(worn))
    st = w.patches(pos, 0.07, w.mul(w.term("stain"), 0.18), seed=181.0, detail=2.0, soft=0.35)
    sh.col = w.mix(sh.col, w.scale(sh.col, (0.66, 0.58, 0.44)), w.mul(st, 0.7))
    sh.col = w.mix(sh.col, w.scale(sh.col, (0.72, 0.68, 0.58)), w.mul(w.term("stain"), 0.8))   # dingy all over
    sh.col = w.mix(sh.col, (52, 60, 44), WC.mildew(w, pos, w.term("mildew"), 185.0))


WC.DRESS.update({"trampoline": trampoline, "counter": counter, "galvanised": galvanised, "fabric": fabric, "metal": metal,
                 "gelcoat": gelcoat})

material_index, coverage, used_materials, dressed = WC.material_index, WC.coverage, WC.used_materials, WC.dressed
dress, apply_level, albedo_mode, fade_of = WC.dress, WC.apply_level, WC.albedo_mode, WC.fade_of


def level_amounts(level):
    return WC.level_amounts(level)


def report(material_names):
    """The cards' coverage, her maps and their budget, every level's amounts."""
    r = WC.report(material_names)
    meta_path = os.path.join(OWN_DIR, "lagoon42_detail.json")
    if os.path.exists(meta_path):
        meta = json.load(open(meta_path))
        total = 0.0
        for name in CARDS["maps"]["own"]:
            w, h = meta.get(name, {}).get("px", CARDS["maps"]["own"][name]["px"])
            mb = (w * h * 1.0 + w * h * 0.5) * 4.0 / 3.0 / 2 ** 20
            r["maps_own"][name] = {"px": [w, h], "mb_high": round(mb, 3)}
            total += mb
        r["budget"]["high_mb"] = round(total, 3)
    return r


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    if len(args) >= 2 and args[0].endswith(".blend"):
        import bpy
        bpy.ops.wm.open_mainfile(filepath=args[0])
        lv = args[args.index("--level") + 1] if "--level" in args else "L0"
        names = dress(lv)
        print(f"dressed {len(names)} materials at {lv}: {', '.join(names)}")
        bpy.ops.wm.save_as_mainfile(filepath=args[1])
    else:
        for lv in LEVELS:
            print(lv, json.dumps(level_amounts(lv)))

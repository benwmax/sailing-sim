"""The Lagoon 42's own close-up detail maps (docs/lagoon42-11): the woven mesh of her trampolines and the woven
upholstery of her saloon. Made with numpy (no photos), tileable, sized from the card's real pattern
(textures_lagoon42.json 'maps.own'), written as plain PNGs to Inputs/lagoon42-detail (the folder's .gitattributes keeps
them out of Git LFS, which the cloud cannot push): a normal map (OpenGL) and a mask map each.

    python3 -I Tools/shipkit/lagoon42/textures/textures_lagoon42.py [<out dir>]

  Trampoline  48 x 48 mm, 512 px   mask R opening (1 open), G roughness, B height
  Upholstery  40 x 40 mm, 512 px   mask R tone (the yarns' melange), G weave gaps, B height

The shared library's maps (Inputs/boat-detail: Gelcoat, NonSkid, TeakWeathered, WoodVarnish, Metal, Canvas) are already
resident for the J/22 and cost her nothing. Bluebonnet's generator (Tools/shipkit/jclass/textures.py) supplies the
noise, normal-map and measuring helpers, so her maps are made and checked as the J-Class's and the Catalina's are.
"""
import json
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
ARGS = sys.argv[1:]
sys.path.insert(0, os.path.join(REPO, "Tools", "shipkit", "jclass"))
_argv, sys.argv = sys.argv, sys.argv[:1]          # Bluebonnet's generator reads its own arguments at import
import textures as JT  # noqa: E402
sys.argv = _argv

OUT = ARGS[0] if ARGS and not ARGS[0].startswith("--") else os.path.join(REPO, "Inputs", "lagoon42-detail")
CARDS = json.load(open(os.path.join(HERE, "textures_lagoon42.json")))
OWN = CARDS["maps"]["own"]


def trampoline(card):
    """A knotless square mesh: yarns 2 mm wide (each a twist of PVC-coated filaments, a fine slant on its crown) round
    square openings, the pitch a whole number of cells in the tile, each cell's yarns a touch uneven so the grid is
    not a printed lattice. The opening's height is far below the yarns' (the water or deck seen through it)."""
    tile = card["tile_mm"]
    shape = (card["px"][1], card["px"][0])
    pitch = sum(card["pattern_mm"]["pitch"]) / 2.0
    n = int(round(tile[0] / pitch))                   # cells across the tile (a whole number, so it tiles)
    x, y = JT.grid(shape)
    wx, wy = x * n, y * n
    ix, iy = np.floor(wx).astype(int), np.floor(wy).astype(int)
    fx, fy = wx - ix, wy - iy
    rng = np.random.default_rng(51)
    hole = sum(card["pattern_mm"]["hole"]) / 2.0 / pitch            # the opening's share of the pitch
    jx, jy = 0.04 * rng.standard_normal(n), 0.04 * rng.standard_normal(n)
    half_x = (1.0 - hole) / 2.0 * (1.0 + jx[ix % n])                # half the yarn's width each side of the cell edge
    half_y = (1.0 - hole) / 2.0 * (1.0 + jy[iy % n])
    dx = np.minimum(fx, 1.0 - fx)                                   # distance to the nearest yarn's centre line
    dy = np.minimum(fy, 1.0 - fy)
    yx = np.clip(1.0 - (dx / half_x) ** 2, 0, 1) ** 0.5             # the yarn's round crown across it
    yy = np.clip(1.0 - (dy / half_y) ** 2, 0, 1) ** 0.5
    over = ((ix + iy) % 2) == 0                                     # the yarns cross over and under in turn
    h = np.maximum(yx * np.where(over, 1.0, 0.85), yy * np.where(over, 0.85, 1.0))
    twist = np.where(yx > yy, np.sin(2 * math.pi * (wy * 6 + wx * 0.3)), np.sin(2 * math.pi * (wx * 6 + wy * 0.3)))
    fuzz = JT.spectral_noise(shape, 0.1, 0.4, tile, 52)
    hmm = 0.9 * h + 0.05 * twist * (h > 0.2) + 0.02 * fuzz
    opening = (h < 0.05).astype(float)
    hmm = np.where(opening > 0, -0.6, hmm)                          # through the opening: far below
    rough = JT.unit(0.6 + 0.2 * fuzz + 0.3 * opening)
    sizes = {"hole": (round(float(hole * pitch), 2), card["pattern_mm"]["hole"]),
             "pitch": (JT.peak_mm(h, tile, 1), card["pattern_mm"]["pitch"])}
    return hmm, np.stack([opening, rough, JT.unit(hmm)], -1), tile, sizes


def upholstery(card):
    """A fine basket weave (two yarns over, two under) of slubby melange yarns about 0.8 mm apart: the tone is the
    melange (two shades spun together, so it reads as one soft colour at a metre and grainy up close), the gaps the
    shadows between the yarns, the height their rounded crowns, with each yarn's slubs and a fibrous fuzz."""
    tile = card["tile_mm"]
    shape = (card["px"][1], card["px"][0])
    x, y = JT.grid(shape)
    n = int(round(tile[0] / 0.8))
    wx, wy = x * n, y * n
    ix, iy = np.floor(wx).astype(int), np.floor(wy).astype(int)
    fx, fy = wx - ix, wy - iy
    rng = np.random.default_rng(61)
    pw, pf = rng.random(n) * 2 * math.pi, rng.random(n) * 2 * math.pi
    sl_w = 1.0 + 0.15 * np.cos(2 * math.pi * 5 * y + pw[ix % n])
    sl_f = 1.0 + 0.15 * np.cos(2 * math.pi * 7 * x + pf[iy % n])
    warp = np.clip(1.0 - ((fx - 0.5) / (0.46 * sl_w)) ** 2, 0, 1) ** 0.5
    weft = np.clip(1.0 - ((fy - 0.5) / (0.46 * sl_f)) ** 2, 0, 1) ** 0.5
    over = ((ix // 2 + iy // 2) % 2) == 0             # basket: pairs of yarns over and under
    h = np.where(over, warp * (0.75 + 0.25 * np.sin(math.pi * fy)), weft * (0.75 + 0.25 * np.sin(math.pi * fx)))
    h = np.maximum(h, 0.6 * np.minimum(warp, weft))
    fuzz = JT.spectral_noise(shape, 0.04, 0.15, tile, 62)
    hmm = 0.18 * h + 0.01 * fuzz
    gaps = 1.0 - np.clip(h * 1.5, 0, 1)
    mel = JT.spectral_noise(shape, 0.15, 0.6, tile, 63, aniso=(1.0, 6.0))
    mel2 = JT.spectral_noise(shape, 0.15, 0.6, tile, 64, aniso=(6.0, 1.0))
    tone = JT.unit(np.where(over, mel, mel2) + 0.4 * (np.where(over, sl_w, sl_f) - 1.0) / 0.15)
    sizes = {"weave": (JT.peak_mm(h, tile, 1), card["pattern_mm"]["weave"])}
    return hmm, np.stack([tone, gaps, JT.unit(hmm)], -1), tile, sizes


MAKERS = {"Trampoline": trampoline, "Upholstery": upholstery}


def main():
    os.makedirs(OUT, exist_ok=True)
    meta = {"_about": "The Lagoon 42's own detail maps (docs/lagoon42-11, Tools/shipkit/lagoon42/textures/textures_lagoon42.py);"
                      " each tiles at tile_m (x, y) metres; normals OpenGL. Medium draws none of them."}
    for name, card in OWN.items():
        hmm, m, tile, sizes = MAKERS[name](card)
        nrm = JT.normal_map(hmm, tile)
        JT.save(nrm, os.path.join(OUT, f"T_L42_{name}_N.png"))
        JT.save(m, os.path.join(OUT, f"T_L42_{name}_M.png"))
        h, w = hmm.shape
        meta[name] = {"tile_m": [tile[0] / 1000.0, tile[1] / 1000.0], "px": [w, h],
                      "px_per_mm": round(min(w / tile[0], h / tile[1]), 2), "fade_m": card["fade_m"],
                      "tiling_N": JT.tiling(nrm), "tiling_M": JT.tiling(m), "repeat_N": JT.repeat_share(nrm),
                      "repeat_M": JT.repeat_share(m), "size": JT.size_report(sizes)}
        print(name, json.dumps(meta[name]))
    json.dump(meta, open(os.path.join(OUT, "lagoon42_detail.json"), "w"), indent=1)
    gat = os.path.join(OUT, ".gitattributes")
    if not os.path.exists(gat):
        open(gat, "w").write("# Plain git blobs: cloud sessions cannot upload to Git LFS\n*.png -filter -diff -merge binary\n")


if __name__ == "__main__":
    main()

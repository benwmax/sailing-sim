"""Foam memory preview (docs/foam-memory/): draws the harness's layer (Tools/FoamMemory/main.cpp) top-down the way M_WaterV4
draws it: FOAM_MEMORY_DRAW's veins cut from a string pattern at the quantile that keeps each cell's share, and BUBBLE_GLOW's
paler, turquoise body under fresh water. Not a game shot: no waves, no caps, no sky; flat light. For judging the streaks'
shape and the glow's colour before the Mac builds the material.

  python3 -I Tools/FoamMemory/preview.py <dir with mem-<kn>.f32> <cells> <out.png> <kn> [<kn> ...]

The foam texture's streak channel (T_FoamLace G) is stood in for by value noise stretched 10:1 along the wind and
equalised to a uniform histogram (the shader's cut assumes its quantiles are about linear). Wind toward the top.
"""
import sys

import numpy as np
from PIL import Image, ImageDraw

PIX = 0.125          # metres per pixel
VIEW = 96.0          # metres across
SEA_ALBEDO = np.array([0.08, 0.16, 0.13])      # M_WaterV4 WaterAlbedoSea default
SEA_EXT = np.array([0.62, 0.32, 0.42])         # WaterExtinctionSea default
FOAM = np.array([0.85, 0.88, 0.9])


def value_noise(x, y, seed):
    xi, yi = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
    tx, ty = x - xi, y - yi
    sx, sy = tx * tx * (3 - 2 * tx), ty * ty * (3 - 2 * ty)

    def h(a, b):
        v = (a * 374761393 + b * 668265263 + seed * 2147483647) & 0xFFFFFFFF
        v = ((v ^ (v >> 13)) * 1274126177) & 0xFFFFFFFF
        return (v & 0xFFFF) / 65535.0
    a = h(xi, yi) + sx * (h(xi + 1, yi) - h(xi, yi))
    b = h(xi, yi + 1) + sx * (h(xi + 1, yi + 1) - h(xi, yi + 1))
    return a + sy * (b - a)


def equalise(v):
    order = np.argsort(v, axis=None)
    out = np.empty(v.size)
    out[order] = np.linspace(0.0, 1.0, v.size)
    return out.reshape(v.shape)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def srgb(c):
    c = np.clip(c, 0.0, 1.0)
    return np.where(c <= 0.0031308, 12.92 * c, 1.055 * np.power(c, 1 / 2.4) - 0.055)


def draw(foam, fresh, n):
    px = int(VIEW / PIX)
    # Pixel centres in metres from the layer's centre: rows north (wind toward the top), columns east.
    r = (np.arange(px)[::-1] + 0.5) * PIX - VIEW / 2
    c = (np.arange(px) + 0.5) * PIX - VIEW / 2
    rr, cc = np.meshgrid(r, c, indexing="ij")
    # Bilinear in the layer (cell centres at k + 0.5 m from its corner, the camera at its centre).
    fr, fc = rr + n / 2 - 0.5, cc + n / 2 - 0.5
    r0, c0 = np.floor(fr).astype(int), np.floor(fc).astype(int)
    tr, tc = fr - r0, fc - c0

    def bil(g):
        return ((1 - tr) * ((1 - tc) * g[r0, c0] + tc * g[r0, c0 + 1]) + tr * ((1 - tc) * g[r0 + 1, c0] + tc * g[r0 + 1, c0 + 1]))
    mem_f, mem_fresh = bil(foam), bil(fresh)
    streak = equalise(0.65 * value_noise(rr / 6.0, cc / 0.6, 1) + 0.35 * value_noise(rr / 2.5, cc / 0.25, 2))
    lace = value_noise(rr / 0.4, cc / 0.4, 3)
    dist = np.hypot(rr, cc)
    # FOAM_MEMORY_DRAW (patFade 0: the pattern resolves everywhere in a top-down view this close).
    mem_near = 0.5 * (1 - smoothstep(20.0, 80.0, dist))
    q = 1 - mem_f
    vein = smoothstep(q - 0.12, q + 0.12, streak) * (0.75 + 0.25 * smoothstep(0.1, 0.6, lace))
    pat = np.where(mem_f > 0.03, vein + (mem_f - vein) * mem_near, mem_f)
    drawn = 0.8 * pat
    tone = 0.55 + 0.3 * np.clip(mem_fresh * 1.5, 0, 1)
    # BUBBLE_GLOW.
    bubble = smoothstep(0.1, 0.8, mem_fresh)[..., None]
    bub = np.minimum(np.maximum(1.6 * SEA_ALBEDO, 0.85 * np.exp(-0.9 * SEA_EXT)), 0.9)
    body = SEA_ALBEDO + (bub - SEA_ALBEDO) * 0.75 * bubble
    water = body * 0.55
    col = water + (FOAM * tone[..., None] - water) * drawn[..., None]
    return (srgb(col) * 255 + 0.5).astype(np.uint8)


def main():
    src, n, out = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    knots = sys.argv[4:]
    tiles = []
    for kn in knots:
        raw = np.fromfile(f"{src}/mem-{kn}.f32", dtype=np.float32)
        foam, fresh = raw[: n * n].reshape(n, n), raw[n * n:].reshape(n, n)
        img = Image.fromarray(draw(foam, fresh, n))
        ImageDraw.Draw(img).text((8, 8), f"{kn} kn", fill=(255, 255, 255))
        tiles.append(img)
    w, h = tiles[0].size
    sheet = Image.new("RGB", (len(tiles) * (w + 8) - 8, h), (30, 30, 30))
    for i, t in enumerate(tiles):
        sheet.paste(t, (i * (w + 8), 0))
    sheet.save(out)


if __name__ == "__main__":
    main()

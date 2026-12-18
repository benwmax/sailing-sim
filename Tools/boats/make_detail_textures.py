"""Close-up detail textures for boat surfaces, tileable, built from numpy (no photos).

    python3 Tools/boats/make_detail_textures.py [out dir] [--res 1024] [--canvas-only | --sailcloth-only | --gelcoat-only | --finishes-only]

The baked hero maps carry the boat's own colour, wear and dirt at a few millimetres per texel, which is too coarse for
a helm's-eye camera that sits half a metre over the cockpit. These tile at true scale on top of them, masked by the
baked detail map (T_<Boat>_<Group>_X: R non-skid, G teak, B smooth gelcoat), and fade out with distance:

  T_Detail_NonSkid_N/_M     moulded non-skid, 100 mm tile: 45-degree ribs at 2.28 mm pitch with a faint cross texture
                            (measured, Tools/texloop/refs/nonskid.json); M: R cavity (where grime sits), G top polish (tops worn smooth), B height
  T_Detail_Gelcoat_N/_M     250 mm: orange peel, faint cloth print and buffing arcs. M: R scuffs, G polish variation, B pinholes
  T_Detail_TeakWeathered_N/_M  250 mm along the grain x 125 mm across: weathered teak, the soft early wood eroded
                            between ridges of latewood, open checks; M: R grain luminance, G checks, B height
  T_Detail_Canvas_N/_M     50 mm: woven cushion and cover cloth. M: yarn value, gaps, heathering
  Boat fidelity 1 (M_BoatSurface's shared library, box-projected in the boat's frame):
  T_Detail_Metal_N/_M       100 mm: brushed 316 and anodised extrusions; M: R streaks, G roughness, B pits
  T_Detail_WoodVarnish_N/_M 250 x 125 mm: grain under varnish; M: R grain luminance, G pores, B film thickness
  T_Detail_Rubber_N         80 mm: moulded rubber and PVC stipple
  T_Detail_Braid_N          20 mm: sixteen-plait rope cover, flat
  T_Detail_Sailcloth_N/_M   40 mm: woven Dacron with fold crinkles. M: yarns, warp direction, paired fill

Each texture's real size is in detail_textures.json, so a material tiles it as UV x (metres per UV unit) / tile size.
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image

ARGS = sys.argv[1:]
OUT = ARGS[0] if ARGS and not ARGS[0].startswith("--") else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Inputs", "boat-detail")
RES = int(ARGS[ARGS.index("--res") + 1]) if "--res" in ARGS else 1024
os.makedirs(OUT, exist_ok=True)
RNG = np.random.default_rng(22)


def periodic_noise(res, cells, octaves=4, persistence=0.5, seed=0):
    """Tileable value noise: random lattice values wrapped, bicubic-smoothed through FFT low-pass per octave."""
    rng = np.random.default_rng(seed)
    out = np.zeros((res, res))
    amp, total = 1.0, 0.0
    for o in range(octaves):
        c = cells * 2 ** o
        if c > res:
            break
        lat = rng.random((c, c))
        # upsample with periodic cosine interpolation
        idx = np.arange(res) * c / res
        i0 = np.floor(idx).astype(int)
        f = idx - i0
        f = f * f * (3 - 2 * f)
        i1 = (i0 + 1) % c
        a = lat[i0][:, i0] * (1 - f)[None, :] + lat[i0][:, i1] * f[None, :]
        b = lat[i1][:, i0] * (1 - f)[None, :] + lat[i1][:, i1] * f[None, :]
        out += amp * (a * (1 - f)[:, None] + b * f[:, None])
        total += amp
        amp *= persistence
    return out / total


def normal_map(h, amp_mm, tile_mm_x, tile_mm_y=None):
    tile_mm_y = tile_mm_y or tile_mm_x
    res_y, res_x = h.shape
    hh = h * amp_mm
    dx = (np.roll(hh, -1, 1) - np.roll(hh, 1, 1)) / (2 * tile_mm_x / res_x)
    dy = (np.roll(hh, -1, 0) - np.roll(hh, 1, 0)) / (2 * tile_mm_y / res_y)
    n = np.stack([-dx, dy, np.ones_like(hh)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return ((n * 0.5 + 0.5) * 255 + 0.5).clip(0, 255).astype(np.uint8)


def blur(a, k):
    for ax in (0, 1):
        acc = np.zeros_like(a)
        for d in range(-k, k + 1):
            acc += np.roll(a, d, ax)
        a = acc / (2 * k + 1)
    return a


def save_rgb(a, path):
    Image.fromarray(a if a.dtype == np.uint8 else (np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8), "RGB" if a.ndim == 3 else "L").save(path)


def nonskid():
    """Texture loop (Tools/texloop/refs/nonskid.json): the J/22's moulded non-skid is fine diagonal ribs, not pyramids.
    Measured on Bean's IMG_9272: 2.3 mm pitch (FFT, cam cleat for scale), ribs about 45 degrees to the boat's axis, one
    direction dominant with a faint cross texture. 31 ribs across the 100 mm tile's diagonal wrap it at 2.28 mm."""
    tile = 100.0
    n = 31                                    # u = (x + y) * n: rib period tile / (n * sqrt 2) = 2.28 mm
    y, x = np.meshgrid((np.arange(RES) + 0.5) / RES, (np.arange(RES) + 0.5) / RES, indexing="ij")
    wob = periodic_noise(RES, 16, 3, 0.5, 5) - 0.5            # moulds are hand-laid sheet: the ribs wander a little
    u = (x + y) * n + 0.35 * wob
    v = (x - y) * 2 * n                       # the cross texture, half the rib's period
    fu, fv = u - np.floor(u), v - np.floor(v)
    rib = np.sin(np.pi * fu) ** 1.6                                           # rounded rib, narrow groove
    cross = 0.5 + 0.5 * np.cos(2 * np.pi * fv)
    h = rib * (0.82 + 0.18 * cross)                                           # cross texture at about a quarter
    h = np.minimum(h, 0.9) / 0.9                                              # moulded tops slightly flat
    h = h * (0.92 + 0.08 * periodic_noise(RES, 64, 3, 0.5, 1)) + 0.04 * periodic_noise(RES, 256, 2, 0.5, 2)
    h = np.clip(h, 0, 1)
    cav = np.clip(1 - (1 - h) ** 1.5 * 1.25, 0, 1)                           # R: 0 deep in a groove (grime sits there)
    polish = np.clip((h - 0.78) / 0.22, 0, 1)                                 # G: rib tops, worn smooth first
    save_rgb(normal_map(h, 0.45, tile), os.path.join(OUT, "T_Detail_NonSkid_N.png"))
    save_rgb(np.stack([cav, polish, h], -1), os.path.join(OUT, "T_Detail_NonSkid_M.png"))
    return tile


def gelcoat():
    """Polished GRP. Heights are in mm, including the faint print of the laminate below the resin."""
    tile = 250.0
    y, x = np.indices((RES, RES), dtype=float) / RES
    # Stagger and distort both passes through the mould. Keep the tile periodic.
    def warp(field, amplitude, seed):
        return field + amplitude*(periodic_noise(RES, 7, 3, .46, seed)-.5)

    u, v = warp(x, .021, 41), warp(y, .021, 42)
    envelope = periodic_noise(RES, 5, 4, .47, 51)
    cloth = (np.cos(2*np.pi*40*u) + np.cos(2*np.pi*40*v)) * (.2+.8*envelope)
    peel = blur(periodic_noise(RES, 107, 3, .49, 3), 1)
    peel += .42 * periodic_noise(RES, 67, 3, .44, 21)
    flow = periodic_noise(RES, 14, 4, .39, 44)
    scratches = np.zeros_like(peel)
    # Keep the original generator's random stream for the weathered teak built next.
    # Sweep a few parallel hairs around each curved pass, fading both tips.
    for _ in range(260):
        x0, y0 = RNG.random(2) * RES
        ang = RNG.random() * math.pi
        length = RNG.uniform(10, 120)
        curv = RNG.uniform(-0.01, 0.01)
        steps = int(length * 2)
        grain = RNG.uniform(.3, 1., steps)
        t = np.linspace(0, 1, steps)
        angle = ang + curv * t * length * .5
        scale = RES / 1024
        strength = np.sqrt(np.sin(np.pi*t)) * grain
        for offset, power in ((0, 1), (2.7, .43), (-4.5, .22)):
            xx = x0 + scale*(np.cos(angle)*length*t - np.sin(angle)*offset)
            yy = y0 + scale*(np.sin(angle)*length*t + np.cos(angle)*offset)
            ix, iy = np.floor(xx).astype(int), np.floor(yy).astype(int)
            for dx, dy in ((0,0), (1,0), (0,1), (1,1)):
                weight = (1-abs(xx-ix-dx))*(1-abs(yy-iy-dy))
                np.maximum.at(scratches, ((iy+dy)%RES,(ix+dx)%RES), strength*weight*power)
    # A few shallow pinholes with rolled rims. Keep the mask independent of the
    # base colour so a clean mould does not read like speckled or dirty paint.
    pits = np.zeros_like(peel)
    micro = np.random.default_rng(376)
    for cx, cy, radius in micro.uniform((0,0,.16), (1,1,.47), (38,3)):
        dx, dy = (x-cx+.5)%1-.5, (y-cy+.5)%1-.5
        pits = np.maximum(pits, np.exp(-(dx*dx+dy*dy)*(tile/radius)**2))
    height = .028*peel + .048*flow + .0022*cloth - .008*scratches - .033*pits
    polish = .5 + .64*(envelope-.5) + .26*(flow-.5) + .18*(peel-peel.mean())
    # Encode four times the slope to retain the shallow relief through BC5.
    # Both the common boat shader and the baked hero decode this scale.
    save_rgb(normal_map(height, 4, tile), os.path.join(OUT, "T_Detail_Gelcoat_N.png"))
    save_rgb(np.stack([scratches, polish, pits], -1), os.path.join(OUT, "T_Detail_Gelcoat_M.png"))
    return tile


def teak():
    tl, ta = 250.0, 125.0                       # along the grain (x), across it (y); 4.1 px/mm at 1024 (texture loop: >= 4)
    resx, resy = RES, RES // 2
    y, x = np.meshgrid((np.arange(resy) + 0.5) / resy, (np.arange(resx) + 0.5) / resx, indexing="ij")
    # growth rings cut on the flat: lines across the board that wander, with a little figure
    wander = 0.012 * np.sin(2 * np.pi * (2 * x + 0.3)) + 0.008 * np.sin(2 * np.pi * (5 * x + 2 * y)) \
        + 0.05 * (periodic_noise(max(resx, resy), 6, 3, 0.5, 5)[::2, :] - 0.5)
    rings = (y + wander) * 29                  # ~4.3 mm between rings, Poly Haven teak_veneer (Tools/texloop/refs/wood.json)
    f = rings - np.floor(rings)
    late = np.clip(1 - np.abs(f - 0.15) / 0.12, 0, 1) ** 0.6             # hard latewood band
    early = 1 - late
    erosion = early * 0.75                                                 # weathering wears the early wood down
    fibre = periodic_noise(max(resx, resy), 128, 2, 0.5, 6)[::2, :]
    h = 1 - erosion + 0.08 * fibre
    # checks: thin cracks along the grain
    checks = np.zeros((resy, resx))
    for _ in range(18):
        cy = RNG.random() * resy
        cx = RNG.random() * resx
        ln = RNG.uniform(0.1, 0.45) * resx
        for s in range(int(ln)):
            xi = int(cx + s) % resx
            yi = int(cy + 2.5 * math.sin(s / 40.0)) % resy
            w = 1 - abs(2 * s / ln - 1)
            checks[yi, xi] = max(checks[yi, xi], w)
    checks = np.clip(blur(checks, 1) * 3, 0, 1)
    h = h - 0.9 * checks
    lum = np.clip(0.55 + 0.35 * late - 0.25 * checks + 0.1 * (fibre - 0.5), 0, 1)
    save_rgb(normal_map(h, 0.6, tl, ta), os.path.join(OUT, "T_Detail_TeakWeathered_N.png"))
    save_rgb(np.stack([lum, checks, np.clip(h, 0, 1)], -1), os.path.join(OUT, "T_Detail_TeakWeathered_M.png"))
    return tl, ta


def canvas():
    """Plain weave. Adjacent warp ends go over and under alternating picks.
    Use even counts so the crossing order also matches at the texture edges.
    """
    tile = 50.0
    rng = np.random.default_rng(318)
    y, x = np.mgrid[:RES, :RES]
    u = (x+.5)/RES*60 + .24*(periodic_noise(RES, 8, seed=61)-.5)
    v = (y+.5)/RES*56 + .29*(periodic_noise(RES, 9, seed=62)-.5)

    def yarn(s, count, along):
        idx = np.floor(s).astype(int) % count
        # Flattened strands, each with its own gauge, tint and twist.
        k = s % 1 - .5
        width = rng.uniform(.45, .55, count)[idx]
        crown = np.sqrt(np.clip(1-(k/width)**2, 0, 1))
        filament = np.cos(2*np.pi*(3*k + along*.5 + rng.random(count)[idx]))
        tint = rng.standard_normal(count)[idx]*.074 + .052*filament
        return crown, tint

    warp, tw = yarn(u, 60, v)
    weft, tf = yarn(v, 56, u)
    lift = .5+.5*np.sin(u*np.pi)*np.sin(v*np.pi)
    a, b = warp*(.48+.52*lift), weft*(1-.52*lift)
    top = np.clip(.5+5*(a-b), 0, 1)
    grain = periodic_noise(RES, 220, 3, seed=65)-.5
    height = np.maximum(a,b)
    tint = tw*top + tf*(1-top)
    gaps = (1-height)**2
    h = blur(height,1) + height*(.16*tint + .12*grain)
    tone = .53 + tint + .39*grain + .30*(height-.69)
    save_rgb(normal_map(h, .133, tile), os.path.join(OUT, "T_Detail_Canvas_N.png"))
    # The third channel is a separate scale of colour variation. A larger
    # repeat here avoids projecting a magnified checkerboard of crossings.
    heather = (.48*periodic_noise(RES, 23, 5, seed=318) +
               .35*periodic_noise(RES, 94, 4, seed=319) +
               .17*periodic_noise(RES, 6, 4, seed=320))
    save_rgb(np.stack([tone, gaps, heather], -1), os.path.join(OUT, "T_Detail_Canvas_M.png"))
    return tile


# Boat fidelity phase 1 (docs/boat-fidelity-1): the rest of the shared library's surfaces, each from its own seed so the
# preceding maps remain deterministic. Tiles are along U (x) for the directional ones: the material lays U along the
# part's length.
def metal():
    """Brushed 316 and anodised extrusions, 100 mm tile: fine straight brushing streaks along U, a few longer tool
    lines and pits. M: R streak brightness, G roughness, B pits (where salt sits and tea-staining starts)."""
    tile = 100.0
    rng = np.random.default_rng(31)
    # Periodic tracks of different widths and lengths. A single random
    # value per row produces stripes that run across the entire fitting.
    def tracks(length, width):
        field = rng.standard_normal((RES, RES))
        for axis, radius in enumerate((width, length)):
            freq = np.fft.fftfreq(RES) * (2 * np.pi * radius * RES / 1024)
            kernel = np.exp(-0.5 * freq ** 2)
            field = np.fft.ifft(np.fft.fft(field, axis=axis) *
                                (kernel[:, None] if axis == 0 else kernel), axis=axis).real
        return field / field.std()

    tooth = tracks(19, .45)
    brush = tracks(62, 1.8)
    haze = tracks(94, 12)
    polish = periodic_noise(RES, 6, 4, .58, 33) - .5
    # Interrupted, tapering tool scores and a sparse scattering of pin pits.
    score = np.zeros((RES, RES))
    for _ in range(53):
        y, x = rng.integers(RES, size=2)
        length = int(rng.uniform(.04, .48) * RES)
        t = np.arange(length) / length
        track = y + np.sin(t * math.pi) * rng.uniform(-2, 2)
        for offset in (0, 1):
            row = track.astype(int) + offset
            score[row % RES, (x + np.arange(length)) % RES] += (
                np.sin(math.pi * t) * (1 - np.abs(track - row)))
    pits = np.zeros_like(score)
    for _ in range(95):
        y, x = rng.integers(RES, size=2)
        pits[y, x] = rng.uniform(.4, 1.)
    pits = np.clip(blur(pits, 1) * 6., 0, 1)
    h = .11 * tooth + .15 * brush + .24 * haze - .68 * score - .82 * pits
    streak = .5 + .09 * tooth + .085 * brush + .055 * haze - .19 * score
    rough = .5 + .065 * tooth + .092 * brush + .062 * haze + .38 * polish + .28 * score
    save_rgb(normal_map(h, .016, tile), os.path.join(OUT, "T_Detail_Metal_N.png"))
    save_rgb(np.stack([streak, rough, pits], -1), os.path.join(OUT, "T_Detail_Metal_M.png"))
    return tile


def wood_varnish():
    """Varnished ash or mahogany (tillers, hand rails, washboards), 250 x 125 mm: the grain sits under a glassy film,
    so the colour carries it and the normal only shows the open pores and a faint brush ripple across it.
    M: R grain luminance, G pores, B film thickness (thin over the ridges, where the varnish fails first)."""
    tl, ta = 250.0, 125.0                       # 4.1 px/mm at 1024 (texture loop: >= 4)
    resx, resy = RES, RES // 2
    y, x = np.meshgrid((np.arange(resy) + 0.5) / resy, (np.arange(resx) + 0.5) / resx, indexing="ij")
    wander = 0.02 * np.sin(2 * np.pi * (x + 0.2)) + 0.06 * (periodic_noise(max(resx, resy), 5, 3, 0.5, 41)[::2, :] - 0.5)
    rings = (y + wander) * 40                 # ~3.1 mm rings; with the shader's broad figure the grain measures ~3.6 mm, ash and sapele (Tools/texloop/refs/wood.json)
    f = rings - np.floor(rings)
    late = np.clip(1 - np.abs(f - 0.2) / 0.18, 0, 1) ** 0.8
    rng = np.random.default_rng(42)
    pores = (rng.random((resy, resx)) > 0.985).astype(float)
    pores = np.clip(blur(pores, 0) + np.roll(pores, 1, 1) + np.roll(pores, 2, 1), 0, 1) * (1 - late)   # pores open in the early wood, drawn out along the grain
    ripple = 0.5 + 0.5 * np.sin(2 * np.pi * (x * 37 + 0.3 * periodic_noise(max(resx, resy), 8, 2, 0.5, 43)[::2, :]))
    h = 0.15 * ripple - 0.6 * pores
    lum = np.clip(0.5 + 0.4 * late + 0.1 * (periodic_noise(max(resx, resy), 64, 2, 0.5, 44)[::2, :] - 0.5), 0, 1)
    film = np.clip(1 - 0.6 * late, 0, 1)
    save_rgb(normal_map(h, 0.1, tl, ta), os.path.join(OUT, "T_Detail_WoodVarnish_N.png"))
    save_rgb(np.stack([lum, pores, film], -1), os.path.join(OUT, "T_Detail_WoodVarnish_M.png"))
    return tl, ta


def rubber():
    """Moulded rubber and soft PVC (rub rails, gaskets, hiking straps' backing, fender skins), 80 mm tile: a matt EDM
    stipple from the mould with flow lines."""
    tile = 80.0
    stipple = periodic_noise(RES, 256, 2, 0.6, 51)
    flow = periodic_noise(RES, 6, 3, 0.5, 52)
    h = 0.7 * stipple + 0.3 * np.sin(2 * np.pi * (flow * 3))
    save_rgb(normal_map(h, 0.03, tile), os.path.join(OUT, "T_Detail_Rubber_N.png"))
    return tile


def braid():
    """Sixteen-plait braided rope cover seen flat (coils, tails and the flat rope slots; the live rig lines have their
    own rope textures), 20 mm tile: a herringbone of plaits, each carrying its fibres."""
    tile = 20.0
    n = 8
    y, x = np.meshgrid((np.arange(RES) + 0.5) / RES, (np.arange(RES) + 0.5) / RES, indexing="ij")
    a = (x + y) * n
    b = (x - y) * n
    fa, fb = a - np.floor(a), b - np.floor(b)
    over = ((np.floor(a) + np.floor(b)) % 2) == 0
    plait = np.where(over, np.sin(np.pi * fb), np.sin(np.pi * fa)) ** 0.6
    fibre = np.where(over, np.sin(2 * np.pi * fa * 6), np.sin(2 * np.pi * fb * 6)) * 0.08
    h = plait + fibre
    save_rgb(normal_map(h, 0.5, tile), os.path.join(OUT, "T_Detail_Braid_N.png"))
    return tile


def sailcloth():
    """Woven Dacron sailcloth, 40 mm tile: a tight plain weave (finer than the canvas) under a resin finish, with soft
    crinkles where the cloth has been folded."""
    tile = 40.0
    n = 96
    y, x = np.meshgrid((np.arange(RES) + 0.5) / RES, (np.arange(RES) + 0.5) / RES, indexing="ij")
    wx, wy = x * n, y * n
    ix, iy = np.floor(wx).astype(int), np.floor(wy).astype(int)
    fx, fy = wx - ix, wy - iy
    warp_top = ((ix + iy) % 2) == 0
    hx = np.sin(np.pi * fy) ** 0.7
    hy = np.sin(np.pi * fx) ** 0.7
    weave = np.where(warp_top, np.maximum(hx, 0.7 * hy), np.maximum(hy, 0.7 * hx))
    crinkle = np.abs(periodic_noise(RES, 5, 4, 0.55, 61) - 0.5) * 2
    h = 0.25 * weave - 1.2 * (1 - crinkle) ** 6
    save_rgb(normal_map(h, 0.08, tile), os.path.join(OUT, "T_Detail_Sailcloth_N.png"))
    # Keep the masks registered with the normal. The open spaces darken
    # between yarns, the leading fibre alternates at each crossing and
    # paired reinforcing picks repeat every 12 ends.
    yarn = np.where(warp_top, fy, fx)
    filament = np.cos(yarn * 6*np.pi) * 0.055
    tone = weave * (.92 + filament) + .12 * (periodic_noise(RES, 14, seed=83)-.5)
    direction = np.where(warp_top, hx, -hy) * .5 + .5
    paired = np.maximum(np.where(iy % 12 < 2, hx, 0), np.where(ix % 12 < 2, hy, 0))
    save_rgb(np.stack([tone, direction, paired], -1), os.path.join(OUT, "T_Detail_Sailcloth_M.png"))
    return tile


if "--gelcoat-only" in ARGS:
    gelcoat()
    sys.exit(0)
if "--finishes-only" in ARGS:
    gelcoat()
    metal()
    sys.exit(0)


if "--sailcloth-only" in ARGS:
    sailcloth()
    sys.exit(0)


if "--canvas-only" in ARGS:
    canvas()
    sys.exit(0)


meta = {
    "NonSkid": {"tile_m": [nonskid() / 1000] * 2, "normal_strength": 1.0, "fade_m": [2.0, 6.0]},
    "Gelcoat": {"tile_m": [gelcoat() / 1000] * 2, "normal_strength": 0.25, "fade_m": [1.5, 4.0]},
}
tl, ta = teak()
meta["TeakWeathered"] = {"tile_m": [tl / 1000, ta / 1000], "normal_strength": 1.0, "fade_m": [2.0, 6.0]}
meta["Canvas"] = {"tile_m": [canvas() / 1000] * 2, "normal_strength": 0.8, "fade_m": [1.0, 3.0]}
meta["Metal"] = {"tile_m": [metal() / 1000] * 2, "normal_strength": 1.0, "fade_m": [1.0, 4.0]}
tl, ta = wood_varnish()
meta["WoodVarnish"] = {"tile_m": [tl / 1000, ta / 1000], "normal_strength": 1.0, "fade_m": [1.5, 5.0]}
meta["Rubber"] = {"tile_m": [rubber() / 1000] * 2, "normal_strength": 1.0, "fade_m": [1.0, 3.0]}
meta["Braid"] = {"tile_m": [braid() / 1000] * 2, "normal_strength": 1.0, "fade_m": [0.8, 3.0]}
meta["Sailcloth"] = {"tile_m": [sailcloth() / 1000] * 2, "normal_strength": 0.8, "fade_m": [1.0, 4.0]}
meta["note"] = ("Tile by UV0 x (metres per UV unit, materials.json detail_uv_scale) / tile_m; mask by the baked detail map "
                "T_<Boat>_<Group>_X (R non-skid, G teak, B smooth gelcoat); fade the normal between fade_m[0] and fade_m[1].")
json.dump(meta, open(os.path.join(OUT, "detail_textures.json"), "w"), indent=1)
print("wrote", sorted(os.listdir(OUT)))

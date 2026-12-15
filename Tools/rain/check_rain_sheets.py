"""Gust sheets in the far rain curtains (docs/rain-sheets/): self-checks that need no engine.
python3 -I Tools/rain/check_rain_sheets.py

  text      RAIN_CURTAIN_CODE in scripts/make_materials.py still carries the lines port_band() mirrors, the old veil stays
            the default (Sheets.w < 0), and Sheets/SheetShape are wired RGBA (the code reads .w: "" fails the Metal cook)
  cpp       RainV2.h's constants are the material's defaults (cells, bend, repeat, mean, band gain)
  mean      the band field keeps the old veil's mean 0.55 at every depth (the same rain on screen, only placed differently)
  depth     calm rain (0.85) at least as uneven as the old card veil (relative sd 0.41), troughs not clear at 0.95
  whole     the band repeats exactly over SheetRepeat, so the wrapped travel never jumps
  soft      no steps: the largest change over 1 m is small
  travel    a point the travel downwind sees what the first point saw (the bands go with the wind)
  bend      a band is not a straight line: its position along the wind varies across it by up to the bend
  even      depth 0 is flat

port_*() are numpy copies of the shader lines; the `text` check fails if the shader changes under them. Needs numpy.
"""
import os
import re
import sys

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MATERIALS = os.path.join(ROOT, "scripts", "make_materials.py")
RAINV2 = os.path.join(ROOT, "Source", "SailingSim", "Public", "RainV2.h")

LINES = [
    "float veil = 0.55 + 0.45 * sin(x * 2.1 + sin(x * 0.7 + T * 0.05)) * sin(x * 0.37 + 1.3);",
    "if (Sheets.w >= 0.0)",
    "float2 gm = WP.xy / 100.0;",
    "float gc = dot(gm, float2(-Sheets.y, Sheets.x));",
    "float gk = gc / max(SheetBendCell, 1.0);",
    "float gki = floor(gk);",
    "float gkf = gk - gki;",
    "gkf = gkf * gkf * (3.0 - 2.0 * gkf);",
    "float gbend = lerp(BHASH(float2(gki, 2311.0)), BHASH(float2(gki + 1.0, 2311.0)), gkf);",
    "float gs = dot(gm, Sheets.xy) - Sheets.z + SheetShape.z * (2.0 * gbend - 1.0);",
    "float gna = max(floor(SheetRepeat / max(SheetShape.x, 1.0) + 0.5), 1.0);",
    "float ga = gs * gna / SheetRepeat;",
    "float gai = floor(ga);",
    "float gaf = ga - gai;",
    "gaf = gaf * gaf * (3.0 - 2.0 * gaf);",
    "gai -= gna * floor(gai / gna);",
    "float gai1 = gai + 1.0 >= gna ? 0.0 : gai + 1.0;",
    "float gva = lerp(BHASH(float2(gai, 211.0)), BHASH(float2(gai1, 211.0)), gaf);",
    "float gnb = max(floor(SheetRepeat / max(SheetShape.y, 1.0) + 0.5), 1.0);",
    "float gb = gs * gnb / SheetRepeat + 0.37;",
    "float gbi = floor(gb);",
    "float gbf = gb - gbi;",
    "gbf = gbf * gbf * (3.0 - 2.0 * gbf);",
    "gbi -= gnb * floor(gbi / gnb);",
    "float gbi1 = gbi + 1.0 >= gnb ? 0.0 : gbi + 1.0;",
    "float gvb = lerp(BHASH(float2(gbi, 1211.0)), BHASH(float2(gbi1, 1211.0)), gbf);",
    "float gband = clamp(3.0 * (0.6 * gva + 0.4 * gvb - 0.5), -1.0, 1.0);",
    "veil = 0.55 * (1.0 + Sheets.w * gband);",
    "a = Amount * 0.6 * veil * striae * fall * top * low * edge;",
]
WIRING = [
    '"Sheets": vector(mat, "Sheets", (1, 0, 0, -1),',
    '"SheetShape": vector(mat, "SheetShape", (200, 525, 300, 0),',
    '"SheetRepeat": scalar(mat, "SheetRepeat", 12600.0,',
    '"SheetBendCell": scalar(mat, "SheetBendCell", 3000.0,',
    'connect(n, "RGBA" if name in ("Sheets", "SheetShape") else "", c, name)',
]
CPP = {
    "CurtainSheetRepeatM": 12600.0, "CurtainCellAM": 200.0, "CurtainCellBM": 525.0, "CurtainBendM": 300.0,
    "CurtainBendCellM": 3000.0, "CurtainVeilMean": 0.55, "CurtainBandGain": 3.0,
}
FAILS = []


def check(name, ok, detail):
    print(("PASS " if ok else "FAIL ") + name + ": " + detail)
    if not ok:
        FAILS.append(name)


def norm(t):
    return re.sub(r"\s+", " ", t).strip()


def bhash(x, y):
    """BHASH(float2(x, y)) on integer-valued cells."""
    with np.errstate(over="ignore"):
        ux = np.floor(np.asarray(x, dtype=np.float64) + 0.5).astype(np.int64).astype(np.uint32)
        uy = np.floor(np.asarray(y, dtype=np.float64) + 0.5).astype(np.int64).astype(np.uint32) * np.ones_like(ux)
        k = np.uint32(1103515245)
        qx = k * ((ux >> np.uint32(1)) ^ uy)
        qy = k * ((uy >> np.uint32(1)) ^ ux)
        n = k * (qx ^ (qy >> np.uint32(3)))
    return (n >> np.uint32(8)).astype(np.float64) / 16777216.0


def smooth(f):
    return f * f * (3.0 - 2.0 * f)


def periodic(t, n, seed):
    i = np.floor(t)
    f = smooth(t - i)
    i = i - n * np.floor(i / n)
    i1 = np.where(i + 1.0 >= n, 0.0, i + 1.0)
    return bhash(i, seed) * (1 - f) + bhash(i1, seed) * f


def port_band(gs, cell_a=200.0, cell_b=525.0, rep=12600.0):
    na = max(np.floor(rep / max(cell_a, 1.0) + 0.5), 1.0)
    nb = max(np.floor(rep / max(cell_b, 1.0) + 0.5), 1.0)
    gva = periodic(gs * na / rep, na, 211.0)
    gvb = periodic(gs * nb / rep + 0.37, nb, 1211.0)
    return np.clip(3.0 * (0.6 * gva + 0.4 * gvb - 0.5), -1.0, 1.0)


def port_bend(gc, bend=300.0, cell=3000.0):
    gk = gc / max(cell, 1.0)
    gki = np.floor(gk)
    gkf = smooth(gk - gki)
    v = bhash(gki, 2311.0) * (1 - gkf) + bhash(gki + 1.0, 2311.0) * gkf
    return bend * (2.0 * v - 1.0)


def port_veil(x, y, dx, dy, travel, depth):
    gc = x * -dy + y * dx
    gs = x * dx + y * dy - travel + port_bend(gc)
    return 0.55 * (1.0 + depth * port_band(gs))


def main():
    src = open(MATERIALS, encoding="utf-8").read()
    m = re.search(r'^RAIN_CURTAIN_CODE = """(.*?)"""', src, re.S | re.M)
    cur = norm(m.group(1)) if m else ""
    missing = [l for l in LINES if norm(l) not in cur] + [l for l in WIRING if norm(l) not in norm(src)]
    check("text", cur and not missing, "all mirrored lines and the RGBA wiring present" if not missing else "missing: " + "; ".join(missing))

    h = open(RAINV2, encoding="utf-8").read()
    bad = []
    for name, want in CPP.items():
        mm = re.search(r"constexpr\s+\w+\s+" + name + r"\s*=\s*([0-9.]+)", h)
        if not mm or abs(float(mm.group(1)) - want) > 1e-9:
            bad.append(f"{name} {mm.group(1) if mm else 'missing'} (material {want})")
    check("cpp", not bad, "RainV2.h matches the material's defaults" if not bad else "; ".join(bad))

    s = np.arange(0.0, 12600.0, 0.5)
    for depth in (0.3, 0.85, 0.95):
        v = 0.55 * (1.0 + depth * port_band(s))
        check(f"mean (depth {depth})", abs(v.mean() - 0.55) < 0.02, f"{v.mean():.4f} (old veil 0.55)")
    u = np.linspace(0.0, 1.0, 4000)
    old_sd = np.mean([np.std(0.55 + 0.45 * np.sin((u * 9 + k * 17) * 2.1 + np.sin((u * 9 + k * 17) * 0.7))
                             * np.sin((u * 9 + k * 17) * 0.37 + 1.3)) / 0.55 for k in np.linspace(0.0, 1.0, 50)])
    lo = 0.55 * (1.0 + 0.85 * port_band(s))
    hi = 0.55 * (1.0 + 0.95 * port_band(s))
    check("depth", lo.std() / 0.55 >= old_sd - 1e-3 and hi.min() > 0.02,
          f"relative sd {lo.std() / 0.55:.3f} at 0.85 (old card veil {old_sd:.3f}), thinnest {hi.min():.3f} at 0.95")
    t = np.arange(-20000.0, 30000.0, 13.7)
    check("whole", np.allclose(port_band(t), port_band(t + 12600.0), atol=1e-6), "band(s) = band(s + 12,600 m)")
    step = np.max(np.abs(np.diff(port_band(np.arange(0.0, 12600.0, 1.0)))))
    check("soft", step < 0.06, f"largest 1 m step {step:.3f}")
    dx, dy = 0.6, 0.8
    xs, ys = np.random.default_rng(1).uniform(-20000, 20000, (2, 2000))
    a = port_veil(xs + 250.0 * dx, ys + 250.0 * dy, dx, dy, 250.0, 0.5)
    b = port_veil(xs, ys, dx, dy, 0.0, 0.5)
    check("travel", np.allclose(a, b, atol=1e-6), "the field moves downwind by its travel")
    c = np.arange(-20000.0, 20000.0, 50.0)
    bend = port_bend(c)
    check("bend", bend.std() > 60.0 and np.abs(bend).max() <= 300.0 + 1e-9,
          f"position along the wind varies across it: std {bend.std():.0f} m, max {np.abs(bend).max():.0f} m (bend 300)")
    check("even", np.allclose(port_veil(xs, ys, dx, dy, 777.0, 0.0), 0.55), "depth 0 is 0.55 flat")
    # Band sizes: mean distance between thick bands (upward crossings of the mean) is a few hundred metres.
    bb = port_band(np.arange(0.0, 12600.0, 1.0))
    ups = np.sum((bb[:-1] < 0.0) & (bb[1:] >= 0.0))
    check("spacing", 300.0 < 12600.0 / max(ups, 1) < 1000.0, f"a thick band every {12600.0 / max(ups, 1):.0f} m on average")

    print("ALL PASS" if not FAILS else "FAILED: " + ", ".join(FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())

"""Far rain shafts (docs/rain-curtain-shafts/): self-checks that need no engine.   python3 -I Tools/rain/check_rain_shafts.py

  text      RAIN_CURTAIN_CODE and RAIN_WALL_CODE in scripts/make_materials.py still carry the lines port_*() mirror
  mean      the curtain's striae keep main's mean 0.8 and range 0.6-1.0, the wall's shafts main's 0.85 and 0.7-1.0, so the
            curtains are as dense as before and nothing else needs retuning
  spread    their spread (standard deviation) is within a third of main's: the shafts are as strong, only uneven
  fence     main's striae put one spacing far above its neighbours in the spectrum along the card (the fence); the new ones
            have none standing out (each bin over the median of the bins within +-25%, averaged over 1,000 curtains)
  seeds     two curtains with neighbouring seeds draw different shafts (main's: the same fence, shifted)
  gain      ShaftGain 0 is flat (0.8 / 0.85): -SailingRainShafts=0

port_*() are numpy copies of the shader lines; the `text` check fails if the shader changes under them. Needs numpy.
"""
import os
import re
import sys

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MATERIALS = os.path.join(ROOT, "scripts", "make_materials.py")

CURTAIN_LINES = [
    "float sm = u * 2200.0;",
    "float sid = floor(Seed * 1000.0 + 0.5);",
    "sm += 35.0 * sin(sm * 0.0031 + Seed * 23.0);",
    "float sa = sm / 150.0;",
    "float sai = floor(sa);",
    "float saf = sa - sai;",
    "saf = saf * saf * (3.0 - 2.0 * saf);",
    "float sna = lerp(BHASH(float2(sai, sid)), BHASH(float2(sai + 1.0, sid)), saf);",
    "float sb = sm / 45.0 + 0.37;",
    "float sbi = floor(sb);",
    "float sbf = sb - sbi;",
    "sbf = sbf * sbf * (3.0 - 2.0 * sbf);",
    "float snb = lerp(BHASH(float2(sbi, sid + 1000.0)), BHASH(float2(sbi + 1.0, sid + 1000.0)), sbf);",
    "float striae = clamp(0.8 + 0.58 * ShaftGain * (0.6 * sna + 0.4 * snb - 0.5), 0.6, 1.0);",
]
WALL_LINES = [
    "float wm = UV.x * 40000.0;",
    "wm += 600.0 * sin(wm * 0.00019 + 1.3);",
    "float wa = wm / 2500.0;",
    "float wai = floor(wa);",
    "float waf = wa - wai;",
    "waf = waf * waf * (3.0 - 2.0 * waf);",
    "float wna = lerp(BHASH(float2(wai, 57.0)), BHASH(float2(wai + 1.0, 57.0)), waf);",
    "float wb = wm / 900.0 + 0.41;",
    "float wbi = floor(wb);",
    "float wbf = wb - wbi;",
    "wbf = wbf * wbf * (3.0 - 2.0 * wbf);",
    "float wnb = lerp(BHASH(float2(wbi, 1057.0)), BHASH(float2(wbi + 1.0, 1057.0)), wbf);",
    "float shafts = clamp(0.85 + 0.44 * ShaftGain * (0.6 * wna + 0.4 * wnb - 0.5), 0.7, 1.0);",
]
HASH_LINES = [
    "#define BH_Q(u_) (1103515245u * (((u_) >> 1u) ^ (u_).yx))",
    "#define BH_N(u_) (1103515245u * (BH_Q(u_).x ^ (BH_Q(u_).y >> 3u)))",
    "#define BHASHU(u_) (float(BH_N(u_) >> 8) * (1.0 / 16777216.0))",
    "#define BHASH(c_) BHASHU(uint2(int2(floor((c_) + 0.5))))",
]

FAILS = []


def check(name, ok, detail):
    print(("PASS " if ok else "FAIL ") + name + ": " + detail)
    if not ok:
        FAILS.append(name)


def norm(t):
    return re.sub(r"\s+", " ", t).strip()


def constant(src, name):
    m = re.search(r"^" + name + r' = (?:BOAT_HASH_HLSL \+ )?"""(.*?)"""', src, re.S | re.M)
    return m.group(1) if m else ""


# --- numpy ports -------------------------------------------------------------------------------------------------------
def bhash(x, y):
    """BHASH(float2(x, y)) on integer-valued cells."""
    with np.errstate(over="ignore"):
        ux = np.floor(x + 0.5).astype(np.int64).astype(np.uint32)
        uy = np.floor(y + 0.5).astype(np.int64).astype(np.uint32) * np.ones_like(ux)
        k = np.uint32(1103515245)
        qx = k * ((ux >> np.uint32(1)) ^ uy)
        qy = k * ((uy >> np.uint32(1)) ^ ux)
        n = k * (qx ^ (qy >> np.uint32(3)))
    return (n >> np.uint32(8)).astype(np.float64) / 16777216.0


def smooth(f):
    return f * f * (3.0 - 2.0 * f)


def port_striae(u, seed, gain=1.0):
    sm = u * 2200.0
    sid = np.floor(seed * 1000.0 + 0.5)
    sm = sm + 35.0 * np.sin(sm * 0.0031 + seed * 23.0)
    sa = sm / 150.0
    sai = np.floor(sa)
    saf = smooth(sa - sai)
    sna = bhash(sai, sid) * (1 - saf) + bhash(sai + 1.0, sid) * saf
    sb = sm / 45.0 + 0.37
    sbi = np.floor(sb)
    sbf = smooth(sb - sbi)
    snb = bhash(sbi, sid + 1000.0) * (1 - sbf) + bhash(sbi + 1.0, sid + 1000.0) * sbf
    return np.clip(0.8 + 0.58 * gain * (0.6 * sna + 0.4 * snb - 0.5), 0.6, 1.0)


def port_shafts(x, gain=1.0):
    wm = x * 40000.0
    wm = wm + 600.0 * np.sin(wm * 0.00019 + 1.3)
    wa = wm / 2500.0
    wai = np.floor(wa)
    waf = smooth(wa - wai)
    wna = bhash(wai, 57.0) * (1 - waf) + bhash(wai + 1.0, 57.0) * waf
    wb = wm / 900.0 + 0.41
    wbi = np.floor(wb)
    wbf = smooth(wb - wbi)
    wnb = bhash(wbi, 1057.0) * (1 - wbf) + bhash(wbi + 1.0, 1057.0) * wbf
    return np.clip(0.85 + 0.44 * gain * (0.6 * wna + 0.4 * wnb - 0.5), 0.7, 1.0)


def old_striae(u, seed):
    return 0.8 + 0.2 * np.sin(u * 170.0 + seed * 40.0) * np.sin(u * 61.0 + 2.0)


def old_shafts(x):
    return 0.85 + 0.15 * np.sin(x * 60.0 + 3.0) * np.sin(x * 23.0 + 1.7)


def peak_ratio(profiles, lo, hi):
    """How far one spacing stands out: the mean power spectrum of the profiles, each bin in [lo, hi) over the median of
    its neighbours within +-25% in frequency (a fence is a line; uneven shafts are a smooth slope). The highest such."""
    p = np.mean([np.abs(np.fft.rfft(q - q.mean())) ** 2 for q in profiles], axis=0)
    best = 0.0
    for k in range(lo, hi):
        a, b = max(1, int(k * 0.8)), int(k * 1.25) + 1
        ring = np.concatenate([p[a:k - 1], p[k + 2:b]])
        if ring.size >= 4:
            best = max(best, float(p[k] / max(np.median(ring), 1e-30)))
    return best


def main():
    src = open(MATERIALS, encoding="utf-8").read()
    cur, wall, hsh = norm(constant(src, "RAIN_CURTAIN_CODE")), norm(constant(src, "RAIN_WALL_CODE")), norm(constant(src, "BOAT_HASH_HLSL"))
    missing = [l for l in CURTAIN_LINES if norm(l) not in cur] + [l for l in WALL_LINES if norm(l) not in wall] + \
        [l for l in HASH_LINES if norm(l) not in hsh]
    check("text", not missing and cur and wall, "all mirrored lines present" if not missing else "missing: " + "; ".join(missing))
    uses = ("BOAT_HASH_HLSL + RAIN_CURTAIN_CODE" in src) and ("BOAT_HASH_HLSL + RAIN_WALL_CODE" in src)
    check("text (hash)", uses, "both custom nodes prepend BOAT_HASH_HLSL")
    wired = len(re.findall(r'"ShaftGain": scalar\(mat, "ShaftGain", 1\.0,', src)) == 2 and \
        ("a = Amount * 0.6 * veil * striae * fall * top * low * edge;" in cur) and \
        ("return saturate(Amount * 0.75 * shafts * top * low * edge);" in wall)
    check("text (wiring)", wired, "ShaftGain is an input of both nodes (default 1) and striae/shafts still reach the opacity")

    u = np.linspace(0.0, 1.0, 8192, endpoint=False)
    seeds = np.arange(1000) / 1000.0
    new = [port_striae(u, s) for s in seeds]
    old = [old_striae(u, s) for s in seeds]
    allnew = np.concatenate(new)
    check("mean (curtain)", abs(allnew.mean() - 0.8) < 0.005 and allnew.min() >= 0.6 and allnew.max() <= 1.0,
          f"mean {allnew.mean():.4f} (main 0.8), range {allnew.min():.3f}-{allnew.max():.3f}")
    sn, so = float(np.mean([q.std() for q in new])), float(np.mean([q.std() for q in old]))
    check("spread (curtain)", abs(sn / so - 1.0) < 0.34, f"std {sn:.3f} per card (main {so:.3f})")
    # Bins: card 2,200 m over 8192 samples; bin k = period 2200/k m. 2..2200 covers 1.1 km down to 1 m.
    rn, ro = peak_ratio(new, 2, 2200), peak_ratio(old, 2, 2200)
    check("fence (curtain)", rn < 10.0 and ro > 100.0, f"strongest spacing / median: {rn:.1f} (main {ro:.0f})")
    cn = float(np.mean([np.corrcoef(new[i], new[i + 1])[0, 1] for i in range(0, 998, 7)]))
    co = float(np.mean([abs(np.corrcoef(np.abs(np.fft.rfft(old[i] - 0.8)), np.abs(np.fft.rfft(old[i + 1] - 0.8)))[0, 1])
                        for i in range(0, 998, 7)]))
    check("seeds (curtain)", abs(cn) < 0.15, f"neighbouring seeds correlate {cn:+.3f} (main's spectra {co:.2f}: the same fence)")
    check("gain (curtain)", np.allclose(port_striae(u, 0.37, 0.0), 0.8), "ShaftGain 0 = 0.8 flat")

    x = np.linspace(0.0, 1.0, 65536, endpoint=False)
    wn, wo = port_shafts(x), old_shafts(x)
    check("mean (wall)", abs(wn.mean() - 0.85) < 0.01 and wn.min() >= 0.7 and wn.max() <= 1.0,
          f"mean {wn.mean():.4f} (main 0.85), range {wn.min():.3f}-{wn.max():.3f}")
    check("spread (wall)", abs(wn.std() / wo.std() - 1.0) < 0.34, f"std {wn.std():.3f} (main {wo.std():.3f})")
    # Wall: 40 km; bin k = period 40000/k m; 4..400 covers 10 km down to 100 m. One wall, one periodogram: its bins
    # scatter (the max of ~400 noisy ratios reaches ~10), so the bar is a fifth of main's line, not an absolute.
    rwn, rwo = peak_ratio([wn], 4, 400), peak_ratio([wo], 4, 400)
    check("fence (wall)", rwn < rwo / 5.0, f"strongest spacing / median: {rwn:.0f} (main {rwo:.0f})")
    check("gain (wall)", np.allclose(port_shafts(x[:100], 0.0), 0.85), "ShaftGain 0 = 0.85 flat")

    print("ALL PASS" if not FAILS else "FAILED: " + ", ".join(FAILS))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())

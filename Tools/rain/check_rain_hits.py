"""Rain hits on the water (docs/rain-hits/): self-checks that need no engine.   python3 -I Tools/rain/check_rain_hits.py

  text      RAIN_HITS_CODE in scripts/make_materials.py still carries the lines port() mirrors, and its constants match
            RainHits.h (cells, lives, shares, the wind's half point, the stipple cell and life, the far veil, the tiers)
  counts    HitsPerM2S's closed form equals the integral of Marshall and Palmer's drops times their fall speed, and gives
            the plan's table (1, 5, 18, 50 mm/h)
  classic   with RainHits.x 0 the new block adds nothing and the far tint is the old 0.10 Rain; dry weather adds nothing
  rate      over many cells and lives the shader lights as many ring cells and specks as RainHits.h says, for each tier
  bounded   a ring never crosses its cell's edge with any strength, and the slope it adds never passes 0.34 x gain
  wind      the rings' slopes fall with the local wind as Quiet says (half at 7 kn, a fifth at 14); debug ignores it
  handover  where the rings are not drawn (past the reach, or a wide pixel) their roughness is, and the far veil takes
            over from the specks

port() is a scalar Python copy of RAIN_HITS_CODE, line for line; the `text` check fails if the shader changes under it.
"""
import math
import os
import random
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MATERIALS = os.path.join(ROOT, "scripts", "make_materials.py")
HITS_H = os.path.join(ROOT, "Source", "SailingSim", "Public", "RainHits.h")

# The lines of RAIN_HITS_CODE that port() mirrors (whitespace-normalised).
MIRRORED = [
    "float rainFar = 0.10 * Rain;",
    "float rhFoot = max(min(length(rhDx), length(rhDy)), max(length(rhDx), length(rhDy)) / 16.0);",
    "[branch] if (Rain > 0.01 && RainHits.x > 0.0)",
    "float rhKn = rough * 8.0 / 0.5144;",
    "float rhQuiet = lerp(1.0 / (1.0 + (rhKn / 7.0) * (rhKn / 7.0)), 1.0, step(0.5, RainHits.w));",
    "float rhOpen = 1.0 - saturate(wakeFoam * 2.0);",
    "float rhSee = lerp(1.0 - smoothstep(0.012, 0.03, rhFoot), 1.0, step(0.5, RainHits.w));",
    "float rhDrawn = rhSee * saturate((RainHitsP.y - dist) / (0.5 * RainHitsP.y));",
    "float rhAmp = 0.34 * RainHits.x * rhQuiet * rhOpen;",
    "[branch] if (rhDrawn > 0.01)",
    "for (int rl = 0; rl < 3; rl++)",
    "[branch] if (rl < RainHitsP.x - 0.5)",
    "float rk = rl / max(RainHitsP.x - 1.0, 1.0);",
    "float rc = 0.35 + 0.25 * step(0.25, rk) + 0.4 * step(0.75, rk);",
    "float rlife = 0.8 + 0.3 * step(0.25, rk) + 0.3 * step(0.75, rk);",
    "float rshare = lerp(0.6 - 0.2 * step(0.5, rk), 0.5 - 0.2 * step(0.25, rk) - 0.1 * step(0.75, rk), step(2.5, RainHitsP.x));",
    "float2 rq = p.xy / rc + rl * float2(0.37, 0.61);",
    "float2 rId = floor(rq);",
    "float2 rIdW = fmod(rId, 289.0);",
    "float rt = T / rlife + WHASH(rIdW + rl * float2(17.0, 59.0));",
    "float rEpoch = fmod(floor(rt), 61.0);",
    "float rAge = frac(rt);",
    "float rHa = WHASH(rIdW + float2(rEpoch * 3.0 + 7.0, rEpoch + rl * 31.0));",
    "float rHb = WHASH(rIdW + float2(rEpoch + 113.0, rEpoch * 5.0 + rl * 13.0));",
    "float2 rCentre = rId + 0.5 + 0.4 * float2(rHb - 0.5, frac(rHb * 13.1) - 0.5);",
    "float rHit = step(rHa, rshare * RainHits.y * rc * rc * rlife);",
    "float2 rOff = (rq - rCentre) * rc;",
    "float rr = length(rOff);",
    "float rFront = rc * (0.05 + 0.37 * rAge);",
    "float rLam = 0.035 + 0.035 * rAge;",
    "float rEdge = saturate((0.5 - max(abs(rq.x - rId.x - 0.5), abs(rq.y - rId.y - 0.5))) * 10.0);",
    "float rEnv = saturate(1.0 - abs(rr - rFront) / (1.5 * rLam)) * (1.0 - rAge) * (1.0 - rAge) * smoothstep(0.0, 0.08, rAge);",
    "float rRing = sin((rr - rFront) * 6.2831853 / rLam) * rEnv * rEdge * rHit;",
    "rhS += rOff / max(rr, 1e-3) * rRing * rhAmp * rhDrawn;",
    "rainSplash = max(rainSplash, 0.6 * (1.0 - smoothstep(0.008, 0.02, rr)) * saturate(1.0 - rAge * rlife / 0.08) * rHit * rhDrawn);",
    "rhVar = 0.009 * RainHits.x * rhQuiet * rhQuiet * rhOpen * saturate(RainHits.y / 20.0) * (1.0 - 0.5 * rhDrawn);",
    "float rsWide = max(length(rhDx), length(rhDy));",
    "float rsSee = lerp(1.0 - smoothstep(0.04, 0.09, rsWide), 1.0, step(0.5, RainHits.w));",
    "float rsDrawn = rsSee * saturate((RainHitsP.w - dist) / (0.25 * RainHitsP.w));",
    "[branch] if (rsDrawn > 0.01)",
    "for (int rj = 0; rj < 2; rj++)",
    "[branch] if (rj < RainHitsP.z - 0.5)",
    "float2 pTurn = float2(0.8 - 0.52 * rj, 0.6 + 0.36 * rj);",
    "float2 pq = float2(p.x * pTurn.x - p.y * pTurn.y, p.x * pTurn.y + p.y * pTurn.x) / 0.06 + 5.3 + rj * float2(0.41, 0.73);",
    "float2 pId = floor(pq);",
    "float2 pIdW = fmod(pId, 289.0);",
    "float pt = T / 0.07 + WHASH(pIdW + rj * float2(23.0, 71.0));",
    "float sEpoch = fmod(floor(pt), 61.0);",
    "float sAge = frac(pt);",
    "float sHa = WHASH(pIdW + float2(sEpoch * 5.0 + 3.0, sEpoch + rj * 37.0));",
    "float sHb = WHASH(pIdW + float2(sEpoch + 131.0, sEpoch * 7.0 + rj * 11.0));",
    "float2 sCentre = pId + 0.5 + 0.6 * float2(sHb - 0.5, frac(sHb * 17.3) - 0.5);",
    "float sHit = step(sHa, RainHits.z * 0.0036 * 0.07 / max(RainHitsP.z, 1.0));",
    "float2 sOff = (pq - sCentre) * 0.06;",
    "float pr = length(sOff);",
    "float sSz = frac(sHb * 31.7);",
    "float sRad = 0.005 + 0.007 * sSz * sSz * sSz;",
    "float sVis = lerp(saturate(2.0 * sRad / max(rsWide, 1e-4)), 1.0, step(0.5, RainHits.w));",
    "rainSplash = max(rainSplash, RainHits.x * 0.55 * lerp(0.45, 1.0, sSz) * sVis * (1.0 - smoothstep(0.4 * sRad, sRad, pr)) * (1.0 - sAge) * sHit * rsDrawn);",
    "float sPock = smoothstep(0.0, sRad, pr) * (1.0 - smoothstep(sRad, 2.2 * sRad, pr)) * sHit;",
    "rhS += sOff / max(pr, 1e-3) * sPock * 0.6 * RainHits.x * lerp(0.4, 1.0, rhQuiet) * rhOpen * rsDrawn;",
    "rhVar += 0.006 * RainHits.x * rhOpen * saturate(RainHits.z / 2000.0);",
    "float rfDrawn = saturate((dist - 4.0) / 4.0) * saturate((RainHitsP.w - dist) / (0.25 * RainHitsP.w));",
    "float2 rfRel = p.xy - (floor(cam.xy / 2.0) * 2.0 + 1.0);",
    "float rfD = max(length(rfRel), 1.0);",
    "float rfH = max(abs(cam.z - p.z), 0.3);",
    "float2 fq = float2(atan2(rfRel.y, rfRel.x), rfH / rfD) / 0.006;",
    "float2 fId = floor(fq);",
    "float2 fIdW = fmod(fId + 2048.0, 289.0);",
    "float ft = T / 0.09 + WHASH(fIdW);",
    "float fEpoch = fmod(floor(ft), 61.0);",
    "float fAge = frac(ft);",
    "float fHa = WHASH(fIdW + float2(fEpoch * 5.0 + 3.0, fEpoch + 41.0));",
    "float fHb = WHASH(fIdW + float2(fEpoch + 151.0, fEpoch * 7.0 + 19.0));",
    "float2 fC = fId + 0.5 + 0.5 * float2(fHb - 0.5, frac(fHb * 17.3) - 0.5);",
    "float fHit = step(fHa, min(RainHits.y * 0.09 * 3.6e-5 * rfD * rfD * rfD / rfH, 0.3 * sqrt(saturate(RainHits.y / 300.0))));",
    "float fSz = frac(fHb * 31.7);",
    "rainSplash = max(rainSplash, RainHits.x * lerp(0.2, 0.5, fSz) * (1.0 - smoothstep(0.12, 0.3 + 0.15 * fSz, length(fq - fC))) * (1.0 - fAge) * fHit * rfDrawn);",
    "rainFar = min(RainHits.z * 4.0e-5, 0.12) * RainHits.x * (1.0 - 0.6 * rsDrawn);",
    "float rmLow = saturate(1.0 - 1.5 * abs(cam.z - p.z) / max(dist, 1.0));",
    "rainMist = 0.22 * RainLineA.w * RainHits.x * saturate((RainHits.z - 1500.0) / 2500.0) * (1.0 - exp(-dist / 30.0)) * rmLow;",
    "rainFar += rainMist;",
]

# RAIN_LINE_CODE (step 2), mirrored by rain_line() below and by SailingRainLine::Amount.
LINE_MIRRORED = [
    "float rlT = smoothstep(-max(RainLine.w, 1.0), max(RainLine.w, 1.0), dot(p.xy, RainLine.xy) - RainLine.z);",
    "float rlOn = step(0.5, RainLine.w);",
    "Rain = lerp(Rain, lerp(RainLineA.x, RainLineB.x, rlT), rlOn);",
    "RainHits.yz = lerp(RainHits.yz, lerp(RainLineA.yz, RainLineB.yz, rlT), rlOn);",
]


def frac(x):
    return x - math.floor(x)


def saturate(x):
    return min(max(x, 0.0), 1.0)


def smoothstep(a, b, x):
    t = saturate((x - a) / (b - a))
    return t * t * (3.0 - 2.0 * t)


def lerp(a, b, t):
    return a + (b - a) * t


def fmod(a, b):
    return math.fmod(a, b)


def whash(cx, cy):
    """make_materials.py WHASH: WHASH12(frac(float3(c.xyx) * 0.1031))."""
    x, y, z = frac(cx * 0.1031), frac(cy * 0.1031), frac(cx * 0.1031)
    d = x * (y + 33.33) + y * (z + 33.33) + z * (x + 33.33)
    return frac((x + y + 2.0 * d) * (z + d))


def rain_line(px, py, rain, hits, line, a, b):
    """RAIN_LINE_CODE at one pixel: the local rain and hits. line = RainLine, a and b = RainLineA and RainLineB."""
    t = smoothstep(-max(line[3], 1.0), max(line[3], 1.0), px * line[0] + py * line[1] - line[2])
    on = 1.0 if line[3] >= 0.5 else 0.0
    rain = lerp(rain, lerp(a[0], b[0], t), on)
    return rain, (hits[0], lerp(hits[1], lerp(a[1], b[1], t), on), lerp(hits[2], lerp(a[2], b[2], t), on), hits[3])


def port(px, py, T, rough, wake_foam, dist, foot, rain, hits, plan, events=None, wide=None, cam_h=1.5, mist=0.0):
    """RAIN_HITS_CODE at one pixel. hits = RainHits (x, y, z, w), plan = RainHitsP. Returns (rhS.x, rhS.y, rhVar, rainFar,
    rainSplash). events, if given, collects (kind, layer, cell x, cell y, epoch, hit, edge, age) per cell visited."""
    sx = sy = 0.0
    rh_var = 0.0
    rain_far = 0.10 * rain
    splash = 0.0
    if wide is None:
        wide = foot
    if rain > 0.01 and hits[0] > 0.0:
        kn = rough * 8.0 / 0.5144
        quiet = 1.0 if hits[3] > 0.5 else 1.0 / (1.0 + (kn / 7.0) * (kn / 7.0))
        open_ = 1.0 - saturate(wake_foam * 2.0)
        see = 1.0 if hits[3] > 0.5 else 1.0 - smoothstep(0.012, 0.03, foot)
        drawn = see * saturate((plan[1] - dist) / (0.5 * plan[1]))
        amp = 0.34 * hits[0] * quiet * open_
        if drawn > 0.01:
            for rl in range(3):
                if rl < plan[0] - 0.5:
                    rk = rl / max(plan[0] - 1.0, 1.0)
                    rc = 0.35 if rk < 0.25 else (0.6 if rk < 0.75 else 1.0)
                    rlife = 0.8 if rk < 0.25 else (1.1 if rk < 0.75 else 1.4)
                    rshare = (0.6 if rk < 0.5 else 0.4) if plan[0] < 2.5 else (0.5 if rk < 0.25 else (0.3 if rk < 0.75 else 0.2))
                    qx, qy = px / rc + rl * 0.37, py / rc + rl * 0.61
                    ix, iy = math.floor(qx), math.floor(qy)
                    wx, wy = fmod(ix, 289.0), fmod(iy, 289.0)
                    rt = T / rlife + whash(wx + rl * 17.0, wy + rl * 59.0)
                    epoch = fmod(math.floor(rt), 61.0)
                    age = frac(rt)
                    ha = whash(wx + epoch * 3.0 + 7.0, wy + epoch + rl * 31.0)
                    hb = whash(wx + epoch + 113.0, wy + epoch * 5.0 + rl * 13.0)
                    cx, cy = ix + 0.5 + 0.4 * (hb - 0.5), iy + 0.5 + 0.4 * (frac(hb * 13.1) - 0.5)
                    hit = 1.0 if rshare * hits[1] * rc * rc * rlife >= ha else 0.0
                    ox, oy = (qx - cx) * rc, (qy - cy) * rc
                    rr = math.hypot(ox, oy)
                    front = rc * (0.05 + 0.37 * age)
                    lam = 0.035 + 0.035 * age
                    edge = saturate((0.5 - max(abs(qx - ix - 0.5), abs(qy - iy - 0.5))) * 10.0)
                    env = saturate(1.0 - abs(rr - front) / (1.5 * lam)) * (1.0 - age) * (1.0 - age) * smoothstep(0.0, 0.08, age)
                    ring = math.sin((rr - front) * 6.2831853 / lam) * env * edge * hit
                    sx += ox / max(rr, 1e-3) * ring * amp * drawn
                    sy += oy / max(rr, 1e-3) * ring * amp * drawn
                    splash = max(splash, 0.6 * (1.0 - smoothstep(0.008, 0.02, rr)) * saturate(1.0 - age * rlife / 0.08) * hit * drawn)
                    if events is not None:
                        events.append(("ring", rl, ix, iy, math.floor(rt), hit, edge, age, abs(ring)))
        rh_var = 0.009 * hits[0] * quiet * quiet * open_ * saturate(hits[1] / 20.0) * (1.0 - 0.5 * drawn)
        s_see = 1.0 if hits[3] > 0.5 else 1.0 - smoothstep(0.04, 0.09, wide)
        s_drawn = s_see * saturate((plan[3] - dist) / (0.25 * plan[3]))
        if s_drawn > 0.01:
            for rj in range(2):
                if rj < plan[2] - 0.5:
                    tc, ts = 0.8 - 0.52 * rj, 0.6 + 0.36 * rj
                    qx, qy = (px * tc - py * ts) / 0.06 + 5.3 + rj * 0.41, (px * ts + py * tc) / 0.06 + 5.3 + rj * 0.73
                    ix, iy = math.floor(qx), math.floor(qy)
                    wx, wy = fmod(ix, 289.0), fmod(iy, 289.0)
                    pt = T / 0.07 + whash(wx + rj * 23.0, wy + rj * 71.0)
                    epoch = fmod(math.floor(pt), 61.0)
                    age = frac(pt)
                    ha = whash(wx + epoch * 5.0 + 3.0, wy + epoch + rj * 37.0)
                    hb = whash(wx + epoch + 131.0, wy + epoch * 7.0 + rj * 11.0)
                    cx, cy = ix + 0.5 + 0.6 * (hb - 0.5), iy + 0.5 + 0.6 * (frac(hb * 17.3) - 0.5)
                    hit = 1.0 if hits[2] * 0.0036 * 0.07 / max(plan[2], 1.0) >= ha else 0.0
                    ox, oy = (qx - cx) * 0.06, (qy - cy) * 0.06
                    pr = math.hypot(ox, oy)
                    sz = frac(hb * 31.7)
                    rad = 0.005 + 0.007 * sz * sz * sz
                    vis = 1.0 if hits[3] > 0.5 else saturate(2.0 * rad / max(wide, 1e-4))
                    splash = max(splash, hits[0] * 0.55 * lerp(0.45, 1.0, sz) * vis * (1.0 - smoothstep(0.4 * rad, rad, pr)) * (1.0 - age) * hit * s_drawn)
                    pock = smoothstep(0.0, rad, pr) * (1.0 - smoothstep(rad, 2.2 * rad, pr)) * hit
                    k = pock * 0.6 * hits[0] * lerp(0.4, 1.0, quiet) * open_ * s_drawn
                    sx += ox / max(pr, 1e-3) * k
                    sy += oy / max(pr, 1e-3) * k
                    if events is not None:
                        events.append(("speck", rj, ix, iy, math.floor(pt), hit, 1.0, age, 0.0))
        rh_var += 0.006 * hits[0] * open_ * saturate(hits[2] / 2000.0)
        f_drawn = saturate((dist - 4.0) / 4.0) * saturate((plan[3] - dist) / (0.25 * plan[3]))
        if f_drawn > 0.01:
            camx, camy = px - dist, py
            relx, rely = px - (math.floor(camx / 2.0) * 2.0 + 1.0), py - (math.floor(camy / 2.0) * 2.0 + 1.0)
            fd = max(math.hypot(relx, rely), 1.0)
            fh = max(abs(cam_h), 0.3)
            qx, qy = math.atan2(rely, relx) / 0.006, fh / fd / 0.006
            ix, iy = math.floor(qx), math.floor(qy)
            wx, wy = fmod(ix + 2048.0, 289.0), fmod(iy + 2048.0, 289.0)
            ft = T / 0.09 + whash(wx, wy)
            epoch = fmod(math.floor(ft), 61.0)
            age = frac(ft)
            ha = whash(wx + epoch * 5.0 + 3.0, wy + epoch + 41.0)
            hb = whash(wx + epoch + 151.0, wy + epoch * 7.0 + 19.0)
            cx, cy = ix + 0.5 + 0.5 * (hb - 0.5), iy + 0.5 + 0.5 * (frac(hb * 17.3) - 0.5)
            chance = min(hits[1] * 0.09 * 3.6e-5 * fd * fd * fd / fh, 0.3 * math.sqrt(saturate(hits[1] / 300.0)))
            hit = 1.0 if chance >= ha else 0.0
            sz = frac(hb * 31.7)
            splash = max(splash, hits[0] * lerp(0.2, 0.5, sz) * (1.0 - smoothstep(0.12, 0.3 + 0.15 * sz, math.hypot(qx - cx, qy - cy))) * (1.0 - age) * hit * f_drawn)
            if events is not None:
                events.append(("fizz", 0, ix, iy, math.floor(ft), hit, 1.0, age, 0.0))
        rain_far = min(hits[2] * 4.0e-5, 0.12) * hits[0] * (1.0 - 0.6 * s_drawn)
        rm_low = saturate(1.0 - 1.5 * abs(cam_h) / max(dist, 1.0))
        rain_far += 0.22 * mist * hits[0] * saturate((hits[2] - 1500.0) / 2500.0) * (1.0 - math.exp(-dist / 30.0)) * rm_low
    return sx, sy, rh_var, rain_far, splash


# RainHits.h, in Python.
def hits_per_m2s(mmh, min_mm):
    if mmh <= 0.0:
        return 0.0
    lam = 4.1 * mmh ** -0.21
    return max(8000.0 * (9.65 * math.exp(-lam * min_mm) / lam - 10.3 * math.exp(-(lam + 0.6) * min_mm) / (lam + 0.6)), 0.0)


def ring_k(sizes, i):
    return i / max(sizes - 1.0, 1.0)


def ring_cell(sizes, i):
    k = ring_k(sizes, i)
    return 0.35 if k < 0.25 else 0.6 if k < 0.75 else 1.0


def ring_life(sizes, i):
    k = ring_k(sizes, i)
    return 0.8 if k < 0.25 else 1.1 if k < 0.75 else 1.4


def ring_share(sizes, i):
    k = ring_k(sizes, i)
    return (0.6 if k < 0.5 else 0.4) if sizes < 3 else (0.5 if k < 0.25 else 0.3 if k < 0.75 else 0.2)


def ring_chance(ring_hits, sizes, i):
    return saturate(ring_share(sizes, i) * ring_hits * ring_cell(sizes, i) ** 2 * ring_life(sizes, i))


def stipple_chance(stipple_hits, layers):
    return saturate(stipple_hits * 0.06 * 0.06 * 0.07 / max(layers, 1))


TIERS = {1: (2.0, 12.0, 1.0, 30.0), 2: (3.0, 15.0, 2.0, 40.0), 3: (3.0, 20.0, 2.0, 60.0)}

failures = []


def check(name, ok, detail=""):
    print(("ok    " if ok else "FAIL  ") + name + ((": " + detail) if detail else ""))
    if not ok:
        failures.append(name)


def norm(s):
    return re.sub(r"\s+", " ", s).strip()


def main():
    src = open(MATERIALS, encoding="utf-8").read()
    m = re.search(r'RAIN_HITS_CODE = """(.*?)"""', src, re.S)
    check("text: RAIN_HITS_CODE found", m is not None)
    if not m:
        return 1
    code = norm(m.group(1))
    missing = [line for line in MIRRORED if norm(line) not in code]
    check("text: every mirrored line is in the shader", not missing, "; ".join(missing[:3]))
    check("text: the shade splices RAIN_HITS_CODE in", '""" + RAIN_HITS_CODE + """' in src)
    check("text: the classic rings run only at gain 0", "[branch] if (Rain > 0.01 && RainHits.x <= 0.0 && dist < 80.0)" in src)
    check("text: the hits go on after the smoothing", re.search(r"slopeVar \*= 1\.0 - 0\.92 \* smoothing;\n(//[^\n]*\n)*sx \+= rhS\.x; sy \+= rhS\.y;\nslopeVar \+= rhVar;", src) is not None)
    check("text: the far veil replaces the flat tint", "+ rainFar + splashSeen);" in src and "+ 0.10 * Rain + splashSeen" not in src)
    check("text: no ternary in the shader (bare-literal branches are doubles to DXC: the Metal cook fails on FP64)", "?" not in m.group(1))
    check("text: both vectors wired by RGBA", 'connect(vector(mat, "RainHits", (0, 0, 0, 0), -1800, 1050), "RGBA", shade, "RainHits")' in src
          and 'connect(vector(mat, "RainHitsP", (2, 12, 1, 30), -1800, 1100), "RGBA", shade, "RainHitsP")' in src)
    h = open(HITS_H, encoding="utf-8").read()
    for needle in ["StippleCellM = 0.06", "StippleLifeS = 0.07", "QuietHalfKn = 7.0", "RingDropMm = 2.0", "StippleDropMm = 1.0",
                   "K < 0.25 ? 0.35 : K < 0.75 ? 0.6 : 1.0", "K < 0.25 ? 0.8 : K < 0.75 ? 1.1 : 1.4",
                   "Sizes < 3 ? (K < 0.5 ? 0.6 : 0.4) : (K < 0.25 ? 0.5 : K < 0.75 ? 0.3 : 0.2)", "StippleHits * 4.0e-5, 0.12",
                   "T.RingSizes = 3; T.RingReachM = 20.f; T.StippleLayers = 2; T.StippleReachM = 60.f;",
                   "T.RingSizes = 3; T.RingReachM = 15.f; T.StippleLayers = 2; T.StippleReachM = 40.f;",
                   "int32 RingSizes = 2;", "float RingReachM = 12.f;", "int32 StippleLayers = 1;", "float StippleReachM = 30.f;",
                   "4.1 * FMath::Pow(MmH, -0.21)", "9.65 * FMath::Exp(-L * MinDropMm) / L - 10.3 * FMath::Exp(-(L + 0.6) * MinDropMm) / (L + 0.6)"]:
        check("text: RainHits.h has '%s'" % needle[:48], needle in h)
    check("text: 0.0036 is the stipple cell's area", abs(0.06 * 0.06 - 0.0036) < 1e-12)

    # counts: the closed form against the integral.
    table = {1.0: (153, 4), 5.0: (728, 56), 18.0: (1989, 295), 50.0: (3953, 882)}
    for mmh, (over1, over2) in table.items():
        lam = 4.1 * mmh ** -0.21
        for d0, want in ((1.0, over1), (2.0, over2)):
            n, top = 20000, 12.0
            step = (top - d0) / n
            total = sum(8000.0 * math.exp(-lam * (d0 + (i + 0.5) * step)) * (9.65 - 10.3 * math.exp(-0.6 * (d0 + (i + 0.5) * step))) * step for i in range(n))
            got = hits_per_m2s(mmh, d0)
            check("counts: %.0f mm/h over %.0f mm" % (mmh, d0), abs(got - total) < 0.002 * total + 0.01 and abs(got - want) < 0.02 * want + 0.6,
                  "%.1f (integral %.1f, plan %d)" % (got, total, want))

    # classic and dry.
    rnd = random.Random(7)
    worst = 0.0
    for _ in range(400):
        px, py, T = rnd.uniform(-500, 500), rnd.uniform(-500, 500), rnd.uniform(0, 4000)
        r = port(px, py, T, 0.3, 0.0, 5.0, 0.004, 0.6, (0.0, 295.0, 1989.0, 0.0), TIERS[2])
        worst = max(worst, abs(r[0]), abs(r[1]), abs(r[2]), abs(r[3] - 0.06), r[4])
        r = port(px, py, T, 0.3, 0.0, 5.0, 0.004, 0.0, (1.0, 0.0, 0.0, 0.0), TIERS[2])
        worst = max(worst, abs(r[0]), abs(r[1]), abs(r[2]), abs(r[3]), r[4])
    check("classic: gain 0 and dry weather add nothing (far tint 0.10 Rain)", worst < 1e-12)

    # rate: cells lit as often as RainHits.h says.
    for tier, plan in TIERS.items():
        for mmh in (1.0, 5.0, 18.0):
            hits = (1.0, hits_per_m2s(mmh, 2.0), hits_per_m2s(mmh, 1.0), 0.0)
            seen = {}
            for _ in range(6000):
                ev = []
                port(rnd.uniform(-300, 300), rnd.uniform(-300, 300), rnd.uniform(0, 3000), 0.0, 0.0, 3.0, 0.003, 0.5, hits, plan, ev)
                for kind, layer, ix, iy, epoch, hit, _, _, _ in ev:
                    seen.setdefault((kind, layer), {})[(ix, iy, epoch)] = hit
            ok, detail = True, []
            for (kind, layer), cells in sorted(seen.items()):
                got = sum(cells.values()) / len(cells)
                want = ring_chance(hits[1], int(plan[0]), layer) if kind == "ring" else stipple_chance(hits[2], int(plan[2]))
                tol = 4.0 * math.sqrt(max(want * (1.0 - want), 1e-4) / len(cells)) + 0.004
                ok = ok and abs(got - want) < tol
                detail.append("%s%d %.3f/%.3f" % (kind[0], layer, got, want))
            seen.pop(("fizz", 0), None)
            layers = {k for k in seen}
            ok = ok and len([k for k in layers if k[0] == "ring"]) == int(plan[0]) and len([k for k in layers if k[0] == "speck"]) == int(plan[2])
            check("rate: tier %d at %.0f mm/h" % (tier, mmh), ok, " ".join(detail))

    # bounded.
    hits = (1.0, 295.0, 1989.0, 0.0)
    max_slope, max_edge_ring = 0.0, 0.0
    for _ in range(40000):
        ev = []
        r = port(rnd.uniform(-100, 100), rnd.uniform(-100, 100), rnd.uniform(0, 3000), 0.0, 0.0, 3.0, 0.003, 0.6, (1.0, 295.0, 0.0, 0.0), TIERS[3], ev)
        for e in ev:
            if e[0] == "ring" and e[6] < 0.02:
                max_edge_ring = max(max_edge_ring, e[8])
        max_slope = max(max_slope, max(abs(e[8]) for e in ev) if ev else 0.0)
    check("bounded: a ring has no strength at its cell's edge", max_edge_ring < 0.02, "%.4f" % max_edge_ring)
    check("bounded: one ring's slope stays under its amplitude", max_slope <= 1.0 + 1e-9, "%.3f of 0.34" % max_slope)

    # wind.
    def mean_abs(rough, debug):
        rr = random.Random(11)
        tot = 0.0
        for _ in range(8000):
            r = port(rr.uniform(-100, 100), rr.uniform(-100, 100), rr.uniform(0, 3000), rough, 0.0, 3.0, 0.003, 0.6, (1.0, 295.0, 0.0, debug), TIERS[2])
            tot += abs(r[0]) + abs(r[1])
        return tot
    calm = mean_abs(0.0, 0.0)
    for kn, want in ((7.0, 0.5), (14.0, 0.2)):
        got = mean_abs(kn * 0.5144 / 8.0, 0.0) / calm
        check("wind: %.0f kn draws %.0f%% of a calm's rings" % (kn, want * 100), abs(got - want) < 1e-6, "%.4f" % got)
    check("wind: debug ignores the wind", abs(mean_abs(14.0 * 0.5144 / 8.0, 1.0) / calm - 1.0) < 1e-6)
    check("wind: a wake's foam hides them", mean_abs(0.0, 0.0) > 0 and abs(port(0.3, 0.2, 5.0, 0.0, 0.6, 3.0, 0.003, 0.6, hits, TIERS[2])[0]) == 0.0)

    # handover.
    near = port(1.0, 2.0, 9.0, 0.0, 0.0, 3.0, 0.003, 0.6, hits, TIERS[2])
    far = port(1.0, 2.0, 9.0, 0.0, 0.0, 200.0, 0.3, 0.6, hits, TIERS[2])
    mid = port(1.0, 2.0, 9.0, 0.0, 0.0, 25.0, 0.02, 0.6, hits, TIERS[2])
    veil = min(1989.0 * 4.0e-5, 0.12)
    pocks = 0.006 * 1989.0 / 2000.0
    check("handover: near, half the roughness under drawn rings and 40% of the veil under drawn specks", abs(near[2] - 0.0045 - pocks) < 1e-9 and abs(near[3] - 0.4 * veil) < 1e-9)
    check("handover: far, roughness and the veil, no slopes or specks", far[0] == 0.0 and far[1] == 0.0 and far[4] == 0.0 and abs(far[2] - 0.009 - pocks) < 1e-9 and abs(far[3] - min(1989.0 * 4.0e-5, 0.12)) < 1e-9)
    check("handover: between the reaches, the rings are roughness and the specks still drawn", abs(mid[2] - 0.009 - pocks) < 1e-9 and abs(mid[3] - 0.4 * veil) < 1e-9)
    wide = port(1.0, 2.0, 9.0, 0.0, 0.0, 3.0, 0.2, 0.6, hits, TIERS[2])
    check("handover: a wide pixel takes the mean (no shimmer)", wide[0] == 0.0 and wide[4] == 0.0 and wide[2] > 0.0 and wide[3] > 0.0)
    dbg = port(1.0, 2.0, 9.0, 0.0, 0.0, 3.0, 0.2, 0.6, (1.0, 295.0, 1989.0, 1.0), TIERS[2])
    check("handover: debug draws them whatever the pixel", abs(dbg[2] - 0.0045 - pocks) < 1e-9 and abs(dbg[3] - 0.4 * veil) < 1e-9)
    peak = 0.0
    rr2 = random.Random(5)
    for _ in range(60000):
        peak = max(peak, port(rr2.uniform(-50, 50), rr2.uniform(-50, 50), rr2.uniform(0, 3000), 0.0, 0.0, 3.0, 0.003, 0.6, (1.0, 0.0, 3953.0, 0.0), TIERS[3])[4])
    check("specks: never brighter than 0.55 foam (2dc9f6e drew full-white discs: hail)", 0.2 < peak <= 0.55 + 1e-9, "%.3f" % peak)
    long_px = port(1.0, 2.0, 9.0, 0.0, 0.0, 3.0, 0.006, 0.6, hits, TIERS[2], wide=0.1)
    check("specks: none where a pixel is longer than a cell (the rows on Medium)", long_px[4] == 0.0 and abs(long_px[3] - veil) < 1e-9)

    # fizz: past the near specks, in wind too, as many cells as the rate asks for.
    for mmh, d0 in ((1.5, 10.0), (5.0, 10.0), (18.0, 20.0), (50.0, 25.0)):
        y = hits_per_m2s(mmh, 2.0)
        cells, lit_px, n = {}, 0, 20000
        for _ in range(n):
            ev = []
            r = port(rnd.uniform(-300, 300), rnd.uniform(-300, 300), rnd.uniform(0, 3000), 25.0 * 0.5144 / 8.0, 0.0, d0, 0.01, 0.5, (1.0, y, hits_per_m2s(mmh, 1.0), 0.0), TIERS[2], ev, wide=0.2)
            lit_px += 1 if r[4] > 0.02 else 0
            for kind, _, ix, iy, epoch, hit, _, _, _ in ev:
                if kind == "fizz":
                    cells[(ix, iy, epoch, len(cells))] = hit
        got = sum(cells.values()) / len(cells)
        cap = 0.3 * math.sqrt(saturate(y / 300.0))
        check("fizz: %.1f mm/h at %.0f m in 25 kn" % (mmh, d0), 0.0 < got <= cap + 0.02 and r[4] <= 0.5, "%.3f of cells lit (cap %.3f), %.2f%% of pixels" % (got, cap, 100.0 * lit_px / n))

    # Step 2: the rain line and the mist.
    ml = re.search(r'RAIN_LINE_CODE = """(.*?)"""', src, re.S)
    check("line: RAIN_LINE_CODE found, spliced in after dist, no ternary", ml is not None and 'float dist = distance(p.xy, cam.xy);\n""" + RAIN_LINE_CODE + """' in src and "?" not in ml.group(1))
    if ml:
        lcode = norm(ml.group(1))
        lmissing = [line for line in LINE_MIRRORED if norm(line) not in lcode]
        check("line: every mirrored line is in the shader", not lmissing, "; ".join(lmissing[:2]))
    check("line: the material's defaults are no line and no mist", 'vector(mat, "RainLine", (1, 0, 0, 0)' in src and 'vector(mat, "RainLineA", (0, 0, 0, 0)' in src)
    check("line: all three RGBA pins wired to both water shaders",
          all(re.search(r'connect\(vector\(mat, "' + pin + r'", .*?\), "RGBA", shade, "' + pin + r'"\)', src)
              for pin in ("RainLine", "RainLineA", "RainLineB")))
    check("line: probes read local rain and isolated mist", "lerp(Rain, saturate(rainMist / 0.22), step(1.5, RainLineB.w))" in src)
    h18 = (1.0, hits_per_m2s(18.0, 2.0), hits_per_m2s(18.0, 1.0), 0.0)
    a_side, b_side = (0.0, 0.0, 0.0, 0.0), (0.6, h18[1], h18[2], 0.0)
    off = rain_line(123.0, -45.0, 0.6, h18, (1.0, 0.0, 0.0, 0.0), a_side, b_side)
    check("line: off (half width 0) leaves the rain and the hits as they were", off[0] == 0.6 and off[1] == h18)
    line = (0.6, 0.8, 500.0, 120.0)
    dry = rain_line(0.6 * 300.0, 0.8 * 300.0, 0.6, h18, line, a_side, b_side)
    wet = rain_line(0.6 * 700.0, 0.8 * 700.0, 0.0, (1.0, 0.0, 0.0, 0.0), line, a_side, b_side)
    mid = rain_line(0.6 * 500.0 - 0.8 * 900.0, 0.8 * 500.0 + 0.6 * 900.0, 0.3, h18, line, a_side, b_side)
    check("line: dry before the edge, the far side's rain past it, half way on it (anywhere along the line)",
          dry[0] == 0.0 and dry[1][1] == 0.0 and abs(wet[0] - 0.6) < 1e-9 and abs(wet[1][2] - h18[2]) < 1e-6 and abs(mid[0] - 0.3) < 1e-6 and abs(mid[1][1] - 0.5 * h18[1]) < 1e-6)
    steps = [rain_line(0.6 * s_, 0.8 * s_, 0.0, h18, line, a_side, b_side)[0] for s_ in range(300, 701, 5)]
    check("line: the rain only rises across the edge, by at most 1.5 / half width a metre", all(0.0 <= v - u <= 0.6 * 1.5 / 120.0 * 5.0 + 1e-9 for u, v in zip(steps, steps[1:])))
    dry_px = port(0.6 * 300.0, 0.8 * 300.0, 12.0, 0.5, 0.0, 10.0, 0.01, dry[0], dry[1], TIERS[2], mist=1.0)
    check("line: before the edge nothing is drawn (no hits, no veil, no mist)", dry_px == (0.0, 0.0, 0.0, 0.0, 0.0), str(dry_px))

    def mist_at(mmh, dist, cam_h=1.5, mist=1.0):
        hh = (1.0, hits_per_m2s(mmh, 2.0), hits_per_m2s(mmh, 1.0), 0.0)
        return port(3.0, 7.0, 5.0, 0.5, 0.0, dist, 0.5, 0.5, hh, TIERS[2], wide=0.5, cam_h=cam_h, mist=mist)[3] - port(3.0, 7.0, 5.0, 0.5, 0.0, dist, 0.5, 0.5, hh, TIERS[2], wide=0.5, cam_h=cam_h)[3]
    check("mist: none in light and steady rain (1.5, 5, 10 mm/h)", all(mist_at(mmh, 400.0) == 0.0 for mmh in (1.5, 5.0, 10.0)))
    check("mist: little at 18 mm/h, most of it at 50", 0.0 < mist_at(18.0, 400.0) < 0.06 and 0.15 < mist_at(50.0, 400.0) <= 0.22, "%.3f, %.3f" % (mist_at(18.0, 400.0), mist_at(50.0, 400.0)))
    check("mist: gathers with distance, thin by the boat, there by 20 m from the helm", mist_at(50.0, 8.0) < 0.05 and 0.08 < mist_at(50.0, 20.0) < mist_at(50.0, 80.0) < mist_at(50.0, 400.0), "%.3f, %.3f, %.3f" % (mist_at(50.0, 8.0), mist_at(50.0, 20.0), mist_at(50.0, 80.0)))
    check("mist: gone looking down on the water (20 m up at 30 m), off at gain 0", mist_at(50.0, 30.0, cam_h=20.0) == 0.0 and mist_at(50.0, 400.0, mist=0.0) == 0.0)
    check("mist: veil and mist together stay under a third of the surface", port(3.0, 7.0, 5.0, 0.5, 0.0, 2000.0, 0.5, 1.0, (1.0, hits_per_m2s(100.0, 2.0), hits_per_m2s(100.0, 1.0), 0.0), TIERS[2], wide=0.5, mist=1.0)[3] <= 0.34)

    print("%d failed" % len(failures) if failures else "all passed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())

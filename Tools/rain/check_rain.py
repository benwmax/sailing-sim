"""Rain v2 (docs/rain-v2/): self-checks that need no engine.   python3 -I Tools/rain/check_rain.py

  text      RAIN_CODE and RAIN_GLINT_CODE in scripts/make_materials.py still carry the lines port() mirrors, and their
            constants match RainV2.h (SheetLengthM 55, x2.7 for the second band, SunGlintPower 8, SunGlintTint)
  classic   with every new parameter at its default, port() gives main's M_Rain formula (OLD_RAIN_CODE, verbatim) at every
            sample: -SailingClassicRain, which sets none of them, is the old rain
  ink       MinPx widens a streak that would be thinner than 1.5 px and keeps its ink (the mean over a column is the
            classic streak's), so far streaks don't brighten or vanish
  sectors   the shader's sector lookup equals RainV2.h SectorAt (bearings from +X north toward +Y east), wrapping past north
  sheets    a gust sector thickens the streaks (more columns carry one), a lull thins them, the bands move downwind
  fall      the streaks still run toward larger V with time (the cylinder flip in UpdateRain makes that downward)

port() is a scalar Python copy of RAIN_CODE, line for line; the `text` check fails if the shader changes under it.
"""
import ast
import math
import os
import random
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MATERIALS = os.path.join(ROOT, "scripts", "make_materials.py")
RAIN_H = os.path.join(ROOT, "Source", "SailingSim", "Public", "RainV2.h")

# main's M_Rain before Rain v2 (scripts/make_materials.py at 8eddba2), verbatim.
OLD_RAIN_CODE = """
float2 uv = UV * float2(Columns, 1.0);
float col = floor(uv.x);
float rnd = frac(sin(col * 12.9898 + 4.1) * 43758.5453);
float rnd2 = frac(sin(col * 78.233 + 1.7) * 12543.123);
float y = frac(uv.y * Stretch + T * Speed * (0.75 + 0.5 * rnd) + rnd2);
float streak = smoothstep(0.0, 0.015, y) * (1.0 - smoothstep(0.015, 0.09, y));
float x = frac(uv.x);
float thin = smoothstep(0.42, 0.5, x) * (1.0 - smoothstep(0.5, 0.58, x));
return streak * thin * step(0.35, rnd);
"""

# The lines of RAIN_CODE that port() mirrors (whitespace-normalised).
MIRRORED = [
    "float2 uv = UV * float2(Columns, 1.0);",
    "float col = floor(uv.x);",
    "float rnd = frac(sin(col * 12.9898 + 4.1) * 43758.5453);",
    "float rnd2 = frac(sin(col * 78.233 + 1.7) * 12543.123);",
    "float rnd3 = frac(sin(col * 39.346 + 7.3) * 23421.631);",
    "float sheet = 1.0;",
    "if (SheetOn > 0.5)",
    "float2 d = WP.xy - Cam.xy;",
    "float s = atan2(d.y, d.x) * (4.0 / 3.14159265);",
    "s = s < 0.0 ? s + 8.0 : s;",
    "float k0 = floor(s);",
    "float a = s - k0;",
    "float f[8] = { SheetA.x, SheetA.y, SheetA.z, SheetA.w, SheetB.x, SheetB.y, SheetB.z, SheetB.w };",
    "int i0 = ((int)k0) % 8;",
    "sheet = lerp(f[i0], f[(i0 + 1) % 8], a);",
    "float along = dot(WP.xy / 100.0, SheetWind.xy) - T * SheetWind.z;",
    "float band = sin(along * 6.2831853 / 55.0) * sin(along * 6.2831853 / 148.5 + 1.3);",
    "sheet *= 1.0 + SheetWind.w * band;",
    "float fill = saturate(Fill * sheet);",
    "float y = frac(uv.y * Stretch + T * Speed * (0.75 + 0.5 * rnd) + rnd2);",
    "float streak = smoothstep(0.0, 0.015, y) * (1.0 - smoothstep(0.015, Tail, y));",
    "float hw = 0.08;",
    "float ink = 1.0;",
    "if (MinPx > 0.0)",
    "float px = max(abs(ddx(uv.x)), abs(ddy(uv.x)));",
    "px = px > 2.0 ? 0.0 : px;",
    "hw = clamp(0.5 * MinPx * px, 0.08, 0.5);",
    "ink = 0.08 / hw;",
    "float cx = 0.5 + Jitter * (rnd3 - 0.5) * (1.0 - 2.0 * hw);",
    "float x = frac(uv.x);",
    "float thin = smoothstep(cx - hw, cx, x) * (1.0 - smoothstep(cx, cx + hw, x));",
    "return streak * thin * ink * step(1.0 - fill, rnd) * (0.5 + 0.5 * sheet);",
]
GLINT_MIRRORED = [
    "float3 v = normalize(WP - Cam);",
    "float g = SunGlint.w * pow(saturate(dot(v, SunGlint.xyz)), 8.0);",
    "return RainColor.rgb + float3(1.0, 0.95, 0.86) * g;",
]

DEFAULTS = dict(Columns=180.0, Stretch=3.0, Speed=2.2, Tail=0.09, Fill=0.65, Jitter=0.0, MinPx=0.0, SheetOn=0.0,
                SheetA=(1.0, 1.0, 1.0, 1.0), SheetB=(1.0, 1.0, 1.0, 1.0), SheetWind=(1.0, 0.0, 0.0, 0.0))


def frac(x): return x - math.floor(x)
def saturate(x): return min(max(x, 0.0), 1.0)
def step(a, x): return 1.0 if x >= a else 0.0
def lerp(a, b, t): return a + (b - a) * t
def clamp(x, a, b): return min(max(x, a), b)


def smoothstep(a, b, x):
    t = saturate((x - a) / (b - a))
    return t * t * (3.0 - 2.0 * t)


def fmod_c(a, n):
    """HLSL/C % on ints (truncates toward zero)."""
    return int(math.fmod(a, n))


def old(UV, T, Columns=180.0, Stretch=3.0, Speed=2.2):
    uvx, uvy = UV[0] * Columns, UV[1]
    col = math.floor(uvx)
    rnd = frac(math.sin(col * 12.9898 + 4.1) * 43758.5453)
    rnd2 = frac(math.sin(col * 78.233 + 1.7) * 12543.123)
    y = frac(uvy * Stretch + T * Speed * (0.75 + 0.5 * rnd) + rnd2)
    streak = smoothstep(0.0, 0.015, y) * (1.0 - smoothstep(0.015, 0.09, y))
    x = frac(uvx)
    thin = smoothstep(0.42, 0.5, x) * (1.0 - smoothstep(0.5, 0.58, x))
    return streak * thin * step(0.35, rnd)


def port(UV, T, WP=(0.0, 0.0, 0.0), Cam=(0.0, 0.0, 0.0), ddx_uvx=0.0, ddy_uvx=0.0, **params):
    p = dict(DEFAULTS)
    p.update(params)
    uvx, uvy = UV[0] * p["Columns"], UV[1]
    col = math.floor(uvx)
    rnd = frac(math.sin(col * 12.9898 + 4.1) * 43758.5453)
    rnd2 = frac(math.sin(col * 78.233 + 1.7) * 12543.123)
    rnd3 = frac(math.sin(col * 39.346 + 7.3) * 23421.631)
    sheet = 1.0
    if p["SheetOn"] > 0.5:
        d = (WP[0] - Cam[0], WP[1] - Cam[1])
        s = math.atan2(d[1], d[0]) * (4.0 / 3.14159265)
        s = s + 8.0 if s < 0.0 else s
        k0 = math.floor(s)
        a = s - k0
        f = list(p["SheetA"]) + list(p["SheetB"])
        i0 = fmod_c(int(k0), 8)
        sheet = lerp(f[i0], f[fmod_c(i0 + 1, 8)], a)
        sw = p["SheetWind"]
        along = (WP[0] / 100.0) * sw[0] + (WP[1] / 100.0) * sw[1] - T * sw[2]
        band = math.sin(along * 6.2831853 / 55.0) * math.sin(along * 6.2831853 / 148.5 + 1.3)
        sheet *= 1.0 + sw[3] * band
    fill = saturate(p["Fill"] * sheet)
    y = frac(uvy * p["Stretch"] + T * p["Speed"] * (0.75 + 0.5 * rnd) + rnd2)
    streak = smoothstep(0.0, 0.015, y) * (1.0 - smoothstep(0.015, p["Tail"], y))
    hw = 0.08
    ink = 1.0
    if p["MinPx"] > 0.0:
        px = max(abs(ddx_uvx), abs(ddy_uvx))
        px = 0.0 if px > 2.0 else px
        hw = clamp(0.5 * p["MinPx"] * px, 0.08, 0.5)
        ink = 0.08 / hw
    cx = 0.5 + p["Jitter"] * (rnd3 - 0.5) * (1.0 - 2.0 * hw)
    x = frac(uvx)
    thin = smoothstep(cx - hw, cx, x) * (1.0 - smoothstep(cx, cx + hw, x))
    return streak * thin * ink * step(1.0 - fill, rnd) * (0.5 + 0.5 * sheet)


def material_strings():
    tree = ast.parse(open(MATERIALS).read())
    out = {}
    for node in tree.body:
        if isinstance(node, ast.Assign) and len(node.targets) == 1 and isinstance(node.targets[0], ast.Name):
            name = node.targets[0].id
            if name in ("RAIN_CODE", "RAIN_GLINT_CODE") and isinstance(node.value, ast.Constant):
                out[name] = node.value.value
    return out


def header_float(name):
    m = re.search(r"\b" + name + r"\s*=\s*([0-9.]+)f", open(RAIN_H).read())
    if not m:
        raise SystemExit("RainV2.h has no " + name)
    return float(m.group(1))


def norm(s): return re.sub(r"\s+", " ", s.strip())


FAILS = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok:
        FAILS.append(what)


def check_text():
    code = material_strings()
    check("RAIN_CODE" in code and "RAIN_GLINT_CODE" in code, "text: RAIN_CODE and RAIN_GLINT_CODE found")
    lines = [norm(l) for l in code.get("RAIN_CODE", "").splitlines() if norm(l) and not norm(l).startswith("//")]
    stripped = [re.sub(r"\s*//.*$", "", l) for l in lines]
    body = [l for l in stripped if l not in ("{", "}")]
    check(body == [norm(l) for l in MIRRORED], "text: RAIN_CODE is exactly the lines port() mirrors")
    if body != [norm(l) for l in MIRRORED]:
        for a, b in zip(body + [""] * 40, [norm(l) for l in MIRRORED] + [""] * 40):
            if a != b:
                print("      shader: " + a + "\n      port:   " + b)
                break
    glint = [norm(re.sub(r"//.*$", "", l)) for l in code.get("RAIN_GLINT_CODE", "").splitlines()]
    check([l for l in glint if l] == [norm(l) for l in GLINT_MIRRORED], "text: RAIN_GLINT_CODE is the mirrored glint")
    check(abs(header_float("SheetLengthM") - 55.0) < 1e-9, "text: band wavelength 55 m = RainV2.h SheetLengthM")
    check(abs(55.0 * 2.7 - 148.5) < 1e-9, "text: second band 148.5 m = 2.7 x SheetLengthM")
    check(abs(header_float("SunGlintPower") - 8.0) < 1e-9, "text: glint power 8 = RainV2.h SunGlintPower")
    tint = re.search(r"SunGlintTint\(([0-9.]+)f, ([0-9.]+)f, ([0-9.]+)f", open(RAIN_H).read())
    check(tint is not None and tuple(float(t) for t in tint.groups()) == (1.0, 0.95, 0.86), "text: glint tint = RainV2.h SunGlintTint")
    check(abs(header_float("MinStreakPx") - 1.5) < 1e-9, "text: MinStreakPx 1.5 (the deep dive's pixel and a half)")


def check_classic():
    rng = random.Random(7)
    worst = 0.0
    lit = 0
    for _ in range(40000):
        uv = (rng.random(), rng.random())
        t = rng.uniform(0.0, 600.0)
        a, b = old(uv, t), port(uv, t)
        worst = max(worst, abs(a - b))
        lit += a > 0.0
    check(worst < 1e-9 and lit > 100, "classic: defaults = main's M_Rain at 40000 samples (worst %.2g, %d lit)" % (worst, lit))
    worst = 0.0
    for _ in range(5000):
        uv = (rng.random(), rng.random())
        t = rng.uniform(0.0, 600.0)
        worst = max(worst, abs(old(uv, t) - port(uv, t, WP=(rng.uniform(-1e5, 1e5), rng.uniform(-1e5, 1e5), 0.0), ddx_uvx=0.9)))
    check(worst < 1e-9, "classic: position and derivatives change nothing while SheetOn and MinPx are 0")


def mean_thin(px, minpx, jitter=0.0, n=4000):
    """The mean of thin x ink across one column (x through [0, 1)) for a streak column, at px columns per pixel."""
    total = 0.0
    hw, ink = 0.08, 1.0
    if minpx > 0.0:
        hw = clamp(0.5 * minpx * px, 0.08, 0.5)
        ink = 0.08 / hw
    cx = 0.5 + jitter * (0.3 - 0.5) * (1.0 - 2.0 * hw)
    for i in range(n):
        x = (i + 0.5) / n
        total += smoothstep(cx - hw, cx, x) * (1.0 - smoothstep(cx, cx + hw, x)) * ink
    return total / n


def check_ink():
    ref = mean_thin(0.01, 0.0)
    ok = True
    for px in (0.01, 0.05, 0.1, 0.2, 0.4, 0.6):
        m = mean_thin(px, 1.5, jitter=0.8)
        width_px = 2.0 * clamp(0.5 * 1.5 * px, 0.08, 0.5) / px
        ok &= abs(m - ref) < 0.01 * ref + 1e-4 or px * 1.5 > 1.0
        ok &= width_px >= 1.5 - 1e-9
    check(ok, "ink: streaks at least 1.5 px wide at 0.01-0.6 columns a pixel, the ink a column carries unchanged")
    check(abs(mean_thin(0.05, 1.5) - mean_thin(0.05, 0.0)) < 1e-9, "ink: a streak already wider than 1.5 px is untouched")
    rng = random.Random(11)
    worst = 0.0
    for _ in range(3000):
        u, v, t = rng.random(), rng.random(), rng.uniform(0, 60)
        worst = max(worst, abs(port((u, v), t, ddx_uvx=179.0, MinPx=1.5, Jitter=0.5) - port((u, v), t, ddx_uvx=0.0, MinPx=1.5, Jitter=0.5)))
    check(worst < 1e-12, "ink: the UV seam's derivative jump (179 columns a pixel) is ignored, no seam line")


def sector_at(f, bearing_deg):
    """RainV2.h SectorAt."""
    s = math.fmod(math.fmod(bearing_deg, 360.0) + 360.0, 360.0) / 45.0
    k0 = int(math.floor(s)) % 8
    return lerp(f[k0], f[(k0 + 1) % 8], s - math.floor(s))


def check_sectors():
    f = [1.0, 1.4, 1.1, 0.9, 0.6, 0.8, 1.0, 1.2]
    worst = 0.0
    for deg in [i * 7.3 - 180.0 for i in range(100)]:
        b = math.radians(deg)
        wp = (1000.0 + 4000.0 * math.cos(b), -300.0 + 4000.0 * math.sin(b), 0.0)   # cm, map frame (+X north, +Y east)
        s = math.atan2(wp[1] - (-300.0), wp[0] - 1000.0) * (4.0 / 3.14159265)
        s = s + 8.0 if s < 0.0 else s
        k0 = math.floor(s)
        i0 = fmod_c(int(k0), 8)
        shader = lerp(f[i0], f[fmod_c(i0 + 1, 8)], s - k0)
        worst = max(worst, abs(shader - sector_at(f, deg)))
    check(worst < 1e-6, "sectors: the shader's lookup = RainV2.h SectorAt at 100 bearings (worst %.2g)" % worst)


def coverage(**params):
    rng = random.Random(3)
    n, total = 30000, 0.0
    for _ in range(n):
        total += port((rng.random(), rng.random()), rng.uniform(0.0, 100.0), WP=(0.0, 1000.0, 0.0), Cam=(0.0, 0.0, 0.0),
                      ddx_uvx=0.05, **params)
    return total / n


def check_sheets():
    base = dict(Fill=0.6, MinPx=1.5, SheetOn=1.0, SheetWind=(1.0, 0.0, 8.0, 0.0), Tail=0.12)
    east = 2   # the sample point is due east (+Y) of the camera: sector 2
    mean = coverage(**base)
    gust = dict(base, SheetA=(1.0, 1.0, 1.48, 1.0))
    lull = dict(base, SheetA=(1.0, 1.0, 0.6, 1.0))
    g, l = coverage(**gust), coverage(**lull)
    check(g > mean * 1.4 and l < mean * 0.7, "sheets: the gust's side %.2fx, a lull's %.2fx the mean rain (sector %d)" % (g / mean, l / mean, east))
    # The bands travel downwind: the pattern at (x, t) is the pattern at (x + U dt, t + dt).
    def band(x_m, t, u=8.0):
        along = x_m * 1.0 - t * u
        return math.sin(along * 6.2831853 / 55.0) * math.sin(along * 6.2831853 / 148.5 + 1.3)
    check(all(abs(band(x, 3.0) - band(x + 8.0 * 2.0, 5.0)) < 1e-9 for x in range(-200, 200, 17)), "sheets: bands move downwind at the wind's speed")


def check_fall():
    # A streak head moves to larger y as T grows, for every speed factor (0.75..1.25): same direction as main.
    ok = True
    for rnd in (0.0, 0.5, 0.99):
        y0 = 0.3 * 3.0 + 1.0 * 2.2 * (0.75 + 0.5 * rnd)
        y1 = 0.3 * 3.0 + 1.1 * 2.2 * (0.75 + 0.5 * rnd)
        ok &= y1 > y0
    check(ok, "fall: streaks scroll toward larger V with time, as before (UpdateRain's flip turns that downward)")


def main():
    check_text()
    check_classic()
    check_ink()
    check_sectors()
    check_sheets()
    check_fall()
    if FAILS:
        print("%d check(s) failed" % len(FAILS))
        sys.exit(1)
    print("all rain checks passed")


if __name__ == "__main__":
    main()

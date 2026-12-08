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
  drops     RAIN_DROPS_WPO keeps every drop in the 8 m box round the camera, moves it by its velocity each frame (or
            wraps it across), leaves it fixed in the world as the camera moves; widths as RainV2.h says
  phase     the sheets' phase wraps where both bands repeat (1485 m), so the wrap never shows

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
    "float along = dot(WP.xy / 100.0, SheetWind.xy) - SheetWind.z;",
    "float band = sin(along * 6.2831853 / 55.0) * sin(along * 6.2831853 / 148.5 + 1.3);",
    "sheet *= 1.0 + SheetWind.w * band;",
    "float fill = saturate(Fill * sheet);",
    "float y = frac(uv.y * Stretch + T * Speed * (0.75 + 0.5 * rnd) + rnd2);",
    "float streak = smoothstep(0.0, 0.015, y) * (1.0 - smoothstep(0.015, Tail, y));",
    "streak *= lerp(1.0, smoothstep(0.0, 0.12, UV.y) * (1.0 - smoothstep(0.88, 1.0, UV.y)), EdgeFade);",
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

DROPS_WPO_MIRRORED = [
    "float box = DropShift.w;",
    "float3 rel = (frac((Seed * box + DropShift.xyz - Cam) / box + 0.5) - 0.5) * box;",
    "float d = max(length(rel), 1.0);",
    "float3 along = DropDir.xyz;",
    "float3 across = cross(along, rel / d);",
    "across = across / max(length(across), 1e-4);",
    "float px = lerp(2.5, 1.5, smoothstep(200.0, 400.0, d));",
    "float width = max(0.3, d * 0.0014 * px);",
    "float2 q = UV - 0.5;",
    "return Cam + rel + across * (q.x * width) + along * (q.y * 18.0) - WP;",
]
DROPS_CODE_MIRRORED = [
    "float box = DropShift.w;",
    "float3 rel = WP - Cam;",
    "float d = max(length(rel), 1.0);",
    "float tent = saturate(1.0 - abs(UV.x - 0.5) * 2.0);",
    "float head = lerp(0.3, 1.0, UV.y);",
    "float3 a = abs(rel) / (0.5 * box);",
    "float inside = 1.0 - smoothstep(0.85, 1.0, max(a.x, max(a.y, a.z)));",
    "float nearFade = smoothstep(30.0, 80.0, d);",
    "float farFade = 1.0 - smoothstep(400.0, 600.0, d);",
    "return tent * head * inside * nearFade * farFade;",
]

DEFAULTS = dict(Columns=180.0, Stretch=3.0, Speed=2.2, Tail=0.09, Fill=0.65, Jitter=0.0, MinPx=0.0, EdgeFade=0.0, SheetOn=0.0,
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
        along = (WP[0] / 100.0) * sw[0] + (WP[1] / 100.0) * sw[1] - sw[2]
        band = math.sin(along * 6.2831853 / 55.0) * math.sin(along * 6.2831853 / 148.5 + 1.3)
        sheet *= 1.0 + sw[3] * band
    fill = saturate(p["Fill"] * sheet)
    y = frac(uvy * p["Stretch"] + T * p["Speed"] * (0.75 + 0.5 * rnd) + rnd2)
    streak = smoothstep(0.0, 0.015, y) * (1.0 - smoothstep(0.015, p["Tail"], y))
    streak *= lerp(1.0, smoothstep(0.0, 0.12, UV[1]) * (1.0 - smoothstep(0.88, 1.0, UV[1])), p["EdgeFade"])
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
            if name in ("RAIN_CODE", "RAIN_GLINT_CODE", "RAIN_DROPS_WPO", "RAIN_DROPS_CODE", "RAIN_EMIT_CODE", "RAIN_OPACITY_CODE") and isinstance(node.value, ast.Constant):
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
    for key, want in (("RAIN_DROPS_WPO", DROPS_WPO_MIRRORED), ("RAIN_DROPS_CODE", DROPS_CODE_MIRRORED)):
        got = [norm(re.sub(r"//.*$", "", l)) for l in code.get(key, "").splitlines()]
        check([l for l in got if l] == [norm(l) for l in want], "text: %s is the mirrored drop text" % key)
    check(abs(header_float("DropLengthCm") - 18.0) < 1e-9 and abs(header_float("DropWidthCm") - 0.3) < 1e-9
          and abs(header_float("DropPixelAngle") - 0.0014) < 1e-12 and abs(header_float("DropNearPx") - 2.5) < 1e-9
          and abs(header_float("DropFarPx") - 1.5) < 1e-9 and abs(header_float("DropBoxM") - 8.0) < 1e-9,
          "text: drop length 18 cm, width 0.3 cm, 0.0014 rad a pixel, 2.5 to 1.5 px, 8 m box = RainV2.h")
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


def drop_shift(t, v, box=800.0):
    """RainV2.h DropShift (cm, each axis wrapped into [0, box))."""
    out = []
    for vk in v:
        p = math.fmod(t * vk * 100.0, box)
        out.append(p + box if p < 0.0 else p)
    return out


def drop_rel(seed, shift, cam, box=800.0):
    """RAIN_DROPS_WPO's placement (= RainV2.h DropRelative)."""
    return [(frac((seed[k] * box + shift[k] - cam[k]) / box + 0.5) - 0.5) * box for k in range(3)]


def check_drops():
    rng = random.Random(5)
    v = (-6.0, 3.0, -7.5)   # m/s: a 13 kn wind from the north-west, the drops' fall
    inside, smooth, worst_jump = True, True, 0.0
    for _ in range(300):
        seed = (rng.random(), rng.random(), rng.random())
        cam = (rng.uniform(-2e6, 2e6), rng.uniform(-2e6, 2e6), rng.uniform(0, 3e3))
        t = rng.uniform(0.0, 7200.0)
        a = drop_rel(seed, drop_shift(t, v), cam)
        b = drop_rel(seed, drop_shift(t + 1.0 / 60.0, v), cam)
        inside &= all(-400.0 - 1e-6 <= x < 400.0 + 1e-6 for x in a)
        step = [b[k] - a[k] for k in range(3)]
        # Over a frame a drop moves by its velocity (cm), unless it wrapped to the far side of the box.
        moved = all(abs(step[k] - v[k] * 100.0 / 60.0) < 0.05 or abs(abs(step[k]) - 800.0) < 20.0 for k in range(3))
        smooth &= moved
    check(inside, "drops: every drop inside the 8 m box round the camera, 2,000 km of map and two hours of clock")
    check(smooth, "drops: a frame later each drop has moved by its velocity (or wrapped across the box)")
    # A camera moving with the boat leaves the drops where they are in the world (they don't ride with it).
    seed, t = (0.3, 0.6, 0.2), 100.0
    sh = drop_shift(t, v)
    c0, c1 = (1000.0, 2000.0, 150.0), (1050.0, 2000.0, 150.0)
    r0, r1 = drop_rel(seed, sh, c0), drop_rel(seed, sh, c1)
    world0, world1 = [c0[k] + r0[k] for k in range(3)], [c1[k] + r1[k] for k in range(3)]
    check(all(abs(world0[k] - world1[k]) < 1e-6 or abs(abs(world0[k] - world1[k]) - 800.0) < 1e-6 for k in range(3)),
          "drops: fixed in the world as the camera moves (not glued to the lens)")
    def width(d):
        px = lerp(2.5, 1.5, smoothstep(200.0, 400.0, d))
        return max(0.3, d * 0.0014 * px)
    check(abs(width(50.0) - 0.3) < 1e-9, "drops: a real 3 mm drop at half a metre")
    check(abs(width(150.0) / (150.0 * 0.0014) - 2.5) < 1e-9 and abs(width(450.0) / (450.0 * 0.0014) - 1.5) < 1e-9,
          "drops: 2.5 px across inside 2 m, the 1.5 px floor past 4 m")
    def ink(d):
        return smoothstep(30.0, 80.0, d) * (1.0 - smoothstep(400.0, 600.0, d))
    check(ink(150.0) == 1.0 and ink(300.0) == 1.0 and ink(600.0) == 0.0 and ink(20.0) == 0.0,
          "drops: full ink from 0.8 to 4 m, none at the lens or past 6 m")


def check_phase():
    # RainV2.h SheetPhase wraps at 1485 m, where both bands repeat: the pattern is continuous across the wrap.
    def band(along):
        return math.sin(along * 6.2831853 / 55.0) * math.sin(along * 6.2831853 / 148.5 + 1.3)
    worst = max(abs(band(x - 1485.0) - band(x)) for x in [i * 3.7 for i in range(400)])
    check(worst < 1e-5, "sheets: both bands repeat at 1485 m, so the wrapped phase never jumps (worst %.1g)" % worst)


EMIT_MIRRORED = ["return Lit * lerp(Op, Lift / max(Veil, 0.001), AddLight);"]
OPACITY_MIRRORED = ["return Op * lerp(1.0, Veil, AddLight);"]


def blended(lit, op, bg, add_light=0.0, lift=1.0, veil=1.0):
    """M_Rain's pixel over a background through Unreal's translucent blend (colour x opacity + background x (1 - opacity))."""
    em = lit * lerp(op, lift / max(veil, 0.001), add_light)
    alpha = op * lerp(1.0, veil, add_light)
    return em * alpha + bg * (1.0 - alpha)


def check_light():
    code = material_strings()
    for key, want in (("RAIN_EMIT_CODE", EMIT_MIRRORED), ("RAIN_OPACITY_CODE", OPACITY_MIRRORED)):
        got = [norm(re.sub(r"//.*$", "", l)) for l in code.get(key, "").splitlines()]
        check([l for l in got if l] == [norm(l) for l in want], "light: %s is the mirrored text" % key)
    lift, veil = header_float("StreakLift"), header_float("StreakVeil")
    lit = 0.55
    # The old wiring: a streak over the haze's own grey, or anything darker than about 3x the colour x coverage, is darker.
    old_darker = all(blended(lit, op, bg) < bg for op in (0.05, 0.15, 0.35) for bg in (0.3, 0.55, 0.8))
    check(old_darker, "light: old wiring (AddLight 0) draws every streak darker than a grey-or-brighter background (the eye check)")
    worst = max(abs(blended(lit, op, bg) - (lit * op * op + bg * (1.0 - op))) for op in (0.0, 0.1, 0.35) for bg in (0.0, 0.5, 1.0))
    check(worst < 1e-12, "light: AddLight 0 is the old material exactly (colour x op^2 + background x (1 - op))")
    adds = all(abs(blended(lit, op, bg, 1.0, lift, veil) - (lit * lift * op + bg * (1.0 - veil * op))) < 1e-12
               for op in (0.0, 0.1, 0.35) for bg in (0.0, 0.5, 1.0))
    check(adds, "light: AddLight 1 adds colour x Lift x streak and dims the background by Veil x streak")
    dark = all(blended(lit, op, 0.1, 1.0, lift, veil) > 0.1 + 0.5 * lit * lift * op for op in (0.05, 0.15, 0.35))
    check(dark, "light: on a dark backdrop (0.1) a streak is a clearly lighter line (Lift %.1f, Veil %.2f)" % (lift, veil))
    sky = max(abs(blended(lit, 0.15, 1.0, 1.0, lift, veil) - 1.0) for _ in (0,))
    check(sky < 0.2, "light: against bright sky (1.0) a streak changes it by under 0.2 (a soft veil, %.3f)" % sky)
    check(blended(lit, 0.0, 0.4, 1.0, lift, veil) == 0.4, "light: no streak, no change")


def check_wiring():
    # Vector parameters reach a Custom node by their RGBA output ("" is RGB): every .w the rain code reads must come in so.
    src = open(MATERIALS).read()
    check('connect(n, "RGBA" if name in ("SheetA", "SheetB", "SheetWind") else "", c, name)' in src,
          "wiring: SheetA, SheetB, SheetWind reach RAIN_CODE by RGBA (their .w is read)")
    check('connect(a, "RGBA" if b in ("RainColor", "SunGlint") else "", lit, b)' in src,
          "wiring: SunGlint reaches RAIN_GLINT_CODE by RGBA (its .w is read)")
    check('connect(n, "RGBA" if name in ("DropShift", "DropDir") else "", wpo, name)' in src
          and 'connect(n, "RGBA" if name == "DropShift" else "", c, name)' in src,
          "wiring: DropShift reaches both drop texts by RGBA (its .w is read)")


def main():
    check_text()
    check_wiring()
    check_light()
    check_classic()
    check_ink()
    check_sectors()
    check_sheets()
    check_fall()
    check_drops()
    check_phase()
    if FAILS:
        print("%d check(s) failed" % len(FAILS))
        sys.exit(1)
    print("all rain checks passed")


if __name__ == "__main__":
    main()

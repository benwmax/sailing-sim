#!/usr/bin/env python3
"""docs/sky-churn/: offline checks of the storm sky's churn, textured underside and scud (no Unreal, no GPU).

Reads scripts/make_materials.py as text (it imports `unreal`, so it is parsed, not imported), StormSky.h and
SailingEnvironment.cpp, and checks:
  1. CLOUD_CODE carries each churn marker once; churn_code() fills them, leaves no placeholder, and the classic build
     (SAILING_CLASSIC_SKY_CHURN=1) is CLOUD_CODE with the markers simply gone.
  2. Braces and brackets balance in the built cloud shader and in M_Scud's.
  3. CHURN's NearM/FarM match StormSky.h's kChurnNearM/kChurnFarM, and the churn stops before the sky cache takes over
     (the live clouds fade out from kSkyCacheSplitM - 500 m: the panorama has no time term).
  4. The hard caps: a frame's shift at 30 fps is under 1% of the finest noise footprint (110 m), and Ultra's own floor
     (50 m, docs/near-cloud-grain) under 1% too.
  5. The cache's body declares Churn = 0 (its panorama never moves) and the live material wires the Churn input.
  6. The scud's boil wraps on whole noise tiles where the C++ wraps its phase (1000 s), and the underside's 400 km wrap
     lands on whole billow tiles (the rise isn't wrapped; float precision holds for 100 hours).
  7. A numeric model of the churn: the rise is a rigid shift (the gap between two sample points never changes over an
     hour), and the near-far blend is by value, so its result stays inside the two samples' range.
Exit status 0 when all pass. Usage: python3 -I Tools/clouds/check_sky_churn.py
"""
import ast
import math
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MM = os.path.join(ROOT, "scripts", "make_materials.py")
SKY_H = os.path.join(ROOT, "Source", "SailingSim", "Public", "StormSky.h")
UNDER_H = os.path.join(ROOT, "Source", "SailingSim", "Public", "StormUnderside.h")
ENV_CPP = os.path.join(ROOT, "Source", "SailingSim", "Private", "SailingEnvironment.cpp")

FAILS = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what)
    if not ok:
        FAILS.append(what)


def load_make_materials():
    """The module-level string and dict constants and the churn_code() function, without importing unreal."""
    src = open(MM, encoding="utf-8").read()
    tree = ast.parse(src)
    ns = {}
    wanted = {"CLOUD_CODE", "CHURN", "STORM_CHURN_CODE", "STORM_UNDERSIDE_DECL", "STORM_UNDERSIDE_CODE", "STORM_UNDERSIDE_APPLY",
              "SCUD_CODE", "SCUD", "CLOUD_VARIANTS", "CACHE_VARIANTS", "UNDER"}
    for node in tree.body:
        if isinstance(node, ast.Assign) and len(node.targets) == 1 and isinstance(node.targets[0], ast.Name) and node.targets[0].id in wanted:
            ns[node.targets[0].id] = eval(compile(ast.Expression(node.value), MM, "eval"), {"dict": dict})
        if isinstance(node, ast.FunctionDef) and node.name in ("churn_code",):
            exec(compile(ast.Module(body=[node], type_ignores=[]), MM, "exec"), ns)
    return src, ns


def balanced(code):
    pairs = {")": "(", "]": "[", "}": "{"}
    stack = []
    for ch in code:
        if ch in "([{":
            stack.append(ch)
        elif ch in pairs:
            if not stack or stack.pop() != pairs[ch]:
                return False
    return not stack


def cpp_const(text, name):
    m = re.search(name + r"\s*=\s*([0-9.]+)", text)
    return float(m.group(1)) if m else None


def main():
    src, ns = load_make_materials()
    cloud = ns["CLOUD_CODE"]
    markers = ("//@STORM_CHURN@", "//@STORM_UNDERSIDE_DECL@", "//@STORM_UNDERSIDE@", "//@STORM_UNDERSIDE_APPLY@")
    for marker in markers:
        check(cloud.count(marker) == 1, f"CLOUD_CODE has {marker} once")
    built = ns["churn_code"](cloud)
    check("//@STORM_" not in built, "churn_code() fills every marker")
    left = [k for k in ("CHURN_NEAR", "CHURN_FAR") if k in built]
    check(not left, f"no placeholder left in the built shader {left}")
    os.environ["SAILING_CLASSIC_SKY_CHURN"] = "1"
    classic = ns["churn_code"](cloud)
    del os.environ["SAILING_CLASSIC_SKY_CHURN"]
    stripped = cloud
    for marker in markers:
        stripped = stripped.replace(marker, "")
    stripped = stripped.replace("UNDER_MOD", "1.0")
    check(classic == stripped, "the classic build is CLOUD_CODE without the blocks")
    check(balanced(built), "braces balance in the built cloud shader")
    check(balanced(ns["SCUD_CODE"]), "braces balance in M_Scud's shader")
    check("Churn.y > 0.0" in built, "the churn block is skipped when the amount is 0")

    sky = open(SKY_H, encoding="utf-8").read()
    env = open(ENV_CPP, encoding="utf-8").read()
    near, far = cpp_const(sky, "kChurnNearM"), cpp_const(sky, "kChurnFarM")
    check(near == ns["CHURN"]["NearM"] and far == ns["CHURN"]["FarM"], f"CHURN NearM/FarM ({ns['CHURN']['NearM']}, {ns['CHURN']['FarM']}) = StormSky.h ({near}, {far})")
    split = cpp_const(env, "kSkyCacheSplitM")
    check(split is not None and far <= split - 500.0, f"the churn is gone ({far} m) before the live clouds hand over to the cache ({split} - 500 m)")

    cap = cpp_const(sky, "kChurnMaxSpeedMs")
    foot = cpp_const(sky, "kFootFloorM")
    share30 = cap / 30.0 / foot
    check(share30 < 0.01, f"at the {cap} m/s cap a frame at 30 fps moves {share30 * 100:.2f}% of the {foot} m footprint (< 1%)")
    check(cap / 30.0 / 50.0 < 0.01, f"and {cap / 30.0 / 50.0 * 100:.2f}% of Ultra's finest 50 m (< 1%)")
    under = cpp_const(sky, "kUnderMaxSpeedMs")
    check(under / 30.0 / foot < 0.01, f"the underside's {under} m/s cap: {under / 30.0 / foot * 100:.2f}% a frame (< 1%)")

    cache_fn = re.search(r"def cache_code\(under=True\):(.*?)\n\n\n", src, re.S).group(1)
    check("float4 Churn = 0.0;" in cache_fn, "the sky cache's body declares Churn = 0 (no motion in the panorama)")
    layers_fn = re.search(r"def build_cloud_layers_variant\(name, churn, under\):(.*?)\n\n\n", src, re.S).group(1)
    check('"Churn"' in layers_fn and '("Churn", "Churn")' in layers_fn, "M_CloudLayers wires the Churn input")

    # 6b. Compile-time variants: an unused block costs registers in the march even when a runtime branch skips it
    #     (the Mac measured ~0.4 ms on High), so tiers that leave a part off get a material without its code.
    names = [v[0] for v in ns["CLOUD_VARIANTS"]]
    check(names == ["M_CloudLayers", "M_CloudLayers_Churn", "M_CloudLayers_Plain"], f"cloud variants {names}")
    full, churn_only, plain = (ns["churn_code"](cloud, c, u) for _, c, u in ns["CLOUD_VARIANTS"])
    check(full == built, "M_CloudLayers (full) is the default build")
    check("Churn.y > 0.0" in churn_only and "UnderOn" not in churn_only, "M_CloudLayers_Churn has the churn and no underside code")
    check("Churn.y > 0.0" not in plain and "UnderOn" not in plain, "M_CloudLayers_Plain has neither block")
    check(plain == classic, "M_CloudLayers_Plain is exactly the classic build")
    check(balanced(churn_only) and balanced(plain), "braces balance in every variant")
    cnames = [v[0] for v in ns["CACHE_VARIANTS"]]
    check(cnames == ["M_CloudCache", "M_CloudCache_Plain"], f"cache variants {cnames}")
    check([v[1] for v in ns["CACHE_VARIANTS"]] == [True, False], "M_CloudCache keeps the still underside, M_CloudCache_Plain drops it")
    check("cloud_code(False, under" in cache_fn, "the cache never builds the churn block")
    for name in names + cnames:
        check(f"/Game/Materials/{name}.{name}" in env, f"the game loads {name}")

    # 8. docs/storm-underside/: the rework's block. Run-time numbers only (no strength compiled in), view samples only, no
    #    density change, its rolls never finer than the march, and every default the C++ sets equals the material's.
    ub = ns["STORM_UNDERSIDE_CODE"]
    check("ShadowD <= 0.0" in ub, "the underside skips shadow samples (ShadowSampleDistance)")
    check("dSm" not in ub and "dSm" not in ns["STORM_UNDERSIDE_APPLY"], "the underside never changes the storm's density")
    check("0.25 * wl, 0.5 * wl, hStep" in ub, "the rolls fade where one step crosses a quarter of their wavelength")
    check("smoothstep(CacheSplit.x - 1000.0, CacheSplit.x, distance(p, Cam * 0.01))" in ub,
          "the underside is gone by the sky cache's split (the cache has no emission: its darkening alone drew a band)")
    check("SampleLevel" not in ub, "the underside reads no texture (the field is built from the sample's own D, L and nS)")
    check(all(k in ub + ns["STORM_UNDERSIDE_APPLY"] for k in ("UnderA.", "UnderB.", "UnderC.")), "the underside's look is all run-time numbers")
    check("SunLum.w" in ns["STORM_UNDERSIDE_APPLY"], "the pale faces go with the sun (no glow at dusk or night)")
    check('cloud_code(False, under, "max(stepM, h)")' in cache_fn, "the sky cache resolves the rolls against its own step")
    check("float ShadowD = 1.0;" in cache_fn and "float ShadowD = 0.0;" in cache_fn, "the sky cache's shadow rays skip the underside")
    depth = 0
    for ch in cloud[:cloud.index("//@STORM_UNDERSIDE_DECL@")]:
        depth += ch == "{"
        depth -= ch == "}"
    check(depth == 0, "the underside's variables are declared at the top level (the sky cache reads uLit after the block)")
    check('ao_v = "ao = AO;"' in cache_fn, "the sky cache adds no lift (its copy of the field is 0 past the split)")
    deck = cloud[cloud.index("if (DeckGlow.x > 0.0"):]
    deck = deck[:deck.index("}")]
    check("UNDER_MOD" in deck, "the deck's own glow takes the field (mean-free modulation by UnderA.x)")
    check("2.0 * lit - 1.0" in ub and "UnderC.y" in ub, "the modulation is mean-free and the pale faces have a threshold")
    check("UNDER_MOD" not in ns["churn_code"](cloud, True, False) and "1.0" in ns["churn_code"](cloud, True, False), "without the block the deck glow is main's")
    check("connect_shadow_distance(mat, attr, c)" in layers_fn, "the live clouds wire ShadowSampleDistance")
    under_h = open(UNDER_H, encoding="utf-8").read()
    defaults = re.search(r"kUnderDefaults\[12\]\s*=\s*\{([^}]*)\}", under_h)
    if defaults:
        cpp = [float(x.strip().rstrip("f")) for x in defaults.group(1).split(",") if x.strip()]
        mat = list(ns["UNDER"]["A"]) + list(ns["UNDER"]["B"]) + list(ns["UNDER"]["C"])
        check(cpp == [float(x) for x in mat], f"the C++ defaults (kUnderDefaults) equal the material's UNDER {mat}")
    else:
        check(False, "StormUnderside.h has kUnderDefaults[12]")

    for rate in re.findall(r"Phase \* ([0-9.]+)", ns["SCUD_CODE"]):
        tiles = float(rate) * 1000.0
        check(abs(tiles - round(tiles)) < 1e-9, f"M_Scud's boil at {rate} a second: {tiles:g} whole tiles every 1000 s")
    check("FMath::Fmod(ScudPhase + Dt, 1000.0)" in env, "the C++ wraps the scud's phase at 1000 s")
    wrap = 400000.0
    # The billow tiles under the underside's 0.5 scale: 2 km; its drift (Churn.zw * 0.0005 tile units a metre) wraps whole.
    # The rise is not wrapped (a slanted axis): a float's step at 3,000 km is a quarter metre, far under the 110 m texels.
    check(math.ulp(3.0e6) * 2 ** 29 < 0.5, "the unwrapped rise keeps float precision for 100 hours at the cap")
    check((wrap * 0.0005) == round(wrap * 0.0005), "the underside's drift wraps on whole billow tiles")

    # 7. A numeric model: a rigid rise keeps the distance between samples (no stretch), and the value blend stays in range.
    def rise_sample(pt, t, speed=cap):
        rise = (0.0, 0.0, 1.0)
        return tuple(p - r * speed * t for p, r in zip(pt, rise))
    a0, b0 = (0.0, 0.0, 600.0), (900.0, 300.0, 700.0)
    worst = 0.0
    for t in (0.0, 60.0, 600.0, 3600.0):
        a, b = rise_sample(a0, t), rise_sample(b0, t)
        worst = max(worst, abs(math.dist(a, b) - math.dist(a0, b0)))
    check(worst < 1e-6, "the rise is rigid: two sample points keep their distance over an hour (no stretch)")
    ok = True
    for still, moving in ((0.2, 0.9), (0.7, 0.1), (0.5, 0.5)):
        for d in range(0, 6001, 250):
            w = 1.0 - smooth(near, far, d)
            v = still + (moving - still) * w
            ok &= min(still, moving) - 1e-9 <= v <= max(still, moving) + 1e-9
    check(ok, "the near-far blend is by value and stays between the still and moving samples")

    print("All checks passed." if not FAILS else f"{len(FAILS)} check(s) failed.")
    return 0 if not FAILS else 1


def smooth(e0, e1, x):
    t = min(max((x - e0) / (e1 - e0), 0.0), 1.0)
    return t * t * (3.0 - 2.0 * t)


if __name__ == "__main__":
    sys.exit(main())

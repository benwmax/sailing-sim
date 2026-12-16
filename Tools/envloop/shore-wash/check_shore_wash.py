"""Waves at the shore: self-checks that need no engine.   python3 -I Tools/envloop/shore-wash/check_shore_wash.py

  rows     the shader text (shore_wash.PHASE, LEVEL, WET_TOP), run on numpy by Tools/texloop/dock/hlsl_np.py, gives the
           numbers Sailing::FShoreWash gives (ShoreWash.h): REFERENCE was printed by the C++, and
           SailingSim.Visual.ShoreWash holds the C++ to the same rows
  bank     the bank's text on a 1 in 10 bank through two waves: the wet band is only where a wave has been, the foam
           keeps to the water's edge and the ground the wave has just left, foam and colours stay in range, nothing is
           drawn with the wash off or with no waves
  water    the water's wave train on a plane beach: its crests travel toward the bank, it adds no slope in deep water,
           with the wash off or where the pixel is too big for the wave; its foam is a bore's front that reaches the
           waterline as the run-up starts, and the wash over the bank the water has climbed
  ground   M_Ground's generated HLSL carries the bank's text

The water's text is real HLSL (a branch, sincos, the shore map's .g and .ba); flatten() rewrites those few things so the
same lines run on numpy.
"""
import os
import re
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)), "texloop", "dock"))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "ground"))
import hlsl_np as H  # noqa: E402
import shore_wash as W  # noqa: E402

H.NS["clamp"] = np.clip

# H m, T s, slope, clock (cycles), x m, y m -> PhaseAt, SizeAt, LevelAt, WetTopAt, R2 (FShoreWash, printed by the C++).
REFERENCE = [
    (0.25, 2.2, 0.10, 3.40, 12.00, -7.50, 0.153337, 1.087462, 0.101653, 0.102386, 0.127102),
    (0.25, 2.2, 0.10, 3.75, 12.00, -7.50, 0.153337, 1.087462, 0.060702, 0.094230, 0.127102),
    (0.25, 2.2, 0.02, 100.20, -340.00, 951.25, -0.028992, 1.048578, 0.009279, 0.014732, 0.033322),
    (0.25, 2.2, 0.30, 517.90, 2210.50, -80.00, 0.042387, 0.844941, 0.148178, 0.210010, 0.335508),
    (0.10, 1.5, 0.06, 1023.95, 5.00, 5.00, 0.061268, 0.838913, 0.010330, 0.026706, 0.038998),
    (0.50, 3.5, 0.15, 0.05, -15000.00, 23000.00, -0.113418, 0.892406, 0.172213, 0.233754, 0.398168),
    (0.40, 3.0, 0.08, 77.31, 640.00, 64.00, 0.069417, 1.037570, 0.145082, 0.145082, 0.186720),
    (0.03, 1.2, 0.10, 9.99, 1.00, 2.00, 0.106147, 1.173427, 0.006555, 0.019385, 0.024016),
]

FAIL = []


def check(name, ok, detail=""):
    print(("PASS " if ok else "FAIL ") + name + (f": {detail}" if detail else ""))
    if not ok:
        FAIL.append(name)


def field(x, y):
    """Scalars as (H, W, 1) arrays and the float2 position, as hlsl_np wants them."""
    x, y = np.broadcast_arrays(np.asarray(x, float), np.asarray(y, float))
    return dict(uv=np.zeros(x.shape + (2,)), swXY=np.stack([x, y], -1))


def test_rows():
    worst = 0.0
    for h, t, beta, clock, x, y, psi, size, level, top, r2 in REFERENCE:
        env = field([[x]], [[y]])
        env.update(swClock=clock, swTp=t, swH=h, swBeta=beta)
        ns = H.run(W.PHASE + W.LEVEL + W.WET_TOP, env)
        got = [float(np.ravel(ns[k])[0]) for k in ("swPsi", "swS0", "swZ", "swTop", "swR2")]
        worst = max(worst, max(abs(a - b) for a, b in zip(got, (psi, size, level, top, r2))))
    check("the shader text gives FShoreWash's numbers on every reference row", worst < 2e-5, f"worst difference {worst:.2e}")


def test_bank():
    xs = np.linspace(0.0, 24.0, 97)            # along the shore, m
    ys = np.linspace(-0.5, 4.0, 181)           # up the bank, m (0 at the calm waterline)
    X, Y = np.meshgrid(xs, ys)
    code = W.bank(height="hh", nz="nz", col="base", rough="rough", lace="lace", rag="rag")
    r2 = 0.127102
    ok_wet = ok_foam = ok_range = True
    seen_wet = seen_edge = seen_left = 0.0
    for clock in np.arange(5.0, 7.0, 0.05):
        env = field(X, Y)
        env.update(swClock=clock, swTp=2.2, swH=0.25, swOn=1.0, hh=(0.1 * Y)[..., None], nz=1.0 / np.sqrt(1.01),
                   base=np.full(X.shape + (3,), 0.3), rough=np.full(X.shape + (1,), 0.9), lace=0.5, rag=0.5)
        ns = H.run(code, env)
        wet, foam, lev, top, hh = ns["swWet"], ns["swFoam"], ns["swZ"], ns["swTop"], env["hh"]
        ok_wet &= bool((wet[hh > top + 1e-6] == 0).all()) and bool((wet[hh < -0.011] == 0).all()) and bool((top >= lev - 1e-9).all())
        # Foam only near the water's edge or on ground this wave has been over; none far above the wet band.
        ok_foam &= bool((foam[hh > np.maximum(top, lev) + 0.06] < 0.02).all()) and bool((foam[hh < lev - 0.08] < 0.02).all())
        ok_range &= bool((foam >= 0).all() and (foam <= 0.7 + 1e-9).all() and (ns["base"] >= 0).all() and (ns["base"] <= 0.85).all()
                         and (ns["rough"] >= 0.29).all() and (ns["rough"] <= 0.91).all() and (lev < r2).all())
        seen_wet = max(seen_wet, float((wet * (hh > 0.03)).max()))
        seen_edge = max(seen_edge, float(foam[np.abs(hh - lev) < 0.004].max()))
        seen_left = max(seen_left, float(foam[hh > lev + 0.02].max()))
    check("the wet band is only where a wave has been, and never under the water's level", ok_wet)
    check("foam keeps to the water's edge and the ground the wave has just left", ok_foam)
    check("foam, colour, roughness and level stay in range", ok_range)
    check("a wave wets the bank past 3 cm on a 1 in 10 bank, beads its edge and strands lace above it",
          seen_wet > 0.9 and seen_edge > 0.3 and seen_left > 0.05, f"wet {seen_wet:.2f}, edge {seen_edge:.2f}, stranded {seen_left:.2f}")
    for name, kw in (("off", dict(swH=0.25, swOn=0.0)), ("no waves", dict(swH=0.0, swOn=1.0))):
        env = field(X, Y)
        env.update(swClock=5.4, swTp=2.2, hh=(0.1 * Y)[..., None], nz=1.0 / np.sqrt(1.01), base=np.full(X.shape + (3,), 0.3),
                   rough=np.full(X.shape + (1,), 0.9), lace=0.5, rag=0.5, **kw)
        ns = H.run(code, env)
        above = env["hh"][..., 0] > 0.001
        check(f"nothing is drawn above the waterline with the wash {name}",
              bool(np.allclose(ns["base"][above], 0.3) and np.allclose(ns["rough"][above], 0.9)))


def flatten(code):
    """WATER_PIXEL for hlsl_np: its branch opened out, sincos as two calls, the shore map's channels and the parameter's
    w as names, and the pixel's footprint and the map's four neighbouring depths (swTap) given (no ddx and no texture on
    numpy). Nothing else changes."""
    code = re.sub(r"\[branch\] if \(ShoreWash\.w > 0\.0 && sd < swFeel\)\s*\{", "", code)
    code = code[:code.rindex("}")]
    code = code.replace("float swSn, swCs;", "").replace("sincos(swTh, swSn, swCs);", "float swSn = sin(swTh), swCs = cos(swTh);")
    code = re.sub(r"float2 swDx = [^\n]*\n", "", code)
    code = re.sub(r"float swFoot = [^\n]*\n", "", code)
    code = re.sub(r"float swFootL = [^\n]*\n", "", code)
    code = re.sub(r"float4 swTap = 0\.0;\n", "", code)
    code = re.sub(r"\[branch\] if \(sd < 0\.6\) swTap = [^\n]*\n", "", code)
    return code.replace("sm.g", "smG").replace("sm.ba", "smBA").replace("ShoreWash.w", "swW").replace("swTap.w", "swTapW")


def beach(clock, foot=0.01, on=1.0, slope=0.1, shelf=0.0, north=-0.02):
    """A plane beach: the water deepens to the south (x is north, the bank at x = 0), so a wave travels north. With a
    shelf, the first 6 m from the bank are that deep and flat (the lip at 6 m drops at the slope); north > 0 carries on over the land (depth 0)."""
    xs = np.linspace(-14.0, north, 700)
    ys = np.linspace(0.0, 8.0, 5)
    Xn, Ye = np.meshgrid(xs, ys)

    def bed(x):
        # (The map's cells are a metre: the shelf's depth is reached a metre from the bank.)
        d = np.where(x < -6.0, shelf - slope * (x + 6.0), shelf * np.clip(-x, 0.0, 1.0)) if shelf > 0.0 else -slope * x
        return np.where(x < 0.0, d, 0.0)
    depth = bed(Xn)
    reach = min(1.0 + foot, 3.0)
    tap = np.stack([bed(Xn + reach), bed(Xn - reach), depth, depth], -1)
    # Seconds to the waterline at FShoreTravel's speed, sqrt(g clamp(d, 0.08, 1.5)), summed along the way in.
    step = xs[1] - xs[0]
    speed = np.sqrt(9.81 * np.clip(bed(xs), 0.08, 1.5))
    tau = np.cumsum((step / speed)[::-1])[::-1]
    env = dict(uv=np.zeros(Xn.shape + (2,)), p=np.stack([Xn, Ye, np.zeros_like(Xn)], -1), sd=depth[..., None],
               smG=np.broadcast_to(tau, Xn.shape)[..., None], smBA=np.broadcast_to(np.array([1.0, 0.0]), Xn.shape + (2,)),
               ShoreWash=np.array([clock, 2.2, 0.25]), swW=on, swFoot=foot, swFootL=foot, swTap=tap, swTapW=tap[..., 3:4], ShoreRect=np.array([0.0, 0.0, 512.0, 1.0]),
               sx=np.zeros(Xn.shape + (1,)), sy=np.zeros(Xn.shape + (1,)))
    ns = H.run(flatten(W.WATER_PIXEL), env)
    return xs, depth, ns


def test_water():
    xs, depth, a = beach(20.00)
    _, _, b = beach(20.05)
    form_a, form_b = a["swForm"][2, :, 0], b["swForm"][2, :, 0]
    feel = float(np.ravel(a["swFeel"])[0])
    brk = float(np.ravel(a["swBreak"])[0])
    check("the wave feels the bed in 1.2 m and breaks in 0.42 m (FShoreWash::BreakDepth)", abs(feel - 1.203) < 0.01 and abs(brk - 0.418) < 0.01,
          f"{feel:.3f} m, {brk:.3f} m")
    # The crests (form passing its top) are further north, nearer the bank, a twentieth of a period later.
    zone = (depth[2] > 0.1) & (depth[2] < 0.9)

    def crests(f):
        k = np.where((f[1:-1] > f[:-2]) & (f[1:-1] >= f[2:]) & (f[1:-1] > 0.9) & zone[1:-1])[0] + 1
        return xs[k]
    ca, cb = crests(form_a), crests(form_b)
    moved = [float(cb[np.argmin(np.abs(cb - c))] - c) for c in ca] if len(ca) and len(cb) else []
    check("crests travel toward the bank", bool(moved) and all(0.02 < m < 0.4 for m in moved), ", ".join(f"{m:+.2f} m" for m in moved))
    check("no slope where the bed is out of the wave's reach", bool(np.abs(a["sx"][depth > feel]).max() == 0.0))
    check("the slope is the surface falling toward the bank ahead of a crest",
          bool(all(a["sx"][2, min(np.searchsorted(xs, c + 0.25), len(xs) - 1), 0] < 0 for c in ca)))
    check("slopes stay under the clamp", float(np.abs(a["sx"]).max()) <= 0.6 and float(np.abs(a["sy"]).max()) < 1e-9)
    # The bore's front (the foam's jump along the way in) is nearer the bank a twentieth of a period later, and reaches the
    # waterline as the run-up starts (cycle 0 of the bank's stroke: clock + phase - lag whole).
    inz = (depth[2] > 0.03) & (depth[2] < 0.8 * brk)

    def front(ns):
        u = ns["swU"][2, :, 0]
        k = np.where((u[1:] > u[:-1] + 0.5) & inz[1:])[0]
        return xs[k]
    fa, fb = front(a), front(b)
    fmoved = [float(fb[np.argmin(np.abs(fb - c))] - c) for c in fa] if len(fa) and len(fb) else []
    check("the bore's foam front travels toward the bank", bool(fmoved) and all(0.02 < m < 0.4 for m in fmoved), ", ".join(f"{m:+.2f} m" for m in fmoved))
    psi = float(a["swPsi"][2, -1, 0])
    _, _, hit = beach(20.0 + (1.0 - (20.0 + psi - W.LAG) % 1.0) + 0.02)
    # (The front wavers by up to 0.085 of a cycle along the shore: swWob.)
    uh = float(hit["swU"][2, -1, 0])
    check("the front is at the waterline as the run-up starts", min(uh, 1.0 - uh) < 0.12, f"u {uh:.3f}")
    check("foam on the bore and at the waterline, none past the break", float(a["swLap"].max()) > 0.3 and float(a["swLap"][:, depth[2] > 1.05 * brk + 0.3].max()) < 0.02,
          f"max {float(a['swLap'].max()):.2f}")
    # A shelf 3 cm deep and 6 m wide (the bulkhead lot): the wash keeps to the waterline, it does not paint the shelf.
    # And the land has it only beside the water. (Over a whole wave: the wash comes and goes with the run-up.)
    sh = [beach(20.0 + k / 8.0, shelf=0.03, north=6.0) for k in range(8)]
    sx_ = sh[0][0]
    wash = np.max([n["swWash"][2, :, 0] for _, _, n in sh], 0)
    check("on a shallow shelf the wash keeps within 1.6 m of the waterline, with no second line at the shelf's lip",
          float(wash[(sx_ > -0.3) & (sx_ < 0.0)].max()) > 0.5 and float(wash[(sx_ > -8.0) & (sx_ < -1.6)].max()) < 0.05,   # (under 0.05 of cover the web draws nothing)
          f"at the line {float(wash[(sx_ > -0.3) & (sx_ < 0.0)].max()):.2f}, out on the shelf and past its lip {float(wash[(sx_ > -8.0) & (sx_ < -1.6)].max()):.3f}")
    check("the land has the wash beside the water only", float(wash[(sx_ > 0.0) & (sx_ < 0.5)].max()) > 0.5 and float(wash[sx_ > 1.6].max()) == 0.0,
          f"beside {float(wash[(sx_ > 0.0) & (sx_ < 0.5)].max()):.2f}, inland {float(wash[sx_ > 1.6].max()):.3f}")
    pl = [beach(20.0 + k / 8.0) for k in range(8)]
    wp = np.max([n["swWash"][2, :, 0] for _, _, n in pl], 0)
    check("a plain 1 in 10 beach keeps its wash (the first 0.3 m)", float(wp[pl[0][0] > -0.3].min()) > 0.5, f"{float(wp[pl[0][0] > -0.3].min()):.2f}")
    _, _, off = beach(20.0, on=0.0)
    check("off: no slope and no foam", float(np.abs(off["sx"]).max()) == 0.0 and float(off["swLap"].max()) == 0.0)
    _, _, far = beach(20.0, foot=4.0)
    check("a pixel too big for the wave draws flat water", float(np.abs(far["sx"]).max()) == 0.0)


def test_bimini():
    # Run the actual crest and foam expressions along a line of travel times.
    # Each column is a different distance offshore along the same shore normal.
    def sample(clock, height=0.32, east=0.9, offset=-8.0):
        travel = np.linspace(0.0, 7.2, 721).reshape(1, -1, 1)
        xy = np.zeros((1, travel.size, 2))
        xy[..., 1] = offset
        env = dict(uv=xy, p=xy, SurfAnchor=np.zeros_like(xy), ShoreWash=np.array([clock, 2.4, height]),
                   travel=travel, east=east, sd=0.30, swLap=0.0, spacing=0.5, swRise=0.0)

        def run(text):
            body = H.branch(text, "[branch]").replace("float4 surfMap = sm;", "")
            body = body.replace("surfMap.g", "travel").replace("surfMap.a", "east")
            return H.run(re.sub(r"\s+", " ", re.sub(r"//[^\n]*", "", body)), env)
        return run(W.BEACH_VERTEX)["swRise"], run(W.BEACH_PIXEL)["swLap"]

    # 0.1 cycles at 2.4 seconds advances 24 samples of 0.01 seconds.
    # Compare one entire period since the foam saturates over a flat peak.
    rise, foam = sample(0.4)
    later, white = sample(0.5)
    check("Bimini crest and white water move shoreward together",
          all(np.allclose(a[:, 240:480], b[:, 216:456], atol=1e-6) for a, b in ((rise, later), (foam, white))))
    check("depth-limited breaker and bounded foam",
          0.05 < rise.max() <= 0.39 * 0.30 and 0.7 < foam.max() <= 1 and foam.min() >= 0)
    for name, kwargs in (("sheltered harbour", dict(offset=150)), ("calm", dict(height=0)), ("opposite coast", dict(east=-1))):
        z, f = sample(0.4, **kwargs)
        check("no extra Bimini surf in " + name, np.all(z == 0) and np.all(f == 0))


def test_ground():
    import ground_hlsl
    code = ground_hlsl.build()
    check("M_Ground's HLSL carries the bank's text", "swWet" in code and "{SHORE_WASH}" not in code and "ShoreWash.w" in code)


if __name__ == "__main__":
    test_rows()
    test_bank()
    test_water()
    test_bimini()
    test_ground()
    print("FAILED: " + ", ".join(FAIL) if FAIL else "all passed")
    sys.exit(1 if FAIL else 0)

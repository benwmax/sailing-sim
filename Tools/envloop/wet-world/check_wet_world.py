"""Holds the wet world's shader text (wet_world.py) to its limits by running the text itself on numpy (hlsl_np), and
keeps it in step with Source/SailingPhysics/Public/WetWorld.h and the materials that paste it. No Unreal, no GPU.

    python3 -I Tools/envloop/wet-world/check_wet_world.py
"""
import os
import re
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
for p in (HERE, os.path.join(REPO, "Tools", "texloop", "dock"), os.path.join(REPO, "Tools", "envloop", "ground")):
    if p not in sys.path:
        sys.path.insert(0, p)
import hlsl_np as H  # noqa: E402
import wet_world as W  # noqa: E402

FAIL = []


def check(name, ok, detail=""):
    print(("PASS " if ok else "FAIL ") + name + (f" ({detail})" if detail else ""))
    if not ok:
        FAIL.append(name)


def grid(n=64):
    x = np.linspace(0.0, 200.0, n)
    X, Y = np.meshgrid(x, x)
    return dict(uv=np.zeros(X.shape + (2,)), pwXY=np.stack([X, Y], -1))


def plant(u, t, h, rand=0.5, dist=20.0, on=1.0, d=(1.0, 0.0), rng=80.0):
    env = grid()
    env.update(pwDir=np.array(d, float), pwU=u, pwT=t, pwTravel=(W.GUST_SPEED * u + 1.0) * t, pwH=h, pwRand=rand, pwDist=dist, pwOn=on, pwRange=rng)
    return H.run(W.GUST + W.BEND, env)


def test_gust():
    # The waves travel downwind at about the wind's speed: the pattern at t + dt is the one at t shifted by c dt.
    u = 15.0
    c = W.GUST_SPEED * u + 1.0
    dt = 2 * (200.0 / 63) / c   # two cells
    a = plant(u, 10.0, 1.0)["pwG"][..., 0]
    b = plant(u, 10.0 + dt, 1.0)["pwG"][..., 0]
    x = np.linspace(0.0, 200.0, 64)
    k = int(round(c * dt / (x[1] - x[0])))
    shifted = np.allclose(b[:, k:], a[:, :-k], atol=0.06) if k > 0 else False
    check("gust waves run downwind at about the wind's speed", shifted, f"{c:.1f} m/s, {k} cells in {dt} s")
    g = a
    check("gust strength stays in 0..1 and covers both", g.min() >= 0.0 and g.max() <= 1.0 and g.max() > 0.8 and g.min() < 0.2,
          f"{g.min():.2f}..{g.max():.2f}")
    # The run wraps at GUST_WRAP_M without a seam, and the phase comes from the summed run, not speed x time.
    env = grid()
    env.update(pwDir=np.array([1.0, 0.0]), pwU=u, pwTravel=37.0)
    g1 = H.run(W.GUST, env)["pwG"]
    env.update(pwTravel=37.0 + W.GUST_WRAP_M)
    g2 = H.run(W.GUST, env)["pwG"]
    check("the gust run wraps without a seam", np.allclose(g1, g2, atol=1e-6))
    check("GUST reads the summed run, never speed x time", "pwTravel" in W.GUST and "pwT" not in W.GUST.replace("pwTravel", ""))
    calm = plant(2.0, 10.0, 1.0)
    check("no gust waves in light air", float(np.max(calm["pwGate"])) == 0.0)


def test_bend():
    worst = 0.0
    for u in (0.0, 3.0, 8.0, 14.0, 20.0, 30.0, 45.0):
        for t in np.linspace(0.0, 30.0, 13):
            for h in (0.2, 0.8, 1.6, 2.4, 3.0):
                ns = plant(u, t, h, rand=0.9)
                off = ns["pwOff"]
                worst = max(worst, float(np.max(np.sqrt(np.sum(off * off, -1)))))
                if not (ns["pwTheta"] <= W.MAX_BEND + 1e-6).all():
                    check(f"tip angle capped at {u} m/s", False)
                    return
    check("a blade never moves past the material's WPO bound", worst * 100.0 <= W.PLANT_MAX_WPO_CM, f"{worst * 100:.0f} cm of {W.PLANT_MAX_WPO_CM:.0f}")
    # A blade keeps its length: the offset point stays on the circle about the foot.
    ns = plant(20.0, 3.0, 1.5)
    p = ns["pwOff"] + np.array([0.0, 0.0, 1.5])
    r = np.sqrt(np.sum(p * p, -1))
    check("blades turn about their foot (length kept, within the small side sway)", np.allclose(r, 1.5, atol=0.02), f"{r.min():.3f}..{r.max():.3f}")
    # Breeze vs gale: a 1.2 m reed's tip moves a few cm in 8 kn and lies well over in 35 kn.
    light = np.max(np.abs(plant(4.0, 5.0, 1.2)["pwOff"][..., 0]))
    gale = np.mean(plant(18.0, 5.0, 1.2)["pwOff"][..., 0])
    check("a reed sways a little in a light breeze and leans hard in a gale", light < 0.15 and gale > 0.45, f"light {light:.2f} m, gale mean {gale:.2f} m")
    far = plant(18.0, 5.0, 1.2, dist=W.FADE_SHARE[1] * 80.0 + 1.0)["pwOff"]
    for tier, r in W.PLANT_RANGE_M.items():
        if r <= 0.0:
            check(f"{tier}: no plant motion at all", np.max(np.abs(plant(18.0, 5.0, 1.2, dist=5.0, rng=r)["pwOff"])) == 0.0)
        else:
            near = np.max(np.abs(plant(18.0, 5.0, 1.2, dist=0.5 * W.FADE_SHARE[0] * r, rng=r)["pwOff"]))
            past = np.max(np.abs(plant(18.0, 5.0, 1.2, dist=W.FADE_SHARE[1] * r + 0.5, rng=r)["pwOff"]))
            check(f"{tier}: plants move inside {r:.0f} m and are still before it", near > 0.2 and past == 0.0, f"{near:.2f} m / {past:.3f} m")
    off = plant(18.0, 5.0, 1.2, on=0.0)["pwOff"]
    check("no motion past the fade distance or with -SailingStillPlants", np.all(far == 0.0) and np.all(off == 0.0))
    # The gale's lean is uneven: gust waves show as a real difference across the bed.
    g = plant(18.0, 5.0, 1.2)["pwOff"][..., 0]
    check("gust waves show as uneven bending across a bed", float(g.max() - g.min()) > 0.2, f"spread {g.max() - g.min():.2f} m")


def test_sheen():
    env = grid()
    env.update(pwDir=np.array([1.0, 0.0]), pwU=16.0, pwT=4.0, pwTravel=(W.GUST_SPEED * 16.0 + 1.0) * 4.0, pwOn=1.0, col=np.full((64, 64, 3), 0.1))
    ns = H.run(W.GUST + W.SHEEN_CODE, env)
    c = ns["col"]
    check("the sheen lightens the grass in the gust waves, by at most a third", c.min() >= 0.1 - 1e-9 and c.max() <= 0.1 * 1.35 + 0.03 and c.max() > 0.11,
          f"{c.min():.3f}..{c.max():.3f}")


OLD_TREE = """
float lean = speed * speed * 0.0022;
float osc = 0.6 * sin(T * (0.9 + 0.25 * sin(phase)) + phase) + 0.3 * sin(T * 2.3 + phase * 1.7);
float sway = lean * (0.75 + 0.35 * osc) * s;
float3 off = float3(wdir * sway, -0.25 * sway * s);
"""


def tree(speed, t, s=1.0, leaf=1.0, code=None):
    env = grid(16)
    env.update(pwDir=np.array([0.6, 0.8]), pwU=speed, pwT=t, pwTravel=(W.GUST_SPEED * speed + 1.0) * t, speed=speed, wdir=np.array([0.6, 0.8]), phase=np.linspace(0, 6, 16)[None, :, None] * np.ones((16, 16, 1)),
               T=t, s=s, Leaf=leaf, VCg=0.3)
    return H.run(code or (W.GUST + W.TREE_SWAY), env)


def test_trees():
    worst = 0.0
    for u in (0.0, 5.0, 11.0, 16.0, 22.0, 30.0, 40.0):
        for t in np.linspace(0.0, 20.0, 21):
            off = tree(u, t)["off"]
            worst = max(worst, float(np.max(np.sqrt(np.sum(off * off, -1)))))
    check("a tree never moves past the material's WPO bound", worst * 100.0 <= W.TREE_MAX_WPO_CM, f"{worst * 100:.0f} cm of {W.TREE_MAX_WPO_CM:.0f}")
    # A light day is Visual V6's sway, unchanged (no flutter compared: leaves).
    diff = 0.0
    for t in np.linspace(0.0, 20.0, 21):
        a = tree(3.5, t, leaf=0.0)["off"]
        b = tree(3.5, t, leaf=0.0, code=OLD_TREE)["off"]
        diff = max(diff, float(np.max(np.abs(a - b))))
    check("in a light breeze the trees sway as before", diff < 1e-6, f"{diff * 100:.2f} cm")

    def travel(u):
        xs = [tree(u, t, leaf=0.0)["off"] for t in np.linspace(0.0, 10.0, 101)]
        return float(np.mean(np.std(np.stack(xs), 0)))
    check("in a gale the crowns move about three times as much as in a fresh breeze", travel(20.0) > 3.0 * travel(9.0),
          f"{travel(9.0) * 100:.1f} cm vs {travel(20.0) * 100:.1f} cm")


def test_flip():
    """Leaf undersides (W.TREE_FLIP, W.FLIP_TONE): none on a light day or with the plants still, a pale band in the gusts of a
    gale that travels with the gust waves, and a crown that only pales, never goes white."""
    def flip(speed, t, on=1.0, open_wind=None, s=1.0):
        env = grid(16)
        ow = speed if open_wind is None else open_wind
        env.update(openSpeed=ow, pwDir=np.array([0.6, 0.8]), pwU=speed, pwT=t, pwTravel=(W.GUST_SPEED * speed + 1.0) * t, speed=speed,
                   wdir=np.array([0.6, 0.8]), phase=np.zeros((16, 16, 1)), T=t, s=s, Leaf=1.0, VCg=0.3, PlantOn=on, Flip=0.0)
        return np.asarray(H.run(W.GUST + W.TREE_SWAY + W.TREE_FLIP, env)["Flip"], float)
    check("no leaf flip below 14 kn", max(float(np.max(flip(W.FLIP_FROM - 0.5, t))) for t in np.linspace(0, 10, 11)) == 0.0)
    check("-SailingDebugFlip (PlantWind 2) marks every crown", float(np.min(flip(2.0, 0.0, on=2.0))) == 2.0)
    check("no leaf flip with the plants held still", max(float(np.max(flip(18.0, t, on=0.0))) for t in np.linspace(0, 10, 11)) == 0.0)
    gale = np.stack([flip(18.0, t) for t in np.linspace(0, 10, 11)])
    share = float(np.mean(gale > 0.75))
    check("in a gale part of the shore flips at a time, not all of it", 0.05 < share < 0.6, f"{share:.0%} of crowns well flipped")
    storm = np.stack([flip(11.0, t) for t in np.linspace(0, 10, 11)])
    check("in a 22 kn storm about a third of the crowns' leaves are turned on average", 0.25 < float(np.mean(storm)) < 0.5, f"mean flip {float(np.mean(storm)):.2f}")
    lee = np.stack([flip(3.0, t, open_wind=12.0) for t in np.linspace(0, 10, 11)])
    check("a shore tree in the land's lee still flips in a storm's open wind", float(np.mean(lee)) > 0.2, f"mean flip {float(np.mean(lee)):.2f}")
    check("a crown turns as one (the inner and outer cards alike: no leopard spots)", np.allclose(flip(18.0, 1.0, s=0.0), flip(18.0, 1.0, s=1.0)))
    check("the trees' gust length divides the wrap (seamless)", abs(W.GUST_WRAP_M / W.FLIP_LEN - round(W.GUST_WRAP_M / W.FLIP_LEN)) < 1e-9)
    a, b = flip(18.0, 0.0), flip(18.0, 2.0)
    check("the pale band moves with the gust waves", float(np.mean(np.abs(a - b))) > 0.05)
    env = grid(4)
    env.update(c=np.full((4, 4, 3), [0.05, 0.09, 0.03]), Flip=np.ones((4, 4, 1)), PlantPx=1.0)
    pale = np.asarray(H.run(W.FLIP_TONE, env)["c"], float)
    lum0, lum1 = 0.3 * 0.05 + 0.59 * 0.09 + 0.11 * 0.03, float(np.mean(pale.reshape(-1, 3) @ np.array([0.3, 0.59, 0.11])))
    env["Flip"] = np.full((4, 4, 1), 2.0)
    env["PlantPx"] = 2.0
    check("the debug flip paints crowns magenta", np.allclose(np.asarray(H.run(W.FLIP_TONE, env)["c"], float), [1.0, 0.0, 1.0]))
    env["Flip"] = np.zeros((4, 4, 1))
    check("the flag without the vertex value paints cyan", np.allclose(np.asarray(H.run(W.FLIP_TONE, env)["c"], float), [0.0, 1.0, 1.0]))
    env["Flip"], env["PlantPx"] = np.ones((4, 4, 1)), 1.0
    check("a fully flipped crown is about a third brighter (Dec 8: doubled read as leopard spots in sun)", 1.25 * lum0 < lum1 < 1.5 * lum0 and float(np.max(pale)) < 0.2,
          f"luminance {lum0:.3f} -> {lum1:.3f}")


def ground_env(wet, n=48):
    env = dict(uv=np.zeros((n, n, 2)), Wetness=np.array(wet, float), base=np.full((n, n, 3), 0.3), rough=np.full((n, n, 1), 0.9),
               dark=0.4, rwet=0.35, wtNz=np.linspace(0.8, 1.0, n)[None, :, None] * np.ones((n, n, 1)),
               wtLow=np.linspace(0.0, 1.0, n)[:, None, None] * np.ones((n, n, 1)), wtBare=1.0, wtDry=1.0)
    return env


def test_ground():
    dry = H.run(W.GROUND, ground_env([0, 0, 0, 0]))
    check("dry ground is untouched", np.allclose(dry["base"], 0.3) and np.allclose(dry["rough"], 0.9) and float(np.max(dry["wtPud"])) == 0.0)
    wet = H.run(W.GROUND, ground_env([1, 1, 0, 0]))
    flat = wet["wtNz"][..., 0] > 0.97
    slope = wet["wtNz"][..., 0] < 0.88
    check("soaked ground goes dark", float(np.max(wet["base"])) < 0.3 * (1 - 0.4 * 0.75) + 1e-6)
    check("flat ground glistens, slopes stay dull (#804's rule)", float(np.max(wet["rough"][flat])) <= W.FILM_ROUGH + 1e-6
          and float(np.min(wet["rough"][slope])) >= 0.62 - 1e-6)
    check("no puddles until the ground is soaking", float(np.max(wet["wtPud"])) == 0.0)
    pud = H.run(W.GROUND, ground_env([1, 1, 1, 0]))
    share = float(np.mean(pud["wtPud"][pud["wtNz"][..., 0] > 0.99] > 0.5))
    check("in a downpour puddles cover the low part of flat ground, not all of it", 0.15 < share < 0.6, f"{share:.0%} of the flattest ground")
    check("puddles are mirror smooth", float(np.min(pud["rough"])) >= W.PUDDLE_ROUGH - 1e-6 and float(np.min(pud["rough"])) < 0.1)
    under = ground_env([1, 1, 1, 0])
    under["wtDry"] = 0.0
    u = H.run(W.GROUND, under)
    check("nothing changes under the water", np.allclose(u["base"], 0.3) and np.allclose(u["rough"], 0.9))
    grass = ground_env([1, 1, 1, 0])
    grass["wtBare"] = 0.0
    check("no puddles on grass", float(np.max(H.run(W.GROUND, grass)["wtPud"])) == 0.0)
    # A soaked lawn keeps its own wet roughness: glossed to the bare film's 0.30 it read as a silver sheet (eye check Dec 6).
    lawn = ground_env([1, 1, 0, 0])
    lawn["wtBare"] = 0.0
    lawn["rwet"] = 0.55
    g = H.run(W.GROUND, lawn)
    check("soaked grass stays matte (its own wet roughness, not the bare film)", float(np.min(g["rough"])) >= 0.55 - 1e-6)


def test_surface():
    n = 8
    env = dict(uv=np.zeros((n, n, 2)), Wetness=np.array([1.0, 1.0, 1.0, 0.0]), col=np.full((n, n, 3), 0.5),
               rough=np.linspace(0.05, 0.95, n)[None, :, None] * np.ones((n, n, 1)), wtUp=np.linspace(0, 1, n)[:, None, None] * np.ones((n, n, 1)), wtGlow=0.0)
    ns = H.run(W.SURFACE, env)
    glossy = env["rough"][..., 0] < 0.4
    check("gloss paint, glass and metal don't darken", np.allclose(ns["col"][glossy], 0.5))
    check("rough decks and concrete darken, by at most 38%", float(np.min(ns["col"])) >= 0.5 * 0.62 - 1e-9 and float(np.min(ns["col"])) < 0.4)
    up = env["wtUp"][..., 0] > 0.99
    check("decks and roads facing up take the film's gloss", float(np.max(ns["rough"][up])) <= 0.18 + 1e-6)
    check("roughness only falls", bool(np.all(ns["rough"] <= env["rough"] + 1e-9)))
    env["wtGlow"] = 1.0
    env["col"] = np.full((n, n, 3), 0.5)
    lamp = H.run(W.SURFACE, env)
    check("lamps are left alone", np.allclose(lamp["col"], 0.5))


def header_constants():
    text = open(os.path.join(REPO, "Source", "SailingPhysics", "Public", "WetWorld.h"), encoding="utf-8").read()
    return {m.group(1): float(m.group(2)) for m in re.finditer(r"static constexpr double (\w+) = ([0-9.]+);", text)}


def wetness(steps, rain, wind=5.0, day=1.0, dt=0.5, start=None):
    """FGroundWetness::Step in Python, from WetWorld.h's constants (the C++ test holds the same curve)."""
    k = header_constants()
    s, w, p = start or (0.0, 0.0, 0.0)
    drive = np.sqrt(np.clip(rain, 0, 1))
    dry = (1 + k["WindDryPerMs"] * min(max(wind, 0), 30)) * (1 + (k["SunDryFactor"] - 1) * day)
    relax = lambda x, tgt, sec: tgt + (x - tgt) * np.exp(-dt / max(sec, 1e-3))  # noqa: E731
    for _ in range(steps):
        if drive > 0:
            s, w = relax(s, 1.0, k["SheenWetSeconds"] / drive), relax(w, 1.0, k["WetWetSeconds"] / drive)
        else:
            s, w = relax(s, 0.0, k["SheenDrySeconds"] / dry), relax(w, 0.0, k["WetDrySeconds"] / dry)
        tgt = min(1.0, (rain - k["PuddleRain"]) / (1 - k["PuddleRain"]) * 1.5) if rain >= k["PuddleRain"] else 0.0
        if tgt > p and w > 0.7:
            p = relax(p, tgt, k["SoakWetSeconds"] / max(drive, 0.1))
        elif drive <= 0:
            p = relax(p, 0.0, k["SoakDrySeconds"] / dry)
        w = max(w, p)
    return s, w, p


def test_timeline():
    s, w, p = wetness(120, 1.0)          # a minute of downpour
    check("a minute of downpour: glossy and dark", s > 0.95 and w > 0.7, f"sheen {s:.2f}, wet {w:.2f}")
    s, w, p = wetness(1200, 1.0)         # ten minutes
    check("ten minutes of downpour: puddles", p > 0.9, f"soak {p:.2f}")
    s2, w2, p2 = wetness(240, 0.0, start=(s, w, p))   # two minutes after it stops, breezy afternoon
    check("two minutes after the rain the gloss is gone, the ground still dark, the puddles still there", s2 < 0.1 and w2 > 0.5 and p2 > 0.5,
          f"sheen {s2:.2f}, wet {w2:.2f}, soak {p2:.2f}")
    s3, w3, p3 = wetness(2400, 0.0, start=(s, w, p))  # twenty minutes
    check("twenty minutes after, dry again in sun and a breeze", w3 < 0.1, f"wet {w3:.2f}")
    _, _, pd = wetness(2400, 0.15)
    check("a drizzle never makes puddles", pd == 0.0)


def test_wiring():
    src = open(os.path.join(REPO, "scripts", "make_materials.py"), encoding="utf-8").read()
    for name in ("W.GUST", "W.BEND", "W.SHEEN_CODE", "W.TREE_SWAY", "W.TREE_FLIP", "W.FLIP_TONE", "W.GROUND", "W.SURFACE", "W.BARK", "W.TREE_MAX_WPO_CM", "W.PLANT_MAX_WPO_CM"):
        check(f"make_materials.py pastes {name}", name in src)
    hdr = open(os.path.join(REPO, "Source/SailingPhysics/Public/WetWorld.h")).read()
    import re as _re
    def hconst(n):
        return float(_re.search(n + r" = ([0-9.]+)", hdr).group(1))
    check("FGustTravel matches wet_world.py", hconst("SpeedShare") == W.GUST_SPEED and hconst("WrapM") == W.GUST_WRAP_M and hconst("FloorMs") == 1.0)
    mm = open(os.path.join(REPO, "scripts/make_materials.py")).read()
    check("every material with GUST reads MPC_World.GustTravel", mm.count("float pwTravel = Travel;") == 4 and mm.count('parameter_name="GustTravel"') >= 3)
    check("the game sets MPC_World.GustTravel", 'TEXT("GustTravel")' in open(os.path.join(REPO, "Source/SailingSim/Private/BlownLeaves.cpp")).read())
    for name in ("Wetness", "PlantWind"):
        check(f"MPC_World gets {name}", f'"{name}"' in src)
    import ground_hlsl
    code = ground_hlsl.build()
    check("M_Ground's HLSL carries the wet ground text", "wtPud" in code and "Wetness.z" in code)
    env = open(os.path.join(REPO, "Source", "SailingSim", "Private", "BlownLeaves.cpp"), encoding="utf-8").read()
    check("the game sets MPC_World.Wetness and PlantWind", 'TEXT("Wetness")' in env and 'TEXT("PlantWind")' in env)
    tick = open(os.path.join(REPO, "Source", "SailingSim", "Private", "SailingEnvironment.cpp"), encoding="utf-8").read()
    check("the environment steps the wet world and the leaves each frame", "UpdateWetWorld(" in tick and "UpdateBlownLeaves(" in tick)
    plants = open(os.path.join(REPO, "Source", "SailingSim", "Private", "ShorePlants.cpp"), encoding="utf-8").read()
    check("ShorePlants.cpp's twin names are the ones build_shore_plants writes",
          "MI_PlantWind_" in plants and "MI_ShoreWind_" in plants and 'f"MI_PlantWind_{slot}"' in src and '"MI_ShoreWind_" + name' in src)
    # The plants' fade ends inside the distance the components stop running the vertex offset.
    sp = open(os.path.join(REPO, "Source", "SailingSim", "Private", "ShorePlants.cpp"), encoding="utf-8").read()
    ranges = {k: float(v) for k, v in re.findall(r"ESailingQuality::(\w+): return ([0-9.]+)f;", sp)}
    check("ShorePlants.cpp's ranges per tier are wet_world.PLANT_RANGE_M", ranges == W.PLANT_RANGE_M, str(ranges))
    check("the plants' motion has faded out before the vertex offset stops", W.FADE_SHARE[1] < 1.0 and "SetWorldPositionOffsetDisableDistance(int32(Range * 100.f))" in sp)
    check("the game sets MPC_World.PlantWindRange and the WPO reads it",
          'TEXT("PlantWindRange")' in env and "float pwRange = Range;" in src and 'parameter_name="PlantWindRange"' in src)


if __name__ == "__main__":
    test_gust()
    test_bend()
    test_sheen()
    test_trees()
    test_flip()
    test_ground()
    test_surface()
    test_timeline()
    test_wiring()
    print("FAILED: " + ", ".join(FAIL) if FAIL else "all passed")
    sys.exit(1 if FAIL else 0)

"""Offline math checks for M_RainContinuous. Run with python3 -I Tools/rain/check_continuous.py."""
import ast
import math
import random
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BOX = 16.0


def check_wiring():
    source = (ROOT / "scripts/make_materials.py").read_text()
    shaders = {n.targets[0].id: n.value.value for n in ast.parse(source).body
               if isinstance(n, ast.Assign) and isinstance(n.targets[0], ast.Name)
               and isinstance(n.value, ast.Constant)}
    vertex = shaders["CONTINUOUS_RAIN_WPO"]
    alpha = shaders["CONTINUOUS_RAIN_ALPHA"]
    for expression in ("30.0 + floor(sizeKey * 25.0)", "0.12 * sin(phase)",
                       "0.048 * length(Flow.xy) * cos(phase)", "- EyeVelocity.xyz",
                       "smoothstep(5.5, 7.9, d)", "d * 0.035", "speed / 160.0"):
        assert expression in vertex, expression
    assert "min(0.24, 0.18 * Rain * Ink * taper)" in alpha
    controller = (ROOT / "Source/SailingSim/Private/SailingEnvironment.cpp").read_text()
    default = controller.index("RainDebugGain = bContinuousRain ? 1.6f : 1.f;")
    assert controller.index("bContinuousRain = true;") < default < controller.index('TEXT("SailingRainGain=")')
    assert "if (bContinuousRain) return 0;" in controller
    assert "if (!bContinuousRain && !bClassicRain && (bKeepBlur" in controller
    assert "constexpr double Box = 16.0;" in controller
    assert "build(build_rain_continuous)" in source
    for parameter in ("DropShift", "Flow", "EyeVelocity", "Rain", "RainColor"):
        assert f'TEXT("{parameter}")' in controller and f'"{parameter}"' in source


def wrap(x):
    return (x + BOX / 2) % BOX - BOX / 2


def smooth(a, b, x):
    u = max(0, min(1, (x - a) / (b - a)))
    return u * u * (3 - 2 * u)


def drop(seed, time, wind, eye):
    # Steady wind is the exact solution of the controller's trapezoidal advection.
    x, y, z = seed
    size = (23.17*x + 45.31*y + 79.73*z) % 1
    weight = (67.51*x + 13.19*y + 31.47*z) % 1
    cycles = 30 + math.floor(size * 25)
    phase = (math.hypot(*wind) * time * 0.4) % math.tau
    angles = [math.tau * k + phase for k in (y+x, x-y)]
    pos = [wrap(seed[i]*BOX + wind[i]*time + 0.12*math.sin(a) - eye[i])
           for i, a in enumerate(angles)]
    pos.append(wrap(z*BOX - BOX*((time % 96 / 96 * cycles) % 1) - eye[2]))
    vel = [wind[i] + 0.048*math.hypot(*wind)*math.cos(a) for i, a in enumerate(angles)]
    vel.append(-cycles * BOX / 96)
    d = max(0.001, math.hypot(*pos))
    radial = sum(p*v for p, v in zip(pos, vel)) / d
    travel = math.hypot(*(v - p/d*radial for p, v in zip(pos, vel))) / 160
    limit = d * 0.035
    trail = travel * limit / math.hypot(travel, limit)
    diameter = 0.001 + 0.0025 * size
    width = max(diameter, d * 0.0018)
    fade = smooth(0.9, 2.2, d) * (1 - smooth(5.5, 7.9, d))
    ink = fade * (0.28 + 0.72 * weight) * math.sqrt(diameter / width) * min(1, 0.12 / max(travel, 0.001))
    return pos, vel, min(0.24, 0.18 * 1.6 * ink), (trail + width) / d


def main():
    check_wiring()
    rng = random.Random(0x7A1D)
    wind = (14, -6)
    eye = (20001, -76234, 2)
    speeds, depths, peaks, spans = [], set(), [], []
    for _ in range(6000):
        seed = [rng.random() for _ in range(3)]
        pos, vel, peak, span = drop(seed, 96, wind, eye)
        assert 0 <= peak <= 0.24
        assert -9 <= vel[2] <= -5
        assert math.hypot(vel[0]-wind[0], vel[1]-wind[1]) <= 0.068*math.hypot(*wind)
        speeds.append(vel)
        if peak:
            depths.add(int(math.hypot(*pos)*10))
            peaks.append(peak)
            spans.append(span)
            assert span < 0.039
        # Check actual displacement across time wrap, with a moving observer.
        dt = 1.e-5
        camera_v = (3, -1, 0.25)
        prev_eye = [p - dt*v for p, v in zip(eye, camera_v)]
        prev = drop(seed, 96-dt, wind, prev_eye)[0]
        for i in range(3):
            assert abs(wrap(pos[i]-prev[i])/dt - (vel[i]-camera_v[i])) < 0.001
        if math.hypot(*pos) >= 7.9:
            assert peak == 0
    assert len(depths) > 55 and len(set(v[2] for v in speeds)) == 25
    for i in range(2):
        assert abs(sum(v[i] for v in speeds)/len(speeds) - wind[i]) < 0.04
    print(f"PASS: {len(depths)} occupied 10 cm distance bins, 25 descent speeds, wind and wrap continuity")
    print(f"Full rain, gain 1.6, 6000 seeds: {len(peaks)} in active sphere, max center alpha {max(peaks):.3f}, "
          f"max center-view support {960*max(spans):.1f} px at 1080p, 90 deg horizontal FOV")


if __name__ == "__main__":
    main()

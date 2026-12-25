"""Checks for the rope's wear (docs/texture-loop/rope.md): the numpy twin and the two HLSL copies agree, and the levels
come out in the order a sailor would rank them.

    python3 Tools/rope/test_rope_wear.py
"""
import json
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
import rope_wear as R  # noqa: E402

# the rope lines each copy must carry (rope_wear.py is the reference)
SHARED = ["3.0 + 12.0 * (1.0 - cr)", "0.35 * tK + 0.1 * dK" , "float3(0.19, 0.20, 0.16), 0.45 * "]


def check_covers():
    with open(os.path.join(R.ROPE_DIR, "colourways.json")) as source:
        ways = json.load(source)["colourways"]
    lut = np.asarray(Image.open(os.path.join(R.ROPE_DIR, "T_RopeColourways.png")))
    assert lut.shape == (4, 16, 3) and len(ways) <= 16
    assert [ways[i]["name"] for i in (11, 12)] == ["ocean_silver_fleck", "slate_silver_mix"]
    for i, way in enumerate(ways):
        for row, field in enumerate(("base", "tracer")):
            assert lut[row, i].tobytes() == bytes.fromhex(way[field][1:]), (field, i)
        channel = ["fleck", "spiral", "mix"].index(way["pattern"])
        assert lut[2, i, channel] == 255 and lut[2, i].sum() == 255, i
    maps = R.load_maps()
    for look in (0, 11, 12):
        fresh, mask = R.render_rope(look, 0, 1, maps, length_mm=20)
        old, _ = R.render_rope(look, 15, 0, maps, length_mm=20)
        assert np.abs(fresh[mask].astype(float) - old[mask]).mean() > 5, look


def main():
    check_covers()
    lv = {k: R.rope_wear(a, c) for k, (a, c) in R.LEVELS.items()}
    assert lv["L0"] == (0.0, 0.0, 0.0, 0.0), "a new line has no wear"
    g = {k: v[1] for k, v in lv.items()}
    assert g["L0"] < g["L1"] < g["L3"] < g["L2"] < g["L4"], f"grime order {g}"
    assert lv["L4"][3] > 0.5 and lv["L2"][3] == 0.0, "mildew only on the neglected boat"
    assert R.rope_wear(-1.0, 0.5)[3] == 0.0, "unset Age keeps the old fixed look"
    rope = open(os.path.join(HERE, "cover.hlsl")).read()
    kit = open(os.path.join(REPO, "scripts", "make_materials.py")).read()
    for s in SHARED:
        assert s in rope, "ROPE_CODE lacks " + s
    for s in ("3.0 + 12.0 * (1.0 - cr)", "0.35 * rT + 0.1 * rD", "float3(0.19, 0.20, 0.16), 0.45 * milK"):
        assert s in kit, "BOAT_CODE surf == 9 lacks " + s
    src = open(os.path.join(HERE, "rope_wear.py")).read()
    for s in ("3.0 + 12.0 * (1.0 - care)", "0.35 * t + 0.1 * d", "0.8 * d", "np.array([0.19, 0.20, 0.16])"):
        assert s in src, "rope_wear.py lacks " + s
    assert "0.8 * dK" in rope and "0.8 * rD" in kit
    print("rope wear OK:", {k: tuple(round(x, 2) for x in v) for k, v in lv.items()})


if __name__ == "__main__":
    main()

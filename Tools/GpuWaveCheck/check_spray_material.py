"""Check vertex precision and shader wiring without importing Unreal."""
import ast
from pathlib import Path
from struct import pack, unpack

root = Path(__file__).resolve().parents[2]
source = (root / "scripts/make_materials.py").read_text()
cpp = (root / "Source/SailingSim/Private/GpuSprayVisuals.cpp").read_text()
shader = (root / "Shaders/Private/SailingSpray.usf").read_text()
common = (root / "Shaders/Private/SailingSprayCommon.ush").read_text()
tree = ast.parse(source)
code = next(ast.literal_eval(n.value) for n in tree.body if isinstance(n, ast.Assign)
            and getattr(n.targets[0], "id", None) == "SPRAY_GPU_TEXELS")
assert "int2(max(Index.xy, 0.0) + 0.5)" in code and "SlotB.x *= int(TexelsPerSlot + 0.5)" in code
assert "FVector2D(I % kRow, I / kRow)" in cpp and "FMath::Min(2048, PoolSize())" in cpp
assert "kRow = 256;" in cpp and "#define SP_ROW 256u" in common
assert "kTexels = 3;" in cpp and "#define SP_TEXELS 3u" in common
assert 'scalar(mat, "SprayTexelsPerSlot", 3.0' in source and 'TEXT("SprayTexelsPerSlot")' in cpp
assert '(stride, "TexelsPerSlot")' in source and '"TexelsPerSlot": stride' in source
assert "SP_Shown(Kind, Dist, DrawMask)" in shader
assert shader.index("DropsRW[3u * I] = float4(P, Age)") < shader.index("SP_Shown(")
assert 'connect(water_body, "", glow, "BodyColor")' in source
assert "return Body.rgb * (1.0 - SunGlow.w);" in source
assert "glow += E * saturate(BodyColor.rgb) * (0.06 * SunGlow.w * (1.0 - Foam))" in source


def half(x):
    return unpack("e", pack("e", x))[0]


for count in (1280, 3072):
    addressed = set()
    for slot in range(count):
        x = int(half(slot % 256) + 0.5) * 3
        y = int(half(slot // 256) + 0.5)
        for offset in range(3):
            assert (x + offset, y) not in addressed
            addressed.add((x + offset, y))
            assert y * 768 + x + offset == slot * 3 + offset
    legacy = {int(half(slot) + 0.5) for slot in range(count)}
    print(f"PASS {count} spray slots, {len(addressed)} unique texels, "
          f"{len(set(range(count)) - legacy)} slots missed by legacy binary16 UVs")

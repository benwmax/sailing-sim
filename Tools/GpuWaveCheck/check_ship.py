"""Check the long-hull patch and scalar water material math without Unreal."""
import ast
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
physics = root / "Source/SailingPhysics"
generator = root / "scripts/make_materials.py"
source = generator.read_text()
tree = ast.parse(source)
weights = next(ast.literal_eval(n.value) for n in tree.body if isinstance(n, ast.Assign)
               and getattr(n.targets[0], "id", "") == "FINE_WAKE_WEIGHT")
assert source.count('""" + FINE_WAKE_WEIGHT + """') == 2
mask = next(n.value for n in ast.walk(tree) if isinstance(n, ast.Constant)
            and isinstance(n.value, str) and "float zBody = dot(rel, HullClipD.xyz)" in n.value)
predicate = next(line.strip() for line in mask.splitlines() if "return min(skin." in line)
# Compile the material's scalar expressions alongside the game layout code.
foam = "\n".join(line.strip() for line in source.splitlines()
                 if "cf.g = max(c.g," in line or "cf.b = max(wakeBubble," in line)
assert len(foam.splitlines()) == 2
code = Path(__file__).with_name("ship.cpp.in").read_text()
code = code.replace("MASK", predicate).replace("WEIGHT", weights).replace("FOAM", foam)

with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "ship-check"
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O1", "-ffp-contract=off", "-Wall", "-Wextra", "-Werror",
                    "-I", physics / "Public", "-I", physics / "Private", physics / "Private/GpuWakeReference.cpp",
                    physics / "Private/GpuWaveReference.cpp", "-x", "c++", "-", "-o", exe],
                   input=code, text=True, check=True)
    subprocess.run([exe], check=True)

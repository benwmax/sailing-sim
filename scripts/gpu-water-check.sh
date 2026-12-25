#!/usr/bin/env bash
# docs/gpu-water/: builds SailingPhysics standalone with clang (no Unreal, no GPU) and runs the GPU short waves' checks (the
# same as SailingSim.Visual.GpuWater.*): the compute shaders' arithmetic, read as C++, against the CPU water.
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/mac-job.sh"
REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$REPO_ROOT/Source/SailingPhysics"
OUT="$REPO_ROOT/Artifacts/gpu-water-check"
mkdir -p "$REPO_ROOT/Artifacts"
# An array, not a word-split string: the checkout may live under a path with spaces ("/Volumes/Game Development").
SOURCES=()
for CPP in "$SRC"/Private/*.cpp; do
	[[ "$CPP" == */SailingPhysicsModule.cpp ]] || SOURCES+=("$CPP")
done
clang++ -std=c++17 -O2 -ffp-contract=off -Wall -Wextra -Werror -Wshadow -I"$SRC/Public" "${SOURCES[@]}" "$REPO_ROOT/Tools/GpuWaveCheck/main.cpp" -o "$OUT"
cd "$REPO_ROOT" && "$OUT"

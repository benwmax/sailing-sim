#!/usr/bin/env bash
# Cannon fire standalone (docs/cannon-fire/): builds SailingPhysics with clang (no Unreal) and runs Tools/CannonCheck.
# Usage: scripts/cannon-check.sh [--drill | --recoil | --smoke [seconds] [--wind m/s] [--budget n] | --params] [--fx "Key=V,..."]
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/mac-job.sh"
REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$REPO_ROOT/Source/SailingPhysics"
OUT="$REPO_ROOT/Artifacts/cannon-check"
mkdir -p "$REPO_ROOT/Artifacts"
# An array, not a word-split string: the checkout may live under a path with spaces ("/Volumes/Game Development").
SOURCES=()
for CPP in "$SRC"/Private/*.cpp; do
	[[ "$CPP" == */SailingPhysicsModule.cpp ]] || SOURCES+=("$CPP")
done
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Wshadow -I"$SRC/Public" "${SOURCES[@]}" "$REPO_ROOT/Tools/CannonCheck/main.cpp" -o "$OUT"
cd "$REPO_ROOT" && "$OUT" "$@"

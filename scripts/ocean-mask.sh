#!/usr/bin/env bash
# Gulf swell: builds SailingPhysics standalone and maps FOcean's mask (where the swell reaches) on a world's terrain.
# Usage: scripts/ocean-mask.sh [GalvestonBay|GulfPassage] [swell Hs m] [swell from deg]
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/mac-job.sh"
REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$REPO_ROOT/Source/SailingPhysics"
OUT="$REPO_ROOT/Artifacts/ocean-mask"
mkdir -p "$REPO_ROOT/Artifacts"
# An array, not a word-split string: the checkout may live under a path with spaces ("/Volumes/Game Development").
SOURCES=()
for CPP in "$SRC"/Private/*.cpp; do
	[[ "$CPP" == */SailingPhysicsModule.cpp ]] || SOURCES+=("$CPP")
done
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Wshadow -I"$SRC/Public" "${SOURCES[@]}" "$REPO_ROOT/Tools/OceanMask/main.cpp" -lz -o "$OUT"
cd "$REPO_ROOT" && "$OUT" "$@"

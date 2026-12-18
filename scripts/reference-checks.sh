#!/usr/bin/env bash
# Builds the SailingPhysics sources standalone (no Unreal) and runs the Phase 8 physics checks against real numbers
# (heel tables, tacking angles, roll period, lake waves, capsize behaviour, speed ceilings, Portsmouth ratios).
# Usage: scripts/reference-checks.sh [--quick] [--csv]
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/mac-job.sh"
REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$REPO_ROOT/Source/SailingPhysics"
OUT="$REPO_ROOT/Artifacts/reference-checks"
mkdir -p "$REPO_ROOT/Artifacts"
# An array, not a word-split string: the checkout may live under a path with spaces ("/Volumes/Game Development").
SOURCES=()
for CPP in "$SRC"/Private/*.cpp; do
	[[ "$CPP" == */SailingPhysicsModule.cpp ]] || SOURCES+=("$CPP")
done
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Wshadow -I"$SRC/Public" "${SOURCES[@]}" "$REPO_ROOT/Tools/ReferenceChecks/main.cpp" -o "$OUT"
cd "$REPO_ROOT" && "$OUT" "$@"

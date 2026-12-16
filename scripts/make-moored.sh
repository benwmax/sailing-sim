#!/usr/bin/env bash
# Rebuild only the optional mooring assets. Keep the sailing FBXs and sockets untouched.
source "$(dirname "$0")/env.sh"
set -euo pipefail
cd "$REPO_ROOT"
OUT="$ARTIFACTS/moored"
mkdir -p "$OUT"
SRC="$REPO_ROOT/Source/SailingPhysics"
SOURCES=()
for file in "$SRC"/Private/*.cpp; do
    if [[ "$file" != */SailingPhysicsModule.cpp ]]; then SOURCES+=("$file"); fi
done
clang++ -std=c++17 -O1 -I"$SRC/Public" "${SOURCES[@]}" Tools/BoatExport/main.cpp -o "$OUT/boat-export"
BLENDER="${BLENDER:-$(command -v blender || echo /Applications/Blender.app/Contents/MacOS/Blender)}"
run_blender() {
    "$BLENDER" -b --factory-startup -noaudio --python-exit-code 1 -P "Tools/blender/$1.py" -- "${@:2}"
}
for tag in J22 Catalina22 Catalina30; do
    key=$(echo "$tag" | tr '[:upper:]' '[:lower:]')
    "$OUT/boat-export" "$key" "$OUT/$key.json"
    if [[ "$tag" == J22 ]]; then
        run_blender build_j22 "$OUT/$key.json" "$OUT"
    else
        run_blender build_fleet "$OUT/$key.json" "$tag" "$OUT"
    fi
done
run_blender build_moorings "$OUT"
cp "$OUT/MooringPoints.inl" Source/SailingSim/Private/MooringPoints.inl
if [[ "${1:-}" != --no-import ]]; then
    "$EDITOR_CMD" "$PROJECT" -run=pythonscript -script="$REPO_ROOT/scripts/import_boats.py moored" \
        -unattended -nosplash -nosound -NoP4 -stdout -FullStdOutLogOutput
fi

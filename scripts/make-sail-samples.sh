#!/usr/bin/env bash
# Regenerate the Gallery sail panels from the same strips the sailing meshes use.
set -euo pipefail
source "$(dirname "$0")/env.sh"
out="$ARTIFACTS/models/sails"
mkdir -p "$out"
sources=()
for src in "$REPO_ROOT"/Source/SailingPhysics/Private/*.cpp; do
    [[ "$src" == */SailingPhysicsModule.cpp ]] || sources+=("$src")
done
clang++ -std=c++17 -O2 -I"$REPO_ROOT/Source/SailingPhysics/Public" "${sources[@]}" "$REPO_ROOT/Tools/BoatExport/main.cpp" -o "$out/boat-export"
for key in catalina22 bluebonnet; do "$out/boat-export" "$key" "$out/$key.json"; done
BLENDER="${BLENDER:-$(command -v blender || echo /Applications/Blender.app/Contents/MacOS/Blender)}"
"$BLENDER" -b --factory-startup -noaudio --python-exit-code 1 -P "$REPO_ROOT/Tools/blender/build_sail_samples.py" -- "$out"
if [[ "${1:-}" != --no-import ]]; then
    "$EDITOR_CMD" "$PROJECT" -run=pythonscript -script="$REPO_ROOT/scripts/import_boats.py sailsamples" -unattended -nosplash -nosound -NoP4 -stdout -FullStdOutLogOutput
fi

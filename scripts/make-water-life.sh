#!/usr/bin/env bash
# Wildlife Phase 2b (docs/wildlife-2b/README.md): the water life's bodies in Blender headless
# (Tools/blender/build_water_life.py -> Artifacts/models/water_life/SM_WaterLife_<Shape>.fbx), then the editor builds
# M_WaterLifeMid and imports the bodies into /Game/Wildlife/Water (scripts/import_water_life.py). Run after scripts/build.sh
# and scripts/make-content.sh. Usage: [BLENDER=<blender or a python with bpy>] scripts/make-water-life.sh [--no-import]
source "$(dirname "$0")/env.sh"
set -euo pipefail
OUT="$ARTIFACTS/models/water_life"
mkdir -p "$OUT"
BLENDER="${BLENDER:-$(command -v blender || echo /Applications/Blender.app/Contents/MacOS/Blender)}"
if [[ "$BLENDER" == *python* ]]; then BLEND_RUN=("$BLENDER" "$REPO_ROOT/Tools/blender/build_water_life.py" "$OUT")
else BLEND_RUN=("$BLENDER" -b --factory-startup -noaudio -P "$REPO_ROOT/Tools/blender/build_water_life.py" -- "$OUT"); fi
"${BLEND_RUN[@]}" > "$ARTIFACTS/blender-build_water_life.log" 2>&1 || { tail -30 "$ARTIFACTS/blender-build_water_life.log"; exit 1; }
grep -E "^WaterLife: " "$ARTIFACTS/blender-build_water_life.log"
[[ "${1:-}" == "--no-import" ]] && exit 0
"$EDITOR_CMD" "$PROJECT" -run=pythonscript -script="$REPO_ROOT/scripts/import_water_life.py $OUT" \
	-unattended -nosplash -nosound -NoP4 -stdout -FullStdOutLogOutput ${MAKE_SAVED_SUFFIX:+-saveddirsuffix=$MAKE_SAVED_SUFFIX} > "$ARTIFACTS/import_water_life.log" 2>&1 || true
if grep -qE "Traceback|Error: .*(Python|compil)" "$ARTIFACTS/import_water_life.log"; then
	grep -E -A8 "Traceback|Error: " "$ARTIFACTS/import_water_life.log" | head -40 >&2
	exit 1
fi
grep -E "WaterLife: " "$ARTIFACTS/import_water_life.log" || true
grep -q "WaterLife: done" "$ARTIFACTS/import_water_life.log" || { echo "import_water_life.py did not finish; see $ARTIFACTS/import_water_life.log" >&2; exit 1; }

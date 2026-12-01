#!/usr/bin/env bash
# Hobie 16 rebuild, game wiring (docs/hobie16-11): builds the rebuild's model (Tools/shipkit/hobie16/build_hobie16.py, about
# 1 min), cuts it into the game's parts (export_game_hobie16.py -> Artifacts/models/SM_Hobie16Hero_*.fbx and
# Hobie16Hero_sockets.json, as game_hobie16.json says) and imports them to /Game/Boats/Hobie16Hero (scripts/import_boats.py
# hobie16hero). Then every Hobie 16 is the rebuilt boat (ASailboatPawn::UseHobie16Hero; -SailingClassicHobie16 compares with
# the fleet model) and SailingSim.Visual.Hobie16HeroMesh holds her to the physics. Run scripts/make-content.sh first (the
# boat library). Needs Blender (brew install --cask blender) or BLENDER=<a python with the bpy module>.
# Usage: scripts/make-hobie16-hero.sh [--no-import]     H16_REBUILD=1 rebuilds the .blend even when it is newer than its sources.
source "$(dirname "$0")/env.sh"
set -euo pipefail
MODELS="$ARTIFACTS/models"
BUILD="$ARTIFACTS/hobie16-build"
SRC="$REPO_ROOT/Tools/shipkit/hobie16"
mkdir -p "$MODELS" "$BUILD"
BLENDER="${BLENDER:-$(command -v blender || echo /Applications/Blender.app/Contents/MacOS/Blender)}"
run_blender() {   # (a Blender binary takes -b -P <script> --; a python with bpy takes the script and its args)
	if [[ "$BLENDER" == *python* ]]; then "$BLENDER" "$1" "${@:2}"; else "$BLENDER" -b --factory-startup -noaudio -P "$1" -- "${@:2}"; fi
}
# The build is made again only when a source in Tools/shipkit/hobie16 is newer than it (the export's own files aside).
if [[ -n "${H16_REBUILD:-}" || ! -f "$BUILD/hobie16.blend" ]] \
	|| [[ -n "$(find "$SRC" -maxdepth 1 \( -name '*.py' -o -name '*.json' \) ! -name export_game_hobie16.py ! -name game_hobie16.json -newer "$BUILD/hobie16.blend" | head -1)" ]]; then
	run_blender "$SRC/build_hobie16.py" "$BUILD" > "$ARTIFACTS/blender-hobie16.log" 2>&1 || { tail -30 "$ARTIFACTS/blender-hobie16.log"; exit 1; }
	grep -E "^H16:" "$ARTIFACTS/blender-hobie16.log" || true
fi
run_blender "$SRC/export_game_hobie16.py" "$BUILD" "$MODELS" > "$ARTIFACTS/blender-hobie16hero.log" 2>&1 || { tail -30 "$ARTIFACTS/blender-hobie16hero.log"; exit 1; }
grep -E "^Hobie16Hero:" "$ARTIFACTS/blender-hobie16hero.log" || true
[[ "${1:-}" == "--no-import" ]] && exit 0
"$EDITOR_CMD" "$PROJECT" -run=pythonscript -script="$REPO_ROOT/scripts/import_boats.py hobie16hero" -unattended -nosplash -nosound -NoP4 -stdout -FullStdOutLogOutput > "$ARTIFACTS/import-hobie16hero.log" 2>&1 \
	|| { tail -30 "$ARTIFACTS/import-hobie16hero.log"; exit 1; }
grep -E "LogPython: (Imported|Error|Warning)" "$ARTIFACTS/import-hobie16hero.log" || true

#!/usr/bin/env bash
# Moth slice 9, game import (docs/moth-13): builds the hydrofoil moth (Tools/shipkit/moth/build_moth.py, about 2 min), her
# far-off copies (light_moth.py, about 6 min), cuts both into the game's parts (export_game_moth.py ->
# Artifacts/models/SM_Moth_*.fbx, SM_Moth_*_Light.fbx and Moth_sockets.json, as game_moth.json says) and imports them to
# /Game/Boats/Moth (scripts/import_boats.py moth). Run scripts/make-content.sh first (the boat library). The game draws her
# once the physics thread's EBoatType and ModelMeshesFor wiring is in.
# Needs a python with the bpy module and scipy (light_moth.py uses Tools/shipkit/jclass/light.py): BPY=<that python>,
# for example a venv with `pip install bpy==5.3.0 numpy scipy pillow` (Python 3.13).
# Usage: scripts/make-moth.sh [--no-import]     MOTH_REBUILD=1 rebuilds the .blend even when it is newer than its sources.
source "$(dirname "$0")/env.sh"
set -euo pipefail
MODELS="$ARTIFACTS/models"
BUILD="$ARTIFACTS/moth-build"
SRC="$REPO_ROOT/Tools/shipkit/moth"
mkdir -p "$MODELS" "$BUILD"
BPY="${BPY:?set BPY to a python with the bpy module, numpy and scipy}"
# The build (and its light copy) is made again only when a source in Tools/shipkit/moth is newer than it (the export's own
# files aside).
if [[ -n "${MOTH_REBUILD:-}" || ! -f "$BUILD/moth.blend" || ! -f "$BUILD/light.json" ]] \
	|| [[ -n "$(find "$SRC" -maxdepth 1 \( -name '*.py' -o -name '*.json' \) ! -name export_game_moth.py ! -name game_moth.json -newer "$BUILD/light.json" | head -1)" ]]; then
	"$BPY" -I "$SRC/build_moth.py" -- "$BUILD" > "$ARTIFACTS/moth-build.log" 2>&1 || { tail -30 "$ARTIFACTS/moth-build.log"; exit 1; }
	"$BPY" -I "$SRC/light_moth.py" -- "$BUILD" > "$ARTIFACTS/moth-light.log" 2>&1 || { tail -30 "$ARTIFACTS/moth-light.log"; exit 1; }
fi
"$BPY" -I "$SRC/export_game_moth.py" -- "$BUILD" "$MODELS" > "$ARTIFACTS/moth-export.log" 2>&1 || { tail -30 "$ARTIFACTS/moth-export.log"; exit 1; }
grep -E "^MothGame:" "$ARTIFACTS/moth-export.log" || true
[[ "${1:-}" == "--no-import" ]] && exit 0
"$EDITOR_CMD" "$PROJECT" -run=pythonscript -script="$REPO_ROOT/scripts/import_boats.py moth" -unattended -nosplash -nosound -NoP4 -stdout -FullStdOutLogOutput > "$ARTIFACTS/import-moth.log" 2>&1 \
	|| { tail -30 "$ARTIFACTS/import-moth.log"; exit 1; }
grep -E "LogPython: (Imported|Error|Warning)" "$ARTIFACTS/import-moth.log" || true

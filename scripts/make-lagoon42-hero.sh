#!/usr/bin/env bash
# Lagoon 42 rebuild, game wiring (docs/lagoon42-14): builds the rebuild's model (Tools/shipkit/lagoon42/build_lagoon42.py),
# cuts it into the game's parts (export_game_lagoon42.py -> Artifacts/models/SM_Lagoon42Hero_*.fbx and
# Lagoon42Hero_sockets.json, as game_lagoon42.json says) and imports them to /Game/Boats/Lagoon42Hero (scripts/import_boats.py
# lagoon42hero). Then every Lagoon 42 is the rebuilt boat (ASailboatPawn::UseLagoon42Hero; -SailingClassicLagoon42 compares
# with the fleet model) and SailingSim.Visual.Lagoon42HeroMesh holds her to the physics. Run scripts/make-content.sh first
# (the boat library). Needs Blender (brew install --cask blender) or BLENDER=<a python with the bpy module>.
# Usage: scripts/make-lagoon42-hero.sh [--no-import]     L42_REBUILD=1 rebuilds the .blend even when it is newer than its sources.
source "$(dirname "$0")/env.sh"
set -euo pipefail
MODELS="$ARTIFACTS/models"
BUILD="$ARTIFACTS/lagoon42-build"
SRC="$REPO_ROOT/Tools/shipkit/lagoon42"
mkdir -p "$MODELS" "$BUILD"
BLENDER="${BLENDER:-$(command -v blender || echo /Applications/Blender.app/Contents/MacOS/Blender)}"
run_blender() {   # (a Blender binary takes -b -P <script> --; a python with bpy takes the script and its args)
	if [[ "$BLENDER" == *python* ]]; then "$BLENDER" "$1" "${@:2}"; else "$BLENDER" -b --factory-startup -noaudio -P "$1" -- "${@:2}"; fi
}
# The build is made again only when one of its sources in Tools/shipkit/lagoon42 is newer than it (the export's, the light
# copy's, the renders' and the docs' own files aside).
if [[ -n "${L42_REBUILD:-}" || ! -f "$BUILD/lagoon42.blend" ]] \
	|| [[ -n "$(find "$SRC" -maxdepth 1 \( -name '*.py' -o -name '*.json' \) ! -name 'export_*' ! -name 'game_*' ! -name 'light_*' \
		! -name 'render_*' ! -name 'docs_*' ! -name '*photo*' ! -name 'lines_plot_*' ! -name 'match_*' ! -name 'physics_inl_*' \
		! -name 'walk_*' ! -name 'refs.json' -newer "$BUILD/lagoon42.blend" | head -1)" ]]; then
	run_blender "$SRC/build_lagoon42.py" "$BUILD" > "$ARTIFACTS/blender-lagoon42.log" 2>&1 || { tail -30 "$ARTIFACTS/blender-lagoon42.log"; exit 1; }
	grep -E "^Lagoon 42:" "$ARTIFACTS/blender-lagoon42.log" || true
fi
run_blender "$SRC/export_game_lagoon42.py" "$BUILD" "$MODELS" > "$ARTIFACTS/blender-lagoon42hero.log" 2>&1 || { tail -30 "$ARTIFACTS/blender-lagoon42hero.log"; exit 1; }
grep -E "^Lagoon42Hero:" "$ARTIFACTS/blender-lagoon42hero.log" || true
[[ "${1:-}" == "--no-import" ]] && exit 0
"$EDITOR_CMD" "$PROJECT" -run=pythonscript -script="$REPO_ROOT/scripts/import_boats.py lagoon42hero" -unattended -nosplash -nosound -NoP4 -stdout -FullStdOutLogOutput > "$ARTIFACTS/import-lagoon42hero.log" 2>&1 \
	|| { tail -30 "$ARTIFACTS/import-lagoon42hero.log"; exit 1; }
grep -E "LogPython: (Imported|Error|Warning)" "$ARTIFACTS/import-lagoon42hero.log" || true

#!/usr/bin/env bash
# Visual V2: regenerates the boat models. Exports the physics geometry (Tools/BoatExport, standalone C++), builds the
# model in Blender headless (Tools/blender/build_<boat>.py -> Artifacts/models/*.fbx), then imports it into
# /Game/Boats/<Boat> with Nanite and the generated materials (scripts/import_boats.py). Run scripts/make-content.sh
# first (the materials). Needs Blender (brew install --cask blender).
# Usage: scripts/make-boat-models.sh [--no-import] [--hr69]
source "$(dirname "$0")/env.sh"
set -euo pipefail
SRC="$REPO_ROOT/Source/SailingPhysics"
MODELS="$ARTIFACTS/models"
mkdir -p "$MODELS"
# An array, not a word-split string: the checkout may live under a path with spaces ("/Volumes/Game Development").
SOURCES=()
for CPP in "$SRC"/Private/*.cpp; do
	[[ "$CPP" == */SailingPhysicsModule.cpp ]] || SOURCES+=("$CPP")
done
clang++ -std=c++17 -O2 -Wall -Wextra -Werror -Wshadow -I"$SRC/Public" "${SOURCES[@]}" "$REPO_ROOT/Tools/BoatExport/main.cpp" -o "$ARTIFACTS/boat-export"
BLENDER="${BLENDER:-$(command -v blender || echo /Applications/Blender.app/Contents/MacOS/Blender)}"
if [[ " $* " == *" --hr69 "* ]]; then
	"$ARTIFACTS/boat-export" hr69 "$MODELS/hr69.json"
	"$BLENDER" -b --factory-startup -noaudio --python-exit-code 1 -P "$REPO_ROOT/Tools/blender/build_fleet.py" -- "$MODELS/hr69.json" HR69 "$MODELS"
	# The dense parts' fixed fallbacks (<name>_LOD0.fbx); HR69_LOD0_ONLY="SM_a SM_b" limits them (a probe).
	"$BLENDER" -b --factory-startup -noaudio --python-exit-code 1 -P "$REPO_ROOT/Tools/blender/hr69_fallback_lods.py" -- "$MODELS" ${HR69_LOD0_ONLY:-} | grep -a "^HR69 LOD0"
	[[ " $* " == *" --no-import "* ]] && exit 0
	"$EDITOR_CMD" "$PROJECT" -run=pythonscript -script="$REPO_ROOT/scripts/import_boats.py hr69" -nullrhi -unattended -nosplash -nosound -NoP4 -stdout -FullStdOutLogOutput > "$ARTIFACTS/import-hr69.log" 2>&1
	grep -aE "LogPython: (Imported|Error|Warning)" "$ARTIFACTS/import-hr69.log" || true
	grep -aq "LogPython: Import done" "$ARTIFACTS/import-hr69.log"
	# Their full meshes as the Nanite hi-res source: the StaticMeshEditorSubsystem needs the editor, not a commandlet.
	"$EDITOR_CMD" "$PROJECT" -ExecutePythonScript="$REPO_ROOT/scripts/import_hr69_hires.py" -ini:Engine:[ConsoleVariables]:HomeScreen.EnableHomeScreen=0 \
		-nullrhi -unattended -nosplash -nosound -NoP4 -stdout -FullStdOutLogOutput > "$ARTIFACTS/import-hr69-hires.log" 2>&1 || true
	grep -aE "LogPython: (Error: )?HiRes" "$ARTIFACTS/import-hr69-hires.log" || true
	grep -aq "LogPython: HiRes done" "$ARTIFACTS/import-hr69-hires.log"
	exit 0
fi
"$ARTIFACTS/boat-export" j22 "$MODELS/j22.json"
"$BLENDER" -b --factory-startup -noaudio -P "$REPO_ROOT/Tools/blender/build_j22.py" -- "$MODELS/j22.json" "$MODELS" > "$ARTIFACTS/blender-j22.log" 2>&1 \
	|| { tail -30 "$ARTIFACTS/blender-j22.log"; exit 1; }
grep -E "^J22:" "$ARTIFACTS/blender-j22.log" || true
"$BLENDER" -b --factory-startup -noaudio -P "$REPO_ROOT/Tools/blender/build_crew.py" -- "$MODELS" > "$ARTIFACTS/blender-crew.log" 2>&1 \
	|| { tail -30 "$ARTIFACTS/blender-crew.log"; exit 1; }
grep -E "^Crew:" "$ARTIFACTS/blender-crew.log" || true
# Visual V7: the MetaHuman crew's life jacket and cap (Tools/blender/build_crew_gear.py).
"$BLENDER" -b --factory-startup -noaudio -P "$REPO_ROOT/Tools/blender/build_crew_gear.py" -- "$MODELS" > "$ARTIFACTS/blender-gear.log" 2>&1 \
	|| { tail -30 "$ARTIFACTS/blender-gear.log"; exit 1; }
grep -E "^Gear:" "$ARTIFACTS/blender-gear.log" || true
# Visual V7: the other fleet boats from the same exported physics (Tools/blender/build_fleet.py).
for PAIR in sunfish:Sunfish ilca7:ILCA7 catalina22:Catalina22 catalina30:Catalina30 hobie16:Hobie16 corsair880:Corsair880 lagoon42:Lagoon42 hr69:HR69; do
	KEY="${PAIR%%:*}"; TAG="${PAIR#*:}"
	"$ARTIFACTS/boat-export" "$KEY" "$MODELS/$KEY.json"
	if [[ "$TAG" == Lagoon42 ]]; then
		L42="$REPO_ROOT/Tools/shipkit/lagoon42"
		BUILD="$ARTIFACTS/lagoon42-build"
		mkdir -p "$BUILD"
		"$BLENDER" -b --factory-startup --python-exit-code 1 -P "$L42/build_lagoon42.py" -- "$BUILD" > "$ARTIFACTS/blender-Lagoon42.log" 2>&1
		"$BLENDER" -b --factory-startup "$BUILD/lagoon42.blend" --python-exit-code 1 -P "$REPO_ROOT/Tools/shipkit/leopard45/build_leopard45.py" -- "$MODELS" "$REPO_ROOT/Content/TerrainData/Ships/Leopard45.walk" >> "$ARTIFACTS/blender-Lagoon42.log" 2>&1
		continue
	fi
	"$BLENDER" -b --factory-startup -noaudio --python-exit-code 1 -P "$REPO_ROOT/Tools/blender/build_fleet.py" -- "$MODELS/$KEY.json" "$TAG" "$MODELS" > "$ARTIFACTS/blender-$TAG.log" 2>&1 \
		|| { tail -30 "$ARTIFACTS/blender-$TAG.log"; exit 1; }
	grep -E "^$TAG: LOA" "$ARTIFACTS/blender-$TAG.log" || true
done
# The keelboats as they lie in their slips (the marina's neighbours).
# Graphics G6: six dresses each (build_berthed.py variants), one picked per slip.
for V in 0 1 2 3 4 5; do
	for PAIR in J22:j22 Catalina22:catalina22 Catalina30:catalina30; do
		"$BLENDER" -b --factory-startup -noaudio -P "$REPO_ROOT/Tools/blender/build_berthed.py" -- "${PAIR%%:*}" "$MODELS/${PAIR#*:}.json" "$MODELS" "$V" 2>&1 | grep -E "^Berthed:" || true
	done
done
# The prologue's hero maxi (Tools/boats/maxi/build_maxi.py): her hull is the exported sections, no physics export.
"$BLENDER" -b --factory-startup -noaudio -P "$REPO_ROOT/Tools/boats/maxi/build_maxi.py" -- "$MODELS" > "$ARTIFACTS/blender-maxi.log" 2>&1 \
	|| { tail -30 "$ARTIFACTS/blender-maxi.log"; exit 1; }
grep -E "^Maxi:" "$ARTIFACTS/blender-maxi.log" || true
# J-Class 14: Bluebonnet, our 1937 J. Her shipkit build (Tools/shipkit/jclass/build_jclass.py, about 20 to 40 min), then
# its game parts (export_game.py: the four parts and her sockets, checked against her physics). The build is made again
# only when a source in Tools/shipkit/jclass is newer than it (JCLASS_REBUILD=1 forces it); SKIP_JCLASS=1 leaves her out.
if [[ -z "${SKIP_JCLASS:-}" ]]; then
	JBUILD="$ARTIFACTS/jclass-build"
	JSRC="$REPO_ROOT/Tools/shipkit/jclass"
	if [[ -n "${JCLASS_REBUILD:-}" || ! -f "$JBUILD/jclass.blend" ]] \
		|| [[ -n "$(find "$JSRC" -maxdepth 1 \( -name '*.py' -o -name '*.json' \) ! -name export_game.py ! -name game_bluebonnet.json -newer "$JBUILD/jclass.blend" | head -1)" ]]; then
		"$BLENDER" -b --factory-startup -noaudio -P "$REPO_ROOT/Tools/shipkit/jclass/build_jclass.py" -- "$JBUILD" > "$ARTIFACTS/blender-jclass.log" 2>&1 \
			|| { tail -30 "$ARTIFACTS/blender-jclass.log"; exit 1; }
	fi
	"$BLENDER" -b --factory-startup -noaudio -P "$REPO_ROOT/Tools/shipkit/jclass/export_game.py" -- "$JBUILD" "$MODELS" > "$ARTIFACTS/blender-bluebonnet.log" 2>&1 \
		|| { tail -30 "$ARTIFACTS/blender-bluebonnet.log"; exit 1; }
	grep -E "^Bluebonnet:" "$ARTIFACTS/blender-bluebonnet.log" || true
fi
[[ "${1:-}" == "--no-import" ]] && exit 0
"$EDITOR_CMD" "$PROJECT" -run=pythonscript -script="$REPO_ROOT/scripts/import_boats.py ${IMPORT_ARGS:-}" -unattended -nosplash -nosound -NoP4 -stdout -FullStdOutLogOutput > "$ARTIFACTS/import-boats.log" 2>&1 \
	|| { tail -30 "$ARTIFACTS/import-boats.log"; exit 1; }
grep -E "LogPython: (Imported|Error|Warning)" "$ARTIFACTS/import-boats.log" || true

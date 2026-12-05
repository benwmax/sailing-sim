#!/usr/bin/env bash
# docs/storm-reference/: the storm reference set (storm plan step 0). The eight fixed storm views in
# scripts/storm-reference-views.txt on each tier of the packaged build: per view and tier one measured run (frame times
# for every frame, GPU slices, a still) and one 10 s clip, plus a held lightning still at night. Every later storm change
# (sky churn and scud, rain v2, plants, foam...) is shot the same way and compared against it.
# Usage: scripts/storm-reference.sh [label] [tiers...]       e.g. scripts/storm-reference.sh main-8eddba2 Medium High Ultra
# Writes Artifacts/storm-reference/<label>/: stills/<view>-<tier>.png, clips/<view>-<tier>.mp4 (frames kept as .gif when
# ffmpeg is missing), frames/<view>-<tier>.frames.csv and .bench.json, summary.csv and summary.md (fps, p99, worst frame,
# hitches, GPU slices, the 60/45 floors) and sheet.jpg (every still on one page).
# Environment: SECONDS_PER_RUN (12) measured seconds; ONLY=a,b just those views; NO_CLIPS=1 measured runs and stills only;
# CLIP_SECONDS (10), CLIP_FPS (30), CLIP_RES (1280x720); EXTRA="..." more game arguments for every run (a launch switch to
# compare, e.g. EXTRA=-SailingNoChurn). High is benched at full resolution (PIN_HIGH, as the gate).
# Copy the folder to the inputs branch (Inputs/bench/storm-reference-<label>/) for the cloud threads to read.
# Holds the Mac lock like the gate (scripts/mac-lock.sh): it takes the GPU for about two and a half hours with clips.
source "$(dirname "$0")/env.sh"
LABEL="${1:-$(git -C "$REPO_ROOT" rev-parse --short HEAD)}"; shift || true
TIERS=("$@"); [[ ${#TIERS[@]} -eq 0 ]] && TIERS=(Medium High Ultra)
SECONDS_PER_RUN="${SECONDS_PER_RUN:-12}"
CLIP_SECONDS="${CLIP_SECONDS:-10}"; CLIP_FPS="${CLIP_FPS:-30}"; CLIP_RES="${CLIP_RES:-1280x720}"
OUT="$ARTIFACTS/storm-reference/$LABEL"
mkdir -p "$OUT/stills" "$OUT/clips" "$OUT/frames"
VIEWS_FILE="$(dirname "$0")/storm-reference-views.txt"
APP="${APP:-$REPO_ROOT/Packaged/Mac/SailingSim.app}"
BUNDLE_ID="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$APP/Contents/Info.plist")"
BENCH_DIR="$HOME/Library/Containers/$BUNDLE_ID/Data/Library/Application Support/Epic/SailingSim/Saved/Bench"
lower() { echo "$1" | tr '[:upper:]' '[:lower:]'; }

export MAC_LOCK_OWNER="${MAC_LOCK_OWNER:-storm-reference-$$}"
# A wrapper already holding the lock under the same owner keeps it (as gate.sh does); otherwise take it and drop it at the end.
LOCK_SH="$(cd "$(dirname "$0")" && pwd)/mac-lock.sh"
if ! "$LOCK_SH" held; then
	"$LOCK_SH" take || { echo "The Mac lock is held by another job; try again later" >&2; exit 1; }
	trap '"$LOCK_SH" drop || true' EXIT
fi

VIEWS=()
while IFS= read -r LINE; do
	[[ -z "${LINE// }" || "$LINE" == \#* ]] && continue
	NAME="${LINE%%|*}"
	[[ -n "${ONLY:-}" && ",$ONLY," != *",$NAME,"* ]] && continue
	VIEWS+=("$LINE")
done < "$VIEWS_FILE"
echo "Storm reference set '$LABEL': ${#VIEWS[@]} views x ${TIERS[*]}"

# A measured run: frames from the start (-SailingBenchTrace), the bench's own still. Run again once if the window was
# not in front (macOS throttles a hidden window; bench-visual.sh's rule).
measure() {
	local NAME="$1" VARGS="$2" Q="$3" SHOT PIN=""
	SHOT="$NAME-$(lower "$Q")"
	[[ "$Q" == High ]] && PIN=" -SailingScreenPct=100"
	for TRY in 1 2; do
		rm -f "$ARTIFACTS/bench.json"
		DEMO=1 SHOT="$SHOT" ARGS="$VARGS -SailingQuality=$Q -SailingBenchTrace$PIN ${EXTRA:-}" "$(dirname "$0")/bench-mac.sh" "$SECONDS_PER_RUN" > /dev/null || true
		[[ -f "$ARTIFACTS/bench.json" ]] || continue
		cp "$ARTIFACTS/bench.json" "$OUT/frames/$SHOT.bench.json"
		[[ -f "$ARTIFACTS/$SHOT.frames.csv" ]] && cp "$ARTIFACTS/$SHOT.frames.csv" "$OUT/frames/$SHOT.frames.csv"
		[[ -f "$ARTIFACTS/$SHOT.png" ]] && cp "$ARTIFACTS/$SHOT.png" "$OUT/stills/$SHOT.png"
		python3 -c "import json,sys; sys.exit(0 if float(json.load(open('$ARTIFACTS/bench.json')).get('foreground', 1)) >= 0.99 else 1)" 2>/dev/null && break
		[[ $TRY == 1 ]] && echo "$SHOT: the window was not in front; once more" >&2
	done
	[[ -f "$OUT/frames/$SHOT.bench.json" ]] && echo "$SHOT: $(python3 -c "import json; b=json.load(open('$OUT/frames/$SHOT.bench.json')); print(f\"{b['avg_fps']} fps, p99 {b['p99_ms']} ms\")")" \
		|| echo "$SHOT: no result (see $ARTIFACTS/bench.log)" >&2
}

# A clip: the film mode's fixed step (-benchmark -fps), one frame every 1/CLIP_FPS s of game time however slowly the
# screenshots go, encoded to H.264 (ffmpeg) or kept as the bench's GIF.
clip() {
	local NAME="$1" VARGS="$2" Q="$3" SHOT
	SHOT="$NAME-$(lower "$Q")-clip"
	local W="${CLIP_RES%x*}" H="${CLIP_RES#*x}"
	local INTERVAL
	INTERVAL="$(python3 -c "print(1.0 / $CLIP_FPS)")"
	rm -rf "$BENCH_DIR/rec"
	DEMO=1 SHOT="$SHOT" RECORD="$CLIP_SECONDS" RECORD_INTERVAL="$INTERVAL" GIF_STEP=3 \
		ARGS="$VARGS -SailingQuality=$Q -benchmark -fps=$CLIP_FPS -SailingBenchWarmup=3 ${EXTRA:-}" \
		"$(dirname "$0")/bench-mac.sh" "$CLIP_SECONDS" "$W" "$H" > /dev/null || true
	local N
	N=$(find "$BENCH_DIR/rec" -maxdepth 1 -name 'frame_*.png' 2>/dev/null | wc -l | tr -d ' ')   # find, not ls: under pipefail a clip with no frames must not end the run
	if [[ "$N" -gt 0 ]] && command -v ffmpeg > /dev/null; then
		ffmpeg -loglevel error -y -framerate "$CLIP_FPS" -i "$BENCH_DIR/rec/frame_%04d.png" -c:v libx264 -pix_fmt yuv420p -crf 18 \
			"$OUT/clips/$NAME-$(lower "$Q").mp4" && echo "$NAME $Q: clip of $N frames"
	elif [[ -f "$ARTIFACTS/recording.gif" ]]; then
		cp "$ARTIFACTS/recording.gif" "$OUT/clips/$NAME-$(lower "$Q").gif"
		echo "$NAME $Q: $N frames, kept as a GIF (no ffmpeg: brew install ffmpeg)" >&2
	else
		echo "$NAME $Q: no clip frames (see $ARTIFACTS/bench.log)" >&2
	fi
	rm -rf "$BENCH_DIR/rec"
}

for Q in "${TIERS[@]}"; do
	for V in "${VIEWS[@]}"; do
		NAME="${V%%|*}"; VARGS="${V#*|}"
		measure "$NAME" "$VARGS" "$Q"
		# The night view's strike, held at half a flash for the still (-SailingFlashHold, docs/lightning-comfort/).
		if [[ "$NAME" == night-strike ]]; then
			SHOT="night-strike-flash-$(lower "$Q")"
			DEMO=1 SHOT="$SHOT" ARGS="$VARGS -SailingQuality=$Q -SailingFlashHold=0.5 ${EXTRA:-}" "$(dirname "$0")/bench-mac.sh" 4 > /dev/null || true
			[[ -f "$ARTIFACTS/$SHOT.png" ]] && cp "$ARTIFACTS/$SHOT.png" "$OUT/stills/$SHOT.png"
		fi
		[[ "${NO_CLIPS:-0}" == 1 ]] || clip "$NAME" "$VARGS" "$Q"
	done
done

python3 -I "$(dirname "$0")/storm_reference.py" summary "$OUT" --machine mac
python3 -I "$(dirname "$0")/storm_reference.py" sheet "$OUT" || echo "No contact sheet (needs Pillow)" >&2
echo "Storm reference set: $OUT"

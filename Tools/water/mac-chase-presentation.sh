#!/bin/bash
# Run explicitly on the resumed Mac from a complete, isolated diagnostics checkout.
set -euo pipefail

tool_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
project_dir="$(git rev-parse --show-toplevel)"
branch="$(git branch --show-current)"
base="f3b05f31626b8f7c360602c146d9acc7b4c3c6d3"
mode="${1:-windowed}"
case "$mode" in
    windowed) view_args=(-windowed -ResX=1440 -ResY=810) ;;
    fullscreen) view_args=(-fullscreen) ;;
    *) echo "Usage: $0 [windowed|fullscreen]" >&2; exit 2 ;;
esac
if [[ "$branch" != codex/water-mac-presentation* ]]; then
    echo "Run this from a dedicated codex/water-mac-presentation checkout." >&2
    exit 2
fi
if ! git merge-base --is-ancestor "$base" HEAD || [[ -n "$(git status --porcelain -- Source)" ]]; then
    echo "Use the recorded handoff revision or a clean descendant with the same game source." >&2
    exit 2
fi
if [[ ! -f "$project_dir/Content/Maps/Lake.umap" ]]; then
    echo "The full game checkout and LFS assets are needed for the interactive scene." >&2
    exit 2
fi

editor_app="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}/Engine/Binaries/Mac/UnrealEditor.app"
[[ -d "$editor_app" ]]
output_base="${SAILING_CHASE_ARTIFACTS:-$project_dir/Artifacts/chase-presentation}"
mkdir -p "$output_base"
output="$(cd "$output_base" && mktemp -d "run-$mode-XXXXXXXX")"
patch="$tool_dir/mac-chase-presentation.patch"
launch_pid=
game_pid=
trace_pid=
notify_pid=
patched=0
cleanup() {
    set +e
    if [[ -n "$notify_pid" ]]; then kill "$notify_pid" 2>/dev/null; fi
    if [[ -n "$trace_pid" ]] && kill -0 "$trace_pid" 2>/dev/null; then
        kill -INT "$trace_pid" 2>/dev/null
        wait "$trace_pid"
    fi
    if [[ -n "$game_pid" ]] && kill -0 "$game_pid" 2>/dev/null; then
        kill -TERM "$game_pid" 2>/dev/null
    fi
    if [[ -n "$launch_pid" ]]; then
        kill "$launch_pid" 2>/dev/null
        wait "$launch_pid" 2>/dev/null
    fi
    if [[ "$patched" = 1 ]]; then
        git apply --reverse "$patch" || echo "Temporary source patch needs manual reversal. See $patch" >&2
    fi
    printf 'Capture directory %s\n' "$output"
}
trap cleanup EXIT
trap 'exit 130' INT TERM

cd "$project_dir"
git apply --check "$patch"
git apply "$patch"
patched=1
{
    printf 'Commit %s\n' "$(git rev-parse HEAD)"
    printf 'Mode %s\n' "$mode"
    sw_vers
    xcodebuild -version
    shasum -a 256 "$patch"
} > "$output/config.txt"
/bin/bash scripts/build.sh > "$output/build.log" 2>&1

open -n -W -a "$editor_app" --args "$project_dir/SailingSim.uproject" -game -nocrashreports \
    "${view_args[@]}" -SailingBench=600 -SailingBenchWarmup=5 -SailingNoGpuSlices \
    -SailingSeed=7 -SailingWeather=AfternoonBreeze -SailingHour=15 -SailingQuality=High \
    -SailingWind=15 -SailingTWA=90 -SailingHoldTWA=90 -SailingTraffic=0 -SailingCamYaw=0 \
    -SailingCamPitch=-12 -SailingCamDist=15 -SailingBoat=J22 -SailingWorld=Lake \
    -SailingDemo -SailingGpuWater=0 -SailingScreenPct=100 -SailingCVars=r.VSync=1 -SailingShot=chase-presentation \
    -SailingManualChase "-SailingChaseOutput=$output" "-abslog=$output/game.log" &
launch_pid=$!
for ((attempt=0; attempt<180; attempt++)); do
    if [[ -f "$output/game.log" ]]; then
        game_pid="$(sed -n 's/.*Chase target PID \([0-9][0-9]*\), waiting for Instruments.*/\1/p' "$output/game.log" | tail -1)"
        [[ -z "$game_pid" ]] || break
    fi
    kill -0 "$launch_pid" 2>/dev/null || { echo "Game exited before the trace setup" >&2; exit 1; }
    sleep 1
done
[[ "$game_pid" =~ ^[0-9]+$ ]] || { echo "No game PID in the diagnostic log" >&2; exit 1; }
notify_key="com.benwmax.sailingsim.chase.recording.$$"
/usr/bin/notifyutil -1 "$notify_key" > "$output/trace-start-notification.txt" &
notify_pid=$!
sleep 0.25
xcrun xctrace record --template 'Game Performance' --attach "$game_pid" \
    --output "$output/presentation.trace" --time-limit 5m --window 100s \
    --notify-tracing-started "$notify_key" > "$output/instruments.log" 2>&1 &
trace_pid=$!
for ((attempt=0; attempt<60; attempt++)); do
    if ! kill -0 "$notify_pid" 2>/dev/null; then break; fi
    kill -0 "$trace_pid" 2>/dev/null || { cat "$output/instruments.log" >&2; exit 1; }
    sleep 1
done
if kill -0 "$notify_pid" 2>/dev/null; then
    echo "Instruments did not confirm that recording started. Check its log and profiling permissions." >&2
    exit 1
fi
wait "$notify_pid"
notify_pid=
kill -0 "$trace_pid" 2>/dev/null
touch "$output/display.ready"
for ((attempt=0; attempt<12; attempt++)); do
    if grep -q 'Chase ready to drive' "$output/game.log"; then break; fi
    sleep 1
done
grep -q 'Chase ready to drive' "$output/game.log" || { echo "Game did not acknowledge the ready file" >&2; exit 1; }
echo "Ready to drive. Move the mouse to start. Fn-F6 marks a hitch on a media-key keyboard."
while kill -0 "$launch_pid" 2>/dev/null && kill -0 "$trace_pid" 2>/dev/null; do sleep 1; done
if kill -0 "$launch_pid" 2>/dev/null; then
    echo "The display trace closed first. Finish the game to preserve the partial engine log." >&2
fi
wait "$launch_pid"
launch_pid=
game_pid=
if kill -0 "$trace_pid" 2>/dev/null; then kill -INT "$trace_pid"; fi
wait "$trace_pid" || true
trace_pid=
if [[ -d "$output/presentation.trace" ]]; then
    if ! xcrun xctrace export --input "$output/presentation.trace" --toc > "$output/presentation-toc.xml"; then
        mv "$output/presentation-toc.xml" "$output/presentation-toc.error.xml"
        echo "Could not export the trace index. The trace bundle and engine files are preserved." >&2
    fi
fi
if [[ -s "$output/engine-frames.txt" ]]; then
    python3 "$tool_dir/mac-chase-presentation-summary.py" "$output"
fi

#!/usr/bin/env bash
# Usage: bash scripts/mac-bench-launch.sh seconds app [game arguments...]
# open -W waits for LaunchServices, but its PID is not the game's PID.
set -euo pipefail
limit=$1
app=$2
shift 2
tag="SailingBenchRun=$(uuidgen)"
# -EnableSound overrides -nosound in FApp::CanEverRenderAudio, including on older builds.
open -n -W -a "$app" --args "$@" -nosound "-$tag" &
launcher=$!

# Never signal another run of the same binary, or an interactive editor.
game_pids() {
    local pid
    for pid in $(pgrep -f "$tag" || true); do
        if [[ "$pid" != "$launcher" ]]; then echo "$pid"; fi
    done
}

for ((i = 0; i < limit; i++)); do
    if ! kill -0 "$launcher" 2>/dev/null && [[ -z "$(game_pids)" ]]; then
        wait "$launcher"
        exit 0
    fi
    sleep 1
done

echo "Mac benchmark timed out after ${limit}s ($tag)" >&2
for signal in TERM KILL; do
    for pid in $(game_pids); do
        echo "Sending $signal to benchmark PID $pid" >&2
        kill -s "$signal" "$pid" 2>/dev/null || true
    done
    for ((i = 0; i < 5; i++)); do
        [[ -n "$(game_pids)" ]] || break
        sleep 1
    done
done
remaining=$(game_pids)
if [[ -n "$remaining" ]]; then
    echo "Benchmark still present after SIGKILL: $remaining" >&2
fi
# Never wait indefinitely or accept a result written before a shutdown hang.
kill "$launcher" 2>/dev/null || true
exit 124

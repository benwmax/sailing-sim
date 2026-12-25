#!/usr/bin/env bash
# Simulate LaunchServices and a game stuck in shutdown without starting Unreal.
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
export PATH="$tmp:$PATH" TEST_DIR="$tmp"
cleanup() {
    if [[ -f "$tmp/game.pid" ]]; then kill -KILL "$(cat "$tmp/game.pid")" 2>/dev/null || true; fi
    if [[ -n "${other:-}" ]]; then
        kill "$other" 2>/dev/null || true
        wait "$other" 2>/dev/null || true
    fi
    rm -rf "$tmp"
}
trap cleanup EXIT
cat > "$tmp/open" <<'PY'
#!/usr/bin/env python3
import os, subprocess, sys
args = sys.argv[sys.argv.index('--args') + 1:]
assert '-nosound' in args and any(a.startswith('-SailingBenchRun=') for a in args)
if 'fail' in args:
    sys.exit(7)
if 'hang' in args:
    child = subprocess.Popen([sys.executable, '-c', '''
import signal
signal.signal(signal.SIGTERM, signal.SIG_IGN)
signal.pause()
''', *args])
    with open(os.environ['TEST_DIR'] + '/game.pid', 'w') as f:
        print(child.pid, file=f)
    child.wait()
PY
chmod +x "$tmp/open"
launch() { bash scripts/mac-bench-launch.sh "$1" Test.app "$2"; }
launch 3 clean
status=0
launch 3 fail || status=$?
[[ $status == 7 ]]
sleep 60 &
other=$!
status=0
launch 2 hang || status=$?
[[ $status == 124 ]]
if kill -0 "$(cat "$tmp/game.pid")" 2>/dev/null; then exit 1; fi
rm "$tmp/game.pid"
kill -0 "$other"
echo 'Mac benchmark launch tests passed'

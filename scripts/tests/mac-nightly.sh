#!/bin/bash
# Verify the installed nightly's lock coverage without Git network access or Unreal.
set -euo pipefail
[[ "$OSTYPE" == darwin* ]] || exit 0
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
unset MAC_LOCK_OWNER GIT_DIR GIT_WORK_TREE
export MAC_LOCK_WAIT=0 NIGHTLY_POLL_S=1 TEST_ROOT="$tmp"
n="$tmp/Artifacts/nightly"
w="$tmp/Artifacts/wt-nightly"
mkdir -p "$n" "$w/scripts/nightly" "$w/Packaged/Mac/SailingSim.app" "$tmp/bin"
git init -q "$tmp"
cp scripts/mac-job.sh "$n/"
sed -e 's|^ROOT=.*|ROOT="$TEST_ROOT"|' -e 's|^export PATH=.*|export PATH="$TEST_ROOT/bin:/usr/bin:/bin"|' scripts/nightly/nightly.sh > "$n/nightly.sh"
grep -q '^ROOT="$TEST_ROOT"$' "$n/nightly.sh"
for tool in xcrun caffeinate ioreg; do ln -s /usr/bin/true "$tmp/bin/$tool"; done
cat > "$tmp/bin/git" <<'GIT'
#!/bin/bash
if [[ "$1" == -C ]]; then exec /usr/bin/git "$@"; fi
source "$TEST_ROOT/check" "$1"
case "$1" in
    status) echo "${DIRTY:-}" ;;
    rev-parse) echo abcdef ;;
esac
GIT
chmod +x "$tmp/bin/git"
cat > "$tmp/check" <<'CHECK'
record=$(cat "$TEST_ROOT/Artifacts/mac-build.lock")
[[ -n "$MAC_LOCK_OWNER" && "$record" == "$MAC_LOCK_OWNER "* ]] || exit 55
echo "$1 $record" >> "$TEST_ROOT/history"
CHECK
cat > "$w/scripts/gate.sh" <<'GATE'
source "$TEST_ROOT/check" gate
echo 'storm High 43 UNDER 45'
echo 'gate: 1 view'
exit 1
GATE
echo 'source "$TEST_ROOT/check" rerun; echo "storm High 50"' > "$w/scripts/bench-visual.sh"
echo 'source "$TEST_ROOT/check" play; echo "keys: PASS"' > "$w/scripts/nightly/playthrough.sh"
lock="$tmp/Artifacts/mac-build.lock"
echo 'busy' > "$lock"
if bash "$n/nightly.sh"; then exit 1; fi
[[ $(cat "$lock") == busy && ! -e "$tmp/history" ]]
rm "$lock"
DIRTY=" M Source/work.cpp" bash "$n/nightly.sh"
grep -q 'local changes' "$n/latest.txt"
[[ ! -e "$lock" ]] && ! grep -q 'checkout' "$tmp/history" || exit 1
: > "$tmp/history"
bash "$n/nightly.sh"
cat "$tmp/history"
[[ ! -e "$lock" && $(cut -d' ' -f2- "$tmp/history" | sort -u | wc -l) -eq 1 ]]
[[ $(cut -d' ' -f1 "$tmp/history" | paste -sd, -) == fetch,status,checkout,lfs,rev-parse,gate,rerun,play ]]
echo "Passed nightly contention, dirty worktree and full lifecycle"

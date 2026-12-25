#!/bin/bash
# Disposable repo only. Do not use the developer's lock or test assets.
set -euo pipefail
[[ "$OSTYPE" == darwin* ]] || exit 0
unset GIT_DIR GIT_WORK_TREE MAC_LOCK_OWNER SAILING_ROOT
export MAC_LOCK_WAIT=0
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
root="$(cd "$tmp" && pwd -P)/main checkout"
mkdir -p "$root/scripts" "$root/Artifacts/nightly"
cp scripts/{mac-job,pinned-job,env}.sh "$root/scripts/"
cd "$root"
cp scripts/{mac-job,pinned-job}.sh Artifacts/nightly/
git init -q
git add scripts
git -c user.name=Fixture -c user.email=test@example.org commit -qm setup
git worktree add -q --detach "$tmp/linked"
lock="$root/Artifacts/mac-build.lock"
wrapper="$root/scripts/pinned-job.sh"
export UE_ROOT="$tmp/ue"
mkdir -p "$UE_ROOT/Engine/Binaries/Mac"
touch "$UE_ROOT/Engine/Binaries/Mac/UnrealEditor-Cmd"
chmod +x "$UE_ROOT/Engine/Binaries/Mac/UnrealEditor-Cmd"

for name in wt-p952 wt-p953 wt-p953b; do
    w="$root/Artifacts/$name"
    git worktree add -q --detach "$w"
    sha=$(git -C "$w" rev-parse HEAD)
    echo local >> "$w/scripts/env.sh"
    echo keep > "$w/untracked"
    check='[[ "$PWD" == "$SAILING_ROOT" && -s ../mac-build.lock && "$1" == "two words" ]]'
    bash "$wrapper" "$name" bash -c "$check" test "two words"
    bash "$tmp/linked/scripts/pinned-job.sh" "$w" bash -c "$check" test "two words"
    (cd "$w" && bash "$root/Artifacts/nightly/mac-job.sh" bash -c "$check" test "two words")
    SAILING_ROOT="$w" bash scripts/mac-job.sh bash -c "$check" test "two words"
    SAILING_ROOT="$w" bash -ec 'source scripts/env.sh; test -s Artifacts/mac-build.lock'
    bash scripts/mac-job.sh bash -ec 'bash "$1" "$2" true; test -s "$3"' parent "$wrapper" "$name" "$lock"
    bash -ec 'source "$1" "$2"; test -s "$3"' queue "$wrapper" "$w" "$lock"
    rc=0
    bash "$wrapper" "$name" bash -c 'exit 42' || rc=$?
    [[ $rc == 42 && ! -e "$lock" ]]
    echo occupied > "$lock"
    if bash "$wrapper" "$name" touch "$tmp/ran"; then exit 1; fi
    [[ ! -e "$tmp/ran" && $(cat "$lock") == occupied ]]
    rm "$lock"
    [[ $(git -C "$w" rev-parse HEAD) == "$sha" && $(cat "$w/untracked") == keep ]]
    [[ $(tail -1 "$w/scripts/env.sh") == local ]]
done
if bash "$wrapper" wt-p952fix true; then exit 1; fi
if bash "$wrapper" "$tmp/Artifacts/wt-p953" true; then exit 1; fi
git -C "$w" checkout -qb not-detached
if SAILING_ROOT="$w" bash scripts/mac-job.sh true; then exit 1; fi
if SAILING_ROOT="$w/" bash -c 'source scripts/env.sh'; then exit 1; fi
git -C "$w" checkout -q --detach

# Signal after the snapshot, at lock acquisition, to avoid relying on sleeps.
mkdir "$tmp/bin"
cat > "$tmp/bin/sleep" <<'WAIT'
#!/bin/bash
touch "$SIGNAL"
/bin/sleep 0.1
WAIT
chmod +x "$tmp/bin/sleep"
echo competing > "$lock"
PATH="$tmp/bin:$PATH" SIGNAL="$tmp/waiting" MAC_LOCK_WAIT=10 bash "$wrapper" "$name" touch "$tmp/ran" &
pid=$!
for ((i=0; i<100; i++)); do [[ ! -e "$tmp/waiting" ]] || break; sleep .05; done
[[ -e "$tmp/waiting" ]]
git -C "$w" -c user.name=Fixture -c user.email=test@example.org commit --allow-empty -qm moved
rm "$lock"
if wait "$pid"; then exit 1; fi
[[ ! -e "$tmp/ran" && ! -e "$lock" ]]
echo "Passed pinned dispatch, ownership, local edits, failures and revision checks"

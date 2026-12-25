#!/bin/bash
# Exercise real entry points in isolated Git checkouts without touching the real build lock.
set -euo pipefail
[[ "$OSTYPE" == darwin* ]] || exit 0
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
unset MAC_LOCK_OWNER GIT_DIR GIT_WORK_TREE
export MAC_LOCK_WAIT=0
root="$tmp/test project"
mkdir -p "$root/scripts" "$root/Tools/wind" "$root/Artifacts"
cp scripts/*.sh "$root/scripts/"
mkdir "$root/scripts/nightly"
cp scripts/nightly/playthrough.sh "$root/scripts/nightly/"
cp Tools/wind/plot_field.sh "$root/Tools/wind/"
cd "$root"
git init -q
git add scripts Tools
git -c user.name=test -c user.email=test@example.com commit -qm fixture
git worktree add -q --detach "$tmp/linked"
lock="$root/Artifacts/mac-build.lock"
export UE_ROOT="$tmp/ue"
mkdir -p "$UE_ROOT/Engine/Binaries/Mac" "$UE_ROOT/Engine/Build/BatchFiles/Mac"
touch "$UE_ROOT/Engine/Binaries/Mac/UnrealEditor-Cmd"
chmod +x "$UE_ROOT/Engine/Binaries/Mac/UnrealEditor-Cmd"
cat > "$UE_ROOT/Engine/Build/BatchFiles/Mac/Build.sh" <<'BUILD'
#!/bin/bash
[[ -n "$MAC_LOCK_OWNER" && $(cat "$TEST_LOCK") == "$MAC_LOCK_OWNER "* ]] || exit 77
echo built
BUILD
chmod +x "$UE_ROOT/Engine/Build/BatchFiles/Mac/Build.sh"
export TEST_LOCK="$lock"
echo 'artifact-cleanup 123 active' > "$lock"
for f in scripts/*.sh scripts/nightly/playthrough.sh Tools/wind/plot_field.sh; do
    case "$f" in scripts/mac-job.sh|scripts/pinned-job.sh|scripts/mac-lock.sh|scripts/xcode-stdin-shim.sh) continue;; esac
    if /bin/bash "$f" 1 > "$tmp/out" 2>&1 || ! grep -q 'mac-job: cannot acquire' "$tmp/out"; then
        echo "Missing guard: $f"; cat "$tmp/out"; exit 1
    fi
    [[ $(cat "$lock") == 'artifact-cleanup 123 active' ]]
done
echo "All entry points blocked by cleanup"
echo 'p952fix 2026-01-01T00:00:00Z' > "$lock"
if MAC_LOCK_OWNER=p952 bash scripts/build.sh; then exit 1; fi
MAC_LOCK_OWNER=p952 bash scripts/mac-lock.sh drop
MAC_LOCK_OWNER=p952fix bash scripts/mac-lock.sh held
MAC_LOCK_OWNER=p952fix bash scripts/build.sh
[[ $(cat "$lock") == 'p952fix 2026-01-01T00:00:00Z' ]]
rm "$lock"
bash scripts/mac-job.sh bash -ec 'bash "$1/scripts/mac-lock.sh" held; bash "$1/scripts/build.sh"; test -f "$TEST_LOCK"' test "$tmp/linked"
[[ ! -e "$lock" && ! -e "$tmp/linked/Artifacts/mac-build.lock" ]]
rc=0
bash scripts/mac-job.sh bash -c 'exit 42' || rc=$?
[[ $rc == 42 && ! -e "$lock" ]]
bash scripts/mac-job.sh bash -c 'echo replacement > "$TEST_LOCK"'
[[ $(cat "$lock") == replacement ]]
echo "Passed owner, nested worktree, failure and replacement checks"

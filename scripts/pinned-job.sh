#!/bin/bash
# Run from anywhere: pinned-job.sh wt-p953 bash scripts/test.sh SailingSim.Smoke
# A coordinator may instead source this with the checkout path after its queue wait.
_pinned_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P) || exit 1
[[ "$OSTYPE" == darwin* ]] || { echo "Pinned jobs require the Mac lock" >&2; exit 1; }
_pinned_common=$(git -C "$_pinned_dir" rev-parse --path-format=absolute --git-common-dir) || exit 1
[[ "$_pinned_common" == */.git ]] || exit 1
_pinned_artifacts="${_pinned_common%/.git}/Artifacts"
[[ $# -ge 1 ]] || { echo "Missing pinned checkout" >&2; exit 2; }
_pinned_name=${1##*/}
case "$_pinned_name" in
    wt-p952|wt-p953|wt-p953b) ;;
    *) echo 'Expected wt-p952, wt-p953 or wt-p953b and a foreground command' >&2; exit 2 ;;
esac
_pinned_tree="$_pinned_artifacts/$_pinned_name"
[[ "$1" == "$_pinned_name" || "$1" == "$_pinned_tree" ]] || exit 2
_pinned_sha=$(git -C "$_pinned_tree" rev-parse --verify HEAD) || exit 1
source "$_pinned_dir/mac-job.sh" || exit 1
# Check the checkout after the wait. Never reset, stash, check out or create a worktree.
if [[ -L "$_pinned_tree" || ! -f "$_pinned_tree/.git" ||
      "$(git -C "$_pinned_tree" rev-parse --show-toplevel)" != "$_pinned_tree" ||
      "$(git -C "$_pinned_tree" rev-parse --path-format=absolute --git-common-dir)" != "$_pinned_common" ||
      "$(git -C "$_pinned_tree" rev-parse --abbrev-ref HEAD)" != HEAD ||
      "$(git -C "$_pinned_tree" rev-parse HEAD)" != "$_pinned_sha" ]]; then
    echo "Refusing unexpected checkout or revision at $_pinned_tree" >&2
    exit 1
fi
if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
    shift
    (( $# )) || { echo "Missing foreground command" >&2; exit 2; }
    cd "$_pinned_tree" || exit 1
    export SAILING_ROOT="$_pinned_tree"
    # Keep this shell responsible for the EXIT trap even for shell builtins.
    ( "$@" )
fi

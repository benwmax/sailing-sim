#!/usr/bin/env bash
# Source from a Bash job before touching outputs, or run: bash scripts/mac-job.sh command args...
# Resolve through Git so SAILING_ROOT and linked worktrees never split the machine lock.
_sailing_unlock() {
    if [[ -f "$_sailing_lock" && ! -L "$_sailing_lock" ]] &&
       [[ "$(cat "$_sailing_lock")" == "$_sailing_record" ]]; then
        rm -f -- "$_sailing_lock"
    fi
}

_sailing_enter() {
    [[ "$OSTYPE" == darwin* ]] || return 0
    local common file line owner stamp wait start
    common=$(git -C "$(dirname "${BASH_SOURCE[0]}")" rev-parse --path-format=absolute --git-common-dir) || return 1
    [[ "$common" == */.git ]] || return 1
    file="${common%/.git}/Artifacts/mac-build.lock"
    mkdir -p "${file%/*}" || return 1
    [[ ! -L "${file%/*}" ]] || return 1
    owner=${MAC_LOCK_OWNER:-}
    # Legacy gate and coordinator wrappers export the owner and append a UTC timestamp.
    # Match the whole owner, never a prefix such as p952 inside p952fix.
    if [[ -n "$owner" && "$owner" != *$'\n'* && -f "$file" && ! -L "$file" ]]; then
        line=$(cat "$file") || return 1
        stamp=${line##* }
        if [[ "${line% *}" == "$owner" && "$stamp" =~ ^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z$ ]]; then
            export MAC_LOCK_OWNER
            return 0
        fi
    fi
    wait=${MAC_LOCK_WAIT:-10800}
    [[ "$wait" =~ ^[0-9]+$ ]] || return 1
    export MAC_LOCK_OWNER="mac-job $$ $RANDOM $RANDOM"
    _sailing_lock=$file
    start=$SECONDS
    while :; do
        [[ ! -L "$file" && ( ! -e "$file" || -f "$file" ) ]] || return 1
        _sailing_record="$MAC_LOCK_OWNER $(date -u +%FT%TZ)"
        if (set -C; printf '%s\n' "$_sailing_record" > "$file") 2>/dev/null; then
            trap _sailing_unlock EXIT
            return 0
        fi
        if [[ ! -f "$file" ]] || (( SECONDS - start >= 10#$wait )); then
            echo "mac-job: cannot acquire $file" >&2
            return 1
        fi
        sleep 1
    done
}

if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
    (( $# )) || { echo 'Usage: mac-job.sh command [args...]' >&2; exit 2; }
    # Direct jobs launched in a pinned root, or with an explicit target, must
    # snapshot the revision before waiting. The pinned helper sources this file
    # for lock ownership, so only dispatch from the command-line entry point.
    if [[ "$OSTYPE" == darwin* ]]; then
        target=${SAILING_ROOT:-$PWD}
        case "${target%/}" in
            */Artifacts/wt-p952|*/Artifacts/wt-p953|*/Artifacts/wt-p953b)
                exec /bin/bash "$(dirname "$0")/pinned-job.sh" "${target%/}" "$@"
                ;;
        esac
    fi
    _sailing_enter || exit 1
    "$@"
else
    _sailing_enter || exit 1
fi

#!/bin/bash
# Install a fixed local copy so branch checkouts cannot change the scheduled code.
set -euo pipefail
cd "$(dirname "$0")"
root=$(cd ../.. && pwd -P)
test -f "$root/SailingSim.uproject"
[[ "$(git rev-parse --path-format=absolute --git-common-dir)" == "$root/.git" ]] || {
    echo "Install from the primary checkout to share the Mac build lock." >&2
    exit 1
}
label=com.benwmax.sailing-artifact-cleanup
dest="$HOME/Library/Application Support/SailingSimCleanup"
plist="$HOME/Library/LaunchAgents/$label.plist"
log="$HOME/Library/Logs/SailingSimCleanup.log"
umask 077
mkdir -p "$HOME/Library/LaunchAgents" "$HOME/Library/Logs"
mkdir "$dest"
install -m 600 cleanup.py bundle-files.txt "$dest/"
/usr/bin/python3 -I - "$plist" "$label" "$dest" "$root" "$log" <<'PY'
import plistlib, sys
plist, label, dest, root, log = sys.argv[1:]
with open(plist, 'xb') as out:
    plistlib.dump(dict(Label=label, ProcessType='Background', LowPriorityIO=True,
        ProgramArguments=['/usr/bin/python3','-I',dest+'/cleanup.py',root,'--apply'],
        EnvironmentVariables={'PATH':'/usr/bin:/bin:/usr/sbin:/sbin:/opt/homebrew/bin:/usr/local/bin'},
        StartCalendarInterval=[dict(Hour=h, Minute=15) for h in (1,7,13,19)],
        StandardOutPath=log, StandardErrorPath=log), out)
PY
plutil -lint "$plist"
launchctl bootstrap "gui/$(id -u)" "$plist"

# SailingSim Mac cleanup

The user LaunchAgent runs a private copy of cleanup.py and bundle-files.txt at
01:15, 07:15, 13:15 and 19:15 local time while logged in. Branch switches do
not change that copy. Run `bash scripts/mac-artifact-cleanup/install.sh` from
the main checkout for a first installation only. It refuses to overwrite one.

Preview from the main checkout with
`/usr/bin/python3 -I "$HOME/Library/Application Support/SailingSimCleanup/cleanup.py" "$PWD"`.
Review `~/Library/Logs/SailingSimCleanup.log` for skips, removals and failures.

* After 14 days without changes, clean detached wt-nightly and wt-p<number>
  worktrees under Artifacts can lose compiled .cpp.o and .h.gch files under
  Intermediate/Build/Mac/arm64 and signed SailingSim.app copies in Binaries/Mac
  and Saved/StagedBuilds/Mac. Put .keep-artifacts at a worktree root to opt out.
* After 30 days, signed main or PR builds with a locally resolvable commit
  suffix under Artifacts/claude-<hex>/apps are eligible. To pin x.app, create
  x.app.keep beside it. A historical benchmark may need a rebuild.
* Bundles must match the exact file list. No recursive directory removal.
  No worktrees, packaged releases under Packaged, source, reports, or logs
  are targeted. Skipped or unfamiliar artifacts can still accumulate.

All jobs that use these files should take the shared Artifacts/mac-build.lock
for their entire run. Open-file and process checks cannot prevent races with
jobs that bypass this lock. The cleaner never steals a lock.

Run tests with `/usr/bin/python3 -B scripts/mac-artifact-cleanup/test_cleanup.py`.
To pause scheduling, wait for the cleaner to exit and run
`launchctl unload "$HOME/Library/LaunchAgents/com.benwmax.sailing-artifact-cleanup.plist"`.
To resume, use the same command with `load` in place of `unload`.

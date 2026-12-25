# Mac jobs for pinned test checkouts

The primary checkout holds three detached Git worktrees under `Artifacts`. Use the wrapper in an
updated checkout to run an entire job in one of them. The wrapper finds the primary checkout
through Git, acquires its shared Mac lock, changes directory and exports `SAILING_ROOT`.

```bash
bash scripts/pinned-job.sh wt-p952 bash scripts/test.sh SailingSim.Smoke
bash scripts/pinned-job.sh wt-p953 bash -ec 'bash scripts/build.sh && bash scripts/test.sh SailingSim.Visual'
bash scripts/pinned-job.sh wt-p953b bash scripts/rope-check.sh
```

The updated `mac-job.sh` dispatches automatically when launched at one of these worktree roots
or with `SAILING_ROOT` set to its absolute path. Updated scripts using `env.sh` also validate
an explicit pinned `SAILING_ROOT`. Direct commands inside older checkouts bypass these entry points.

## External jobs

Install the scripts together from an updated primary checkout when the queue is idle.

```bash
mkdir -p Artifacts/nightly
cp scripts/mac-job.sh scripts/pinned-job.sh Artifacts/nightly/
```

After any queue wait, run the installed command with the checkout name and a foreground job.
Use absolute paths for job files outside the target. For example, with `ROOT` set to the primary
checkout and `W` to the absolute path of the pinned checkout, run
`bash "$ROOT/Artifacts/nightly/pinned-job.sh" "$W" bash "$ROOT/path/to/job.sh"`.

Existing Bash coordinators that manage their own working directory can instead use
`source "$ROOT/Artifacts/nightly/pinned-job.sh" "$W" || exit 1` in the owning shell.
Sourcing leaves the directory and `SAILING_ROOT` unchanged. When acquiring a new lock this
installs an EXIT trap. Prefer the command form if the coordinator has its own exit handler.
Nested calls reuse the parent's verified `MAC_LOCK_OWNER`. Wait for all children before exiting.

The wrapper verifies the linked worktree and detached revision after acquiring the lock.
A missing or unexpected checkout, changed revision during the wait, or lock timeout stops the job.
Set `MAC_LOCK_WAIT=0` to fail immediately on contention. The wrapper never resets or updates a
checkout. The supplied command still has normal write access, so avoid checkout or cleanup steps.
Run `bash scripts/tests/pinned-job.sh` on macOS to exercise the wrapper in a temporary repository.

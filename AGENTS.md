# Mac jobs in pinned test checkouts

For jobs in the primary checkout's `Artifacts/wt-p952`, `Artifacts/wt-p953` or `Artifacts/wt-p953b`,
run the entire foreground job through `bash scripts/pinned-job.sh <checkout-name> <command> [args...]`
from an updated checkout. Use the [installed wrapper](scripts/pinned-job.md) for external queues.
Keep the inherited lock owner and wait for all children. Do not run the pinned scripts directly, change
the test revision, discard local work, or clear another job's lock.

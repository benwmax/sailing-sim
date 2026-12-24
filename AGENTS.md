# Mac jobs in pinned test checkouts

For jobs in the primary checkout's `Artifacts/wt-p952`, `Artifacts/wt-p953` or `Artifacts/wt-p953b`,
run the entire foreground job through `bash scripts/pinned-job.sh <checkout-name> <command> [args...]`
from an updated checkout. Use the [installed wrapper](scripts/pinned-job.md) for external queues.
Keep the inherited lock owner and wait for all children. Do not run the pinned scripts directly, change
the test revision, discard local work, or clear another job's lock.

# Benchmark captures and temporary screenshots

- Keep benchmark output, temporary screenshots, comparison GIFs and recordings in
  `Artifacts/<task>/` or the engine's `Saved/Bench/`. Do not commit them or force-add
  ignored files. Report results with measurements and local paths.
- Run `scripts/bench-phase2.sh` through `scripts/bench-phase8.sh` with `NO_DOCS=1`.
  Leave `DOCS` unset for `scripts/bench-visual.sh`. For scene captures, run
  `OUT="$PWD/Artifacts/scenes" scripts/capture-scenes.sh` from the repo root.
- Git still tracks changes to existing screenshots. Stage only the intended paths and
  check `git diff --cached --name-status` before committing. Leave incidental changes
  unstaged. Include curated documentation images only when requested.

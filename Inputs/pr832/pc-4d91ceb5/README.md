# PR #832 Moth art at 4d91ceb5 on the PC (Dec 1 2026): runs before it merged

#832 merged at 13645790 while this queue was running. The coordinator dropped the trees not yet finished, and main 13645790 now gets its own Windows pass: `Inputs/main-13645790/pc-check/`, to follow.

Nothing was pushed. All merges were local only.

## Tree A: #832 alone at 4d91ceb5 (its base: main 0d600620). Complete

Worktree `D:\dev\ss-fix-wt\pr832-18de159b`, moved clean to 4d91ceb5, LFS pulled.

| Step | Result | Time |
|---|---|---|
| MSVC build | Succeeded, 0 project warnings | 1.5 min |
| SailingSim.Visual | 113 tests, 113 pass (3 with warnings), 0 failed | 13 min |
| SailingSim.Smoke | 39 tests, 39 pass (1 with warnings), 0 failed | 1 min |
| SailingSim.Fleet | 19 tests, 19 pass (8 with warnings), 0 failed | 18 min |

**No failures.** Files: `test-A-*.json`, `status-p832b.txt`.

## Tree B: #854 58eb2e69 + main 933595e8, merged locally. Partial

**Setup:**
- Worktree `D:\dev\ss-fix-wt\pr854-main-merge`.
- The merge was clean: f8bd4071, parents 58eb2e692 and 933595e8c.
- MSVC build: 0 project warnings.

| Step | Result |
|---|---|
| SailingSim.Visual | 113 tests, 113 pass (4 with warnings), 0 failed |
| SailingSim.Smoke | 39 tests, 39 pass (1 with warnings), 0 failed |
| SailingSim.Fleet | Dropped: #832 merged and the coordinator moved the queue on. Its run was left to finish, and its result isn't used. |

Files: `test-B-*.json`, `status-rq.txt`.

**Not run:**
- An earlier tree B on main 0d600620. It was stopped before its tests when main moved to 933595e8.
- Tree C (#832 + #854 + main). Main 13645790 now has both, so the main pass covers it.

**Warnings in every run:** this PC's usual ones only (missing `S_Wind`/`S_GustRumble` samples, HTTP probe, git-ignored `.detail` files).

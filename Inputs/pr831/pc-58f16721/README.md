# PR #831 (Lagoon 42 rebuild) at 58f16721 on the PC, Nov 30 2026

Head 58f16721 ("Lagoon 42 slice 11: the light copy"), in the reused worktree `D:\dev\ss-fix-wt\pr852-30b9ea2f` detached
there (LFS pulled, crew junction). Build and the Visual and Fleet suites only, as asked; no speed checks or bench.

- **MSVC build: Succeeded, 0 project warnings, 0 errors.**
- **`SailingSim.Visual`: 108 tests, 108 pass** (105 clean, 3 with warnings), **0 failed** (`test-Visual.json`).
- **`SailingSim.Fleet`: 19 tests, 19 pass** (12 clean, 7 with warnings), **0 failed** (`test-Fleet.json`).

Every warning is one main 8768dacc carries on this PC too, none about the Lagoon 42: ChaseCamera.Pawn's missing audio
samples, J22HeroMesh's volume and buoyancy note, TreeSpecies' optional `GalvestonBay.detail`, and the HTTP-probe timeout
in seven of the long polar tests (Polar.Lagoon42 among them, the same timeout as the others).

## Dec 1 2026: the complete set (build, Visual, Smoke, Fleet), rerun

**Setup:**
- The coordinator asked for all four to be rerun together.
- The Nov 30 worktree (`pr852-30b9ea2f`) had been moved to 83aa7652 for the game-thread traces, so its build wasn't intact. I moved it back clean to 58f16721, pulled LFS and built fresh.
- Nothing was pushed to the PR branch.

| Step | Result | Time |
|---|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors | 1 min |
| SailingSim.Visual | 108 tests, 108 pass (3 with warnings), 0 failed | 15 min |
| SailingSim.Smoke | 36 tests, 36 pass (1 with warnings), 0 failed | 1 min |
| SailingSim.Fleet (Polar.Lagoon42 included) | 19 tests, 19 pass (10 with warnings), 0 failed | 18 min |

**No failures.**

**Warnings:** all this PC's usual ones:
- The missing `S_Wind`/`S_GustRumble`/`S_SailFlog` samples (ChaseCamera.Pawn, Smoke.AsyncPhysicsMatchesSync).
- The offline HTTP probe in the long polar tests.
- J22HeroMesh's tolerance note.
- The git-ignored `.detail` files.

**Files:** the `test-Visual.json`, `test-Smoke.json` and `test-Fleet.json` here are now the Dec 1 run; `status-dec1.txt` is its log.

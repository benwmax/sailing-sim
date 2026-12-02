# PR #846 (tide steps) on the PC, head abbcabf9 (Dec 2 2026)

**The tree:**
- abbcabf9e with origin/main **21527c55** merged locally: 75767567, parents abbcabf9e and 21527c55b. The merge was clean.
- Nothing was pushed; the branch is only read.
- Worktree `D:\dev\ss-fix-wt\pr852-30b9ea2f`.

**Packages:**
- PR side: `Windows-pr846-abbcabf9-m21527c5`.
- Main side: `Windows-main-21527c55`.

**Bean's Saved** was restored after every run (7B5CA7BE).

| Step | Result | Time |
|---|---|---|
| MSVC build | Succeeded, 0 project warnings | 2 min |
| SailingSim.Visual | 113 tests, 113 pass (3 with warnings), 0 failed | 13 min |
| SailingSim.Smoke | 39 tests, 39 pass (1 with warnings), 0 failed | 1 min |
| SailingSim.Coast | 24 tests, 24 pass (5 with warnings), 0 failed | 6 min |

**All pass.** Coast.KeptKeepsProxy notes that it skipped its proxy checks under `-nullrhi` ("run this test with a renderer"). The other warnings are this PC's usual ones.

## Tide-step hitch on Galveston, main 21527c55 vs PR, 20 min each

**Run:**
- 3840x2160 Ultra at 100%, crew off.
- The Galveston soaks' Bolivar Roads deep-water start (`-SailingWorld=1 "-SailingStartAt=-20900,23500,120"`), demo autopilot, 15:00.
- `-SailingBench=1200 -SailingBenchTrace`, with memory every minute.
- Main first, then the PR.
- The command lines are in `args.txt`.

**The tide steps:** both runs log the same two "Tide step: the followers stand at ..." lines (`tide20-*-tide-steps.txt`):
- one at load (-26 cm);
- **one mid-run (-24 cm): at 817.4 s on main (frame 41790) and 817.5 s on the PR (frame 40339).**

So each run has exactly one live 2 cm step.

| Per 5 min | main: frames > 30 ms | main: > 50 ms | main: longest | PR: frames > 30 ms | PR: > 50 ms | PR: longest |
|---|---|---|---|---|---|---|
| 0-5 (load) | 14 | 6 | 858.6 (load) | 27 | 7 | 808.4 (load) |
| 5-10 | 3 | 0 | 33.3 | 9 | 0 | 34.6 |
| **10-15 (the step at 13:37)** | 23 | **3** | **53.7** | 17 | **0** | **38.2** |
| 15-20 | 7 | 1 | 51.7 | 5 | 0 | 35.4 |

### The worst frames around the step (812-823 s; `tide20-*-slow-frames.csv`)

| | frame ms | game ms | render ms | RHI ms |
|---|---|---|---|---|
| **main**, 817.36 s | **53.7** | 30.5 | **58.9** | 8.3 |
| main, 817.51 s | 53.0 | 18.0 | 53.1 | 9.3 |
| main, 817.85 s | 52.4 | 19.2 | 52.4 | 6.8 |
| main, 817.55 s | 43.3 | 28.5 | 43.2 | 8.5 |
| **PR**, 817.45 s | **35.0** | 17.9 | 25.4 | 10.2 |
| PR, 817.52 s | 34.5 | 32.1 | 30.1 | 13.7 |
| PR, 817.49 s | 31.6 | 42.9 | 40.5 | 10.2 |

**Result:**
- **Main:** the step costs three frames of 52-54 ms within half a second, set by the render thread (53-59 ms). That's the re-centre pattern in CLAUDE.md: instanced meshes resend to the distance-field and Lumen scenes when the followers move.
- **PR:** the same step peaks at 35 ms. The render thread stays under 41 ms and no frame reaches 50 ms in the whole run after the load.
- **So the PR takes the step hitch from about 54 ms to about 35 ms on this PC.**

**Outside the step:**
- Main had one more frame over 50 ms (51.7 ms at 1096 s, a game-thread frame, 51 ms).
- The PR had none.

**Whole run:**
- Main: 51.1 fps, p99 24.25 ms (bench.json).
- PR: 49.8 fps, p99 25.68 ms.
- The PR is 1.3 fps lower over the 20 minutes. That's one run each, not a measured fps difference: single 20-minute runs on this view have moved about 1 fps before. An alternating A/B would size it if it matters.

**Memory** (private bytes, `tide20-*-memory.csv`):

| | min 2 | min 10 | min 19 |
|---|---|---|---|
| main | 14,762 MB | 14,635 MB | 14,584 MB |
| PR | 15,056 MB | 14,611 MB | 14,469 MB |

Both settle to the same level. The PR starts about 300 MB higher and ends about 115 MB lower.

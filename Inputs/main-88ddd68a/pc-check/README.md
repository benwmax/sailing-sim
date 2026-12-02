# Main 88ddd68a on Windows (PC, Dec 2 2026)

**What's in it:** plain origin/main **88ddd68a**, with #865 (Moth phase 2 wiring) merged on top of 21527c55.

**Setup:**
- Worktree `D:\dev\ss-fix-wt\pr862-f92d8d39`, moved clean to 88ddd68a, LFS pulled.
- No merges, nothing pushed.
- MSVC build succeeded, 0 project warnings.

| Filter | Tests | Passed | With warnings | Failed | Time |
|---|---|---|---|---|---|
| SailingSim.Visual | 113 | 110 | 3 | 0 | 14 min |
| SailingSim.Smoke | 39 | 38 | 1 | 0 | 1 min |
| SailingSim.Fleet | 19 | 9 | 10 | 0 | 18 min |
| SailingSim.Physics | 99 | 92 | 7 | 0 | 98 min |

**All pass.** Warnings are this PC's usual ones only.

**Package:** `Windows-main-88ddd68a` (Development, warmed).

## Moth bench: the Lacewing beside the J/22, 4K Ultra

**Run:**
- 3840x2160 Ultra at 100%, crew shown, Lake launch 1, TWA 100 held, 14 kn, 14:00.
- `-SailingBench=60 -SailingBenchTrace`, GPU slices on.
- `-SailingBoat=Lacewing` and `-SailingBoat=J22` alternated twice.
- The command lines are in `bench-args.txt`.
- Game, render, RHI and GPU times are the per-frame trace means after the warm-up. The slices come from bench.json.
- Bean's Saved was restored after every run (7B5CA7BE).

| Run | fps | p99 ms | max ms | game | render | RHI | GPU | water slice | clouds/fog | base | post | cloth CPU | water CPU |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Lacewing r1 | 51.1 | 23.8 | 53.9 | 10.53 | 19.50 | 8.19 | 18.95 | 2.07 | 3.27 | 4.25 | 2.82 | 0.61 | 1.98 |
| J/22 r1 | 50.5 | 22.9 | 27.3 | 12.55 | 19.76 | 8.35 | 19.20 | 1.83 | 3.65 | 4.23 | 2.64 | 0.76 | 1.80 |
| Lacewing r2 | 51.4 | 22.3 | 35.1 | 9.74 | 19.43 | 7.95 | 18.86 | 2.07 | 2.91 | 4.43 | 2.51 | 0.58 | 1.85 |
| J/22 r2 | 51.3 | 23.1 | 31.5 | 12.60 | 19.44 | 8.45 | 18.92 | 1.87 | 3.69 | 4.03 | 2.70 | 0.74 | 1.80 |
| **Lacewing mean** | **51.3** | 23.1 | | **10.1** | 19.5 | 8.1 | 18.9 | **2.07** | 3.09 | 4.34 | 2.67 | 0.60 | 1.91 |
| **J/22 mean** | **50.9** | 23.0 | | **12.6** | 19.6 | 8.4 | 19.1 | **1.85** | 3.67 | 4.13 | 2.67 | 0.75 | 1.80 |

**Reading:**
- **The Moth costs nothing in frame rate here:** 51.3 against 50.9 fps, the same p99. Both are set by the render thread and GPU (about 19.5 ms each).
- **Game thread:** the Moth is 2.5 ms lighter (10.1 against 12.6 ms). She carries less: one sailor against the J/22's crew, fewer rig lines, less sail cloth (cloth CPU 0.60 against 0.75 ms).
- **GPU water slice:** the Moth is 0.22 ms heavier (2.07 against 1.85, both rounds). That's probably her foils' wake and the foil spray on the water. The clouds-and-fog slice is lighter by about 0.6 ms, but that varies with the frame, and the two GPU totals are within 0.2 ms.
- **One 53.9 ms frame** in Lacewing r1, alone. r2's worst was 35 ms.

**Frames:** `bench-lacewing-r1.webp` and `bench-j22-r1.webp`, the end-of-bench screenshots at 1080p.

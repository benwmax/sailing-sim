# Dec 9 rehearsal: frigate fps on main 88ddd68a (PC, Dec 3 2026, 00:10-00:13 local)

**Run:**
- Package `Packaged\Windows-main-88ddd68a` (Development).
- #858's PC args (`../../bench/pr858/pc-a129e800/args-fps.txt`): `-SailingBoat=Comm`, Gulf launch 2, 12 kn, demo TWA 90, 15:00, crew off, 3840x2160 Ultra at 100%, 20 s, `-SailingBenchTrace`.
- Two views, each twice (`args.txt`). Bean's Saved was held aside and restored (7B5CA7BE).

| View | Run | avg fps | p99 ms | game / render / GPU ms (mean) | frames over 30 ms |
|---|---|---|---|---|---|
| Helm eye (`-SailingCapture=HelmEye`) | r1 | **49.3** | 24.15 | 13.8 / 20.2 / 19.8 | 3 |
| | r2 | **49.4** | 25.01 | 13.7 / 20.1 / 19.7 | 3 |
| Gun deck (`-SailingWalkAt=Gun,-19,0,0`) | r1 | **50.8** | 23.60 | 14.0 / 19.6 / 19.2 | 4 |
| | r2 | **50.8** | 24.04 | 14.1 / 19.5 / 19.2 | 5 |

The two runs of each view agree within 0.1 fps. Each trace's max (1.2-1.3 s) is the bench writing its results at exit.

**Against #858 at a129e800** (same args, same PC):
- Helm eye: 47.7 fps, p99 24.28.
- Gun deck: 48.8 fps, p99 27.21.

88ddd68a is **+1.6 to +2.0 fps** on both views, and the gun deck's p99 is 3 ms better. The render thread and GPU set the pace (about 20 ms each); the game thread has headroom at 14 ms.

`helm-eye-r1.webp` and `gun-deck-r1.webp` are the runs' last frames.

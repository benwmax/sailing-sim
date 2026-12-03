# #876 shore wash rerun at 05b654f4 (shader text only) + main on the PC (Dec 3 2026, 00:42-01:05 local)

**Source:** branch tip 05b654f4, merged with origin/main b5d94fea5. It already contains it, so HEAD is 05b654f4. Built in a fresh worktree: the 1befda3 one holds its 45 rebuilt assets uncommitted.

**Previous run:** `../pc-1befda3/`. Its finding was the opaque, raised, mottled band on the bank.

## Build, materials, tests: same as before, all clean

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 warnings, 0 errors |
| `make_materials.py -Only build_water_v4` | exit 0, **0 shader/material error lines** |
| `import_ground.py`, `GROUND_MATERIAL_ONLY=1` | exit 0, **0** |
| `import_shore_edges.py`, `EDGE_MATERIAL_ONLY=1` | exit 0, **0** |
| Uncooked game, SM6 compile of all four Custom nodes | no compile errors (the 3 "Error" lines are the engine's UnifiedErrorTest self-test) |
| `Visual.Shore` / `Visual.WaveMatch` / `SailingSim.Lake` | 2/2, 1/1, 19 + 1 warning; 0 failed |

Assets were left uncommitted (45 paths).

## Ultra stills, wash (top) against `-SailingClassicShore` (bottom)

The seven pairs are `pair-*.webp`, the six from before plus `beach-15m`. Each run's line is in `shore-wash-lines.txt`: all wash runs read `on 1`, all classic runs `on 0`. Heights are 0.095 (dock) to 0.342 m (20 kn blow); the period is 2.75 s, or 3.50 s at 20 kn.

**The mottled band is gone.**
- On the beach (05m, 15m, blow), the bulkhead and along the waterline, the run-up is now a translucent, slightly lighter film on the water's edge. There's no opaque camouflage strip.
- At the top of the film is a **thin pale line** where the sheet meets the sand. It reads a little like a hard lip in the close views (`pair-beach-05m`, `pair-beach-along`), but it's narrow.
- Against classic: classic shows the grey wet band on the sand above the waterline. The wash version shows less of that band and more lighter water at the edge.

## Wash frames (`frames-new.webp` against `frames-1befda3.webp`)

**What:** four frames 0.7 s apart (2.0, 2.7, 3.4, 4.1 s) from a 10 s window capture of `wash-beach-05m` at Ultra 12 kn. They cover about one wave period (2.75 s). The first frame of the new clip, `rec-first-frame.webp`, is the game, checked.

- **New (05b654f4):**
  - A lighter band of shallow water runs along the edge and changes from frame to frame: wide in frames 1 and 3, narrower in 2 and 4.
  - The pale line at the top moves a little: in frame 4 it's lower and scalloped.
  - Broken foam patches drift in the shallows.
  - So the wash reads as water moving at the edge. Whether it reads as a sheet running *up the sand* needs the clip in motion.
- **Old (1befda3), the same moments of its own clip:** the opaque mottled band in all four frames. It changes brightness and pattern between frames but stays a solid strip on the bank.

The clips (lossless, about 0.8-0.9 GB each) stay on the PC: `Artifacts\bench\p876b\rec\` and `p876\rec\`.

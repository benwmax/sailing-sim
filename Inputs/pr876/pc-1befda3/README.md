# #876 shore wash (contains #871's shore field) on the PC: 1befda3e + main (Dec 2-3 2026, 23:37-00:02 local)

**Source:** branch tip 1befda3e. The brief named 3f81497; the tip moved to 1befda3e, "M_WaterV4, MPC_World, M_Ground and M_ShoreEdge rebuilt on the Mac". It was merged with origin/main b5d94fea5 (fast-forward: HEAD 1befda3e). RTX 4090, UE 5.8.4, D3D12 SM6.

## 1. MSVC build: clean

0 project warnings, 0 errors. ShoreWash.h, WaterSurface.cpp UpdateMaterial, SailingEnvironment.cpp and ShoreWashTests.cpp all compile.

## 2. The materials on D3D SM6: no shader errors

| Step | Result |
|---|---|
| `run-python.ps1 make_materials.py -Only build_water_v4` | "Materials built: 1 builders", editor exit 0, 0 error lines |
| `import_ground.py` with `GROUND_MATERIAL_ONLY=1` | "Ground: M_Ground built from Tools\envloop\ground\M_Ground.hlsl (north-texas-lake)", exit 0, 0 error lines |
| `import_shore_edges.py` with `EDGE_MATERIAL_ONLY=1` (what `make-shore-edges.sh --material-only` sets) | "Built M_ShoreEdge from pack north-texas-lake (41 colours)", "Gave 42 shore edge pieces ... the rebuilt M_ShoreEdge", exit 0, 0 error lines |
| The uncooked game after the 12 stills (all four Custom nodes compiled for SM6 by the 8 local shader workers) | no "Failed to compile", no `error X####`, no LogShaderCompilers error. The 3 "Error" lines in the log are the engine's own `UE::UnifiedErrorTest` self-test. |

The rebuilt assets (45 paths under `Content`) were left uncommitted in the PC worktree, as asked. The branch's Mac-built copies are what a pull gets.

## 3. Tests: no failures

| Filter | Tests | Clean | Warnings | Failed |
|---|---|---|---|---|
| `SailingSim.Visual.Shore` (ShoreTravel, ShoreWash) | 2 | 2 | 0 | 0 |
| `SailingSim.Visual.WaveMatch` | 1 | 1 | 0 | 0 |
| `SailingSim.Lake` (all, with #871's ShoreField and ShoreMapAtRamp) | 20 | 19 | 1 | 0 |

## 4. Ultra stills: wash (top) against `-SailingClassicShore` (bottom)

**Setup:**
- `docs/shore-wash/stills.csv` with `-SailingQuality=High` swapped to Ultra, 1920x1080.
- **Route:** uncooked `run-game.ps1` in the PR worktree. The materials rebuilt above live there; a packaged build from `capture-scenes-win.ps1` would not have them.
- Each run's last `-SailingDebugShore` line is in `shore-wash-lines.txt`.

| Pair | Shore wash line (wash run) |
|---|---|
| `pair-beach-05m.webp` | clock 5.60 cycles, period 2.75 s, height 0.177 m, on 1 |
| `pair-beach-along.webp` | clock 5.53, 2.75 s, 0.177 m, on 1 |
| `pair-clay-05m.webp` | clock 5.32, 2.75 s, 0.208 m, on 1 |
| `pair-bulkhead-05m.webp` | clock 5.74, 2.75 s, 0.184 m, on 1 |
| `pair-dock-05m.webp` | clock 5.48, 2.75 s, 0.095 m, on 1 |
| `pair-beach-blow.webp` (20 kn) | clock 4.48, 3.50 s, 0.343 m, on 1 |

Every classic twin reads `on 0` with the same period and height, so the drive works and the off switch works.

**What the stills show:**
- **The sheet on the bank reads as a solid, raised, mottled band, not as water.** On the beach (05m, blow) and on the bulkhead lot, the waterline carries a band about a metre wide. It's opaque, patchy white-and-brown, like a camouflage pattern, and lit like a solid rounded lip standing above the water. It has no transparency, no gloss and no darkened wet sand under it, and its upper edge is a hard line.
  - The classic twin has the familiar dull grey wet band.
  - It's the same in all three beach views and the bulkhead. In 20 kn it's the same band, slightly wavier.
  - Likely the M_Ground/M_ShoreEdge sheet: its lace or bubble noise is drawn at full opacity over the whole run-up, not as thin foam on a wet film.
- **`pair-beach-along.webp`** (low, along the waterline): the band follows the bank's curve as a regular scalloped strip. The water's own wave train toward the bank isn't visible at this distance. Out on the water the foam patches look much like the classic's whitecap blotches, a little more scattered.
- **Clay bank and dock:** check those two pairs. The dock's 9.5 cm waves give a smaller effect.

## 5. Beach recording (window capture only)

- **What:** `wash-beach-05m` args at Ultra 12 kn, 10 s each, wash and classic. gfxcapture of the UnrealEditor game window (`-game`).
- **First frames:** `rec-first-frame-wash.webp` and `rec-first-frame-classic.webp` are the game view, checked; no desktop in either.
- **Clips:** the lossless clips (about 0.9 GB each) stay on the PC in `Artifacts\bench\p876\rec\`. I have not reviewed their motion frame by frame yet.

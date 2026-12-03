# #876 shore wash round 2 at 9c88207a + main on the PC (Dec 3 2026, 02:36-03:03 local)

**Source:** branch tip 9c88207a, "the water itself climbs the bank", merged with origin/main b5d94fea5 (HEAD 9c88207a). Built in a fresh worktree, because the earlier ones hold uncommitted assets. Previous rounds: `../pc-1befda3/`, `../pc-05b654f4/`.

## Build, materials, tests: clean

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 warnings, 0 errors |
| `make_materials.py -Only build_water_v4` / `import_ground.py` (`GROUND_MATERIAL_ONLY=1`) / `import_shore_edges.py` (`EDGE_MATERIAL_ONLY=1`) | each exit 0, **0 shader/material error lines** |
| Uncooked game, SM6 compile | no compile errors (the 3 "Error" lines are the engine's UnifiedErrorTest self-test) |
| `Visual.Shore` / `Visual.WaveMatch` / `SailingSim.Lake` / `Visual.GroundDress` | 2/2, 1/1, 19 + 1 warning, 1/1; 0 failed |

Assets were left uncommitted.

## Stills: eight Ultra pairs (wash top, `-SailingClassicShore` bottom)

- `pair-*.webp`: beach-05m, beach-15m, beach-along, beach-blow, clay-05m, bulkhead-05m, dock-05m, breakwater-05m.
- `shore-wash-lines.txt`: every wash run reads `on 1`, every classic run `on 0`. Heights are 0.095 (dock) to 0.342 m (20 kn); the period is 2.75 s, or 3.50 at 20 kn.

## Motion (window capture of the uncooked game; first frame `rec-first-frame-beach-along.webp` checked, the game only)

| Sheet | Frames |
|---|---|
| `sheet-beach-05m.webp` | 8 frames 0.35 s apart, from 1.0 s |
| `sheet-beach-along.webp` | 8 frames 0.35 s apart |
| `sheet-beach-blow.webp` | 8 frames 0.45 s apart |
| `sheet-beach-40m.webp` | 4 frames 0.7 s apart: beach-05m's scene from about 40 m and 3 m up (`-SailingCamWorld=0.0,0.1,3.0,69.8,-4.0`) |
| `sheet-beach-along-10fps.webp` | beach-along's clip, 6 s at 10 fps (60 frames, 10 a row) |

The clips stay on the PC (`Artifacts\bench\p876c\rec\`).

## The four questions

**1. Does the water's edge visibly move up and down the bank? Only a little.**
- The line where water meets sand stays at almost the same place in every frame of the 05m, along and blow sheets.
- What changes from frame to frame is the water just off the edge. A lighter, glassier band of shallow water appears and goes: in `sheet-beach-along` it's wide in frames 1-2 and 4-5 and gone in 0 and 6. White wash patches run along the edge.
- At 20 kn (`sheet-beach-blow`, frames 4-7) the pale, broken water reaches right up to the sand line.
- From 40 m (`sheet-beach-40m`) no movement of the edge is visible at all: a thin pale waterline, the same in all four frames.

**2. Any mound or step in the water at the dock pilings or the bulkhead? No mound or step at the dock or the bulkhead wall.**
- `pair-dock-05m`: the water around the pilings matches the classic twin, with no raised water or step at any piling.
- `pair-bulkhead-05m`, the water's edge along the bank beside the wall: a pale, mottled grey-white band about a metre wide lies along the waterline in the wash version. It reads as a flat, light patch of water, not a raised lip. The classic twin has dark water there.
- At the wall itself (right) there's no step.

**3. Any hard-edged shapes in the foam? Yes, light wedges with straight edges.**
- `sheet-beach-05m` frame 1 and frame 2: pale **triangular wedges** of light water a few metres long, with hard straight edges, lying in the shallows parallel to the bank.
- `sheet-beach-along` frames 1-2: one long pale strip with a hard edge on the bank side.
- `sheet-beach-blow` frame 3: a large pale triangle with straight edges. Frame 2 has a sharp V-shaped foam patch.
- They come and go between frames (one wave's run-in). Their straight sides read as geometry rather than water.
- The white cellular whitecap patches are the same as in the classic twins: the open water's caps, not the wash.

**4. Any shader errors? None.**
- None in the three material builds or in the uncooked game's SM6 compile.

# Wake checks on the PC, main b0256925 (Nov 30 2026), local only

Worktree `D:\dev\ss-fix-wt\pr861-e62c54c0` at **b0256925**, uncooked `UnrealEditor.exe -game`, 3840x2160 Ultra, stern-ab
camera (`-SailingPhoto=12 "-SailingPhotoCam=-5.6,0,1.5,0,-22"`, Hobie, 10 kn TWA 90, 14:00), 15 s bench. The debug patch
was local: M_WaterV4 was rebuilt with `run-python.ps1 make_materials.py -Only build_water_v4`, then the uasset and
make_materials.py were restored with `git checkout --`, leaving 0 tracked changes (`status.txt`). Nothing was pushed
to any PR branch. Bean's Saved was 7B5CA7BE after every run. Crops are 2600x1160 at 700,1000, 1:1.

## 1. Ring counts: the planes don't follow the rings

`sheet-rings-default-7-3-2.webp` (default 5 top left, 7 top right, 3 bottom left, 2 bottom right; each 1:1 in
`wk-rings*-crop.webp`): the straight-edged panels have the same size, shape and place at every ring count.
`compare-debug9-rings5-top-rings7-below.webp` shows the same with the foam drawn alone.

Caveat: `-SailingWaterRings` (clamp 2..7, default 5 on Medium to Ultra: `SailingGameMode.cpp:975`) only moves the outer
rings. The finest ring's 0.5 m spacing (`kFinestSpacingM`, `WaterSurface.cpp:53`) is fixed, so no setting makes the near
mesh denser or coarser. The panels are 1-3 m across, bigger than those 0.5 m cells, and unchanged when the outer
rings move. **They don't follow the ring cell size.**

## 2. Debug colours: the edges are already in the wake grid's foam data

The local patch (`wake-debug.patch`) adds `-SailingDebugFoam` modes on black, flat water: 5 `wakeFoam`, 6 `wakeFold`/2,
7 `wakeBreak`, 8 `trail`, 9 all foam as drawn. `sheet-debug-5-6-7-8-9-default.webp` lays them out in pairs: 5 and 6 on
the top row, 7 and 8 in the middle, 9 and the default view at the bottom.

- **5, `wakeFoam`** (`M_WaterV4`: `wakeFoam = c.g;`, the WakeGrid texture's G channel, sampled per pixel with
  `SampleLevel(…, 0)`: make_materials.py line 3826 at b0256925): **already shows the blocks.** Soft-valued patches with
  straight sides and corners, the same shapes as the planes. That's before any threshold, foam pattern or trail.
- **6, `wakeFold`:** smooth, near 1 everywhere. Not the cause.
- **7, `wakeBreak`** (`saturate(wakeFoam*2 - (1-bubbles)*1.1)*0.85`, line 4001): the same blocks, thresholded.
- **8, `trail`** (`persist - max(caps, wakeBreak)`): hard straight-edged notches where `wakeBreak` cuts into the trail.
- **9, all foam:** the panels as seen in the game.

**Verdict:** the planes are in the wake grid's foam channel itself, the data `AWaterSurface` uploads to `WakeGrid`.
They're not made by the shader's thresholds, the foam pattern, its hash or the ring mesh. Sampling is per pixel and
bilinear over 0.2 m cells (128 over 25.6 m), so straight edges metres long mean the CPU-side foam field already has
them. The foam is filled in `WaterSurface.cpp` around lines 2883-2930 at b0256925 (`Foam[Y * kWakeRes + X]`), with
`WakeFoamPixels`/`WakeFoamOrigin`/`WakeFoamCell` around 1423-1454.

The shader and data paths are the same on both platforms, so a PC-only difference has to come from the CPU side or
the upload. Candidates:
- the foam fill's math under MSVC vs clang (SIMD path, float order, denormals);
- the grid's recentring or wrap on the boat's motion;
- the half-float upload's row pitch or orientation on D3D12.

A dump of the foam channel as a PNG on both machines, same seed and frame, would split those. That's a small
dev-only change; it hasn't been made here.

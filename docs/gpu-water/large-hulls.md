# GPU water around large sailing ships

This experiment extends the existing GPU hull flow on High and Ultra. It starts from the combined build at `d2151da13`. GPU water and the large hull option remain off by default. The physics, buoyancy, existing small craft layout and passing traffic wake sources are unchanged.

## What moves with the ship

The player hull sets the size of a second wake grid. The larger of the bow and stern distances and the outer half beam bound a circle around the simulation origin. The grid covers that circle at any heading, plus the solver sponge, the 2% tracking allowance, a three metre transition and at least one metre of fully weighted water. The mesh follows in whole two-spacing increments and uses the existing nonblocking previous-transform correction in ring snap mode 3.

The extra grid runs for hulls at least 20 m long when the requested cell is at most 32 cm and at most half the main grid cell. It uses the same fitted pressure, fill, bow foam and fold as the GPU wake. The mesh uses at most 256 quads per side on High and 384 on Ultra. These are provisional budgets pending profiling.

| Ship | High cell | High patch | Ultra cell | Ultra patch |
| --- | ---: | ---: | ---: | ---: |
| Commonwealth | 28.8 cm | 68.12 m | 13.9 cm | 67.94 m |
| Bluebonnet | 21.8 cm | 51.32 m | 10.6 cm | 51.58 m |
| Maxi | 17.6 cm | 41.24 m | 8.5 cm | 41.16 m |

The material reads the second grid from `WakeGridPrev`. Mode 3 uses a smooth transition for both height and shading. The surface slope accounts for the changing interpolation weight. Where the fine grid has just shifted, underlying main-grid foam and bubbles survive. Overlapping contributions take the higher value before blending, which avoids adding the same foam twice. Mode 2 keeps the original metre-wide transition.

## Build and compare after the release machines are free

Work in a full checkout with LFS assets. Generate only `MATERIALS_ONLY=build_water_v4` using the project's material build procedure. This rebuilds the parent and all three instances. No generated assets accompany this source change. Old assets do not implement the new shading.

1. Start with the normal opaque material and `-SailingGpuWater`. Capture a baseline on each ship and a J/22 control.
2. Add `-SailingLargeHullWater`. Check the `Large hull water` log for grid dimensions. Compare with the same camera, wind, sea state, speed and time. Check the bow, low broadside, helm and chase views through a turn, a grid shift and a camera jump. Look for a square edge, unstable normals, broken foam, double images and holes. Include a pause, a boat change and a switch to Medium.
3. In a separate test cook set `SAILING_SHIP_PIXEL_CUT=1` during material generation. This changes the parent to masked water, which can affect depth and performance even with the runtime option off. Measure the masked build with the same flags first. Then add `-SailingShipPixelCut` and confirm the pixel mode log. The default opaque assets fall back to vertex clipping.
4. Check Metal and D3D12 shader compilation, depth prepass, shadows, water refraction, heeled deck wash and overhangs. Compare frame time, water GPU cost, game thread stamp cost and p99 at the same revision. Restore the normal opaque build for unrelated tests.

The pixel cut uses the displaced surface in map coordinates, projected onto the drawn hull axes. Inside the side and end margins, it hides only water between bottom and sheer. It uses the original hull map so fitted vertex margins cannot erase the waterline. The foam contact uses the same displaced position. The hull map still has 256 by 128 texels. Thin or steep sections need visual inspection. The material and runtime switches are independent so a masked cook can be compared with the vertex cut on the same binary.

## Verification

Run `python3 Tools/GpuWaveCheck/check_ship.py` for the focused CPU checks. It compiles selected material expressions as C++ and checks real section coordinates on all three ships, mesh limits, follow clearance, blend endpoints, foam preservation and hull mask cases. It runs the wake shader reference with a synthetic deep hull stamp and a kick on both frigate grids, then checks that a diagonal shift preserves height, foam and bubbles and clears incoming cells.

For full validation run `scripts/gpu-water-check.sh`, the Unreal tests `SailingSim.Visual.GpuWater` and `SailingSim.Visual.GpuWake`, and the device comparisons above. The focused test does not compile Unreal materials, measure GPU time or establish visual quality.

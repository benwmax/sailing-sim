# From sea state to pixels

Paths below are relative to the repo at cb0971d3e. Recheck defaults after merging upstream work.

| Layer | Source and contract | Failure to watch |
|---|---|---|
| Sea | Source/SailingPhysics/{Public,Private}, Waves, WaveDetail and LongWaves | Keep physics samples and visual displacement consistent. Preserve buoyancy, forces and replays. |
| Screen | Source/SailingSim/Private/WaterSurface.cpp, Tick, UpdateDetail, UpdateMaterial, UpdateOcean | Camera rings use world samples. Recentring the mesh can generate false velocity. The CPU detail pair predicts the next frame. |
| Local water | WakeGrid, UpdateWakeGrid, UpdateHullPatch, HullFlow.h | CPU interpolation versus GPU step, delayed GPU readback, patch seam and hull cut. Long hulls can skip fine water. |
| Contacts | BowCrash.h, BowCrashVisuals.cpp, BowWave4.h, BowWave4Visuals.cpp, UpdateBowWave | Reuse per-hull contact, relative velocity and impact timing for sheets, kicks and spray. Keep separate hull identities. |
| Air and bubbles | UpdateFoamMemory, FoamMemory.h, UpdateSpray, GaleSpray.cpp | Separate active breaking from residual foam. Preserve age through grid shifts. Check pool starvation and view-dependent spawning. |
| Deck | GreenWater.h, BoatModelVisuals.cpp, UpdateBoatWetness, UpdateSpray | Two rails × nine samples on main hull reduce to depth, side and strongest location. Wash and WashSide drive a broad film. Keep camera feedback separate. |
| Shore | ShoreWash.h, BuildShoreField, Tools/envloop/shore-wash/shore_wash.py | Depth, travel time and direction feed a common water and terrain clock. Lake limits currently apply to the driver. |
| Capture | FilmMode.cpp, SailingGameMode.cpp, FilmDebugState | Fixed-step clips diagnose appearance. Benchmark without capture for timing. |

Proposed shared visual input for phases 3–5 includes simulation timestamp, hull and station, position in hull and map space, surface normal, immersion and relative flow. Derive it once per contact and fan out to visuals. Keep far boats cheap. Invalidate history on time jumps, resets and world rebases. Preserve the existing capsize path and intentional physical ship wakes.

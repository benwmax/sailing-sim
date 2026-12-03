# Lagoon 42 slice 13: the PC import (Dec 2 2026)

**Source:** branch `claude/project-thread-8xy0bl` at 25cbef98. The PR was not merged with main here.
**PC:** RTX 4090, UE 5.8.4.

## Build and import

- **MSVC build:** clean, 0 project warnings and 0 errors.
- **Boat library:** `make_materials.py` was not run (no new slots; the branch carries the library assets).
- **Hero import:** `scripts\windows\make-lagoon42-hero.ps1 -Rebuild` (Blender 4.2) exited 0 after 5 min. Its output is the six Nanite meshes in `Content/Boats/Lagoon42Hero/`: Hull 12.5 MB, Mast 1.1, Interior 0.9, Boom 0.5, Rudder 0.1, Wheel 0.1.

From the log:

```
Lagoon 42: canoe depth 0.8558 m, hulls 14.7530 m^3 (mesh 14.7473), CB x -0.193, LWL 12.518 m, one hull's BWL 1.470 m, load sink 0.117 m
Lagoon42Hero: LOA 12.790 beam 7.680 hull bottom -0.856 keel tip -1.375 rudder tip -1.118; canoe 14.7473 m^3 at (-0.193, 0.000, -0.304) (build 15.4943); tris Hull 448037, Mast 29106, Boom 15402, Rudder 2360, Wheel 1736, Interior 33788; 42 sockets
```

That's the expected canoe (14.74 m^3 at -0.193, 0, -0.304) and 42 sockets. The parts the log marks "out" (sails, lazy bag zipped, mainsheet, swim ladder down, starboard rudder, 4 wire pieces) are left out of the meshes on purpose.

## Tests

| Filter | Tests | Clean | Warnings | Failed |
|---|---|---|---|---|
| `SailingSim.Visual.Lagoon42HeroMesh` | 1 | 1 | 0 | 0 |
| `SailingSim.Visual` | 114 | 109 | 3 | **2** |
| `SailingSim.Smoke` | 39 | 38 | 1 | 0 |

**The two failures:**
- **`Visual.FleetMesh`:** "Lagoon 42: draft 1.270 m (physics 1.377)" and "canoe volume 15.414 m^3 within 2% of the physics 14.753". This is the classic fleet model against this branch's physics.
- **`Visual.SheetClearance`:** "Lagoon 42: jib sheet through the mast (80 samples); first 5.9 cm at (-48, 3, 333), close-hauled, port tack, light (heel -1, TWA -40)".

Both pass on main dfe290200 + #868 on this PC (Visual 114: 0 failed, same day). So they come from this branch.

## Stills (uncooked, `run-game.ps1`, 1920x1080, Lake launch 1, 10 kn, 15:00, TWA 60, crew shown)

- `l42-beam-*.webp`
- `l42-stern-quarter-a-*.webp` (12 s)
- `l42-stern-quarter-b-*.webp` (18 s)

`hero` is this import; `classic` is `-SailingClassicLagoon42`. The beam view's camera arguments gave a view from astern rather than abeam: `-SailingCamYaw=90` seems not to have been applied with the demo off.

## On the PR branch

Committed on the PC only, as local branch `pc-l42-import-25cbef98` at d4929be14 (on top of 25cbef98): the six `Content/Boats/Lagoon42Hero` meshes (LFS) and this note with its stills under `Inputs/lagoon42-import/`. It is not pushed: that waits for Bean's word, and the push touches `Content/` and `Inputs/`, so it needs `bean-approved`.


# #876 shore wash round 3 at 85dd5295 + main on the PC (Dec 3 2026, 03:36-03:51 local)

**Source:** branch tip 85dd5295, "the foam is lace, not a film", merged with origin/main b5d94fea5 (HEAD 85dd5295). Fresh worktree: the 9c88207a one holds rebuilt assets and can't move cleanly. Previous round: `../pc-9c88207a/`.

## Materials: all three rebuilt, no shader errors

**Why all three:**
- On the branch, `M_WaterV4`, `M_Ground` and `M_ShoreEdge` were all last committed in **1befda3** (the Mac's rebuild, Dec 2).
- Since then `Tools/envloop/ground/M_Ground.hlsl`, `shore-wash/shore_wash.py` and `scripts/import_shore_edges.py` have changed.
- So the committed ground and edges are older than the shader text. Rounds 1 and 2 matched only because the PC rebuilt them each time. To match round 2's ground and edges, all three were rebuilt here.
- **The Mac should commit fresh M_Ground and M_ShoreEdge (and M_WaterV4) before a merge.**

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 warnings, 0 errors |
| `make_materials.py -Only build_water_v4` | exit 0, **0** SM6 error lines |
| `import_ground.py`, `GROUND_MATERIAL_ONLY=1` | exit 0, **0** |
| `import_shore_edges.py`, `EDGE_MATERIAL_ONLY=1` | exit 0, **0** |
| Uncooked game, SM6 compile | no compile errors (the 3 "Error" lines are the engine's UnifiedErrorTest self-test) |
| Tests | not run (no Source change) |

Assets were left uncommitted.

## What was shot (window capture of the uncooked game only; first frame `rec-first-frame-beach-along.webp`, the game)

- **Motion:** `sheet-beach-05m.webp` and `sheet-beach-along.webp` (8 frames 0.35 s apart), `sheet-beach-blow.webp` (0.45 s apart), `sheet-beach-40m.webp` (4 frames 0.7 s apart, from about 40 m and 3 m up), `sheet-beach-along-10fps.webp` (6 s at 10 fps).
- **Ultra pairs** (wash top, `-SailingClassicShore` bottom): `pair-beach-05m`, `pair-bulkhead-05m`, `pair-dock-05m`.
- **Shore wash lines** (`shore-wash-lines.txt`): all wash runs `on 1`, all classic runs `on 0`. Heights are 0.177 (beach), 0.184 (bulkhead) and 0.095 m (dock), period 2.75 s.

## The four questions

**1. Does the shore foam read as white foam like the whitecaps, or still film or blobs? On the beach it now reads as white foam.**
- The waterline carries broken, bright white lace and streaks, the same white as the whitecap patches offshore. It runs in thin bands along the edge and breaks into scraps behind (`sheet-beach-05m`, `sheet-beach-along`).
- The grey translucent film of rounds 1 and 2 is gone.
- At 20 kn (`sheet-beach-blow`) the foam is a dense white band, still lace-like at its edges. It covers a lot of the near water: heavy, but foam.
- **Exception, the bulkhead lot** (`pair-bulkhead-05m`): there the band along the bank is solid white with large dark blotches, a cow-print look. It reads as blobs, not lace. The classic twin has dark water.

**2. Any straight-sided shapes left? None at the beach or dock.**
- The pale triangles and hard-edged strips of round 2 are gone from all the beach frames.
- In `sheet-beach-blow` frames 0 and 2 there is one soft, blurry grey smudge in the open water. It has rounded edges, not straight ones, and looks like a far-cap sprite or fleck rather than the wash.
- The dock pair matches classic: no shapes at the pilings.

**3. From 40 m, does the shoreline white line change between frames? No.**
- From 40 m and 3 m up there is no visible white line at the shore in any of the four frames, only the sand's edge. The frames look the same.
- At that distance the foam either fades out or is too thin to see.

**4. Any shimmer or crawl in the lace close to the camera? None visible at these frame rates.**
- In the 10 fps sheet and the 8-frame sheets, the lace patches near the camera move and change shape smoothly from frame to frame, with no sparkle and no pattern sliding over the water.
- A sub-0.1 s shimmer can't be judged from 10 fps stills. The full 60 fps clips are on the PC if a closer look is wanted.

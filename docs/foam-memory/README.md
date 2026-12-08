# Foam memory, wind streaks and bubble glow (Dec 18, storm batch 4)

What it does, in plain words: whitecaps used to vanish within about 4 seconds of breaking. Real foam lingers,
drifts downwind and gets combed into long streaks along the wind, and in a real gale (past about 32 knots) the sea
turns white with them. Freshly broken foam also glows turquoise-green from the bubbles just under it. This layer adds
all three.

## How it works

- `FFoamMemory` (`Source/SailingPhysics/Public/FoamMemory.h`, plain C++) is a square map of 1 m cells around the camera:
  256 on Medium, 384 on High, 512 on Ultra (none on Low or with `-SailingClassicWater`, which draws M_Water). Two channels: foam (R) and
  freshness (G). B is reserved for the far wake lanes (cloud list item 10); A is spare.
- It steps at 10 Hz on a worker (rows through `ParallelFor`, background priority), fed by the same cap fold the shader
  uses: the chop's `JCap` x the long trains' Jacobian, folded with `FoldScale` against the solved threshold
  (`AWaterSurface::UpdateFoamMemory`). Boat wakes' foam (`WakeFoamPixels`) feeds it too.
- Motion is a forward splat, so it never makes or loses foam: drift at 3.5% of the wind plus two sets of Langmuir
  convergence lines (spacing clamp(0.4 U, 4, 12) m and 2.7x that) that wander and change strength, so streaks meander
  and join instead of ruling straight lines.
- Life: 20 s up to 25 kn, rising to 40 s from 45 kn. Freshness builds under a breaking cap and fades with an 8 s e-fold.
- Cover target: `TargetCover = max(StreakCover(kn), min(2 x Monahan cap cover, 0.03))`. `StreakCover` is
  smoothstep(26, 32) / (1 + exp(-(kn - 52) / 8)): 0.10 at 35 kn, 0.29 at 45, 0.59 at 55, 0.97 at 80. The gain is set
  analytically from the source's mean and life, with a slow correction (20 s) clamped to 0.25..8.
- Shader (`scripts/make_materials.py`, own blocks `FOAM_MEMORY_READ`, `GALE_O2_*`, `FOAM_MEMORY_DRAW`,
  `BUBBLE_GLOW_CODE`): veins drawn by a quantile cut of the streak pattern, ragged by lace; fades to its mean between
  20 and 80 m from the camera (water-facets rule) and is plain cover below 3%; cross-fades out over the map's outer 15%,
  where the old gale streaks (O2, now continued past 40 kn to the same `StreakCover`) take over. Fresh foam's albedo
  goes toward a bubble colour (`BubbleAlbedo`: 1.6x the body's albedo, floor from its extinction, at most 0.9).
  The `FOAM_SEEN`/`FOAM_PAT` cost branches stay; `memF > 0.03` also opens `FOAM_PAT`.
- Sampler: M_WaterV4 already has 21 textures, so `FoamMemory` is read with `FoamGridSampler` (shared sampler).

## Switches

- `-SailingNoFoamMemory`: the layer off (map rect width 0, state reset).
- `-SailingClassicGaleStreaks`: the old O2 gale streak density (0.35..0.85 over 30..40 kn), no whitening from memory.
- `-SailingNoBubbleGlow`: no turquoise on fresh foam. The glow is part of the layer, so `-SailingNoFoamMemory` removes it too.
- `-SailingFoamMemoryCells=<64..1024>` (measuring): the grid's cells a side, rounded to 8.
- `-SailingFoamMemoryHz=<2..20>` (measuring): the step rate, 10 by default. Offline, 4 Hz gives the same cover and the
  same streaks as 10 Hz (project files `water/foam-memory/step-rate-10hz-top-4hz-bottom.png`) for 40% of the worker time;
  the Mac compares worker time, hitches over 33 ms and the look in the game before the default changes.

`-SailingDebugFoam` and the cover tests (`Whitecaps`, `FarGrain`) do **not** see the memory: they count caps, and the
memory is drawn foam, not cap mask.

## Departures from the brief

- Medium is 256 cells at 1 m (brief: 128 at 2 m): 2 m cells drew streaks as blocks. Ultra is 512 at 1 m (brief 0.5 m):
  0.5 m cost 4x for no visible gain at streak scale.
- Past the chop texture's reach the feed uses the same chop source (wrapped), not a separate far feed.
- The memory is not in the cap mask or in `-SailingDebugFoam` (see above).

## Measured offline (cloud, standalone harness on the real `FWaveDetail` chop, 384 cells)

| wind | target cover | mean foam | mean freshness |
|---|---|---|---|
| 20 kn | 0.022 | 0.022 | 0.05 |
| 25 kn | 0.030 | 0.030 | 0.09 |
| 35 kn | 0.107 | 0.106 | 0.22 |
| 45 kn | 0.294 | 0.301 | 0.40 |
| 55 kn | 0.593 | 0.597 | 0.58 |
| 70 kn | 0.905 | ~0.88 | |

Worker cost for the layer's step on one core (10 Hz): 4.8 ms at 256, 10.7 ms at 384, 19.3 ms at 512 (split across
workers by row in the game). Not measured in Unreal yet: the Mac reports GPU and worker cost on Medium and High with
each switch.

Offline pictures (top down, numpy mirror of the shader, wind up the page): project files
`water/foam-memory/offline-preview-25-35-45-55kn.png` (not in git: images are LFS).

## Calm water

When no cap breaks anywhere (every band's solved threshold is the calm sentinel) and the layer holds no foam, the worker
does not step and nothing is uploaded. When a step leaves the layer empty, the texture is not uploaded and
`FoamMemoryRect.w` is 0, so M_WaterV4 skips the read on that per-frame value, not only outside the layer's square.
A boat's wash in calm water stays the wake grid's and W4's foam grid's.

## Measured on the Mac (Dec 6, head c1ccd3e83 on main b5cb5e93c, alternating runs)

- Main against head, GPU ms: storm High 20.23 vs 20.13, storm Medium 16.09 vs 15.89, slip High 20.81 vs 21.01, slip
  Medium 14.21 vs 14.12: all within noise. Water CPU +0.03-0.09 ms. The switches, 384 cells and 4 Hz: nothing measurable.
- Frame-time tails, High, storm view and the Ocean gale demo: p99 off 24.7 / 23.2, 256 cells 24.5 / 22.7, 384 cells
  24.3 / 23.4 ms; worst frames the same in every run, off included. So High takes 384 at 10 Hz (storm ledger's call).
- Worker step (`Sailing_WaterFoamMemory`, pool threads, not the game thread): 256 cells mean 3.3 ms (storm), 2.4 (slip);
  384 cells mean 6.5-6.7 ms, worst 8.5, about 9 a second.

## Medium fallback

Medium has the least room in the lake storm (0.79 ms spare on the Dec 5 baseline). If the Mac's Medium cost is too high,
in order: step at 4 Hz on Medium, drop Medium to 192 cells (192 m), then fade the memory read out sooner with distance.

## Threads and safety

The step runs rows three apart in parallel; a cell's move and its spread along the wind together stay under 0.95 of a cell
either way, so no two parallel rows write the same row. The cap lattice is built over the grid the step will use
(`FFoamMemory::NextOrigin`), and a band whose threshold is still calm keeps its points calm. `WaitForWorkers` waits for
the step, as for the other water workers.

## Tests

- `SailingSim.Visual.StreakCover`: zero below a gale, the gale rows meet today's density at 32 kn, cover rises all the way to 100 kn (0.97 at 80), foam life 20/30/40 s.
- `SailingSim.Visual.FoamMemory.Motion`: conservation, drift direction and speed.
- `SailingSim.Visual.FoamMemory.Cover`: mean cover within 15% of the target at 20-55 kn, streaks along the wind at 35 kn.
- `SailingSim.Visual.FoamMemory.BubbleColour`: bubble albedo per water body.
- `SailingSim.Visual.FoamMemory.Water`: cell counts by tier and switch; M_WaterV4 has the texture and parameters.

## Tools

- `Tools/FoamMemory/main.cpp`: standalone harness (build line in its header), writes `mem-<kn>.f32`.
- `Tools/FoamMemory/preview.py <dir> <cells> <out.png> <kn>...`: top-down preview.

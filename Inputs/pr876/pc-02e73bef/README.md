# #876 shore wash round 4 at 02e73bef on the PC (Dec 3 2026, 04:51-05:06 local)

**Source:**
- Round 3's worktree, moved to 02e73bef with `git checkout`, keeping its rebuilt assets (45 paths). Incremental build: clean, 0 warnings.
- 85dd5295..02e73bef changes `Tools/envloop/shore-wash/shore_wash.py`. That's the shared HLSL pasted into M_WaterV4 *and* M_Ground and M_ShoreEdge, so **all three materials were rebuilt again**, not only build_water_v4.
- No tests (no Source change). No asset commits.
- Previous round: `../pc-85dd5295/`.

**What was shot** (window capture of the uncooked game only; first frame `rec-first-frame-bulkhead.webp`, the game):
- **Pairs** (wash top, `-SailingClassicShore` bottom), Ultra 1080p: bulkhead-05m, beach-05m, dock-05m, breakwater-05m, slip.
- **`sheet-bulkhead-05m.webp`:** 8 frames 0.35 s apart.
- **`sheet-beach-blow.webp`:** 8 frames 0.45 s apart.
- **`sheet-beach-40m-4k.webp`:** the 40 m view rendered at **native 3840x2160**, 4 frames 0.7 s apart. Each is an **unscaled 1920x540 crop** of the shoreline (x 960-2880, y 780-1320), stacked.
- **`shore-wash-lines.txt`:** the `-SailingDebugShore` line of every run: wash `on 1`, classic `on 0`.

## 1. Bulkhead: a thin lace line, or still blobs? Any dry ground flooded?

**Still blobs, though fewer and broken up.**
- In `pair-bulkhead-05m` the band along the bank is a row of white patches with dark water between them, about a metre wide. It's not a thin lace line along the waterline.
- In `sheet-bulkhead-05m` it comes and goes with the waves: white patches in frames 0-1 and 4-6, almost none in 2-3.
- So it moves now, but each patch is a blob, not lace.

**No dry ground flooded.** The white sits where the classic twin has dark water and the dark wet strip of the bank, not up on the dry sand.

On the beach (`pair-beach-05m`) the shore foam is thin white streaks right on the waterline, and the classic's dark wet strip on the sand is gone: the water meets the sand at a clean line.

## 2. Water short of the bank, or a gap or step at the waterline?

**None seen.**
- On the beach, the bulkhead, the dock, the breakwater and the slip pairs, the water reaches the bank or wall with no dry gap, no visible step and no raised lip.
- In the 4K crops from 40 m the waterline is one continuous edge.

## 3. From 40 m at native resolution, does a line come and go?

**Yes, faintly.**
- Frame 0 shows only the dark waterline.
- Frames 1, 2 and 3 show a thin, broken white line along it, a few pixels high at 4K, with small flecks.
- It's subtle at 4K and would be lost at 1080p (round 3 from 40 m at 1080p showed nothing).

## 4. Shader errors, and frame time at the slip and the beach against classic

**No shader errors:** 0 lines in the three material builds and in the uncooked game's SM6 compile. The 3 "Error" lines there are the engine's UnifiedErrorTest self-test.

**Frame times** (`frame-times.md`): each run's 14 s bench line, Ultra 1920x1080, uncooked.

| Shot | avg ms | p99 ms | GPU ms | game ms | render ms |
|---|---|---|---|---|---|
| beach-05m wash | 13.14 | 18.25 | 8.94 | 12.01 | 13.00 |
| beach-05m classic | 12.95 | 18.08 | 8.95 | 11.93 | 12.81 |
| slip wash | 14.96 | 22.44 | 9.82 | 14.61 | 11.78 |
| slip classic | 14.54 | 21.49 | 9.81 | 14.25 | 11.58 |

- The wash costs **no GPU time measurable here**: 8.94 against 8.95 ms at the beach, 9.82 against 9.81 at the slip.
- The 0.2-0.4 ms avg difference is the CPU side, game and render threads, which vary run to run in uncooked builds. Bulkhead: 16.05 against 14.68 avg with the same GPU, 9.51 against 9.48.

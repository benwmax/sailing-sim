# #876 settled pass: 87d1b86f + main with the Mac's committed materials (PC, Dec 3 2026, 07:48-08:25 local)

**Source:**
- 87d1b86fa "M_WaterV4, M_Ground and M_ShoreEdge rebuilt on the Mac for the settled look (544e62c5)", merged with origin/main 4f07c3bbf as 5d41f4c8, in a fresh worktree.
- **The committed materials as they are:** `git lfs pull` only, nothing rebuilt on the PC. After the pull, 0 paths under Content differ from the commit.
- No pushes.

## Build and tests: clean

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors |
| `SailingSim.Visual` | 132: 129 clean, 3 with warnings, 0 failed (16 min) |
| `SailingSim.Lake` | 20: 19 clean, 1 with a warning, 0 failed |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning, 0 failed |
| Development package | `Windows-pr876-87d1b86f`; its warm-up exited 0 |

## Do the Mac-built materials compile clean for SM6? Yes.

- **Cook and package log:** 0 shader error lines. Counted: "Failed to compile", `error X####`, `LogShaderCompilers: Error`, `LogMaterial: Error`, "Shader compile error".
- **All 10 packaged runs** (6 bench runs, 4 stills): 0 such lines. The engine's UnifiedErrorTest self-test lines aren't counted.

## 4K Ultra bench, wash against `-SailingClassicShore` (20 s each, packaged)

| View | wash fps | classic fps | wash p99 ms | classic p99 ms | wash GPU ms | classic GPU ms |
|---|---|---|---|---|---|---|
| beach-05m | 50.8 | 51.8 | 22.85 | 22.27 | 19.09 | 18.81 |
| bulkhead-05m | 47.7 | 47.1 | 24.47 | 24.62 | 20.35 | 20.55 |
| slip | 44.5 | 46.0 | 27.52 | 25.02 | 21.83 | 21.19 |

- **GPU difference:** +0.28 ms at the beach, -0.20 at the bulkhead, +0.64 at the slip.
- At 4K the wash costs at most about 0.6 ms of GPU, inside one-run noise at the bulkhead.
- At 1080p in rounds 4-6 it was within 0.03 ms.

## Do they look the same as round 6? Yes.

- **`settled-vs-round6-*.webp`:** top is the settled package (1920x1080 Ultra, the game's own screenshot); bottom is round 6, uncooked with the PC-built materials from the same shader text.
- **Bulkhead:** the same net of white threads with denser knots along the bank. No blotches, no straight-sided, herringbone or checker shapes.
- **Beach:** the same thread-and-knot lace along the waterline.
- Only the wave phase differs. The packaged runs shoot at about 8 s (Shore wash clock 3.6-3.8 cycles) and round 6 at 14 s (5.4-5.6 cycles), so the lace is in a different place. The material reads the same.
- `pair-*.webp`: settled wash on top, classic shore below. Shore wash lines: wash `on 1`, classic `on 0`. Height 0.175 (beach) and 0.183 m (bulkhead), period 2.75 s.

`status.txt` is the run's log.

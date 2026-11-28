# #852 isolated: PoolAllocationStrategy 0 (the ini) against 1 (engine default), same package, PC RTX 4090, Nov 28 2026

One package, `Packaged\Windows-8768dacc` (main = the freeze + #852's ini). Default runs use the ini as is (0); the other
runs add `-dpcvars=d3d12.UploadHeap.PoolAllocationStrategy=1`. Two 6 s check runs prove it (`cvar-check.txt`):

    d3d12.UploadHeap.PoolAllocationStrategy = "0"      LastSetBy: SystemSettingsIni
    d3d12.UploadHeap.PoolAllocationStrategy = "1"      LastSetBy: DeviceProfile

Bench: `bench-visual-win.ps1 -Tiers Ultra -ResX 3840 -ResY 2160 -Extra '-SailingScreenPct=100'` (render_pct 100),
the five views, 3 rounds: ini0 then dp1, dp1 then ini0, ini0 then dp1 (14:47 to 15:01 local). Bean's Saved held aside
and restored (7B5CA7BE). Per-round CSVs and bench.json in `r<round>-<ini0|dp1>/`; means in `summary.json`.

## fps (ini0 - dp1 = what #852 costs)

| View | ini0 r1, r2, r3 | dp1 r1, r2, r3 | mean delta | per-round deltas |
|---|---|---|---|---|
| beat15 | 46.6, 47.3, 45.6 | 47.2, 47.2, 48.1 | **-1.0** | -0.6, +0.1, -2.5 |
| storm | 42.9, 43.7, 43.0 | 43.2, 43.1, 43.3 | **0.0** | -0.3, +0.6, -0.3 |
| coast-day | 44.8, 46.1, 45.8 | 45.9, 46.1, 46.6 | **-0.6** | -1.1, 0.0, -0.8 |
| coast-night | 44.3, 45.2, 45.3 | 44.9, 45.3, 45.3 | **-0.2** | -0.6, -0.1, 0.0 |
| helm-eye | 50.5, 51.2, 51.0 | 51.1, 51.2, 51.2 | **-0.3** | -0.6, 0.0, -0.2 |

All five: **-0.4 fps** (about 1%).

## Threads and GPU (3-round means, ini0 / dp1, ms)

| View | GPU | base | lumen | water | clouds+fog | post | other | game | render | p99 |
|---|---|---|---|---|---|---|---|---|---|---|
| beat15 | 16.57 / 16.20 | 4.85 / 4.79 | 1.03 / 1.13 | 1.58 / 1.56 | 4.29 / 3.92 | 2.91 / 2.76 | 1.90 / 2.02 | 14.70 / 13.64 | 21.46 / 21.04 | 25.3 / 24.7 |
| storm | 17.23 / 17.41 | 5.10 / 5.19 | 1.07 / 1.04 | 1.69 / 1.66 | 5.63 / 5.64 | 2.68 / 2.74 | 1.05 / 1.12 | 15.55 / 15.12 | 23.15 / 23.14 | 29.2 / 29.5 |
| coast-day | 17.40 / 17.53 | 5.90 / 5.92 | 1.87 / 2.21 | 1.62 / 1.57 | 4.08 / 3.88 | 2.56 / 2.55 | 1.35 / 1.39 | 14.88 / 14.09 | 21.91 / 21.63 | 25.9 / 24.6 |
| coast-night | 18.78 / 18.44 | 7.63 / 7.37 | 2.25 / 2.27 | 1.45 / 1.41 | 3.71 / 3.68 | 2.56 / 2.52 | 1.17 / 1.17 | 13.50 / 13.07 | 22.25 / 22.13 | 25.2 / 25.5 |
| helm-eye | 15.70 / 15.74 | 4.95 / 5.11 | 2.29 / 2.29 | 0.84 / 0.87 | 3.20 / 3.11 | 2.41 / 2.36 | 1.99 / 2.00 | 12.59 / 11.98 | 19.66 / 19.54 | 24.4 / 24.0 |

## Reading

- At 4K Ultra the frame is render-thread bound (19.5-23 ms) and #852 costs **0 to 1 fps, -0.4 on average**: inside
  the round-to-round spread on every view but beat15 (one round of -2.5).
- **GPU slices: no change** beyond noise (every slice within 0.4 ms, signs mixed).
- The one consistent sign is the **game thread: 0.4 to 1.1 ms longer with strategy 0 on all five views** (mean +0.7 ms).
  It is off the critical path at 4K, so it barely shows in fps; at 1080p, where the game thread matters more, it is
  the likely source of the first pass's 1-2 fps.
- So: #852 changes no GPU cost and at most about 1 fps at 4K; a small game-thread cost is real enough to note.

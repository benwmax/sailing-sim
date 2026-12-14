# Packaged DX12 water renderer lookup · December 14, 2026

## Why this Windows test was still needed

Before running, I fetched origin and checked the current [coordination board](https://github.com/benwmax/sailing-sim/blob/a5e59fec9/docs/coordination/WORKBOARD.md), the [Mac presentation handoff](https://github.com/benwmax/sailing-sim/pull/945) and [Claude's recovered-frame review](https://github.com/benwmax/sailing-sim/blob/c48067429/docs/water-improvements/handoffs/2026-12-14-claude-w01-02-manual-chase.md). The Mac presentation test and manual reviews used CPU water and address engine or display stalls. The earlier Mac GPU patch comparison used fixed-step captures. A recheck during these runs found [coordination update 403e04b6d](https://github.com/benwmax/sailing-sim/blob/403e04b6d/docs/coordination/WORKBOARD.md). Its Mac CPU-water A/B removed the localized smear by setting motion blur to zero in a grounding scene. That result identifies a contribution from motion blur and leaves the source of the Mac water velocities open. That run had no GPU hull-patch lookup to count. The fetched work left W01-03's Windows packaged lookup frequency open. The present run extends the [isolated editor lookup test](../pc-715676/renderer-lookup.md) to the candidate's packaged DX12 game.

## Conditions

Win64 Development, UE 5.8.4 CL 58902052, Windows build 26100, i9-9900K, RTX 4090 driver 621.47, D3D12 SM6 and 3840 × 2160 at 100%. Game source `6fcd2ea1f`, parent baseline `cb0971d3e`. The assessment input commit was `bc07b3818`. The candidate predates `e72fa9165` (GPU spray). The source overlay, executable and cooked package copy are isolated at `D:\dev\water-packaged-lookup`.

Each run uses real-time game clocks, no in-window recording, and the usual J/22 chase camera on Lake Ray Hubbard. After eight seconds, three cycles each cover four seconds of steady pursuit, rotation, rapid reversals, zoom with rotation, and chase/helm cuts. The camera sequence uses shipped pawn handlers with scripted input; it bypasses the usual benchmark look-input rejection. Each run requests 24 cuts. Demo steering responds to shallow water near sim time 60 s. Per-cycle counts retain those final-cycle effects. Conditions are a scripted workload on one PC. Actual rates can change with scheduling, scene and player inputs.

The wrapper observes the original optional result from the lookup within `FScene::UpdatePrimitiveTransformInternal<UPrimitiveComponent>`. Match it on game frame to the tracked patch move. The denominator is the number of renderer lookups on moves with a submitted override. Eligible moves without an observed call are tracked separately. The 8 m camera-jump guard deliberately skips the override. Empty results on those moves are recorded separately. An eligible miss measures a renderer condition known to produce smears in the controlled editor comparison. Estimating visible hitch frequency requires synchronized footage at the same workload. [Diagnostic method](method.md) · [Run manifest](runs.csv) · [Per-frame traces](trace/)

## Measured rates

Three ordinary runs per tier. Counts are empty / submitted lookups, pooled over runs within a tier.

| Camera phase | 4K High | 4K Ultra |
|---|---:|---:|
| Steady | 205/232 (88.4%) | 202/232 (87.1%) |
| Rotation | 110/226 (48.7%) | 61/221 (27.6%) |
| Reversals | 2/241 (0.8%) | 3/231 (1.3%) |
| Zoom with rotation | 73/189 (38.6%) | 60/178 (33.7%) |
| Cuts phase | 150/173 (86.7%) | 145/169 (85.8%) |
| **All phases** | 540/1,061 (50.9%) | 471/1,031 (45.7%) |

Ordinary-run misses per measured second were High 3.00, Ultra 2.62. Across individual ordinary runs the totals were H1 154/348 (44.3%), H2 191/355 (53.8%), H3 195/358 (54.5%), U1 152/346 (43.9%), U2 156/343 (45.5%), U3 163/342 (47.7%). [Per-run counts](by-run.csv) · [Per-cycle counts](by-cycle.csv)

**Patch moves and the switch.** The ordinary runs produced 673/980 (68.7%) misses on patch-only moves and 338/1,112 (30.4%) when a ring also moved. Of 1,011 misses, 1,011 had the referenced simulation flag off immediately before the lookup. The pinned controls returned 0/699 (0.0%) misses on submitted transforms across both tiers. Pinning is diagnostic and has global side effects. Use these controls for the lookup outcome. They change the switch and the timing workload.

**The preceding water tick matters.** Among eligible lookups with a previous trace row, the miss rate following a water tick without a ring move was 994/997 (99.7%), versus 15/1,093 (1.4%) following a ring move. Rapid reversals kept rings moving on successive ticks much more often than steady chase. This is consistent with the ring path keeping the global simulation switch enabled across frames. Camera phase changes this exposure and the rendering workload. [Ring context](ring-context.csv)

**Cuts.** The cuts phase includes the intervals between cuts. In the windows within two game frames of each cut command, the ordinary runs had 54/61 (88.5%) eligible misses. The water guard triggered on 150 frames. On those guarded frames, 9 patch updates reached the renderer, with 9 empty results. Those were expected because the patch override was skipped. They are excluded from the eligible rates. [Cut windows](cut-windows.csv)

The ordinary packaged runs measured 1,011/2,092 (48.3%) overall. This supplies the packaged evidence left open by the editor experiment. The Mac CPU-water presentation question remains independent. Use the same per-lookup acceptance test on any future patch fix, with cuts and normal switch ownership in the comparison.

The hook adds a function call and in-memory bookkeeping around the lookup, which can affect scheduling. The trace records engine frame timing and game state. Display pacing and visual incidence require separate evidence. The benchmark exposure also differs by quality tier and camera motion, so the rates describe this workload rather than a platform-wide probability.

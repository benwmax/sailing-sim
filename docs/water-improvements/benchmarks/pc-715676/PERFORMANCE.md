# Real-time performance · Windows Development

All timings in ms unless stated. D3D12, 3840 × 2160 window, ordinary chase, fixed scenario inputs, 5 s warm-up followed by 12 s measured, seed 7, traffic 0, no recording, fixed-step flags, path camera or film boost. The game saves its normal screenshot after measurement. Separate launches, five rounds A/D/E, E/D/A alternating, no GPU slices in these rounds. A CPU mode 3, D GPU, E GPU + experimental patch. No other benchmark or analysis job scheduled in parallel with the five rounds. Foreground fraction 1.0. Sail handling is unchanged. Variable timestep means these are matched scenarios with slightly different endpoints.

[All runs](performance.csv) · [medians](medians.csv) · [within-round differences](deltas.csv) · [original summaries](timing/bench.json) · [individual frame files](timing/). Use the game-reported p99. Additional dt, thread and GPU percentiles use trace t in (5,17] seconds. Slow columns are the median corresponding counter on the slowest 1% of frame intervals. Counters overlap and can be delayed. Their sum is not frame time.

| Tier | Mode | FPS | p99 | p99.9 | Game | Render | Total GPU | Water CPU | UpdateDetail |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| High | A | 73.8 | 17.98 | 19.77 | 10.18 | 13.55 | 12.56 | 2.312 | 0.635 |
| | D | 73.6 | 17.33 | 18.87 | 9.12 | 13.58 | 12.86 | 1.866 | 0.536 |
| | E | 72.9 | 17.48 | 18.51 | 9.70 | 13.71 | 12.93 | 1.909 | 0.536 |
| Ultra | A | 46.7 | 25.13 | 26.23 | 10.86 | 21.38 | 20.87 | 2.999 | 1.304 |
| | D | 46.0 | 25.25 | 26.05 | 9.91 | 21.75 | 21.20 | 2.500 | 1.107 |
| | E | 46.0 | 25.02 | 26.27 | 9.95 | 21.72 | 21.18 | 2.531 | 1.140 |

GPU water saved game-thread water time in this lake test. Median paired D−A water CPU was −0.477 High and −0.487 Ultra. For total GPU the paired medians were +0.30 and −0.09, while differences of group medians were +0.30 and +0.33. The sign at Ultra is unstable. No persuasive throughput gain. Keep the 66.3 FPS High D outlier (round 3, p99 22.83) and first Ultra A (43.5 FPS, 29.22) in the dataset. Individual runs remain noisy. High's governor changed scale around startup. All main runs ended at 100%. The additional rerun series locked scale to 100% and gave High 68.2/68.8/62.0 FPS and Ultra 46.8/46.3/47.2. Do not call a sub-ms difference a win.

**Tails during scripted chase.** One separate live drive at full scale per mode. A/D/E p99 High 20.83/18.90/20.57, Ultra 28.79/27.35/28.27. Ultra A peak 49.03. On the slowest 1% of High A frames the game/render/GPU counters were 18.11/22.65/13.41 versus 10.59/33.88/33.71 on Ultra A. Investigate CPU scheduling on High and GPU scene work on Ultra. Counters alone cannot assign a stall to water. A 40 FPS cap held p99 at 25.01 on both tiers, but High ended at 82%. Test presentation intervals and input latency before recommending a cap.

**GPU profiles.** Separate ProfileGPU runs, four reported profiles, 48 skipped frames per run. Water slice A/D/E/F/G High 2.92/2.95/3.01/2.81/2.93 and Ultra 2.70/2.94/2.86/2.80/2.70. F uses CPU wake and G omits hull flow. Use fixedSliceHg for G because sliceHg ended at 90%. The engine's pass grouping does not isolate every compute dispatch or DMA. Do not combine the profile hitch frames with real-time tails.

**Gulf storm.** High adaptive A ended at 82%, D and E at 100%. Discard that trio for cost attribution. Fixed 100% A/D/E gave water CPU 3.55/3.19/3.18, GPU 11.88/12.28/12.35, FPS 80.5/77.9/77.4. Ultra 6.91/5.35/5.22 CPU, 22.11/22.41/22.31 GPU, 44.2/43.6/43.8 FPS. One run each and substantial between-launch variation. These samples do not resolve the Mac High CPU increase.

## Transfer probes

[Measurements](transfers.csv) and [source of additional counters](PROBES.md). Separate instrumented passes at fixed 100%. PCUp on the next water tick reports the previous tick. Trim window boundaries by a few frames, using ordered water ticks and matching trace counts. Decimal MB. Count game-thread submission payloads through WaterSurface's five UpdateTextureRegions sites, including per-mip calls. Scope includes packing and copy where done inline, allocation and enqueue, excluding worker packing, render consumption and actual GPU bandwidth. The stock gt.water_uploads scope wraps UpdateDetail only. These scopes overlap. Never add them.

| Tier | Mode | MB/frame | Calls/frame | Mean submit | p99 submit | Readback MB/s | Median age | RT copy |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| High | A | 1.72 | 55.4 | 1.61 | 5.38 | 0 | — | — |
| | D | 0.25 | 0.52 | 0.40 | 4.12 | 30.3 | 36.5 | 0.58 |
| | E | 0.25 | 0.52 | 0.40 | 3.94 | 29.9 | 36.7 | 0.58 |
| Ultra | A | 2.07 | 55.8 | 2.44 | 9.66 | 0 | — | — |
| | D | 0.58 | 0.78 | 1.03 | 8.37 | 16.0 | 65.2 | 0.59 |
| | E | 0.58 | 0.77 | 0.90 | 6.36 | 16.0 | 64.3 | 0.56 |

D returns 1 MiB per ready wake. Median request-to-consumption age three frames, p99 46.3 ms High and 79.6 ms Ultra. At 6.6 kn that median delay corresponds to roughly 12 and 22 cm of travel. This includes queueing, polling and scheduling. RT copy times cover ready Lock, repack and Unlock under the guard. GPU copy duration, lock contention, and age of the underlying solver state are not isolated. F removed readback but raised upload payloads to 0.77/1.10 MB per frame. Prioritize tracing the delayed foam and bow consumers, testing smaller asynchronous regions, and tagging worker readiness and wake age before spending more on interpolation.

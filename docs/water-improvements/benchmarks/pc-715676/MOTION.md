# Motion evidence · Windows · 14 December 2026

**Retain CPU mode 3. Keep GPU water and the patch correction opt-in.** The PC reproduced both faults. With the correction, some patch moves still smear for one frame. A logged override alone cannot certify that a velocity has been corrected.

## Capture contract

Stock Win64 Development from 715676ff3847523d3d78f56904870713e16e7a23, game code 6fcd2ea1f on cb0971d3e, full cook, Unreal 5.8.4 CL 58902052, Windows build 26100, i9-9900K, 64 GB, RTX 4090 24 GB, 621.47, D3D12 SM6. See [arguments](runs.csv) and [validation](../../VALIDATION.md). All 21 matching editor null-RHI tests passed. The pilot and packaged runs logged a handled DoubleFloat.cpp:19 origin precision ensure during startup. Do not consider the project ensure-free.

Each of the fifteen takes used 5 s warm-up, 14 s bench, 12 s recorded, 60 Hz, J/22, lake afternoon breeze, 15 kn, TWA 90°, hour 15, seed 7, no traffic, blur 0.5. No film boost. A CPU mode 3, B held bearing, C CPU mode 0, D GPU mode 3, E D plus SailingCalmHullPatch. Prefixes m, h, u indicate High 960 × 540, High 3840 × 2160 and Ultra 3840 × 2160. ForceRes, 100% reported end scale. Original engine screenshot callback through SailingRecordVideoExact, FFmpeg image2 lossless RGB PNG, one-based filenames normalized to zero-based. No YUV or video decode in measurements. The two extra screenshot messages per frame must be filtered before handing logs to motion_log.py. Retain lines matching `SailingRecordLog: frame [0-9]+ bench `.

720/720 images each. Callback indices and gframes agreed. All water ticks lagged by one. Use the next record's event on the current image. A/C/D/E clocks, camera, rotations and boat agree at logged precision across tiers. B matches clocks and boat. B's camera stays hull-relative. Each orbit reports 221 ring moves, 119 finest. B reports 95 and 48. D/E each report 720 fine ticks and 114 patch moves, E 114 overrides, no cut guards. Of 718 interior images, 113 have a matching patch move and 73 are patch-only.

## Native PNG screen

The supplied motion_log.read_rows and orbit_sharpness.sharpness were used directly with both regions. The protocol loss is 1 minus detail divided by the mean of its neighbors. Each cell below gives foreground / near counts above 25%. See [native metrics](native.csv) for p99 in percent, unnormalized medians and conditional counts. Per-take CSVs such as [he](he.csv) give fractional losses, matched event and zero-based index.

| Device and size | A | B | C | D | E |
|---|---:|---:|---:|---:|---:|
| Mac pilot | 0 / 0 | 0 / — | 103 / 110 | 12 / 99 | 0 / 0 |
| PC 540 High | 0 / 0 | 0 / 0 | 103 / 109 | 10 / 101 | 1 / 4 |
| PC 2160 High | 0 / 0 | 0 / 0 | 9 / 15 | 1 / 79 | 0 / 16 |
| PC 2160 Ultra | 0 / 0 | 0 / 0 | 12 / 29 | 2 / 100 | 0 / 4 |

All 103 foreground C pilot losses coincide with finest moves. D → E patch-only near losses fell 65 → 4, 50 → 16 and 65 → 4 across these PC rows. Median patch-only near loss fell 41.35 → 0.37%, 32.53 → 1.39% and 39.02 → 0.90%. Every E near flag is patch-only. No D or E near flags in the 424 quiet frames per take. Near median detail D → E was 2.229 → 2.288, 1.369 → 1.392 and 1.463 → 1.444. No systematic global softening in these samples.

[Ring 357](m-ring.jpg) · [Patch 123](m-patch.jpg) · [Residual 665](residual.jpg). Pilot E residuals at 167, 611, 665 and 717. The shadow and reflected light below the hull smear in E as in D at 665.

## Why count at two scales

[High 357](contrast.jpg) shows a fine diagonal screen pattern in place of coherent ripples. Native median foreground loss on C finest moves changes sign from +38.1% at 540 to −24.7% at 4K High. The screen rewards that pattern. Retain native results and also read each original with OpenCV grayscale, area-average to 960 × 540, then apply the same strips and threshold. This supplemental test changes spatial bandwidth and grayscale rounding. It cannot establish perceptibility or identify geometry by itself.

| 4K input | A | C | D | E |
|---|---:|---:|---:|---:|
| High, area average | 1 / 1 | 108 / 116 | 24 / 109 | 4 / 23 |
| Ultra, area average | 0 / 0 | 110 / 117 | 22 / 109 | 0 / 4 |

[High A frame 546](h546.jpg) resembles C for one frame. It did not recur in againa. [E 123](h123.jpg) succeeds while [E 216](h216.jpg) fails. High E had 23/73 patch-only near flags, all even indices. Pilot E's four were odd. Do not hard-code a frame parity explanation. [Pooled details and incident indices](pooled.csv) include two more pilot E runs with 12 and 11 near losses and a second 4K High E run with 16. Positions and clocks match despite changing incidents.

The force-on launch test used `-ExecCmds="r.MotionVectorSimulation 1"`. Unreal logged lower-priority SetByCode writes ignored. Both pilot E reruns and the 4K High E run with this diagnostic had zero pooled losses. This is a diagnostic with global side effects and extra warning traffic. Do not ship a permanently forced global switch.

## Velocity and depth

Use buffer[a,c,d,e,z] in runs.csv. Earlier velocity*, depth, vec* and zpass attempts returned color or an invalid view mode and are excluded. ForceDebugViewModes, ShowFlag.VisualizeBuffer and the buffer target produced the usable 372-frame takes. [Buffer screen](buffers.csv) measures the Euclidean deviation of the mean R,G display codes from the neighboring mean. These are quantized visualization values, not velocity in m/s. At 357 the foreground deviation was 11.721 in C versus 0.004 in A. At 123 near the hull it was 5.315 in D versus 0 in E. The separate CPU depth control was 0.044 and 0.040 respectively. E still showed near deviations over one code on patch frames 7, 186, 304 and 327. The separate passes do not certify pixel reprojection on an individual color take.

## W01-02 and W01-03 · a submitted transform can be unavailable

[Per-move probe](snap.csv) on a second diagnostic executable. Sample the global FMotionVectorSimulation::IsEnabled at patch submission, then sample again on the first OnWorldPreSendAllEndOfFrameUpdates callback that frame. Query GetPreviousTransform on the patch and read the console integer. Log on the next tick. The table uses the same 113 interior patch events per take, joined by gframe. Loss here uses the pooled near screen.

| E run | Console reads 1 | Enabled at submission | Transform readable before updates | Losses if readable | Losses if unavailable |
|---|---:|---:|---:|---:|---:|
| sample, 540 High | 113 | 41 | 77 | 0/77 | 21/36 |
| sample4, 2160 High | 113 | 39 | 93 | 0/93 | 7/20 |
| samplepin, 540 High forced on | 113 | 113 | 113 | 0/113 | — |

UE 5.8.4 Engine/Private/Rendering/MotionVectorSimulation.cpp registers a render-thread-safe reference. Core/Private/HAL/ConsoleManager.cpp can defer propagation of the referenced integer to maintain render command order. GetPreviousTransform checks the referenced flag and same-frame key. Renderer/Private/RendererScene.cpp reads it while building primitive updates. WaterSurface.cpp HoldSnapSimulation releases the previous hold after ring placement and the patch may re-enable it later in the same tick. That gives a concrete explanation for a console value of 1 with an unavailable transform. One 540 event even went from enabled at submission to disabled at the probe.

**Confidence high for the association, moderate for the exact cause.** The callback precedes consumption. Some missing values may be ready by lookup, and a threshold can miss changes. Instrumentation, worker timing, screenshot stalls and ignored-write warnings can change the incidence. Do not infer the probe rate in live gameplay. Log component, frame, IsEnabled, lookup success and effective previous matrix at the actual scene update on Mac. Check whether simulation can be acquired before the first affected move and retained across the full interval without touching unrelated primitives. Preserve pre-existing cvar value, priority and other owners on teardown. Compare the same guard, rebase, pause, toggle, camera cut and global-state cases before considering any production change.

One diagnostic process (sample) exceeded the harness shutdown allowance after the game reported its result, FFmpeg confirmed 720/720 with exit 0 and Slate destroyed its window. The harness terminated that process. The samples are complete, but exclude it from teardown conclusions. No stock run needed this intervention.

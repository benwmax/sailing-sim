# Water motion · Mac and Windows evidence

December 14, 2026. The newly assigned Windows validation is still pending in the shared repository. I checked GitHub branch refs, recent pull requests and commits, plus the accessible Mac workspace. The PC's local working tree and thread are outside the accessible Mac context. No new result, matching 4K DirectX 12 capture, or timings for the GPU patch came through those sources.

| Question | Mac evidence | Available Windows evidence |
|---|---|---|
| Does the default ring correction address false motion-vector smear? | On the identical frozen J/22 chase path, mode 0 produced 132 large one-frame foreground blur drops, all on finest-grid moves. Default mode 3 produced zero. Metal, High, 1440×810. | Prior frigate check at 4K High found 56 water / 89 wash outliers with mode 0 versus 1 / 7 with mode 3. Whole-frame outliers stayed at zero. Different crop, metric and boat. Both support retaining mode 3. |
| Does the GPU hull-patch correction resolve its recentering artifact? | GPU J/22 fixed-step orbit, 960×540 High. The near-hull count went from 99 to zero when the opt-in correction was enabled. Each of the 99 coincided with patch movement. Camera and boat poses matched. | Current Windows A/B has yet to be found. Existing PC ring evidence is for default ring motion and cannot validate the GPU patch. |
| What happened during the reported default-water stutter? | Manual live/frozen chase at 1440×810 High. Four marks while sailing, zero frozen. One second before each mark, the largest engine frame intervals were 19.84–22.10 ms after excluding earlier marker-related screenshots. The marker itself took a screenshot and caused the long interval immediately afterward. No continuous clip aligned with the marks. | Current matched live-camera result is unavailable. Earlier PC tests cover the ring-smear mechanism. They do not settle this residual symptom. |

Use the original checked revisions. The Mac captures were based on cb0971d3e plus the diagnostic commits. GitHub main has since moved to e72fa9165 for GPU spray PR #944. Record exact revision and GPU spray setting in the Windows report. Compare each machine's treatment and control within that machine. Use the same take, quality, resolution, metric and monitored region before comparing absolute frequencies or costs across machines.

Keep the default ring correction. Keep the GPU hull-patch correction opt-in pending the matched Windows A/B and pacing checks. Treat the live default-water symptom as an open investigation. The Mac sequence with a screenshot-free marker is on hold at Ben's request.

When the Windows output arrives, record the exact SHA, GPU/driver/RHI and tier/resolution, toggles, camera path, visual outlier counts with frame indices, and independent real-time CPU/GPU/p99 timings. Where a hitch occurred, retain a short clip and a synchronized trace. Compare the Windows patch off/on effect against Mac's 99-to-zero result and state any differences in method or conditions.

Sources:
- Historical Windows ring evidence in docs/frigate-teeth/README.md, commit cb0971d3e.
- Mac GPU comparison in docs/water-improvements/benchmarks/mac-pilot.md, branch codex/water-00.
- Mac fixed camera comparison in docs/water-improvements/handoffs/2026-12-14-mac-chase.md, branch codex/water-mac-chase.
- Mac manual camera comparison in docs/water-improvements/handoffs/2026-12-14-mac-manual-chase-auto.md, branch codex/water-mac-manual-chase.

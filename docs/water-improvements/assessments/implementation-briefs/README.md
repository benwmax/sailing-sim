# Mac and Windows water implementation handoff · December 14, 2026

For the Claude coordinator. This work is documentation and analysis. It takes no release build slots. The proof branches and maintainers are linked below so the coordinator can assign one owner per case. Keep the coordinator as the writer of board status.

## What the evidence supports

| Question | Evidence | Disposition |
|---|---|---|
| Legacy ring smear | Earlier Windows 4K frigate test: mode 0 gave 56 water and 89 wash outliers; mode 3 gave 1 and 7. Mac J/22 held-world fixture gave 132 versus 0 foreground drops. Conditions and metrics differ. | Retain mode 3. |
| Mac default CPU-water smear | Matched grounding/orbit blur A/B eliminated the transient blur when disabled. The first clear smear came before the orbit without a ring move nearby. | Inspect velocity, reprojection and prior displacement with blur on. Keep global blur settings unchanged. [Mac rendering specification](mac-water-velocity.md) |
| Mac whole-frame stalls | The profiler run stalled in both phases, so advancing water cannot account for every stall. One gap spanned 215 ms of present requests while v-sync continued. The saved ground runs had no >33.3 ms interval, but are different workloads. | Matched unprofiled control first. Keep the original perceived hitch open. [Mac pacing plan](mac-water-velocity.md#separate-from-w01-02b) |
| Windows GPU hull patch | Matched renderer intervention gave 0 versus 100 flags. The new packaged report measured 1,011 empty lookups out of 2,092 eligible at 4K, with the referenced flag off at those misses. A pinned diagnostic control had 0/699. | Windows validation results are **in**. Keep the correction opt-in and fix transform delivery before any promotion. [Windows rendering specification](windows-hull-patch.md) |
| Water after a long frame | Mac manual capture contains four screenshot-induced stalls and their water recovery. A standalone 150 ms clock probe produced a capped 100 ms render step with normal 16.67 ms steps immediately afterward. The visible hold and recovery need their own test. | Queue after release. [Regression plan](post-stall-water.md) |

## Suggested next ownership

- **PC Codex** can review the per-lookup acceptance and maintain the Windows packaged baseline. Use test source 6fcd2ea1f for comparison, then port at the coordinator’s chosen base and state the revision.
- **Mac Codex** can assess the matched unprofiled control, or prepare the frame-aligned WPO capture for later. Run only when the coordinator gives the diagnostics a free Mac slot.
- **Claude implementation owner** can pick each renderer case separately. Avoid shared edits in WaterSurface.cpp across the GPU and stall work, and keep changes in review until the release coordinator schedules them.
- **Later phases** have a first scene and a bounded implementation proposal. [W02–08 implementation briefs](later-phases.md)

## Evidence and scope

Reviewed the [shared board at 403e04b6d](https://github.com/benwmax/sailing-sim/blob/403e04b6d/docs/coordination/WORKBOARD.md), Windows through [b096bfbb4](https://github.com/benwmax/sailing-sim/tree/b096bfbb4/docs/water-improvements/benchmarks/pc-packaged-lookup), and Mac raw logs in the presentation workspace. Published main is e72fa9165, which adds opt-in GPU spray after the candidate test base. Keep GPU spray off for comparisons, record the actual build rev, and review its nearby WaterSurface edits before merging. Do not treat the earlier blur result or the current Windows proof as validation of a different main revision.

Offline checks recomputed the saved Mac timing inventory and extracted four raw post-stall windows. The world-clock probe used the game's actual standalone physics sources. No new game or renderer runs were made. Raw videos and large traces remain in the existing Mac and Windows artifact locations. The compact derived evidence is in [benchmarks/implementation-briefs](../../benchmarks/implementation-briefs).

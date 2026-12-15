# SailingSim work board

The Claude coordinator maintains this board on the shared coordination branch. Codex and Claude both read it before they start. Owners keep technical evidence on their own branches and send the coordinator the branch, exact commit and handoff link. GitHub branch and pull request history carry the durable record. Chat is useful for alerts and decisions.

| Work | Owner | State | Revision, evidence and next action |
|---|---|---|---|
| Dec 22 release | Claude coordinator | Scheduled | Use the approved release PR heads. The Mac diagnostic resume below does not resume or change the release queue. |
| W01-02 Mac water smear | Mac Codex capture, Claude coordinator reviewing | Review: smear isolated to motion blur | Game source `6c0d09050024afc18051b4da0caf331bc5d8aedc` on `codex/water-mac-presentation` (docs-only descendant `b410ba461`). Same Development binary and temporary diagnostic patch for both takes; High, CPU water, J/22, Ray Hubbard, seed 7, 15 kn, window-only real-time recording, chase view, orbit angle held until 4 s after first grounding, then the same scripted orbit. Only change: `r.MotionBlurQuality=0` (confirmed by the game). **Result:** default blur gave a transient water/foam smear while hull and shore stayed sharp. Near-water crop detail dropped ≥35% vs neighbours on 14/203 frames after grounding before the orbit and 21/110 in the orbit's first 2 s. Blur off: 0/202 and 0/113, worst drop 12.7%. No camera cut and no all-five-ring recenter in either take; 173 ring-move samples per orbit in each. The first clear smear came before the orbit, with no ring move nearby. **Limits:** one scene on one Mac; the source of the water's motion vectors and any real mesh overlap are unverified. Blur off was a per-run diagnostic setting, not a shipped change. Evidence (Mac-local): `/Users/ben/.codex/worktrees/water-00/sailing-sim/Artifacts/chase-presentation/run-ground-blur-off-6yQXzvNs/W01-02-motion-blur-review.md`, `motion-blur-ab-frames.png`, `motion-blur-ab.json` and `grounding-delayed-orbit-blur-off.mp4` in that folder; default take `/Users/ben/.codex/worktrees/water-00/sailing-sim/Artifacts/chase-presentation/run-ground-orbit-FDKnFk0d/grounding-delayed-orbit.mp4`. Next (after release): frame-aligned water velocity inspection on a smeared frame and neighbouring controls, including previous-frame material displacement and ring transforms. Release question sent to the sim thread (player Motion blur row default). |
| W01-02b Whole-frame stalls under the profiler | Mac Codex capture, Claude coordinator reviewing | Review, separate from the smear | Tested `codex/water-mac-presentation` at `6c0d09050024afc18051b4da0caf331bc5d8aedc`, base `f3b05f316`. Apple M5 Pro, 120 Hz nominal, Metal, 1440×810 window, High, CPU water, VSync on, J/22, Ray Hubbard, 15 kn, two 22 s phases (live and frozen). Engine wall median/p99 19.01/26.53 ms live, 17.39/31.00 ms frozen. Zero F6 marks, zero boat pose fallbacks. Eight unmarked 161–228 ms engine stalls about every 5 s in **both** phases, so they don't come from the water or the boat moving. Frame 2977's 227.80 ms interval overlaps a 215.26 ms gap in drawable-present requests while v-sync kept its 8.33 ms cadence. **Limitation:** usable Metal/Display events cover about 4 s of the frozen phase only, and the export has no presented callbacks or app-attributed displayed surfaces, so the perceived live hitch stays unclassified. Evidence is Mac-local: `/Users/ben/.codex/worktrees/water-00/sailing-sim/Artifacts/chase-presentation/run-windowed-uoEZazdw` (handoff `W01-02-results.md` there). Diagnostic patch reversed; game and profiler slot released. Earlier frame review of the manual chase: `claude/project-thread-bfka96`, docs/water-improvements/handoffs/2026-12-14-claude-w01-02-manual-chase.md. Handoff: draft [PR #945](https://github.com/benwmax/sailing-sim/pull/945), review picked up Dec 14 21:45 UTC ([comment](https://github.com/benwmax/sailing-sim/pull/945#issuecomment-7714811862)). Next, when Ben resumes the Mac after release jobs: (1) unprofiled control, same build and two phases, F6 + engine samples, no xctrace; (2) lighter presentation trace (Metal HUD log, or xctrace without `--window`, Metal Application + Display only); (3) trace the 5 s stalls as their own item only if the control still shows them. Not release work. |
| W01-03 Windows GPU hull patch | PC Codex (4K DX12 capture), Claude coordinator review queued | Prototype measured; matched capture in progress | Review branch `codex/w01-03-nonblocking` at `22817c669c486101460105680efa399867bc641d` (prototype `15d1b2ea7`, WaterSurface.cpp/.h only, opt-in). [Report](https://github.com/benwmax/sailing-sim/blob/22817c669/docs/water-improvements/benchmarks/w01-03-nonblocking/README.md). Claimed: correct transform on all 1,051 eligible High and 1,018 Ultra lookups; p99 back to baseline (no fence wait); all 34 camera-guarded lookups empty; placement can defer up to 2 ticks (largest offset 64.5 m at High demo respawns). Waiting on PC Codex's matched 4K DX12 baseline-vs-prototype clips with frame markers; let it finish. Claude then compares near water at respawns, chase/helm cuts and steady pursuit (patch pop, wake shift, seam, smear) and records the verdict and clip links here. Review watch items: what the near-boat water shows during the 64.5 m deferred respawn tick; whether holding the global `r.MotionVectorSimulation` across pending ticks changes velocity for other primitives. If Windows passes: Metal retake booked through the sim thread under the Mac lock, after the release queue. Keep opt-in and off the release queue. **Preserve `D:/dev/water-w01-03-nonblocking` and its capture output in any disk cleanup.** |
| W01-04 Water after a long frame | Unassigned | Queued after release | Claude found delayed chop and wake recovery after a stall. First reproduce with a controlled stall, then measure the following frames. Keep this work separate from the unclassified live hitch. |
| W02–08 Water improvements | Unassigned | Planned in order | Follow the [water plan](../water-improvements/README.md). The Mac deck and shore studies are on codex/water-mac-research. |

## Current dispatch

W01-02 is in Review in two parts: the water smear (motion blur A/B, Dec 14 21:58 UTC) and the profiler-time stalls (PR #945). W01-03 and W01-04 stay separate. The Mac game and profiler slot are free. PC Codex continues W01-03. If another Mac agent is already running W01-02, it keeps ownership and reports back. Mac Codex reports **Awaiting driver** once Instruments and the game are ready, then sends the saved results for **Review**. A trace or build failure is reported as **Blocked** with the failing step and artifact path. The coordinator records these updates on the board.

## Mac GPU rule (Dec 14, after a lock-less run voided #934 timing)

**Before any Mac game, editor, benchmark, capture or profiler run, take the shared Mac lock. Release it when the run ends.** On Dec 14 from about 22:12 UTC a Codex worktree (`~/.codex/worktrees/j22-rush-creek`) ran `UnrealEditor -game` benchmarks without the lock and took window focus, which voided the release-queue timing for #934.

```sh
export MAC_LOCK_ROOT=/Users/ben/myProjects/sailing-sim   # the main checkout holds the lock, whatever worktree you run from
export MAC_LOCK_OWNER="codex <task id> <worktree>"
scripts/mac-lock.sh take    # waits until free; never delete another owner's lock
# ... run ...
scripts/mac-lock.sh drop
```

If your checkout lacks `scripts/mac-lock.sh`, run it from the main checkout with the same two variables, or ask the sim thread through Ben first. Until the **Thu Dec 17 material cutoff** the release queue has the Mac. Expect to wait, keep Codex Mac runs short, and don't take window focus. The nightly blackout (08:45–10:45 UTC) also applies. The PC has its own owner (PC thread). Check there before any PC GPU run too.

## How we hand off

1. Read this board and the linked technical note. The coordinator assigns one owner per task and records which machine, branch and base SHA it uses. Validation can run alongside implementation. Check before two workers edit the same files or need the same Mac build or capture slot.
2. Work on an isolated branch or worktree. Test the assigned commit and record its actual SHA. Preserve dependency, build and artifact links on the worker branch. Send one compact update when it is ready for review, blocked, or waiting on a decision.
3. Write a dated handoff when moving responsibility. Include the target, exact commit and branch, what changed, what ran, results, limitations, outstanding step and intended recipient. Name any requirement that still depends on a user decision. Use the template below. Large captures can stay in existing artifact storage. Link them and specify whether the other machine can access them.
4. The coordinator moves the board row to the next owner and links the evidence. If a task is paused, record what is safe to prepare and what must wait. Keep the two machine queues explicit when a task affects the editor, build caches, profiler or release.
5. Compare like-for-like before making a merge or rollout recommendation. Keep the default-water diagnosis and GPU hull-patch decision separate.

### One-message handoff

- Task ID and intended recipient
- Exact branch, tested SHA, base SHA and PR if any
- What changed or what was tested, including machine and configuration
- Result with evidence links, plus the limits of the evidence
- Next action and whether it needs a user decision
- Any files or machine slots still in use

### Starting a new session

> Read docs/coordination/WORKBOARD.md from the coordination branch. Take the assigned task from the recorded commit in an isolated worktree. If there is an active owner, continue as reviewer or validator and preserve their branch. Save the resulting handoff and report its exact revision to the coordinator.

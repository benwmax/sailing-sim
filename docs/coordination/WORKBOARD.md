# SailingSim work board

The Claude coordinator maintains this board on the shared coordination branch. Codex and Claude both read it before they start. Owners keep technical evidence on their own branches and send the coordinator the branch, exact commit and handoff link. GitHub branch and pull request history carry the durable record. Chat is useful for alerts and decisions.

| Work | Owner | State | Revision, evidence and next action |
|---|---|---|---|
| Dec 22 release | Claude coordinator | Scheduled | Use the approved release PR heads. The Mac diagnostic resume below does not resume or change the release queue. |
| W01-02 Mac presentation | Mac Codex | Ready to start | Ben resumed this Mac diagnostic on Dec 14. Use `codex/water-mac-presentation` at `6c0d09050` in the isolated diagnostics checkout. Follow [the launch handoff](../water-improvements/handoffs/2026-12-14-mac-chase-presentation.md). Tell Ben when the game and Instruments confirm readiness. Save the live/frozen comparison and send the artifact path and tested SHA to the Claude coordinator. |
| W01-03 Windows GPU hull patch | PC Codex | Windows result pending | Use the documented D/E pair on one Windows revision. Save the 4K DirectX 12 results, settings and clips. Send the branch or pull request to the coordinator. |
| W01-04 Water after a long frame | Unassigned | Queued after release | Claude found delayed chop and wake recovery after a stall. First reproduce with a controlled stall, then measure the following frames. Keep this work separate from the unclassified live hitch. |
| W02–08 Water improvements | Unassigned | Planned in order | Follow the [water plan](../water-improvements/README.md). The Mac deck and shore studies are on codex/water-mac-research. |

## Current dispatch

Mac Codex can start W01-02 from the recorded revision. While it captures, the Claude coordinator owns the shared board and PC Codex continues W01-03. If another Mac agent is already running W01-02, it keeps ownership and reports back. Mac Codex reports **Awaiting driver** once Instruments and the game are ready, then sends the saved results for **Review**. A trace or build failure is reported as **Blocked** with the failing step and artifact path. The coordinator records these updates on the board.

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

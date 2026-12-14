# Session prompts

**Claude implementation**

Read docs/water-improvements/STATUS.md and the latest handoff. Verify HEAD and current open work. Take the next unclaimed implementation task in order. Preserve the control and update the handoff with exact revision, switches and results. Keep evidence separate from hypotheses.

**Codex implementation**

Read CLAUDE.md and the shared water status. Take the assigned task on an isolated branch. Confirm files do not overlap another implementation. Run the smallest discriminating test, then the relevant gates. Record rollback instructions and unresolved issues.

**PC validation**

Use the handed-off SHA in a full Development checkout. Record the GPU, driver, RHI and resolution. Follow docs/water-improvements/VALIDATION.md, starting with A/B/C. Preserve frames before the next run. Return the launch parameters, frame-indexed events, clips, logs and separate real-time timings. No implementation edits.

**Independent review**

Read the phase exit tests before the implementation notes. Review anonymized comparison clips at normal speed and mark suspicious frames. Inspect the diff and timing logs afterward. Write a dated assessment with confidence, regressions and smallest useful next experiment. Avoid editing the candidate.

**Resume or transfer**

Compare HEAD against the handoff and check the working tree, branch and in-flight jobs. Keep uncommitted work intact. State what has been verified, what remains and who owns the next edit. Update STATUS.md and create a dated copy of TEMPLATE.md before handing over.

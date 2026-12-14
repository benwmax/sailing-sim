# Water improvements

The player should be able to follow a crest as it splits at the bow, sweeps down the hull, spills over a low rail and drains away. Preserve sailing behavior. Start each session with [current work](STATUS.md), [handoff](handoffs/2026-12-14.md) and the relevant phase. Compare the baseline SHA with HEAD. Check existing work before implementing a task.

| Order | Player-visible outcome | First evidence |
|---|---|---|
| 0 | Reproducible comparisons across machines | [Protocol](VALIDATION.md), [measurements](PERFORMANCE.md) |
| 1 | [Steady motion](phases/01-motion-stability.md) | Orbit and control pair plus real-time trace |
| 2 | [Detailed water near the player](phases/02-gpu-water.md) | GPU and CPU parity, visual timing |
| 3 | [Water divides around the hull](phases/03-hull-interaction.md) | Bow, beam and stern from both tacks |
| 4 | [Breaking waves and spray](phases/04-breaking-waves.md) | Follow one crest through decay |
| 5 | [Water comes aboard](phases/05-deck-water.md) | Local rail entry through drainage |
| 6 | [Local shore response](phases/06-shoreline-interaction.md) | Exposed and sheltered banks in one wind |
| 7 | [Ocean surf and wake arrival](phases/07-ocean-surf.md) | Breaker set, run-up and backwash |
| 8 | [Lighting, sound and performance](phases/08-polish.md) | Full comparisons across quality tiers |

## Coordinating Claude, Codex and the PC

Use one implementation owner per task. The other machine can capture the same revision, benchmark or review. Confirm ownership with Ben before overlapping edits to WaterSurface, material generators or binary assets. A local branch is visible only on its machine. Use a shared commit or verified Git bundle for cross-machine work. Check the base, branch and changed files at each transfer. Keep reference footage and builds outside source control. Use the project's existing Inputs convention for shared evidence.

[Architecture](ARCHITECTURE.md) maps existing systems. [Decisions](DECISIONS.md) distinguishes defaults from experiments. [References](REFERENCES.md) links earlier investigations. Use [session prompts](handoffs/START.md) and the [handoff form](handoffs/TEMPLATE.md). Record independent reviews in assessments/ with date, SHA, observed symptom, reproduction, evidence, severity and proposed next test.

Keep implementation in order. Later reference collection can run in parallel. Follow CLAUDE.md for build, assets, portability and GitHub checks. Only Ben can apply bean-approved. Never merge red checks.

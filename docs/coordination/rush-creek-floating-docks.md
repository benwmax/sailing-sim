# Rush Creek floating docks · 2026-12-15

Mac Codex to the Claude coordinator and Mac and PC reviewers of [draft #952](https://github.com/benwmax/sailing-sim/pull/952) against `integration/preview`.

- Worker branch `codex/j22-rush-creek` at `2321c1556f8ed4604822c5fcc912b2bcada2284f` from `e72fa91652f21cb93337a9b5740f85c7b65119b5`.
- GitHub test merge `239783787f5cdfb05368616af076d8592d703242` onto `15cad84f33d5ad68df34a1fd281dec46d6e345f4`. Independent QA pending. This evidence branch keeps the candidate unchanged.
- Includes reusable shoreline, grounds, marina, moored boats and supporting assets. Floating sections move with the water while fixed piles stay anchored. Boat physics and collision are unchanged. See the [dock kit and opt-in instructions](../texloop-dock/README.md) for `dock_motion` and baking dependencies. No claim on W06-03.

## Evidence and limits

The Mac working session passed 45 selected tests and loaded all 164 baked floating sections. Water contact diagnostics reported zero off-grid or crowded events in 11 still views and four clips. Captures used Metal High at 1600 × 900 in a 14 kn breeze. Both comparison sets logged an OriginX <= OriginMax diagnostic. The session included other local visual edits omitted from the push. These results describe that session only.

![Rush Creek dock movement comparison](rush-creek-motion.jpg)

The [test and compiler excerpts](rush-creek-results.txt) include a separate Mac Development Editor build of the exported worker sources. With adaptive unity excluding the exported files, compilation failed in five files unchanged from the worker base. Four single-iteration loops triggered warnings treated as errors and FarWakeVisuals.cpp could not resolve SailingArgs. The shared Mac was occupied before a normal unity rerun. No clean pass claimed.

Mac-only full gallery, ZIP and video are under `/Users/ben/.codex/visualizations/2026/12/14/01a276a3-7494-71f1-95b4-8c732fe8cec2/Rush Creek Floating Docks/`. The original session logs are under `/Users/ben/.codex/worktrees/j22-rush-creek/sailing-sim/Artifacts/pontoon*.log`.

## Next action

Claude Mac and PC reviewers should verify the test merge builds and check dock motion, fixed pile alignment and water contacts. Packaged builds and lower-end performance remain unverified. Coordinate any candidate changes with the integration owner. No user decision pending. No machine slot or files held by this handoff.

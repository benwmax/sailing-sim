# 1 · Motion stability

Read [initial findings](../assessments/2026-12-14-motion.md) and [capture protocol](../VALIDATION.md). Keep the default CPU path and optional GPU path separate throughout.

1. **W01-01 — Reproduce.** Use FilmMode and SailingRecordLog with the orbit and fixed-bearing pair. Repeat with the real chase camera, held world in photo mode, a zoom across ring boundaries and a shore-side fixed camera. Log whole-frame hitches separately. Exit with a timestamped symptom or documented non-reproduction on each device.
2. **W01-02 — Isolate.** Compare mode 3 against 0 on CPU. Inspect water velocity, reprojection, ring overlap, hull cut and mip transitions at flagged frames. If only real chase fails, inspect spring arm lag, recentring and camera update order before editing the shader. If only GPU fails, use W01-03.
3. **W01-03 — Patch experiment.** Use the new WaterSurface.cpp diagnostics. Verify the fine grid is active. Compare identical GPU runs with and without -SailingCalmHullPatch. Check patch-only moves, simultaneous ring moves, cuts, pause, rebase, GPU toggle and teardown. Retain the override only if it removes correlated artifacts without new blur or cut history.
4. **W01-04 — Timing.** Inspect pending detail workers, wake age and foam shifts. If foam jumps persist, reproject the previous field in map coordinates before blending with the new one. Clear invalid history on reset. Test slow frames and 40 fps. Avoid tripling uploads.
5. **W01-05 — Decide.** Choose the smallest evidenced fix. Consider shader grid placement and explicit previous displacement only if residual geometry jumps remain. Preserve sharpness and correct wave velocity. Repeat baseline, include 20 s legacy comparison and inspect real-time frame tails. Record rejected alternatives and residuals.

Exit when normal-speed viewing and aligned crops show no reproducible snap-related flash, stepping, edge gap or new ghosting on target hardware. If reproduction fails, record confidence and conditions before moving on.

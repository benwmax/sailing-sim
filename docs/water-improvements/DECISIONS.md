# Decisions and open questions

2026-12-14 — Ben requested all eight phases in sequence, visual benefits first and cross-assistant handoffs. Gameplay changes remain separate proposals. Existing physics is the control.

Codex selected cb0971d3e as the starting point after fetching origin/main. Local main was older. Maintain one integration branch per phase and keep optional root instruction changes isolated for review.

Mode 3 stays the default. GPU water stays opt-in. Leave water velocity output enabled and keep the existing 10 Hz foam memory until evidence supports a change. Test the hull patch independently. A successful synthetic replay says nothing about rendered motion quality.

The 1–2 ms additional High GPU target for everyday scenes is provisional. Ben has not set a new release budget. Use existing gates and compare tails on each device. Audio, camera effects and new art should respect user preferences.

Open questions for evidence include which camera and hardware reproduce residual stutter, which coast data supports material classification, and whether the GPU branch improves perceived motion enough to justify its cost.

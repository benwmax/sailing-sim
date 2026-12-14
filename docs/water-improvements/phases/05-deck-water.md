# 5 · Green water aboard

Start after W04-04. Keep GreenWaterOn and the existing camera and capsize behavior as controls.

- **W05-01** Retain contiguous submerged rail segments per hull with depth and entry velocity. Emit a continuous translucent sheet matching the exterior wave. Distinguish a trickle, sustained lee immersion, bow burial and a beam hit.
- **W05-02** Prototype a small player-only hull-space depth and flow map. Use deck slope, apparent gravity, bounded substeps, simple cabin, cockpit, mast and coaming masks, low edges and drains. Track added, retained and drained volume. Avoid negative depth and clear on reset. Keep the current film for fallback.
- **W05-03** Split streams, splash on obstacles, stream off edges and retain wet patches, puddles and drips. Tie lens droplets to visibility settings. Do not feed deck mass, controls or camera impulse back into physics.
- **W05-04** Compare J/22 dry at 20 degrees and immersed at 40 degrees in flat test conditions, mirrored heel, bow-down entry, knockdown recovery and twin hulls. Check helm, deck and chase views.

Exit with localized entry, believable drainage direction, dry cabin, no permanently growing puddle or double water at capsize and identical sailing telemetry.

# 2 · GPU water

Start after W01-05. Existing controls are in docs/gpu-water. Retain CPU fallback.

- **W02-01** Compare CPU, GPU detail with CPU wake, GPU wake without hull flow and complete GPU water. Use fixed seed, wake turns, calm ripples, rain, storm, hurricane, pause and time jumps. Check shader readback against the reference and log supported tiers.
- **W02-02** Time-stamp bow curl and foam inputs from PollGpuWakeReadback. Quantify age in frames and meters. Prefer local prediction or a small asynchronous sample over a blocking copy. Check CPU cap solves and uploads before moving work.
- **W02-03** Verify HullFlow layout and overlap as camera zooms. Include J/22, twin hull and excluded frigate. Check foam continuity across the sponge and geometry boundary. Run five interleaved pairs per device.

Exit with visual parity, no new stutter, water gate results and an explicit tier-by-tier decision on defaults. Retain switches for unsupported hardware.

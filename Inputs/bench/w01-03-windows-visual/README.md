# W01-03 Windows visual review clips

These excerpts accompany the [Windows report and exact frame markers](https://github.com/benwmax/sailing-sim/tree/codex/w01-03-windows-visual/docs/water-improvements/benchmarks/w01-03-windows-visual). Source takes use packaged 4K DirectX 12 and real-time simulation at 100% render scale. The excerpts are lowered in resolution and slowed 2× for review. The frame IDs stamped by the game remain visible. Gameplay clocks vary between launches. Use the frame plates and CSV for exact frame alignment.

Comparison MP4s show the ordinary GPU correction on the left and the polling prototype on the right. Prefix H is High and U is Ultra. The two *ring-residual* excerpts show the prototype only.

| Case | High | Ultra |
|---|---|---|
| Demo respawn | [High respawn](H-respawn.mp4) | [Ultra respawn](U-respawn.mp4) |
| Steady pursuit | [High steady](H-steady.mp4) | [Ultra steady](U-steady.mp4) |
| Rotation | [High rotation](H-rotation.mp4) | [Ultra rotation](U-rotation.mp4) |
| Rapid reversal | [High reversal](H-reversal.mp4) | [Ultra reversal](U-reversal.mp4) |
| Zoom | [High zoom](H-zoom.mp4) | [Ultra zoom](U-zoom.mp4) |
| Helm-to-chase cut | [High cut](H-cut.mp4) | [Ultra cut](U-cut.mp4) |
| Highest scored ordinary deferral in each tier | [High deferral](H-defer-screen.mp4) | [Ultra deferral](U-defer-screen.mp4) |
| Visible residual on a deferred ring-move tick | [High frame 3275](H-ring-residual.mp4) | [Ultra frame 2620](U-ring-residual.mp4) |

The full original window recordings and their exact presentation timestamps remain in `D:\dev\water-w01-03-visual` on the test PC. This branch contains the compact cross-platform review excerpts.

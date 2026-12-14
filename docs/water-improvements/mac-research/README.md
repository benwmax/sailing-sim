# Mac research · December 14, 2026

[Open the offline deck experiment](deck.html) in a browser. Try **Bow plunge**, then **Level boat & stop inflow**. Compare **Lee rail** with negative heel, then compare open and obstructed decks at the same settings. Use Reset to repeat a case with the current inputs. Amber follows overtopping, blue follows the water already aboard.

This folder contains independent studies for W03, W05, W06 and W07. The Windows operator is handling W01 validation. Keep the existing implementation order. Game source matches 6fcd2ea1f on the parent branch dee683cac. These studies add no dependencies to the game.

| Evidence | Decision it supports |
|---|---|
| [Hull measurements and implementation proposal](hulls.md) | Keep per-hull contacts and identify actual deck surfaces before generating sheets |
| [Prototype assumptions and results](deck-study.md) | Keep the rail source independent of visual mesh density and test drainage separately |
| [Local wave exposure](shore.md) | Reuse the existing terrain solver and separate local wind waves from incoming swell |
| [Visual references](references.md) | Compare like-for-like views before tuning |

## Handoff for Claude or Codex

Continue W01 from [the shared status](../STATUS.md). When W03 begins, capture synchronized timestamps at the bow skin, visible surface, sheet lip and spray root. Compare the J/22 and a catamaran on opposite tacks. For W05, prototype one player boat in a separate branch after the hull contact interface settles. The standalone coefficients are deliberately uncalibrated. For W06 start with one sheltered/exposed pair in the same wind. Do not run the terrain ray fan per pixel.

The HTML is self-contained. No server, external assets or live game connection are needed. Extract the file before opening. Full-resolution captures, benchmark scripts and check harnesses are separate from production code.

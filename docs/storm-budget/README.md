# Storm frame budget ledger

Kept by the storm sky thread from batch 1 (the storm plan's "What I would watch": stop adding to High when 0.3 ms is
left, and give the rest Ultra-only versions). One row per storm batch, in the Mac's material slot order. **Budget** is the
milliseconds under the gate floor's frame time on the baseline (High 45 fps = 22.22 ms, Medium 60 fps = 16.67 ms);
**spent** is what each batch measured on the storm reference set (`scripts/storm_reference.py compare <before> <after>`,
`docs/storm-reference/`); **left** is what remains. Estimates are marked as such until the Mac measures them.

## Baseline (main, Mac, Dec 5 2026: the Mac's storm reference stills)

| View | Medium fps | Medium spare | High fps | High spare |
|---|---|---|---|---|
| Lake storm (under-deck, the gate's storm view) | 63 | 0.79 ms | 48 | 1.39 ms |
| Gulf gale | 83 | 4.62 ms | 59 | 5.27 ms |

**The lake storm on Medium is the tighter one (0.79 ms), not High.** The plan assumed High was (about 1 ms spare). Medium
runs every lake batch too, so the 0.3 ms stop line will be reached on Medium first: a batch that adds more than about
0.1 ms there should come with a Medium-light setting (fewer scud cards, fewer rain layers) before anything is cut.

## Ledger (lake storm view; Gulf gale has ample room)

| Slot | Batch | Medium spent | Medium left | High spent | High left | Status |
|---|---|---|---|---|---|---|
| Dec 5 | Baseline | | 0.79 | | 1.39 | measured (Mac) |
| Mon Dec 7 | 1. Sky churn, textured underside, scud cards (12 / 24 / 40), no deck sun | est. 0.1-0.25 | est. 0.54-0.69 | est. 0.1-0.3 | est. 1.09-1.29 | written, Mac check asked |
| Tue Dec 8 | 2. Rain in layers | est. 0.2-0.4 (gross; it replaces the two rain cylinders) | | | | |
| Wed Dec 9 | 3. Shore plants, blown leaves, wet world | est. 0.08-0.23 | | | | |
| Thu Dec 10 | 4. Foam that remembers, streaks, bubble glow | est. 0.13-0.28 | | | | |
| Sat Dec 12 | 6. Smoking sea, slam bursts, boat in the storm (ocean) | ocean only | | | | |
| Sun Dec 13 | 7. Waterspouts, ocean grade (ocean) | ocean only | | | | |

Removing the hard sun from under the deck (batch 1) may give a little back: the sun's shadow pass still runs (the light
stays on for the sky), only its direct light on the scene goes.

## Rules

- Measure each batch on the reference set's eight views on Medium and High (and Ultra on the PC) against the set taken just
  before it on the same machine (the PC's numbers drift 2-3 fps within a day: compare back to back).
- When a tier has 0.3 ms left on the lake storm view, later batches go to Ultra only on that tier, or come with a lighter
  setting for it.
- The gate floors decide; this ledger only says where the room went.

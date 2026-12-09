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
| Mon Dec 7 | 1. Sky churn, textured underside (Ultra only), scud cards (8 / 24 / 40), no deck sun | about 0 (+0.03) | 0.79 | about 0 (+0.01) | about 0.5 by the gate's fps (main 46.2) | measured (Mac, Dec 5, variants, see below) |
| Tue Dec 8 | 2. Rain in layers | est. 0.2-0.4 (gross; it replaces the two rain cylinders) | | | | |
| Wed Dec 9 | 3. Shore plants, blown leaves, wet world | est. 0.08-0.23 | | | | |
| Thu Dec 10 | 4. Foam that remembers, streaks, bubble glow | est. 0.13-0.28 | | | | |
| Sat Dec 12 | 6. Smoking sea, slam bursts, boat in the storm (ocean) | ocean only | | | | |
| Sun Dec 13 | 7. Waterspouts, ocean grade (ocean) | ocean only | | | | |

Batch 1, measured (Mac, Dec 5, materials db8674ab6, same build with and without `-SailingNoChurn -SailingNoScud
-SailingClassicDeckSun`): every view within 0.5 ms; Medium shelf-arriving -0.32, under-deck +0.05, gulf-gale-air -0.07;
High +0.22 or less; Ultra under-deck +0.52. The textured underside alone, Medium: shelf-arriving 62.7 -> 60.3 fps (+0.63
ms), under-deck 62.5 -> 63.0 (noise). So it is High and Ultra only (`CloudUnderside`; `-SailingUnderside=1` puts it back
on Medium). The clouds gate passed (storm High 44.9 back to back vs main's 45.9: flapping; storm Medium 61.0). Medium
lake-gale 57.4, shore-trees 57.8 and night-strike 58.0 fps sat under 60 in the reference set; whether main does too is
being measured.

Same session against main (Mac, Dec 5, a427481): Medium storm 62.2 vs 62.3 fps (no cost), High 46.2 vs 45.2 (+0.43 ms
GPU, head at the 45 floor). Each switch alone was 0.1 ms or less; main's M_CloudLayers and M_CloudCache swapped into the
head gave the 0.4 ms back, so the cost was code compiled into the march even when switched off. Fix: compiled variants
(docs/sky-churn/ section 2), Medium and High on `M_CloudLayers_Churn`, the underside Ultra only. Variant costs (Mac,
Dec 5, 1d0d80788, storm view, mean GPU ms of three alternating runs): High main 20.77, default 20.78 (+0.01; median
+0.13), plain 20.67, full 21.16 (+0.39); Medium main 15.85, default 15.88 (+0.03), plain 15.84, full 16.16 (+0.31).
Scud v4 on High: 21.20 vs 21.19 ms without. Batch 1 now costs about 0 on Medium and High.

Removing the hard sun from under the deck (batch 1) may give a little back: the sun's shadow pass still runs (the light
stays on for the sky), only its direct light on the scene goes.

## Dec 9: the textured underside on Medium and High, dock puddles on High

Bean's card (Dec 9, storm budget): the textured underside to Medium and High under a storm deck and dock puddles to
High, each tier only with 2 fps over its floor. The room quoted on the card (lake storm High 48.0, Medium 66.2; slip High
46.3, main beee62fde) was `bench-mac.sh` on the default camera, not the gate's views: on the gate's lake storm view main
reads about 46 on High (45.9 and 46.3 in two Mac sessions on Dec 9; 45.9 on Dec 5) and 63.1-63.5 on Medium. So High
reverted (underside and puddles stay Ultra only; head on High's shelf-arriving view also cost 1.27-1.41 ms). Medium passed
on cost (gate storm head 62.9, 62.7 and 62.6; shelf with the front held at four weather times, worst +0.24 ms) but not on
look, so the change did not merge for Dec 18 and the underside moves to Jan 15 as a rework on every tier (PR #923 parked).
The look (Mac, Dec 9, photo mode held 2 m up, rain, drops and curtains off): under the deck (WT 200, inside the rain) and
under the shelf ahead of the rain (WT 160 and 170, facing the deck, pitch 40 and 60), Medium and Ultra, underside on
against off is an even darkening of the deck, about 1% as built, 5-6% with eat and tone forced to 4 times, and the same
forced at 3 stops more exposure (`-SailingEV=-5`, deck luma 140): no bands or lumps in any frame (mean difference under 5.5
of 255). Leads for the rework: the billow under the base is read at the march footprint's mip, which may average the
2 km tile to its mean (then `gap` is nearly even); the pale half of the tone is clamped by `saturate(AO * underTone)`; the
block also runs in the shadow rays. A tier keeps the underside only if
the head is still 2 fps over its floor on the lake storm and shelf-arriving views (High 47, Medium 62); fair weather must
stay within noise of main (the sky keeps the churn-only variant there). Puddles stay on High unless High misses even with
the underside off. Measured prices on this head (Mac, main against head, alternating, 3 rounds or 5 if a config swings by
0.4 ms; each item off against on in the head with `-SailingUnderside=0` and `-SailingPuddles=0`): the numbers
above.

## Rules

- Measure each batch on the reference set's eight views on Medium and High (and Ultra on the PC) against the set taken just
  before it on the same machine (the PC's numbers drift 2-3 fps within a day: compare back to back).
- When a tier has 0.3 ms left on the lake storm view, later batches go to Ultra only on that tier, or come with a lighter
  setting for it.
- The gate floors decide; this ledger only says where the room went.

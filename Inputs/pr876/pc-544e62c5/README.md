# #876 shore wash round 6 at 544e62c5 (WATER_LAP) on the PC (Dec 3 2026, 06:36-06:46 local)

**Source:**
- Round 5's worktree, moved to 544e62c5 with `git checkout`, keeping its rebuilt assets (45 paths). Incremental build: clean.
- All three materials rebuilt: **0 SM6 error lines** each, and none in the uncooked game's compile (the 3 "Error" lines are the engine's self-test).
- No tests. No asset commits. No push.
- Previous round: `../pc-cf2c6d5c/`.

**What was shot** (Ultra, window capture of the uncooked game only; first frame `rec-first-frame-bulkhead.webp`, the game):
- **Pairs** (wash top, `-SailingClassicShore` bottom): `pair-bulkhead-05m`, `pair-beach-05m`, `pair-dock-05m`.
- **Sheets:** `sheet-bulkhead-05m` and `sheet-beach-along` (8 frames 0.35 s apart), `sheet-beach-blow` (8 frames 0.45 s apart).
- **Shore wash lines:** wash `on 1`, classic `on 0`.

## 1. Bulkhead: a net of white threads with denser knots, or still blotches? Straight-sided, herringbone or checker patterns?

**Now a net of white threads with denser knots, like the cap foam's lace.**
- `pair-bulkhead-05m`: the band along the bank is a mesh of thin white threads joining small denser knots, over dark water. It's the same lace look as the whitecap patch out on the water, not the blotches of rounds 4-5.
- `sheet-bulkhead-05m`: the net thickens and thins with each wave (fuller in frames 0, 4-6) and drifts.
- **No straight-sided shapes, herringbone or checker patterns** along the sandbags or the concrete wall on the right, in the pair or any of the 8 frames.

## 2. Beach at 12 kn from 5 m and along: white foam at the waterline, or too thin?

**Still reads as white foam, and more clearly than round 5.**
- `pair-beach-05m`: a continuous lace of white threads and knots runs along the whole waterline, a little wider than round 5's streaks.
- `sheet-beach-along`: a white lace band hugs the bank in every frame and thickens as each wave arrives (frames 0, 2, 4, 6).
- Not too thin from either distance.

## 3. Blow at 20 kn: still a foam band?

**Yes.** `sheet-beach-blow` shows a heavy white band along the edge in every frame. It's now made of the same thread-and-knot lace, with denser patches where the waves break, rather than the solid patches of round 5.

## 4. Shimmer or crawl in the lace in the motion sheets?

**None visible.**
- At 0.35 and 0.45 s per frame, the lace keeps its threads and knots from frame to frame and moves with the water. No sparkle, and no pattern sliding across the surface while the water stands still.
- A sub-0.1 s shimmer can't be ruled out from these intervals. The 60 fps clips are on the PC.

**Dock** (`pair-dock-05m`): matches the classic twin. No shapes at the pilings.

## GPU ms (`frame-times.md`, each run's 14 s bench line, Ultra 1080p uncooked)

| Shot | wash | classic |
|---|---|---|
| bulkhead-05m | 9.43 | 9.42 |
| beach-05m | 8.93 | 8.96 |
| dock-05m | 9.50 | 9.47 |

**No measurable GPU cost.**

# #876 shore wash round 5 at cf2c6d5c on the PC (Dec 3 2026, 05:46-05:54 local)

**Source:**
- Round 4's worktree, moved to cf2c6d5c with `git checkout`, keeping its rebuilt assets (45 paths). Incremental build: clean.
- `shore_wash.py` is the shared HLSL, so all three materials were rebuilt: **0 SM6 error lines** each, and none in the uncooked game's compile (the 3 "Error" lines are the engine's self-test).
- No tests. No asset commits.
- Previous round: `../pc-02e73bef/`.

**What was shot** (Ultra, window capture of the uncooked game only; first frame `rec-first-frame-bulkhead.webp`, the game):
- `pair-bulkhead-05m` and `pair-beach-05m` (wash top, `-SailingClassicShore` bottom).
- `sheet-bulkhead-05m` and `sheet-beach-along` (8 frames 0.35 s apart).
- `sheet-beach-blow` (8 frames 0.45 s apart).
- Shore wash lines: wash `on 1`, classic `on 0`.

## 1. Bulkhead: lace threads along the edge now, or still blobs?

**Still blobs.**
- `pair-bulkhead-05m` looks the same as round 4: a band about a metre wide of white patches with dark water between them, along the bank behind the sandbags.
- `sheet-bulkhead-05m`: the patches come and go with the waves (frames 0-1 and 5-7 white, 2-4 mostly clear), but each is a blotch, not a thread of lace along the edge.

## 2. Beach at 12 kn: still white lace foam at the waterline, or too thin to notice?

**Still reads as white lace foam, clearly visible from 5 m and along the shore.**
- `pair-beach-05m`: a row of white streaks and threads right on the waterline, the same white as the whitecap offshore. Thin, but plain to see at 1080p from 5 m.
- `sheet-beach-along`: a broken white line hugs the bank in every frame, thickening into short runs of foam (frames 3, 5, 6) as each wave arrives.
- Not too thin to notice. If anything this round looks about the same as rounds 3 and 4 at the beach.

## 3. Blow at 20 kn: heavy band unchanged?

**Unchanged.** `sheet-beach-blow` shows the same dense white band along the edge with lace-edged patches behind it, as in rounds 3 and 4. A soft grey round smudge appears in the open water in frames 1, 2 and 4, as before (a far-cap fleck, not the wash).

## Frame times (`frame-times.md`)

| Shot | avg ms | GPU ms |
|---|---|---|
| bulkhead wash / classic | 14.75 / 14.19 | 9.45 / 9.45 |
| beach wash / classic | 12.90 / 13.60 | 8.89 / 8.97 |

The GPU time is the same with the wash on and off. The avg differences are CPU run variance; at the beach the classic run happened to be slower.

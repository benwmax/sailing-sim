# #891 rain light and lightning flash at 0337d6f8 + main on the PC (Dec 4 2026, 13:56-14:29 local)

**Source:** branch `claude/project-thread-srpnaw-rain` tip 0337d6f8 (contains #887 fe749e505), merged locally with origin/main 76112d6ec as b81f8d2d. Not pushed. Package `Windows-pr891-0337d6f8-m76112d6e`.

**Previously failing:** `SailingSim.Visual.LightningComfort` at 2c3700d4 ("A restart (clock back) may flash"). **It passes now.**

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors |
| `SailingSim.Visual` | 141: 137 clean, 4 with warnings, **0 failed** (LightningComfort passes) |
| `SailingSim.Save` | 7: 7 clean |
| `SailingSim.UI` | 59: 57 clean, 2 with warnings, 0 failed |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning, 0 failed |

## Held stills (`held-stills.webp`)

The storm-lumen view: the bench storm view at High, 1920x1080, HUD off, the bench screenshot.

| Take | Args | mean luma (0-255) |
|---|---|---|
| (a) | `-SailingFlashHold -SailingFlashParts=1` | 109.7 |
| (b) | `-SailingFlashHold -SailingFlashParts=2` | **235.5** (full white-out) |
| (c) | `-SailingFlashHold -SailingFlashParts=4` | 104.8 |
| (d) | `-SailingFlashHold=0.33` | 209.5 |
| (e) | `-SailingFlashHold=0.5` | 221.1 |
| (f) | `-SailingFlashHold=0` (baseline) | 105.9 |

What the numbers say:
- **Parts 1 and 4 look like the baseline** (no flash in the frame). Only parts 2 holds a full flash, as bright as this morning's held flash (235.6).
- **FlashHold=0.33 and 0.5 are a little dimmer than a full hold:** 209.5 and 221.1 against 235.5.
- Whether parts 1 and 4 are meant to land between pulses, I can't tell from a single frame. The thread will know.

## Flash rate: 90 s storm runs with `-SailingDebugFlash`, no hold

| Run | strike lines | flash | held back (comfort gap) | max flashes in any 1 s |
|---|---|---|---|---|
| #891 | 8 | 8 | 0 | 1 |
| #891 + `-SailingClassicLightning` | 8 | 8 | 0 | 1 |

**Both runs strike at the same moments** (0.4, about 11.0, about 24.6 s ...). There is never more than one flash a second, so **the comfort gap never had to hold one back** in this storm. The gap is untested by this run: it would need a denser strike rate.

#891 strike lines:
```
Lightning: strike at 0.400 s (2.7 km), flash
Lightning: strike at 11.036 s (3.7 km), flash
Lightning: strike at 24.614 s (1.9 km), flash
Lightning: strike at 35.572 s (3.7 km), flash
Lightning: strike at 48.974 s (2.9 km), flash
Lightning: strike at 61.941 s (2.0 km), flash
Lightning: strike at 69.821 s (2.0 km), flash
Lightning: strike at 82.709 s (0.5 km), flash
```

## Cloud-glow sweep (`cloud-sweep.webp`, Dec 4 14:36-14:41 local)

The same package and the same storm-lumen High view. Each tile is labelled with its parts, hold and mean luma.

| FlashHold | FlashParts=7 | FlashParts=2 |
|---|---|---|
| 0.03 | 125.2 | 124.3 |
| 0.06 | 147.3 | 147.4 |
| 0.1 | 166.6 | 166.7 |
| 0.15 | 182.0 | 182.1 |
| 0.2 | 193.2 | 192.7 |

**Baseline (`-SailingFlashHold=0`): 105.4.**

- **Parts 7 and parts 2 give the same frame at every level** (within 0.5 luma). At these holds the parts setting doesn't change the held picture.
- **Brightness climbs steadily with the hold:** about +20 luma at 0.03, +42 at 0.06, +61 at 0.1, +77 at 0.15 and +88 at 0.2.
- **How it looks:**
  - 0.03-0.06 lift the storm deck and sea a little and keep the scene's contrast.
  - From 0.1 the sea and sky go pale grey-blue.
  - At 0.2 the frame is mostly washed out.

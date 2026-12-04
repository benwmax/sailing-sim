# #891 rain takes the light and the lightning flash, at 2c3700d4 + main on the PC (Dec 4 2026, 12:09-12:44 local)

**Source:** the #891 tree, branch `claude/project-thread-srpnaw-rain` tip 2c3700d4. It is stacked on #887 and contains #887's 1ac80149. Merged locally with origin/main b0ef20c34; it already contains it, so HEAD is 2c3700d4. Not pushed.

**How "#887" was taken:** there is no separate #887 package. The #891 tree with `-SailingClassicRainLight` stands in for #887, as the coordinator allowed.

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors; no C4251/shadowing/link lines |
| `SailingSim.Visual` | 140: 136 clean, 3 with warnings, **1 failed: `LightningComfort`** |
| `SailingSim.Save` | 7: 7 clean |
| `SailingSim.UI` | 59: 57 clean, 2 with warnings, 0 failed |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning, 0 failed |

**The failure, verbatim** (no AddInfo lines came with it):
> `SailingSim.Visual.LightningComfort`: Expected 'A restart (clock back) may flash' to be true.

## Flash stills

**Setup:**
- The docs/storm-lumen view: the bench storm view at High, 1920x1080, HUD off, the bench screenshot. Args: `-SailingWorld=Lake -SailingLaunch=1 -SailingWeather=Thunderstorm -SailingHour=16 -SailingWeatherTime=200 -SailingTWA=100 -SailingHoldTWA=100 -SailingCamYaw=200 -SailingCamPitch=-8 -SailingNoHud -SailingFlashHold`.
- Main is `Windows-b0ef20c3`; the branch is `Windows-pr891-2c3700d4-mb0ef20c3`.

`flash-main-887-891.webp` shows main (top left), #887 = #891 with `-SailingClassicRainLight` (top right) and #891 (bottom left).

| Take | mean luma (0-255) | p99 |
|---|---|---|
| main | 234.7 | 252 |
| #887 (891 + ClassicRainLight) | 235.6 | 253 |
| #891 | 235.6 | 253 |

**All three are the same white-out:** the held strike washes the frame white, with only the boat and the lens drops readable. Main against #887 differs by a mean of 1.5 levels.

**So at `-SailingFlashHold`, #887's comfort change does not dim the held flash** in this still. If the comfort is in the flash's rate or length rather than its peak, a held frame can't show it. #891 equals #887 here, as expected.

## Dusk rain (#891 only)

`-SailingWeather=Thunderstorm -SailingHour=19`, otherwise the same view, no flash hold. `dusk-rain-891-vs-classicrain.webp`: #891 left, `-SailingClassicRainLight` right.

| Take | mean luma | p99 |
|---|---|---|
| #891 | 35.0 | 100 |
| #891 + ClassicRainLight | 35.7 | 102 |

The rain streaks over the dark sea are dimmer and fewer in #891: the rain takes less light. In the classic take they stand out as bright white strokes. Sky, sail and sea are otherwise the same.

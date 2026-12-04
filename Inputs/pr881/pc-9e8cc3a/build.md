# #881 sun glow through crests at 9e8cc3a1 + main on the PC (Dec 3-4 2026, 23:51-00:22 local)

**Source:** branch `claude/project-thread-4m4pk6` tip 9e8cc3a1, with the Mac's `M_WaterV4.uasset` (lfs pulled, no local material rebuild). Merged locally with origin/main a50d93d08 as 34e642e1. Not pushed.

| Step | Result |
|---|---|
| MSVC build | Succeeded, 0 project warnings, 0 errors; no C4251/shadowing/link lines |
| `SailingSim.Visual.SunGlow` | **1: 1 clean** |
| `SailingSim.Visual` | 139: 135 clean, 4 with warnings, **0 failed** |
| `SailingSim.Smoke` | 39: 38 clean, 1 with a warning, 0 failed |
| Package | `Packaged\Windows-pr881-9e8cc3a1`, warm-up exit 0 |

## Stills: packaged, Ultra 3840x2160, Gulf launch 2, 15 kn

**Setup:**
- J/22 demo, crew shown. The game's own capture screenshot (`-SailingCapture=Chase -SailingCaptureAbsolute`).
- A 4 s probe at each hour reads the sun's azimuth from the capture's camera.json. "Into the sun" puts the camera on the far side of the boat (azimuth + 180); "away" puts it on the sun's side.
- Top is #881; bottom is `-SailingClassicSunGlow`. The webps are reduced to 1920x1080 each.

**GPU (bench result per run):**

| Pair | GPU frame ms (#881 / classic) | **water slice ms** (#881 / classic) | fps (#881 / classic) |
|---|---|---|---|
| hour 18 into the sun | 15.32 / 15.26 | **1.30 / 1.24** | 60.4 / 61.9 |
| hour 18 away from the sun | 15.57 / 15.42 | **1.29 / 1.28** | 60.9 / 61.8 |
| midday into the sun | 18.13 / 17.95 | **1.21 / 1.19** | 52.3 / 52.6 |

#881 costs about 0.01-0.06 ms of water slice here.

**What the stills show:**
- **The hour 18 pairs can't show the effect.** The game date is today, 2026-12-04, and at 18:00 at Galveston the sun is **8.7 deg below the horizon** (camera.json: `sun_elevation_deg -8.7`, azimuth 249.4).
  - Both frames are dusk with stars and a dark sea, the boat a silhouette against the afterglow.
  - Top and bottom look the same: there is no sun for the crests to glow from.
- **Midday** (sun azimuth 177, high): the pair looks the same at this size.
  - Into the sun, the sea carries the usual bright sheen on both.
  - No crest backlighting stands out.

**Re-shoot queued (`p881c`):** the same views at a low sun, 17:00 and 16:30, into the sun and away, with and without classic. The report will give each run's sun elevation. It runs after tonight's full suite (`fill3`); results go to `../pc-9e8cc3a-lowsun/`.

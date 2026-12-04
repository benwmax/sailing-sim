# #891 at 6442b315 + main 76112d6e (PC, Dec 4)

- Merge: HEAD 1f204153 (parents 6442b315, 76112d6e), clean.
- MSVC build: succeeded, 0 warnings, 0 errors.
- SailingSim.Visual: 141 passed, 0 failed. **LightningComfort: Success** (it failed at 2c3700d4).
- Package: Windows-pr891-6442b315-m76112d6e.

## Full-flash held still (storm-lumen High view, -SailingFlashHold -SailingFlashParts=7)

| still | mean luma (0-255, 1920x1080) |
|---|---|
| fullflash-p7 (#891) | **149.2** |
| fullflash-p7-classic (-SailingClassicLightning) | **234.7** |

#891's held flash lands at 149, close to the expected ~147; classic stays at the old ~235 white-out.

Files: fullflash-p7.webp, fullflash-p7-classic.webp (full size), fullflash-p7-pair.webp (left #891, right classic).
View args: -SailingQuality=High -SailingWorld=Lake -SailingLaunch=1 -SailingWeather=Thunderstorm -SailingHour=16 -SailingWeatherTime=200 -SailingTWA=100 -SailingHoldTWA=100 -SailingCamYaw=200 -SailingCamPitch=-8 -SailingNoHud -SailingFlashHold -SailingFlashParts=7, -SailingBench=10.

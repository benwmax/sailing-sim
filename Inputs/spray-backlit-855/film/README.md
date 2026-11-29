# #855 at 2c85925e: spray A/B in film mode with the soak's chase camera, PC, Nov 29 2026

Head 2c85925e (8ae6e060 + `-SailingNoSpray`, code only). The pr855 worktree was detached to it and rebuilt: **MSVC build
Succeeded, 0 project warnings, 0 errors**. Dev package `Packaged\Windows-pr855-2c85925e`, warmed.

**Takes** (`rec.ps1`, film mode, fixed frame clock): 3840x2160 Ultra at 100%, Gulf launch 2, `-SailingWeather=Mistral
-SailingWindFrom=315 -SailingHour=16.5`, J/22, demo at TWA +65 (about 250 T), the default chase camera (no capture
preset), 8 s warm-up then 4 s at 1/30 s (120 frames). **Into the sun:** the chase camera behind her looking W (the sun at
about 238). **Sun behind:** `-SailingCamYaw=180`, the camera ahead of her looking back E. Three versions of each: #855 as
is, `-SailingClassicSprayLight`, `-SailingNoSpray` (`args-*.txt`).

**Frame matching:** the chase camera isn't a capture preset, so no telemetry.csv is written and there was nothing to
hash (the log's "all identical True" compares three empty values; ignore it). Matched by the frames instead: the boat,
waves, sails and clouds sit in the same places in all three at each frame number (SSIM of the top 600-700 rows
0.987-0.996 between versions; spray changes the rest).

## Result: the blotches are spray, and #855 doesn't remove them

| View, frame 60 | #855 | classic light | no spray |
|---|---|---|---|
| Into the sun (`into-sun-f060-*`, `zoom2x-into-sun-*`) | **tan streaks and blotches on the water**, right of and ahead of her | **the same blotches** | **none** |
| Sun behind (`sun-behind-f060-*`, frames 30 and 90 too; `zoom2x-sun-behind-*`) | **soft tan-brown blotches** (the one at right, 2x) | **the same blotch**, same place and size | **none**: plain water |

- **They go away with `-SailingNoSpray`**, in both views and at every frame checked. So they are spray: drawn by the
  spray system, not the water, foam, caps or far-cap sprites.
- **#855's light and the classic light look the same** where the blotches are (`zoom2x-sun-behind-...`: top #855, middle
  classic, bottom no spray). The sun-side normal doesn't change them at this camera and hour.
- That fits the earlier bench pair (`../`), where they showed in #855's frame: they're there with either light whenever
  spray is in view.

The takes' PNGs are kept on the PC (`D:\dev\reel\spray-855-film`, 6 takes) until you say whether to encode them.

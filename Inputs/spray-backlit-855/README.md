# #855 (spray lit from behind: sun-side normal for M_Spray) at 8ae6e060 on the PC, Nov 29 2026

Fresh worktree `D:\dev\ss-fix-wt\pr855-8ae6e060` (detached at 8ae6e060 = fbeeb1bd + the Mac's rebuilt M_Spray), LFS pulled.
**MSVC build: Succeeded, 0 project warnings, 0 errors.** Dev package `Packaged\Windows-pr855-8ae6e060`, warmed.

**Stills** (`args.txt`): 3840x2160 Ultra at 100%, Gulf launch 2, `-SailingWeather=Mistral -SailingHour=16.5`, J/22, demo
at TWA 60, a shore tripod 35 m / 3 m / 40 deg placed by compass bearing (`-SailingCaptureAbsolute`). The sun sits at
about 238 deg at 16:30 (today's camera.json), so **into the sun** = tripod at bearing 58 looking 238; **sun behind** =
tripod at 238. Each taken with #855's light and with `-SailingClassicSprayLight` (the old light). 1920-wide WebP, plus
full-resolution crops of the water (#855 top, classic bottom).

**The pairs don't line up exactly.** `-benchmark -fps=60 -SailingSeed=7` without film mode isn't deterministic here:
the two runs' telemetry differs, so the boat, waves and every spray puff are at slightly different places. Same
framing, not the same frame. Over 20 s the boat also sailed toward the sun-behind tripod, which ended up beside her
jib (the sail fills the left third).

## What the frames show

- **Into the sun** (`crop-into-sun-water-*`): low-sun glitter and wave faces look alike in both. No tan or brown blotches
  in either; the boat is far enough that there is little spray in frame.
- **Sun behind** (`crop-sun-behind-water-*`): **#855's frame has soft tan-brown blotches on the water** (top crop: left
  of centre near the crest, under it at the middle, and a patch at the right), the look from the Mistral soak.
  **The classic frame has none** in the same area.

Read: this doesn't show #855 removing the blotches. In this one pair they appear **with** #855's light and not with the
classic one. Because the runs aren't frame-matched, the blotches could just be spray puffs that happened to be there
in one run. **To settle it, the stills need film mode** (`rec.ps1`: `-SailingFilm`, fixed frame clock), which gave
byte-identical telemetry for the pelican takes, plus a camera closer to the boat's spray. Offered; not run yet.

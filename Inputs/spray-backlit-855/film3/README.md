# #855 at 7158f343 (code only since e3316597): film3, the chase-camera spray A/B in four versions, PC, Nov 29 2026

pr855 worktree detached to 7158f343 and rebuilt: **MSVC build Succeeded, 0 project warnings, 0 errors**.
**`SailingSim.Visual.GaleSpray`: 1 test, pass, no warnings** (`galespray-report.json`). Dev package `Packaged\Windows-pr855-7158f343`.

Takes as film2 (`rec.ps1` film mode, 4K Ultra, Gulf launch 2, Mistral from 315, 16:30, demo TWA +65, chase camera; 8 s then
120 frames at 1/30 s), into the sun and sun behind (`-SailingCamYaw=180`), four versions: **fix** (as is),
**spume** (`-SailingClassicSpume`), **main** (`-SailingClassicSpume -SailingClassicSprayLight`), **no spray**
(`-SailingNoSpray`); plus a gale pair at `-SailingWind=34`, fix vs spume. Frame 60 WebPs, 2x four-way crops at the
blotch spots (top to bottom: fix, spume, main, no spray).

## Numbers (frame 60, water band rows 1100-2160)

| View | luma, no spray | fix | spume | main | light the spray adds: main -> spume -> fix |
|---|---|---|---|---|---|
| Into the sun | 60.97 | 62.65 | 62.44 | 63.25 | +2.28 -> +1.48 -> **+1.69** |
| Sun behind | 61.97 | 65.15 | 65.31 | 66.20 | +4.23 -> +3.34 -> **+3.18** |

(Mean absolute difference from the no-spray frame: into the sun main 6.77 / spume 6.67 / fix 6.82; sun behind 10.03 / 8.38
/ 8.75. These run higher than film2's because the no-spray takes differ from the others a little more this time;
the added light above is the cleaner measure.)

## Read

- **The blotches are still there with the fix**, at main's places and sizes (`zoom2x-*`). The fix's are more diffuse and
  somewhat dimmer: the light they add is about a quarter less than main's (into the sun 2.28 -> 1.69, sun behind 4.23
  -> 3.18), close to the spume-only version. No spray still removes them entirely.
- **Into the sun** the fix and main look alike at a glance (`into-sun-f060-*`); the tan streaks are there in both.

## Gale pair (`-SailingWind=34`)

- **The Mistral honours `-SailingWind`:** the game mode holds the wind (`Weather.SetHoldWind`) and scales the preset by
  34 / its own speed (`SailingGameMode.cpp` 806-810). The log has no wind-speed line, so I can't quote a measured 34. The frames
  show it: more caps, more heel and a steeper sea than the 16:30 takes (`gale34-f060-*`).
- **Fix vs spume:** the same frame (boat and waves line up; SSIM of the top band 0.989), the water band's luma within
  1 (frames 30/60/90: 60.27/65.49/57.84 vs 60.67/64.50/57.76). **Not identical:** the spume streaks fall in
  different places and shapes (whole-frame SSIM 0.88-0.94). Close, but not a match.

The 10 takes' PNGs are kept until the queue's end, then encoded with film and film2's (PNGs removed on a pass).

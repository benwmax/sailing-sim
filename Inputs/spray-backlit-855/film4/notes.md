# #855 at 708625f0: film4, spray kind by kind (`-SailingSprayOnly`), PC, Nov 30 2026

pr855 worktree detached to 708625f0 (code only; adds `-SailingSprayOnly=<kinds>`): **MSVC build Succeeded, 0 warnings, 0
errors**. Dev package `Packaged\Windows-pr855-708625f0`. Takes as film3: `rec.ps1` film mode, 4K Ultra, Gulf launch 2,
Mistral from 315, 16:30, demo TWA +65, chase camera, 120 frames at 1/30 s after 8 s; into the sun and sun behind
(`-SailingCamYaw=180`), seven versions each: all spray, `-SailingNoSpray`, and `-SailingSprayOnly=` drops / fardrops /
sheet / mist / spume. Frame 60 WebPs; 2x crops at the blotch spots (top to bottom: all, spume only, mist only, no spray).

**Note:** the into-sun mist take hung at frame 0 on its first try (log stops right after the usual start-up ensure;
stopped at the 30 min timeout). The retake ran normally (120 frames), as did the sun-behind mist take, so it looks like a
one-off start-up hang, not something `-SailingSprayOnly=mist` always does.

## Light each kind adds over the water band (frame 60, rows 1100-2160, luma vs no spray)

| Kind | into the sun | sun behind |
|---|---|---|
| all spray | **+2.36** | **+3.58** |
| spume only | **+2.06** | **+2.74** |
| mist only | +0.11 | +0.17 |
| drops only | +0.24 | +0.13 |
| sheet only | +0.03 | +0.12 |
| fardrops only | +0.01 | +0.04 |

## Which version shows the blotches

- **Into the sun: spume.** The tan streaks and blotches are all in the spume-only frame and none in mist-only or no
  spray (`zoom2x-into-sun-...`). Spume carries nearly all the added light (2.06 of 2.36).
- **Sun behind: both, two different things.** The **round tan blotch** at the crop spot is a **mist** puff: it's in the
  all and mist-only frames, and not in spume-only. The fainter **tan streaks** across the water are **spume**, which
  is where most of the added light comes from (2.74 of 3.58), being spread wide (`zoom2x-sun-behind-...`).
- Drops, fardrops and sheet add almost nothing here.

## 34 kn check: as is vs `-SailingClassicSpume`

**Very close, not pixel-identical.** Frame 60: SSIM 0.9991; mean absolute difference 0.06 (of 255); 0.9% of pixels
differ by more than 8; the largest difference 59. Frames 1, 30, 90 and 119 all differ at the byte level too. The
differences sit in the spume streaks (`gale34-f060-difference-x8.webp`: the difference image, contrast x8).

All 16 takes' PNGs are on the PC until the queue's end, then encoded with film-film3 (PNGs removed on a pass).

# Hobie stern artefacts vs spray (PC, Nov 29 2026)

Package `Windows-pr855-c48ba6d8`, stock Hobie 16, Lake, 10 kn at TWA 90 held, 14:00, Ultra, 3840x2160, no HUD, crew off,
stern2 (a)'s photo camera (`-SailingPhoto=12 "-SailingPhotoCam=-5.6,0,1.5,0,-22"`). Three versions, one run each (35 s,
exit 0, Bean's Saved 7B5CA7BE after each): default, `-SailingNoSpray`, `-SailingSprayOnly=sheet`. Full args in `args.txt`.

Crops are the water behind the transoms (x 700-3300, y 1000-2160 of the 4K frame): `crop-<version>.webp`, and
`compare-default-nospray-sheetonly.webp` stacks the three (top to bottom).

**Neither version removes either artefact. They are not spray.**

- **Faceted planes** (flat, hard-edged translucent quads in the water behind and between the hulls): in all three,
  same shape and place.
- **White streaks** (the two bright bands trailing each transom, with the cellular foam texture): in all three, same
  length and brightness. `-SailingNoSpray` leaves them fully in place, so they come from the water surface's wake or
  foam, not from the spray particles.

| Crop vs crop | PSNR |
|---|---|
| default vs nospray | 23.7 dB |
| default vs sheetonly | 24.4 dB |
| nospray vs sheetonly | 28.7 dB |

Mean luma of the crop: default 98.6, nospray 98.9, sheetonly 98.6. So spray adds next to nothing to the brightness
here. The PSNR gaps are small detail: a little spume near the rudders in default, and wave phase, since each run is
its own 15 s bench. None of it touches the planes or the streaks.

So the next places to look are the water's wake/foam (the hull-wake foam texture and how far it is drawn behind
the transom) and whatever draws the flat quads. Earlier stern A/Bs on this build already had ClassicHullClip,
NoHullClip, NoFoamGrid and NoBowWave without removing them, and the Hobie build has no ClassicWakeGrid or churn
switch to try.

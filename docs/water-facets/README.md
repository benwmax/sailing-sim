# Water facets: stern blotches and foam streaks (Nov 30 2026)

Behind a Hobie 16's transoms (and the J/22's and a Sunfish's) the near water on Medium-High showed two artefacts that only
`-SailingClassicWater` removed (PC inputs `Inputs/pr830/pc-7353ba53/stern-ab/`):

1. **Khaki and dark pixel-stepped blotches** over the water near the camera, wake or not.
2. **Straight-edged foam**: parallel bands in the wake foam and outlined angular blocks behind the transoms.

Seven rounds on the Mac (stills, switches and material variants on the PC's stern camera,
`-SailingPhoto=12 "-SailingPhotoCam=-5.6,0,1.5,0,-22"`, lake launch 1, 10 kn at TWA 90, 14:00) are on the inputs branch under
`Inputs/water-facets/mac-6cb1f922/` (round1 to round7, each with `results.txt` and `args.txt`).

## The blotches: Lumen's reflection of near-mirror water

- They go with `Spec = 0` and with flat detail normals; with flat normals the water shows one sharp mirror image instead
  (round 4). So they are a reflection, shattered by the detail normals.
- `r.Water.SingleLayer.Reflection` 1 (the scene's method: Lumen on High) draws them; 2 (captures and sky) and 3 (SSR) don't,
  but both flatten the far water's sparkle and the helm view (round 6). Reflection downsampling, Lumen hardware/software,
  GI level, AA, Lumen reflection quality switches, denoising, the wind map, slicks, windrows, glass, the shore map, LEAN and
  Toksvig-style roughness, and roughness floors up to 0.25 change nothing (rounds 2 to 5).
- A roughness floor of 0.6 within 30 m of the camera (fading out by 80 m) clears them: Lumen stops tracing the near water as a
  mirror into its surface cache. 0.35 and 0.45 only thin them (round 7). Ungated it also took a calm morning's clean
  mirror of the boat, so it is gated off on glassy water (`glass`, the wind's glassy share; `smoothing` would not do, it holds
  the boat's own wake slick and switched the floor off right behind the transoms). M_WaterV4's shade code, after `Rough`.

## The streaks: the trail's foam pattern drawn large

- They go with `-SailingClassicFoam`, not with a one-tap or blurred-mip foam texture (rounds 1 to 2). Setting the coarse
  streak channel to its mean removes the bands; no foam-grid trail (`persist = 0`) removes the bands and the blocks (round 3).
- Near the camera, where the boat's trail is most of the foam, the trail's streak channel and lace holes now fade to their
  means (`trailNearFade`, by distance 20 to 80 m times the trail's share of the foam). Caps, windrows, storm foam and the far
  trail are as they were (rounds 4 and 5).

## Before and after

`stern-before-after.jpg` (Hobie 16), `dinghy-before-after.jpg` (Sunfish) and `calm-before-after.jpg` (08:00, 3 kn): before
above (the committed M_WaterV4, round 7 at 6cb1f922), this branch below; run-game on High at 1920x1080, crops of the water
behind the transoms (the calm one is the lower two thirds of the frame).

![Hobie stern](stern-before-after.jpg)
![Sunfish stern](dinghy-before-after.jpg)
![Calm morning](calm-before-after.jpg)

## Cost

Packaged Development, High at full resolution (`PIN_HIGH=1`), 20 s, the variant benched first and main after a 90 s settle
(a fresh package benched first after a build measured 30 to 32 fps twice: bench in that order):

| build | storm fps (p99 ms) | helm-eye fps (p99 ms) |
|---|---|---|
| main, nightly Nov 30 | 47.4 (24.17) | 55.5 (19.19) |
| main, round 7 | 47.0 (24.44) | 55.2 (19.66) |
| roughness floor (round 7) | 48.0 (24.14) | 55.0 (19.66) |
| foam fade (round 5) | 48.0 (24.26) | 55.5 (19.63) |
| main (fd58ea5f), this run | 48.2 (24.13) | 55.4 (19.39) |
| this branch, this run | 48.0 (24.08) | 55.4 (19.58) |

# #845 b49b7af4 against main 8768dacc: the pelicans' lift in motion, 4K Ultra, PC, Nov 29 2026

Film mode (`-benchmark -fps=60`, recording every 1/30 s from 48 to 92 s: 1,320 frames each), 3840x2160 Ultra (TSR at
native, `-SailingCinematic=1`: motion blur on), the W20b r3c fixed take: start 3500 N -3550 E heading 20, demo at TWA 160,
10 kn, 16:30, raft `american_white_pelican,3713,-3449,24`, world camera [175,-361,1.5] yaw 90, 13 deg lens
(`args-pr845.txt`, `args-main.txt`). The raft flushes in both (log: 1 flush), lifting from about frame 840 to 930.

Crops are 1280x220 of the full-resolution frame (x 0-1280, y 1270-1490), #845 on top, main below, lossless WebP:
`pair-<frame>.webp` every 6 to 12 frames through the lift, `zoom2x-pair-0906/0918.webp` at 2x (nearest), and
`lift-840-959-pr845-top-main-bottom.webp`, the 120 frames as an animation (lossy, q85).

**The birds don't fly the same paths in the two builds**, though the boat telemetry matches: same frame, different
bird positions, so the pairs compare the same moment, not the same bird pose. SSIM of the crop falls from 0.994 before
the lift to 0.968 during it because of that.

## What the frames show

- **#845 (top): the lifting birds are soft, with blotchy edges and dark speckled halos** around the wings (frames
  900-930), and **noisy dark and orange speckle trails on the water** under and behind where they rose (`zoom2x-pair-0918`,
  y 330-360 in the top half). That is what motion blur plus TSR do with the birds' new velocities. The blur itself is
  expected; the blotches and the speckle on the water look like TSR history noise.
- **Main (bottom): the same lift with crisp, unblurred birds** (wing shapes sharp, no halos), and only a stray speckle or
  two on the water. Main writes no velocity for the birds, so TSR has nothing to blur them with.
- **No long smear or ghost trail behind the birds in either build** at this lens and distance. The thing #845 targets
  doesn't show clearly here; what changed is softness, and some new speckle on #845.

Read: **#845 changes how the lift looks (blur and speckle) more than it removes a smear** at this framing. A closer lens on
one bird (or `-SailingCinematic=0`, no motion blur) would separate the motion-blur look from TSR's history. I can run either.

The two takes' PNGs are then encoded by `reel-encode.ps1` (10-bit HEVC, checked) and their frames removed on a pass:
they're test takes (coordinator's OK).

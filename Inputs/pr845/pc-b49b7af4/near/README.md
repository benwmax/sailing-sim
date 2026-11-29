# #845 b49b7af4 against main 8768dacc: near pelicans (bodies) through the lift, 4K Ultra, PC, Nov 29 2026

Film mode as the reel shoots it (`-benchmark -fps=60`, `-SailingCinematic=1`: motion blur on), 3840x2160 Ultra, TSR at
native, recording every 1/30 s from 56 to 90 s (1,020 frames a take). The W20b near set-up: start 3000,-550 heading 20,
demo at TWA 160, 10 kn, 16:30, raft `american_white_pelican,3233,-492,24`, `-SailingCapture=Tripod "-SailingTripod=437,1.5,25"
-SailingCaptureBearing=-4` (`args-pr845.txt`, `args-main.txt`). The raft flushes in both and the flock flies across and
toward the camera (frames ~510-760).

**Camera to raft:** this take **197 m** (`camera-near.json`: camera 3420.1, -429.5; raft 3233, -492; 25 deg lens). The
r3c lift take: **464 m** (camera 3675, -3911; raft 3713, -3449; 13 deg). So r3c was past 400 m, as the wildlife thread said.

**Bodies, not quads:** the Wildlife log reads `drawn 500 quads 100 bodies` before the flush and **119 bodies** during
it, nearest American white pelican 169 m, then **31 m** as they pass; the near flock draws as bodies (identical lines
in both builds). Here the birds fly the same paths in both builds, so the pairs line up bird for bird.

## Crops (2560x520 of the full frame, x 640-3200, y 640-1160; #845 top, main bottom)

`pair-0560 ... pair-0750.webp` (12 frames), `zoom2x-0620/0650.webp` (2x nearest on the left birds),
`near-560-759-pr845-top-main-bottom.webp` (the 200 frames animated, half size).

- **Main: TSR ghosting on the bodies.** At 2x (`zoom2x-0650`): a doubled dark outline above the gliding pelican's body,
  frayed, smeared wingtips with dark flecks trailing them, a second faint body behind the beating bird, and stray dark
  smudges beside the birds. It's there through the whole crossing.
- **#845: no ghosting.** The bodies are clean single shapes. The beating bird's wings carry a **directional motion
  blur** along the stroke, with a fine dither at the tips (`zoom2x-0650`, top), which is the reel's motion blur now
  getting the wings' real velocity. The gliding birds' wings are sharp.

**Read: for bodies, #845 does what it says.** Main's TSR trails are gone; what's left is the intended motion blur
(slightly dithered at the wingtips).

## Motion vectors (`-ExecCmds="ShowFlag.VisualizeMotionVectors 1"`, #845, mid-lift)

A third take on #845, every 0.1 s: `motion-vectors-pr845-frame217-*.webp` is its frame 217 (= frame ~650 of the 1/30
takes). In that view the static sky is the checker; **the birds draw as solid shapes with velocity, edged in colour on
the wings**, so they write motion vectors. (Main wasn't run in this view.)

The three takes' PNGs are encoded by `reel-encode.ps1` and removed on a pass (test takes).

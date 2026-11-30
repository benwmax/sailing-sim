# Hobie 16 stern reshoot in photo mode, #830 at 7353ba53 (package Windows-pr830-7353ba53-hero), PC, Nov 30 2026

Lake launch 1, `-SailingBoat=Hobie -SailingWind=10 -SailingTWA=90 -SailingHoldTWA=90 -SailingHour=14`, crew off, 3840x2160
Ultra, `-SailingPhoto=12` (photo mode at 12 s holds the world and places the free camera), each with the rebuilt model
(`-hero`) and `-SailingClassicHobie16` (`-classic`). 1920-wide WebP; commands in `args.txt`. Every log has
`Photo camera at 6 m from the boat, 1.5 m up` (b: about 5 m, 1.1 m), so photo mode engaged each time.

| Shot | `-SailingPhotoCam` | What's in frame |
|---|---|---|
| a-astern | `-5.6,0,1.5,0,-22` | **both transoms, both rudders, the rear crossbar with the tiller bar and the traveller car, the boom**, looking forward and down |
| b-stbd-quarter | `-4.2,3.2,1.1,-40,-15` | the starboard hull's length, both rudders, crossbar, tiller bar, boom. **Yaw sign as given:** in this build the look is her heading + yaw and +ve is to starboard, so -40 from the starboard quarter looks forward and in at her; no flip needed |
| c-tack-astern | a's camera, `-SailingDemo -SailingCrudeTackAt=10` | she's head to wind mid-tack at 12 s (sails luffing, boom on the centreline), **rudders turned** |

**Something to look at:** the wake right behind the transoms renders as **faceted, polygon-like patches** of lighter
water (`crop-c-tack-hero-wake.webp`, full resolution), plus blocky stretched white streaks behind each hull in a and b. It's
the same with `-SailingClassicHobie16`, so it isn't the new model. More likely the wake or hull-clip water at this
close a camera.

# #881 sun glow at low sun, 9e8cc3a1 + main on the PC (Dec 4 2026, 00:29-00:56 local)

**Build and package:** the same as `../pc-9e8cc3a/`: tests passed there. The package `Windows-pr881-9e8cc3a1` was reused; no local material rebuild.

**Method:**
- Ultra 3840x2160, Gulf launch 2, 15 kn, J/22 demo, crew shown.
- The game's own capture screenshot: `-SailingCapture=Chase -SailingCaptureAbsolute`, aimed by the sun's azimuth from camera.json.
  - "Into the sun" puts the camera at azimuth + 180, looking at the boat with the sun behind her.
  - "Away" puts the camera on the sun's side.
- Each pair is #881 (top) and `-SailingClassicSunGlow` (bottom). The two runs are separate, so waves and the boat's position differ a little between them.

**Choosing the hours** (Dec 4, the game's date): probes at 17:15 gave 0.4 deg, 16:45 6.1, 16:15 11.7, 14:45 26.4. The 15:30 probe hung and timed out at 900 s; the next run was fine. Interpolated: 16:51 for 5 deg, 16:24 for 10, 15:24 for 20.

| Still | Date and hour | Sun elevation / azimuth (camera.json) | Water slice ms (#881 / classic) | GPU frame ms | fps |
|---|---|---|---|---|---|
| sun5 into the sun | Dec 4 16:51 | **5.0 / 241.1** | 1.39 / 1.37 | 17.16 / 17.12 | 56.1 / 56.4 |
| sun5 away | Dec 4 16:51 | 5.0 / 241.1 | 1.41 / 1.43 | 18.00 / 18.13 | 53.6 / 53.5 |
| sun10 into the sun | Dec 4 16:24 | **10.0 / 237.4** | 1.50 / 1.35 | 17.21 / 17.20 | 55.7 / 54.8 |
| sun10 away | Dec 4 16:24 | 10.0 / 237.4 | 1.42 / 1.39 | 17.88 / 17.86 | 53.9 / 54.3 |
| sun20 into the sun | Dec 4 15:24 | **20.5 / 227.9** | 1.28 / 1.37 | 17.24 / 17.28 | 55.6 / 55.7 |
| sun20 away | Dec 4 15:24 | 20.5 / 227.9 | 1.41 / 1.51 | 17.76 / 17.72 | 54.3 / 54.4 |
| **The Mac's view: Jun 15 18:00 into the sun** | 2026-06-15 18:00 | **15.0 / 288.6** | **1.27 / 1.29** | 17.48 / 17.53 | 54.8 / 55.1 |

**Cost:** the water slice moves by -0.09 to +0.15 ms between the pairs, both ways; that is run-to-run noise. No consistent cost shows at 4K Ultra.

## The glow on the crests (into-the-sun frames)

`crop-*.webp`: the frame's lower third at full width, #881 over classic, then their difference x4. The difference also picks up the small wave and boat-position changes between runs, so read it with the two crops.

- **5 deg (`crop-sun5-into-sun`):** the clearest.
  - The near swell face between the camera and the stern, lit from behind, glows **yellow-green right across its width** in #881.
  - In classic, the left half of that face, in the trough by the wake, is dark slate. Only the right half is green.
  - The lower third's mean luma is 82.8 vs 76.7.
  - The glow is in the body of the wave under the crest, not a bright rim on the crest line.
- **10 deg (`crop-sun10-into-sun`):** the same effect, weaker.
  - The near swell face is green and lit in #881, darker and browner in classic.
  - Luma 69.9 vs 65.5.
- **20 deg (`crop-sun20-into-sun`):** the near wave is a lighter, clearer green in #881, but classic is green too. Classic's trough by the wake is darker blue-grey.
  - Luma 122.1 vs 117.1.
- **Jun 15 18:00 (`crop-jun15-h18-into-sun`):** the boat is broadside in this framing, and the near water is only a little greener in #881.
  - Luma 81.2 vs 78.5.
  - The smallest difference of the four, and hard to see without the crop.
- **Away from the sun (`pair-sun*-away-sun`):** the pairs look alike, as expected.
- **Not seen in any frame:** a bright transmitted edge along the far crests near the horizon. The effect shows on the near, large wave faces.

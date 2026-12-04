# #889 at 4bdbe716 + main 76112d6e (PC, Dec 4): slam clip and speed wall, with debug

- Merge 170b1723 (parents 4bdbe716, 76112d6e), clean. MSVC build succeeded with 0 warnings and 0 errors. Package Windows-pr889-4bdbe716-m76112d6e. (The shot job rebuilt the same merge as 13776791 and reused the package.)
- Tests on this build: see tests/build.md (Visual 145/145 and Smoke 39/39 pass, BowCrash x4 and VesselRide included).
- J/22, Gulf launch 2, Ultra, 1080p, hour 15, 45 s warm-up, `-SailingDebugBowCrash` on every run, each run against `-SailingClassicBowCrash`.

## (2) Speed wall: 26 kn, TWA 110, spinnaker

**Refused is not near 0. It is higher than at bac9e165.**

| run | slaps | max closing m/s | spray thrown | refused | seconds with a slap |
|---|---|---|---|---|---|
| wall-b90 (capture, 47 s) | 159 | 4.16 | 22875 | **1937** | 31 |
| wall-photo (43 s) | 147 | 4.16 | 21900 | **2018** | 27 |
| bac9e165 wall-b90, for reference | 144 | 4.16 | 20813 | 976 | 33 |

Quoted lines that refused spray (wall-b90):

    BowCrash debug: 1.0 s entries 44 slaps 16 max closing 3.52 m/s bow spray thrown 2459 refused 485 (pool share)
    BowCrash debug: 1.0 s entries 46 slaps 17 max closing 2.52 m/s bow spray thrown 2597 refused 440 (pool share)
    BowCrash debug: 1.0 s entries 17 slaps 4 max closing 2.12 m/s bow spray thrown 475 refused 843 (pool share)

Telemetry at the capture still: #889 7.52 kn, heel 14.7; classic 6.88 kn, heel 15.0.

Framing: capture mode at bearing +90 cuts off the waterline (see wall-b90-pair.webp), so the abeam still uses photo mode, `-SailingPhoto=44 "-SailingPhotoCam=0,8,1,-90,-3"`. That shows her whole waterline and several metres of water: wall-photo.webp and wall-photo-classic.webp at full size, and wall-photo-pair.webp (left #889, right classic). Being separate runs, the two takes catch her on different waves, so the white around her differs in place as well as amount.

## (1) Gulf slam 10 s clip, bearing +30

58 debug lines (classic 0): 23 slaps, max closing 2.30 m/s, 7716 spray thrown, 0 refused. Telemetry is identical in both takes: STW 4.80-6.37 kn (mean 5.62), heel 14.5.

**I can't judge the stem-white check from this clip.** At chase bearing +30 the stem's waterline sits on the bottom edge of the frame, so the white at the stem is mostly out of shot. Crops at full size:

- slam-clip-stem-crop.webp vs -classic: frame 94, around the stem, where the frame cuts it off.
- slam-clip-burst-crop.webp vs -classic: frame 92, the water area that differs most between the takes. This is the bow wave running aft along the windward topsides. #889's white sheet there is larger than classic's.

To settle the stem check, a photo-mode still a few metres ahead of the bow on the lee side would frame it (for example PhotoCam 4,4,0.8 facing her).

All debug lines: bowcrash-debug-lines.txt. Contact sheets: slam-clip-sheet.webp, slam-clip-classic-sheet.webp.

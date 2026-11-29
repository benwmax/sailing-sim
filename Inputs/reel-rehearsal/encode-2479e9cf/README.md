# Saturday capture (freeze 2479e9cf) encoded to 10-bit HEVC masters, PC, Nov 28 2026

On Bean's "auto encode reels". `reel-encode.ps1` (here and in `../saturday-script/`) encodes each take's PNG frames to
`D:\dev\reel\<set>\<take>.mp4` beside its folder: ffmpeg 9.1 (already on the PC) libx265, `yuv444p10le`, `-tag:v hvc1`,
at the take's own rate (60 or 30 fps; the two time-lapses at 30). It checks the decoded frame count against the PNGs and
SSIM (both as yuv444p10le) on 10 evenly spaced frames, and writes `frames-manifest.txt` in the take (every frame name,
sha256 of the first and last frame, the ten SSIMs). PNGs are removed only on a pass, outside `P1-*`, and not with -KeepPngs.

**Settings:** the asked-for crf 12 `slow` failed the bar on the first test (R13: SSIM 0.9936, 3 of 10 frames under 0.995)
and ran at 0.39 fps (about 7.5 h for the set). **crf 6 `medium`** passed there (0.9958) at about 1 fps, so it's the
default (`-Crf`, `-Preset`). Two takes needed **crf 2**: R21-golden (low sun, 0.9925 at crf 6, 0.9953 at 2) and
P1-wireframe (thin lines, 0.9945 at 6, 0.9977 at 2; its video is bigger than its PNGs, which compress well as flat
wireframe, and it keeps its PNGs anyway). `reel-encode-retry.ps1` does that second pass.

**Hook:** `reel-saturday.ps1` runs `reel-encode.ps1` after every take (`-Protect 'P1-*'`, log `encode.csv`);
`-KeepPngs` encodes and checks but keeps every PNG.

**Now:** every PNG is still on the PC. Removing them needs Bean's typed "delete the reel PNGs"; then
`reel-encode.ps1 -DeleteIfVerified` removes only takes whose manifest says PASS, outside P1. D: 1063.9 GB free.

| Take | frames | fps | PNG GB | video GB | SSIM min (10 frames) | crf | result | PNGs |
|---|---|---|---|---|---|---|---|---|
| R08b-checkride-logbook | 0 | | 0.000 | | | | no-rec | left as is |
| P4-topdown | 1 | | 0.012 | | | | still | left as is |
| P5-then-now | 1 | | 0.009 | | | | still | left as is |
| R13-jibclew | 180 | 60 | 1.65 | 0.093 | 0.9958 | 6 | PASS | kept until Bean OKs |
| R08-career | 240 | 30 | 1.73 | 0.090 | 0.9980 | 6 | PASS | kept until Bean OKs |
| R23-worldmap | 240 | 30 | 1.83 | 0.078 | 0.9980 | 6 | PASS | kept until Bean OKs |
| R03-briefing | 240 | 30 | 1.64 | 0.005 | 0.9993 | 6 | PASS | kept until Bean OKs |
| P3-realday | 300 | 30 | 2.26 | 0.214 | 0.9972 | 6 | PASS | kept until Bean OKs |
| H02-reach | 360 | 60 | 2.84 | 0.078 | 0.9974 | 6 | PASS | kept until Bean OKs |
| R06-helm-eye | 360 | 60 | 3.29 | 0.140 | 0.9966 | 6 | PASS | kept until Bean OKs |
| R01-dawn-marina | 360 | 60 | 3.87 | 0.193 | 0.9952 | 6 | PASS | kept until Bean OKs |
| R05-tack-orbit | 420 | 60 | 3.58 | 0.163 | 0.9952 | 6 | PASS | kept until Bean OKs |
| R10-gust | 420 | 60 | 3.85 | 0.251 | 0.9952 | 6 | PASS | kept until Bean OKs |
| R14-c22-dolly | 420 | 60 | 3.58 | 0.136 | 0.9967 | 6 | PASS | kept until Bean OKs |
| R21-golden | 420 | 60 | 4.28 | 0.514 | 0.9953 | 2 (6 failed at 0.9925) | PASS | kept until Bean OKs |
| R22-night | 420 | 60 | 2.74 | 0.071 | 0.9982 | 6 | PASS | kept until Bean OKs |
| R09-polar-chase | 480 | 60 | 4.68 | 0.278 | 0.9957 | 6 | PASS | kept until Bean OKs |
| R12-sunfish | 480 | 60 | 4.50 | 0.131 | 0.9968 | 6 | PASS | kept until Bean OKs |
| P1-wireframe | 720 | 60 | 0.52 | 1.857 | 0.9977 | 2 (6 failed at 0.9945) | PASS | kept (P1, pixel-aligned) |
| P1-lightingonly | 720 | 60 | 5.47 | 0.168 | 0.9971 | 6 | PASS | kept (P1, pixel-aligned) |
| P1-final | 720 | 60 | 6.11 | 0.244 | 0.9962 | 6 | PASS | kept (P1, pixel-aligned) |
| P1-lightingonly (lofix) | 720 | 60 | 5.41 | 0.164 | 0.9971 | 6 | PASS | kept (P1, pixel-aligned) |
| P2-storm | 800 | 30 | 6.33 | 0.663 | 0.9959 | 6 | PASS | kept until Bean OKs |
| R08b-checkride | 960 | 30 | 6.93 | 0.201 | 0.9977 | 6 | PASS | kept until Bean OKs |

All encoded takes: 77.1 GB of PNGs, 5.73 GB of video. Outside P1 (deletable once Bean says so): 59.6 GB of PNGs -> 3.30 GB of video, freeing 59.6 GB.

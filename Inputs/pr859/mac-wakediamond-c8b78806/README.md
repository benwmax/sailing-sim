# #859 wake diamond: frame-matched stills on the Mac (c8b78806)

The frigate (`-SailingBoat=Comm`) on the Gulf's launch 2, 14 kn at TWA 100 held (8-9 kn through the water), 14:00, with
`-benchmark -fps=60 -SailingSeed=1` (a fixed step and seed, so the same args give the same frame on any machine) and the photo
camera held from 20 s (`-SailingPhoto=20`, `-SailingBench=24`). Two cameras ahead of her bow, relative to her
(`-SailingPhotoCam=<fwd m>,<right m>,<up m>,<yaw>,<pitch>`): `ahead0` 45 m dead ahead, 7 m up, looking back at her (yaw 180,
pitch -12); `ahead30` 40 m ahead and 23 m to starboard, 7 m up, yaw 210, pitch -12. Each on High and Medium, the PR's wake grid
(`fixed`) and the tier's old fixed grid (`classic`, `-SailingClassicWakeGrid`), 1920x1080 with `-ForceRes`.

`args.txt` has every exact line (run from the project root: `UnrealEditor <SailingSim.uproject> ...`); on the PC use the same
args with `UnrealEditor.exe` (and `-ResX=3840 -ResY=2160` if wanted: the frame's moment doesn't depend on resolution).
`compare-<camera>-<tier>-classic-left-fixed-right.jpg` sets the two side by side.

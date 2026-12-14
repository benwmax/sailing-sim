# First PC and Mac comparison

Use a full Development build on the recorded revision. The Codex worktree includes Content, Config, Plugins, Source and Shaders for the Mac pilot. Use a complete checkout for the full gate. The shot files also work with the baseline film system. Use absolute paths without spaces or quote the argument for your shell. On Windows run the following from the package directory in PowerShell after setting $Shots to the absolute benchmarks folder. Use a new output directory per run. Preserve Saved/Bench/rec and the log before the next invocation overwrites them.

```powershell
$Shots = (Resolve-Path (Read-Host 'Path to docs/water-improvements/benchmarks')).Path
$Common = @('-benchmark','-fps=60','-SailingBench=15','-SailingBenchWarmup=5','-SailingRecord=12','-SailingRecordInterval=0.0166667','-SailingRecordLog','-SailingCapture=Path','-SailingNoGpuSlices','-SailingSeed=7','-SailingWorld=Lake','-SailingWeather=AfternoonBreeze','-SailingHour=15','-SailingQuality=High','-SailingWind=15','-SailingTWA=90','-SailingDemo','-SailingHoldTWA=90','-SailingTraffic=0','-SailingMotionBlur=0.5','-windowed','-ResX=1920','-ResY=1080')
.\SailingSim.exe @Common -SailingBoat=J22 "-SailingShotFile=$Shots\j22.json" -SailingShot=w01-a -SailingGpuWater=0 -SailingRingSnapMode=3
```

On Mac launch the Development build with the same arguments via open -n /path/to/SailingSim.app --args followed by the flags, with a POSIX shot path. Confirm the log loads the path, actual resolution, boat and water mode. Skip the offline film quality boost. Inspect a short pilot before recording all 720 frames. The control holds bearing relative to the hull, so it still follows the moving boat. The J/22 paths were exercised on Mac at 960 × 540. The frigate and Windows runs remain pending.

| Run | Change from A | What it isolates |
|---|---|---|
| A | As above | CPU orbit, default correction |
| B | j22-control.json | Same course, fixed bearing |
| C | Mode 0 instead of 3 | Positive control for old ring artifact |
| D | GPU water 1 instead of 0, mode 3 | Complete experimental GPU path |
| E | D plus -SailingCalmHullPatch on the candidate | Patch correction only |
| F | D plus -SailingCpuWake | GPU detail without GPU wake |
| G | D plus -SailingNoHullFlow | GPU wake without detailed hull interaction |

Use unique shot names. Start with A/B/C. Repeat A/B with Frigate and frigate.json or frigate-control.json on a suitable deep-water course, retaining a matched start. Repeat the suspect pair with motion blur zero, then in real chase view. A manual photo orbit with the world held isolates geometry. Do not mix manual and path results. For the legacy test repeat the documented [frigate setup](../frigate-teeth/README.md).

## Review

- Confirm equal frame counts and aligned boat, camera, seed and simulation times. Report missing frames and configuration mismatches. Match waterframe with gframe before inferring causation. The tick can lag the log. Check the first and last samples.
- Mark incidents blind at normal speed. Inspect ±2 frames around each using motion vectors, depth and reprojection. Track stable patches on the water and hull, masking foreground occlusion, sky and genuine impacts. Separate distant glints, near water, hull edge and wash. Raw pixel differences during an orbit are misleading.
- Compare incident rate per snap and per quiet frame within the same path. Check mode 0 actually exposes the artifact. Compare D/E on patch-only moves with fine=1. Inspect cuts and toggles independently. Reject a fix that hides the issue by softening the whole sea.
- Independently run real-time benchmarks without recording, fixed timestep, path logging or offline film settings. Alternate baseline and candidate after warm-up. Use scripts/gate.sh --scope water on the full Mac checkout where applicable. Preserve raw p99, GPU, CPU and per-pass figures, camera settings, driver and SHA. Keep the simulation, controls and boat telemetry identical.
- [Scene inventory](benchmarks/scenes.csv) distinguishes ready files from manual or future cases. [Result form](benchmarks/results.csv) is a header only. Record separate files per machine. Never substitute a reference test for a rendered comparison.

## Optional analysis tools

On codex/water-handoff-tools use the commands below. The log parser uses Python 3.9+ with the standard library. The foreground screen additionally needs NumPy and Pillow. Use an original 16:9 J/22 path with the pilot framing. Use new output paths for each take.

```sh
python3 -m unittest discover -s Tools/water -p test_motion_log.py
python3 Tools/water/motion_log.py Artifacts/w01-a.log --csv Artifacts/ticks-a.csv
python3 Tools/water/orbit_sharpness.py Artifacts/w01-a.log Artifacts/frames-a Artifacts/detail-a.csv
```

The first CSV records the last reported tick. The second joins the event whose waterframe equals the image gframe. Recheck alignment on every platform. For fixed-step analysis compare the camera and boat coordinates, sim and render time across runs. Do not treat the camera-bearing control as a pixel-matched path. Compare original PNGs, never a compressed preview.

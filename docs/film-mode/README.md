# Film mode: recording the demo reel from the game

Dev-only tools for the portfolio demo reel (plan: the reel plan doc; capture test: `Inputs/reel-test/README.md` on the
inputs branch). Nothing a player sees changes: every piece is a launch switch read through `SailingArgs::Dev()`, which is
empty in Shipping, so record from a Development package. Code: `FilmMode.h`, `ReferenceCapture.h` (the `Tripod` and
`Path` presets), the capture in `SailboatPawn.cpp`, the recording loop in `SailingGameMode.cpp`. Tests:
`SailingSim.Smoke.FilmMode.*`.

## What it adds

| Switch | What it does | Why (the capture test) |
|---|---|---|
| fixed step (`-benchmark -fps=60`, or `-UseFixedTimeStep`) | `-SailingRecord=<s>` and `-SailingRecordInterval=<s>` are counted in frames (`FFilmFrameClock`): exactly round(record / interval) frames, one every round(interval / step) frames, numbered `frame_0000.png` on. The bench runs on until the last one is written. | The timed loop wrote 481 frames for 480. |
| `-SailingMotionBlur=<amount>` | Capture mode keeps that much motion blur (0.5 is a 180 degree shutter). `-SailingFilm` alone gives 0.5. Without either, capture mode stays at 0, as the reference stills need. | Capture mode set `MotionBlurAmount` to 0. |
| `-SailingEV=<EV100>` | Locks the exposure outside capture mode too (the chase rig, any view). | It was read only in capture mode. |
| `-SailingCapture=Tripod -SailingTripod=<distance m>,<height m>[,<hfov deg>[,<aim>]]` | A tripod set up off the boat's bearing (`-SailingCaptureBearing`, or to leeward; `-SailingCaptureAbsolute` for a compass bearing). Once it is set up it stays put and pans to follow her live, aimed at `aim` times her masthead height. Defaults are 40 m, 1.6 m, 26 deg and 0.45, which hold the whole J/22 from waterline to masthead in 16:9. | ShoreTele is fixed at 200 m, 3 m up and 15 deg. |
| `-SailingCapture=Path -SailingShotFile=<file>` | A keyframed camera move (below). A relative path is read from `Saved/`. If the file doesn't load, the log says why and the chase camera films instead. | |
| `-SailingFilm` | The offline quality boost: clouds traced with up to 512 samples and rebuilt over frames (`r.VolumetricRenderTarget.Mode 0`: the full-resolution mode 3 left dark stipple in the shaded cloud bases, PC on #818), the water's and Lumen's reflections at full resolution, a 200% TSR history, and on the capture camera Lumen reflection and final gather quality 2 with hit lighting. Costly, and meant only for frames written to disk. `-SailingCloudMode` and `-SailingCloudSamples` still override it. | Blocky cloud edges at 4K, and dithered stripes in the reflection under the boat. |
| `-SailingViewMode=wireframe\|lightingonly\|unlit` | A layer pass of the shot. With debug view modes, the engine's own view mode: that needs a Development package cooked with them (`package-win.ps1` passes `-DPCVars=r.ForceDebugViewModes=1` to the Development cook, #829) **and** `-DPCVars=r.ForceDebugViewModes=1` on the launch line (the game reads it at start-up). In wireframe the sail cloth isn't drawn and the sky goes black (PC test cook, `Inputs/portfolio/debugviewmodes-test/`). Without them, lighting only falls back to `ShowFlag.LightingOnlyOverride`, with the sails' insignia, number and colour taken off; wireframe and unlit log why not and stay lit. The cvar is never forced at run time: in a package cooked without the shaders that crashed on the first frame (PC on #828). The log says `Film view mode: ...`. | A cooked game refused `viewmode wireframe` (logged as set, every frame lit). |
| `-SailingCaptureHud` | Capture and film takes keep the HUD, in the chosen UI mode: `-SailingUiMode=helpful\|natural\|off` (or `-SailingHudMode=0\|1\|2`), else the saved setting (Helpful on a fresh profile). For shots that show the instruments, like the reel's helm-eye R06. Engine on-screen messages stay off. Without it nothing changes. Test `SailingSim.Smoke.FilmMode.CaptureHud`. | Capture mode always hid the HUD (`SailHud.cpp`, `SailingHUD.cpp`) and a measuring run forced the HUD to Helpful. |
| `-SailingRecordVideo[=<file>]` | Under the frame clock, the recorded frames go straight to a video file through ffmpeg (NVENC HEVC, 4:4:4 10-bit, near lossless) instead of a PNG each. Read back from the GPU in a ring of copies with no render flush; nothing is dropped (the game waits for the encoder when it has to, and the frame clock keeps every take the same). Off by default; the PNGs stay the fallback. Windows only for now. See "Video" below. | A PNG frame cost about 1.2 s at 4K (a render flush and a synchronous compress), so a full reel took ~3.5 h to capture and ~5 h to encode. |

`-SailingExecAt=<s>:<cmd>` now runs its commands through the player's console, so viewport commands (`viewmode`, `show`)
reach the viewport.

For a camera just above the water beside the hull, try `-SailingNoHullClip`: the water's drop inside the hull is worked
out per vertex, half a metre apart near the camera, so from 20 cm up the lee waterline showed a strip of hull below it.
The hull hides the water inside it from outside (it also turns off the waterline foam).

`camera.json` now records the real lens, `motion_blur` and `film_quality`.

## Shot files

A shot is one JSON file. Key times are seconds from the first recorded frame (under a fixed step this time is counted in
frames, so every run of a shot is the same). Before the first key the camera holds on it, and after the last key it holds there.

```json
{
  "frame": "boat",
  "path": "linear",
  "fov": 35,
  "keys": [
    { "t": 0, "orbit": [-100, 22, 1.8] },
    { "t": 6, "orbit": [-20, 24, 3], "fov": 32, "ease": "inout" }
  ]
}
```

- **`frame`** sets what the camera is placed against.
  - `boat` is metres forward, right and up from her, level, turning with her heading.
  - `world` is metres north, east and up from her start, with compass angles.
  - `mount` is metres forward, right and up in the hull's own frame, so the camera heels and pitches with her (a locked mount).
  - Heights in `boat` and `world` are above the still water.
- **Place:** `"pos": [x, y, z]` in that frame, or `"orbit": [bearing deg, distance m, height m]` round the boat. The orbit's bearing is off her bow in `boat` and a compass bearing in `world`. A mount can't orbit.
- **Look:** `"look": "boat"` (the default) aims at her, `"aim_up": <m>` high (a third of the masthead by default), and `"aim_offset": [pitch, yaw, roll]` frames her off centre. `"look": [pitch, yaw, roll]` is fixed in the frame.
- **Lens:** `"fov"` is the horizontal field of view, per key or once for the whole shot (40 by default).
- **Ease:** `"ease"` is `linear`, `in`, `out` or `inout` (the default), and applies to the move from that key to the next.
- **Path:** `"path": "smooth"` runs a Catmull-Rom curve through every key. The default moves in a straight line, except that two orbits go round her.

The moves the reel needs:

- **Orbit:** two `orbit` keys.
- **Dolly or crane:** two `pos` keys, closer or higher.
- **Pan:** one `pos` twice, with two `look` angles (`world` frame for a stand on the shore).
- **Locked mount:** `frame: mount` with one key.

## A run

From the PC (Development package, Ultra, 4K):

```
SailingSim.exe -benchmark -fps=60 -SailingBench=20 -SailingBenchWarmup=10 -SailingRecord=8 -SailingRecordInterval=0.0166667 -SailingFilm -SailingCapture=Path -SailingShotFile=reel/orbit-hero.json -SailingShot=orbit-hero -SailingNoGpuSlices -SailingShowCrew=0 -SailingTraffic=0 -SailingSeed=7 -SailingCinematic=1 ...
```

The frames land in `Saved/Bench/rec/` (`frame_0000.png` to `frame_0479.png`), and the log says `SailingRecord: 480 of
480 frames recorded`. Capture mode keeps the look neutral unless `-SailingCinematic=1` is given.

## Video (`-SailingRecordVideo`)

The same take, written as one video file instead of `frame_NNNN.png`:

```
SailingSim.exe -benchmark -fps=60 -SailingBench=20 -SailingBenchWarmup=10 -SailingRecord=8 -SailingRecordInterval=0.0166667 -SailingRecordVideo -SailingFilm -SailingCapture=Path -SailingShotFile=reel/orbit-hero.json -SailingShot=orbit-hero -SailingNoGpuSlices -SailingShowCrew=0 -SailingTraffic=0 -SailingSeed=7 -SailingCinematic=1 ...
```

The file lands in `Saved/Bench/rec/<shot>.mkv` (or `-SailingRecordVideo=<file>`, relative to `Saved/`), and the log ends
with `SailingRecordVideo: 480 of 480 frames in <s> s (<ms> ms a frame), ffmpeg exit 0, <file>`. The PNG path's line now
gives its wall time too (`SailingRecord: 480 of 480 frames recorded in <s> s (<ms> ms a frame)`), for comparing the two.

- **How:** when Slate has drawn the window for a recorded frame (UI included, as the PNG path's screenshot), the render
  thread copies the back buffer into one of four GPU readback textures (`FilmVideoRecorder.h`). Copies are mapped a frame
  or two later, in order, and a worker thread pipes the raw pixels to ffmpeg's stdin. The bench waits until ffmpeg has
  closed the file. PC, 600 frames at 4K Ultra: 41 ms a frame against 1,171 ms for PNGs, 98 MB against 4.6 GB, every frame
  SSIM 0.9956 or better against the PNG take (0.9988 lossless).
- **Exact (`-SailingRecordVideoExact`):** each recorded frame asks for the same screenshot the PNG path does
  (`FScreenshotRequest`, UI included) with `UGameViewportClient::OnScreenshotCaptured` bound, so the engine hands the pixels
  over instead of writing a PNG. The screenshot's render flush and readback stay (137 ms a frame on the PC); the PNG compress
  and the disk go. Same result on the PC; a fallback if a back buffer can't be copied.
- **ffmpeg:** `-SailingFfmpeg=<path to ffmpeg.exe>` (default `ffmpeg` on the PATH). Before the take the game runs a
  two-frame test encode with the same settings; if that fails (no ffmpeg, no encoder, NVENC refused) the log says why and
  the take writes PNGs as before.
- **Encode:** by default `-vf scale=out_color_matrix=bt709:out_range=tv,format=yuv444p16le -c:v hevc_nvenc -preset p7
  -tune hq -rc constqp -qp 12 -profile:v rext` with BT.709 tags. `-SailingRecordLossless` uses NVENC's lossless tune
  instead. `-SailingFfmpegArgs="<args>"` replaces all of the encode settings (for example `"-c:v libx265 -crf 6 -pix_fmt
  yuv444p10le"`).
- **Pixels:** the exact path gives 8-bit BGRA, as the PNGs. The default path takes 8-bit BGRA/RGBA and 10-bit RGB10A2 back
  buffers; an HDR (float) one stops the video with a log line. The window must keep its size through the take.
- **Not yet:** the Mac (no NVENC; the switch logs and writes PNGs), the audio (`-SailingRecordAudio` still writes its own
  wav), and dropping the end-of-bench screenshot (one PNG, after the take).

Diagnosis (#925's frame offset): `-SailingRecordLog` writes one `SailingRecordLog:` line per recorded frame (bench frame,
sim and render time, camera and boat in the map frame, the water's short-wave pair, workers in flight and wake clock), and
`-SailingRecordStallMs=<ms>` makes the game thread sleep after each recorded frame, so a video take can be given the PNG
path's wall time. Diff two takes' lines to find what follows the wall clock. With `-SailingRecordLog` the picture also carries a stamp (top
left: bench frame, engine frame, render time, drawn on the Game show flag's canvas), and the exact video path logs the engine
frame each screenshot was asked for and came at, so each path's frame can be read off its own pixels.

Checking a video take against the PNGs (same package, seed and shot), frame by frame: `ffmpeg -i take.mkv -framerate 60
-i rec/frame_%04d.png -lavfi "[0:v]settb=1/60,setpts=N[a];[1:v]settb=1/60,setpts=N[b];[a][b]ssim=stats_file=ssim.log" -f
null -` (ssim's All, every frame 0.995 or better). Renumber both inputs on one time base: the filter pairs frames by
timestamp, and Matroska keeps them in whole milliseconds, so at 60 fps a third of the video's frames (2, 5, 8, ...: 33 ms
against 33.3) were paired with the neighbouring PNG. That pairing, not the recorder, was #925's "every third frame".

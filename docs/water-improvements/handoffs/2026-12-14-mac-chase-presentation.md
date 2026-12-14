# Mac live and frozen chase camera with display timing

Work item W01-02. The diagnostic is prepared for the first session after Ben resumes the Mac. No game session or profiler capture was started during preparation. Use the isolated tooling branch codex/water-mac-presentation. The comparable game revision is cb0971d3e with the ring and hull-patch logging from 6fcd2ea1f. The recorded branch base is f3b05f316. Keep the release queues on their approved PR heads.

## To the Mac operator

Open the complete diagnostics worktree on codex/water-mac-presentation. A separate full checkout with LFS assets is needed, as for the previous visual tests. If one has to be created, use a distinct directory under the normal Codex worktrees root and keep the release checkout open only for its own work. Run this after the Mac is available.

```sh
bash Tools/water/mac-chase-presentation.sh windowed
```

The runner builds the Development editor, launches the J/22 on Lake Ray Hubbard, and attaches Instruments Game Performance to that specific process. The boat holds while Instruments comes up. Release to the driver only after both the recorder and the game confirm readiness. If macOS requests profiling access, have the user approve it and verify the Instruments log. Repeat with `fullscreen` if the windowed capture suggests a presentation difference and the Mac slot is available. Keep hardware, display refresh, VSync, lighting, wind and game revision documented. The windowed run uses 1440×810, 100% internal scale, High, 15 kn, no traffic, CPU water, and VSync on.

Ready message for Ben:

> The boat is sailing. Move the mouse to start. Orbit, reverse direction and zoom for 22 seconds. The world then freezes automatically for 22 seconds. Repeat the same movements. Press **F6** immediately after a hitch. Use **Fn–F6** if your keyboard uses media keys. The marker is silent and the game saves and closes automatically. Please leave it open until it exits.

The F6 path records a timestamp and frame number in memory and emits an Instruments signpost. It calls no screenshot or overlay code. The phase labels appear only when the run changes phases. Confirm the first few frames around each marker contain no screenshot events. Camera input should feel like the previous manual pass. If the game exits gracefully early, the operator keeps the engine samples and whatever part of the trace has been recorded. A forced kill can lose in-memory data. The isolated source patch is reversed at exit. The diagnostic build remains in that isolated checkout until rebuilt.

## What to save and compare

The per-run directory normally contains `game.log`, `engine-frames.txt`, `engine-frames.csv`, `engine-summary.json`, `presentation.trace`, `presentation-toc.xml`, and the build and Instruments logs. The launcher prints its exact directory. Save the trace and any exported samples as artifacts outside Git. In the Git handoff, give the exact SHA, capture mode, device and refresh rate, which phases completed, mark frames and conclusions.

Open the trace's **Points of Interest**, **Metal Application** and **Display** tracks. Find `Chase Live`, `Chase Frozen` and each `Chase Hitch` signpost. Join using the frame number and monotonic game clock in the signpost. Inspect the presented drawable intervals and nearby display refresh events around each mark. A vertical sync by itself does not prove the game presented a new image. If the trace exposes refresh timing but lacks app presentation attribution, label it as display timing only. If only the engine files are saved, report that limitation.

For each mark inspect the preceding second and nearby unmarked controls. Compare camera motion, elapsed and wall intervals, boat drawn time and pose fallback, short-wave and wake clocks, water-ring moves and foam scheduling time. The foam field is when the update was scheduled. It does not establish when a new texture reached the screen. Thread and GPU columns are the latest published counters and can lag the sampled game tick. Compare boat and water motion visually wherever capture evidence is available. Keep the post-stall water recovery and GPU hull-patch decisions separate.

The installed Xcode exposes the Game Performance template and a recording-start notification. The tooling does not use engine frame intervals as a substitute for display presentation timing.

[Apple’s Game Performance guide](https://developer.apple.com/documentation/Xcode/Analyzing-the-performance-of-your-Metal-app)

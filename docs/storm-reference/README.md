# Storm reference set

Storm plan step 0 (the Claude Doc "Storm visuals: deep dive and improvement plan", Dec 2026). Eight fixed storm views, shot
the same way on Medium, High and Ultra, before and after every storm change: a still, a 10 second clip and the time of
every frame. Bean's bar is real footage of boats in storms, and most of the storm plan is about motion, so the clips matter
as much as the stills.

## The eight views

`scripts/storm-reference-views.txt` holds them (name and game arguments), read by both machines' scripts.

| View | What it shows | How |
|---|---|---|
| shelf-arriving | The shelf cloud coming at you, about 2 km off | Lake thunderstorm, front held 200 s back, chase camera looking toward it |
| under-deck | Under the dark deck as the front passes | The gate's storm view (weather time 200 s) |
| rain-core | Inside the rain core | Weather time 330 s, low camera |
| lake-gale | The outflow's strongest gusts on open water | Weather time 165 s, low camera looking downwind |
| shore-trees | The storm at the shore: trees, reeds, docks | The club slip (Leave the Dock), weather time 170 s |
| night-strike | A storm at night with lightning | 9 pm, weather time 260 s; plus a still with a strike held at half a flash |
| gulf-gale-helm | The Ocean gale from the helm | Gulf passage, `-SailingOceanGale` (35 kn from 160 deg, its 3.5 m sea) |
| gulf-gale-air | The same gale from the air | Camera 60 m off, looking down 18 deg |

`-SailingOceanGale` (new with this set) runs the Conditions screen's Ocean gale card without the menus: with
`-SailingWeather=Mistral` on an open sea world the gale holds and its sea comes from the card's 160 deg (or
`-SailingWindFrom`). Plain `-SailingWeather=Mistral` blows from 320 deg, off the Texas coast, and the big sea never arrives.

Lightning stays on in every view. Its strikes are seeded, so two runs of the same build see the same strikes.

## Running it

Mac: `scripts/storm-reference.sh <label> [tiers]` (default Medium High Ultra) on the packaged build. It takes the Mac lock
(`scripts/mac-lock.sh`) for the whole run: about 2.5 hours with clips (a clip's 300 screenshots are the slow part),
20 minutes with `NO_CLIPS=1`. `ONLY=under-deck,rain-core` runs some views; `EXTRA=-SailingNoChurn` adds a switch to every
run, for a before and after from one build. High is benched at full resolution, as in the gate.

PC: `scripts\windows\storm-reference-win.ps1 -Label <label> [-Tiers Medium,High,Ultra] [-ResX 3840 -ResY 2160]`, with
`-Only`, `-NoClips` and `-Extra` for the Mac's `ONLY`, `NO_CLIPS` and `EXTRA`.

Both write `Artifacts/storm-reference/<label>/`:
- `stills/<view>-<tier>.png` (and `night-strike-flash-<tier>.png`)
- `clips/<view>-<tier>.mp4` (H.264, 30 frames a second of game time, 1280x720; needs `ffmpeg`, else a GIF on the Mac and
  the zipped frames on the PC)
- `frames/<view>-<tier>.frames.csv` and `.bench.json`
- `summary.csv`, `summary.md`: fps, median, p99 and worst frame, hitches over 33 ms, GPU slices, and the gate floors
  (Medium 60, High 45; Ultra is a record)
- `sheet.jpg`: every still on one page

Copy the folder to the inputs branch (`Inputs/bench/storm-reference-<label>/mac/` and `.../pc/`) for the cloud threads.

Compare two sets: `python3 -I scripts/storm_reference.py compare <before> <after>` prints each view's frame time before and
after, the number the storm budget ledger (`docs/storm-budget/`) records as "spent". The clips use the film mode's fixed
step (`-benchmark -fps=30`, `docs/film-mode/`), so a clip shows 10 s of game time however slowly the screenshots go; its
frame rate means nothing, which is why frame times come from the separate measured run.

`python3 -I scripts/storm_reference.py --self-test` checks the summary maths offline.

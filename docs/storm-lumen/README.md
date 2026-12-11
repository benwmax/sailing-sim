# Storm Lumen: Lumen's diffuse GI off under the storm deck on High

The storm view sat on its High floor of 45 fps, reading either side of it from run to run (44.7 to 45.6 in one session,
Nov 2 2026). That spread was the same before and after the merges first suspected. The view is GPU bound, and Lumen's
diffuse GI is about 1.7 ms of its frame.

Under the storm deck the light is the deck's flat overcast. The GI adds nothing the skylight doesn't show, so on High
`ASailingEnvironment` turns Lumen's diffuse GI off past 0.7 cloud darkness and back on under 0.6. The gap keeps the edge
from flickering. It is put back in `EndPlay`. Ultra keeps the GI. Medium and Low aren't touched.
`-SailingFullStormLumen` keeps the GI on, to compare.

Since Dec 2026 the GI is switched per view (the `LumenGlobalIllumination` show flag), not through
`r.Lumen.DiffuseIndirect.Allow`: see "The switch hitch" below. `-SailingClassicStormLumen` brings back the old route.

## Probes (main's package, one session, storm High, each alternating with the baseline at 44.7 to 45.6)

| Probe | fps | Lumen ms |
|---|---|---|
| Baseline | 44.7, 44.9, 45.4, 45.6 | 1.9-2.4 |
| `r.Lumen.ScreenProbeGather.DownsampleFactor=32` | 45.1, 44.7 | 1.9 |
| `r.Lumen.ScreenProbeGather.TracingOctahedronResolution=4` | 44.9, 45.4 | 1.9-2.2 |
| GI scalability Medium (`-SailingGI=1`) | 45.5, 45.2 | 1.6-1.7 |
| `r.Lumen.DiffuseIndirect.Allow=0` | 46.9, 47.1, 47.7, 47.3 | 0.3-0.4 |

Only turning the GI off buys a frame.

## The change (one package, one session, High, with it and with `-SailingFullStormLumen`)

| View | With | Without |
|---|---|---|
| storm | 48.0, 47.0 | 45.3, 44.8 |
| helm-eye (control) | 57.9, 55.6 | 58.3, 56.6 |
| crew (control) | 46.2, 46.2 | 46.7, 46.2 |
| storm, no random lightning (still) | 47.4 | 44.8 |
| storm at dusk, 17:40 (still) | 58.0 | 52.3 |
| storm, held flash (still, `-SailingFlashHold`) | 47.4 | 43.9 |

## Stills (with the change on the left, without on the right)

Random lightning is off for the day and dusk pairs. A flash lights the scene white at random moments, which made an
earlier pair look different for no reason. `-SailingFlashHold` (a stills-only flag) holds the storm's first strike at full
flash, so the flash pair shows the scene lit by lightning.

| With | Without |
|---|---|
| ![](stills/day-new.jpg) | ![](stills/day-old.jpg) |
| ![](stills/dusk-new.jpg) | ![](stills/dusk-old.jpg) |
| ![](stills/flash-new.jpg) | ![](stills/flash-old.jpg) |

## The switch hitch (Dec 2026)

On High the game froze for about a third of a second when a storm deck broke up, and again at a storm session's first
switch. The Mac measured it on main `79074a1df` (job phitch: deck-breaking run at weather time 420, 130 s, demo on, High
100%, the gate's storm camera, Dec 10 2026):

| Frame | Length | What it is |
|---|---|---|
| A | 92 ms | game thread: `SetStormLumenOff` setting `r.Lumen.DiffuseIndirect.Allow` 0 to 1, which runs `FGlobalComponentRecreateRenderStateContext` (24 ms tear down, 59 ms rebuild) |
| B | 133 ms | render thread: `PrepareDistanceFieldScene` 64 ms, `RHI_Translate` 52 ms |
| C | 67 ms | `UpdateAllPrimitiveSceneInfos` 33 ms, ray tracing geometry 16 ms |
| session start (GI off at sim 0.16 s) | 167, 142 ms | the same rebuild, in the bench's warm-up |

**Cause.** `r.Lumen.DiffuseIndirect.Allow` is a scalability variable. Its change callback in the engine
(`LumenDiffuseIndirect.cpp`) is an `FGlobalComponentRecreateRenderStateContext`: every component in the world drops and
rebuilds its render state, and the renderer takes every primitive in again. At 0 the engine also frees Lumen's surface
cache, so the GI came back from nothing.

**Change.** `SetStormLumenOff` now sets `ShowFlag.LumenGlobalIllumination` to 0 under the deck and 2 ("no override")
after it (`StormLumen.h`). The engine applies that variable to the game viewport's view family every frame, the flag is
accessible in shipping builds, and `ShouldRenderLumenDiffuseGI` reads it beside the scalability variable, so the renderer
takes the same branch as before (no diffuse GI, the same AO and reflection fallbacks) with nothing rebuilt. If a build has
no such variable, the game viewport's own show flag is set instead (the log line says which). The game never writes
`r.Lumen.DiffuseIndirect.Allow` now, except with `-SailingClassicStormLumen`.

Expected from reading the engine (measured below): frame A gone; most of B and C gone; the surface cache kept through
the storm, so GPU memory under the deck stays at its fair-weather level and the GI comes back from its last state. The
global distance field stays alive under the deck (it is updated every frame there), so no refresh is left when the GI
returns. Do not reach for `r.AOGlobalDistanceField.DetailedNecessityCheck`: changing it rebuilds render state itself.

Log lines (traces and the hitch checks find the switch by them): `Storm Lumen: diffuse GI off under the deck (cloud
darkness 0.71) via ShowFlag.LumenGlobalIllumination` and `Storm Lumen: diffuse GI back on (cloud darkness 0.59) via ...`.

Tests: `SailingSim.Visual.StormLumen.Rule` (the 0.7 / 0.6 edges), `.Route` (across a darkness ramp the scalability
variable never changes and the show flag follows the deck; the classic route still writes only the scalability variable),
`.Actor` (the environment's switch and `EndPlay` put the show flag back and leave the scalability variable alone).

### Mac and PC numbers

**Steady cost and look under the deck, per-view route against the old one** (Mac job pgi, no build: main `79074a1df`'s
package, before #930; the gate's storm view, High, 12 s, demo on, warm-up plus 5 alternating rounds):

| Config | fps | GPU ms | p99 ms |
|---|---|---|---|
| A: default (the old route, `r.Lumen.DiffuseIndirect.Allow`) | 45.1 | 21.25 | 25.9 |
| B: `-SailingFullStormLumen` with `ShowFlag.LumenGlobalIllumination=0` from launch (the per-view route, held) | 45.2 | 21.18 | 25.8 |
| C: `-SailingFullStormLumen` (GI on) | 41.0 | 23.13 | |

B equals A in cost, and the stills (no demo, TWA 100, lightning off) are the same picture by eye.

**What Storm Lumen is worth today** (Mac job pgi2, main `69b4042b4` with #930; same view and method): default 52.5 fps /
18.08 ms GPU (p99 22.5), `-SailingFullStormLumen` 46.6 fps / 20.22 ms (p99 25.5). Keeping the GI on under the deck costs
5.9 fps and 2.1 ms on High, lands under the storm budget's 47 fps rule, and changes the look (Lumen reflections return on
the water). Medium 72.6 against 72.9, untouched. So the switch stays on High (storm research thread's call, Dec 11).

**The switch hitch, PC** (W931, head `79dd1d9bd` against main `5bb863aef`, Windows package; lake thunderstorm, launch 1,
hour 16, demo, TWA 100, CamYaw 200, CamPitch -8, seed 7, crew and traffic off, weather time 420, 130 s, BenchTrace, 3 s
warm-up, 1080p, ScreenPct 100, High):

| Window | Head | Main |
|---|---|---|
| "back on" (deck breaking, about 75 s): frames over 33 ms, longest | 1, 86.9 ms | 3, 267.3 ms |
| "off under the deck" (t 0.1 s): inside the start-up hitches, no reading | max 303 ms | max 500 ms |
| whole run after 1 s: frames over 33 ms | 7 | 12 |
| average fps, p99 | 81.0, 17.18 ms | 82.3, 17.55 ms |

Ultra: no Storm Lumen lines on either build (75.3 against 73.1 fps). MSVC clean; `SailingSim.Visual.StormLumen.*` 3/3.

**The switch hitch, Mac** (p931, head `79dd1d9bd` against main `79074a1df`, the same deck-breaking run, demo, High 100%,
3 alternating pairs): longest frame within 2 s of "back on": head 25.4, 25.1, 26.1 ms; main 135.3, 124.0, 126.2 ms (a
91 ms game-thread frame then a 12x ms render frame each run). "Off under the deck" at t 0.2 s lands in the load frames on
both (167 to 209 ms). A run that starts in fair weather (weather time 60, 450 s, Lumen warm before the deck): GI off at
64.2 s, longest frame within 2 s head 27.6 ms against main 118.4 ms; GI back on at 434.5 s, head 31.7 against 221.9 ms.
In a traced run the global distance field is updated every frame under the deck (about 0.17 ms: sky light distance field
AO, which the renderer uses with Lumen GI off, ray-traced distance field shadows and the water's distance field shadow), so
it stays warm and is not rebuilt when the GI returns.

The PC's one 87 ms frame at "back on" did not reproduce on the Mac. The PC's run starts under the deck, so Lumen's passes
first run at the switch; a run that starts in fair weather is the check for it.

**Steady cost** (p931, gate's storm view, High, warm-up plus 5 alternating rounds): head 44.7 fps / 21.42 ms GPU (p99
26.0) against main 44.8 / 21.32 (p99 27.9): the same.

**Other views**: film mode logs both switches through the show flag; `HighResShot 2` under the deck (2880x2160) shows the
same GI-off picture as the normal frame.

### A storm arriving mid-session looks a little darker than before (a visible change)

On main, switching `r.Lumen.DiffuseIndirect.Allow` off in mid-session left a state that a session loaded under the deck
never shows. Main's live toggle settles on a stale, too-bright lighting state; the cause is not known. It is not a different
set of render passes: the pass lists are identical in every state (Mac p931d). A run that holds the GI off from load to the
same shelf matches this change's live switch within 0.5 luma, while main's live switch reads 7 to 9 brighter on the boat,
brighter even than main's own GI-on picture. So a storm that arrived during play looked brighter under the deck than the same storm loaded directly (Mac p931w: water luma at weather time 153 to 163,
live switch 37 to 45 on main against 35 to 38 loaded; head live 35 to 40 against the same 35 to 38 loaded). The per-view
switch reaches the loaded state. So with this change a storm that arrives during play is about a tenth darker on the boat
(boat box luma 70 against 79 at +10 s and +20 s after the switch) and a little darker on the water than on main, and the
sails a light grey rather than white. Stills, gate pictures and sessions loaded under the deck are unchanged.

Cost of that state: in two traced shelf runs (weather time 100, 90 s, demo, High) main's brighter mid-session state ran
about 0.6 ms cheaper after the switch (frame 20.60 against 21.20 ms, GPU 19.68 against 20.27); in the 450 s fair-weather
run main averaged 22.93 ms against 21.45 over the whole run. The gate's storm view loads under the deck, so it is not
affected either way.

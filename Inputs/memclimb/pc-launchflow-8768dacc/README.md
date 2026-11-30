# Launch-flow smoke on main 8768dacc (Dev package), PC, Nov 29 2026: first run

`Packaged\Windows-8768dacc`, 1920x1080 windowed, `-SailingNoGpuSlices -SailingShowCrew=0`, keys only through
`-SailingUIScript` (no synthetic input), a fresh profile (Bean's Saved held aside, restored 7B5CA7BE after). Exit 0, 256 s.
Every step's result is in `ui-script.txt`; stills (1280 wide WebP) for each screen.

| Screen | Expect | Key sent |
|---|---|---|
| FirstLaunch (Blue Heron card) | ok | Down to "Skip to the menu", Enter |
| Title | ok | Enter (Sail) |
| World | ok | Enter |
| Launch | ok | Enter |
| Boat | ok | Enter |
| Conditions | ok | Enter |
| Mode | ok | Enter |
| Loading | **MISSING (on Mode)** | |

**Why it stopped on Mode: my script, not the game.** On Mode the focus is the "Free sail" card (already ticked), and
Enter re-chooses it; Cast off is a separate button in the summary bar below the cards (`lf-07-mode.webp`). So the
world never loaded, and the "sailing" stills show the Mode screen. Every screen up to Mode advanced and drew.

**Errors:** none from the menus. The two engine ensures at the first frame (PSO precache, OriginMax) that every run on
this PC logs, plus an RHI breadcrumbs line printed with the first one.

**Rerun queued** after the PR queue (`lf2.ps1`): the same script with Down x4 from the card to Cast off, a still of where
the focus lands, then Enter, the load, cast off and about three minutes of sailing.

## Run 2 (Nov 29, `lf3.ps1`): `run2/`

The same package, settings and fresh-profile handling as run 1, plus the package's own `Saved\SaveGames` held aside first
(it had run 1's profile.json) and put back after. Bean's Saved restored 7B5CA7BE. Exit 0, 868 s, 13 stills, every step in
`run2/ui-script.txt`.

**The menu path did not run: the title screen opened with Continue on top.** The first-launch card drew (`lf-01`), Down
then Enter left it (both handled by a button) and the title came up. This time the title had a **Continue** row first
("J/22 · Rush Creek Yacht Club"), with the focus on it, and a "Last session · Nov 29 · Career" card on the right ("Drill 1,
Leave the dock, was in progress"). Run 1's title, from the same build and the same keys, began with **Sail** (`lf-02-title`
in each folder). So the script's Enter on the title meant Continue, which loaded the J/22 Leave the Dock drill
directly. Every later WaitFor (World, Launch, Boat, Conditions, Mode) timed out after 120 s and its Enter went to the
loading screen or the HUD. The stills named world/launch/boat/conditions/mode show the loading screen and the drill.

- The profile written at the end has `lastSession` saved at 04:48:31.78 UTC, the moment of that Enter. So at the time
  of `lf-02` the title had a last session to show, though the profile started empty. I can't tell from here where it
  came from. The card and the Continue row were already on screen before any session had begun, which looks like a
  real first-run bug worth a look: a new player who picks "Skip to the menu" shouldn't be offered Continue. It could
  also be that Down did not move to Skip, so "Start your first job" was chosen, wrote the first lesson as the last
  session and went back to the title. Either way it is in the game, not in the hold-aside.
- Sailing part: the drill loaded fine (`lf-09`, `lf-10`) and ran about 3 minutes. The boat stayed tied up (no cast-off
  key in the script, so `lf-11`/`lf-12` are the marina at 0.0 kn), so this run gives no memory-while-sailing figure.
- Errors: only the two engine ensures every run on this PC logs at the first frame (PSO precache, OriginMax).

To get the full path next time, the script can send Up/Down to a named row instead of trusting the first row (for
example, on Title: Down until "Sail" is focused), and then T after Hud to cast off before the sailing waits.

## Runs 3 and 4 (Nov 30, `lf4.ps1` and `lf5.ps1`): `run3/`, `run4/`

The same package. Bean's Saved and the package's `Saved\SaveGames` were held aside for each pass and put back after
(Bean's Saved 7B5CA7BE after every pass). Each run has a pass A (first-launch card and title only, with the script's
`Log` step) and a pass B (the full path, memory every 15 s in `memory.csv`). Steps are in each pass's `ui-script.txt`.

### Why the title showed Continue (pass A, both runs)

The `Log` step on the first-launch card, before any key, prints:
`no save at …/Saved/SaveGames/profile.json: migrated GameUserSettings.ini (version 0); last session yes, world 0, launch 0, boat 0, mode 1`.
With no profile.json, the game migrates the old settings from the package's `Saved/Config/Windows/GameUserSettings.ini`.
That file still holds a last session from earlier runs on this package, so the title has a Continue row. The hold
only covered SaveGames, so these runs weren't truly fresh. A new player has no GameUserSettings.ini, so they'd see no
Continue. "Skip to the menu" isn't the cause: Down then Enter on the card both work (`lfa-01/02/03`).

One thing for the game, though: after a version-0 migration the first-launch card still shows (the profile counts as
new) and a last session comes back with it. Next time I'll hold Config aside too.

### Run 3 pass B: every menu, then stuck on Mode

Title (1 Down to Sail), World, Launch, Boat, Conditions and Mode were all `ok`, with every Enter handled. On Mode, Down
x4 went from the card to the Mode row to Learning tips and stayed there. Enter on Learning tips is unhandled, so the
world never loaded. The only key that casts off on Mode at 8768dacc is `Gamepad_Special_Right`
(SailFrontEnd.cpp:631); otherwise it's the mouse on the Cast off button (:1697). **A keyboard-only player can't reach
Cast off with Up/Down from the left column** (`run3/passB/lf-07b-castoff-focus.webp`). That's worth checking in the game.

Its memory is for idling on the menus: private 42 MB at launch, then about 9.9-10.0 GB (max 10,007 MB), working set
about 3.8 GB.

### Run 4 pass B: the full path to sailing

The same, but Mode sends `Gamepad_Special_Right` (a scripted Slate key, not OS input). Steps: Loading `ok`, LoadingDone
after 20 s, Enter, Hud `ok`, T (cast off) handled, then 5 min of sailing. The J/22 was close-hauled on port at 5.5 kn,
light traffic, and a Rule 12 give-way card showed for a Tern on the starboard quarter (`run4/passB/lf-13-sail-5min.webp`).
Exit 0, 414 s.

**Memory while sailing: no climb.**

| time (s) | 0 | 15 | 61 | 122 | 183 | 243 | 304 | 365 | 395 |
|---|---|---|---|---|---|---|---|---|---|
| private MB | 42 | 10,151 | **10,197** (max) | 10,003 | 10,055 | 9,976 | 9,969 | 9,897 | 9,946 |
| working set MB | 62 | 3,918 | 3,863 | 3,889 | 3,940 | 3,895 | 3,848 | 3,806 | 3,855 |

Private bytes sit at about 10.0 GB from the first 15 s (front end) to the end, drifting down about 250 MB after the
first minute. The working set holds at 3.8-3.9 GB. The menus alone already take about the same (run 3), so nearly
all of it is committed at startup, not while sailing.

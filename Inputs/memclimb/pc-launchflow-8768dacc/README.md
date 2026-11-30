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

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

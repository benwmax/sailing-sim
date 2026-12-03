# The game menu (HUD coaching plan, slice 3)

Bean, Dec 2 2026: a global game menu, separate from the system menu that pauses, saves and quits, on Tab as in many PC
games. It holds the sections you look up while sailing; hotkeys open it on their section; more sections can be added.

## What it is

- **Tab** (or a tap of the controller's **View**) opens it. Tab, Esc, View or B close it. It opens again on the tab it
  was closed on.
- **Q / E** (LB / RB) move between tabs, round the ends; a click on a tab goes to it.
- **Esc** and the controller's **Menu** button keep the pause menu (resume, restart, settings, quit). Tab used to open
  the pause menu too; a key list saved before this change has Tab moved over (`USailingInputSettings::AddMissingActions`),
  and View's tap moves from the controls card (which keeps `/`).
- It pauses the sail, except in a race (`SSailFrontEnd::GameMenuPauses`). The tab strip says "Paused" or "Still sailing".

| Tab | Page | Hotkey |
| --- | --- | --- |
| Lesson | The lesson running: its steps with the one in hand marked and the done ones ticked off, each step's coaching, and the briefing's goal, why, calls, what good looks like and common mistakes. A first-job scene or a free sail says so. | none |
| Chart | The coast's NOAA chart, drawn by the HUD under the menu (`ASailingHUD::DrawChart(..., true)`). Drag or the left stick moves it, the wheel or the triggers zoom, C or Y goes back to her, O and I are the GPS and clearing the plot as on the water. Bearings are still taken on the water (U). The lake says it has no chart. | P (pressed on the tab: closes) |
| Logbook | The Logbook screen (totals, sails in the book, this sail's page). The triggers turn its pages. | Y |
| Controls | The Controls screen (rebinding). Y rebinds a controller button (Tab closes the menu here). | none |

## Adding a section

1. Add a screen to `ESailScreen` (append it) and a builder in `SSailFrontEnd::Build`.
2. Add a row to `SSailFrontEnd::GameMenuTabs()`: the screen, its label and the boat command whose key opens it, if any.
3. If a key should open the menu on it, route that command in `ASailboatPawn::OnButton` to
   `ASailingHUD::OpenGameMenu(int32(ESailScreen::<It>))`.

The builder's header is `ScreenHeader(...)` (nothing in the game menu: the tab strip names the page). Slice 4 adds the
Handbook this way.

## Stills

`-SailingFrontEnd=GameMenu -SailingGameMenuTab=<Lesson|Chart|Logbook|Controls>` opens it four seconds in, like Pause.
With `-SailingWorld=1` for the Chart tab, and `-SailingDrill=<id>` for a Lesson tab with a lesson in it.

## Tests

`SailingSim.UI.GameMenu.Tabs`, `.Keys` and `.Widget`; `SailingSim.UI.EscOpensMenu`, `SailingSim.UI.PadNoCollisions` and
`SailingSim.UI.PhotoFreeFly.Input` follow the moved keys.

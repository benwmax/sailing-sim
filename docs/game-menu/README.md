# The game menu (HUD coaching plan, slices 3 and 4)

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
| Handbook | The sailor's handbook (slice 4, below): every tip met so far by ASA topic, and the glossary. | none (the "Why" of a tip opens it there) |
| Controls | The Controls screen (rebinding). Y rebinds a controller button (Tab closes the menu here). | none |

## Adding a section

1. Add a screen to `ESailScreen` (append it) and a builder in `SSailFrontEnd::Build`.
2. Add a row to `SSailFrontEnd::GameMenuTabs()`: the screen, its label and the boat command whose key opens it, if any.
3. If a key should open the menu on it, route that command in `ASailboatPawn::OnButton` to
   `ASailingHUD::OpenGameMenu(int32(ESailScreen::<It>))`.

The builder's header is `ScreenHeader(...)` (nothing in the game menu: the tab strip names the page). Slice 4 adds the
Handbook this way.

## The Handbook (slice 4)

The plan's "one line on the water, the paragraph ashore": every learning tip that came up with tips on is kept, with its
whole text, under its ASA topic (`SailHandbook::Topics()` in `Handbook.h`: points of sail, trim, docking, rules of the
road, safety, weather, navigation, lights, knots). The list is on the left, the page picked on the right; moving through
the list (keys, stick, hover) turns the page, and a page seen is read. Tips not read yet carry a **New** pill. A
**Came up today** section lists this sail's tips first. Under each tip, **Words in this tip** explains the glossary words
it uses.

- **G** or the pad's **X** swaps the list to the **Glossary** (53 plain-language meanings, A to Z) and back.
- It is also the pause menu's **Handbook** item (a screen of its own there, with Esc going back).
- `ASailingHUD::OpenHandbook(TipId)` opens the game menu on a tip's page: the "Why" key of slice 2 calls it.
- The save keeps `progress.handbook.seen` and `.read` (tip ids, `docs/save/`). The pawn files a tip when the coach shows
  it (`ASailboatPawn::UpdateLearning` -> `SailHandbook::NoteShown`); today's list starts empty at each sail's BeginPlay.
- The glossary lives in code (`SailHandbook::Glossary()`, `Handbook.cpp`) so the tab needs no content change: a term is a
  name, a meaning and the lower-case forms that find it in a tip (whole words, two-word and hyphenated forms allowed).
  The meanings defer to the lessons' wording; it can move to `Content/Learning` later (that file needs Bean's label).
- A tip's list title is its head (`TitleOf`, slice 2's headline), or the text's first clause for content without one; a
  repeated head in one section is numbered ("Jib luffing (2)").

## Stills

`-SailingFrontEnd=GameMenu -SailingGameMenuTab=<Lesson|Chart|Logbook|Handbook|Controls>` opens it four seconds in, like Pause.
With `-SailingWorld=1` for the Chart tab, and `-SailingDrill=<id>` for a Lesson tab with a lesson in it. For the Handbook,
`-SailingHandbookSeen=all|<n>` files every tip (or the first n) as met on this sail, and `-SailingHandbookTip=<tip id>`
opens on that tip's page.

## Tests

`SailingSim.UI.GameMenu.Tabs`, `.Keys` and `.Widget`; `SailingSim.UI.Handbook.Content`, `.Sections` and `.Widget`;
`SailingSim.Save.RoundTrip` (the handbook lists); `SailingSim.UI.EscOpensMenu`, `SailingSim.UI.PadNoCollisions` and
`SailingSim.UI.PhotoFreeFly.Input` follow the moved keys.

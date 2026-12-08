# Keymap of Dec 8 2026

Bean approved all of the keyboard proposal on Dec 8 2026 ("Approve all, ship Dec 18"). The audit and the research
behind it are in the plan page (artifact GKUj3ABy8hXrVeyG137JJA, audited main 8d9445798).

## What moved

| Command | Before | Now | Why |
|---|---|---|---|
| Mainsheet trim / ease | W / S | W / S and Up / Down | the right hand on the arrows can sail alone |
| Hike out / move in | F / V | Space / Left Ctrl | jump and crouch in nearly every game |
| Dock lines | T | F | F is the "use" key |
| Change view | F5, middle mouse | V, F5, middle mouse | V is the camera key in racing and flight games |
| Helm view | \ | End, \ | flight sims' cockpit key; \ is awkward on many layouts |
| Chart | P | M | M is the map |
| Reef | M | R | R for reef |
| Reset the boat | R (instant) | Backspace, held 1 s | a slip can't end a run |
| Photo mode | 9 | P | photo mode in racing games |
| Ship's log | Y | J | J for journal |
| Board / keel | J | K | K for keel |
| Difficulty | K | no key (Settings) | it changes the physics help, so it is not a hotkey |
| Tip why / last tip / lesson steps | ; ' Home | F1 F2 F3 | F1 is help |

Shift stays free while sailing (Steam's overlay is Shift+Tab; five Shifts start Sticky Keys). The prologue's station
layer is unchanged (Space crew action, F next station): those keys only act at a station.

On a controller, A rights a capsized boat (`SailingBindings::RightingPadKey`: Righting's own button if the player gave it
one, else the backstay's ease button), polled by `ASailboatPawn::PollPadRighting` only while capsized.

## Saved key lists

`USailingInputSettings::KeymapVersion` (written with the list; 0 in an ini from before) makes `AddMissingActions` run
`SailingBindings::MoveToKeymap` once: each row still on its old default moves to the new key if nothing else in its layer
holds it; a key the player chose is never moved. If a new key is taken, the row keeps its old key, and any move in the same
chain that took that old key goes back too (the wrist compass on R keeps the reef on M, so the chart keeps P and the photo 9).
Added keys (arrows, V, End) only join a row that still has its old default.

The Controls screen has "Classic keys" beside "Restore the defaults": `SailingBindings::ClassicKeys` (the moves reversed,
the difficulty back on K).

## Text

Every on-screen key name reads the live bindings (`SailingBindings::Label`): the capsize line and toast, the pause menu's
Restart and Photo rows, the camera note, the Mode screen's Cast off (F, or the controller's Menu), the controls card (now
with the helm view, without the difficulty). The old "Tab settings" lines say Esc.

## Tests

`SailingSim.UI.Keymap.Defaults`, `SailingSim.UI.Keymap.Migration`; updated: `SailingSim.UI` key and rebind tests
(CoachQueue, UITests, OceanTests rebind, PhotoMode).

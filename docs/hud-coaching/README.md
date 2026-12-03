# HUD coaching: tips you can read, steps that get out of the way

Bean, Dec 2 2026: in UI Helpful the tip box came and went too fast, said too much and looked poor, and the lesson panel
never went away. Plan: the "HUD coaching plan" artifact (v2, Parts 4 and 5). Bean's decisions: the whole redesign goes into
the Dec 11 release in slices; trim advice lives only in the telltale panel; "Why" pauses the game in lessons and free sail,
never in a race; the lesson panel folds to one line; the handbook later lives in the game menu's Logbook side.

## Slice 1: timing, one queue, the fold (code only)

**One message queue** (`UI/CoachQueue.h`, `SailCoach::FQueue`, plain C++ so the tests run it on their own clock). The tip
card's three sources go through it: the coach's live conditions (`SailingCollectTips`, passed every look with `SetLive`), the
learning coach's event tips (`learning-tips.json`, every pick from `FLearningCoach::RecentPicks`) and a lesson step's
coaching line (once, on the step change).

| Rule | Value | Was |
| --- | --- | --- |
| A message stays | 4 s + 0.4 s a word, at least 8 s (`HoldSeconds`) | 6 s (live) or 6 to 9 s (event) |
| A warning while a tip is up | waits its turn, most urgent then oldest | replaced the card at once |
| A tip fired while another is up | waits (line of 4, `MaxWaiting`; dropped after 30 s, `StaleSeconds`) | thrown away |
| Danger (level 3) | cuts in; what it cut short goes back to the front | same, but the cut tip was lost |
| A live condition | speaks after holding 1.5 s; a warning stays while true, then "Sorted" for 1.5 s; a note rests 60 s | blinked with the telltales |
| Fades | 0.25 s in and out (`Alpha`, render opacity on the card) | none |
| Rules-of-the-road callout up | the card waits, its clock stopped (one teaching voice at a time) | both showed |

Times run on the boat's clock (`GetSimTime`), so a paused game stops them; a restart that sends the clock back clears the
queue. The card's accent bar takes the level's colour (danger red, warning amber, good and "Sorted" green, a note aqua).

**Trim advice only in the telltale panel.** `SailingIsTrimTip` (next to the lines in `SailingHUD.cpp`) keeps the luffing,
stalled and streaming lines off the card, and the learning coach no longer picks the trim events
(`FLearningContent::IsTrimEvent`: `jib.luffing`, `jib.stalled`, `main.luffing`, `main.stalled`, `trim.good`). The canvas HUD's
debug list is unchanged.

**Danger text stays while the danger lasts.** The status line for aground, capsized and shallow water stays up while the
state holds; a moment's line (contact, the boat's own messages) keeps `ToastSeconds` (3.6 s).

**The lesson panel folds** (`SSailHud::LessonFolded`): one line under the minimap, "LEAVE THE DOCK · 2 of 4" and the current
step, except for `LessonOpenSeconds` (8 s) after the lesson starts or a step changes, when the full list shows. UI Natural keeps
it folded. The step's coaching paragraph no longer sits under the step: it goes through the tip card once, on the change
(when tips are off it stays in the open panel). The "Drill" eyebrow hides while folded. The fold is part of `RightFitKey`, so the
column's fit levels start again when it opens.

Not in slice 1: the key that holds the full step list open (with the Why and last-tip keys in slice 2), the rewritten
headline/action/why text and the card's new look (slice 2), Natural and Off variants of the card (slice 2), the game menu's
Lesson tab (slice 3).

Tests: `SailingSim.UI.CoachQueue.Timing`, `.Danger`, `.Live`, `.Pause`, `SailingSim.UI.TipCardNoTrim`,
`SailingSim.UI.LessonFold`; the learning tests (`SailingSim.Drills.*`) still hold the coach's `Current()`.

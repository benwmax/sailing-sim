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

## Slice 2: one line on the water, the paragraph on request

**Headline, action, why.** Every tip in `Inputs/drills/learning-tips.json` (copied to `Content/Learning`) now has a `head`
(what is happening, at most 6 words) and a `do` (the one thing to do, at most 14 words) beside its `text`, which stays as the
why. `Inputs/drills/validate.py` holds the lengths and the keys in all three. `FLearningTip::Head`/`Do` load them; content
without them shows the old topic and text. The coded coach lines in `SailingHUD.cpp` are cut to "Headline: action" and
`SailingTipWhy` holds the why behind each, by its headline.

**The card** (UI Helpful): the level in words and colour ("Tip", "Well done", "Watch out", "Danger", "Lesson", "Sorted": never
colour alone), the headline, the action at full brightness, and a hint naming the Why key when the tip has a why. UI Natural
shows the level and the headline only, and the rules-of-the-road callout is Helpful only. Off shows nothing. The old
"Learning tip" eyebrow and the "Hide tips with H" footer are gone.

**Keys** (no free pad button, so keyboard only for now; slice 3's game menu gives them a home on the pad):

| Command | Key | What it does |
|---|---|---|
| `CoachWhy` | `;` | Opens the why under the tip on the card (on an empty card, the last tip with its why). Pauses the game in lessons and free sail, never in a race (Bean, Dec 2). `;` again or Esc closes it. |
| `LastTip` | `'` | Brings the last tip back on an empty card for its reading time. |
| `LessonSteps` | Home | Holds the folded lesson panel open with every step; again folds it. |

`CoachWhy` and `Menu` fire while the game is paused (`bTriggerWhenPaused`); `OnButton` ignores everything else while paused,
and the Menu press only closes the why. In a race the clock runs, so the why closes with its card. `FQueue::Recall` puts the
last message back as an event message (a recalled warning leaves after its hold even if the condition lasts).

Tests: `SailingSim.UI.TipHeadDo` (every tip's head and do, their keys, a why for each coded line), `SailingSim.UI.CoachQueue.Recall`,
`SailingSim.UI.CoachKeys` (the defaults, each key used once).

## Points chip (Bean, Dec 3 2026)

The rules points ("+20 Kept clear of the starboard tacker") no longer sit in the centre-right message stack, next to the
boat. They show as a slim chip under the heading at the top centre: the number in its colour, then what it was for in small
type, for 8 s as before, in UI Helpful and Natural. The toasts, signals and captions keep the centre-right stack.
The top centre (tape and chip) is centred on the screen while 300 px fit between the left column and the minimap, else
centred in the gap between them (`SSailHud::TopCentreMargin`; a fixed 530 each side left the tape a sliver at 130% HUD on
4:3). The gap is the padded overlay slot filled, with the content centred by an inner box: Slate's own centring in a slot
with unequal left and right padding shifts the child by the whole difference, not half, which put the tape and chip under
the minimap. The left column's width is read from its laid-out geometry, and the tape and chip are held to the gap so the
chip wraps. The card's Why hint reads "Why: press ;".

## Quiet while capsized (feedback #38, Dec 9 2026)

The Mac's Sunfish knockdown stills showed "Well done: Good tack" on the card while she lay on her side: the wind swinging
across the bow as she rolled read as a tack. Now, while the boat is capsized or heeled past 60 degrees
(`FLearningEvents::IsKnockedDown`), and for 3 s after she comes up, the learning events fire only the dangers (storm,
gust front, lightning, collision, five blasts, aground) and the tack, jibe and turn tracking starts over; the coach's
current tip goes unless it is a danger; the tip card drops everything under danger, waiting or shown, except a lesson
step's line (`SailCoach::FQueue::DropBelow(3)`), keeps only the weather's danger lines (squall, storm: `SailingCollectWeatherTips`, never the boat's own "Heeling too much"), and the last-tip and
Why keys bring nothing back. The capsize toast says what to do; a keelboat laid over past 60 degrees without capsizing
gets "Knocked down: let the sheets fly". Tests: `SailingSim.Drills.TipsCapsized`, `SailingSim.UI.CoachQueue.Capsized`.

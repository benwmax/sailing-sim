# Bow crash kit (vessel water V1)

Plan: the water deep-dive doc, section "Boats and ships in the water", item V1, plus the fix brief's item E (a catamaran's
second hull had no curl, no peel and no slam). Bean approved the vessel-water work for Dec 11 (Dec 4 2026).

## Before

- A slam was judged at one point, body (0.85 BowX, 0, 0) of `Hulls[0]`: closing speed over 0.45 m/s with boat speed over
  1.5 m/s, a burst past 1.2 m/s, spray from within 0.6 m of that point. On a catamaran that point lies between the hulls.
- The curl's height was speed only; nothing marked the water after a slam; the curl, its lip and the peel were built for
  `Hulls[0]` only.

## Now

- `Sailing::FBowCrash` (`Source/SailingPhysics/Public/BowCrash.h`, plain C++): a contact strip on every hull, 8 stations
  along the forward part (0.92 to 0.45 of BowX) and 4 along each side aft of them to the quarter.
  - **Entry**: a forward station whose centreline bottom was dry (now or within `MinDrySeconds` 0.25 s) goes under faster
    than `EntrySpeed` 0.45 m/s. As she buries, the stations enter one after another from the forefoot aft (the raked
    stem's overhang, forward of the forefoot, fills in last), so the splash runs aft along the bow by itself.
  - **Plunge** (an Entry): the sea climbs a forward station's side faster than `PlungeSpeed` 0.6 m/s while she makes way:
    her bow plunging into a crest. In a long swell a keelboat's forefoot never leaves the water, so the first build threw
    only side slaps there (the PC's Gulf stills on 5d25845 looked like classic).
  - **Slap**: the sea climbs a side faster than `SlapSpeed` 0.8 m/s while she makes way (over 1 m/s): a crest hitting her
    bow, beam or quarter. One sample a station side, the skin solve only when it fires.
  - Each contact is reported at both skin points of its station (where her side meets the sea: the same solve as
    `UpdateBowWave`'s, wall then bisection on `FHullShape::BottomZ`), with the side's outward direction. Strength = closing
    x the half-beam at the sea (an entering forefoot meets at least half the deck's beam). One contact a station side per
    `RestSeconds` 0.25 s. Off past 50 deg of tilt (capsize water takes over), and a jump starts it afresh.
  - `SlamPulse(hull)`: the largest closing among the hull's contacts this frame, 0.45 to 1.2 m/s mapped to 0..1, decaying
    over 0.35 s. `MaxBowClosing()`: the largest closing at a forward station in or within 15 cm of the water.
- `AWaterSurface::UpdateBowCrash` (`BowCrashVisuals.cpp`, Medium and up, before the wake grid's step): every boat within
  120 m of the camera; one `FWakeGrid::FKick` per contact (`BowCrashKickFor`: radius 0.35-0.6 m x hull scale, push
  0.25 x closing capped at 0.35 m/s, foam 0.5-1; a slap 0.6 of the push, 0.7 of the foam), the hardest 16 a boat a frame.
- `AWaterSurface::UpdateSpray` (High and Ultra): the **wings**. Each contact throws from its skin point, spread along the
  station's share of the hull: sheets first, then drops (`BowCrashDropCount`: by strength, closing and speed), mist past
  1.2 m/s; velocity = boat x 0.6 + outward x (0.8 to 2.6) x closing + up x (0.8 to 2.2) x closing (x sqrt of the hull's
  scale), the stem's two stations throwing ahead too. Past 1.2 m/s the up range grows to 1.2 to 3.5 by 2 m/s (Wagner's
  wedge entry: the water leaves faster than the bow falls), capped at 7 m/s x sqrt(scale), so a hard J/22 slam tops out
  near 2.5 m above the sea and a light one stays under the deck edge. Bow sheets live 0.3-0.45 s + 0.2 s x closing (to
  0.9 s) so they stay whole through their rise; mist puffs grow by 1 + closing / 2. These three follow the reference
  footage notes (`/mnt/project-files/water/visuals-dec4/reference-targets.md`, A1-A3). The speed wall (E1): with the switch on,
  past hull Froude 0.25 (by 0.65 in full: a J/22 from 4 to 10 kn; `Wall` = smoothstep) a share `Wall` of the peel's sheets stand beside her from
  0.15 to 0.55 of her length (shrouds to quarter) instead of the bow, thrown up at speed x (0.35 to 0.75) x sqrt(scale)
  (about 0.55 V^2/2g: shin high at 6 kn, deck high at 10, shoulder high at 14 on a J/22), living 0.5 s x `Wall` longer
  (to 0.9 s) and stand up to twice as big; the peel's rate grows by 1 + `Wall` / 2 under the same 6-a-frame cap (at 12 a frame the wall filled the pool), and the curl's cap rises from 0.5 m toward 1 m.
  Heel (E2): past 5-10 deg about 70-75% of the peel goes to leeward, and the leeward curl stands 1.3x, the windward 0.6x. A side slap is a short sheet up the topsides and outward. Per boat a
  frame at most 80 drops and 6 mist bursts at the High pool's size (the one-point slam's cap); the bow crash holds at most
  45% of the pool (`kBowCrashPoolShare`, `FDroplet::bBowCrash`). AI boats throw half. The peel comes off every hull in
  the water; each lip point carries its own side (`ASailboatPawn::GetBowLipSide`).
- `ASailboatPawn::UpdateBowWave`: a curl on **every hull whose bow is in the water** (the keel line 40% aft of the stem's
  top under the sea; a flying hull and a trimaran's dry amas get none). Its height jumps with the hull's pulse:
  `Head x (1 + 1.5 P) + 0.25 m x P x Scale`, capped at 0.9 m; the lip is `max(Lip, P)`. No material change.
- `UpdateBoatWetness`: every contact wets the topsides' band (0.012 x closing each); the camera's buffet takes
  `MaxBowClosing`. `UpdateSound`: the bow slap adds 0.6 x the strongest hull's pulse.

## Switch

Console `sailing.BowCrash` (default 1: `GBowCrash` in `BowCrashVisuals.cpp`, the one line to ship it off) and the one-run
`-SailingClassicBowCrash`. Off, everything is as before: the one-point slam, the first hull's curl and peel, no kicks.

## Tests

`SailingSim.Visual.BowCrash.*`: a J/22 dropped bow first at 1.5 m/s onto flat water enters on at least three stations a
side, in order from the first one aft, each wing outward, the pulse past 0.5 (`Drop`); none at 6 kn on flat water for the
J/22, Lagoon 42 and Hobie 16 (`QuietFlat`); both hulls of the Hobie and the Lagoon slam (`BothHulls`); a J/22 in a 1 m
head sea slams and is slapped, contacts per frame within her stations, pushes within the cap, a frame's drops within the
pool's share (`Chop`).

Standalone numbers (clang, the J/22 in a scripted 1 m head sea at 6 kn, 3.5 s): about 16 contacts a second, 6 a second of
them slams, at most 6 in a frame, closing up to 2 m/s. Dropped bow first: 16 entries on the J/22, 16 on each hull of the
Hobie and the Lagoon.

## Stills and clips to check (Mac High, PC Ultra, with and without the switch)

J/22 and ILCA in the Gulf at 20 kn with a 1.5 m swell at TWA 45 (docs/spray's repro args): from the lee bow at 4 m, from
ahead, chase and from 25 m above (the white patches drifting aft are the point of that view); Hobie 16 and Lagoon 42 from
ahead and above; the frigate's bow in a 2 m swell; a 10 s clip each of the J/22 and the Lagoon. Cost: `--scope water` and
`--scope boats` gates.

## Debugging

`-SailingDebugBowCrash` logs the player's boat's contacts once a second (`BowCrash debug: ... entries, slaps, max closing,
bow spray thrown, refused`): entries 0 means the strip never fired; refused > 0 means the pool's 45% share is full.
Entry sheets are 1.5x the first build's size, and one entry drop in four leaves a puff of mist (as the one-point slam's did).

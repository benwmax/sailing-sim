# Capsize water, step 1 (Dec 3 2026)

Bean (Dec 3): when a boat capsizes there should be more movement of the water around her, foam, and splashes and spray
that look real. The plan (the Claude Doc "Capsize water plan") has four steps; this is step 1, code only (`Source/` and
`docs/`), in the Dec 11 release as a freeze exception. Steps 2 to 4 (bubbles under the surface and lace foam in
`M_WaterV4`, a crown and curtain mesh and wet sails, per-boat moments) come after.

## What a capsize looks like (the reference)

From capsize and knockdown clips of dinghies, beach cats, foilers and keelboats:

- **Going over:** nothing much happens until the rig hits. The sail comes down flat and slaps the water: a sheet of
  water squirts out along the surface from under it, tears into drops, and a puff of fine mist comes off the air pushed
  out from under the cloth. The lee rail buries with a short white curl. A beach cat's hull or a foiler landing does the
  same, bigger.
- **Lying there:** a ring of small waves runs out from where the rig hit. Foam marks where it hit and builds into a
  band along the boat, where her hull, mast and sail work up and down against the waves. The water over a sail lying
  just under the surface is smooth (no ripples). A boom or spreader dragged through the water leaves a white streak.
- **Coming up:** water streams off the sail's leech and foot in curtains, then drips, for several seconds; the boom
  and the board stream for a second or two.

## What step 1 does

`Sailing::FCapsizeWater` (`Source/SailingPhysics/Public/CapsizeWater.h`, plain C++) follows a fixed set of points on
each boat against the water's height every frame: the sheer both sides at seven stations and the keel line at five on
each hull, the mast every half metre, the boom, two points on each sail strip (swung with the boom and jib angles), and
the board, keel and rudder tips. From 39 points on the Sunfish to 73 on the Hobie 16. It runs only while a boat is
tilted past 50 deg or was within the last 12 s (righting, the drain). Its contacts:

| Contact | When | What `CapsizeWaterVisuals.cpp` makes of it |
| --- | --- | --- |
| Entry | a point goes under faster than 1 m/s after at least 1 s out of the water (strength: area x speed^2) | the slap: sheets and drops squirting out along the way the part was moving, a mist puff off a sail or hull, a blow on the wake grid (the surge and the rings), foam where it hit; a sail leaves a calm patch |
| Drag | a point under water moves through it faster than 1.5 m/s | a white streak, a little torn water |
| Churn | a point within 25 cm of the surface moves up and down faster than 0.15 m/s | foam (the band along a boat lying in a sea) |
| Drain | a part that was under is out and still carries water (the sail holds it 5 s, the jib 4, boom and board 2) | drops and short sheets streaming off it (the player's boat) |

The wake grid (`FWakeGrid`) gets two things:

- **Kicks** (`FWakeGrid::FKick`): a Gaussian blow on the surface's vertical velocity plus foam and calm marks, applied
  before the step. The solver carries the blow off as a ring of waves with the right dispersion. Every capsize drop that
  falls back leaves a small one too (a fleck of foam and a tiny ring).
- **Her whole attitude** (`FHull::bAttitude`, past 40 deg of tilt): the old draft formula (`DisplacedDepth`, the deck
  plan tipped by the heel) holds only near upright, and turned turtle the heel reads near 0, so it pressed a turtled
  hull as an upright one floating. Now, far over, each cell marches down the vertical through her hull to find what she
  displaces there: on her side a strip about her depth wide and a half beam deep, turned turtle her deck.

## Tiers and cost

- **Medium:** the rings, the foam and the calm patch (the wake grid runs on Medium). No spray: `UpdateSpray`, like the
  bow's spray, is High and Ultra only.
- **High and Ultra:** the spray too. A capsize may hold at most 40% of the spray pool (480 of 1,200 on High, 1,200 of
  3,000 on Ultra), so the bow's and the storm's keep theirs. Quads within 2 m of the camera shrink (the cockpit view: a
  big see-through card up close costs the most fill and shows its flat edge).
- **AI boats:** half the spray, the rings and foam in full, no streams. Boats more than 120 m from the camera make
  none.
- A slap's blow pushes at most 0.35 m/s (about 4 cm of ring on the grid); at most 16 blows per boat per frame, and 256 waiting for a wake step. The attitude march runs only for a hull past 40 deg and only on cells inside
  her plan box.

Nothing runs while every boat is upright: the contacts return straight away below 50 deg with no linger left.

## Switches

- `sailing.CapsizeWater 0|1` (console, default 1; `GCapsizeWater` in `CapsizeWaterVisuals.cpp` is the one line to turn
  it off for a release).
- `-SailingClassicCapsizeWater`: off, as before (compare stills).
- The physics never reads any of it.

## Tests

- `SailingSim.Visual.CapsizeWater.Contacts`: sailing upright makes nothing; a scripted Sunfish capsize (over in 1.5 s
  with the boom to leeward, lying 4 s, righted over 3 s) gets rig entries going over, all on the side she went over to,
  a strong slap, water streaming off the sail as she comes up and none while it lies there; a teleport makes no
  entry; the J/22, Hobie 16 and Moth have their points; a beach cat splashes bigger than a dinghy.
  Standalone (clang, `-Wall -Wextra -Werror -Wshadow`): 15 rig entries, none to starboard, strongest 11.7, 1,239 sail
  drains after righting, 0 while lying.
- `SailingSim.Visual.CapsizeWater.Draft`: upright, the attitude march agrees with the heel formula to 10 cm; on her side
  her footprint is narrower than her beam and about a half beam deep; turned turtle she presses.
- `SailingSim.Visual.CapsizeWater.Kick`: a kick marks the water white at once, its ring travels outward and the foam is
  gone within half a minute.

## Checking it

- `scripts/run-game.sh 12 -SailingBoat=Sunfish -SailingKnockdownAt=4,95,1.2 -SailingQuality=High -SailingShot=cw-sunfish`
  (and `-SailingClassicCapsizeWater` for the before).
- Frame sheets: 8 frames 0.35 s apart from the slap, from the chase, low abeam, cockpit and drone cameras, for a Sunfish
  capsize, a Hobie 16 capsize and a J/22 knockdown (`-SailingKnockdownAt=4,70,1.5`).
- Cost: a capsize view 3 s after the slap on Medium and High (average and worst 1%), against the 60/45 floors.

## PC stills of f84b6e9 (Dec 3)

The first Ultra stills (`Inputs/pr880/pc-f84b6e9/`) showed a curved, opaque white wall several metres downwind of a
Sunfish lying on her side. With the first thresholds (0.6 m/s to enter, 0.8 m/s to drag, no rest between entries) a
point lying awash dipped in and out with the chop and slapped again and again (1.6 slaps a second for a Sunfish lying
in a 12 kn chop, offline), dragged spars threw sheets, and the blows (up to 1.5 m/s each, plus a 5 cm push from every
drop landing) piled up on the grid to its 0.6 m clamp. Now a point must have been out for a second to slap again (none a
second in the same chop), entries need 1 m/s, drags 1.5 m/s and only foam the water, blows are a quarter as strong and
capped per boat, and only some landing drops leave a (tiny) mark.

The second pass (`Inputs/pr880/pc-a43909b/`) still showed white curtains, on the walls of a dark trench beside her
deck, and the trench was there in the classic stills too. It is the hull clip: `FHullClipMap::Drop` drops any water
point inside her plan, over the sheer as well (upright, the water over a buried lee deck), so lying on her side the sea
beside her deck was dropped to the clip's 2 m cap, and the foam showed on the trench's walls. With capsize water on, the
clip comes off past 75 deg of tilt (on again under 65, `FHullClipMap::ClipOffOver`): a boat that far over has her cockpit flooded anyway.

**Dec 6: the cut moved from 60 to 75 deg.** At 60 (on again under 50) a J/22 heeled about 50 deg in an ocean gale
(`-SailingWind=45`) pitched past 60, the clip came off and stayed off until she was back under 50, and from the helm the
sea, gale foam and all, was drawn inside her cabin through the companionway (a black-and-white cellular pattern). A
knockdown keeps the clip now; it comes off only lying on her side, where the trench was. Compare with
`-SailingClassicCapsizeWater` (the clip never comes off) and `-SailingNoHullClip` (always off).

`-SailingKnockdownAt=<s>,<deg>` lays her over in one frame, which the contacts treat as a jump (no slap); for the slap
in stills, `-SailingKnockdownAt=<s>,<deg>,<seconds>` rolls her over that long (1.2 s is about a dinghy's), holding her to the angle each frame (added a slice a frame, her righting moment took most of each back: the Mac's first rolled stills never passed 40 deg). It runs on the boat's physics clock, so record continuously and pick the frames by the telemetry.

## The sails on the water (Bean, Dec 3)

"Make sure the sails also react realistically when capsizing: the jib would float on the surface somewhat, not just pierce
into the water like a fixed object." Until now the sail cloth (`FSailCloth`) knew nothing of the sea: lying on her side,
the jib and main followed the strips' shape straight down through the surface.

Now, on the player's boat on Medium and up while she is tilted past 35 deg (and capsize water is on), the pawn hands each
sail's cloth the sea's height under every vertex (`FSailClothDrive::WaterDepthCm`, the same `FWaveField::Height` the
crew float on) and the world's up in the boat's frame. In the cloth's step:

- Cloth that reaches the water is brought back up to 1.5 cm under the surface and loses its downward speed (the water's
  push is not a speed it carries on with). It is done in each panel pass before the panels, so from a luff that is under
  (on the forestay or the mast) the cloth comes up to the surface over a few panels instead of stretching.
- Cloth at or under the surface is held by the water: it follows the strips' shape a tenth as hard, slows as in water and
  doesn't flog. As she rights, the cloth above the water takes its shape at once and the wet cloth peels off after it.
- The luff (on its spar), the main's foot (on the boom) and the jib's clew (the sheet ends there) stay where the rig puts
  them, and the water lifts the cloth fully only 40 cm (in the sail's shape) from the luff and the clew, less nearer: the
  head of a jib on a forestay that is under stays under with it (lifted fully, the narrow head's panels were pulled 14 cm
  past their length, PC run of 581049d). Cloth more than 2 m under (a turtled rig hanging down) hangs with it.
- The runaway check (a cloth 6 m from its shape starts again from it) counts only a broken vertex while the water is on:
  cloth floating on the surface can lie far from a shape that goes down under it.

Low and AI boats draw the strips' shape as before (no cloth runs there). Test: `SailingSim.Visual.CapsizeWater.SailFloats`
(a J/22 jib at 95 deg, the sea at the middle of her luff: without the water it goes through the surface, with it the
cloth half a metre and more from the luff and the clew lies at the surface and no panel edge stretches more than 6 cm;
offline, with the cloth built standalone: 61.7 cm under without the water, 1.6 cm with it, 185 of 185 at the surface,
4.2 cm worst stretch).

## Not in step 1

- Green water over the rail through the roll (still off once capsized).
- Wet, dark, heavy sails (step 3): the cloth floats, but it doesn't darken or drip off the leech by itself yet (the
  contacts' drains make the streams).
- Bubbles under the surface and lace foam (`M_WaterV4`, step 2), a crown and curtain mesh and wet, dark sails (step 3),
  the Moth's nose-dive, the Hobie's pitchpole and a keelboat's dragged rig as their own moments (step 4).

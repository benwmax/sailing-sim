# Lagoon 42 rebuild, slice 8: the deck hardware

Slice 8 fits out her decks. That means the guard rails round the hulls and the bow pulpits, the mooring cleats, the
anchor with its windlass, chain and bow roller, the tender's davits under the hard top, the swim ladder, the winches on
the quarters and the lines led to them, the rope bags, the roof's grab rails, the steps up from the landings and the
cockpit's drains and locker lids. Every fitting is modelled as a part, small ones too, the way Bean asked on Nov 25.

It also fixes two things slice 7 got wrong: the Code 0's sheet block floated half a metre over the stern landing, and
the furled Code 0's sheet ran straight through the saloon.

Nothing is imported into Unreal and nothing in the game changes. The new files are under `Tools/`, so the pull request
needs Bean's `bean-approved` label. Bean has moved her to the Dec 11 release (Nov 28), so the PR is a draft until the
physics thread's slice and the import are through.

![The hardware: the starboard bow, the anchor in its roller, the windlass, the side deck, the starboard quarter, the Code 0's sheet to the port quarter, the davits, the swim ladder folded and let down, and the roof's grab rails](views.jpg)

![Today's boat (left) and the rebuild so far at her mooring (right)](before_after.jpg)

## Words used here

Slices 0 to 7 explain the boat words used before. These are the new ones:

- **Stanchion:** a post along the deck's edge that holds the **guard wires** (the lifelines): two wires, one at the top
  and one halfway, so no one goes over the side. **Pulpit:** the welded rail round each bow the wires start from.
- **Cleat:** a fitting with two horns that a mooring line is made fast round.
- **Windlass:** the electric winch that hauls the anchor's chain in; its **gypsy** is the toothed wheel the chain's
  links sit in. **Bow roller:** the roller the chain runs over at the bow, where the anchor is stowed.
- **Davits:** the arms the tender (the dinghy) hangs from at the stern, each with a **tackle**: two blocks with a line
  rove between them, to hoist it. The line's free end is the **fall**.
- **Coaming:** a raised edge round an open space; here the cap on top of each quarter's wall round the landing.
- **Furling line:** the line that rolls the jib up round its stay when it is pulled.
- **Clutch:** a lever that grips a line so it can be taken off the winch. **Fairlead:** a ring a line runs through
  to keep it on its path.
- **Rope bag:** a mesh bag on the boat's side that a line's spare end (its **tail**) is stuffed into.
- **Swim ladder:** the folding ladder down from the stern's platform into the water.

## How it's drawn

`Tools/shipkit/lagoon42/hardware_lagoon42.json` holds the numbers, and `hardware_lagoon42.py` turns them into parts.
That script is pure geometry and needs no Blender; `build_lagoon42.py` meshes the parts as eight objects:

| Object | What's in it |
| --- | --- |
| `L42_Rails` | The stanchions, the guard wires, the bow pulpits and the roof's grab rails |
| `L42_Coamings` | The caps on the quarters' walls |
| `L42_DeckGear` | The mooring cleats, deck fills, the quarter winches and the clutch, the Code 0's padeye, the steps up from the landings, the cockpit's drains and the locker lids |
| `L42_Anchor` | The windlass, the chain, the bow roller and the anchor |
| `L42_Davits` | The davit arms, their tackles, falls and cleats |
| `L42_DeckLines` | The jib's furling line and the rope bags |
| `L42_SwimLadder_Stowed` | The swim ladder folded on the platform (shown) |
| `L42_SwimLadder_Down` | The swim ladder let down into the water (hidden: the game shows it at her mooring if it wants) |

The fittings are the boat kit's parts where it has one (`Tools/boatkit`): the stanchions, horn cleats, deck fills,
winches, the clutch, the blocks and fiddle blocks, fairleads, drains and a shackle. Where a cat this size needs a bigger
fitting the kit's own size option is used (the cleats are its 250 mm). The rest is drawn here: the pulpits and rails,
the windlass, the chain link by link, the bow roller, the anchor, the davit arms, the ladder and the bags.

## The guesses

Lagoon's deck plan was looked at by eye, never traced or measured. These are a cruising cat's usual choices, and
each is one number in `hardware_lagoon42.json`:

- **Where each fitting sits.** The stanchions are spaced to clear the chainplates and the walkways. The cleats sit on
  the bows, amidships for springs and on the landings. The winches are on the side decks' aft ends, by the aft posts.
- **The anchor and its chain.** A 20 kg plough on 10 mm chain is the usual size for a 12 t cat. Its chain runs along the
  centre beam to a roller beside the forestay's tang.
- **No stern rail.** The quarters' walls stand 0.5 m over the landings, so the guard wires end at the aft posts.
- **Which line goes to which winch.** The jib's furling line goes to the starboard quarter winch and the Code 0's
  sheet to the port one. The Code 0's furler is worked at the bow, so it has no line aft.
- **The davits' tackles** are hoisted short, with no tender on.
- **The colours.** The rope bags are navy and the anchor and chain galvanised grey. Their real colours wait for slice
  10's textures.

## The checks

`build_lagoon42.py` runs the hardware's checks, and `sails_lagoon42.py` the sheets'. All of them pass:

- **The anchor** is 9.8 cm clear of the bowsprit. Its lowest point is 1.31 m over the waterline.
- **The davits' arms** are 0.2 cm under the roof's underside, bolted to it.
- **The guard wires** clear the shrouds' bottoms.
- **The Code 0's sheet** is 3.7 cm outside the guard rails when the sail is set. When it is furled, the sheet runs over
  the pulpit and outside the guard wires, 0.4 cm clear, and clear of the roof.
- **The kit's fittings** land on their sockets exactly (0.0 mm off).

## Against the size card

The hardware is 180,638 triangles against its budget of 445,000:

| Object | Triangles |
| --- | ---: |
| `L42_DeckGear` | 77,846 |
| `L42_Davits` | 37,644 |
| `L42_Rails` | 25,008 |
| `L42_Anchor` | 21,664 |
| `L42_DeckLines` | 13,708 |
| `L42_Coamings` | 3,272 |
| `L42_SwimLadder_Stowed` | 768 |
| `L42_SwimLadder_Down` | 728 |

To fit, the kit's heaviest small parts use its own lighter copy: the cleats at 40%, the davits' cleats at 30%, the
fiddle blocks at 25% and the shackles at 20%. Their shapes still read up close. The sails' budget moved from 150,000 to
155,000, taken from the fittings, because the Code 0's sheet now leads on to the winch in both of its states. The sails
are 152,816.

The size check passes, every measure as before: length 12.790, overall 13.245, waterline 12.520, beam 7.680, light
weight 12,094 kg, draft 1.258, air draft 20.601, main 59.000 m² and jib 35.000 m². The whole boat so far is 664,687
triangles of the 3 million cap.

## Changes to slice 7's sails

- The Code 0's sheet block is on a padeye on the port quarter's coaming. Slice 7 had it on a deck that isn't there aft
  of the riser, so it floated 0.5 m over the landing.
- The sheet now leads on from the block to the port quarter winch, with its tail in the port rope bag
  (`code0_sheet_line`).
- Furled, the sheet runs from the clew over the port pulpit and aft outside the guard wires (`code0_furled_via`).
  Slice 7's ran straight through the saloon.
- `quarter_block` left `sails_lagoon42.json`; the block's place is in `hardware_lagoon42.json` (`code0_block`).
- The rig's `furl_guide()` gives the jib drum's guide, which the furling line starts from.

## For later slices

- **Slice 9** draws the saloon. The hardware leaves it alone.
- **Slice 10** gives the fittings their metal, the bags their cloth and the lines their rope textures.
- **Slice 11** makes the light copy and decides which of the small fittings it can leave out.
- **Slice 13** imports her. The game should show `L42_SwimLadder_Down` in place of `L42_SwimLadder_Stowed` at her
  mooring if it wants to. The new sockets are `Cleat_Bow_P/S`, `Cleat_Mid_P/S`, `Cleat_Stern_P/S` (for dock lines),
  `Davit_P/S`, `SwimLadder`, `AnchorRoller` and `QuarterWinch_P/S`.

## Reproduce

```
blender -b --factory-startup -P Tools/shipkit/lagoon42/build_lagoon42.py -- <work>/s8
blender -b -P Tools/shapeloop/measure.py -- <work>/s8/lagoon42.blend Tools/shapeloop/sections_lagoon42_rebuild.json <work>/s8/m
python3 -I Tools/shipkit/lagoon42/lagoon42_check.py <work>/s8/m/stats.json <work>/s8/Lagoon42_sockets.json --slice 8
blender -b -P Tools/shapeloop/render_set.py -- <work>/s8/lagoon42.blend Tools/shapeloop/sections_lagoon42_rebuild.json <work>/s8/r --res 1200
blender -b -P Tools/shipkit/lagoon42/render_lagoon42.py -- <work>/s8/lagoon42.blend <work>/s8/v --res 1200 --only hw_bow,anchor,windlass,side_deck,quarter_s,code0_lead,davits,ladder_up,ladder_down,roof_rails
python3 -I Tools/shipkit/lagoon42/docs_lagoon42.py --slice <work>/rig <work>/s8/r <work>/s8/v docs/lagoon42-9
```

`python3 -I Tools/shipkit/lagoon42/hardware_lagoon42.py` prints the hardware's parts and checks without Blender.

## Next: slice 9, the saloon

The walkable saloon: the galley, the chart table, the saloon's seats and table, and the steps down into the hulls.

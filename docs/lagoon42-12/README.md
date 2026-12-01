# Lagoon 42 slice 11: the light copy (cloud)

A lighter twin of every part of the rebuilt Lagoon 42 seen from outside, for AI boats, marina neighbours and the far
view. Each twin is held to one pixel of a 4K screen from 50 m (15.04 mm), so the game can switch any part to it at its
own screen size and nobody sees the change. It is made by the J-Class's tool (`Tools/shipkit/jclass/light.py`,
`docs/jclass-12`) with her settings, as the Catalina's was (`docs/c22-10`).

![Beating, 50 m abeam on a 4K screen at the game's narrowest field of view: the detailed boat (left), the light copy (right) and their difference, four times brighter (below)](light_50_abeam.jpg)

## What it is

`light_lagoon42.py` runs on the built `lagoon42.blend`. Every mesh seen from outside gets a twin `<part>_Light`, hidden,
in the collection `Light`, with `light_of` naming its part: 42 twins. The saloon's and the hulls' insides
(`L42_SaloonFurniture`, `L42_SaloonSole`, `L42_Galley`, `L42_HullCabins`, `L42_HullStairs`) get none: from 50 m they are behind
tinted glass, and the game draws them only close to.

Triangles in each sail state (the boat as she shows from outside; every state counts its own sails):

| State | Detailed | Light copy | Share |
| --- | ---: | ---: | ---: |
| Moored | 532,093 | 34,056 | 6.4% |
| Beat | 549,613 | 40,821 | 7.4% |
| Reach (Code 0) | 562,429 | 61,109 | 10.9% |
| Run | 560,641 | 55,152 | 9.8% |
| Reefed | 549,785 | 40,594 | 7.4% |

Every twin, all states together: 100,097 triangles, against the plan's 700,000 (a quarter of the boat). The hulls go
from 113,666 to 1,564; the furled sails and bag keep more, for their rolled edges. The mainsail drawn eased for a reach
and a run stays whole: any collapse moved the lines its UV maps draw (the seams, insignia and number the game's
`M_SailCloth` draws from UV1 and UV2) by more than the tolerance. The game draws hoisted sails from the physics
(`FSailCloth`) anyway, so these mostly serve the gallery and stills.

`light.json` has each part's triangles, error, the states it shows in, and `ue_screen_size`: the screen size below which
the game may draw the twin. The worst surface error is 14.88 mm (the crossbeam), inside the 15.04 mm.

## Two fixes to the tool's use on her

- A rope or rod that doubles straight back on itself (a lashing's turn, a shackle's pin) has no direction at the turn,
  and the rebuilt tube came out with points at no place. Those tubes now go to the general simplifier.
- The thin lines' rebuilt tubes on the deck gear and the rig's fittings turned faces over at their tight bends (77 and
  86 mm wide), so tube rebuilding is off for her. Simplified like the other parts, those two parts stay inside the
  tolerance (10.5 and 11.9 mm) in fewer triangles (1,114 and 8,344, against 1,296 and 9,862).

Both are in `light_lagoon42.py`; the J-Class's tool is unchanged.

## Against the detailed boat

`render_light_lagoon42.py` renders both beating, at a 4K screen's own pixels with a 60 degree field of view, from 50 and
100 m, abeam and 40 degrees off the bow, and the J-Class's `light_compare.py` measures them. Each pixel's difference is
out of 255:

| View | Mean | 99th percentile | Pixels differing visibly (over 16) |
| --- | ---: | ---: | ---: |
| 50 m abeam | 1.48 | 23 | 1.5% |
| 50 m off the bow | 1.33 | 20 | 1.4% |
| 100 m abeam | 1.32 | 19 | 1.2% |
| 100 m off the bow | 1.25 | 17 | 1.0% |
| the renderer's own noise (two seeds) | 0.70 | 7 | 0.1% |

That is closer than the Catalina's (mean 1.4 to 1.8, 1.5 to 2.4% visible). The difference image shows where they differ:
the shrouds, guard wires and sheets, which are under a pixel wide, so the copy covers a slightly different share of
their pixels; two of the thinnest lines up to the boom drop out where they were under a pixel across. The
deck gear's small fittings take their neighbour's colour on about a quarter of their area: they are a pixel or two
across from 50 m.

![The worst stretch 50 m off the bow at the screen's own pixels, shown twice size: detailed above, light copy below](light_50_bow_px.jpg)

![Wireframes close to, from the port quarter: detailed (left), light copy (right)](light_wire_quarter.jpg)

![Wireframes at the mast's foot](light_wire_mast_foot.jpg)

## For slice 13

The import takes each `_Light` twin as its part's light level, at its `ue_screen_size` from `light.json`.

## Reproduce

```
<venv>/bin/python Tools/shipkit/lagoon42/light_lagoon42.py -- <build dir>
blender -b --factory-startup -P Tools/shipkit/lagoon42/render_light_lagoon42.py -- <build dir>/lagoon42.blend <lt>
python3 -I Tools/shipkit/jclass/light_compare.py <lt> docs/lagoon42-12
```

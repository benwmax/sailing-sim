# Hydrofoil moth: the two open items (Nov 28)

Bean asked on Nov 28 to work the two items earlier pages left open: the hull's ends (docs/moth-9: every close-range
reviewer read the bow as a blunt slab and the stern as a tub) and the worn alloy at the mast's foot, whose blind test
failed (docs/moth-10). Tools and docs only; the pull request needs Bean's `bean-approved` label.

**Result:** the stern is fixed: in both rounds, every reviewer judged the new stern better or the same. The bow is
finer, but reviewers still call it a slab. The alloy still fails its blind test. The new, the lightly scratched and
the carefully kept fittings look alike from a metre away. Every reviewer picks out the neglected one.

## Words used here

- **Blind reviewers:** fresh reviewers who have not seen earlier versions and are not told which picture is which.
  Each round uses three new ones.
- **Section power:** how a cross-section of the hull is shaped. Under 1 it is a rounded U, over 1 it is a sharp V
  whose sides curve in (slightly hollow).
- **Forefoot:** where the bow's upright edge (the stem) meets the bottom.
- **Trim:** how level she floats at rest. "Down by the head" means bow lower than the stern.

## The hull's ends

![Before (slice 7, above) and after (below): the bow from the side front and close, the transom from below, the stern quarter](hull_ends.jpg)

What changed (`Tools/shipkit/moth/lines_moth.json`, `hull_moth.py`):

- **The transom is half as wide.** It is now 0.18 m across, down from 0.30 m. Real hulls are 15-20 cm. The hull
  carries its width from 0.25 m further forward, so she still floats the same weight.
- **The transom is shallower.** The keel rises 9.5 cm to it (7 before).
- **The forefoot is squarer.** The stem now runs plumb nearly to the keel: the keel rises only 5.5 cm at the stem,
  down from 11.
- **The bow is finer.**
  - From x 1.2 m forward, the deck edge comes in sooner. Its angle at the waterline is now 8 degrees a side, down
    from 11.
  - The last fifth of her length (from x 1.0 m) turns into a knife V with slightly hollow sides (section power 1.2
    at the stem).

| at rest with her sailor | before | after |
| --- | ---: | ---: |
| trim | 0.3 deg down by the head | 0.8 deg down by the head |
| bow above the water | 0.22 m | 0.20 m |
| transom above the water | 0.10 m | 0.11 m |
| draft | 0.17 m | 0.19 m |

Her centre of buoyancy stays under her weight (x -0.193 against -0.194). The camera match to the flying photo is
unchanged at 5.27 px, and the size check passes. The hull is still 38,770 triangles.

### Blind rounds

Each reviewer compared two clay hulls against six moth photos (CC BY or public domain). The order was shuffled for
each reviewer. Scores run from 1 to 6, where 6 means the hull looks like the photos.

| round | compared | bow | stern |
| --- | --- | --- | --- |
| 1 | slice 7 against a narrow transom and a sharper V | same for all three | new better for two, same for one |
| 2 | slice 7 against round 1 plus the plumb forefoot, the knife V and the shallower transom | new better for one (4 vs 3), same for two | **new better for all three** (3-4 vs 2-3) |
| 3 | round 2 against flare: the V started further aft and sharper, under a wider deck edge | same for all three | same for all three |

Round 3 was not kept. No reviewer saw a difference, and it put her 1.3 degrees down by the head.

**What they still say:** "the bow reads as a tall, flat-sided slab". The bow has 0.4 m of topside. That height
is the deck line the camera match holds. An earlier try at lowering it moved the mast foot 10 px off the photo. The bow is
already a fine V below the water. The next step would be a curved stem in side view (some builders' bows rake back
under the deck). That is a change to her profile and needs a new photo check, so it waits for after Dec 11.

### The light copy

The finer bow needs more triangles in her far-off copy: the hull's twin is now 1,038 triangles, up from 186. The
whole boat is drawn far off with 17,654 triangles, 12.9% of the detailed boat (12.3% before). All 30 twins are still
within the pixel; the worst is still the boom, at 15.0 mm. `baseline/light.json` replaces docs/moth-11's numbers.

## The alloy at the mast's foot

![The five wear levels at the mast's step, its track and the block: new, a few months, a club boat, kept with care, neglected](alloy_levels.jpg)

What changed (`Tools/shipkit/moth/weathering_moth.py`, and `Tools/shipkit/jclass/weathering.py`, which is shared):

- **White oxide only in deep crevices.** It no longer appears over flat faces, and never on the kept boat.
- **The crevice mask takes 48-64 samples instead of 8.** With 8 samples and a hard cut-off, the oxide came out as an
  even speckle. That setting is new in the shared tool, with 8 still the default, so the J-Class and Catalina come
  out as before.
- **The kept boat's polish needs real care.** It scales with care cubed, so a club boat's fittings are not polished.
  Polish makes them glossier than new (roughness 0.13 against 0.34).
- **The neglected boat's anodising goes dull grey.** It is also less polished where it is dull.

| round | change | result |
| --- | --- | --- |
| 9 | the new look | two of three pass (new and first scratches swapped, which is allowed); the third put the kept boat at first scratches |
| 10 | the polish brighter and glossier (roughness 0.07) | **fails for all three:** new and kept swapped, few months and club swapped. Taken out again |
| 11 | round 9's polish with the finer crevice mask | **fails for all three:** new, few months and kept shuffled among themselves |

Over rounds 9-11, the neglected level was right 9 times of 9 and the club boat 5 of 9. The other three were no better
than chance from a metre away. In real life too, a scratch on an edge and a polished face are only a few pixels apart
at that distance. Every reviewer read the material as anodised aluminium.

Still open from their notes: "the oxide on the track reads as an even speckle along its length". The track is one
long extrusion with the same groove all along, so its crevice is the same everywhere. A real one gathers oxide at the
screws and the ends.

**Bean accepted the alloy as it is on Nov 28: a known gap, with no more rounds before the release.**

All rounds are in `reviews_moth.json` (`earlier`: `round9_alloy_new_look`, `round10_alloy_brighter_polish`,
`round11_alloy_round9_polish`, `hull_ends`).

## Reproduce

```
<venv>/bin/python Tools/shipkit/moth/build_moth.py -- <work>/s                 # or blender -b --factory-startup -P
python3 Tools/shipkit/moth/hull_moth.py                                         # trim, freeboards
CLOSE='<views>' HIDE=MOTH_Sail,MOTH_LuffSleeve,MOTH_Battens blender -b -P Tools/shipkit/moth/render_close.py -- \
    <work>/s/moth.blend Tools/shapeloop/sections_moth.json <out> --res 700    # hull ends: views bow, bow2, transom
<venv>/bin/python Tools/shipkit/moth/render_wear.py -- <work>/s/moth.blend <r> --only step
python3 Tools/shipkit/moth/wear_check.py <r> --sheets <sheets> --round 11        # the step from a full wear set
<venv>/bin/python Tools/shipkit/moth/light_moth.py -- <work>/s
```

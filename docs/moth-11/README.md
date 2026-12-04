# Hydrofoil moth, slice 7: the light copy

A lighter twin of every part of the moth, for when she is 50 m away or further: AI moths, distant boats, the
showroom's far views. Tools and docs only; nothing is imported into Unreal yet (slice 9, on the PC). The files are under
`Tools/`, so the pull request needs Bean's `bean-approved` label.

![From 50 m abeam, on a 4K screen at the game's narrowest field of view: the detailed boat (left), the light copy (right) and their difference, four times brighter (below)](light_50_abeam.jpg)

## Words used here

- **Light copy (LOD):** a simpler version of a model that the game draws when it is far enough away that nobody can
  see the difference. It is held to one pixel: no point of it is further than a pixel's width from the detailed boat,
  on a 4K screen at the game's narrowest field of view (60 degrees), 50 m away. That pixel is 15 mm.
- **Triangles:** the flat pieces every 3D model is made of. Fewer triangles draw faster.

## What's built

`light_moth.py` runs the J-Class's light copy tool (`Tools/shipkit/jclass/light.py`, `docs/jclass-12`) on the built
`moth.blend` with the moth's settings (`light_moth.json`), as the Catalina 22 did (`docs/c22-10`). Every part but the
film sail and its luff sleeve gets a twin named `<part>_Light`, hidden, in the collection `Light`, with `light_of`
naming its part. She has one state for now: sailing, with the foils down.

| | detailed | drawn far off | share |
| --- | ---: | ---: | ---: |
| 30 twinned parts | 132,064 | 12,464 | 9.4% |
| the sail and luff sleeve, kept detailed | 4,246 | 4,246 | |
| **the whole boat** | **136,310** | **16,710** | **12.3%** |

The plan allowed a quarter. All 30 twins are within the pixel; the worst is the boom's, at 15.0 mm.
`baseline/light.json` lists each part's triangles, its error, and `ue_screen_size`: the screen size below which the game
may switch to the twin, which holds the pixel even at the widest field of view.

- **Tubes** (the shrouds, lines, lacing, wing frame, gantry pins) are rebuilt with four sides round their own
  centreline: 51 of them. The rest is simplified as far as it stays within the pixel.
- **The wing mesh's lacing** is now the biggest twin (8,976 triangles, two thirds of its part). It is a 2.8 mm line
  that zigzags round the frame every 4 cm, and every zigzag is a real bend the twin keeps.
- **The hull**, 38,770 triangles, comes down to 186.

### Changes to her build

- **Tube ends are fans** (`build_moth.add_tube`). They used to be one flat polygon. A fan of triangles from the centre
  looks the same but lets the tool recognise a tube. Before this, ropes and the wing frame were simplified as solids. It
  adds 432 triangles to the detailed boat, which is now 144,714 by the size check's count.
- **Two settings in the shared tool**, both off by default so the J-Class and Catalina come out as before:
  `uv_seam_maps` (which UV maps' seams are cut and kept as lines) and a part that collapses to nothing is now refused
  rather than crashing the search.

### Why the sail keeps its full detail

The first renders had the sail wrong from 40 degrees off the bow: 33% of the boat's pixels differed visibly, against
2% abeam. Swapping the detailed sail back into the light copy brought the bow view from 11,492 visibly different pixels
to 790. The clear film refracts the sky behind it, so how it looks depends on its surface's direction at every point.
A twin of 31 triangles keeps its shape within the pixel but not those directions. The sail and its sleeve cost 4,246
triangles, and the game draws sails from the physics' cloth in any case (`FSailCloth`).

### Why her UV seams are not cut

Her `UVMap` is a box projection used only for the tangent frame; the game places her paint by position. Her `Tube` map
(metres along and round each tube) carries the carbon's twill and the braid's lay. Its seam round each tube jumps by
the tube's circumference, not by a whole turn, so the tool would keep it as a line. With it cut, the wing frame stayed at
11,560 of 21,216 triangles; uncut, 528. The paint check still holds the twill within the pixel (99th percentile 14.5 mm).

## Checks

- **Light copy:** `light.json` passes (30 of 30 twins within 15.04 mm, the whole boat at 12.3% of its triangles).
- **Renders against the detailed boat** (`render_light_moth.py`, then the J-Class's `light_compare.py`): her own new
  (L0) materials, a 4K screen's own pixels with a 60 degree field of view, from 50 and 100 m, abeam and 40 degrees off
  the bow. Each pixel's difference is out of 255:

  | view | mean | 99th percentile | pixels differing visibly (over 16) |
  | --- | ---: | ---: | ---: |
  | 50 m abeam | 2.19 | 24 | 3.1% |
  | 50 m off the bow | 2.05 | 23 | 2.4% |
  | 100 m abeam | 1.89 | 20 | 1.6% |
  | 100 m off the bow | 2.02 | 20 | 1.8% |
  | the renderer's own noise (two seeds) | 1.44 | 10 | 0.2% |

  Where they differ: the battens (under a pixel wide, so the twin covers a slightly different share of their pixels),
  the wing mesh's edge and the hull's waterline highlight. The Catalina 22's numbers were similar (mean 1.4 to 1.8).

![The worst 480 by 200 pixels from 50 m off the bow, at the screen's own pixels shown twice size: detailed above, light copy below](light_50_bow_px.jpg)

![Wireframes close to: the detailed boat (left) and the light copy (right), from the port quarter](light_wire_quarter.jpg)

![Wireframes at the gantry](light_wire_gantry.jpg)

- **Size check** (`moth_check.py --slice 5`): passes, 144,714 triangles of the 450,000 budget.

## For slice 9 (the PC's import)

- Each twin is its part's light level: `SM_Moth_<Part>_Light`, switched at its `ue_screen_size`.
- The sail and luff sleeve have no twin. The game's cloth draws the sail; the sleeve stays at its detail.
- A foils-up launching state comes with the physics (`docs/moth-1/physics.md`); its parts will need their own twins.

## Reproduce

```
<venv>/bin/python Tools/shipkit/moth/build_moth.py -- <work>/s7        # or blender -b --factory-startup -P
<venv>/bin/python Tools/shipkit/moth/light_moth.py -- <work>/s7        # about a minute
<venv>/bin/python Tools/shipkit/moth/render_light_moth.py -- <work>/s7/moth.blend <work>/r   # about 25 min on 4 CPUs
python3 Tools/shipkit/jclass/light_compare.py <work>/r docs/moth-11
blender -b -P Tools/shapeloop/measure.py -- <work>/s7/moth.blend Tools/shapeloop/sections_moth.json <work>/s7/m
python3 -I Tools/shipkit/moth/moth_check.py <work>/s7/m/stats.json <work>/s7/Moth_sockets.json --slice 5
```

`render_light_moth.py --hero-parts A,B` draws those parts detailed in the light shots: how the sail was found.

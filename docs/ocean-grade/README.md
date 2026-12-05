# Ocean storm grade (storm plan O5, Dec 18 batch 7)

The storm grade (`StormGradeFor`, `VisualPipeline.cpp`) takes 60% of the colour out under a storm deck and cools the
white balance by 450 K. On the lake that is right (Bean's Nov 13 stills: brown water went sepia otherwise). At sea it also
takes the turquoise out of broken water and the green out of a wave's face, which real gale footage keeps.

Three looks, sea worlds only, for Bean to pick from stills:

| Look | Setting | What changes |
|------|---------|--------------|
| A | `0` (default) | Today's grade. |
| B | `1` | The sea keeps more colour: saturation 1 - 0.45 x storm (0.55 at full storm, was 0.4). |
| C | `2` | As B, and whites stay white: the deck's cooler white balance cut to a third (-150 K, was -450); the slate cast stays in the shadows (`ShadowGain`). |

Set with `sailing.OceanGrade 0|1|2` or `-SailingOceanGrade=0|1|2`. `OceanGradeLook(bOcean)` returns 0 on the lake
whatever the setting, so the lake's grade is unchanged bit for bit (`SailingSim.Visual.OceanGrade`).
`-SailingClassicStormGrade` ignores the look. Lever 2 in the brief (foam and broken water lifted toward turquoise) needs
batch 4's foam memory and is not here.

Stills (Mac): the Ocean gale card's Gulf views at 13:00 with `-SailingOceanGrade=0`, `=1`, `=2`, the same camera each, plus
one lake storm still with `=2` beside `=0` to show it unchanged.

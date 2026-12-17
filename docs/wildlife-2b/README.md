# Wildlife Phase 2b: the water life's bodies

Phase 2 (`docs/wildlife-2/`) made the water life's events, splashes and rings. The splashes and rings were already drawn
(`docs/water-touches/`). The fish, fins and turtle heads themselves were not. They are drawn now.

## What you see

- **Fish in the air.** A mullet's run of jumps, carp and buffalo splashing, bait flickering out of a school and the jacks
  or tuna bursting through it are each a low fish body. The body follows its path: pitched up leaving the water and down
  going in, rolled onto its side when it lands flat, and its tail kicking (`Flex`) in the vertex shader.
- **A devil ray's leap** (Marseille in summer) is a flat, black-and-white ray 2.5 m across with its wings flapping.
- **A gar rolling up to gulp air** shows its back over the swirl.
- **Fins.** A shark's dorsal cruising off the Gulf beaches and passes. The ocean sunfish's tall fin flops side to side
  about the water's surface, not about its tip.
- **Turtles.** A slider's or a softshell's head by the docks. A sea turtle's head with its shell just awash behind it.

Bodies ride the waves as the water is drawn (within 600 m, easing out from 300 m), as the birds on the water do. The
budget is unchanged: `WaterLifeBudgetForTier` (Low 4, Medium 8, High 16, Ultra 24 bodies, nearest in view first). Bodies
past `FWaterLife::BodyMaxM` (400 m) aren't drawn.

## How it works

- `Tools/blender/build_water_life.py` builds seven bodies at a 1 m animal: Fish, Ray, Back, Fin, FinTall, Head and
  Shell. They run 24 to 148 triangles, X forward and Z up. Vertex colour R marks a body that bends side to side and G
  wings that flap. Proportions come from field-guide body depths and fin heights; nothing is traced.
- `scripts/import_water_life.py` builds `M_WaterLifeMid` and imports the bodies into `/Game/Wildlife/Water`, which is
  cooked with the birds (`DirectoriesToAlwaysCook` `/Game/Wildlife`).
- `M_WaterLifeMid` is opaque with a wet sheen. The back's and belly's colours come per instance from
  `AWildlifeActor::WaterLookFor`, countershaded fish and the table's id and kind. The bend has a previous-frame twin for
  the motion vectors, as `M_BirdMid`'s wings do.
- `scripts/make-water-life.sh` runs both scripts.
- `AWildlifeActor` makes one instanced component per mesh the world's animals use, each pooled at the tier's whole budget.
  It places what `FWaterLife::Draw()` returns, held to each body's `Key` frame to frame (`FBirdPool`), and sends previous
  transforms. A fin's mesh is scaled to the fin (`FWaterProfile::FinUpM` plus `FinBelowM`, 8 cm under the water). The
  rest are scaled to the animal; a ray is scaled to its width.
- `-SailingNoWaterBodies` keeps the splashes and rings without the bodies. `-SailingNoWaterLife` turns all of it off.
  `-SailingDebugBirdsPlain` draws the bodies with the default material too.
- The log's Wildlife line counts the water bodies drawn.

## Tests

`SailingSim.Wildlife.WaterBodies` checks:
- each shape's mesh;
- a jumping fish's place, nose and scale;
- that rolling puts the right side down, as the birds do;
- that a flopping fin turns about the water under it;
- every world's water animals' colours: fish, rays and sharks are darker above than below;
- the sharks' fin heights.

## Still to do

- A look on screen. Stills at 15, 60 and 200 m on the Mac (Medium and High) and on the PC (Ultra) against video of
  mullet jumping and a shark's fin, the plan's method. The colours and the tail kick are start values.
- The bodies have no shadow (as the birds) and no wet drip trail.

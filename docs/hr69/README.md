# Veyrholm 69 (internal id HR69): model notes

Internal notes. In the game she is the fictional **Veyrholm 69** (Bean, Dec 17 2026; first named Ocean Cruiser 69): no builder's name in
player-facing text or on the model. The sources below are what she was modelled from and stay here, with their attribution.

![The Veyrholm 69 under sail in the game](side.jpg)

[Compare the detail passes](compare.html) with a draggable divider. Choose a cockpit, living space, cabin, rigging or deck view and drag across the image. The [moored views](compare.html#king) link to the builder’s photographs. The [Gallery tab](compare.html#gooseneck) shows individual fittings on the in-game turntable. The [assembly notes](#assembly-notes) link to the individual images.

Choose **Veyrholm 69** in Free Sail. Use the cockpit view binding (default `\`) to cycle from chase to helm, to the companionway landing and back to chase. When moored, the aft deck comes between the helm and the landing. At the landing, use the mouse to look around and WASD to walk. These are the mainsheet and steering bindings, so reassigning those keys also changes the walking controls. Sailing continues. The wheel returns to centre and the sheets keep their trim unless an assist adjusts them.

![Plan of the walkable interior with the landing marked between the stairs and saloon](plan.png)

The port passage leads aft past the engine room to the owner's cabin. The galley is to starboard of the stairs. Go forward between the easy chairs and the dining bench to reach the bunk room, double guest cabin and forward berth. The interior is one level. Doors are open and the fittings are static. The view switch takes you between the cockpit and the landing. The cabin stairs and lockers are outside the walk area. The aft deck has its own walking route while moored.

| [Cockpit and aft deck](stern.jpg) | [Saloon from the landing](interior.jpg) |
| --- | --- |
| ![Twin wheels behind the hardtop](stern.jpg) | ![Saloon facing forward](interior.jpg) |

| [Owner's cabin](aft.jpg) | [Galley](galley.jpg) |
| --- | --- |
| ![Double berth, lockers and settee](aft.jpg) | ![Starboard galley with stove, refrigerator and twin sinks](galley.jpg) |

## Bow, side decks and stern

| [Anchor and rollers](compare.html#anchor) | [Windlass and chain](compare.html#windlass) |
| --- | --- |
| ![Plough anchor on the sprit](anchor.jpg) | ![Alternating chain links wrapping the chainwheel](windlass.jpg) |

The [bow photo](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69summer534AntonBylund.jpg) and the [builder’s specification](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/downloads/Hallberg-Rassy69colour.pdf) establish the integrated roller, electric windlass, 60 kg stainless anchor and 13 mm chain. The [anchor drawing](https://sailspecials.nl/wp-content/uploads/2024/09/Ultra-Anchor_dimensions_2017.pdf) informed the shank, concave flukes and weighted toe. The two rollers support the shank below a removable pin. A swivel joins its eye to the exposed chain. The 39 mm pitch continues around the chainwheel to the locker. The [channel beside the furler](compare.html#hawse), stripper, pressure arm and foot switches are reconstructions. The anchor, windlass and boarding gates are visual details with no new controls.

[Looking aft on the foredeck](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69foredeck0675LFruchaud.jpg) shows the tapered plank ends, flush locker, small circular pulls, pierced vents and paired skylights. Compare the [planking](compare.html#king) and [hatch hardware](compare.html#hatch). The [side view](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69anchoring2025LFruchaud.jpg) shows the low rails, cleats and deck runs. Each of the two [boarding gates](compare.html#gate) has braced posts and two detachable wire lifelines. The stanchions between gates carry the wires through guides at the kit’s two eye heights.

| [Under sail](compare.html#boarding) | [Tied up](compare.html#platform) |
| --- | --- |
| ![Curved closed transom](boarding.jpg) | ![Open garage, tender, swim ladder and platform](platform.jpg) |

The [in-game stern quarter](compare.html#launch) follows the [builder’s stern photo](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69RIBgarage1788LFruchaud.jpg). The [boarding ladder](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69summer568AntonBylund.jpg) and [garage close-up](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69ribGarage5199LFruchaud.jpg) show the two different ladders, the cradle and the perimeter seal. [Watch the platform open, the walk down and the return to sea](platform-motion.mp4).

Come alongside a dock below 1.5 knots and press **T** to tie up. The door lowers over five seconds. Each hydraulic cylinder pivots at the garage wall while the sleeve and piston extend to follow the door. Releasing the lines partway reverses the stroke. Once the door is level, the [two ladders](ladder-detail.mp4) take another 2.6 seconds to slide out, pivot down and extend. The boarding ladder emerges from above the garage. The narrower ladder slides out of the trailing edge and unfolds its handholds. Both tuck away before the door rises. These mechanisms and timings are design choices for the game. The stern lifelines return when it shuts. Traffic and ghosts keep their doors closed.

From chase view, press `\` twice to stand on the aft deck facing aft. Hold **W** to walk through the starboard gate and down the boarding ladder. The top step stays blocked until both ladders are fully extended. Use the mouse to look and **WASD** to walk on the teak. To go back up, line up between the rails and walk toward the stern of the boat. Press `\` again to enter the cabin. Casting off with **T** from the aft deck, ladder or platform takes you back to the helm before the platform rises. The water ladder, garage and tender are outside the walk area.

The [platform](compare.html#platform) and [boarding ladder](compare.html#steps) comparisons use the same boat-relative cameras as the original closed transom. The new views use mooring mode with the sails down. To inspect the deployed stern in a development build, use `-SailingBoat=Veyrholm69 -SailingMooring -SailingSailsDown -SailingWind=3 -SailingCamTarget=-10.74,0,1.31 -SailingCamDist=4.9 -SailingCamYaw=-11 -SailingCamPitch=-12`.

## Glass, windows and hatches

[Watch the windshield wipers in rain](wipers.mp4). At either helm, press **period** (`.`) to switch the pair on or off. Press **semicolon** (`;`) to cycle through slow, fast and intermittent. You can also select a speed while parked or rebind both commands in Controls. Slow takes two seconds per full cycle, fast takes one, and intermittent adds a three-second pause between slow cycles. Switching off lets both blades finish their stroke and park at the outer edges. The unswept corners and side panes stay wet. Search Gallery for [Wiper arm](compare.html#glass-linkpart) and [Wiper blade](compare.html#glass-rubberpart) to inspect the moving parts individually.

Compare the [windshield](compare.html#glass-front), [view through the center pane](compare.html#glass-centre), [smoked hatches](compare.html#glass-hatch) and [hull window](compare.html#glass-window). Check the low clear tint against the [foredeck photograph](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69foredeck0675LFruchaud.jpg), the pale inside frames and opening stays against the [hardtop at dusk](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69hardtop5188LFruchaud.jpg) and the dark exterior posts against the [side view at anchor](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69anchoring2025LFruchaud.jpg). Tint, extrusion dimensions and wiper layout are estimated.

Gallery includes the [center windshield](compare.html#glass-midpart), [corner pane](compare.html#glass-frontpart), [wiper](compare.html#glass-bladepart), [forward window](compare.html#glass-fwdpart), [opening port frame](compare.html#glass-portpart2) and [sliding roof hatch](compare.html#glass-lidpart). The [shared glazing guide](../boat-fidelity-1/glazing.md) explains the pane types, shader controls and frame sections.

## Fiberglass and gelcoat

Drag the divider on the [window and navy band](compare.html#gel-window), [bow](compare.html#gel-bow), [hardtop lip](compare.html#gel-lip) and [wet roof](compare.html#gel-wet) to compare the two builds at the same camera positions. The [low sun](compare.html#gel-sunset) view makes the changes in the rain streaks easier to see.

The [hull at anchor](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69anchoring2025LFruchaud.jpg) shows broken reflections in the navy band, a narrow stainless strip on a white land and low black window seals. The [bow view](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69summer534AntonBylund.jpg) shows where that strip ends. The [hardtop at dusk](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69hardtop5188LFruchaud.jpg) guided the rolled edge and the way the white lip above the blue band catches light. The exact profile radii and the through-hull positions are estimates.

Search Gallery for the [portlight reveal](compare.html#gel-part), [rubbing strake](compare.html#gel-strake), [hull outlet](compare.html#gel-outlet), [cockpit coaming](compare.html#gel-molding) and [hardtop drip edge](compare.html#gel-drip). These are full-scale pieces from the hull build. The [shared finish guide](../gelcoat/molded-surfaces.md) covers the texture channels, reflections, reusable sections and regeneration steps.

## Sails

Compare the [main and jib](compare.html#sail-main) in daylight, [against the sun](compare.html#sail-lee) and [in the evening](compare.html#sail-sunlit). The [tack](compare.html#sail-weave) shows how the webbing spreads the load from the fitting into the sail.

The [sea trial](https://skipperondeck.gr/hallberg-rassy-69-report-by-magnus-rassy/) describes the optional double-taffeta membrane, a vertically battened furling main and a jib with battens parallel to the stay. The [daylight photo](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/Hallberg-Rassy69sailing96790ABylund.jpg) guided the warm UV covers and pale panel joins. The [aft quarter](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69sailing355ABylund.jpg) and [low sun](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69sailng1AntonBylund.jpg) show the fan of load fibers through the sail and the dark draft stripes.

The six main pockets, four jib pockets, 1.86 m panel spacing and patch shapes are estimates. The split pennant is an original Veyrholm mark. The sailcloth follows the existing simulation. Pockets, webbing and seams change the surface shading and the light passing through it. The battens have no separate physics.

Open the [mainsail](compare.html#sail-samplemain), [jib](compare.html#sail-samplejib), [clew](compare.html#sail-samplepatch), [batten pocket](compare.html#sail-samplepocket) and [panel seam](compare.html#sail-sampleseam) in the Gallery. The [shared sailcloth guide](../boat-fidelity-1/sailcloth.md) covers the fleet material, texture generator and sail coordinates.

## Ropes and running rigging

Compare the [port primary](compare.html#rope-winch), [mast winch](compare.html#rope-spar) and [mainsheet return block](compare.html#rope-becket). The divider compares the old and new fixed geometry. The updated line renderer was already running against the old palette in the earlier captures, so the moving genoa sheets appear dark there.

The [cockpit view](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69cockpit0628LFruchaud.jpg) shows blue sheets along the coaming. The [aft quarter](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69summer568AntonBylund.jpg) shows a dark flecked cover around the winch. The [view aft from the bow](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69foredeck0675LFruchaud.jpg) shows pale, blue and red halyards hanging together. The exact diameters, stopper and splice construction are modelling choices.

The 18 mm genoa sheets enter both primary winches clockwise and make four turns. Each tail clears the lip, follows the self-tailer and hangs over a steel keeper. The 14 mm mast lines make three turns. The 16 mm mainsheet finishes in a spliced eye at the lower block. The moving lines still respond to trim and the traveller. The turns and knots stay on their fittings.

Search **Veyrholm** in Gallery for the [figure-eight stopper knot](compare.html#rope-stopper), [halyard coil](compare.html#rope-coil) and [mainsheet eye splice](compare.html#rope-splice). The [shared ropework guide](../boat-fidelity-1/ropework.md) covers the generator, palette and shader used by other boats.

## Upholstery and fabrics

Compare the [cockpit seams](compare.html#cloth-stitch), [saloon recliners](compare.html#cloth-chairs), [armrest weave](compare.html#cloth-yarn), [aft berth](compare.html#cloth-owner) and [forward throw](compare.html#cloth-shawl). The [cockpit photograph](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69cockpit5192LFruchaud.jpg) and the [brochure photographs on pages 15–17, 21 and 26–27](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/downloads/Hallberg-Rassy69colour.pdf#page=15) guided the colours, edge profiles and distribution of highlights. Stitch pitch and yarn size are visual estimates.

The cockpit has firm ivory canvas pads with narrow contrasting cord. The blue-grey saloon covers have deeper rolls, pulled ties and a softer sheen. The checked pillows have their own cut patterns. The yarn in the throws follows the cloth over each fold. Studio views use the same components as the in-game Gallery.

The [shared upholstery guide](../boat-fidelity-1/upholstery.md) covers texture generation, fitting the foam, the UV layout and the Substrate shader. Both materials use the existing canvas normal and one shared mask. The cockpit and cabin keep three mesh material slots each.

## Wood finishes

Compare [dry teak](compare.html#wood-deckgrain), [wet teak](compare.html#wood-wetdeck), [the cockpit sole and table](compare.html#wood-aisle) and [the galley lockers](compare.html#wood-galley). Both sides of a comparison use the same camera and Ultra settings. Water, crew and exposure can vary slightly between runs.

The [foredeck photograph](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69foredeck0675LFruchaud.jpg) shows the sweeping teak runs and the mitred surround of the locker. In the [galley photograph](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/downloads/Hallberg-Rassy69colour.pdf#page=19), the locker faces have horizontal oak grain and broad highlights. Colour and gloss were matched visually. The photographs are references only.

`python3 Tools/blender/hr69_wood.py` regenerates both 2048 × 1024 linear masks using NumPy and Pillow. Each repeat covers 1.6 × 0.48 m. Red carries grain brightness, green carries pore depth and blue stores the cross-grain slope centred on 0.5. The material supplies the colour and finish. The cabin uses satin oak with smoother edge trim. The cockpit uses the same teak mask for the bare sole and the varnished table.

`MI_Boat_HR69Deck` inherits the shared deck pack. Only its teak entry uses surface 13 and the new sheet. The grain follows 85 mm deck seams, 79 mm cockpit seams and 78 mm platform seams. Changes to the hull stations, locker dimensions or platform outline also need to be reflected in the wood layout in `scripts/make_materials.py`. Regenerate the packed parent before importing the yacht with `scripts/make-boat-models.sh --hr69`. The Gallery uses the same materials.

## Metal finishes

[Compare the hardware in the same camera views](compare.html#metal-starboard) or [inspect the wheel in the Gallery](compare.html#metal-wheelpart). Drag the divider across the hub to see how the stainless reflects the deck and sky. Both sets use Ultra quality. The moving water and crew can differ between captures.

The shared boat materials preserve the reflectance of metal on downward-facing surfaces. The hull still uses its water correction. Clean stainless takes a sharper reflection than anodised aluminium. Wear softens the polish. The shader also broadens highlights on very thin rods as they recede from the camera.

`Tools/boats/make_detail_textures.py` generates the two 1024 px metal maps from a fixed seed. The mask holds brightness, roughness and pits. The normal map carries the fine tool marks. Both use the existing vehicle texture groups. `scripts/make_materials.py` applies them in local space. The Veyrholm wheel keeps one draw with a dedicated suede setting in `scripts/import_boats.py`. Its inner seam uses the 45 cm rim radius in `hr69_helm.py`.

## Cockpit and helm

| [Starboard helm](compare.html#starboard) | [Port controls](compare.html#port) |
| --- | --- |
| ![Wheel, shaft, throttle and engine display](starboard.jpg) | ![Sail controls and wind display](port.jpg) |

The [twin consoles](compare.html#stations) follow the [aft view published by YACHT](https://www.yacht.de/en/yachts/cruising-yachts/hallberg-rassy-69-fascination-at-21-metres-the-new-flagship-at-boot-duesseldorf/). The builder’s [quarter view](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69hardtop5183LFruchaud.jpg) shows the pairs of spokes, narrower columns, tilted black fascias and stainless guard rails. Each 90 cm wheel has a stitched tan grip, a centre mark, ten tapered rods in five pairs and a [knurled brake](compare.html#boss). Both turn with the rudders. The ratio of three turns from lock to lock is an estimate.

The [hardtop photograph](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69cockpit0628LFruchaud.jpg) shows two folding tables and a compass facing aft. The [upholstered layout](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/galleries/exterior/HR69cockpit5192LFruchaud.jpg) informed the seams, back cushions, overhead trim and lighting. In the game the [leaves stay folded](compare.html#aisle). The two [aft seats](compare.html#perch) accommodate the seated steering pose and preserve the existing hand and foot positions.

### Instruments

* Both [plotters at the wheels](compare.html#plotter) and the one beside the companionway show the boat’s heading in degrees and speed over ground in knots.
* The port wind dial and [forward repeaters](compare.html#repeaters) use apparent wind speed and angle. The needle indicates the side. The repeaters also show heading and speed.
* The chart, route, switch legends and engine display are illustrative. The hardware, including the [throttle](compare.html#throttle), joysticks and compass, is fixed. Steering and sail trim use the existing game controls. Individual instrument previews in the Gallery use sample readings.

## Inside the yacht

The cabin pass follows the [interior photographs on pages 14–29 of the reference brochure](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/downloads/Hallberg-Rassy69colour.pdf#page=14). The arrangement combines details from several photographed options. The navigation desk, screen graphics, small hardware and hidden plumbing are interpretations. The shower fittings, appliances and cabinetry are fixed in place.

| Reference pages | In-game view | Details |
| --- | --- | --- |
| 14–17 | [Port recliners](compare.html#chairs) and [saloon](compare.html#interior) | Tucked backs, piped arm pads, a lit drinks cabinet with retaining rails, fixed louvres and an upholstered settee |
| 18–19 | [Galley](compare.html#galley) | Pale counters with oak fiddles, deep steel bowls, a swivel mixer, graduated controls, pan rail, spice shelf and paired fridge drawers |
| 20–23 | [Aft berth](compare.html#aft), [media cabinet](compare.html#media) and [ensuite](compare.html#wash) | A buttoned split mattress, check pillows, a narrow striped throw with a hanging fringe, bedside drawers and a shower screen |
| 24–25 | [Day head](compare.html#day), [port bunks](compare.html#bunk) and [starboard guest cabin](compare.html#guest) | Mirror surrounds, recessed shelves, lee boards, ladder, reading lamps and a vented hanging locker |
| 26–27 | [Forward cabin](compare.html#forward) and [head](compare.html#shower) | Lockers following the bow, dressing mirror, padded headboard, folded blanket, [handset and valve](handset.jpg), hose and slatted sole |
| 28–29 | [Port passage](compare.html#laundry) and [engine room](compare.html#engine) | Oilskin and hangers, separate washer and dryer, hose unions, intake strainers, heat exchanger and insulation panels |

## Model inventory

With **Developer Tools** enabled, open **Gallery** from the title screen. The yacht has **159 inspectable components** across **41 cabin fittings** and **118 deck and rig assemblies**. Search for **Veyrholm** to see the boat and its fittings. Filter by **Deck hardware** or **Cabin fittings**. Try `Veyrholm helm`, `Veyrholm chart plotter`, `Veyrholm throttle`, `Veyrholm gooseneck`, `Veyrholm push latch` or `Veyrholm shower`. The existing shared parts are also listed under their original kit names.

Search for **Veyrholm** with **ground tackle** to see the complete bow installation. Inspect the [anchor](compare.html#hook), [electric windlass](compare.html#capstan), [boarding gate](compare.html#gatepart), [vent](compare.html#ventpart) or [tender](compare.html#tenderpart) separately. The [open platform](compare.html#doorpart) and closed transom can both be viewed from the Gallery.

The [starboard pedestal](compare.html#console) and [port pedestal](compare.html#portpart) share a wheel, steering shaft, guard rail, plotter and cup tray. Select the [wheel](compare.html#wheelpart), [plotter](compare.html#plotterpart), [throttle](compare.html#lever), [settee](compare.html#benchpart) or [folding table](compare.html#leaf) for a close-up. The same table on the port side omits the compass.

| [Gooseneck on the turntable](compare.html#gooseneck) | [Saloon recliner on the turntable](compare.html#recliner) |
| --- | --- |
| ![Gooseneck assembly](gooseneck.jpg) | ![Port recliner](recliner.jpg) |

[Gallery](../gallery-core/README.md) builds its index from the Unreal asset registry. The boat generator records each distinct assembly once as it builds the yacht. The gooseneck preview combines the fixed and moving faces with a short section of the boom extrusion to seat the fasteners. On the water these remain separate so the boom can turn. The wheel, mast, boom, rudder, traveller, two mainsheet blocks and two stern states already exist as individual meshes and are indexed directly.

`Tools/blender/hr69_inventory.py` writes the remaining fittings as individual FBXs alongside `Artifacts/models/HR69_gallery.json`. The importer reads the manifest, assigns the same packed materials and imports under `/Game/Boats/Veyrholm69/Deck` and `/Game/Boats/Veyrholm69/Cabin`. The player boat reuses 17 of these assets for the moving stern. It draws the garage, tender, door, two ladders and a pair of three-piece actuators. Search for `Veyrholm ladder` to inspect the slides, handles and four stages of each ladder. Search for `Veyrholm platform` to inspect the cylinder, sleeve and piston. For a new assembly, wrap the builder in `parts.deck` or `parts.cabin` and regenerate the boat. Use `parts.record` for an assembly spanning more than one source mesh. The registry test `SailingSim.UI.Gallery.Veyrholm` checks search results and loads the assets and their materials.

To reproduce a turntable view with the camera held still, pass `-SailingGallery=/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_Gooseneck -SailingGalleryStill -SailingGalleryLight=Studio` to the development build. Omit `-SailingGalleryStill` to let the model turn.

## Rigging close-ups

| [Gooseneck](goose.jpg) | [Hydraulic vang](lower.jpg) |
| --- | --- |
| ![Mast saddle, pivot, fork and end casting](goose.jpg) | ![Vang heel, pivot and hose](lower.jpg) |

The mast carries a curved saddle at each of the two vertical pins. The [boom](goose.jpg) and [vang](lower.jpg) turn about the same vertical axis. The rod, return pipe and hydraulic hoses move with the assembly. The pitch pins, hydraulic stroke and hose flex are visual details. The [traveller and sheet blocks](tackle.jpg) move independently. The game keeps its four-part mainsheet purchase, with four live runs joining the wraps on the sheaves. The lower block has a short tail leading into the car.

The [shroud terminals](plate.jpg) line up with the wires at the deck. The [spreader tips](tip.jpg) and their clamps bend with the spar. At the bow, the [furler](fore.jpg) lines up with the headstay. A [jib car](track.jpg) sits on each side deck. The positions of these cars are fixed.

The kit supplies the turnbuckles, D shackles, self-tailing winches and heavy tracks. The two tracks can now be built without their stock cars. The fleet builder can incline a fitting about its base and scale it to match the installation. `Tools/blender/rig_hardware.py` builds bored plates, shouldered pins, cotters, fasteners, grooved sheaves and curved lines. `Tools/blender/hr69_rig.py` assembles them and defines the attachment points.

<details>
<summary>Reproduce the seven rigging views on Mac</summary>

Run from the repository root with the editor built. Change the last four camera arguments to match the table. The full-size image is written to `Saved/Bench`.

```sh
RESX=1680 RESY=1050 bash scripts/run-game.sh 4 -SailingNoHud -SailingBoat=Veyrholm69 \
  -SailingHoldTWA=65 -SailingQuality=Ultra -SailingWind=11 -SailingTraffic=0 \
  -SailingShot=hr69-goose -SailingCamTarget=.96,0,4.005 -SailingCamDist=.94 \
  -SailingCamYaw=72 -SailingCamPitch=-7
```

| View | Target (m) | Distance (m) | Yaw (°) | Pitch (°) |
| --- | --- | ---: | ---: | ---: |
| Gooseneck | .96,0,4.005 | .94 | 72 | −7 |
| Vang | 1.14,0,2.405 | 1.17 | 57 | −16 |
| Chainplates | .12,-2.53,2.27 | 1.12 | 121 | −12 |
| Furler | 9.61,0,2.375 | 1.04 | 109 | −12 |
| Spreader | .38,-2.46,9.65 | 1.05 | 134 | −9 |
| Jib car | -.68,-2.25,1.955 | .86 | 75 | −18 |
| Mainsheet | -7.04,-.3,3.1 | 1.94 | 83 | −4 |

</details>

## Assembly notes

I used the same process as the Sunfish and J/22 passes. For each assembly I compared game close-ups with the builder’s photos and plan, revised the geometry in Blender and inspected the result in Unreal. Each pair uses the same camera relative to the boat, with Ultra quality and the HUD hidden. Small changes in waves, crew poses and reflections occur between runs.

| Assembly | First pass | Revised | Details to check |
| --- | --- | --- | --- |
| Coachroof and hardtop | [Before](before/roof.jpg) | [After](roof.jpg) | Raked window openings and inset vents, rounded roof edges, wipers, framing, grab rails and twin glazed roof apertures |
| Primary winch | [Before](before/winch.jpg) | [After](winch.jpg) | Scaled Winch70 in a moulded plinth, caulked teak cap, switches, four turns on the drum and a hanging coil |
| Stem | [Before](before/bow.jpg) | [After](bow.jpg) | Folded anchor flukes, shank, rollers, chain, windlass, bobstay and pulpit |
| Rig | [Before](before/mast.jpg) | [After](mast.jpg) | Mast winches, halyard coils, turning blocks, furling gear and rigid vang pivoting with the boom |
| Transom | [Before](before/transom.jpg) | [After](transom.jpg) | Rounded quarters, stern gate, stowed platform with hinge line, lettering and hydraulic backstay tensioners |
| Saloon | [Before](before/interior.jpg) | [After](interior.jpg) | Cased doorway, oak grain, upholstered seams, cushions, draped throw, recessed lights and lift-out bar lid |
| Galley | [Before](before/galley.jpg) | [After](galley.jpg) | Recessed sinks, shared mixer, worktop fiddles, oven controls, induction rings, spice rail and fridge drawers |
| Owner’s cabin | [Before](before/aft.jpg) | [After](aft.jpg) | Headboard pads, reading lamps, layered pillows, blanket and under-berth lighting |

The [full rig](rig.jpg) has three spreader pairs and twin backstays. The winch wraps and the [navigation desk](nav.jpg) chart are decorative. The chart depicts an invented coast. The [view back to the stairs](dining.jpg) shows the handrails and step lights. The [navigation station](compare.html#nav) has a radio handset, looped cord, breaker panel and chart light.

The stanchions, clutches, deck plates and scuppers also use the shared hardware kit. The long twin-pillar cleats, pedestals, wheel, hardtop, winch bases and accommodation are specific to this boat. A single wheel mesh is instanced twice. The cabin and glazing are loaded for the player.

### Geometry checks

The hardware pass preserves the coordinates and parent meshes of all 32 original rig sockets and adds 18 for the new fittings. All seven original mesh origins are unchanged. The rig test checks the two pivots, shroud alignments and sheet separation at 25 boom angles and three car positions. Hull length (20.960 m), beam (5.890 m), submerged canoe volume (45.748 m³) and centre of buoyancy (−1.118, 0.000, −0.408 m) are unchanged at full export precision. The cabin pass preserves all 50 sockets and ten mesh origins. It adds furniture footprints to the shared floor plan. A 5 cm flood from the landing checks that 16 destinations remain reachable. The cockpit pass retains those 50 sockets, ten origins and hull measurements. The new cockpit assembly shares the hull origin. The aft edge of the stair opening ends at the sill below the two louvred boards.

The deck pass preserves all 50 socket positions and owners, the 11 previous mesh origins and the four exported hull measurements. The extra station for the planked deck affects only the outside surface. This preserves the original cabin ceiling when Unreal builds its simplified mesh. The two stern meshes use the same origin as the hull. `SailingSim.Visual.HR69Deck` checks the bounding boxes of the imported rollers, anchor, swivel, chain, stopper, windlass, platform and ladders. `SailingSim.Visual.HR69Platform` checks 101 positions along the stroke, exercises the walking controls and casts off with the player on the platform.

The ropework pass moves three of the 50 sockets. Each jib winch socket sits at the first turn on its drum. The first return socket sits at the end of the splice. All socket owners and mesh origins stay unchanged.

| Blender mesh | Triangles | Material slots |
| --- | ---: | ---: |
| Hull and deck | 705,501 | 3 |
| Closed transom and stern lifelines | 24,149 | 2 |
| Deployed Gallery preview | 78,143 | 3 |
| Cockpit and instruments | 152,968 | 3 |
| Interior | 553,808 | 3 |
| Mast | 25,118 | 3 |
| Wheel, per instance | 27,558 | 1 |
| Boom and vang | 39,272 | 1 |
| Traveller car | 4,090 | 1 |
| Upper mainsheet block | 8,996 | 1 |
| Lower mainsheet block | 13,524 | 1 |
| Glazing | 1,450 | 1 |
| Rudder, per instance | 432 | 2 |

On hardware without Nanite the simplified cockpit contains 37,936 triangles and the cabin contains 37,104. The deployed Gallery preview draws 36,727 triangles and the closed stern draws 24,149. The complete ground tackle in the Gallery uses 19,559. Each rotating wheel retains all 27,558 triangles in one material slot. The cockpit, cabin, boom, the Gallery's mast winch assembly, the ground tackle and the deployed swim platform have fallbacks made in Blender instead of by the automatic reduction, which had flattened some of the small bevels, and Nanite's own simplifier gave a different mesh each build, now and then with collapsed tangent frames (`Tools/blender/hr69_fallback_lods.py`, the same every build). They are imported as LOD0 with the full mesh as the Nanite hi-res source (`scripts/import_hr69_hires.py`), so Nanite keeps every triangle. A sliver whose UVs close up at half precision, as Unreal stores them, gets its UVs again by box projection (about its own corner where that is still too fine). `SailingSim.Visual.HR69Fallback` checks their actual Unreal vertex buffers for collapsed tangent frames and verifies the 40,000-triangle limit.

## References and choices

* [Hallberg-Rassy's specification and galleries](https://www.hallberg-rassy.com/yachts/hallberg-rassy-69) give a 20.96 m hull, 22.22 m with sprit, 19.70 m waterline, 5.89 m beam, 2.70 m draught, 18.1 t keel, 31.3 m air draught and single 300 hp shaft drive.
* The [builder's photo brochure](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/downloads/Hallberg-Rassy69colour.pdf) shows the swept hardtop, dark blue stripe and glazing on pages 1–13. Pages 14–29 show the oak interior, upholstery, galley, bunks and engine room. The profile and four-cabin plan on page 33 locate bulkheads, sole, propeller, foils and rig.
* The [general arrangements](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/content/Hallberg-Rassy69-GA_2026-12-01-all-layouts.pdf) and [overhead deck plan](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/downloads/HR69syntheticimage-018.jpg) locate the twin wheels, winches, mast and hatches. The project includes original geometry. Reference photos and drawings are not bundled.
* Seldén’s [boom fittings](https://www.seldenmast.com/products/booms/), [toggle drawings on page 5](https://support.seldenmast.com/files/excerpts/595-808-E-82-86.pdf#page=5) and [hydraulic equipment](https://www.seldenmast.com/products/hydraulics/) informed the joints and fittings. Their dimensions, line leads and fastener patterns are estimates. The white spar finish follows the builder’s brochure.
* The [Frers D1396 speed predictions](https://www.hallberg-rassy.com/fileadmin/data/yachts/hallberg-rassy_69/downloads/HR69-Boatspeeds.jpg) use 48 t sailing displacement, a 136 m² main, 122 m² jib and 409 m² A2. This is the simulated configuration. The builder also lists a lighter empty boat of 46.5 t and a standard 216 m² sail plan. The catalogue weight excludes the three simulated crew.

The sections are a reconstruction. The drawings give the profile and arrangement but no complete lines plan. The hull uses a loft of 97 half-sections with a broad stern and progressively finer entry. BoatExport transfers the sections from the hydrostatic model to Blender at the solved flotation depth. Rig and foil geometry, inertia, centres of mass, engine thrust, reef fractions, hydrodynamic coefficients and trim limits are estimates for gameplay. The twin wheels share one steering input. The cockpit and accommodation simplify the mouldings, systems, machinery and joinery.

The speed check compares 45°, 60°, 90°, 120° and 150° at 6, 10, 12 and 16 kn, with the A2 from 120°. The test starts at 60% of true wind speed, allows 150 seconds for the boat to settle and averages the next 15 seconds. The designer specifies masthead wind. The game uses its normal wind profile and calibration sea at the same nominal speeds. These comparisons are approximate.

The Mac editor check returned a mean absolute speed difference of 3.5% across 20 points. The largest was +8.8% in 6 kn of wind at 45° (5.94 kn simulated against 5.46 kn predicted). The table shows signed differences in speed. Positive values mean the simulation ran faster.

| Wind | 45° | 60° | 90° | 120° | 150° |
| --- | ---: | ---: | ---: | ---: | ---: |
| 6 kn | +8.8% | +2.7% | -3.0% | -2.8% | +7.5% |
| 10 kn | +4.4% | -2.8% | -3.1% | -1.6% | +7.6% |
| 12 kn | +0.6% | -2.8% | -3.1% | -2.2% | +4.0% |
| 16 kn | -3.4% | -3.4% | -2.1% | -1.7% | +3.2% |

## Regeneration

The fictional boat name appears in the selector and on the stern. The internal identifier remains `HR69` for saved games, asset references and build scripts.

On Mac, build the editor with `bash scripts/build.sh`, then use `bash scripts/make-boat-models.sh --hr69` for just this boat. Add `--no-import` to stop after the FBX export. Set `HR69_PREVIEW=1` to also save the assembled Blender source scene under `Artifacts/models/HR69.blend`. The game adds the sailcloth, live lines, colours, lights and crew at runtime. On Windows the fleet generator accepts `-Parts fleet -Fleet HR69`. `Tools/blender/hr69_joinery.py` builds the interior assemblies. The cabin combines the shared metal and deck finishes with a dedicated material. `Tools/blender/hr69_cabin.json` sets the colour and roughness of its eight finishes. Keep their order in sync with `Tools/blender/hr69_cabin.hlsl`. The importer builds the material, including the oak grain, fabric weave, chart and accent lighting. The panes use the hero J/22 glass parent.

`Tools/blender/hr69_deck.py` builds the ground tackle, rails and deck fittings. `Tools/blender/hr69_stern.py` builds the transom opening, door, rams and Gallery previews. Keep the hinge and ram pin centres in sync with `HR69Platform.h`. To check the boarding route in a development build use `-SailingBoat=Veyrholm69 -SailingMooring -SailingDeckWalk`. To inspect the deployed version in the Blender preview, hide `SM_HR69_Transom` and enable `SM_HR69_SwimPlatform`.

`Tools/blender/hr69_helm.py` builds the cockpit and wheel, reusing the rig fasteners, sweeps and upholstered pads. The instrument faces and fabric panels carry their own UVs through the Gallery export. The remaining surfaces use metre-scale projection. `hr69_helm.json` and `hr69_helm.hlsl` define the finishes and readouts. Run `python3 Tools/blender/hr69_instruments.py` with Pillow to redraw the chart, switch legends and digit strip if their design changes. The importer uses the checked-in artwork. A single dynamic material on the player cockpit receives heading, speed over ground, apparent wind speed and signed apparent wind angle in that order.

The shared floor plan is in `Source/SailingSim/Public/HR69Layout.inl`. Each rectangle is in metres in the boat frame, positive X forward and positive Y starboard. Update that file to move partitions and furniture. The Blender generator and walking code both read it. The free-space test floods the plan in 5 cm steps and checks each room. The model tests compare the imported hull with the same hydrostatics used at runtime.

Use `-SailingBoat=Veyrholm69` for the yacht, `-SailingCockpit` for the helm or `-SailingCabin` for the saloon. The automated checks include `SailingSim.Fleet.Polar.HR69`, `SailingSim.Fleet.HR69Walk`, `SailingSim.Visual.HR69Rig`, `SailingSim.Visual.HR69Deck`, `SailingSim.Visual.FleetMesh`, `SailingSim.Visual.HullClip`, `SailingSim.Visual.HR69Helm`, `SailingSim.Visual.HR69Fallback` and `SailingSim.Visual.BoatBudget`.

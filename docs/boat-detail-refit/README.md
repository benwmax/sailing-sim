# Weekender 22 and Bluebonnet model detail

[Open the before-and-after viewer](compare.html). The exterior pairs use the same boat-relative cameras, Ultra quality and a hidden HUD. Water and crew motion can vary between captures.

## Windows and glass

Compare the [Weekender window](compare.html#c22-glass-window), [Bluebonnet doghouse](compare.html#bluebonnet-glass-house) and [Club Keelboat acrylic](compare.html#club-glass-window). The previous finish pass is on the left. The [camera list](glass-cameras.txt) includes wet close-ups and the Gallery assemblies.

* The Weekender has two long smoked panes over the openings and liner returns made by `build_cabin_c22.cut_ports`. Bluebonnet has eight lighter panes in bronze frames and ten panes in her skylights. The cabin density settings of 0.69 and 0.47 and roof setting of 0.56 are visual choices.
* [The exporter](../../Tools/blender/boat_glass.py) takes one surface from each pane and keeps the frames on the hull. The separate glass mesh uses the hull pivot. Its first UV set runs from edge to edge. The second identifies cabin or roof glass for the [shared bluewater shader](../../Tools/boats/glazing.hlsl). The Gallery portlights and both skylights use the same material instances. The build retains the shipkit solids for weight and geometry calculations.
* The Club Keelboat keeps its own smoked material, including the existing age and care inputs. Per-pixel highlights and reflections now follow the pane normals and rain beads. The bilge gets a flat normal. Windows backed by solid walls on the simpler fleet models retain their opaque finish.
* Re-export and import both models with the normal boat scripts. The importer builds [the glass parent](../../scripts/boat_glazing.py) and each boat’s instance. Rebuild the Club material using `HERO_MATERIALS_ONLY=1`. The `SailingSim.Visual.PortlightGlass` test checks the two-sided parent, the UV channels, the selected tints and the Gallery material assignments.

## Hull finishes and portlights

Compare the [Weekender window](compare.html#c22-finish-window), [bow rail](compare.html#c22-finish-metal), [Bluebonnet portlight](compare.html#bluebonnet-finish-window) and [cruising cat’s topsides](compare.html#fleet-finish-cat). The first four tabs include a **Hull and fittings** group. [Camera list](finish-cameras.txt)

The bluewater build supplied the 250 mm gelcoat and 100 mm brushed metal tiles, the [water reflection calculation](../../Tools/boats/gelcoat.hlsl) and the stepped profile around a pane. All four generated texture maps match the source build byte for byte. Fine polish marks broaden the highlight and pinholes hold dirt. Larger variations bend the reflected shoreline. At low angles the shader estimates the water slope using three short waves. This approximation follows wind speed and fades at distance. It does not sample the simulated surface or affect sailing.

* **Weekender 22** uses the [window outline and rubbing strake](../../Tools/shipkit/catalina22/deck_c22.json) already on the boat. The frame now follows the local slope of the cabin trunk, with a rubber lip against the pane and an aluminium retaining section. Two aluminium shoulders frame the vinyl insert along the sheer and around the stern.
* **Bluebonnet** has six side ports and two forward windows on the [doghouse](../../Tools/shipkit/jclass/deck_bluebonnet.json). The glass, keeper and six slotted fasteners follow each opening’s own plane. The hull remains painted steel. The new keeper dimensions, seal sections and fastener pattern are estimates.
* **Fleet finishes** distinguish smooth fiberglass from carbon, nonslip decking and timber. The metal shader preserves the reflection on downward-facing fittings and softens highlights on distant rods. The Club Keelboat’s baked material uses its own detail mask and its transparent glazing increases absorption at a grazing angle. The original finish pass used opaque packed windows on the Weekender and Bluebonnet. [Surface detail](../../Tools/boats/pane_finish.hlsl) adds wiping marks, traces of dried water and rain beads without exposing a solid wall behind a pane.

Search for **portlight** under **Deck hardware** in the Gallery. Inspect the [Weekender assembly](compare.html#c22-part-c22-finish-portlight) and [Bluebonnet assembly](compare.html#bluebonnet-part-bluebonnet-finish-portlight). These two stills show the previous opaque finish. The windows and glass comparisons above show the current assemblies.

### Rebuilding the finishes

Run `python3 Tools/boats/make_detail_textures.py --finishes-only`. In Unreal run `scripts/import_boat_detail.py` with `FINISHES_ONLY=1`, then `scripts/make_materials.py` with both `FINISHES_ONLY=1` and `MATERIALS_ONLY=build_boat_library` to refresh the three shared parents on an existing install. Run `scripts/import_j22_hero.py` with `HERO_MATERIALS_ONLY=1`. For geometry changes, rebuild the two shipkit models and import the Weekender and Bluebonnet as described below.


The editor build and 31 targeted automation checks passed. Unreal reported 588 triangles for the Weekender portlight and 1,168 for Bluebonnet’s with no collapsed tangent frames. The 14 matching pairs use the same camera, time, render scale and weather settings. The two Gallery stills use a fixed view with the panel offset removed. The Mac game retained its existing DoubleFloat distance-field precision warning. The sail, hull and glazing materials compiled without reported shader errors.

## Fleet sails

Drag the divider across the [Weekender’s lower batten](compare.html#c22-sail-pocket), [Bluebonnet’s mainsail](compare.html#bluebonnet-sail-main), [Maxi’s carbon film](compare.html#fleet-sail-maxi-main) and [Commonwealth’s main course](compare.html#fleet-sail-canvas). **Sails** compares the game immediately before and after the material change. **Gallery · Sails** shows the new pieces on their own. [Camera list](sail-cameras.txt)

The Veyrholm 69 work supplied the 40 mm weave, a way to draw layers of cloth against the sun, and the [Gallery mesh exporter](../../Tools/blender/sail_samples.py). Each boat keeps its own rig. The game still sets the sail shape, trim and reefing. Seams, pockets, webbing, reef eyes and bolt rope relief are part of the shading. They add no moving parts or forces. Patch outlines, thread sizes and the curvature of fibre paths are visual estimates.

* **Weekender 22** uses the [trailer-sailer plan](../../Tools/shipkit/catalina22/sails_c22.json). Its three 45 mm pockets sit at 27%, 52% and 77% of the main’s height. The middle batten reaches 55 cm into the sail and the others reach 42 cm. A row of five reef points runs across the lower fifth. The crosscut cloth has paired reinforcing yarns, two rows of zigzag stitches and layers of webbing at the corners.
* **Bluebonnet** follows the [J’s sail plan](../../Tools/shipkit/jclass/sails_bluebonnet.json). Cream cotton panels run parallel to the leech with straight stitching. An 18 inch cloth loses 1¼ inches to its folded overlap. Four 70 mm pockets reach up to 2.1 m into the main. The two reef bands sit 3.6 m and 7.2 m above the foot. Cotton uses its own woven maps and matte finish.
* **Commonwealth** follows the [1797 canvas plan](../../Tools/shipkit/frigate/sails_1797.json). Its 24 inch flax cloths overlap by 1½ inches. The [existing meshes](../../Tools/shipkit/frigate/sails.py) carry the actual reef bands and points. The material measures from the centre seam on a square sail and from the leech on a headsail.
* **The other rigs** share the improved corner patches, edges and pocket construction. The [Beach Cat](../../Tools/shipkit/hobie16/sails_hobie16.json) has eight full battens on the main and four on the jib. The [Cruising Cat](../../Tools/shipkit/lagoon42/sails_lagoon42.json) uses the six heights in its square-top plan. [Lacewing](../../Tools/shipkit/moth/rig_moth.json) has seven full battens and its own [film laminate](../../Tools/shipkit/moth/textures_moth.json). Its clear panels show the water and sky through crossed polyester threads. The mast sleeve, pockets and reinforced corners stay opaque. The Maxi’s carbon and gold aramid bundles resolve into individual tows at close range. The striped and radial cuts retain their colours, and spinnakers retain their radial heads.

### How to inspect and rebuild the sails

In the in-game Gallery, filter by **Sails** and search for Weekender or Bluebonnet. Each has a main and headsail, plus two close-ups. These fixed samples have a slight billow and use the live material with markings turned off. The [exporter](../../Tools/blender/build_sail_samples.py) takes the sail strips directly from the simulation. The three texture coordinate sets preserve distance from the luff and foot, normalized position and distance from the leech. Full precision keeps the stitching in place even near the top of the J’s sail.

1. Run `python3 Tools/boats/make_detail_textures.py --sailcloth-only` with NumPy and Pillow. Run `scripts/make_sail_marks.py` to populate the local atlas if needed.
2. Through the project’s locked Unreal Python runner, run `scripts/import_boat_detail.py` with `SAILCLOTH_ONLY=1`, then `scripts/make_materials.py` with `MATERIALS_ONLY=build_sail_cloth`. Run `scripts/import_frigate.py sailcloth` for the two canvas instances.
3. Run `bash scripts/make-sail-samples.sh` to regenerate and import the eight Gallery meshes. For an export only, append `--no-import`.
4. Check `SailingSim.Visual.SailFinishes` and `SailingSim.UI.Gallery.Sails`. The first swaps all eleven fore-and-aft rigs on one pawn and checks the two canvas materials. The second resolves the eight Gallery entries and checks the mesh coordinates and material. Use High or Ultra to see the stitches on the moving sails.


### Verification

The Mac editor build and all 36 targeted Unreal automation tests passed, including rig clearance, cloth motion, skin changes, mesh and texture budgets, the Gallery stage and the two new tests. The 27 pairs use matching camera commands, Ultra quality and 1440 × 1000 Metal captures. Eight more captures show the new Gallery samples. No sail material compilation failures appeared in the game logs. The Mac build still logged the existing distance-field matrix precision warning during capture.

## Fleet sheets

Drag the divider across the [Weekender cleat](compare.html#c22-sheet-tail), [Bluebonnet primary](compare.html#bluebonnet-sheet-drum) and [Club Keelboat traveller](compare.html#club-sheet-main). **Running rigging** compares the previous deck pass with the same in-game views after the sheet update. [Camera list](sheet-cameras.txt) · [Skin guide](../skins/README.md)

The Veyrholm 69 supplied the ocean-blue cover with silver flecks, white mainsheet with red tracers, and the proportions of its whipped stopper. Each boat keeps its own sheet diameter, blocks, winches and trim. The straight lead and the winch turns share a full ring at each join. The shared [cover shader](../../Tools/rope/cover.hlsl) follows the braid along each bend. Fine filaments fade at a shorter viewing distance than the crossed yarns. The existing age and care settings still affect fading, grime, fuzz and mildew.

* **Weekender 22** takes two turns on the plain drum. On deck, the 9 mm sheet wraps under the horns of the 15 cm cleat and crosses over the top. The stopper sits beyond the cleat. The hitch clears when the trimmer takes the line.
* **Bluebonnet** takes three turns of 28 mm line on the bronze primary. The stopper follows the camber of the teak deck. Exposed figure-eight tails have a sealed cut and eight turns of white twine with blue flecks.
* **Across the fleet**, eight jib-equipped rigs use the ocean cover on both sides. The three mainsail-only rigs get the same weave on their white and red sheets. The square-rigged frigate uses its own braces and yards. Port and starboard still have separate rope identities, and individual colours selected in Customize take priority. Ocean blue and slate with silver tracers occupy the two new palette positions after the original eleven.

The 30 Unreal checks passed, covering the imported boats, Gallery, skin editor, rope lay, crew handling, rig and sheet clearance. `SailingSim.Visual.FleetSheets` inspects the material and vertex colours in all 11 fore-and-aft rigs and switches the Weekender to a custom skin and back. The Mac game logged its existing distance-field matrix precision warning in both capture runs. The two new colours and all previous palette entries also passed `Tools/rope/test_rope_wear.py`.

For a material-only refresh after editing the cover or colour table, set `SHEET_MATERIAL_ONLY=1` when running `scripts/import_boat_detail.py` in Unreal. This updates `M_RigRope` and `T_RopeColourways`. The wire and fixed deck materials are unchanged.

## Deck hardware and finishes

Start with the [Weekender sheet winch](compare.html#c22-deck-winch) or [Bluebonnet primary](compare.html#bluebonnet-deck-primary). Drag across the picture or use the slider. **Deck detail** compares the first refit with this pass. **First refit** preserves the original comparison. **Gallery** shows individual assemblies on the in-game stage.

The Veyrholm 69 work showed how much the small contact points matter. Its pulpit terminals, bedding pads and close-laid whipping informed the Weekender. Its distinction between polished edges, cast metal and wood grain informed Bluebonnet. Both boats use their own plans, model generators and material instances. Neither requires the Veyrholm checkout.

| Weekender 22 | Bluebonnet |
| --- | --- |
| [The pulpit](compare.html#c22-deck-fork) has an eye between the fork cheeks, a cross pin, a swaged sleeve and bolted feet. The wire stops at the sleeve. | [The bow cleat](compare.html#bluebonnet-deck-mooring) sits on a four-hole bronze base over dark bedding. Each slotted screw has a recessed seat. |
| [The hatch](compare.html#c22-deck-hatch) has a flared apron moulded to the deck crown. Smooth gelcoat borders the non-skid and picks up a sharper reflection. | [The chain pipe](compare.html#bluebonnet-deck-chain) and [vent covers](compare.html#bluebonnet-deck-teak) have six flange screws, paired key sockets and a rolled edge. Finer grain leaves the caulk seams readable. |
| A five-bolt flange supports the unlettered plain winch. The track and car use the detailed kit geometry. [Halyard ends](compare.html#c22-deck-halyards) have six turns of contrasting twine. | The primary capstans have retaining pins, a polished band and a bright handle socket. Dark iron distinguishes the anchor from the bronze fittings. |

On the high-detail sailing models, the working sheet meets the winch on a tangent and climbs roughly two turns on the Weekender and three on Bluebonnet. The tail leaves the top turn toward the cleat or the trimmer's hand. The Weekender's lazy genoa sheet runs forward of the mast and returns along the side deck. Each boat gained two drum-centre sockets. The previous sockets, their owners and the mesh origins stayed fixed. The Weekender helm holds the mainsheet clear of the knee. The rendering changes leave sailing physics and control bindings unchanged.

The shared kit still supplies the plain winch, track, car and cleats. The Weekender opts out of winch lettering. Six child material instances in the two boats' `Finishes` folders keep their metal, deck and wood treatments local. Bluebonnet uses a spare entry in its fitting palette for blackened iron. The import script budgets fallback triangles per mesh to preserve small fasteners and wheel spokes on hardware without Nanite.

The [original-model pulpit](https://www.catalinadirect.com/shop-by-boat/catalina-22/lifelines-amp-stanchions/bow-pulpit-c-22-lt-85/), [bronze cleat examples](https://www.rigrite.com/Hardware/Cleats/Bronze_cleats.php) and [keyed deck plate](https://metabronzemarine.co.nz/products/deck-plate-with-key/) informed the shapes. Fastener sizes, spacing and finishes are interpretations fitted to the project's own drawings. No vendor artwork or logos are included.

### New Gallery assemblies

| Boat | Open a studio view |
| --- | --- |
| Weekender 22 | [Winch and track](after/hardware-weekender-station.jpg) · [Pulpit and terminals](after/hardware-weekender-pulpit.jpg) · [Halyard coils](after/hardware-weekender-coils.jpg) |
| Bluebonnet | [Capstan](after/hardware-bluebonnet-capstan.jpg) · [Mooring cleat](after/hardware-bluebonnet-cleat.jpg) · [Chain pipe](after/hardware-bluebonnet-pipe.jpg) · [Cowl deck plate](after/hardware-bluebonnet-plate.jpg) |

[Camera arguments for the deck pass and studio stills](deck-cameras.txt)

## First refit


### Weekender 22

| Assembly | What to inspect |
| --- | --- |
| Mast and boom | The mast-bend material still drives the spar. The vang has a lower fiddle at the mast tang and an upper fiddle at the boom bail. Its three live runs take their endpoints from the sheaves. |
| Mainsheet | The traveller base and stops share the hull. The car and cam fiddle slide together. The four live sheet runs go to the sheaves, and the tail leads from the cam toward the helm. |
| Cockpit and helm | The seat lids have a dark gasket line, hinge leaves and flush pulls. The wooden tiller, pintles and kick-up blade use the existing pivot and hand positions. |
| Bow and stern | The forehatch, bow eye and horn cleat can be inspected as one assembly. Look for the stern ladder's mounting plates, hinge pins and shoes beside the quarter-mounted outboard. |
| Cabin | A brass lamp sits on the dinette bulkhead. A small stainless handle marks the centre insert of the V-berth. The galley and dinette export as separate Gallery entries. |

The original swing-keel boat's manual shows the masthead rig, boom and tiller in profile and the dinette, galley and V-berth in plan. The class history identifies the original equipment and distinguishes it from the later New Design and Sport. The locker lid edges and cabin fittings use dimensions fitted to the game's reconstruction. [1977 Catalina 22 owner's manual, pp. 8–9](https://www.catalina22.org/documents/files_pdf/1977-owner_manual.pdf#page=8) · [Catalina 22 class history, original model](https://www.catfleet69.org/documents/Catalina22History2013.pdf#page=24) · [Practical Sailor cockpit and cabin review](https://www.practical-sailor.com/sailboat-reviews/sailboats-21-30ft/catalina-22/)

### Bluebonnet

| Assembly | What to inspect |
| --- | --- |
| Rig and counter | Bronze cheek plates, sheaves, pins and links hang from two boom bands and two counter padeyes. Four live runs follow the existing shipkit's mainsheet plan. |
| Cockpit and helm | The wheel and shaft still turn with the rudder. The bronze binnacle adds graduated marks and a fixed compass rose within the bezel. |
| Foredeck and stern | The forecastle, split sail hatch and lazarette have bronze hinge straps, pins and ring pulls. The centreline hatches keep the existing crown and deck camber. |
| Below decks | The edge of the aft saloon upholstery has a contrasting welt. The forward crew fittings, aft joinery and upholstery export separately for inspection. |

Bluebonnet is the project's own 1937 J. Her own shipkit plans determine the stations and layout. The period photographs and museum records establish the type and silhouette. The bronze ring pulls, compass graphics and fabric choices are interpretations for this boat. [J Class Association 1937 photographs and history](https://www.jclassyachts.com/history-years/1937) · [National Iron & Steel Heritage Museum's Ranger exhibit](https://steelmuseum.org/americas_cup_exhibit_2017/ranger.cfm) · [Contemporary-style Ranger model and fittings inventory](https://www.christies.com/en/lot/lot-458396)

## In the Gallery

In a development build, open **Title → Gallery**. Choose **Deck hardware** or **Cabin fittings** and search for **Weekender 22** or **Bluebonnet**. The two whole boats remain under **Boats**. The stand-alone views come from the same Blender assemblies used by the sailing models.

| Weekender 22 traveller | Bluebonnet binnacle and wheel |
| --- | --- |
| ![Weekender 22 traveller and cam fiddle](after/weekender-traveller.jpg) | ![Bluebonnet binnacle and wheel](after/bluebonnet-binnacle.jpg) |

The hardware motion uses the existing traveller, boom, mast and steering transforms. The compass, hinges and pulls are static. The hull exports retain the original underwater geometry and the existing named attachment points.

[Camera arguments for the exterior and cabin pairs](cameras.txt)

The four original close-ups and seven new assembly views use the studio stage. In a development build on Mac, this opens the Weekender traveller at the capture size.

```sh
RESX=1440 RESY=1000 bash scripts/run-game.sh 5 -SailingNoHud -SailingQuality=Ultra \
  -SailingGallery=/Game/Boats/C22Hero/Details/Deck/SM_C22Hero_CockpitTraveller \
  -SailingGalleryStill
```

## Verification

| Boat | Exported attachment points | Stand-alone Gallery meshes | Unreal model test |
| --- | ---: | ---: | --- |
| Weekender 22 | 96 | 11 | `SailingSim.Visual.C22HeroMesh` |
| Bluebonnet | 31 | 19 | `SailingSim.Visual.BluebonnetMesh` |

The Gallery hardware test checks search results, loaded materials and fallback geometry for all seven new assemblies. It also checks both booms, the Weekender rudder and Bluebonnet wheel. The per-mesh limit is 40,000 fallback triangles.

The Unreal verification run passed 17 tests. It covered both hulls, Bluebonnet's roll, upwind sailing and helm reach, the Weekender's swing keel and rudder, both imported models, game-facing names, Gallery indexing, stage and hardware, winch turns, and rig and sheet clearance. All 11 inspected vertex buffers had zero collapsed tangent frames. The coil preview measures 60 cm from top to bottom. Its three cleats are separate from the spar's exit plates and pole lift so the Gallery frames the coils.

The Weekender was rebuilt from its generator. Bluebonnet's deck fittings were generated on a copy of the validated first-refit hull scene before the full FBX export. The same generation step runs in `build_jclass.py` for future clean builds.

The licence ledger covers the generated meshes, sail samples and cloth textures. The fleet audit also covers the Cruising Cat’s existing trampoline and upholstery maps, verified against their [generator](../../Tools/shipkit/lagoon42/textures/textures_lagoon42.py).

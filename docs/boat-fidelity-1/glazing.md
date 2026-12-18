# Marine glass and acrylic

Use the shared material for an actual opening with a view through it. A dark painted window on a solid cabin needs the opening, an interior and a separate translucent mesh before it can use this material. Keep the opaque frames and rubber on the main boat mesh. The glass travels with the boat and casts no solid shadow.

## Choosing a pane

Use `Tools/blender/glazing.py` and `scripts/boat_glazing.py`. The latter builds `/Game/Boats/Materials/M_BoatGlazing` in place. The importer for either boat can rebuild it without replacing the other boat’s instances.

| Pane | Class | Reference appearance | Material controls |
| --- | ---: | --- | --- |
| Windshield | 0 | Clear, with a faint green edge | ScreenTint, ScreenDensity |
| Cabin | 1 | Cool smoke, darker than the hull windows | CabinTint, CabinDensity |
| Hull | 2 | Neutral blue-gray, with the interior still visible | HullTint, HullDensity |
| Overhead | 3 | Dark solar tint on hatches and sliding roof lights | RoofTint, RoofDensity |

The Veyrholm uses all four in one material section. `pane(fleet, glass, points, outward, kind, uv)` writes a sheet with its exterior normal toward `outward`. Map the visible area to 0–1 in UV0. For a compound surface pass the same coordinate function for every face of a pane. The Pack UV channel carries 2 + class in V. The shader handles either FBX convention for V. Untagged faces are clear interior glass. The J/22 has separate slots and uses a fixed `PaneClass` on each acrylic instance. Its bilge water has a separate shader.

## Finish

`Tools/boats/glazing.hlsl` adjusts background transmission with viewing angle and uses the engine’s forward surface lighting for highlights and reflections. It approximates absorption through one sheet. The density controls opacity at normal incidence, and the tint colors the lit surface. These are visual estimates from photos. They are not measured optical properties. There is no second refracting surface or displacement of the horizon. A slight surface variation bends the reflection. Rain drives droplets and dry evaporation rings collect near the gasket. The pattern uses the pane coordinates and fades at distance.

## Hardware

All points are in boat meters. Profiles in `PORT`, `SHIELD`, `VENT` and `HATCH` give the outward offset and height above the glass in millimeters, followed by the material for the next face. Pass an ordered perimeter and the outside normal to `frame`. The normal sets which side gets the exterior seal. The matching `shield`, `opening_port`, `opening_hardware`, `slider` and `wiper` helpers build the fittings. Record both mesh sources for a glazed Gallery assembly. See `CentreWindscreen` in `Tools/blender/hr69.py`. The modeled hinges, stays, wipers and catches are static.

## Checks

Rebuild the Veyrholm with `bash scripts/make-boat-models.sh --hr69`. The J/22 importer supports `HERO_MATERIALS_ONLY=1`. Run `SailingSim.Visual.Glazing`, `SailingSim.Visual.BoatBudget` and `SailingSim.UI.Gallery.Veyrholm`. Inspect the horizon from the helm, then look through a hull port into the cabin. At an oblique angle the environment should become more visible without obscuring the view straight ahead. Check the upper edge from underneath the roof and the hatch trim from below deck.

# Fiberglass finishes and molded edges

The shared boat material covers white hulls, fiberglass deck moldings and pigmented stripes. The J/22 hero uses the same two detail maps and water reflection calculation over its baked finish. Its blue detail mask selects smooth gelcoat. The red and green masks still control nonslip surfaces and teak.

## Reading the surface

- Inspect a hull at a shallow angle. Long, low variations in the surface bend the reflected horizon. The exposed pigmented finish gives a broader reflection than the polished skin. The smooth curves of the coaming and window returns catch narrow highlights.
- On High and Ultra, examine the surface from arm’s length. The 250 mm tile carries orange peel, faint texture from the glass reinforcement, tapered polishing arcs and occasional shallow pinholes. The detail fades with distance. The normal map stores four times the slope so the small variations survive compression. Both shaders divide the slope by four.
- `T_Detail_Gelcoat_M` is linear. Red represents fine scuffs, green the variation in polish and blue the depth of pinholes. Scuffs broaden the outer reflection and reduce its weight. Oxidation and dirt depend on the existing age, care and wear settings. A water film sharpens the reflection again.
- On the common Substrate material the `ClearCoatRoughness` parameter now feeds the custom node through `FilmR`. The `FinishOut` output controls the second roughness. The J/22 folds the same finish into its single lobe. The game keeps its existing cutoff for rays aimed down into the sea.
- At grazing angles, `Tools/boats/gelcoat.hlsl` estimates the slope of the water below a downward reflection. Three short wave components modulate the reflected sky fraction with wind speed. This approximation fades in calm air and at distance. It does not sample the simulation’s individual waves.

## Reusing the assets

1. Use the existing Topsides, Deck, Bootstripe or CoveStripe slot in a fleet mesh. Packed faces keep their current indices. Avoid giving a nonslip surface a clear coat.
2. For geometry, `Tools/blender/moulded.py` supplies a rolled coaming, a drip edge, a window surround that follows the hull sections and a tapered rubbing strake. Dimensions are in metres in boat coordinates. Pass the local half-beam function for curved shell parts. Use the existing Gallery recorder when adding a new assembly.
3. To regenerate the two maps, run `python3 Tools/boats/make_detail_textures.py --gelcoat-only`. Import them with `scripts/import_boat_detail.py` before rebuilding the boat material library in `scripts/make_materials.py` and the hero surface in `scripts/import_j22_hero.py`. Use `HERO_MATERIALS_ONLY=1` to keep the J/22 meshes.
4. On Mac, `bash scripts/make-boat-models.sh --hr69` regenerates the yacht and its Gallery assemblies. Check `SailingSim.Visual.Gelcoat`, `SailingSim.Visual.BoatShaderLiterals`, `SailingSim.Visual.BoatTextureBudget`, `SailingSim.Visual.FleetMesh` and `SailingSim.UI.Gallery.Veyrholm`.

# Sine-hash audit, main b0256925 (Nov 30 2026), read-only

Source: `origin/main` at **b0256925** (`scripts/make_materials.py`, `scripts/import_j22_hero.py`,
`scripts/import_boat_detail.py`, and the HLSL in `Tools/envloop`), searched for `frac(sin(...) * K)` hashes. Nothing in
any worktree was changed. `Source/` has no HLSL hashes (only CPU `FMath::Sin`), and `Shaders/Private/SailingProbeCopy.usf`
has none. A first automated pass (`audit.csv`, 215 lines in make_materials.py) was grouped and traced by hand into the
table below. I spot-checked two of the top rows against the source: `import_j22_hero.py:190-192` hashes
`(WP.x+WP.y, WP.z)/0.9` in world cm, and `make_materials.py:4227` `SLK_H` has no fmod.

**How to read the flag.** "LIKELY IMPRECISE" means the sine argument can pass about 1e3 rad, where NVIDIA's hardware
`sin` is no longer accurate. It does **not** mean the pattern visibly breaks. On this PC, WB_HASH (about 1.3e5 rad)
cut the wake foam into straight-edged panels, and Hoskins' hash12 fixed it (`../pc-wbhash-b0256925/`). But swapping
FX_H2 (the same about 1.3e5 rad) for pcg2d changed nothing visible (`../pc-fxh2-b0256925/`). Whether a hash shows depends
on what it drives: a value noise that is then thresholded (as `wakeBreak` was) shows its cells, while a jitter or tint
mostly doesn't. So the useful order is the "top suspects" list, which ranks by how visible and how close to the
camera each pattern is. An integer hash (pcg2d or hash12) in place of the sine hashes would remove the class
everywhere.

The audit table follows (traced by a helper agent from the sources above; owners corrected from the automated pass).

---


## Method

I took every `frac(sin(...) * K)` hash in `make_materials-b0256925.py` (215 lines in `audit.csv`, plus a regex sweep that found no others) and in the five files under `other/`. I grouped lines that belong to one hash family in one block, such as the 4 or 8 corners of a value-noise lookup or the octaves of one loop, and gave each group one row. A macro gets one row at its `#define`, and its call sites go in the note.

For each row I read the enclosing HLSL string and the `build_*` that wires it. I traced the cell coordinate to its root and multiplied the largest plausible |cell| by the sum of the dot weights (plus any constant offsets) to get an order-of-magnitude max |argument|. The roots are `p` (map metres), `WP` (map cm: make_materials' `node()` and the J/22 hero both add `MPC_World.RenderOrigin`), `LP` (cm), `UV`, pixel, `Time`, and seed/index.

The audit.csv `hlsl_const`/`py_def` columns are often wrong, and the table uses the corrected owners:
- BOAT_CODE belongs to `build_boat_surface` (M_BoatSurface/M_BoatMast/M_BoatPacked), not `build_lens_distortion`.
- CACHE_HEAD belongs to `build_cloud_cache` (M_CloudCache), not `build_cloud_layers`.
- HOUSE_KIT_* belongs to `build_house_kit_materials`.
- The far-cap shape/colour customs belong to `build_far_cap`.
- The M_Terrain and M_FarWeed code are inline strings in `build_terrain` and `build_far_weed`.

**Assumed magnitudes:**
- Lake |p| up to 2e4 m, coasts up to 6e4 m, so |WP| up to 6e6 cm.
- Boat LP: J/22 hull about ±350 cm, its mast about 900 cm. J-Class and frigate hulls/masts up to about 5000 cm. Where it matters, both values are given.
- World-surface UV is in metres along a part: docks/buildings ≤ about 100 m, house kit ≤ about 30 m. Bridges or roads could run to km, which I did not trace.
- `Time` is game seconds with no Period set on any Time node, so it is unbounded. Values are quoted at 1 h of play.

**Flags:** LIKELY = max |arg| > ~1e3 rad, BORDERLINE = 1e2–1e3, SAFE < 1e2.

**fmod(c, 289) does not make a hash safe with these weights.** The cell is capped at ±288, so 288 × (127.1 + 311.7) ≈ 1.3e5 rad. That is the exact form WB_HASH has at b0256925, the hash that showed the artefacts. FX_H2 and FLK_H have the same form.

**Out of scope:** the `FMath::Sin` uses in `Source/*.cpp` run on the CPU, which computes them accurately in float/double, so they are out of scope and not in the table.

**Already safe:**
- `LENS_CODE` (M_LensWater) uses an integer hash (comment at line 5658) and has no sine hash.
- `mm:3347 amp` has a cell index of 0–2 and is SAFE.

The other sines in the file that look large are periodic patterns, not hashes, and are not in the table: `sin(UV0.x * 1400)` (sail weave), `sin(u*170)` (rain curtain striae), and the star twinkle.

## Summary

**Rows: 165.** That is 147 in make_materials.py, 12 in import_j22_hero.py, 3 in import_boat_detail.py and 3 in the Tools/envloop files.
- **LIKELY IMPRECISE: 146.** That leaves 142 on runtime paths after excluding:
  - 1 debug-only row (DebugFoam);
  - 1 apparently dead row (WorldSurface Pattern 7 riprap);
  - 1 fallback-only row (bark without its scan);
  - 1 row in Tools/envloop that is not shipped (M_Ground).

  Three rows (mm:1234, 1467, 1540) are LIKELY only on big hulls and BORDERLINE on the J/22.
- **BORDERLINE: 18.** Five of them depend on an untraced Seed or uid and could be LIKELY: the four M_Spray rows (mm:727, 732, 746, 752) and bm:52.
- **SAFE: 1** (mm:3347).
- **Already safe by construction:** the LENS_CODE integer hash (not a sine hash, so not in the table). No row uses a wrap small enough to be safe; every fmod-289 row is still ~1.3e5 rad.

Almost every hash in the project exceeds 1e3 rad. The only exceptions are hashes on small integer indices (panel number, crease index, lane round a part). Object-space wear at millimetre cells is often 1e5–1e6 rad even on the J/22. So the useful ranking is not the flag but how visible the pattern is. That means large cells, world-anchored, near the camera, on all tiers or on the player's boat, and in a look that shows correlated cells as straight lines or ruled patterns.

**Top suspects for visible artefacts** (largest arguments, large or near patterns, no wrap):

1. **import_j22_hero.py:192 `bh`, :197 `dh`, :182 `wln`, :209 `p00` (M_J22HeroSurface: the player's J/22 hull).** The spray-hull beads, drips, wet-line edge and rain puddles are hashed from map-frame `WP` in cm, not `LP`. Max args: beads ~8e7, drips ~8e7, puddles ~5e6, wet line ~7e5 rad. Rain rings (:225, ~9e6) and rain beads (:232, ~2e8) are the same. These are on the player's own hull at arm's length, on all tiers. (M_BoatSurface uses `LP` for the same looks. Being world-anchored, the hero's patterns also slide along the hull as she sails, which is a separate bug.)
2. **mm:932 / 943 M_BowWave `h00`/`c00`: bubbly crest noise and lip clumps** from `WP.xy/9` and `WP.xy/34` cm. Max |arg| is ~2e7 / ~3e6 rad, right at the bow, on all tiers. The breaking and Ultra rows (mm:962, 986, 993) are time-driven: they pass 1e3 rad within seconds and reach ~2e6 rad after an hour.
3. **mm:3940 FX_H2 (M_WaterV4 foam hex-tiling taps) and mm:4140 FLK_H (far flecks).** These are the same family as WB_HASH (mm:3993, the known one), with fmod 289 and ~1.3e5 rad. FX_H2 places the foam texture's offsets per tile over the whole sea (caps, wake, trail, windrows, gale), on Medium, High and Ultra. WB_HASH also seeds the whitecap cover variation (mm:4075) and the hull churn (mm:4183).
4. **mm:4227 SLK_H/SLK_VN (M_WaterV4 slicks, windrows, gale streaks).** There is no fmod. Windrow dashes reach ~2e5 rad and gale rows ~1e6 rad. These are long, lake-wide ruled patterns, where hash correlation reads as straight lines (the "too regular" complaint in docs/lake-streaks).
5. **mm:3855 / 3870 M_WaterV4 rain rings and splashes**, from `p/0.4` and `p/0.15` m. Max is ~5e6 / ~7e6 rad, within 80 m / 30 m of the camera whenever it rains, on all V4 tiers.
6. **mm:3099 M_SailCloth Dacron age mottle (0.6 m cells), ~5e3 (J/22) to ~3e4 rad (big sails), and mm:3394 crinkle fold lines (High/Ultra), ~3e5 to ~2e6 rad.** The sails fill the screen from the helm. The crinkle draws the 0.5 contour of the noise, so any lattice correlation shows as straight fold lines.
7. **mm:5405 M_SkyDome cirrus fibres (~1e5 rad, grows with the camera's map position and the cirrus drift), and mm:5431 the star field (~1.5e5 to ~2e5 rad).** These are sky-wide patterns where structured hash error shows as rows of fibres or stars.
8. **mm:6151 M_WorldSurface wear seed per 4 m world cell** (`WP.xy/400`, ~1.4e6 to ~1.9e6 rad), which ages and soils every unseeded dock/kit tile, and **mm:6422 rock run-off streaks** (`WP*0.06` cm, ~1.7e7 rad, riprap). Both are world-anchored on all tiers and visible from the water near shore.
9. **mm:1327 M_BoatSurface grime vn (finest 2.2 cm octave), ~4e4 (J/22) to ~2e5 rad; mm:1245 deck droplets, ~1e5 to ~5e5 rad; mm:1530 black streaks, ~4e3 to ~5e4 rad.** These are on every boat, unconditional or rain/spray-driven, and near the camera on deck and topsides. The deck grime noise also feeds the non-skid blotches, metal tea-staining and anodising.
10. **mm:6882 / 6902 / 6923 M_HouseWall/M_HouseRoof (OSM buildings) bricks, lit windows and shingles** are hashed from map-frame `dot(WP.xy, t)/100` metres: bricks ~9e6, shingles ~3e6, lit windows ~7e5 rad. **mm:7015 M_HouseKitWall lit windows** (`WP.xy/150`, ~2e6 rad) is similar. These are shoreline-wide, and the lit-window pattern shows at night.

Also notable:
- The **time-driven** hashes are not wrong at load but degrade with play time: M_FarCap mm:824/897 (~3e5 rad at 1 h, >1e3 after ~15 s) and the bow wave's breaking and Ultra streaks. The PC may only show these artefacts after some minutes in a session.
- **mm:5178 / 5192 / 5206 M_CloudCache ray-march jitter** (~2e5 to ~3e5 rad, plus ~4e2 rad per refresh): structured jitter shows as banding in the cloud panorama rather than as straight edges.

## Full table

Prefixes: `mm` = make_materials-b0256925.py; `j22` = other/import_j22_hero.py; `bd` = other/import_boat_detail.py; `bm` = other/buildmat_hlsl.py; `gh` = other/ground_hlsl.py; `MG` = other/M_Ground.hlsl. Weights are written as Σ(|weights|). "J/22 → big" gives the value for the J/22, then for J-Class or frigate sizes.

| file:line | name | material: look | input root and scale | max \|arg\| (rad) | tiers | flag | note |
|---|---|---|---|---|---|---|---|
| mm:460 | rnd, rnd2 (461) | M_Rain: rain streak columns (speed, phase, on/off) | col = floor(UV.x·Columns), Columns 180 default, UV 0..1 assumed; ×12.99 / ×78.23 | ~2e3 / ~1.4e4 | all (no gate seen) | LIKELY | Columns can be raised per instance. Columns are vertical anyway, so the visual risk is low. |
| mm:727 | h | M_Spray: droplet clump cells | c = floor(Coord·(9,6) + 17·Seed), Coord 0..1; Σ91.2 | ~6e2 (Seed 0) to ~2e3 (Seed 1) | High+ (UpdateSpray Tier≥2) | BORDERLINE (Seed) | Seed (per-instance custom data 2) is not traced: the local C++ checkout doesn't write it. If Seed is an index rather than 0..1, this becomes LIKELY. |
| mm:732 | hb | M_Spray: sheet strand widths | floor(7·Coord.y + 5·Seed)·91.7 + 13.1·Seed | ~1.1e3 (Seed 1) | High+ | BORDERLINE (Seed) | Same Seed caveat. |
| mm:746 | m00..m11 (747) | M_Spray: mist wisps (Fine) | floor(2.2·q + 9.3·Seed), q ∈ [-1,1]; Σ141 | ~3e2 to ~1.6e3 | Ultra (Fine) | BORDERLINE (Seed) | Same Seed caveat. |
| mm:752 | k00..k11 (753) | M_Spray: mist wisps, 2nd octave | floor(5.7·q + 3.1·Seed); Σ141 | ~8e2 to ~1.2e3 | Ultra | BORDERLINE (Seed) | Same Seed caveat. |
| mm:824 | h1, h2, h3 (825-826) | M_FarCap (vertex): cap life probability and hop offset | (91.7·Seed, n) with n = floor(Time/4 + 7.13·Seed); weights (127.1, 311.7) | ~1.2e4/unit Seed + 312·n; ~3e5 at 1 h | High, Ultra | LIKELY | Time-driven: passes 1e3 after ~15 s. Seed range not traced. Caps are 300–1250 m away. |
| mm:888 | hk | M_FarCap: heap heights along a cap | floor(7·UV.x)·91.7 + 13.1·Seed | ~5.5e2 + 13·Seed | High, Ultra | BORDERLINE | |
| mm:897 | br | M_FarCap: per-cap brightness | (17.9·Seed, floor(ep)+5.3), ep = Time/4 + 7.13·Seed; (127.1, 311.7) | ~3e5 at 1 h | High, Ultra | LIKELY | Time-driven, like h1. |
| mm:932 | h00..h11 (933) | M_BowWave: bubbly noise in the crest/lip | q = WP.xy/9 cm + 0.7·Time; Σ91.2 | ~2e7 (lake) to ~6e7 (coast) | all (no tier gate seen) | LIKELY | **Top suspect.** World-anchored at the bow, near the camera, no fmod. |
| mm:943 | c00..c11 (944) | M_BowWave: lip clumps and gaps | q2 = WP.xy/34 + 0.45·Time; Σ50.5 | ~3e6 to ~9e6 | all | LIKELY | **Top suspect.** |
| mm:962 | b00..b11 (963) | M_BowWave: breaking-crest streaks (bow wave 3) | (16u, 9t − 5·Time), UV 0..1; (27.17, 91.31) | ~4.6e2/s of play; ~1.6e6 at 1 h | all; Breaking at speed | LIKELY | Time-driven. |
| mm:986 | s00..s11 (987) | M_BowWave: Ultra streaks in the lip | (30u, 3t − 2.5·Time); (41.3, 289.1) | ~7e2/s; ~2.6e6 at 1 h | Ultra (VC.b) | LIKELY | Time-driven. |
| mm:993 | dh | M_BowWave: Ultra drop flecks | (80u, 20t − 7·Time); Σ91.2 | ~5.5e2/s; ~2e6 at 1 h | Ultra | LIKELY | Time-driven. |
| mm:1057 | hsh (2 comps) | M_Terrain: garrigue bushes (Land>0.5, Marseille) | cell = floor(p.xy/1.7) m; Σ438.8 / Σ452.8 | ~1.6e7 | all | LIKELY | World-anchored shore scrub. |
| mm:1072 | ang | M_Terrain: mown-lawn stripe angle per 40 m block | floor(p.xy/40); Σ138.4 | ~7e4 (lake) to ~2e5 | all | LIKELY | Blocks are square by design. Correlation would show as neighbouring blocks mown alike. |
| mm:1150 | a00..a11 (1151) | M_FarWeed: clump colour | floor(p.xy/3) m; Σ91.2 | ~1.8e6 | all | LIKELY | Only drawn 120 m to 1 km out. |
| mm:1162 | gn (coarse) | M_FarWeed: gaps along the strip | floor((p.x+p.y)/1.3)·41.3 | ~4e6 | all | LIKELY | Far only. |
| mm:1163 | gn (fine) | M_FarWeed: gap fine octave | floor(4·gs)·17.7 | ~6.5e6 | all | LIKELY | Far only. |
| mm:1234 | wln | M_BoatSurface: ragged wet-line edge (1D) | floor(LP.x/110 cm)·37.13 | J/22 ~1.2e2 → big ~1.7e3 | all | LIKELY (big hulls only; J/22 BORDERLINE) | Every boat. |
| mm:1245 | h | M_BoatSurface: rain/spray droplets on decks | floor(LP.xy/0.9 cm); Σ91.2 | J/22 ~1e5 → big ~5e5 | all (DeckWet>0) | LIKELY | **Suspect:** player's deck in rain or spray. |
| mm:1300 | bl00..bl11 (1301) | M_BoatSurface: oxidation chalk blotches | floor(LP.xz/40 + LP.yy/55) | J/22 ~2e3 → big ~1.5e4 | all; Age≥0 only | LIKELY | Seeded (berthed) boats only. |
| mm:1327 | a00..a11 (1328) | M_BoatSurface: grime value noise vn, 3 octaves (37/9/2.2 cm × WearScale) | floor(LP/2.2 + 34.6) finest; Σ91.2 | J/22 ~4e4 → big ~2e5 | all | LIKELY | **Suspect:** feeds deck grime, non-skid blots, stainless tea-stain and anodising. Unconditional on every boat. |
| mm:1349 | sc00..sc11 (1350) | M_BoatSurface: non-skid scuff mottle | floor(LP.xy/1.5 + (11,0)) | J/22 ~1e4 → big ~3e5 | all | LIKELY | Visible with dirt. |
| mm:1371 | gwH | M_BoatSurface: laid-deck plank grain (J-Class, Surface 18) | plank index (+50 starboard)·12.99 | ~2e3 | all | LIKELY | Marginal. Index range estimated. |
| mm:1380 | gwH | M_BoatSurface: frigate deck plank grain | floor(g.y/25.4 cm)·12.99 | ~2.6e3 | all | LIKELY | Marginal. |
| mm:1404 | rt lerp (1405) | M_BoatSurface: wood ring spacing 1D noise | rq = 0.31·rt, rq2 = 1.7·rt + 5, rt ≈ gw (LP cm, ~1e3 on a J/22 part); ×12.99 | J/22 ~2e4 → big ~1e5 | all; Grain 1 | LIKELY | |
| mm:1407 | ryH | M_BoatSurface: latewood weight per year ring | floor(rt)·78.233 | J/22 ~8e4 → big ~4e5 | all; Grain 1 | LIKELY | Varnished tillers and toe rails, close up. |
| mm:1440 | wlN (×3) | M_BoatSurface: waterline swell/edge/run-off 1D noise | floor(LP.x/1.5)·12.99 | J/22 ~3e3 → big ~4e4 | all; Waterline (seeded or livery scum) | LIKELY | |
| mm:1455 | wlBlot (1456) | M_BoatSurface: waterline slime blots | floor(LP.x/14, zcm/3); Σ91.2 | J/22 ~3e3 → big ~7e3 | all; Waterline | LIKELY | |
| mm:1467 | patchS | M_BoatSurface: dock rash smudges | floor(LP.x/45, zcm/16); Σ59 | J/22 ~5e2 → big ~5e3 | all | LIKELY (big) / BORDERLINE (J/22) | Multiplier is 4375.5. |
| mm:1486 | rwH, rwH2, rwH3 | M_BoatSurface: rust weeps per bolt slot | floor(LP.x/25 + LP.y/61)·{91.7, 23.3, 7.9} | J/22 ~1.5e3 → big ~2e4 | all; rwOn (plain-steel slots) | LIKELY | rwH uses multiplier 437.5 (less amplification). |
| mm:1498 | rwBlot | M_BoatSurface: rust run blots | floor(zcm/3 + 7·rwI)·12.9 | J/22 ~2e3 → big ~2e4 | all; rwOn | LIKELY | |
| mm:1508 | rwM (1509) | M_BoatSurface: rust crust mottle | floor((LP.x, zcm)/0.6); (27.1, 61.7) | J/22 ~4e4 → big ~2.5e5 | all; rwOn | LIKELY | |
| mm:1522 | crust | M_BoatSurface: salt crust line | floor(LP.x/1.5)·12.7 | J/22 ~3e3 → big ~4e4 | all; salt-water berths | LIKELY | Multiplier is 437.5. |
| mm:1530 | sh, sh2 | M_BoatSurface: black rain streaks down the topsides | floor(LP.x/6 + LP.y/37)·{57.31, 13.7} | J/22 ~3.5e3 → big ~5e4 | all | LIKELY | **Suspect:** every hull, streak lanes near the camera. |
| mm:1540 | t00..t11 (1541) | M_BoatSurface: ±3% gelcoat tone patches | floor(LP.xz/160); Σ91.2 | J/22 ~5e2 → big ~3e3 | all | LIKELY (big) / BORDERLINE (J/22) | |
| mm:1624 | lh | M_BoatSurface: laid-deck piece tint | (lidx, lidy) plank/board indices (\|lidx\| ≲ 600 by its constants); (12.99, 78.23) | ~1e4 | all; Surface 18 | LIKELY | lidy range is estimated. |
| mm:1645 | hwN (1646) | M_BoatSurface: hardware rust mottle, 2 octaves | hwP/1.3 cm, 2nd octave ×2.9 (≈LP/0.45); Σ88.8 | J/22 ~2e5 → big ~1e6 | all | LIKELY | Rust lane on fittings. |
| mm:1658 | MET_VN3 (8 corners, 1658-1661) | M_BoatSurface: stainless tea-stain freckles (S=0.25, 0.11 at 1667-68), anodising oxide spots (S=0.3 at 1688) | floor(LP/S), 3D; Σ≈109.5 | J/22 mast ~9e5 → big ~5e6 | all; dirtK>0 | LIKELY | surf 3/4 includes every mast. |
| mm:1709 | cpN (1710) | M_BoatSurface: painted-aluminium paint chips | hwP/0.5 + 3.7, 2nd octave ×2.9; Σ88.8 | J/22 ~5e5 → big ~2.5e6 | all; surf 5, ageK | LIKELY | |
| mm:1736 | b00..b11 (1737) | M_BoatSurface: wood patch field, 3 octaves | (LP.x, 2.5·LP.y)/{37, 9, 2.2}; Σ91.2 | J/22 ~1.3e4 → big ~5e5 | all; surf 6/7 | LIKELY | |
| mm:1745 | WOOD_VN (1746) | M_BoatSurface: wood fine noise (calls 1759, 1766, 1785, 1802, 1811, 1812) | up to (LP.x/1, LP.y/0.1) cm (1759) | J/22 ~1e5 → big ~1e6 | all; surf 6/7 | LIKELY | |
| mm:1755 | sh0, so (×2), sr (1756-1757) | M_BoatSurface: varnish dings | floor(LP.x/4, LP.y/0.4) + offsets; Σ91.2 | J/22 ~2.5e4 → big ~1e6 | all; surf 6, timeK | LIKELY | |
| mm:1836 | milCell | M_BoatSurface: rope mildew specks | floor(LP.xz/0.6); (19.3, 47.9) | J/22 ~8e4 → big ~5e5 | all; surf 9, neglected | LIKELY | Multiplier is 4375.5. |
| mm:1849 | hwF (1850) | M_BoatSurface: galvanised zinc mottle and rust edges | rotated hwP/0.5; Σ59 | J/22 ~1e5 → big ~6e5 | all; surf 12 | LIKELY | Also world trailers and chain. |
| mm:1866 | stSp (1867) | M_BoatSurface: zinc grain and rust specks | rotated hwP/0.18; Σ75.6 | J/22 ~4e5 → big ~2e6 | all; surf 12 | LIKELY | Fades out by 3 m. |
| mm:1904 | ciN (1905) | M_BoatSurface: frigate cast-iron blacking wear | hwP/4 + 2.3; Σ88.8 | ~1e5 | all; surf 19 | LIKELY | |
| mm:1940 | milCell | M_BoatSurface: sailcloth/canvas/webbing mildew | floor(LP.xz/0.6) | J/22 ~8e4 → big ~5e5 | all; surf 9-11, 14 | LIKELY | Same as 1836. |
| mm:1961 | bpN (1962) | M_BoatSurface (PLASTIC_WEAR, shared with M_BoatKit): chalk patches | bpP = hwP; /1.2, /0.39; Σ88.8 | J/22 ~2e5 → big ~1e6 | all; surf 13 | LIKELY | |
| mm:1979 | bpH | PLASTIC_WEAR: stress-whitened scuffs | floor(hwP/1.5); Σ101.2 | J/22 ~6e4 → big ~3e5 | all | LIKELY | |
| mm:1990 | bpM | PLASTIC_WEAR: mildew specks | floor(hwP/0.15); Σ67.2 | J/22 ~4e5 → big ~2e6 | all | LIKELY | |
| mm:2016 | acN (2017) | M_BoatSurface (ACRYLIC_WEAR, shared with M_BoatKit, M_J22HeroGlass): haze and dust | hwP/2.5, /0.8; Σ95.2 | J/22 ~5e4 → big ~2.5e5 | all; surf 15 | LIKELY | |
| mm:2032 | acZn (2033) | ACRYLIC_WEAR: crazing patches | hwP/6; Σ70.4 | J/22 ~5e3 → big ~2e4 | all | LIKELY | |
| mm:2045 | acJ (2 comps) | ACRYLIC_WEAR: crazing Voronoi jitter | floor(hwP/0.25) ± 1; Σ43.8/45.2 | J/22 ~7e4 → big ~4e5 | all; acCrA>0 | LIKELY | |
| mm:2063 | acH | ACRYLIC_WEAR: wiping scratches | floor(hwP/1.2), rotated; Σ≈104 | J/22 ~3.5e4 → big ~2e5 | all | LIKELY | |
| mm:2076 | acWh | ACRYLIC_WEAR: water-spot rings | floor(hwP/0.5); Σ71.2 | J/22 ~6e4 → big ~3e5 | all | LIKELY | |
| mm:2085 | acM | ACRYLIC_WEAR: mildew | floor(hwP/0.15); Σ67.2 | J/22 ~2e5 → big ~2e6 | all | LIKELY | |
| mm:2108 | rbN (2109) | M_BoatSurface (RUBBER_WEAR, shared with M_BoatKit): bloom patches | hwP/2, /0.65; Σ95.2 | J/22 ~5e4 → big ~2.5e5 | all; surf 8, Age≥0 | LIKELY | |
| mm:2122 | rbCh | RUBBER_WEAR: ozone cracks | floor(hwP/(0.35, 0.9)); (41.9, 13.7) | J/22 ~4e4 → big ~6e5 | all | LIKELY | |
| mm:2132 | rbH | RUBBER_WEAR: dock-rash streaks | floor(hwP/(6, 0.35)); (15.7, 77.3) | J/22 ~8e4 → big ~1e6 | all | LIKELY | |
| mm:2144 | rbM | RUBBER_WEAR: mildew | floor(hwP/0.15); Σ67.2 | J/22 ~1.6e5 → big ~2e6 | all | LIKELY | |
| mm:2170 | wbN (2171) | M_BoatSurface (WEBBING_WEAR): bleach and fray patches | hwP/3, /1; Σ83.2 | J/22 ~3e4 → big ~4e5 | all; surf 14, Age≥0 | LIKELY | |
| mm:2191 | wbM | WEBBING_WEAR: mildew clusters | floor(hwP/0.2); Σ67.2 | J/22 ~1.2e5 → big ~1.7e6 | all | LIKELY | |
| mm:2210 | pwN (2211) | M_BoatSurface: frigate paint thinning, 2 octaves | hwP/14 + 7.1, then ×2.7; Σ95.2 | ~9e4 | all; PaintWear>0 (frigate) | LIKELY | |
| mm:2219 | rdN (2220) | M_BoatSurface: frigate run-down grime | (hwP.x/3, hwP.y/80) + 1.9; (17.9, 43.3) | ~3e4 | all; frigate | LIKELY | |
| mm:2268 | nsGh | M_BoatSurface: non-skid grit (0.9 mm cells) | floor(LP.xy/0.09); Σ88.8 | J/22 ~3.5e5 → big ~2e6 | High/Ultra (DetailOn), surf 2 | LIKELY | Within the detail fade only. |
| mm:2270 | nsMh | M_BoatSurface: non-skid mildew | floor(LP.xy/0.12); Σ67.2 | J/22 ~2e5 → big ~1.5e6 | High/Ultra | LIKELY | |
| mm:2361 | rh | M_BoatSurface: rain-drop rings on deck | floor(LP.xy/14); Σ61 | J/22 ~1.5e3 → big ~2e4 | all; rain, within 3 m | LIKELY | Marginal on the J/22. |
| mm:2369 | rbh | M_BoatSurface: rain beads | floor(LP.xy/0.8) (or (LP.x+LP.y, LP.z)); Σ84.5 | J/22 ~4e4 → big ~2e5 | all; rain, within 3 m | LIKELY | |
| mm:2398 | bh | M_BoatSurface: spray beads on the topsides | floor(((LP.x+LP.y), WP.z)/0.9); (17.31, 91.7) | J/22 ~3e4 → big ~7e4 | all | LIKELY | WP.z assumes water at z≈0 (MPC WaterZ default 0); a high water level would raise it. |
| mm:2403 | dh | M_BoatSurface: drips below the wet line | floor((LP.x + 0.7·LP.y)/1.6)·37.7 | J/22 ~1e4 → big ~7e4 | all | LIKELY | |
| mm:3064 | panel | M_SailCloth: panel tone / dye lot | floor(alongLeech/pw)·12.99, pw ≥ 0.2 m (0.9 typ.) | ~1e2 (J/22) to ~7e2; ~3e3 if pw=0.2 on a big sail | all | BORDERLINE | |
| mm:3065 | panel (spinnaker) | M_SailCloth: spinnaker panels | (40 + floor(7·UV1.x)) or floor(UV0.y/pw), ×12.99 | ≲6e2 | all | BORDERLINE | |
| mm:3099 | n00..n11 (3100-3102) | M_SailCloth: Dacron age mottle (0.6 m) | floor(UV0/0.6), UV0 metres; Σ438.8 | J/22 ~5e3 → big ~3e4 | all | LIKELY | **Suspect:** large cells on a screen-filling sail. |
| mm:3108 | sr | M_SailCloth: low mildew specks (Age unset: player and AI sails) | floor(UV0/0.045); (41.3, 289.1); y ≤ 2.5 m | J/22 ~2e4 → big ~3.5e4 | all | LIKELY | Multiplier is 15731.7. Used at 3163. |
| mm:3132 | b00..b11 (3133) | M_SailCloth: tan smudges, 2 octaves | rotated UV0/0.22, /0.08; Σ452.8 | J/22 ~5e4 → big ~3e5 | all; Age≥0 | LIKELY | |
| mm:3142 | fr | M_SailCloth: mildew speck grid | floor(UV0/0.012); (41.3, 289.1) | J/22 ~2e5 → big ~1.2e6 | all; Age≥0 | LIKELY | |
| mm:3143 | fj (2 comps) | M_SailCloth: speck jitter | same fi; (12.7, 77.3), (63.1, 21.9) | J/22 ~6e4 → big ~3e5 | all; Age≥0 | LIKELY | |
| mm:3148 | c00..c11 (3149) | M_SailCloth: mildew clusters | UV0/0.18 + (9.1, 4.4); Σ452.8 | J/22 ~1.7e4 → big ~1.3e5 | all; Age≥0 | LIKELY | |
| mm:3155 | th | M_SailCloth: sail-tape patches | floor(UV0/(1.1, 0.9)); (17.3, 91.1) | J/22 ~1e3 → big ~5e3 | all; Age≥0 | LIKELY | Marginal on the J/22. |
| mm:3332 | jit | M_SailCloth: flaking-crease jitter | floor(UV0.y/0.75 + 0.5)·91.7 | J/22 ~1.1e3 → big ~6e3 | all | LIKELY | Multiplier is 4375.5. |
| mm:3347 | amp | M_SailCloth: clew stress-crease strength | crk ∈ {0..2}·12.99 + 4.1 | ~30 | all | SAFE | |
| mm:3371 | p00..p11 (3372) | M_SailCloth: crinkle patches (40 cm) | UV0/0.4 + (3.7, 1.9); Σ452.8 | J/22 ~7e3 → big ~3e4 | High/Ultra (Detail), Layout<3.5 | LIKELY | |
| mm:3394 | a00..a11 (3395) | M_SailCloth: crinkle fold lines (3 cm, 1.2 cm octaves) | rotated, warped UV0/0.012; Σ438.8 | J/22 ~3e5 → big ~2e6 | High/Ultra | LIKELY | **Suspect:** draws the noise's 0.5 contour. Close range only (pixel fade). |
| mm:3855 | rnd | M_WaterV4: rain rings | cellId = floor(p.xy/0.4 + 0.37·layer); Σ91.2 | ~5e6 (lake) to ~1.4e7 | Med/High/Ultra; Rain, within 80 m | LIKELY | **Suspect.** |
| mm:3870 | sr | M_WaterV4: rain splashes | floor(p.xy/0.15 + 5.3); Σ50.5 | ~7e6 to ~2e7 | Med/High/Ultra; Rain, within 30 m | LIKELY | Multiplier is 24634.6. |
| mm:3940 | FX_H2 (macro) | M_WaterV4: foam texture hex-tiling taps (phase, UV offset per lattice vertex), via FX_TAP, FX_HEX, FOAM_PAT | fmod(c, 289), c = foam-tile lattice (p/3.2 m, /12.8 m) + 17.3 or n·(3.17, 1.93); Σ438.8 / Σ452.8 | ~1.3e5 (capped by fmod) | Med/High/Ultra | LIKELY | **Suspect.** Same family as WB_HASH. fmod 289 is too large for weights of ~439. |
| mm:3993 | WB_HASH (macro, WB_NOISE) | M_WaterV4: wake bubble patches (4000); whitecap cover variation (4075); hull churn (4183) | fmod(c, 289); wb1..3 = rotated p·{2.5, 7.1, 19} m + T drift; hn1/2 boat-frame m + T; Σ438.8 | ~1.3e5 | Med/High/Ultra | LIKELY | The known artefact. The caller reports a Hoskins hash12 fix; it is not in this b0256925 snapshot. |
| mm:4140 | FLK_H (macro, FLK) | M_WaterV4: far whitecap flecks (useTable) | fmod(id + n·(3.17, 1.93) or + n + k, 289), id = floor(wq/(2..4·2^kF)); Σ438.8 | ~1.3e5 | Med/High/Ultra | LIKELY | Same family as WB_HASH. |
| mm:4227 | SLK_H / SLK_VN (macros): slicks | M_WaterV4: light-air slicks (4245-4252) | (along/900, across/160) m, warped, ×2.1, ×0.7; Σ91.2 | ~1e4 to ~2e4 | Med/High/Ultra; slow wind < 6 m/s | LIKELY | No fmod. Lake-wide filaments. |
| mm:4261 | SLK_H / SLK_VN: windrows (4261-4265) | M_WaterV4: windrow lines and dashes | wk = floor(across/14 + …) ~1.4e3; dash (alongR/3.5, 1.37·wk); alongR includes the drift clock | ~2e5 | Med/High/Ultra; within 150 m, ≥3 m/s | LIKELY | **Suspect:** ruled lines (docs/lake-streaks). |
| mm:4300 | GALE_ROW (SLK_H / SLK_VN) | M_WaterV4: gale foam streaks | id_ = floor(across/2.2) ~9e3; SLK_VN(galeAlong/7 + 5.1·id_, id_ + …) | ~1e6 | Med/High/Ultra; ≥24 kn | LIKELY | Whole sea. |
| mm:4384 | hsh | M_WaterV4: DebugFoam pixel dither | floor(SvPosition.xy) ≤ (3840, 2160); (12.99, 78.23) | ~2.2e5 | debug only (-SailingDebugFoam) | LIKELY (debug only) | Could bias PC whitecap-count screenshots. |
| mm:5178 | jit | M_CloudCache: per-texel ray-march jitter | floor(UV·(8192, 2048)) + refreshCount·(7.13, 3.71); (12.99, 78.23) | ~2.7e5 + 3.8e2 per refresh | High/Ultra (cache sizes in comments; Medium not confirmed) | LIKELY | Refresh counter grows without bound. |
| mm:5192 | jitB | M_CloudCache: shadow-shell block jitter | floor(UV·jitGrid), jitGrid (2048, 256) High / (8192, 1024) Ultra, + refresh term | ~5e4 (High) to ~2e5 (Ultra) + refresh | High/Ultra | LIKELY | |
| mm:5206 | h00..h11 (5207-5209) | M_CloudCache: High's bilinear block jitter | c0 wrapped mod 2048 (seam wrap, not a precision cap), c.y ≤ 256, + refresh term | ~5e4 + refresh | High (CacheShadow.w 2) | LIKELY | |
| mm:5405 | h00..h11 (5406-5408) | M_SkyDome: cirrus fibres (3 octaves) | q = (1.2e-4·a, 1.1e-3·b), a, b = metres on a 9 km sheet (camera map pos + ray to 60 km + drift); ×2.03/×2.11 per octave; (127.1, 311.7) | ~2e4 (1st) to ~1e5 (3rd octave) | Med/High per docstring (Ultra not verified) | LIKELY | **Suspect:** sky-wide streaks. Drift grows with time. |
| mm:5431 | h, h2 (5432) | M_SkyDome: star field | floor((ra·cos dec, dec)/0.006) ≤ (524, 262); Σ438.8 / Σ452.8 | ~1.5e5 to ~1.9e5 | Med/High; night | LIKELY | **Suspect:** stars falling in rows. |
| mm:6052 | n | M_TreeCrown: distant crown dapple | floor(1.7·p) 3D, p metres; Σ128.9 | ~1.3e7 | all | LIKELY | Far crowns. |
| mm:6115 | n | M_TreeBark (fallback when the bark scan is missing) | floor(UV·(24, 6)), U once round, V 2 per metre (~40 on a 20 m trunk) | ~2e4 | all; fallback only | LIKELY (fallback only) | |
| mm:6138 | n | M_WorldSurface: asphalt speckle (Pattern 6, and 7 via the same branch) | floor(7·uv), uv metres; Σ91.2 | ~6e4 (100 m part) to ~1e6 (2 km road) | all | LIKELY | Bridge/road UV length not traced. |
| mm:6142 | h00..h11 (6143) | M_WorldSurface: 1.4 m blot (concrete, steel, piling slime, …) | floor(0.7·uv); Σ91.2 | ~6e3 (100 m) to ~1e5 | all | LIKELY | |
| mm:6151 | wh1, wh2, wh3 (6152-6153) | M_WorldSurface: wear seed (age, care, sun, wet) per 4 m world cell for unseeded kit tiles | floor(WP.xy/400 cm); Σ91.2 / 50.5 / 125.4 | ~1.4e6 to ~1.9e6 | all | LIKELY | **Suspect:** world-anchored, large-area, near docks. |
| mm:6184 | b | M_WorldSurface: deck boards (Pattern 1) | floor(uv.y/0.15)·91.7 | ~6e4 (100 m) | all | LIKELY | Multiplier is 4375.5. |
| mm:6188 | pb | WorldSurface deck: per board piece | 91.7·board + 37.3·piece | ~7e4 | all | LIKELY | |
| mm:6198 | ck | WorldSurface deck: checks | floor(uv.x/0.7 + 5·pb)·17.1 + 3.3·board | ~5e3 | all | LIKELY | |
| mm:6203 | kh | WorldSurface deck: knots | floor(uv.x/0.55)·61.7 + 12.9·board | ~2e4 | all | LIKELY | |
| mm:6211 | sh | WorldSurface deck: screw iron stains | (floor(uv.x/0.4) + 7·board + …)·27.7 | ~1.4e5 | all | LIKELY | |
| mm:6222 | cl (6223) | WorldSurface deck: mildew clusters | uv/0.25; Σ59 | ~2.4e4 | all; dkD | LIKELY | |
| mm:6232 | mh | WorldSurface deck: mildew specks | floor(uv/0.009); Σ91.2 | ~1e6 | all | LIKELY | |
| mm:6240 | dh | WorldSurface deck: gull droppings | floor(uv/0.3); Σ50.4 | ~1.7e4 | all | LIKELY | |
| mm:6263 | colH | WorldSurface: piling colour (Pattern 9) | 7.3·floor(a/0.9) + 1.7·floor(0.005·WP.x) + 3.1·floor(0.005·WP.y), WP cm | ~1.4e5 | all | LIKELY | World-anchored. Multiplier is 4375.5. |
| mm:6290 | bq | WorldSurface piling: barnacles | floor((a, z)/0.06), z = WP.z m near water; Σ91.2 | ~7e3 | all; salt | LIKELY | Assumes water at z≈0. |
| mm:6311 | fn (6312) | WorldSurface: black PE float chalk (Pattern 11) | uv/0.12; Σ88.8 | ~7e4 | all | LIKELY | |
| mm:6319 | sh | WorldSurface PE: rub-strip scuffs | 71.3·floor(uv.y/0.025) + 13.7·floor(uv.x/0.45 + …) | ~6e3 | all | LIKELY | |
| mm:6326 | fz | WorldSurface PE: fuzz specks | floor(uv/0.015); Σ91.2 | ~6e5 | all | LIKELY | |
| mm:6342 | hl | WorldSurface: dock box run-down lanes (Pattern 10) | floor(uv.x/0.09)·41.3, box ≤ ~2 m | ~9e2 | all | BORDERLINE | |
| mm:6355 | b | WorldSurface: shingles (Pattern 2) | 31.1·floor(uv.y/0.14) + 17.3·floor(uv.x/0.33) | ~8e3 (30 m) | all | LIKELY | |
| mm:6381 | a00..c11 (6382-6386) | WorldSurface: rock riprap value noise, 43/11/3 cm (MI_World_Rock) | uv·{2.3, 9, 31}, box UVs in metres; Σ{91.2, 50.5, 125.4} | ~2e4 (5 m rock) to ~4e5 (long breakwater UVs) | all | LIKELY | Per-rock UV extent not traced. |
| mm:6422 | s00..s11 (6423) | WorldSurface rock: black run-off streaks | ((WP.x + 0.7·WP.y)·0.06, 1.6·zw), WP cm; Σ88.9 | ~1.7e7 | all | LIKELY | **Suspect:** world-anchored, no wrap. |
| mm:6445 | streak | WorldSurface: concrete run-off (Pattern 4) | floor(3·uv.x)·91.3 | ~3e4 (100 m) | all | LIKELY | |
| mm:6485 | hl, hl2 | WorldSurface concrete (flag 1-3): stain lanes | floor(2.5·uv.x)·{57.31, 13.7} | ~1.4e4 | all | LIKELY | Flag meaning not traced. |
| mm:6526 | wsN0/1/2 (6527-6533) | WorldSurface: weathered steel rust patches, 3 octaves (8, 2.2, 0.7 cm) (Pattern 5) | uv/0.08 and finer; Σ72.4 / 88.8 / 59 | ~1e4 (10 m) to ~3e5 (finest, 30 m barge) | all | LIKELY | |
| mm:6554 | wsH, wsH2 | WorldSurface steel: weep lanes | floor(1.5·uv.x)·{91.7, 17.3} | ~4e3 | all | LIKELY | |
| mm:6574 | hl, hl2 | WorldSurface: ship topsides rust weeps (Pattern 8) | floor(0.9·uv.x)·91.7 | ~8e3 (100 m hull) to ~2.5e4 | all | LIKELY | |
| mm:6585 | band | WorldSurface ship: scrape bands | floor(0.12·uv.x)·12.1 | ~1.5e2 to ~4e2 | all | BORDERLINE | |
| mm:6611 | o (2 comps) | WorldSurface: riprap Voronoi blocks (Pattern 7) | cell = floor(1.1·uv) ± 1; Σ438.8 / Σ452.8 | ~5e4 (100 m) | (apparently unreachable) | LIKELY (dead code?) | `else if (Pattern > 5.5)` (asphalt) comes first in the chain and catches Pattern 7. |
| mm:6628 | lit | WorldSurface: lap-siding windows lit at night (Pattern 3) | floor(uv.x/2.4)·37.7 | ~5e2 (30 m) | all; night | BORDERLINE | |
| mm:6821 | h | M_NavaidPaint: rust run lanes | floor(5·UV.x)·91.7 + 3.1, UV.x round the part 0..1 | ~4e2 | all | BORDERLINE | Assumes UV.x wraps once. |
| mm:6882 | b | M_HouseWall (OSM): bricks | 17.1·floor(v/0.075) + 31.7·floor(u/0.22 + …), u = dot(WP.xy, t)/100 (world m) | ~9e6 | all | LIKELY | **Suspect.** fmod(row, 2) is the stagger, not a wrap. |
| mm:6893 | c | M_HouseWall: stucco mottle | floor(3·(u, v)), (12.9, 78.2) | ~2e6 | all | LIKELY | |
| mm:6902 | lit | M_HouseWall: windows lit at night | 37.7·floor(u/3.2 + seed) + 11.3·floor(v/2.9) + 91·seed | ~7e5 | all; night | LIKELY | **Suspect:** night shoreline. |
| mm:6923 | b | M_HouseRoof (OSM): shingle tabs | 31.1·row + 17.3·floor(u/0.33 + …), u world m; v from absolute WP.z | ~3e6 | all | LIKELY | |
| mm:6981 | b | M_HouseKitWall: bricks | 17.1·floor(v/0.075) + 31.7·floor(u/0.22 + …), UV metres ≤ ~30 | ~7e3 | all | LIKELY | |
| mm:6997 | c | M_HouseKitWall: stucco mottle | floor(3·(u, v)); (12.9, 78.2) | ~3.5e3 | all | LIKELY | |
| mm:7010 | blind (×2) | M_HouseKitWall: half-drawn blinds | 13.7·floor(u/0.9) + 7.9·floor(v/1.5) + 1e-4·WP.x (cm) | ~1e3 (WP term ≤ 600) | all | LIKELY | Marginal. The second hash (×3.1, ×437.5) is ~1e2. |
| mm:7015 | lit | M_HouseKitWall: windows lit at night | dot(floor(WP.xy/150 cm), (37.7, 11.3)) + 7.1·floor(WP.z/290) | ~2e6 | all; night | LIKELY | **Suspect:** world-anchored. |
| mm:7045 | lit | M_HouseKitWall: painted windows lit | 37.7·floor(u/3.2 + seed) + 11.3·floor(v/2.9) + 91·seed | ~6e2 | all; night | BORDERLINE | |
| mm:7071 | b | M_HouseKitRoof: shingle tabs | 31.1·row + 17.3·tab + 91·Tag.x (Tag = UV1) | ~6e3 | all | LIKELY | Tag.x range not traced. |
| mm:7074 | c | M_HouseKitRoof: whole-roof streaks | 12.7·floor(u/3) + 47·Tag.x | ~6e2 | all | BORDERLINE | |
| mm:7077 | c | M_HouseKitRoof: granule speckle | floor(40·(u, v)); (12.9, 78.2) | ~5e4 | all | LIKELY | |
| mm:7078 | lane | M_HouseKitRoof: algae streak lanes | 41.3·floor(u/0.7) + 13·Tag.x | ~2e3 | all | LIKELY | Marginal. |
| mm:7082 | patch | M_HouseKitRoof: replacement shingles | 7.7·floor(u) + 19.3·floor(v/0.7) + 3·Tag.x | ~5e2 | all | BORDERLINE | |
| mm:7089 | c | M_HouseKitRoof: flat-roof mottle | floor(2·(u, v)); (12.9, 78.2) | ~2.3e3 | all | LIKELY | |
| mm:7363 | FW_VN (macro, 7364) | M_CrewFabric: sun-fade, grime and mildew blotches (9, 3.1, 14, 4.3, 5 cm) | fwP = UV0·UVm·100 cm (≤ ~100), /3.1 + 5.3 worst; Σ88.8 | ~3.4e3 | all; Age≥0 and Kind≥1 (seeded crew) | LIKELY | |
| mm:7388 | fwPh | M_CrewFabric: pilling | floor(fwP/0.12); Σ101.2 | ~8e4 | all; within 1.5 m | LIKELY | |
| mm:7406 | fwMh | M_CrewFabric: mildew specks | floor(fwP/0.18); Σ67.2 | ~4e4 | all | LIKELY | |
| j22:89 | bl00..bl11 (90) | M_J22HeroSurface (player's J/22): chalk blotches | floor(LP.xz/40 + LP.yy/55), hull LP ≲ (350, 125, 150) | ~6e2 | all | BORDERLINE | Gated by timeK/dirtK. |
| j22:106 | a00..a11 (107) | M_J22HeroSurface: grime vn, 3 octaves (37/9/2.2 cm) | floor((LP.xy + 0.6/−0.4·LP.z)/2.2 + 34.6); Σ91.2 | ~1.2e4 | all | LIKELY | **Suspect:** player's deck. |
| j22:124 | sc00..sc11 (125) | M_J22HeroSurface: non-skid scuff mottle | floor(LP.xy/1.5 + (11, 0)) | ~1e4 | all | LIKELY | Player's deck. |
| j22:150 | wlN | M_J22HeroSurface: waterline 1D noise | floor(LP.x/1.5)·12.99 | ~3e3 | all; Waterline | LIKELY | |
| j22:163 | wlBlot (164) | M_J22HeroSurface: waterline slime | floor(LP.x/14, zcm/3) | ~2e3 | all; Waterline | LIKELY | |
| j22:173 | patchS | M_J22HeroSurface: dock rash | floor(LP.x/45, zcm/16); (41.3, 17.7) | ~4e2 | all | BORDERLINE | |
| j22:182 | wln | M_J22HeroSurface: ragged wet-line edge | floor(WP.x/110), **WP map cm**; ×37.13 | ~7e5 (lake) to ~2e6 | all | LIKELY | **Top suspect.** World-anchored on the player's hull (M_BoatSurface uses LP.x). |
| j22:192 | bh | M_J22HeroSurface: spray beads on the topsides | floor(((WP.x + WP.y), WP.z)/0.9), WP cm; (17.31, 91.7) | ~8e7 | all | LIKELY | **Top suspect.** |
| j22:197 | dh | M_J22HeroSurface: drips below the wet line | floor((WP.x + 0.7·WP.y)/1.6)·37.7 | ~8e7 | all | LIKELY | **Top suspect.** |
| j22:209 | p00..p11 (210) | M_J22HeroSurface: deck puddle noise | floor(WP.xy/37); Σ91.2 | ~5e6 | all; Puddle>0 | LIKELY | **Top suspect** in rain. |
| j22:225 | rh | M_J22HeroSurface: rain rings | floor(WP.xy/14); Σ61 | ~9e6 | all; rain, within 3 m | LIKELY | |
| j22:232 | rbh | M_J22HeroSurface: rain beads | floor(WP.xy/0.8); Σ84.5 | ~2e8 | all; rain, within 3 m | LIKELY | |
| bd:132 | h00..h11 (133) | M_RigRope: grime patches along a line | floor(0.9·UV.x, 3.1·look), UV.x in lays (~250 to 600), look ≤ 15; (12.99, 78.23) | ~1e4 | all; Age≥0 | LIKELY | |
| bd:138 | s00..s11 (139) | M_RigRope: hand/cleat smudges | floor(4·UV.x, 2·UV.y + 7·look) | ~4e4 | all; Age≥0 | LIKELY | |
| bd:145 | sp | M_RigRope: mildew specks | floor(UV·(90, 60)) | ~7e5 | all; neglected | LIKELY | |
| gh:82 / MG:19 | GroundFn::Hash (VNoise at MG:35-38, 64, 128, 161-162; direct at MG:177) | M_Ground (Track A, Tools/envloop): layered ground noise, mown-stripe blocks | p world metres; finest p/0.9; i.x·127.1 + i.y·311.7 | ~1e7 (lake) to ~3e7 | not runtime yet | LIKELY (not shipped) | Only referenced from Tools/envloop. The planned scripts/import_ground.py would ship it as is; the header comment already notes the GPU sin differs. |
| bm:52 | jit, jit2 (53) | buildmat (planned M_HouseKit_Wall/Roof, Tools/envloop): per-unit anti-tiling shade | 91.7·uid + 12.99·tx + 78.23·ty, tx, ty tile indices (UV m / tile), uid = mask B | ~1.2e3 (uid ≤ 1) to ~2e4 (uid ≤ 255) | not runtime (offline renders) | BORDERLINE (uid) | uid encoding not traced. |
| bm:119 | patch | buildmat: replacement roof patches | 7.7·floor(UV.x) + 19.3·floor(UV.y/0.429) | ~7e2 | not runtime | BORDERLINE | |

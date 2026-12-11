# A storm sky that moves: churn, textured underside, scud

Storm plan rank 2, "Bring the storm sky to life" (the Claude Doc "Storm visuals: deep dive and improvement plan", Dec
2026), Mac material slot Mon Dec 7, for the Dec 18 release. What was wrong (read from main): the storm cloud only drifted
sideways as a block (the cloud shader had no time term besides the drift), there was no low ragged cloud under its base,
and the sky under the deck was one flat grey.

## 1. Churn (M_CloudLayers, `CLOUD_CODE`'s `//@STORM_CHURN@` block)

The storm cloud's own texture now rises slowly up the shelf's face and back over it, the roll a shelf cloud shows. It is
one more sample of the shape noise inside the march the cloud shader already runs, and only where there is storm cloud.

Why it can't bring the grain back (the cloud renderer turns anything that changes too fast or too finely into speckle):
- **A rigid shift, never a warp.** The whole storm texture slides along one direction, so nothing stretches however long
  a session runs, and it is filtered exactly like the still texture (the march's footprint, 110 m or more).
- **A hard speed cap.** `SailingStormSky::kChurnMaxSpeedMs`, 8 m/s, whatever the storm or a launch argument asks
  (`FChurnClock::Advance` clamps it; a long frame steps a quarter second at most). At 30 fps that moves the texture 0.24%
  of its finest footprint a frame.
- **Not in the far sky.** Full churn within 2.5 km of the camera, none past 4.5 km, where the live clouds hand over to the
  sky cache's panorama (marched a strip at a time over four seconds; with motion its strips would disagree). The fade is by
  value (the still and the moving samples cross-faded), so the band between doesn't stretch either.

Speed: a quarter of the front's speed plus the wind, 2 to 8 m/s. `-SailingChurnSpeed=<m/s>` sets it for look rounds
(still capped), `-SailingNoChurn` turns it off. A squall line (the gale's) has no storm layer, so it doesn't churn.

## 2. Textured underside (`//@STORM_UNDERSIDE@`)

Under the shelf and the rain core, not at the shelf's clean leading lip, the base now hangs in lumps 200 to 500 m across
(the billow noise at a 2 km tile): thinner between them, darker on their crowns, paler in the gaps (`CHURN` UnderEat 0.45,
UnderTone 0.8, dark 0.7, light 1.2 in `scripts/make_materials.py`). Near the camera the lumps drift with the outflow
(capped at 12 m/s); far off, and in the sky cache, they are the same lumps standing still, so the handover matches. The
pale gaps never push the cloud's AO past 1. It is on Ultra only: on Medium it cost 0.63 ms in the shelf-arriving
view (Mac, Dec 5: 62.7 fps without it, 60.3 with), most of Medium's 0.79 ms storm budget, and High had no room for it.

**Compiled variants (Dec 5).** Turning a block off at run time was not enough: the Mac measured the rebuilt cloud
materials about 0.4 ms slower on High with the underside and churn switched off, the same as main's materials swapped
in gave back (the code inside the march costs registers whether it runs or not). So `make_materials.py` builds three
cloud materials and two caches (`CLOUD_VARIANTS`, `CACHE_VARIANTS`): `M_CloudLayers` (churn and underside, Ultra),
`M_CloudLayers_Churn` (churn only, Medium and High), `M_CloudLayers_Plain` (neither: exactly the sky before the storm
sky), and `M_CloudCache` (still underside) and `M_CloudCache_Plain`. `ASailingEnvironment::BeginPlay` picks one
(`PickSkyVariant`, logged as "Sky variant: ..."); a variant not built yet falls back to the full one with a warning.
`-SailingUnderside=1` takes the full one on any tier, `-SailingUnderside=0` turns the underside off in it (`CloudUnderside`,
copied to the cache), and `-SailingSkyVariant=full|churn|plain` picks one for measuring. Rebuild with
`MATERIALS_ONLY=build_cloud_layers,build_cloud_cache`.

**Medium under a storm (Dec 9).** Bean's card on the storm budget: the textured underside comes to Medium and
High, each tier keeping it only while the Mac shows it 2 fps over its floor (`kStormUndersideMedium`,
`kStormUndersideHigh` in `SailingEnvironment.cpp`; a tier that misses goes back to `false`). High missed: main itself
reads about 46 fps on the gate's lake storm view (Mac, two sessions Dec 9), and the underside cost 1.3-1.4 ms on High's
shelf-arriving view (the block runs in view and shadow samples wherever the storm base fills the frame), so High keeps
the churn-only sky and never swaps. The rest of this paragraph is Medium's. Fair weather must cost
nothing, and the full variant costs about 0.4 ms even with no storm in the sky, so those tiers keep `M_CloudLayers_Churn`
and `ASailingEnvironment::UpdateSkyVariant` swaps to `M_CloudLayers` (and the cache to `M_CloudCache`) when a storm front
with a storm layer comes into play: at the start of a thunderstorm session, when a real day's front starts, or when the
menus change the conditions, while the deck is still kilometres off. It swaps back only when the front is gone (new
conditions, or a real day's storm window closed after the storm layer has emptied), never under the deck; a cache
panorama in progress starts over with the new cache. The swap is the water's ship wake one (a new instance, `CopyParameterOverrides`), both variants loaded at
BeginPlay; the log says "Sky variant: <material>, <cache> (storm in play|gone, <ms>)". Switches: `-SailingUnderside=0` keeps
Medium and High on the churn variant all session (main's sky before Dec 9: the price of the change), `-SailingUnderside=1`
the full one all session, `-SailingSkyVariant=` any one all session. Ultra and Low are unchanged.

## 3. Scud cards (M_Scud, `ASailingEnvironment::UpdateStormSky`)

Ragged low cloud racing under the deck. Each is a see-through card facing the camera, lit like the rain curtains (the sun
through the deck above it, the sky light, the lightning), its cloud from the billow and detail noise in a loose oval, torn
at the edges and boiling slowly. Three looks were tried on the Mac stills (Dec 5): faint soft smudges, then smooth dark ovals (at a 2.5 km noise tile a 900 m
card saw less than one billow lobe), then round lobed "leopard spots". The fourth stretches the billows about seven to one
along the card, adds an octave at 2.3x for ragged variation and frays the edges with one detail layer, cut gently
(`SCUD` Edge 1.3) so the shreds thin into the deck; opacity 0.85, a neutral grey albedo 0.26. Three texture samples per pixel.
The Mac read the fourth as scud (Dec 5: long thin ragged streaks in two or three bands, nothing pops, 21.20 vs 21.19 ms
with and without on High) but a little combed up close, so the fifth gives each band its own slant (up to about 3 deg)
and streak length (0.6x to 1.4x) from sines of the height 120 and 170 m long; no extra samples.
The ISM keeps one instance per card of the tier, spares at zero
scale, so the count never changes under it.

| Tier | Cards |
|---|---|
| Low | none |
| Medium | 8 |
| High | 24 |
| Ultra | 40 |

- **Where:** under a thunderstorm from 300 m behind its shelf's lip through the rain core, gone at its back
  (`StormScudAt`); in a gale or a squall line everywhere under a dark deck from 22 kn, full at 32 (`GaleScud`).
- **Height:** half to four fifths of the deck's base (230 to 420 m under the shelf). **Size:** 350 to 900 m wide, 120 to
  300 m tall.
- **Motion:** the wind at their height (1.3 times the 10 m wind, capped at 25 m/s), downwind. Each card belongs to a cell
  of a grid that drifts with that wind, so it keeps its size and seed as it crosses the sky; cards come and go only at the
  edge of the 6 km ring, faded out. They fade in from 150 to 400 m from the camera, so you never sit inside one.
- `-SailingNoScud` turns them off; `-SailingScudCards=<n>` another count (measuring). Without the Mac's rebuilt `M_Scud`
  the game simply shows none.

## 4. No hard boat shadow under a dark deck

The Mac's reference stills (Dec 5) showed the boat casting a sharp shadow on the water under the storm deck, on every tier,
which reads as direct sun. The cause: the direct beam kept a 12% floor whatever the march toward the sun found, and only a
closed stratus deck took that floor away, never a storm's or a gale's deck. Now a deck darker than 0.55 overhead (gone at
0.85) takes the floor away too. Only the floor: the march toward the sun still decides the rest, so ahead of the shelf
(where the boat's darkness is already high, 0.74 at 500 m) the sun still shines on her, and a fair day's gaps stay sunlit.
`-SailingClassicDeckSun` compares.

## Cost (estimates, not measured)

Churn and underside: two more noise samples per storm step near the camera, about 0 to 0.1 ms on High. Scud: 8 to 40
see-through cards, about 0.1 to 0.2 ms. The ledger is `docs/storm-budget/`.

## Tests and checks

- `SailingSim.Visual.SkyChurn`: only a thunderstorm churns; the caps hold; a hitch can't jump it; under 1% of a footprint a
  frame; gone by 4.5 km; an hour of steps all forward.
- `SailingSim.Visual.ScudCards`: cards per tier; in the ring, under the deck, wider than tall; none where the weather has
  none; a card moves with the drift keeping its seed and size; the near ones never drop out; speeds capped; where a storm
  and a gale put them.
- `python3 -I Tools/clouds/check_sky_churn.py` (offline): the shader blocks go in at their markers and only there, braces
  balance, the C++ and the material agree on the distances, the churn stops before the cache, the cache's panorama has no
  motion, the wraps land on whole noise tiles.
- `SAILING_CLASSIC_SKY_CHURN=1 scripts/make-content.sh` builds the cloud material without the blocks.

## Checks asked (Mac and PC)

- Mac: `MATERIALS_ONLY=build_cloud_layers,build_cloud_cache,build_scud` material rebuild; build; tests
  `SailingSim.Visual`; storm gate; the storm reference set on this build (`scripts/storm-reference.sh pr-<sha>`), and
  `ONLY=under-deck,shelf-arriving,gulf-gale-air EXTRA="-SailingNoChurn -SailingNoScud -SailingClassicDeckSun"` for the
  before in the same build. Clips are what to look at: does the shelf roll, does the scud race, is there any grain.
- Medium cost of the underside: `ONLY=under-deck,shelf-arriving EXTRA=-SailingUnderside=1` on Medium beside the default.
- Cost of each variant: the storm view on High and Medium with `-SailingSkyVariant=plain`, `churn` and `full` beside main, alternating.
- PC: MSVC build, `SailingSim.Visual` tests, the reference set's Ultra stills and clips.

Dec 11 2026: the underside block was reworked (no texture read, tone only, view samples only, run-time numbers) and is
drawn on Medium, High and Ultra: docs/storm-underside/. The CHURN Under* constants above are gone.

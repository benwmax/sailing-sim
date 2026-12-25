# Boat skins (v1: the skin file, the loader, the built-in skins and the Customize screen)

Plan: the Claude Doc "Ready About: boat skins plan". A skin is how a boat looks, as one small file a player can load
and unload: paint, wear, sails and rope colours. The Customize screen (from the Boat screen, on the showroom) edits
one; `-SailingSkin=<id>` puts one on for stills.

Nothing here touches the physics, a material, a script or an asset: skins move parameters the materials already have.

## The file

`Saved/Skins/<id>.skin.json` (the file's name is the skin's id). Every section and every field is optional; what is
missing leaves the boat as her class has her, so a skin can change only the sails, and taking it off puts her back.

```json
{
  "format": "ready-about-skin",
  "version": 1,
  "id": "my-navy",
  "name": "My navy",
  "boat": "J22",
  "paint": {
    "hull": "#1C2A44", "deck": "#F2F0EA", "nonSkid": "#D9D7D0", "bottom": "#2E4F8A",
    "boot": "#B3201B", "cove": "#D9B33A", "trim": "#9A6233", "spars": "#17191C"
  },
  "wear": { "level": "club" },
  "sails": { "cloth": "#EDE6D3", "number": "402", "classMark": true },
  "lines": { "mainsheet": "blue_solid", "jibPort": "red_white_fleck", "jibStarboard": "green_white_fleck", "control": "yellow_black_fleck" }
}
```

- Colours are `#RRGGBB` (sRGB). `"boot": "none"` and `"cove": "none"` take a stripe off; `"trim": "none"` is no teak (the
  rails take the deck's colour); `"spars": "bare"` leaves the anodised aluminium.
- The file's name is its id: `<id>.skin.json`, lower-case letters, digits and hyphens. A file named any other way is not
  listed (a log line says so).
- `wear.level`: `new`, `months`, `club` (the boat every class already is; changes nothing), `classic` (decades, well
  kept), `neglected`. Or the exact pair `"ageYears"` (0 to 60) and `"care"` (0 to 1), which beats the level. These are
  the texture loop's Age and Care.
- `lines`: a colourway from `Inputs/rope/colourways.json` by name, per role. The wires are never recoloured.
  The default jib sheets share `ocean_silver_fleck`. Select `red_white_fleck` for port and `green_white_fleck`
  for starboard to distinguish the sides by colour. `slate_silver_mix` is available for any line role.
  The cut end and its protective whipping keep their own colours.
- `boat`: the class she was made for (the save's boat ids). A skin made for another class is not listed for this one.

## Safe to take from someone else

A skin names colours and things the game ships, and nothing else: no paths, no scripts, no material names. The reader
(`FBoatSkin::FromJson`) refuses a file over 64 KB or of a newer version whole, with a message; clamps every number;
cleans the id to `[a-z0-9-]` (40 characters) and the name to letters, digits and a few marks (32); and drops every field
it does not know. A file can never claim a built-in's id. `SailingSim.Skin.BadFiles` holds this.

## Built-in skins

Made in code from the boat catalogue's colour schemes (`BoatSkinStore::BuiltIn`), so they cost no files. Ids are
`builtin-<boat>-<name>`. The J/22 has nine: `factory-white`, `late-model`, `race-polished` (new), `navy`, `red`,
`dark-grey`, and three wear looks on the factory white: `showroom`, `well-loved`, `barn-find`. The Sunfish has six (its
red-stripe and blue-stripe schemes differ only in the sail's stripes, which a livery does not hold yet, so they are one skin).

## In the game

- `ASailboatPawn::RebuildBoatVisuals` puts the skin over the class's livery (`FBoatSkin::ApplyTo`): only the player's
  own boat (not traffic, not the ghost) reads `-SailingSkin=<id>` or the save. `SetSkinPreview`/`ClearSkinPreview`/
  `RefreshSkin` are for the Customize screen.
- Wear: the level sets the livery's four wear channels and, on the hero's materials, Age and Care (the same path as
  `-SailingBoatAge`, which still wins).
- Ropes: the rig lines keep their looks; the colour column sent to `M_RigRope` is remapped per role
  (`FBoatSkin::RopeColumns`), on the rope, knot and coil sections only.
- Sails: cloth colour, number, class mark on or off.
- The save: `"boats": { "J22": { "skin": "my-navy" } }` (`FSailSave::BoatSkins`, `SailSaveStore::BoatSkin`/`SetBoatSkin`);
  version unchanged, an older file reads as no skins, unknown fields per boat are kept.

Online-readiness: skins are cosmetic and never reach SailingPhysics (rule 1); any vessel can wear one, nothing asks for
"the player" beyond choosing whose saved skin to read (rule 2); the file is versioned with string ids (rule 7).

## Paint on the hero J/22

The first Mac stills (Nov 13, `Inputs/skins-stills/` on the inputs branch) showed paint on the Sunfish and not on the
hero J/22: her hull, deck and teak are baked textures (`M_J22HeroSurface`), so no slot takes a livery colour. The
material now paints its zones from six vector parameters the pawn sets from the skin (`PaintHull`, `PaintBottom`,
`PaintBoot`, `PaintDeck`, `PaintNonSkid`, `PaintTrim`; alpha 1 paints, the default 0 leaves the bake, so a boat without
a skin is unchanged). The zones: the hull above and below the taped waterline, a boot stripe 7 to 9.5 cm over it, the
deck moulding's smooth gelcoat, its non-skid (the detail mask's red), the teak (green). The paint is scaled by the
bake's brightness, so her shading, registration numbers and marks stay, and the wear weathers the paint as it does the
gelcoat. Only what the skin names is painted. She has no cove stripe to paint yet.

This is a change to `scripts/import_j22_hero.py`: the Mac rebuilds the material (`HERO_MATERIALS_ONLY=1`) and commits
it, and the pull request needs Bean's label. The three wear looks (Showroom new, Well loved, Barn find) carry no paint,
so they leave her colours alone.

## The Customize screen

Boat screen > Customize (C, or Y on the pad; not for a locked boat). `ESailScreen::Customize`, `UI/SailCustomize.cpp`;
the editing itself is `FSkinEditor` (`SkinEditor.h`, plain logic: the draft, undo and redo, what saving does), so the
tests drive it without Slate. The showroom stays up (`SailShowroom::StageFor`): the boat on the right wears the draft as
it changes (`ASailboatPawn::SetSkinPreview`, at most eight times a second while a slider is dragged).

- Tabs (Q/E, LB/RB): **Skins** (the class look, the built-ins, your own; rename, delete), **Paint** (eight parts; sixteen
  real-boat swatches or your own colour by hue, strength and lightness, capped short of neon), **Sails** (cloth, number,
  class mark), **Lines** (a colourway per rope; Left and Right), **Wear** (the five levels).
- Always there: Use this look (saves and goes back), Save as new, Surprise me (R / Menu), Undo and Redo (Z, Y / X, Y),
  Before (T / L3: her saved look, to compare).
- Nothing is saved until Use this look or Save as new. Back with changes says so once; Back again leaves without saving.
- Saving (`FSkinEditor::SavePlan`): an empty draft takes the skin off; an unchanged skin is named in the save; a changed
  skin of the player's is written over; a changed built-in becomes a new file ("My navy").
- Back also asks when a skin picked on the Skins tab is not the one on the boat (`FSkinEditor::IsUnsaved`). Undo takes
  back a pick too, with the skin it was compared to, so Use never writes one skin's look into another's file.
- Undo steps: every pick is one; only a dragged slider's changes fold into one.
- One switch: `-SailingNoCustomize` takes the button and the key off the Boat screen (`SSailFrontEnd::CustomizeEnabled`).
  Like every dev switch it does nothing in a Shipping build.
- Stills: `-SailingFrontEnd=Customize -SailingCustomTab=<0..4>`.

Not in this version: a camera framing per tab, a name typed from the pad (the pad gets "My navy", "My navy 2"), sail
stripes and designs, stickers.

## Name on the hull

A skin's `"lettering": { "name": "Bluebonnet", "colour": "#1C2A44" }` letters the boat's name on her hull
(`FBoatSkin::FLettering`, Nov 17 2026). The name is typed text, so it is cleaned as a skin's name is
(`FBoatSkin::CleanHullName`: letters, digits, spaces and `. , ' & - /`, runs of spaces as one, at most 18); the colour
is optional and falls to navy, or the gelcoat's white where the skin paints the hull dark (`HullNameColour`).

- **Where.** On both quarters of every boat (`SailingHullName::Place`, `HullName.h`). The hero J/22's place is
  measured on her: 7 cm capitals in the band between the boot stripe and the sheer, from 16 cm forward of the transom,
  within 1.25 m (her transom carries the rudder and the outboard bracket, so the quarters are where J/22s wear a name).
  Every other class (Nov 19 2026) takes that place scaled by her hull length from her physics hull: 16 cm (scaled)
  forward of the stern, the band's middle at 58% of the freeboard there and at most 45% of it tall, so the capitals run
  from about 2 in on the Sunfish to about 15 in on the J-Class. Only topsides facing outboard are lettered, so a
  catamaran wears it on both hulls' outer sides; a hull drawn from her sections (Catalina 22, maxi, Bluebonnet) keeps the
  band on her topside proper, above where the side turns under (85% of the half-breadth) and under the sheer, and on a
  long counter (Bluebonnet's) moves forward, up to a fifth of her length, until there is room (the first stills had her
  name half under water on the counter's curve). The usual colour is judged against the hull she wears (white on
  Bluebonnet's navy); a trimaran only on her main hull (`MaxSideCm`, the material's
  `NameSpan`). A long name is made smaller to stay within the place's length. The frigate has none: her name is carved
  on her stern.
- **How.** The pawn draws the name once per rebuild into a small render target with the menus' title face (Besley
  Bold) through Slate (`SailingHullName::Draw`, `FWidgetRenderer`: the UMG module), white on black, and reads it back into a plain texture kept while the name is the same (a render target bound to the hull material sampled black in the game). `M_J22HeroSurface` (the hero J/22)
  and `M_BoatSurface` on its topsides (`IsHull`; `BOAT_CODE` in `scripts/make_materials.py`, the name's texture on the
  shared clamp sampler since the material already samples 16 textures) lay it on by a side-on projection in the hull's frame (`NameTex`, `NameRect`, `NameColour` in
  `scripts/import_j22_hero.py`'s `DETAIL_CODE`), so it follows the topsides' curve as cut vinyl does, reads bow end
  first on each side, and goes on before the wear, which weathers it with the gelcoat. No name: `NameColour`'s alpha
  stays 0 and nothing changes.
- **The screen.** Paint tab, "Name on the hull": the name, eight vinyl colours, Usual colour, No name. A name alone
  is a look worth saving (`FSkinEditor::SavePlan`).
- After a change to the material: `HERO_MATERIALS_ONLY=1` with `scripts/import_j22_hero.py` (the hero), `MATERIALS_ONLY=build_boat_library scripts/make-content.sh` (the rest).
- Before skins are seen by other players online the name needs the text check and the "default looks only" switch
  the plan asks for; nothing here sends it anywhere.
- Stills: `-SailingHullName="<name>"` letters a name whatever the skin says; `-SailingHullNameDraw=white` fills the rectangle (a check of the place).
- Test: `SailingSim.Skin.Lettering`.

## Tests

`scripts/test.sh SailingSim.Skin`: RoundTrip, BadFiles, Apply, BuiltIn, RopeColourways, SaveField, Ids, Editor, Screen.

## Not yet checked on the Mac

This step was written without a compiler. To confirm there:

1. It builds (clang, and MSVC on the PC) and `SailingSim.Skin.*`, `SailingSim.Save.*` and `SailingSim.Visual.*` pass.
2. Stills, High, at the slip: `-SailingSkin=builtin-j22-navy`, `builtin-j22-red`, `builtin-j22-barn-find`,
   `builtin-j22-showroom`, and the Sunfish's `builtin-sunfish-blue-deck`: which livery colours reach the hero models'
   slots (hull, deck, non-skid, bottom, boot, cove, trim, spars).
3. Whether a wear level reads as doubled on the hero (the livery's wear channels and Age/Care both move).
4. A skin with `lines` set: the sheets, their knots and coils take the colourway and the wires do not change.
5. No skin: stills identical to main, and the boats and crew gates hold.
6. The Customize screen: stills of each tab (`-SailingFrontEnd=Customize -SailingCustomTab=0..4`) at 1920x1080 and
   1280x720; a keys run with `-SailingUIScript` (C on the Boat screen, E through the tabs, R, Enter on Use this look);
   that the panel does not cover the boat, and that a preview's rebuild of the boat's look is not a visible hitch.
   Each preview is a whole `RebuildBoatVisuals` (parts, crew and sail cloth made again, so the sails start from rest):
   if a dragged slider stutters or the sails twitch, the fix is a skin-only path that sets the livery and sail
   parameters on the materials she already has.
7. Typing: Enter in the name and number boxes keeps the focus there (`ClearKeyboardFocusOnCommit(false)`); Escape, or B
   on the pad, gives it back to the screen.

Known and left: the wear ladder is not in order of oxidation (a well-kept classic is less chalky than the club boat, by
design of Age and Care); a file of deeply nested brackets under the size cap is parsed like any JSON (as the save is).

## Later (the plan's v2 on)

Sunfish sail stripe colours (the palette is in `M_SailCloth`'s code: a material change), a name on the other boats, stickers,
finishes, wear that grows with hours sailed (the player can override it), export and import, skins seen by other
players online with a "default looks only" switch.

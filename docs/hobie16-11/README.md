# Hobie 16 rebuild, slice 10: the rebuilt boat in the game

Slice 10 of the Hobie 16 rebuild (plan: <https://claude.ai/artifact/QKsLR7Kyeh9uk9AWraasNC>) cuts the rebuilt model into
the parts the game hangs a boat on and wires them into the pawn. It follows the Catalina 22's game wiring
([docs/c22-12](../c22-12/README.md), [docs/c22-13](../c22-13/README.md)). Slice 9 put her shape into the physics
([docs/hobie16-10](../hobie16-10/README.md)); this slice puts her looks on screen.

The PC imported it on Nov 29 (`Content/Boats/Hobie16Hero`, commit 6660505e). Without the import the fleet model stands in
exactly as before and `SailingSim.Visual.Hobie16HeroMesh` skips its model checks with a warning.

## Words used here

- **Part:** one mesh the game moves on its own: the hull, mast, boom, a rudder's head, its blade, the tiller crossbar,
  the traveller car.
- **Socket:** a named point on a part (the mast's step, the hounds, a rudder's pin) the game reads to place things.
- **Kick-up blade:** the rudder's lower half, which swings up and aft on its pin when it hits the beach.
- **Tiller crossbar:** the bar across the stern that joins both rudders' arms, so one stick steers both.

## What runs

| Step | Where | Command |
| --- | --- | --- |
| Build the model | Mac, PC or cloud (Blender, about 1 min) | `Tools/shipkit/hobie16/build_hobie16.py <dir>` |
| Cut it into parts | same | `Tools/shipkit/hobie16/export_game_hobie16.py <dir> Artifacts/models` |
| Import | Mac or PC (Unreal) | `scripts/import_boats.py hobie16hero` |
| All three | Mac / PC | `scripts/make-hobie16-hero.sh` / `scripts\windows\make-hobie16-hero.ps1` |

`Tools/shipkit/hobie16/game_hobie16.json` says which piece of each build object goes in which part, which game material
each build material takes, and what stays out. The export stops if a build object has no rule or a socket the pawn
reads is missing.

## The parts (cloud export, Nov 29)

| Part | Origin (the game turns it about) | Triangles | What is in it |
| --- | --- | --- | --- |
| `SM_Hobie16Hero_Hull` | the body frame | 132k (Nanite) | both hulls and decks, pylons, frame, trampoline and lacing, dolphin striker, bridle, gudgeons, hiking straps, jib cars, cleats and coils, shroud adjusters |
| `SM_Hobie16Hero_Mast` | the step's ball (`MastStep`) | 2k | the mast, raked 11.6°, hounds band, masthead, halyards up its face. Not Nanite: its material bends it |
| `SM_Hobie16Hero_Boom` | the gooseneck | 6.7k | the boom, the mainsheet's upper block and bail, the outhaul |
| `SM_Hobie16Hero_Rudder` | the port pintles' axis (`RudderPivot`) | 0.4k | the upper casting and its tiller arm |
| `SM_Hobie16Hero_RudderBlade` | the kick-up pin (`RudderBolt`) | 2k | the lower casting, the pin and the blade |
| `SM_Hobie16Hero_TillerBar` | the crossbar's middle at rest | 0.3k | the crossbar, its end fittings, the joint and the 84 in extension |
| `SM_Hobie16Hero_Car` | the car on the track (`Traveler_C`) | 6k | the traveller car, the mainsheet's ratchet block, its cam and spring |

Held to the physics by the export (and by the test once imported): length 5.04 m, canoe bodies 0.2951 m³ against the
physics' 0.295, centre of buoyancy (-0.369, 0, -0.090) against (-0.3705, 0, -0.0889), the blades' foot 0.748 m down (her
draft), the beam over the drawn hulls 2.41 m (the card's).

Left out, because the game draws them live: the standing rigging and the trapeze wires, both sheets (the jib's clew block
too, since the clew moves with the cloth), both sails, and the starboard rudder (the port one is drawn mirrored on its
stock).

## What the game does with them

- **Every Hobie 16** draws the rebuild once it is imported: yours, AI boats and the ghost, as the Catalina 22.
  `-SailingClassicHobie16` keeps the fleet model, for compared stills.
- **Both rudders** turn on their stocks; the starboard one is the port one mirrored.
- **Both blades** kick up together, 85° about their pins, as the physics has it (`BladeKickTurn`).
- **The tiller crossbar** follows both arms' ends as the rudders turn (`ASailboatPawn::TillerBarPose`). Her arms toe in
  5.5 cm, so the two ends' spacing changes a little as they turn: at the full 32° each end is 0.9 cm off the bar's.
- **The traveller car** is the model's own, slid along the track as the traveller is eased. The live mainsheet ends at
  its lower block (the new `MainsheetBlock` socket, 9 cm over the car), carried with the car.
- **The mast** bends as every mast does (its spar slot takes the black `CarbonMast`).

## Materials for now

The texture slice named three finishes the boat library doesn't have yet (trampoline weave, black anodising, cast
aluminium). Until they are added they take the nearest it has: the trampoline Webbing, the anodised bar CarbonMatte and
the mast CarbonMast, the castings Stainless.

## What is not done here

- The 84 in tiller extension is in the crossbar part and doesn't follow the helm's hand yet: the Hobie's helm holds no
  tiller line (`TillerEndCm` is false for her, as before).

## Tests

`SailingSim.Visual.Hobie16HeroMesh`: the blades' 85° kick and the crossbar's pose over ±32° (without the import), then on
the imported model the length, beam, volume, centre of buoyancy, blade foot and draft, the mast step and gooseneck on
the physics' points, every socket the pawn reads, the hull Nanite and the mast not, and every slot a boat material.

## Results (Nov 29-30)

| Where | Commit | Result |
| --- | --- | --- |
| PC (RTX 4090) | 7353ba53 | Build clean (after the C4459 rename), `make-hobie16-hero.ps1` imported the seven parts, every test passes (Visual 112, Smoke 38, Fleet 19). Pushed the Content as 6660505e |
| PC stills | 7353ba53 | Astern, starboard quarter and mid-tack, each with and without `-SailingClassicHobie16` (inputs branch, `Inputs/pr830/pc-7353ba53/stern2/`): both rudders, the blades, the crossbar following the turned arms and the model's car all in place |
| Mac (M5 Pro) | 6660505e | Build clean; `Hobie16HeroMesh`, `C22HeroMesh`, `FleetMesh`, `MultihullCrewSeat`, `Physics.Hobie16` (3), `Smoke` (38) pass |
| Mac boats gate | 6660505e | Passed. High: beam8 56.5, beat15 50.9, marina 54.6, helm-eye 55.7, slip 46.9, crew 46.8 fps |

Seen in the stills and not this boat's: the water just behind the transoms draws as faceted patches with blocky white
streaks, with the fleet model too (the wake or the hull clip close to the camera). It went to the sim thread.

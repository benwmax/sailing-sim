# Hobie 16 rebuild, slice 10: the rebuilt boat in the game

Slice 10 of the Hobie 16 rebuild (plan: <https://claude.ai/artifact/QKsLR7Kyeh9uk9AWraasNC>) cuts the rebuilt model into
the parts the game hangs a boat on and wires them into the pawn. It follows the Catalina 22's game wiring
([docs/c22-12](../c22-12/README.md), [docs/c22-13](../c22-13/README.md)). Slice 9 put her shape into the physics
([docs/hobie16-10](../hobie16-10/README.md)); this slice puts her looks on screen.

The import itself runs on the PC (Git LFS: a cloud session can't push the meshes). Until it is imported, the fleet model
stands in exactly as before and `SailingSim.Visual.Hobie16HeroMesh` skips its model checks with a warning.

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
- The PC's import, the tests on it (`Hobie16HeroMesh`, `FleetMesh`, `HullClip`, the crew tests, the nine filters) and
  stills from it.

## Tests

`SailingSim.Visual.Hobie16HeroMesh`: the blades' 85° kick and the crossbar's pose over ±32° (without the import), then on
the imported model the length, beam, volume, centre of buoyancy, blade foot and draft, the mast step and gooseneck on
the physics' points, every socket the pawn reads, the hull Nanite and the mast not, and every slot a boat material.

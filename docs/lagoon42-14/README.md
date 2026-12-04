# Lagoon 42 slice 13: into the game

The rebuilt Lagoon 42 (slices 0 to 11) cut into the parts the game hangs a boat on, an import for the Mac and the PC, and
the game code that draws her on every Lagoon 42 once she is imported. Until then the fleet model stands in, as before.
This builds on slice 12's physics (draft PR #856, `docs/lagoon42-13`), whose hulls are the rebuild's.

## The parts

`Tools/shipkit/lagoon42/export_game_lagoon42.py` reads the build (`lagoon42.blend`, `Lagoon42_sockets.json`) and writes six
parts to `Artifacts/models`, as `game_lagoon42.json` says. It sorts each build object's loose pieces into a part, or leaves
them out, by rules on each piece's material and place. The method and the checks are the Hobie 16's
(`export_game_hobie16.py`).

| Part | What is in it | Triangles | About |
| --- | --- | ---: | --- |
| `SM_Lagoon42Hero_Hull` | both hulls, bridgedeck, decks, saloon, roof, hatches, cockpit and helm station, crossbeam, bowsprit, trampolines, keels, saildrives and props, deck gear and lines, davits, anchor, rails, the stowed ladder, the furler's foil, the running rigging on the roof, the rig's fittings off the mast | 459,079 | the body frame's origin |
| `SM_Lagoon42Hero_Mast` | the mast with its spreaders, track and masthead, the fittings on it, the stays' tangs, the halyards up its face | 33,246 | `MastStep` |
| `SM_Lagoon42Hero_Boom` | the boom, its fittings, the mainsheet's blocks under it, the open lazy bag and lazy jacks | 15,964 | `Gooseneck` |
| `SM_Lagoon42Hero_Rudder` | the port rudder, blade and stock | 2,360 | `RudderPivot` |
| `SM_Lagoon42Hero_Wheel` | the wheel's rim, five spokes and hub | 1,736 | `WheelHub` |
| `SM_Lagoon42Hero_Interior` | the saloon's furniture, sole and galley, the hulls' cabins and stairs | 33,788 | the body frame's origin |

That is 546,173 triangles in all, under the 3M cap per boat. Every part is Nanite. The mast is too, as Bluebonnet's
(J-Class 14): a cruising cat's deck-stepped mast with swept spreaders and no backstay does not bend that you would see, so
the game holds her bend at zero (`FBoatModelMeshes::bStraightMast`) and her fittings stay in its mesh. The physics doesn't
change.

The export's measurements, against the physics (`Lagoon42HullData.inl`, slice 12):

| | Export | Physics |
| --- | ---: | ---: |
| Hulls' length | 12.790 m | 12.79 |
| Beam | 7.680 m | 7.68 |
| Canoe volume under the waterline | 14.747 m³ | 14.753 |
| Centre of buoyancy (x, z) | -0.193, -0.304 | -0.193, -0.304 |
| Keels' foot | -1.375 m | -1.377 |
| Rudder's foot | -1.118 m | -1.120 |
| Wheel's hub | -2.03, -2.40, 2.50 | -2.03, -2.40, 2.50 |

The keels' and saildrives' bottom paint goes to the library's Keel slot, the same paint. That keeps the canoe slots the
test measures to the two hulls alone, which is what the physics' canoe volume covers. The appendages float on their own
(`AppendageVolume`).

Left out, because the game draws them live: the stays (forestay, uppers, lowers), the mainsheet's falls and the sails. Also
left out: the moored boat's pieces (the zipped lazy bag, the furled jib and Code 0, the main's luff, the ladder let down) and
the starboard rudder, which the game mirrors from the port one (`bMirrorTwinRudder`).

## Sockets

The build's 39 sockets pass through, renamed to the new part names. Three are added for the wheel, from
`cockpit_lagoon42.json`'s helm:

- `WheelHub` (hull): the wheel's centre.
- `WheelAxis` (hull): 10 cm forward along its shaft.
- `WheelRim` (wheel): the rim's top, 33.2 cm over the hub.

The game turns the wheel with the rudders about the shaft, as Bluebonnet's (`WheelTurnFor`). The export stops if any socket
the pawn reads is missing, or if the wheel's pieces are not centred on its hub.

## Materials

Her materials go to the boat library's slots. Slice 10's new library entries aren't in `make_materials.py` yet, so until
they are added each takes the nearest slot the library has:

| Build | Library slot now |
| --- | --- |
| NonSkidGrey | NonSkid |
| Joinery | Laminate |
| Floor | Sole |
| Upholstery | Cushion |
| Counter | BlackPlastic |
| Trampoline | Webbing |
| Galvanised | Stainless |
| Linen | Curtain |
| Screen | CabinWindow |
| Bulb | WhitePlastic |

Spar (the bowsprit) is Aluminium and SailBag is SailCover, as slice 10 says. Adding the new entries is a follow-up. It
needs `make_materials.py`, the Mac's material rebuild and then this import again.

## In the game

`ASailboatPawn::UseLagoon42Hero` draws the rebuild on every Lagoon 42 once `/Game/Boats/Lagoon42Hero` exists: the
player's boat, the gallery's, AI boats and the ghost. The cabins below are drawn on the player's boat only.
`-SailingClassicLagoon42` keeps the fleet model, for compared stills.

`SailingSim.Visual.Lagoon42HeroMesh` holds the imported model to the physics. It checks:

- the canoe's length, beam, volume and centre of buoyancy, the keels' and rudder's feet
- the mast step and the gooseneck, and the wheel's hub and rim
- every socket the pawn reads
- that every part is Nanite and every slot is a boat material

Not imported, it warns and skips.

## The helm at her port station

The helm sailor now sits at the rebuild's helm station, at the saloon's port aft corner. Before, they sat at the fleet
model's seat to starboard. The station is in `CrewPose.cpp`: the deck 2.0 m up, three steps up to it from the 1.05 m
sole, and the seat 2.42 m up and 0.37 m behind the wheel. They stay at the wheel through a tack and gybe, facing forward
with their hands on the rim. The cockpit camera follows their head, so it now looks out from the port helm, through the
roof's helm opening. Seated, their eye is at the roof's top (3.26 m), and the PC's first cockpit still looked into the
hard top's underside and lip. So over the opening the eye stays at least 3.55 m up, as a helm standing at the wheel on
the 2.0 m deck with the head through it (`FBoatModelMeshes::HelmHatch`, the rebuild only). At 3.40, sitting up tall, the
hatch's near rim still filled the lower 40% of the view.

`SailingSim.Visual.MultihullCrewSeat` checks the helm on either tack: 0.3 to 0.5 m behind the hub, on its line.

With `-SailingClassicLagoon42` the fleet model's starboard helm station is empty. The other cockpit crew still use the
fleet's cockpit levels: the bridgedeck's, 1.57 m. The rebuild's sole is 1.05 m, with its settee and lounge at 1.45 m.
Moving them to it is a follow-up.

## Not done here

- **Far copies:** slice 11's light twins (`light_lagoon42.py`) aren't exported as `_Light` parts yet. Nanite handles the
  distance for now.
- **Library entries** for slice 10's materials (above).
- **The berthed dress:** a moored state with the zipped bag, furled sails and the ladder down. The marina keeps the fleet's
  for now.

## Reproduce

```
scripts/make-lagoon42-hero.sh                     # Mac: build (when a source is newer), export, import
scripts\windows\make-lagoon42-hero.ps1 [-Rebuild]  # PC
<python with bpy> Tools/shipkit/lagoon42/export_game_lagoon42.py <build dir> <out dir>   # the export alone
scripts/test.sh SailingSim.Visual.Lagoon42HeroMesh
```

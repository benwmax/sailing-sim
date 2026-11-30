# Hydrofoil moth: into the game (slice 9, Nov 29)

Slice 9 cuts her Blender build into the parts the game moves, with a far-off copy of each, and imports them into
Unreal on the PC. Tools and docs only, so the pull request needs Bean's `bean-approved` label. The game draws her once
the physics thread ("Add hydrofoil Moth physics") adds her boat type and points the pawn at these meshes.

**Result:** she is in Unreal. The export runs from a clean build and gives 9 parts with 126,500 triangles, plus far-off
copies with 13,358 triangles (10.6%) and her 29 fittings' positions. The PC imported all 18 meshes on Nov 30, and its
numbers match the cloud's. Every Visual and Fleet test passed (`Inputs/pr832/pc-bd020230` on the inputs branch). Its
stills showed one fault: the brackets that hold the gantry to the hull were in the rudder's part and would have
swung with the helm. They are now on the hull (below), and the PC imports again.

![The PC's import in the asset gallery: the hull part, the mast, and the rudder part before the fix, with the four gantry brackets floating beside its head](pc_gallery.jpg)

## Words used here

- **Part:** one mesh the game moves as a piece, turning about its **pivot** (for the rudder, the line it swings on).
- **Socket:** a named point on a part (the masthead, the boom's end) where the game hangs sails, ropes and crew.
- **Far-off copy (light twin):** a much simpler mesh, drawn once she is small on screen. The **switch** is the share of
  the screen her part fills when the game swaps to it.
- **Nanite:** Unreal's system for drawing very detailed meshes cheaply. Parts that bend or are thin wires stay off it.
- **Slot:** a material in the game's shared boat library (`MI_Boat_<slot>`).

## The parts

All of this is in `Tools/shipkit/moth/game_moth.json`. Edit that file, never the FBX.

| part | what is in it | turns about | triangles | far-off copy | switch |
| --- | --- | --- | ---: | ---: | ---: |
| SM_Moth_Hull | hull, deck, wings and their mesh, gantry, bow and wand fittings, deck gear, main foil's strut, pod and foil | her origin | 94,058 | 11,716 | 0.008 |
| SM_Moth_Mast | mast, spreaders, tangs and masthead fittings (not Nanite: it bends) | MastBase | 2,904 | 150 | 0.185 |
| SM_Moth_Boom | boom and its blocks | Gooseneck | 3,840 | 188 | 0.082 |
| SM_Moth_Rudder | rudder head (pintles, stock, end block) and blade, tiller, extension, twist grip | RudderPivot | 9,264 | 916 | 0.010 |
| SM_Moth_Elevator | the rudder's lifting foil (hangs on the rudder part) | ElevatorPivot | 1,836 | 6 | 0.036 |
| SM_Moth_Flap | the main foil's flap | FlapHinge | 1,652 | 16 | 0.211 |
| SM_Moth_Wand | the wand and its paddle | WandPivot | 1,574 | 36 | 0.071 |
| SM_Moth_Rigging | shrouds and forestay as built (not Nanite) | her origin | 6,612 | 132 | 0.180 |
| SM_Moth_Lines | mainsheet, vang, cunningham, the wand's shock cord as built (not Nanite) | her origin | 4,760 | 198 | 0.137 |

The main foil is fixed to the hull. She changes her ride height with the flap, which the wand moves through its
pushrod. The game turns the flap, the wand, the elevator (pitched by the twist grip) and the rudder. The rigging and
lines are drawn as built until her live ropes are wired from the sockets, as the keelboats' are.

The loose fittings (blocks, rig fittings) are sorted by where they sit. A piece goes to the mast when it is within 9 cm
of the mast's line or 6 cm of the spreaders' line, to the boom when it is within 9 cm of the boom's line, and otherwise
to the hull. The first try left the spreader tips' fittings on the hull, 2 m up. The spreaders' own line fixed it.
The rudder head is sorted the same way, by a line down the rudder's axis kept to that one object: its pintles, stock
and end block (within 12 cm) turn with the rudder, and the four gantry brackets, 40 to 60 cm forward of the axis, stay
on the hull. The export now stops if a sorted piece lands on a side no part takes.

The sail, its luff sleeve and its battens stay out: the game draws sails as cloth from the physics.

The far-off copies come out a little different on each run (the light-copy search is not repeatable to the triangle),
so the numbers differ by a few percent from run to run: two cloud runs gave 13,294 and 13,358 triangles, and the PC's
gave 12,834. Every run must pass the same 15 mm error limit, and the export refuses to run otherwise. This run's worst
was 14.5 mm.

## Materials

Each of the build's materials goes to a slot of the shared library. Her hull paint is the canoe's `Topsides`, so the
game's hull checks find it.

| build | slot | note |
| --- | --- | --- |
| Hull | Topsides | |
| Deck | Deck | |
| Carbon | Carbon | the mast's carbon becomes CarbonMast on import, which bends |
| Alloy | Aluminium | |
| Foil | CarbonMatte | a stand-in: the library has no satin grey paint yet |
| Rope, Wire | Rope | |
| Grip | Rubber | |
| Mesh | Webbing | drawn solid: the library has no see-through mesh yet |

Slice 6's wear textures are not in this import. The game's library materials stand in for them.

## Checks the export makes

- Every socket a part's pivot or a moving part needs is there (`required_sockets`), or it stops.
- Every object has its far-off copy, and `light.json` says the copy passed, or it stops.
- The mast stays under 40,000 triangles (it bends, so it can't use Nanite).
- The hull's underwater shape matches the build: length 3.355 m, beam 0.380 m, draft 0.194 m and 0.115 m³ below the
  waterline. Those are the numbers the physics thread should hold the mesh to.
- Read back from the FBX files, each part sits on its pivot (the mast starts at its foot, the boom at the gooseneck),
  and the hull carries nothing higher than 0.52 m once the spreader fittings moved to the mast.

## On the PC

```
scripts\windows\make-moth.ps1 -DryExport      # build, far-off copies, then check the parts without writing FBX (about 8 min)
scripts\windows\make-moth.ps1                 # export and import to /Game/Boats/Moth
```

It needs a python with `bpy`, `numpy` and `scipy`. The frigate's `D:\dev\frigate\venv` has them (`$env:BPY` names
another). Build the editor and run `make_materials.py` first. The import writes each part with its own sockets and
its far-off copy beside it as `SM_Moth_<Part>_Light`. The switch sizes go to `Artifacts\models\Moth_light.json`.

On the Mac: `BPY=<python> scripts/make-moth.sh`.

## Reproduce in the cloud

```
<venv>/bin/python -I Tools/shipkit/moth/build_moth.py -- <work>/s
<venv>/bin/python -I Tools/shipkit/moth/light_moth.py -- <work>/s
<venv>/bin/python -I Tools/shipkit/moth/export_game_moth.py -- <work>/s <work>/s/models [--dry]
```

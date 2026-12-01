# Lagoon 42 rebuild, slice 9: the saloon and the hulls below

Slice 9 builds her inside, the part you can walk into. The saloon's floor is at the cockpit's level, so you step
through the open sliding door straight in. Inside are the dinette and its table, a sofa, the navigation desk and the
galley. From the saloon's two aft corners, stairs go down into each hull, where there is a corridor, two bulkheads
with doorways, a cabin with a double berth forward and aft, and a hanging locker. The small things are modelled too,
as Bean asked on Nov 25: split cushions with piping, fiddle rails, ceiling downlights and grab rails, the floor
hatches with their ring pulls, the chart plotter, the breaker panel and the VHF, the sink and tap, the hob's burners,
the oven and fridge doors, the berths' pillows and the cabins' shelves.

It also bakes her walk map: where the player can stand on her decks, in her cockpit and saloon and in her hulls, and
the ways between them.

Nothing is imported into Unreal and nothing in the game changes. The walk map is baked by a tool and is not committed
to `Content/` until slice 13 imports her (the game would otherwise walk today's boat on the new boat's map). The new
files are under `Tools/`, so the pull request needs Bean's `bean-approved` label, and it stays a draft until the
physics thread's slice and the import are through.

![Inside: the saloon looking forward and aft, the galley, the navigation desk, the stairs down to port, and the port hull's corridor looking forward and aft](views.jpg)

![The walk map: blue the decks, orange the cockpit and saloon, green the hulls' floors; red lines the ways between them, yellow the lamps, black the helm's spot](walk.jpg)

![Today's boat (left) and the rebuild so far at her mooring (right)](before_after.jpg)

## Words used here

Slices 0 to 8 explain the boat words used before. These are the new ones:

- **Saloon:** the living room under the coachroof, between the hulls. **Galley:** the kitchen.
- **Dinette:** the seats round the saloon's table. **Settee:** a long seat with a back.
- **Navigation desk** (chart table): the desk with the chart plotter, the radio and the electrics' switches.
- **Fiddle rail:** a low rail round a table or counter edge that stops things sliding off when she heels or rolls.
- **Sole:** a floor on a boat. **Bulkhead:** a wall across a hull. **Berth:** a bed.
- **Hanging locker:** a wardrobe.
- **Companionway:** stairs down into a hull.

## How it's drawn

`Tools/shipkit/lagoon42/interior_lagoon42.json` holds the numbers and `interior_lagoon42.py` turns them into parts. That
script is pure geometry and needs no Blender; `build_lagoon42.py` meshes the parts as five objects and cuts the deck
back over the stairs and the glass out of the open doorway:

| Object | What's in it | Triangles |
| --- | --- | ---: |
| `L42_SaloonSole` | The saloon's teak floor, the plinth under the front windows, the skirts round the walls' feet | 4,608 |
| `L42_SaloonFurniture` | The dinette and its table, the sofa, the navigation desk and its seat, the sliding door's open leaves, the downlights, the ceiling grab rails, the floor hatches | 11,640 |
| `L42_Galley` | The galley's units, counter, sink, tap, hob, oven and fridge | 2,324 |
| `L42_HullStairs` | Each hull's landing, six treads, stringers and hand rail | 3,256 |
| `L42_HullCabins` | Each hull's floor, bulkheads, berths, pillows, shelves, downlights and locker | 11,960 |

The interior is 33,788 triangles against its budget of 800,000.

## The layout

A cruising cat of her size is laid out this way; Lagoon's plans were looked at by eye, never traced or measured. Each
choice is one number in `interior_lagoon42.json`:

- **The saloon's floor** is level with the cockpit's sole (1.05 m over the waterline), with 2.06 m to the ceiling.
- **Over each hull** the deck stays where it is, 0.5 m above the saloon's floor. That makes a ledge the sofas lean on
  and the galley backs onto, and it gives the hulls' corridors their 1.86 m of headroom under it.
- **The galley** runs along the port side, stopping 0.7 m short of the aft wall where the port stairs start.
- **The dinette** is an L of settees in the starboard forward corner round a table on one post, with the sofa along the
  starboard side aft of it. **The navigation desk** is in the port forward corner, facing forward.
- **The stairs** start from a landing in each aft corner and go down forward: six treads and seven rises of 19.3 cm,
  stepping outboard as the hull narrows under them.
- **Each hull** has a floor 0.3 m under the waterline, a bulkhead with a doorway forward and aft of the stairs, a berth
  across the hull in each cabin, and a hanging locker opposite the stairs' foot.
- **The colours** (pale oak joinery, linen-white upholstery, grey counters) wait for slice 10's textures.

## The checks

`build_lagoon42.py` runs the interior's checks. All of them pass:

- **The ways in:** 0.68 m past the galley to the port stairs and 0.78 m past the sofa to the starboard ones; 2.78 m
  across the saloon between the galley and the sofa; 0.92 m between the table and the navigation desk.
- **The stairs:** at least 0.50 m wide, and at least 1.28 m of headroom where a body passes under the deck.
- **The hulls:** 1.86 m of headroom, 1.72 m through the doorways, and the floor at least 0.75 m wide.

## The walk map

`Tools/shipkit/lagoon42/walk_lagoon42.py` bakes the map the game walks the player on (`docs/ship-walk/`), the same
bake as Bluebonnet's, with three decks:

| Deck | What it is | To stand on |
| --- | --- | ---: |
| Deck | The hulls' decks, the foredeck and the trampolines | 31.0 m² |
| Saloon | The saloon, the cockpit and the stern landings, all at the cockpit's level | 12.2 m² |
| Below | Each hull's corridor, to the cabins' doorways | 4.7 m² |

Each deck is one connected piece, and each hull's floor is one piece of its own. The ways between them are the stairs
down into each hull and the moulded step up from each landing to its side deck. The helm's spot is on the cockpit's
sole at the foot of the helm's steps; the raised helm itself is not walked, since its seat has 1.1 m under the roof.
The lamps' spots are at the saloon's and the hulls' downlights. The rig's wires are left out of the bake, as
Bluebonnet's runners are: the shrouds lean in over the side decks, and a sailor goes round them with a hand on the wire.

## For later slices

- **Slice 10** gives the joinery its wood, the cushions their cloth and the counters their stone.
- **Slice 11** makes the light copy. AI boats and the far view don't need the inside.
- **Slice 13** imports her and bakes `Content/TerrainData/Ships/Lagoon42.walk` from the imported build.

## Reproduce

```
blender -b --factory-startup -P Tools/shipkit/lagoon42/build_lagoon42.py -- <work>/s9
<blender python> -I Tools/shipkit/lagoon42/walk_lagoon42.py <work>/s9 <work>/s9/Lagoon42.walk --summary <work>/s9/walk.json
blender -b -P Tools/shapeloop/measure.py -- <work>/s9/lagoon42.blend Tools/shapeloop/sections_lagoon42_rebuild.json <work>/s9/m
python3 -I Tools/shipkit/lagoon42/lagoon42_check.py <work>/s9/m/stats.json <work>/s9/Lagoon42_sockets.json --slice 9
blender -b -P Tools/shapeloop/render_set.py -- <work>/s9/lagoon42.blend Tools/shapeloop/sections_lagoon42_rebuild.json <work>/s9/r --res 1200
blender -b -P Tools/shipkit/lagoon42/render_lagoon42.py -- <work>/s9/lagoon42.blend <work>/s9/v --res 1200 --only saloon_fwd,saloon_aft,galley,nav_desk,stairs,hull_fwd,hull_aft
python3 -I Tools/shipkit/lagoon42/docs_lagoon42.py --slice <work>/rig <work>/s9/r <work>/s9/v docs/lagoon42-10
python3 -I Tools/shipkit/lagoon42/docs_lagoon42.py --walk <work>/s9/walk.json docs/lagoon42-10/walk.jpg
```

`walk_lagoon42.py` needs Blender's Python (the `bpy` module); with `--summary` it also writes the decks' plans as an
`.npz` beside the summary. `python3 -I Tools/shipkit/lagoon42/interior_lagoon42.py` prints the parts and checks
without Blender.

## Next: slice 10, textures

Her own detail maps on High: the gelcoat and the hull windows' tint, the trampolines' mesh, the hard top's underside,
and the saloon's upholstery and joinery.

# Shore power pedestal, detail pass 2 (Dec 16 2026)

`SM_Dock_Pedestal` (`Tools/blender/build_docks.py`, `pedestal()`) is the "Wash" body from the isolated pedestal study's
fourth pass, with the study's hose, ported into the kit generator. It replaces the Nov 9 pedestal (3,770 triangles).

| | Nov 9 | Dec 16 |
| --- | ---: | ---: |
| Triangles | 3,770 | 7,962 (body 6,634, hose 1,328) |
| Size | 347 x 347 mm, 1.12 m | 347 x 347 mm, 1.12 m |
| Slots | 6 | 9 |

What it adds: a kWh meter with a printed scale, needle and six-digit counter behind opaque glass; a breaker panel with
red-tabbed breakers; receptacle lids with drip lips, hinges and screws; a hose bib with a red wheel handle and a coiled
hose on a bracket; a rear access door and louvred vent; a moulded split line; a worn foot (an uneven grime line, chips
along the plinth seam, worn patches up the bevel) and small paint losses.

Kept from the old pedestal: the origin on the deck, X toward the slip, the 1.12 m height, the footprint, and the first
six slots in their order (Dark, Steel, White, Trim, Glass, LampGlow). Added slots: Floats (the hose's black rubber),
SafetyRed (the handle, breaker tabs, the last ticks of the scale) and Roof.

Two choices differ from the study:

- **One Nanite mesh.** The study also made a lighter LOD1 (1,498 triangles) and a seven-section far copy (300) for rows
  of berths. The dock kit is Nanite (`import_world.py`), which does that reduction itself; a classic LOD chain can't be
  built by the import commandlet (`import_boats.py` `add_lods`) and does nothing under Nanite. Both stay in the study.
- **Roof for the wear.** The study drew its weathering in a dark grey Trim. The game's `MI_World_Trim` is near-white
  (0.88), so the tide line, chips and worn patches take `MI_World_Roof` (0.20 grey); the housings stay on Trim.

UVs are the kit's box projection in metres, like every other kit part. `SailingSim.Visual.DockPedestal` checks Nanite,
one LOD, the height, footprint and centring, and the nine slots and their looks.

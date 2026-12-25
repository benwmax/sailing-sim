# From Bimini to the Exumas

Open **Free Sail → Miami to Bimini**. The marked passage still ends west of Alice Town.
Continue by free sailing or scroll to Nassau, Staniel Cay or George Town in the launch list.
Look for the striped coral canopy at Nassau, the open bar with turquoise stools at Staniel Cay
and the blue shutters at George Town. These are illustrative landmarks in the simulation.
The guest piers offer [dock lines, fuel and overnight stays](miami-bimini.md#guest-piers-and-services).
The launch IDs are 10, 11 and 12. For example, use `-SailingSlice=0 -SailingWorld=MiamiBimini -SailingLaunch=11` for Staniel Cay.

With traffic enabled, a local tender runs a circuit off each of these piers.
Busy traffic adds a second boat on the opposite leg. The boats aim for six knots
and use the normal traffic and wake simulation. A launch waits for space around
the player and other vessels. The circuit closes if any sampled lane or shoulder
has less than 1.25 m of simulated water or the local terrain is unavailable.
The George Town circuit runs farther north to clear the beach south of the pier.

The 200 m BahamaBank grid connects the three new 10 m harbour grids to the Straits.
Each harbour covers 25.6 km east to west and 19.2 km north to south.
The Gulf Stream model stays on the original crossing. Virginia Key supplies the tide proxy throughout.
The regional chart adds coastline, land and illustrative piers. The new area has no surveyed channels,
soundings, local hazards or detailed marina traffic. The simulation uses fictional waterfronts.
Never use these maps or depths for navigation.

## How the terrain is made

[build_bahamas.py](../../Tools/coast/build_bahamas.py) downloads the N30W090 surface tile of
[NOAA ETOPO 2022](https://www.ncei.noaa.gov/products/etopo-global-relief-model) and
[full-resolution GSHHG 2.3.7](https://github.com/GenericMappingTools/gshhg-gmt/releases/download/2.3.7/gshhg-shp-2.3.7.zip).
The script pins both SHA-256 hashes. It clips, projects and rasterizes the shoreline, simplifies the chart
outline and triangulates the dry land. The 15 arc-second relief is interpolated, limited to 1,580 m
depth and adjusted near land with a distance-based beach and shelf. The 10 m grid spacing is a
rendering choice. It cannot recover missing reefs or channels.

Follow the [rebuild steps](miami-bimini.md#rebuild-from-the-repository-root) with NumPy, SciPy,
Pillow, pyogrio, pyproj, Shapely 2.1+ and tifffile. Retain the [GSHHG notices](GSHHG/LICENSE.TXT)
and accompanying licence texts with the modified shoreline data, available under LGPL v3 or later.
The original source archive and the script above allow regeneration of the modified data.

Run `SailingSim.World.Streaming.BahamasThrough` to sample a connected water path from west of Alice
Town through all three guest launches at intervals of 20 m or less. This is a terrain regression test.
It does not steer a boat or check obstacle clearance. `SailingSim.World.Streaming.IslandPorts`
checks both orientations alongside each added pier.

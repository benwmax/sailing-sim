# W06–07 · Shore conditions by location

## Measured opportunity

[Effective fetch](fetch.csv) uses the game's FLakeTerrain::LoadHeight and EffectiveFetch at 26 named launches in four worlds, eight incoming compass directions each. Lake Ray Hubbard includes its decompressed SSDT detail grid. At each heading the game combines nine terrain rays over ±45° with a 15 km per-ray limit. These estimates use the loaded terrain datum and exclude live tides, runtime obstacles, wind and external swell. Launch coordinates are map north/east in meters. A map edge is not evidence of unlimited open water.

| Same wind direction | Sheltered | Exposed | First visual test |
|---|---|---|---|
| Galveston Bay, east | Clear Lake clubs 111 m | Kemah channel 11,316 m | Keep club ripples short when the bay outside builds |
| Marseille, south | Vieux-Port quay 76 m | Frioul anchorage 7,823 m | Check swell shielding at the harbor mouth independently |
| Ray Hubbard, east | Club 104 m | South lake near dam 1,900 m | Keep small lake wash and vary local energy |

These are launch-point comparisons. Move the probes to a wet offset from the actual target shoreline before using them to drive rendering. The main result is that the ocean flag alone cannot set local breaker energy.

[Inventory and simple cardinal rays](shore.csv) separately samples the nearest base-grid node, stepping to elevation ≥0, grid boundary or 12 km. It excludes the detail layer. Use it to spot blocked directions, never as a replacement for the game's weighted solver. The final TexasCoast row is an inventory only. Its streamed tiles require a resident neighborhood.

## What the data can support

| World | Base grid | Pier / breakwater records | Limits |
|---|---:|---:|---|
| Ray Hubbard | 5 m | 30 / 5 | Local 1 m detail uses lidar on land and an interpolated shallow shelf. The underwater slope is partly synthetic. |
| Galveston Bay | 10 m | 3,379 / 1,024 | Shelter and channel approach matter more than a common ocean preset. |
| Gulf Passage | 50 m | 1,048 / 522 | Treat as regional exposure. A 1 m shader grid cannot recover missing beach profiles. |
| Marseille | 10 m | 190 / 0 | A missing breakwater tag cannot rule out a wall or protected harbor. |
| Texas Coast | 10 m nominal, 50 m offshore tiles | 3,795 / 1,213 | Treat unloaded tiles as unknown for visual exposure. Retain last good samples until resident. |

Counts are metadata records, not counts of distinct physical structures. Docks, ramp slabs, piers, terrain and obstacle segments are useful. The sampled metadata does not provide a continuous reliable sand, gravel, mud, rock and reed classification. Use curated overrides for hero areas and retain a neutral fallback elsewhere. Do not infer substrate solely from slope.

## Integration proposal

1. Keep BuildShoreDepth and its stamped marina obstacles and ramps. The existing RGBA shore field already holds depth, travel time and direction. Keep it intact. Bake or cache separate response parameters by stable shoreline arc length and world ID. Record confidence, source and material override. Recalculate only when relevant tiles, water level or weather sectors change.
2. Sample EffectiveFetch at wet offsets on selected segments, interpolate neighboring angular sectors and attenuate energy with shelter and incidence. Check structures separately. A pier permits partial transmission, a solid wall blocks through-flow. Keep swell direction, period and offshore energy separate from local wind chop. Allow long-period swell in calm local wind.
3. WaterSurface currently advances ShoreDrive from height around GustCenter and a sea-wide period. ShoreWash.h clamps height to 0.5 m and period to 1.2–3.5 s. Retain those as the lake control. Feed both water and ground the same continuous local phase and slowly blend parameter changes. A camera crossing a tile should never restart a wave.
4. Sand gets a broad moving front, return flow and drying. Steep gravel gets shorter reach. Rock gets pockets and delayed drainage. Masonry gets vertical impact, weak reflected ripples and no sheet climbing dry vertical faces. Vegetation gets damping. Queue wake arrivals by travel time and attenuate or reject blocked paths. Use existing physical wake sources once.
5. Validate same-wind pairs above plus opposite wind at the same club, a passing vessel in a calm slip, and a camera-only move. Compare front arrival, run-up distance, wet line, visible seams and frame tails. Verify the geometry against actual scenery before labeling a beach. Preserve the terrain, collision and buoyancy data.

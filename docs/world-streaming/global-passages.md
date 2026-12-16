# From regional sailing to global passages

Assessment, 15 December 2026. Based on the [Texas streaming design](README.md), [port pipeline](../world-marseille/README.md), [geographic anchor](../geo-anchor/README.md) and code checked against origin/main at aa97e947f. I found no separate Florida–BVI specification in the repo or issue search. The milestones below are proposals.

**Build a continuous ocean with independently downloadable coasts and ports.** A route should select data to prefetch. Players should be free to turn away from it. With 100 ports this lets the same 100 port packs serve 4,950 distinct pairs. Storing authored corridors for every pair would multiply both downloads and maintenance.

## What the existing work proves

Texas joins two regional bakes across 105 km. Keep the 6.4 km terrain tiles, immutable resident snapshots, local sea and shelter calculations, and render-origin shifts. At 7 knots, one tile width takes about 30 minutes. Even at 32× it takes about 56 seconds. Ordinary sailing gives the loader considerable time. Fast travel, spawning, abrupt changes of course and accelerated arrivals are the demanding cases.

The [existing soak](README.md#soak-30-min-high) covers 30 minutes of sliding the world out and back. Its moving process grew 17% versus 12% parked on Mac. The test bypasses grounding. These are historical results, insufficient to establish current shipping stability or passage correctness. Repeat with a moving boat, collision enabled and production builds on Mac and Windows.

## Size and navigation check

Illustrative endpoints near Miami (25.77, −80.10) and Road Town (18.42, −64.62). Using pyproj Geod.inv on WGS84 gives 1,790.74 km or 966.9 nautical miles. This is a lower bound across the map, including land. At a constant 7 knots it takes at least 138 hours, or 4.3 hours at 32×. Real gameplay includes detours, wind and currents.

| Calculation | Implication |
| --- | --- |
| Round the box to 1,600 × 820 km. At 6.4 km per side that is 250 × 129 tiles. | About 32,250 entries versus 224 for Texas. The disk index alone is only 1.29 MB. |
| One byte per 20 m tree cell over that box | 3.28 GB of density data even if most cells are empty sea. |
| Two bytes per 50 m height sample, or per 10 m sample | 1.05 GB or 26.24 GB raw, ignoring duplicate borders. These are illustrative inputs, not compressed download estimates. |
| Transverse Mercator with k=1, GRS80, central meridian at Miami | Projected endpoint separation 1,810.77 km, about 20 km long. At arrival local scale is 1.034 and grid north differs from true north by 5°. |
| Move the central meridian to −72.36° | Separation still runs 4.71 km long and convergence varies from −3.38° to +2.46°. |

Projection results use Euclidean distance between projected endpoints and pyproj Proj.get_factors at those endpoints. This measures the error of treating map metres as travel metres. Projection round-trip accuracy is a separate property. Shifting the render origin every 20 km preserves graphics precision but leaves the physics projection unchanged.

## Changes in priority order

1. **Separate ocean coverage from loading state.** [LakeTerrain.cpp](../../Source/SailingPhysics/Private/LakeTerrain.cpp) returns +50 m for a missing resident tile and −1,000 m for an empty terrain. [compose_world.py](../../Tools/coast/compose_world.py) fills uncharted water from the nearest known depth. Neither gives reliable offshore coverage. Ship a coarse base with explicit known ocean, coastal risk, land and unknown cells. Preserve small islands and shoals conservatively when reducing resolution. Permit procedural sea over known deep water. Pin the last valid physics data, retry failed reads and slow or pause before entering unresolved coastal cells. Keep the chart, collision, depth display, wind shelter and ocean mask on the same data version. Treat missing cosmetic assets separately.
2. **Make cost depend on nearby cells.** [PlanStreaming](../../Source/SailingPhysics/Private/WorldStream.cpp) scans all entries. [WorldStreaming.cpp](../../Source/SailingSim/Private/WorldStreaming.cpp) scans them again at startup and publication, and captures the index by value per read. Use TileOf and Find over the load rectangle with the existing distance filter, iterate resident IDs for eviction and publication, and pass an immutable entry or shared index to workers. Page the catalog by region and layer. Bake bounded chunks with overlapping edges and deterministic ownership. Stream vegetation, structures, charts and lights too. Replace the compositor's fixed centimetre clipping at ±328 m with appropriate per-tile units or a separate offshore depth layer.
3. **Move the simulation frame as well as the camera.** Persist WGS84 coordinates, UTC and true headings. Compute long-range bearings and distances geodesically. Retain local double-precision physics, initially using overlapping regional anchors. Transform through Earth-centred coordinates at handoff, rotating velocities, orientation, autopilot targets and environmental vectors together. Preserve wave phase, wakes, route progress and nearby contacts. Derive horizon occlusion consistently for distant land and lights. Test both directions, repeated crossings, longitude wrap and high latitudes before global rollout.
4. **Give a passage a life across sessions.** [FSession](../../Source/SailingSim/Public/SailSave.h) describes Continue from the launch spot. Add versioned mid-sail checkpoints for pose, motion, rig, pilot, passage, world time, weather state and content versions. Start with deterministic multi-day weather and spatial currents. A Gulf Stream crossing should give different tracks through water and over ground. Test accelerated simulation against 1× at fixed inputs. Limit acceleration near hazards, bad weather, traffic and missing data. Prefetch by simulated time to arrival, including stopping distance and worker latency.
5. **Fund detail by destination.** Start with offline regional packs and a versioned manifest with bounds, resolution, vertical datum, source, redistribution rights, checksum and dependencies. Add a bounded disk cache and network delivery once pack sizes and usage are measured. Pin departure, destination and alternate ports. Make coverage quality visible when planning a passage. Track bytes per coastal kilometre, manual hours per verified port, build time and defects per approach.

### Streaming experiment

Standalone clang++ -O2 C++17 microbenchmark of the unchanged WorldStream.cpp on this Mac. Parsed synthetic rectangular SSTI indices with 128 cells per tile, planned near the centre with no resident tiles, then separately copied and destroyed the index repeatedly. Means over 100 iterations for the first two sizes and 12 for the last.

| Entries | Wanted | Plan | Copy + destruction |
| ---: | ---: | ---: | ---: |
| 224 | 74 | 0.0017 ms | 0.0027 ms |
| 32,000 | 68 | 0.056 ms | 0.47 ms |
| 320,000 | 68 | 0.46 ms | 4.63 ms |

Planning runs after roughly 640 m of movement. Copying occurs per dispatched tile and destruction can happen on a worker. These timings exclude I/O, decompression, rendering and Unreal scheduling. They argue for removing catalog-sized work before global expansion. They do not predict a frame-rate problem on the first passage.

## Data is the main constraint on arrival quality

[GEBCO](https://www.gebco.net/data-products-gridded-bathymetry-data/gebco2025-grid) offers global relief at 15 arc seconds, roughly 460 m north–south. Use it for offshore context. A reef or narrow entrance can disappear within a cell. [NOAA ENCs](https://www.nauticalcharts.noaa.gov/learn/faq.html) are a starting point for US waters. Check Bahamas and BVI sources and game redistribution terms independently before committing to detailed approaches. No BVI rights or depth coverage were verified in this review. [Copernicus Marine](https://data.marine.copernicus.eu/product/GLOBAL_ANALYSISFORECAST_PHY_001_024/services) provides candidate offshore current fields at 1/12 degree. Model tidal channels locally.

Marseille already needed hand-specified basin depths and coastline repairs. A convincing harbour needs a tested entrance, depths tied to a local water level, coherent buoyage, visible landmarks and unobstructed docking. Label procedural or approximated ports accordingly. Treat all coverage as simulation scenery.

## Proposed release gates

| Stage | What to demonstrate before expansion |
| --- | --- |
| Existing Texas data split into independent packs | Force a frame handoff and a missing tile. Compare position, heading, depth and grounding against the continuous reference. Require no false land, missed shoals, visible jumps or lost saves. |
| Miami–Bimini pilot | Two verified harbours, open water, a cross-current and a shallow approach. Force a diversion, a cold-cache arrival, a network outage and an offshore restart. Verify the route works offline with packs installed. |
| Florida–BVI | At least two substantially different tracks and an alternate port. Run a full accelerated voyage with actual grounding and repeated save/reload. Run an eight-hour shipping soak against a parked control. Require bounded cache use, stable post-warmup memory and existing frame-time targets. |
| Global rollout | Add a distant region from the same tools with no route-specific code. Exercise a date-line passage. Publish coverage tiers and measure the cost of bringing each new port to verified quality. |

A small team can plausibly deliver the regional experience incrementally. A global ocean with selected high-detail destinations is a credible longer-term product. Uniformly detailed, continuously updated major ports would require an ongoing data, licensing, art and QA operation. Estimate that effort after measuring the second and third independently built ports.

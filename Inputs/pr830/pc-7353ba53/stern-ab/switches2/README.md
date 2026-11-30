# Hobie stern artefacts: switches A/B 2 (PC, Nov 29 2026)

Package `Windows-pr855-c48ba6d8`, stock Hobie 16, Lake, 10 kn at TWA 90 held, 14:00, Ultra 3840x2160, no HUD, crew off,
stern2 (a)'s photo camera (`-SailingPhoto=12 "-SailingPhotoCam=-5.6,0,1.5,0,-22"`), 15 s bench per version, one run
each, exit 0, Bean's Saved 7B5CA7BE after each. Crops: x 700-3300, y 1000-2160 of the 4K frame. Args in `args.txt`.

`compare-5-stacked.webp` is top to bottom: default, ClassicFoam, ClassicWater, NoBoatDetail, HideBoat.

| # | Version | Faceted planes | Cellular white streaks | PSNR vs default | crop luma |
|---|---|---|---|---|---|
| 1 | default | there | there | - | (98.6 in the spray run) |
| 2 | `-SailingClassicFoam` | **still there** | streaks still there, **cellular texture gone** (soft blotches instead) | 22.3 dB | 101.9 |
| 3 | `-SailingClassicWater` | **gone** | **gone** | 12.2 dB | 59.2 |
| 4 | `-SailingNoWake` | - | - | not run: **no such switch** at c48ba6d8 (no wake-named switch in the source) | - |
| 5 | `-SailingNoBoatDetail` | there | there | 22.8 dB | 98.6 |
| 6 | `-SailingHideBoat` (boat and crew hidden, water drawn; SailboatPawn.cpp:1041, kept through photo mode at :3012) | **still there** | **still there** | 19.5 dB | 102.0 |

- **Only ClassicWater removes both.** With the classic (pre-V4) water material, the water behind the transoms is
  smooth and dark, with no flat quads and no white bands. So both artefacts come from the V4 detailed water path
  (`bV4` in WaterSurface.cpp:424), not from the boat or the spray.
- **HideBoat keeps both**, the planes included, with no hull in the frame. So the planes aren't boat geometry or a
  boat material: they're drawn by the water itself. They look like the hull-wake foam pieces laid over the
  surface as straight-edged patches.
- **ClassicFoam** changes only the foam's look: the cellular (Voronoi-like) cells become soft blotches
  (`zoom-default-vs-classicfoam.webp`, 900x600 at 2300,1500, default left). The bright bands and the hard straight
  edges of the planes stay. So the cells belong to the V4 foam texture, and the bands and planes to something in the
  V4 water/wake path that ClassicFoam doesn't switch.
- NoBoatDetail: no visible change.

Skipped: `-SailingClassicWakeGrid` (PR #859 head c8b78806 isn't built on the PC).

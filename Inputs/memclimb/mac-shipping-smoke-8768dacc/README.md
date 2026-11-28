# Shipping release smoke, main 8768dacc (Nov 28 2026, 22:50 UTC)

Arguments: `-SailingShippingSmoke -SailingWorld=0 -SailingLaunch=1 -SailingShot=shipsmoke -SailingBench=60` (bench-mac.sh on
the Shipping package ship-8768dacc.app), no UI script. The same arguments as the 20 min Shipping dry run, plus the 60 s bench.

- They land in the world, not a menu: the lake at the open-water launch (boat at 634 N, -493 E, 4.0 kn at the end), Medium
  quality (Shipping's default; -SailingQuality is not allowed), 85.9 fps, p99 12.8 ms. Screenshot: shipsmoke.jpg.
- With no demo autopilot in Shipping, the boat rounds up toward the wind and drifts near the launch.
- profile.json sha256 fc4fe523... before and after: unchanged. The game quit by itself at the end of the bench.

So the dry run's footprint slope (7.5 MB/min, Medium, boat near the launch) is a real in-world Shipping number.

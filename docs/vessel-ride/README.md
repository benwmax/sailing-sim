# Power vessels ride the sea (vessel water Build 2)

Before: `APowerVesselActor::UpdateFrom` put every powerboat, trawler, tug, ship and the committee boat at height 0 with a
scripted rock (`Motion x sin(t)`, `Motion = 6 / length` deg), so the waves passed through them in any sea.

Now (drawing only: `FPowerVessel`, the traffic rules and her track are untouched): `Sailing::FVesselRide`
(`Source/SailingPhysics/Public/VesselRide.h`, plain C++) samples the sea the water draws (`FWaveField::Height` at the render
time) at her bow and stern (0.4 of her length from the middle), each beam (0.4 of her beam out) and the middle. Her height
is their mean, her pitch and roll their slopes, each low-passed with a time constant of 0.1 s + 0.02 s a metre of her length
(0.22 s for a 6 m powerboat, 4.7 s for the 230 m ship; roll at half of it). A third of the old scripted rock stays, so she is
never frozen on flat water.

Switch: console `sailing.PowerVesselRide` (default 1, `GPowerVesselRide` in `PowerVesselActor.cpp`) and the one-run
`-SailingClassicPowerVessels`.

Test `SailingSim.Visual.VesselRide` (a short-crested 1 m chop of five trains, two minutes): the powerboat's drawn bow and
stern keep within 0.3 m of the sea on average (0.17 m standalone; worst 0.50 m, under 0.6) and she pitches with it (13 deg
at most); the ship's pitch stays under 0.5 deg (0.23 deg); level on flat water; the slopes' signs.

Stills to check: Galveston with traffic at 18 kn of wind, the trawler and the powerboat from 30 m, with and without the
switch.

# Continuous rain prototype

Based on weather preview 55df52fd6. The switch affects near rain only. Storm clouds, distant curtains, rain wall, sea hits, lens drops and the default rain path retain their original controls.

## Matched PC capture

Build the branch editor in the isolated weather checkout. Generate the new material before running the game or cooking. With the original weather materials already regenerated, the only new builder is

```powershell
.\scripts\windows\run-python.ps1 make_materials.py -Only build_rain_continuous
```

For a fresh preview checkout include this builder in the original weather regeneration list. On Mac the same editor Python script takes MATERIALS_ONLY=build_rain_continuous. The generated M_RainContinuous asset is local to that checkout. Check shader compilation and confirm the log contains `Rain: continuous, 0 layers`. Missing material falls back to v2.

1. Repeat the original Squall-on and Front-on sequences with the same launch recipe, seed, camera path, warm-up, exposure, resolution, time step and quality. Use Arrival as a dry control.
2. Add `-SailingContinuousRain -SailingDebugRain` in a fresh process. Classic rain, disabled drops or an explicit drop count of zero suppress the prototype. RainLate and RainKeepBlur are ignored in this path so world drops get depth testing. Normal blur suppression in rain applies. For an additional pass-order control compare v2 with both late switches removed.
3. Continuous rain defaults to gain 1.6, matching the preferred Squall and Front captures. Use `-SailingRainGain=1` for the first prototype or `-SailingRainGain=0` to hide near drops. Other rain paths retain gain 1.0. Lift and Veil only apply to v2. Default instance counts are 1500/3000/3000/6000 at Low through Ultra.
4. Check mast and sail readability, wind direction, sideways translation, changes of tack, cabin occlusion, wave intersections, dark water and lightning. Verify visible rain survives temporal filtering in motion. Compare frame time without capture and debug logging on both Metal and DX12.

## Model and limits

One 16 m periodic volume with a spherical fade before any wrapping face. The controller integrates the local 10 m wind in map coordinates. The vertex shader gives the drops 25 descent rates, a smooth wind-driven perturbation and a finite shutter based on velocity relative to camera translation. The optical weight falls with width and travel. Conventional alpha blending toward RainColor removes v2's additive boost. The per-drop alpha cap is 0.24 at all gains.

This first pass samples wind at one location and approximates turbulence. It omits camera angular velocity, individual water collisions and roof shelter. Depth testing handles opaque occlusion. Seeks and gaps over a second reset integrated travel. A 96 second vertical period keeps long sessions numerically stable. The supporting offline check is a scalar model, not a substitute for UE shader compilation or visual validation.

```sh
python3 -I Tools/rain/check_continuous.py
```

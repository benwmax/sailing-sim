# Spread wake foam drawn as cover (Dec 17 2026)

The Christmas water's foam spread (`FWakeGrid::bFoamSpread`, `FoamDiffusion` 0.12 m^2/s, `FoamSpreadLife` 7 s) mixes the
wake's white into the water around it. It keeps all the white (`SailingSim.Visual.WakeFoamSpread`: sum 4.8 to 5.9) but
lowers its peak from about 0.5 to about 0.1, and M_WaterV4 drew wake foam only from about 0.4. That threshold is
`wakeBreak = saturate(2 f - 1.1 (1 - bubbles)) * 0.85`: the wash shows where the bubble pattern clears it. So the spread
foam was mostly not drawn. Codex's Medium chase at 4.5 kn (Dec 17, `Saved_Water1797475540`) shows almost no white astern.

## The change

With the spread on, M_WaterV4 draws the wake's foam through its square root (`WakeFoamCover` 1, set by AWaterSurface
beside `FoamLife`), as cover instead of thickness:
- 0.1 draws as 0.32. The wash then shows where the bubble pattern passes about 0.43: broken patches over the band.
- 0.5 draws as 0.71, white as before.
- The band's thin edge (0.02, 0.14) clears the pattern only where it peaks. The edge stays soft.

The same drawn value replaces the thickness in the near wash (`washK`'s `wakeBreak`). Its strength (`washK`), the
bubbles under the water, the trail and the far lanes are unchanged.

`-SailingClassicWakeFoam` turns off the spread and sets `WakeFoamCover` 0, so the foam is drawn exactly as before.

## Still to do

A supervised still: Codex's J/22 Medium chop chase, and the same with `-SailingClassicWakeFoam`.

# The jib window's shadow (Dec 5 2026)

## What was wrong

From the helm, close-hauled in the Gulf at 20 kn, a flat, pale-green, straight-edged quad sat low to leeward of the
bow, with a dark outline. It moved with the boat. Mac stills (main 0ccfe640b and ba2baa8b5) narrowed it down:

- It is not the water. The patch stayed with the hull clip off or classic, and on main before the water fixes
  (b64ba97bd). It also stayed with the bow wave, splash, spray, foam grid, wake grid, far caps or classic water
  turned off.
- It belongs to the boat. `-SailingHideBoat` removes it.
- It is the jib window's sun. The chase still shows the window low on the jib near the tack, with the same shape as
  the patch. In the helm view the patch sits inside the dark shadow the sails throw on the lee water.

`M_SailCloth` draws the window as a dithered cut-out (`JIB_WINDOW_MASK`, docs/sail-window/). The shadow passes used
the same mask, so the window let most of the sun through. Our shadows can't pass the cloth's third of the sun, so the
rest of the sail's shadow is solid. Inside it, the window's pane of sun lit the water's body evenly. The waves'
pattern is mostly sky reflection, which the shadow does not change, so the pane read as a flat quad with hard edges.

## The change

In the shadow passes the window is cloth (`MaterialExpressionShadowReplace`, the editor's Shadow Pass Switch: the opacity mask is `max(dither, WindowShadow)`).
`WindowShadow` is a new `M_SailCloth` scalar, 1 by default. The jib's shadow is now one solid sail. What the eye sees
through the window, its film, its gloss and its stitching are unchanged. Contact shadows and Lumen's GI still see
the window as clear; neither can light a pane on the sea.

- `-SailingClassicWindowShadow` sets `WindowShadow` 0 on the jib: the window lets the sun through, as before.
- Test: `SailingSim.Visual.SailAndRig` checks that `MI_Sail_Jib` carries `WindowShadow` 1.
- Cost: none expected. The shadow pass takes one max per pixel and draws the window's pixels opaque.

## Checks (Mac)

1. `MATERIALS_ONLY=build_sail_cloth scripts/make-content.sh`, then commit the rebuilt `M_SailCloth` and `MI_Sail_*`.
2. `scripts/build.sh`, then `scripts/test.sh SailingSim.Visual.SailAndRig` and `SailingSim.Visual`.
3. Take the helm still from the bug and the same still with `-SailingClassicWindowShadow`. Gulf, 20 kn, High,
   `-SailingCapture=HelmEye`, close-hauled. The patch should be gone. With the switch it should be back.
4. Take a chase still: the window should still look clear.
5. Run the boats gate on High.

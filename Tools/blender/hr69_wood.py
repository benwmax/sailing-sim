"""Generate repeatable linear grain, pore and cross-grain slope maps for Veyrholm.
One sheet spans 1.6 x .48 metres. No seams at the edges or baked lighting.
"""
from pathlib import Path
import numpy as np
from PIL import Image


def veneer(oak):
    w, h = 2048, 1024
    y, x = np.mgrid[:h, :w]
    rng = np.random.default_rng(69 if oak else 70)

    def field(u, v):
        # Gaussian tool widths in texels, wrapped on both axes.
        window = np.exp(-2*np.pi**2 * ((u*np.fft.rfftfreq(w))**2 + (v*np.fft.fftfreq(h)[:, None])**2))
        z = np.fft.irfft2(np.fft.rfft2(rng.standard_normal((h,w)))*window)
        return z/z.std()

    # Long, nearly straight fibres meander together past wider growth bands.
    # Integrate the change of spacing so adjacent rings never cross.
    depth = np.exp(.33*field(250, 11))
    phase = depth.cumsum(axis=0) / depth.sum(axis=0) * (117 if oak else 86)
    # Centre each column so a single straight growth ring never marks the
    # wrapping edge. The integer ring count still makes the sheet periodic.
    phase -= phase.mean(axis=0, keepdims=True)
    phase += .10*field(45, 9) + .07*field(97, 2)
    radius = np.minimum(phase%1, 1-phase%1)
    early = np.exp(-58*radius**2)
    vessels = np.clip((field(3.8,.52) + 1.45*early - 1.72)*.75,0,1)
    rays = np.clip(field(7,1.4)-1.95,0,1)*np.clip(field(19,35)+.5,0,1)
    fine = field(25,.64)
    ribbon = field(174,10)
    value = .55 + .058*field(162,29) + .05*ribbon + .07*field(69,2.4) + .046*fine
    value += (.19 if oak else .04)*rays - (.10 if oak else .14)*early - .17*vessels
    # Quarter-sawn oak has small pale ray flecks. Teak carries longer dark streaks.
    if not oak:
        value -= .093*np.clip(field(130,3)-.84,0,2)
    height = .048*fine + .138*ribbon - .18*early - .38*vessels
    slope = .5 + np.roll(height,1,axis=0) - np.roll(height,-1,axis=0)
    rgb = np.stack([value, .18*early+.82*vessels, slope],axis=-1)
    return Image.fromarray(np.uint8(np.clip(rgb,0,1)*255+.5))


if __name__ == "__main__":
    for species in ("Oak","Teak"):
        veneer(species=="Oak").save(Path(__file__).with_name(f"T_Veyrholm{species}.png"))

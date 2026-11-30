# Wake texture sampling on the PC, main b0256925 (Nov 30 2026), local only

Worktree `D:\dev\ss-fix-wt\pr861-e62c54c0` at **b0256925**: patched, built, run, then restored with `git checkout --` and
rebuilt (0 tracked changes, `status.txt`). Nothing was committed or pushed to any PR branch. Bean's Saved was 7B5CA7BE
after every run. All runs are uncooked `UnrealEditor.exe -game` at 3840x2160 Ultra, stern-ab camera, Hobie, Lake,
10 kn TWA 90 held, 14:00, `-benchmark -fps=60 -SailingSeed=1` (`args.txt`). Crops are 2600x1160 at 700,1000, 1:1.

## 1. The texture and its sampler: bilinear, as intended

From the code: `WakeGridMap = MakeFloatMap(N, N, PF_FloatRGBA, false)` is `UTexture2D::CreateTransient` with
`SRGB = false`, `Filter = TF_Bilinear`, Clamp/Clamp, `TC_HDR`, one mip. M_WaterV4 reads it through a
`TextureObjectParameter` (`SAMPLERTYPE_LINEAR_COLOR`, the sampler from the texture) with
`WakeGrid.SampleLevel(WakeGridSampler, uv, 0)` (make_materials.py 3812; also 3609 and 3814-3815).

At runtime (`wake-texture-log.patch`, logged when the texture is made):

`Wake texture: 256x256 format PF_FloatRGBA, Filter 1 (TF_Bilinear), sampler filter 1 (Bilinear), SRGB 0, AddressX 1 AddressY 1 (Clamp), mips 1, LODGroup 0, MipGen 0, resource 1`

The sampler filter the engine derives (`UTextureLODSettings::GetSamplerFilter`) is **Bilinear**, not point, and not
sRGB. "Force Bilinear" is already the case.

## 2. UV precision: not a factor

uv = (p - origin) / (N * cell), with p and origin about 600 m from the map origin (dump origin 600.5,-576 / 603.5,-560)
and N * cell = 64 m. A float32 at 600 m resolves about 6e-5 m, so uv is good to about 1e-6, or 0.0002 of a 0.25 m cell.
That's far too fine to snap a sample to cell centres.

## 3. Manual bilinear: no change

`wake-manual-bilinear.patch` replaces the line-3812 sample with four `Load()`s blended with `frac()` (texel centres at
+0.5, clamped). Rebuilt with `run-python.ps1 make_materials.py -Only build_water_v4`, it gives **the same picture**:
`compare-default-top-manual-below.webp`; PSNR 42.2 dB on the stern crop, 39.7 dB full frame. The straight-edged panels
are in both trails, with the same size and place.

## Verdict

**Not the wake texture's sampling on the PC.** The filter is bilinear, the format and sRGB are right, there are no
mips, and the UVs are precise. A hand-written bilinear draws the same planes. With the Mac's CPU foam field identical
(mac-wakedump: correlation 1.0000, max difference 5.6e-6) and the PC's sample of it equal to a textbook bilinear, the
shader is getting the same `wakeFoam` values on both platforms.

What's left is *after* the sample, or the view:
- the same frame on the Mac. These PC stills use `-benchmark -fps=60 -SailingSeed=1` (the frame the dumps came from).
  The Mac's planeless stills were `run-game.sh` at 1080p High without a fixed clock, at a different moment of the
  wake. A Mac still with exactly these args would show whether the Mac draws the planes too at this frame.
- if it doesn't: something between `wakeFoam` and the drawn foam that differs by platform, e.g. `bubbles` and other
  inputs to `wakeBreak` at line 4001, the trail/persist path, or the transom churn from `FHullClipMap`. Each can be
  isolated with the debug-colour patch from `../pc-wake-b0256925/` on both machines.

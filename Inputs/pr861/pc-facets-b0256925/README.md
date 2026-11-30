# Facets check on the PC, main b0256925 (Nov 30 2026), local only

Worktree `D:\dev\ss-fix-wt\pr861-e62c54c0` at **b0256925**: patched, run, restored with `git checkout --` (0 tracked
changes, `status.txt`). Nothing was committed or pushed to any PR branch. Bean's Saved was 7B5CA7BE after every run.
After a false start (a bad output path), I stopped the runner and its editor by recorded PID and put Saved back by hand
(7B5CA7BE), before the real run. All stills are uncooked `UnrealEditor.exe -game`, High 1920x1080,
`-benchmark -fps=60 -SailingSeed=1`, stern-ab photo cam, `-SailingPhoto=5.02` (the wake held just past wake frame 300)
or `=12`. Crops are 1300x580 at 350,500, the same box as pc-wakestills (`args.txt`).

## 1. The compiled D3D12 shader: the wake is sampled per pixel

`r.DumpShaderDebugInfo=1` and `r.ShaderDevelopmentMode=1` (by `-ini:Engine:[ConsoleVariables]:…`) on a recompile of the
committed material plus one comment (`facets-mk.patch`). Excerpts are in `shader-dump-excerpts.txt`
(PCD3D_SM6, `M_WaterV4_22a8d1daef85dff3`, FLocalVertexFactory).

- **Pixel shader** (`BasePassPixelShader.usf`): the shade code is `CustomExpression4(FMaterialPixelParameters …)`, and
  there `float2 wg = (p.xy - WakeGridRect.xy) / WakeGridRect.z;` and
  `float4 c = WakeGrid.SampleLevel(WakeGridSampler, uv, 0); … wakeFoam = c.g;` (dump lines 16597-16618).
  **The wake sample, and everything from `wakeFoam` to `wakeBreak`, is in the pixel shader.**
- Its `P` is `GetWorldPosition_NoMaterialOffsets(Parameters)` plus `MPC_World.RenderOrigin`: the pre-WPO mesh position
  interpolated from the vertices, linear across each triangle of the flat ring mesh.
- **Vertex shader** (`BasePassVertexShader.usf`, `CustomExpression0/1/2(FMaterialVertexParameters …)`): only the WPO's
  `h += WakeGrid.SampleLevel(WakeGridSampler, float2(wg.y, wg.x), 0).r;`, the wake's height on the vertices.
  Nothing on the foam path.
- The only vertex interpolators into the shade are `LongN` and `LongH` (long-wave slopes, Jacobian, height). Neither
  feeds `wakeFoam`, `bubbles` or `wakeBreak`.

So on D3D12 the foam threshold's inputs aren't per-vertex values interpolated across triangles.

## 2. Per-pixel position for the wake UV: no change

`facets-pp.patch` gives the shade a new input `PW` (a WorldPosition node with the vertex offsets: `GetWorldPosition(Parameters)`
in the dump, reconstructed per pixel) and uses `wg = (PW.xy * 0.01 - WakeGridRect.xy) / WakeGridRect.z`.
`sheet-fc-pp.webp` stacks the variants in pairs: default and pp at 5.02 s on the top row, default and pp at 12 s below.
**The straight seams and facets are in both**, in the same places, and pp's foam sits a few centimetres off where
the wave moves the surface. So reading the wake at the displaced rather than the undisplaced position doesn't matter.

## 3. Mesh: rings and wireframe

- `-SailingWaterRings=2` and `=7` (`sheet-fc-rings.webp`, top: default and rings 2; bottom: rings 7 and the
  wireframe): **no change in the facets.** As before, the finest ring is 128 quads of 0.5 m centred on the camera
  (`kRingQuads`, `kFinestSpacingM`), whatever the count.
- **Wireframe** (`-SailingUIScript=Cmd:ShowFlag.Wireframe+1,Wait,Cmd:viewmode+wireframe`, `wire-wf0300-crop.webp`, and
  `sheet-fc-overlay.webp` laid over the default still) shows two separate meshes behind the transoms: a cyan grid with
  one set of diagonals and a darker grid at another angle and spacing. Both stay with `-SailingHideBoat`,
  `-SailingNoHullClip`, `-SailingNoBowWave` and `-SailingNoFarCaps` (`sheet-fc-wire4.webp`). The wireframe draws
  everything, including the lake bed under the water, so one of the two may be the bed.
- **Do the facet edges line up with mesh triangles?** In the overlay, some foam edges run along cyan or dark edges and
  others don't. I can't say they follow either mesh. The facets are also bigger and fewer than the 0.5 m ring cells.

## Verdict

Not per-vertex interpolation of the wake sample or of the threshold's inputs. The D3D12 shader does all of it per
pixel, and a per-pixel (displaced) UV changes nothing. The ring count changes nothing. With identical wake data
(Mac dump), identical sampling (pc-wakesample) and soft `wakeFoam` on both machines, but cut edges at `wakeBreak` and
after, the difference is between `wakeFoam` and the drawn foam. Since `wakeBreak = saturate(wakeFoam*2 - (1-bubbles)*1.1)`,
the next thing to compare is `bubbles` (value noise from a `frac(sin(…))` hash, `WB_HASH`/`WB_NOISE`, line 3990), on
both machines at these frames. A debug colour of `bubbles` (another DebugFoam mode) would show whether the PC's is
blocky or cut where the Mac's is smooth.

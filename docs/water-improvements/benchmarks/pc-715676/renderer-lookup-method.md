# Reproducing the renderer lookup diagnostic

The executable uses UE 5.8.4 CL 58902052 on Win64. The probe runs in an editor game launched with `-game`. Use a disposable checkout with game source `6fcd2ea1f`, for example the assessment parent `a87722378`. Restore Git LFS content and retain the J/22 benchmark camera. Build SailingSimEditor Development for Win64. The installed engine and production checkout are kept separate from the instrumented project.

Copy the code in [the probe listing](renderer-lookup-probe.md) into the isolated project's `Source/SailingSim/Private/PCWaterLookup.inl`. In the same directory, modify `WaterSurface.cpp` at three points.

1. Include `PCWaterLookup.inl` immediately above `AWaterSurface::GiveWaterPreviousLocation`.
2. After clearing `bHullPatchCompensated` in `AWaterSurface::Tick`, call `PCWaterLookup::Report()` inside `#if PLATFORM_WINDOWS && WITH_EDITOR`.
3. Inside the correction branch of `AWaterSurface::UpdateHullPatch`, after setting `bHullPatchCompensated = true`, use this code before the mesh moves.

```cpp
#if PLATFORM_WINDOWS && WITH_EDITOR
FTransform Previous = HullPatch->GetComponentTransform();
Previous.SetLocation(At);
PCWaterLookup::Watch(HullPatch, Previous);
#endif
```

Use a fresh process per take, and leave Live Coding off. The import hook assumes the verified calling convention and symbol of this specific Windows build. The renderer DLL SHA-256 is `15dfe62f3112b62c94fdbc1533779464930726e8318e5136b8b2775b010a554c`. The renderer DLL on disk is the installed binary. The hook is active only inside the diagnostic process. Discard the copy after use.

Follow the [full comparison protocol](../../VALIDATION.md) for run E. Launch `UnrealEditor.exe <absolute project> -game -dx12` with the command from that protocol. Set `-SailingGpuWater=1 -SailingRingSnapMode=3 -SailingCalmHullPatch`, `-SailingBench=14`, and the logged resolution. Use `-PCWaterLookup=1` to observe or `-PCWaterLookup=2` to return the submitted transform on a miss. The image path is the engine framebuffer screenshot callback. Supply `-SailingRecordVideoExact -SailingRecordVideo=<take directory>/img_%04d.png -SailingFfmpeg=<absolute path> -SailingFfmpegArgs="-c:v png -pix_fmt rgb24 -compression_level 0 -threads 4 -f image2"`. Preserve each process log. Image index is zero-based after subtracting one from the FFmpeg image number. Use a different output path per run.

Join the screenshot callback frame to the `SailingRecordLog: frame ... bench ...` row by game frame. Then join `PCRenderLookup` by that same game frame. Match ring and patch counters using `waterframe`. Both controlled 540p takes also use `-ExecCmds="r.MotionVectorSimulation 1"`. The pinned control uses mode 1. The withheld take uses mode 4, which clears an originally populated optional only for the watched patch. The shorter warm-up pair uses one second with ordinary switch behavior. The probe records the return address RVA, the referenced engine flag sampled after the original call, whether the original optional held a transform, and whether the probe filled or withheld it. Sampling the flag after the call allows it to differ from the value during the call. The optional is the direct observation.

## Identifying the caller

The renderer import slot for `FMotionVectorSimulation::GetPreviousTransform(UObject*) const` is RVA `0x1af3d18`. Every captured override on the watched component returned to RVA `0x114de5b`. The binary's x64 unwind table puts that call in the function starting at `0x114dbc0`. The same function references the log descriptor for “Redundant UpdatePrimitiveTransform for Primitive” at `0x114e0f5`. That diagnostic is in `FScene::UpdatePrimitiveTransformInternal` in `RendererScene.cpp`. The argument registers and return value were also checked against the installed DLL.

| RVA | Instruction or observation |
|---|---|
| `0x114de4b` | `mov r8,rbx` loads the primitive UObject |
| `0x114de4e` | `lea rdx,[rbp+50h]` supplies optional return storage |
| `0x114de52` | `mov rcx,rax` supplies the simulation instance |
| `0x114de55` | Indirect call through the lookup import |
| `0x114de5b` | Begins copying the result through the returned pointer |

The renderer receives its own original optional in observe mode. In repair mode the probe fills an originally empty optional with the same landed transform the patch submitted that frame. In withholding mode the probe clears an originally populated optional. The original call is made in all three modes. The latter two interventions are restricted to the watched hull patch on its reported override frame. The renderer uses its normal code after the call.

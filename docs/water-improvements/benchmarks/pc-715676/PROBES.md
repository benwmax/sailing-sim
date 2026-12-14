# Reproducing the PC probes

Use a disposable project copy at 715676ff3. Keep the stock Development package intact. Copy Source, Config, Plugins, Shaders and the project descriptor, build the Win64 Development game with Build.bat, and substitute its binary in a duplicate of that package. The following excerpts document the probes with indentation expanded for display. The first build for drive, close, held, noblur, live and xfer omitted the PCSnapTest instrumentation. Only sample, sample4 and samplepin used the second build. Do not integrate these probes. Static clocks assume one player and one fresh process per run.

See [runs](runs.csv) for arguments. Replace $Shots with the absolute benchmarks directory and $Out with an empty capture directory on a drive with room for the takes. Copy the five additional shot JSONs from this folder into $Out. Use a new subdirectory for every take. Resolve ffmpeg.exe to an absolute executable path. Set -abslog to each take's game.log. To use the ordinary PNG writer, omit SailingRecordVideoExact, SailingRecordVideo, SailingFfmpeg and SailingFfmpegArgs and preserve Saved/Bench/rec after each invocation. Timing runs use the stock game except live and xfer. Rebuild the unmodified project or discard the duplicate to roll back.

## SailboatPawn.cpp

```diff
--- a/Source/SailingSim/Private/SailboatPawn.cpp
+++ b/Source/SailingSim/Private/SailboatPawn.cpp
@@ -1351,4 +1351,22 @@
     Super::Tick(DeltaSeconds);
     SAILING_TRACE_END(PawnSuperTick);
+ if (!bTrafficBoat && !bGhost && FParse::Param(SailingArgs::Dev(),TEXT("PCDrive")))
+ {
+    static double PCTime = 0;
+    const double Tpc = PCTime - 5.;
+    PCTime += DeltaSeconds;
+    if (Tpc >= 0 && Tpc < 12)
+    {
+        const float TurnPC = Tpc < 3 ? 60.f : Tpc < 6 ? (int(Tpc*4)%2 ? -210.f : 210.f) : Tpc < 9 ? 35.f : 0.f;
+        if (TurnPC) OnLook(FInputActionValue(FVector2D(TurnPC*DeltaSeconds,0.)));
+        if (Tpc >= 6 && Tpc < 9) OnZoom(FInputActionValue(float((Tpc < 6.75 || Tpc >= 8.25 ? 10. : -10.)*DeltaSeconds)));
+        static int PCView = 0;
+        if (Tpc >= 9 + PCView*.5 && PCView < 6)
+        {
+            SetCameraView(PCView%2 ? ChaseCamera::EView::Chase : ChaseCamera::EView::Helm,false);
+            ++PCView;
+        }
+    }
+ }
     SAILING_TRACE_BEGIN(PawnPreamble); // keys, feedback recorder, showroom, photo-at
     // The chase camera's lag comes back once the arm has updated at the boat's new place (it ticks after the pawn).
@@ -4956,5 +4974,5 @@
     // Ignore the camera in scripted runs, and clamp single events: capturing the mouse at launch can deliver one huge jump.
     float BenchSeconds = 0.f;
-    if (bDemo || FParse::Value(SailingArgs::Dev(), TEXT("SailingBench="), BenchSeconds))
+    if (!FParse::Param(SailingArgs::Dev(),TEXT("PCDrive")) && (bDemo || FParse::Value(SailingArgs::Dev(), TEXT("SailingBench="), BenchSeconds)))
     {
         return;
```

## WaterSurface.cpp

```diff
--- a/Source/SailingSim/Private/WaterSurface.cpp
+++ b/Source/SailingSim/Private/WaterSurface.cpp
@@ -167,8 +167,16 @@
     }

-    void UploadFloats(UTexture2D* Tex, const TArray<float>& Values, int32 Width, int32 Height, int32 Channels)
+    struct FPCUpload
+ {
+    static inline int64 Bytes = 0, Calls = 0;
+    static inline double Sec = 0;
+    double Start;
+    explicit FPCUpload(int64 N) : Start(FPlatformTime::Seconds()) { Bytes+=N; ++Calls; }
+    ~FPCUpload() { Sec+=FPlatformTime::Seconds()-Start; }
+ };
+ void UploadFloats(UTexture2D* Tex, const TArray<float>& Values, int32 Width, int32 Height, int32 Channels)
     {
         if (!CanUpload(Tex)) return;
-        const int32 Bytes = Values.Num() * sizeof(float);
+        FPCUpload PCUp(int64(Values.Num())*4); const int32 Bytes = Values.Num() * sizeof(float);
         uint8* Copy = new uint8[Bytes];
         FMemory::Memcpy(Copy, Values.GetData(), Bytes);
@@ -185,5 +193,5 @@
     {
         if (!CanUpload(Tex)) return;
-        uint8* Copy = new uint8[Values.Num() * sizeof(FFloat16)];
+        FPCUpload PCUp(int64(Values.Num())*2); uint8* Copy = new uint8[Values.Num() * sizeof(FFloat16)];
         FFloat16* Halfs = reinterpret_cast<FFloat16*>(Copy);
         for (int32 I = 0; I < Values.Num(); ++I) Halfs[I] = FFloat16(Values[I]);
@@ -266,5 +274,5 @@
         for (int32 Mip = 0, S = Size; Mip < Mips.Num(); ++Mip, S = FMath::Max(1, S / 2))
         {
-            FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, S, S);
+            FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, S, S); FPCUpload PCUp(int64(S)*S*8);
             Tex->UpdateTextureRegions(Mip, 1, Region, S * 4 * sizeof(FFloat16), 4 * sizeof(FFloat16), Mips[Mip], [](uint8* Data, const FUpdateTextureRegion2D* R)
             {
@@ -280,5 +288,5 @@
         if (!CanUpload(Tex)) return;
         // Copy the pixels for the render thread; it frees them when the upload is done.
-        uint8* Copy = new uint8[Pixels.Num()];
+        FPCUpload PCUp(Pixels.Num()); uint8* Copy = new uint8[Pixels.Num()];
         FMemory::Memcpy(Copy, Pixels.GetData(), Pixels.Num());
         FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Size, Size);
@@ -430,4 +438,13 @@
 }

+namespace {
+struct FPCSnap
+{
+ uint64 Frame=0;
+ int32 Submit=-1, Pre=-1, Get=-1, Var=-1;
+ TWeakObjectPtr<UProceduralMeshComponent> Mesh;
+};
+static FPCSnap PCSnap;
+}
 void AWaterSurface::GiveWaterPreviousLocation(UProceduralMeshComponent* Part, const FVector& At)
 {
@@ -1104,4 +1121,10 @@
     Super::Tick(DeltaSeconds);
     SAILING_PERF_SCOPE(Water);
+ if (FParse::Param(SailingArgs::Dev(),TEXT("PCTransfers")))
+ {
+    UE_LOG(LogTemp,Display,TEXT("PCUp %llu %lld %lld %.3f"),(unsigned long long)GFrameCounter,FPCUpload::Calls,FPCUpload::Bytes,FPCUpload::Sec*1e6);
+    FPCUpload::Calls=FPCUpload::Bytes=0;
+    FPCUpload::Sec=0;
+ }

     // Rings follow the camera, each snapped to twice its spacing so vertices don't swim.
@@ -1129,4 +1152,22 @@
     bHullPatchMoved = false;
     bHullPatchCompensated = false;
+ if (FParse::Param(SailingArgs::Dev(),TEXT("PCSnapTest")))
+ {
+    static const FDelegateHandle PCSample = FWorldDelegates::OnWorldPreSendAllEndOfFrameUpdates.AddLambda([](UWorld* PCWorld)
+    {
+        if (PCSnap.Frame==GFrameCounter && PCSnap.Pre<0 && PCSnap.Mesh.IsValid() && PCSnap.Mesh->GetWorld()==PCWorld)
+        {
+            PCSnap.Pre=FMotionVectorSimulation::IsEnabled();
+            PCSnap.Get=FMotionVectorSimulation::Get().GetPreviousTransform(PCSnap.Mesh.Get()).IsSet();
+            PCSnap.Var=IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionVectorSimulation"))->GetInt();
+        }
+    });
+    (void)PCSample;
+    if (PCSnap.Frame)
+    {
+        UE_LOG(LogTemp,Display,TEXT("PCSnap %llu %d %d %d %d"),(unsigned long long)PCSnap.Frame,PCSnap.Submit,PCSnap.Pre,PCSnap.Get,PCSnap.Var);
+        PCSnap=FPCSnap();
+    }
+ }
     RingCamPos = CamPos;
     bool bSnapGiven = false;
@@ -2080,4 +2121,5 @@
 struct FGpuWakeReadback
 {
+ uint64 PCFrame=0; double PCStart=0, PCCopy=0;
     TUniquePtr<FRHIGPUBufferReadback> Readback = MakeUnique<FRHIGPUBufferReadback>(TEXT("SailingGpuWake"));
     FCriticalSection Guard;
@@ -2207,5 +2249,5 @@
     if (GpuWakeRead && !GpuWakeRead->bInFlight)
     {
-        GpuWakeRead->bInFlight = true;
+        GpuWakeRead->bInFlight = true; GpuWakeRead->PCFrame=GFrameCounter; GpuWakeRead->PCStart=FPlatformTime::Seconds();
         GpuWakeRead->Origin = Wake.Origin();
         GpuWakeRead->Cell = Wake.CellSize();
@@ -2419,4 +2461,10 @@
         GiveWaterPreviousLocation(HullPatch, At);
         bHullPatchCompensated = true;
+ if (FParse::Param(SailingArgs::Dev(),TEXT("PCSnapTest")))
+ {
+    PCSnap.Frame=GFrameCounter;
+    PCSnap.Submit=FMotionVectorSimulation::IsEnabled();
+    PCSnap.Mesh=HullPatch;
+ }
     }
     HullPatch->SetWorldLocation(At);
@@ -2448,5 +2496,5 @@
             FScopeLock Lock(&Read->Guard);
             if (Read->bHasValue) return;
-            if (const FVector4f* Px = static_cast<const FVector4f*>(Read->Readback->Lock(Count * sizeof(FVector4f))))
+            const double PCBefore=FPlatformTime::Seconds(); if (const FVector4f* Px = static_cast<const FVector4f*>(Read->Readback->Lock(Count * sizeof(FVector4f))))
             {
                 // State (height, velocity, foam, slick) to the upload's layout (height, foam, slick, fold).
@@ -2461,9 +2509,10 @@
                 Read->bHasValue = true;
             }
-            Read->Readback->Unlock();
+            Read->Readback->Unlock(); Read->PCCopy=(FPlatformTime::Seconds()-PCBefore)*1e6;
         });
         return;
     }
     R.bInFlight = false;
+ if (FParse::Param(SailingArgs::Dev(),TEXT("PCTransfers"))) UE_LOG(LogTemp,Display,TEXT("PCRead %llu %d %llu %.3f %.3f"),(unsigned long long)GFrameCounter,R.N*R.N*16,(unsigned long long)(GFrameCounter-R.PCFrame),(FPlatformTime::Seconds()-R.PCStart)*1000,R.PCCopy);
     if (Pixels.Num() != 4 * R.N * R.N) return;
     // As a CPU step that arrived: the foam grid's wake channel and the drawn wake for the bow curl.
@@ -4124,5 +4173,5 @@
         if (CanUpload(SeaAtlas))
         {
-            const int32 Bytes = P->Pixels.Num() * int32(sizeof(FFloat16));
+            FPCUpload PCUp(int64(P->Pixels.Num())*2); const int32 Bytes = P->Pixels.Num() * int32(sizeof(FFloat16));
             uint8* Copy = new uint8[Bytes];
             FMemory::Memcpy(Copy, P->Pixels.GetData(), Bytes);
```

// GPU spray (docs/gpu-spray/, V6 of the cloud work list's item 8): the boats' and crests' spray flown and drawn on the GPU.
// UpdateSpray's emitters still decide where spray starts; with the switch on they hand their drops here (EmitGpuSpray), each
// to a slot of FGpuSprayPool. Once a frame RenderGpuSpray sends the new drops, the sea under them (a height grid about the
// camera), the hulls of the boats near the camera and the wind to SailingSprayRender (SailingShaders), which flies every
// drop, ends it in the sea or in a boat, and writes each drop's quad into GpuSprayMap; M_SprayGpu draws them on one mesh of
// a quad a slot (GpuSprayMesh) by its world position offset, as M_Spray draws the CPU's. The CPU's own pool (Spray) keeps
// the smoking sea's streamers and the capsize, touch and strut drops.
//
// Switch: sailing.GpuSpray (0 default), -SailingGpuSpray[=0|1] beats it; High and Ultra only; it needs M_SprayGpu
// (scripts/make_materials.py build_spray_gpu) and a GPU (not with -nullrhi).

#include "WaterSurface.h"
#include "SailingFrame.h"
#include "SailingSim.h"
#include "BenchRunner.h"
#include "SailingSettings.h"
#include "SailboatPawn.h"
#include "BoatModel.h"
#include "BowCrash.h"
#include "GpuSprayReference.h"
#include "SailingSpray.h"
#include "SprayFeedback.h"
#include "Waves.h"
#include "EngineUtils.h"
#include "Async/ParallelFor.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "RenderingThread.h"
#include "RHIGPUReadback.h"
#include "TextureResource.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/Parse.h"

namespace GpuSprayLocal
{
	// Off until the Mac and PC gates and Bean's look (Dec 18 cut order: the first to go if short).
	int32 GGpuSpray = 0;
	FAutoConsoleVariableRef CVarGpuSpray(TEXT("sailing.GpuSpray"), GGpuSpray,
		TEXT("GPU spray (1 on, 0 off): the boats' and crests' spray flown and drawn on the GPU (High and Ultra) instead of the CPU's droplets."));

	constexpr int32 kRow = 256;                // drops a row of the draw texture (SailingSprayCommon.ush SP_ROW)
	constexpr int32 kTexels = 3;               // texels a drop
	constexpr int32 kSeaN = 48;                // the sea grid under the drops: 48 x 48 nodes...
	constexpr double kSeaCellM = 2.5;          // ...2.5 m apart (118 m: the crests' spray starts within 60 m of the camera)
	constexpr double kSeaRefreshS = 0.1;       // remade ten times a second (the GPU runs it on by its vertical speed)
	constexpr int32 kSeaRowsPerFrame = 8;      // a new grid's rows sampled a frame (six frames a grid)
	constexpr double kAnchorStepM = 50.0;      // the pool's anchor moves when the camera is this far from it
	constexpr double kBoatReachM = 80.0;       // boats nearer the camera than this stop spray (UpdateSpray's InsideABoat)
	constexpr int32 kMaxHulls = 16;
	constexpr float kBoundsCm = 15000.f;       // the mesh's bounds: 150 m about its anchor (WPO moves every vertex)

	/** The CPU pool's sizes, rounded up to whole rows (UpdateSpray's MaxDroplets: High 1200, Ultra 3000). */
	int32 PoolSize()
	{
		const int32 Want = USailingSettings::Get()->Quality == ESailingQuality::Ultra ? 3000 : 1200;
		return FMath::DivideAndRoundUp(Want, kRow) * kRow;
	}
}

struct FGpuSprayReadback
{
	TUniquePtr<FRHIGPUBufferReadback> Readback = MakeUnique<FRHIGPUBufferReadback>(TEXT("SailingGpuSpray"));
	FCriticalSection Guard;
	bool bInFlight = false;      // game thread
	bool bCopied = false;        // render thread: the copy in flight was enqueued
	bool bHasValue = false;      // under Guard
	bool bStale = false;         // under Guard: the copy never ran (a frame with no output): no counts, ask again
	SailingSprayFeedback::FCounts Totals{};   // under Guard
	SailingSprayFeedback::FTracker Tracker;   // game thread
	static_assert(FSailingSprayInputs::CounterCount == std::tuple_size<SailingSprayFeedback::FCounts>::value);
};

bool AWaterSurface::GpuSprayWanted()
{
	int32 Arg = -1;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingGpuSpray="), Arg)) return Arg != 0;
	static SailingArgs::FCachedFlag OnArg(TEXT("SailingGpuSpray"));
	return OnArg.Get() || GpuSprayLocal::GGpuSpray != 0;
}

void AWaterSurface::StopGpuSpray()
{
	if (GpuSprayMesh) GpuSprayMesh->SetVisibility(false);
	GpuSpawnSlots.Reset();
	GpuSpawnDrops.Reset();
	bGpuSpray = false;
	bGpuSprayReset = true;
}

bool AWaterSurface::BeginGpuSpray(double SimTime, const FVector2D& CamM)
{
	using namespace GpuSprayLocal;
	const bool bTier = USailingSettings::Get()->Quality >= ESailingQuality::High;
	if (!bTier || !GpuSprayWanted() || !FApp::CanEverRender() || bSmokeOnlySpray)
	{
		if (bGpuSpray) StopGpuSpray();
		return false;
	}
	if (!GpuSprayMaterial)
	{
		// (Looked for once: a missing package is a disk search each time.)
		static bool bMissing = false;
		if (!bMissing) GpuSprayMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_SprayGpu.M_SprayGpu"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!GpuSprayMaterial)
		{
			if (!bMissing) UE_LOG(LogTemp, Warning, TEXT("GPU spray: M_SprayGpu is not built yet (scripts/make_materials.py build_spray_gpu); the CPU's spray stays."));
			bMissing = true;
			return false;
		}
		float Stride = 0.f;
		bGpuSprayRowUV = GpuSprayMaterial->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("SprayTexelsPerSlot")), Stride);
		if (!bGpuSprayRowUV)
		{
			UE_LOG(LogTemp, Warning, TEXT("GPU spray: legacy slot UVs, capped at 2048. Rebuild build_spray_gpu for the full Ultra pool."));
		}
		else if (Stride != float(kTexels))
		{
			UE_LOG(LogTemp, Warning, TEXT("GPU spray: unexpected material stride %.1f, using CPU spray"), Stride);
			GpuSprayMaterial = nullptr;
			bMissing = true;
			return false;
		}
	}
	// A half-float UV cannot address consecutive integer slots above 2048.
	const int32 Count = bGpuSprayRowUV ? PoolSize() : FMath::Min(2048, PoolSize());
	if (!GpuSprayState) GpuSprayState = MakeShared<FSailingSprayState, ESPMode::ThreadSafe>();
	if (!GpuSprayRead) GpuSprayRead = MakeShared<FGpuSprayReadback, ESPMode::ThreadSafe>();
	if (GpuSprayPool.Count() != Count || !GpuSprayMap || !GpuSprayMesh)
	{
		GpuSprayPool.Init(Count);
		bGpuSprayReset = true;
		// The draw texture: three texels a drop, positions in cm, so full floats; written by StepCS, read by Load.
		UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient);
		RT->RenderTargetFormat = RTF_RGBA32f;
		RT->bCanCreateUAV = true;
		RT->bAutoGenerateMips = false;
		RT->Filter = TF_Nearest;
		RT->AddressX = TA_Clamp;
		RT->AddressY = TA_Clamp;
		RT->SRGB = false;
		RT->ClearColor = FLinearColor::Transparent;
		RT->InitAutoFormat(kRow * kTexels, Count / kRow);
		RT->UpdateResourceImmediate(true);
		GpuSprayMap = RT;

		// A quad a slot, every vertex at the anchor (the material's WPO puts it in place), UV0 its corner, UV1 its slot;
		// two loose vertices span the bounds (no triangle uses them).
		if (!GpuSprayMesh)
		{
			GpuSprayMesh = NewObject<UProceduralMeshComponent>(this, TEXT("GpuSprayMesh"));
			GpuSprayMesh->SetupAttachment(RootComponent);
			GpuSprayMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			GpuSprayMesh->SetCastShadow(false);
			GpuSprayMesh->SetUsingAbsoluteLocation(true);
			GpuSprayMesh->SetUsingAbsoluteRotation(true);
			GpuSprayMesh->SetUsingAbsoluteScale(true);
			GpuSprayMesh->RegisterComponent();
		}
		TArray<FVector> Verts;
		TArray<int32> Tris;
		TArray<FVector> Normals;
		TArray<FVector2D> UV0, UV1;
		Verts.Reserve(4 * Count + 2);
		Tris.Reserve(6 * Count);
		static const FVector2D Corners[4] = { FVector2D(-1.0, -1.0), FVector2D(1.0, -1.0), FVector2D(1.0, 1.0), FVector2D(-1.0, 1.0) };
		for (int32 I = 0; I < Count; ++I)
		{
			const int32 B = Verts.Num();
			for (int32 K = 0; K < 4; ++K)
			{
				Verts.Add(FVector::ZeroVector);
				Normals.Add(FVector::UpVector);
				UV0.Add(Corners[K]);
				UV1.Add(bGpuSprayRowUV ? FVector2D(I % kRow, I / kRow) : FVector2D(double(I), 0.0));
			}
			Tris.Append({ B, B + 1, B + 2, B, B + 2, B + 3 });
		}
		for (const float S : { -1.f, 1.f })
		{
			Verts.Add(FVector(S * kBoundsCm, S * kBoundsCm, S * 0.3f * kBoundsCm));
			Normals.Add(FVector::UpVector);
			UV0.Add(FVector2D::ZeroVector);
			UV1.Add(FVector2D(-1.0, 0.0));
		}
		GpuSprayMesh->CreateMeshSection(0, Verts, Tris, Normals, UV0, UV1, TArray<FVector2D>(), TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
		if (UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(GpuSprayMaterial, this))
		{
			Mid->SetTextureParameterValue(TEXT("SprayState"), GpuSprayMap);
			// As M_Spray's instance (UpdateSpray): Ultra's fine spray, -SailingClassicSprayLight's old facing.
			if (USailingSettings::Get()->Quality == ESailingQuality::Ultra && !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoUltraSpray"))) Mid->SetScalarParameterValue(TEXT("Fine"), 1.f);
			if (FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicSprayLight"))) Mid->SetScalarParameterValue(TEXT("UpNormal"), 0.f);
			GpuSprayMesh->SetMaterial(0, Mid);
		}
		UE_LOG(LogTemp, Display, TEXT("GPU spray: on, %d slots"), Count);
	}
	if (SimTime < GpuSprayTime || SimTime - GpuSprayTime > 1.0) bGpuSprayReset = true;
	GpuSprayTime = SimTime;
	if (bGpuSprayReset)
	{
		GpuSprayRead->Tracker.Reset(GpuSprayRead->bInFlight);
		for (uint32& N : GpuLiveByKind) N = 0;
		GpuSpawnSlots.Reset();
		GpuSpawnDrops.Reset();
		// A new pool: every slot free, its anchor at the camera before this frame's drops are placed from it.
		GpuSprayPool.Init(Count);
		GpuSprayAnchor = FVector(FMath::RoundToDouble(CamM.X / 10.0) * 10.0, FMath::RoundToDouble(CamM.Y / 10.0) * 10.0, 0.0);
	}
	GpuSprayMesh->SetVisibility(true);
	GpuSprayPool.BeginFrame(SimTime);
	bGpuSpray = true;
	return true;
}

bool AWaterSurface::EmitGpuSpray(const FVector& P, const FVector& V, float Size, uint8 Kind, float Life, bool bBowCrash, const FVector& Wind, double SimTime)
{
	// A full pool refuses before the sea height and the predicted end (in a gale every slot is held and most drops are
	// turned away: their Height cost 0.3 ms of water CPU on the Mac).
	if (GpuSprayPool.IsFull()) return false;
	if (bBowCrash && GpuSprayPool.BowLiveCount() >= FMath::RoundToInt(float(Sailing::kBowCrashPoolShare) * float(GpuSprayPool.Count()))) return false;
	const Sailing::FWaveField* Waves = GetWaves();
	const float AboveSea = Waves && Kind < 2 ? float(P.Z - Waves->Height(P.X, P.Y, SimTime)) : 0.f;
	const float End = FGpuSprayPool::PredictEnd(V, Kind, Wind, Life, AboveSea);
	const int32 Slot = GpuSprayPool.Take(SimTime, SimTime + End, bBowCrash);
	if (Slot == INDEX_NONE) return false;
	// Metres from the anchor the GPU's drops are in now (RenderGpuSpray moves it after the spawns).
	GpuSpawnSlots.Add(uint32(Slot));
	GpuSpawnDrops.Add(FVector4f(float(P.X - GpuSprayAnchor.X), float(P.Y - GpuSprayAnchor.Y), float(P.Z), 0.f));
	GpuSpawnDrops.Add(FVector4f(float(V.X), float(V.Y), float(V.Z), Life));
	GpuSpawnDrops.Add(FVector4f(Size, float(Kind), SprayRng.FRand(), bBowCrash ? 1.f : 0.f));
	return true;
}

void AWaterSurface::TakeGpuSprayCounts(int32& OutDeck, int32& OutLens)
{
	OutDeck = 0;
	OutLens = 0;
	if (!GpuSprayRead) return;
	FGpuSprayReadback& R = *GpuSprayRead;
	SailingSprayFeedback::FCounts Totals;
	bool bHas = false, bStale = false;
	{
		FScopeLock Lock(&R.Guard);
		bHas = R.bHasValue;
		bStale = R.bStale;
		Totals = R.Totals;
		R.bHasValue = false;
		R.bStale = false;
	}
	if (!bHas) return;
	R.bInFlight = false;
	SailingSprayFeedback::FCounts Delta;
	if (!R.Tracker.Consume(Totals, bStale, Delta)) return;
	OutDeck = int32(FMath::Min<uint32>(Delta[0], 10000u));
	OutLens = int32(FMath::Min<uint32>(Delta[1], 10000u));
	for (int32 K = 0; K < 4; ++K) GpuLiveByKind[K] = Delta[2 + K];
}

void AWaterSurface::RenderGpuSpray(float Dt, double SimTime, const FVector& Cam, const FVector2D& CamM, const FVector& WindAt2m, float SpumeAlphaScale, float MistAlphaScale)
{
	using namespace GpuSprayLocal;
	const Sailing::FWaveField* Waves = GetWaves();
	if (!bGpuSpray || !GpuSprayState || !GpuSprayMap || !GpuSprayMesh || !Waves) return;
	const double Z0 = GetActorLocation().Z;

	FSailingSprayInputs In;
	In.Count = GpuSprayPool.Count();
	In.bReset = bGpuSprayReset;
	In.Dt = Dt;
	In.Wind = FVector3f(WindAt2m);
	In.SpumeAlphaScale = SpumeAlphaScale;
	In.MistAlphaScale = MistAlphaScale;
	In.DrawMask = GpuSprayDrawMask;
	static SailingArgs::FCachedFlag LogKinds(TEXT("SailingDebugSprayLog"));
	In.bSampleKinds = LogKinds.Get();
	In.SpawnSlots = MoveTemp(GpuSpawnSlots);
	In.SpawnDrops = MoveTemp(GpuSpawnDrops);
	GpuSpawnSlots.Reset();
	GpuSpawnDrops.Reset();

	// The anchor follows the camera in 50 m steps (a new pool starts at the camera: BeginGpuSpray); the drops move back by
	// the step.
	FVector Anchor = GpuSprayAnchor;
	if (FVector2D::Distance(FVector2D(Anchor.X, Anchor.Y), CamM) > kAnchorStepM)
	{
		Anchor = FVector(FMath::RoundToDouble(CamM.X / 10.0) * 10.0, FMath::RoundToDouble(CamM.Y / 10.0) * 10.0, 0.0);
	}
	In.Shift = FVector3f(Anchor - GpuSprayAnchor);
	GpuSprayAnchor = Anchor;
	In.CamPos = FVector3f(float(CamM.X - Anchor.X), float(CamM.Y - Anchor.Y), float((Cam.Z - Z0) / Sailing::CmPerMeter));
	GpuSprayMesh->SetWorldLocation(SailingFrame::ToWorld(GetWorld(), Anchor.X, Anchor.Y, 0.0) + FVector(0.0, 0.0, Z0));

	// The sea under the drops: the long waves (the same Height the CPU's spray lands on) and their vertical speed on a grid
	// about the camera, all at one time, the GPU running each node on by its speed in between. A new grid is made in slices
	// of kSeaRowsPerFrame rows a frame into GpuSeaNext (in parallel), so no frame samples all 2,304 nodes (the likely cause
	// of the Mac's High gale p99 +12 ms: the ocean makes Sample dear), and swapped in when whole, its time a little ahead (the
	// GPU runs the nodes back or on by SeaAge): about every 0.1 s at 60 fps. A reset, the first grid or a camera off the grid's middle by 25 m makes the whole grid at once.
	const auto SeaOriginFor = [](const FVector2D& C)
	{
		return FVector2D(FMath::RoundToDouble(C.X / kSeaCellM) * kSeaCellM - 0.5 * (kSeaN - 1) * kSeaCellM,
			FMath::RoundToDouble(C.Y / kSeaCellM) * kSeaCellM - 0.5 * (kSeaN - 1) * kSeaCellM);
	};
	const auto SampleRows = [Waves](TArray<FVector2f>& Grid, const FVector2D& Origin, double Time, int32 Row0, int32 Rows)
	{
		ParallelFor(Rows, [&Grid, Waves, Origin, Time, Row0](int32 I)
		{
			const int32 R = Row0 + I;
			for (int32 C = 0; C < kSeaN; ++C)
			{
				double H, W, Sx, Sy;
				Waves->Sample(Origin.X + R * kSeaCellM, Origin.Y + C * kSeaCellM, Time, H, W, Sx, Sy);
				Grid[R * kSeaN + C] = FVector2f(float(H), float(W));
			}
		});
	};
	const FVector2D SeaMiddle = GpuSeaOrigin + FVector2D(0.5 * (kSeaN - 1) * kSeaCellM);
	if (GpuSeaTime < 0.0 || SimTime - GpuSeaTime > 0.5 || bGpuSprayReset || FVector2D::Distance(SeaMiddle, CamM) > 25.0)
	{
		GpuSeaOrigin = SeaOriginFor(CamM);
		GpuSeaTime = SimTime;
		GpuSea.SetNumUninitialized(kSeaN * kSeaN);
		SampleRows(GpuSea, GpuSeaOrigin, GpuSeaTime, 0, kSeaN);
		GpuSeaNextRow = -1;
	}
	else
	{
		if (GpuSeaNextRow < 0 && (SimTime - GpuSeaTime > kSeaRefreshS - 0.05 || FVector2D::Distance(SeaMiddle, CamM) > 10.0))
		{
			GpuSeaNextOrigin = SeaOriginFor(CamM);
			GpuSeaNextTime = SimTime + 0.05;   // about when it is whole: a slice's frames later
			GpuSeaNext.SetNumUninitialized(kSeaN * kSeaN);
			GpuSeaNextRow = 0;
		}
		if (GpuSeaNextRow >= 0)
		{
			const int32 Rows = FMath::Min(kSeaRowsPerFrame, kSeaN - GpuSeaNextRow);
			SampleRows(GpuSeaNext, GpuSeaNextOrigin, GpuSeaNextTime, GpuSeaNextRow, Rows);
			GpuSeaNextRow += Rows;
			if (GpuSeaNextRow >= kSeaN)
			{
				Swap(GpuSea, GpuSeaNext);
				GpuSeaOrigin = GpuSeaNextOrigin;
				GpuSeaTime = GpuSeaNextTime;
				GpuSeaNextRow = -1;
			}
		}
	}
	In.SeaN = kSeaN;
	In.SeaCell = float(kSeaCellM);
	In.SeaOrigin = FVector2f(float(GpuSeaOrigin.X - Anchor.X), float(GpuSeaOrigin.Y - Anchor.Y));
	// Bound linear extrapolation on a hitch or at low frame rates.
	In.SeaAge = float(FMath::Clamp(SimTime - GpuSeaTime, -kSeaRefreshS, 2.0 * kSeaRefreshS));
	In.Sea = GpuSea;

	// The boats near the camera (UpdateSpray's SprayBoats): each hull's box in her frame.
	for (TActorIterator<ASailboatPawn> It(GetWorld()); It && In.Hulls.Num() < 8 * kMaxHulls; ++It)
	{
		const Sailing::FBoatModel& M = It->GetBoatModel();
		const Sailing::Vec3 O = M.OriginPosition();
		if (FVector2D::Distance(FVector2D(O.X, O.Y), CamM) > kBoatReachM) continue;
		const Sailing::FBoatConfig& Config = M.GetConfig();
		FGpuSprayBoxes& Boxes = GpuSprayHullBoxes.FindOrAdd(static_cast<const void*>(&Config));
		if (Boxes.Depth != float(M.HullDepth()))
		{
			Boxes.Depth = float(M.HullDepth());
			Boxes.Boxes.Reset();
			for (const Sailing::FHullShape& H : Config.Hulls)
			{
				const Sailing::GpuSpray::FHullBox B = Sailing::GpuSpray::HullBoxFor(H, M.HullDepth());
				Boxes.Boxes.Add(FVector4f(B.Stations[0], B.Stations[1], B.Stations[2], B.Stations[3]));
				Boxes.Boxes.Add(FVector4f(B.Beam[0], B.Beam[1], B.Beam[2], B.Beam[3]));
				Boxes.Boxes.Add(FVector4f(B.Sheer[0], B.Sheer[1], B.Sheer[2], B.Sheer[3]));
				Boxes.Boxes.Add(FVector4f(B.Shape[0], B.Shape[1], B.Shape[2], B.Shape[3]));
			}
		}
		double Reach = 0.0;
		for (const Sailing::FHullShape& H : Config.Hulls) Reach = FMath::Max(Reach, FMath::Max(H.BowX, -H.SternX) + FMath::Abs(H.CenterY) + H.MaxHalfBeam);
		const Sailing::Quat Q = M.GetState().Orientation;
		const Sailing::Vec3 Ax = Q.Rotate(Sailing::Vec3(1.0, 0.0, 0.0)), Ay = Q.Rotate(Sailing::Vec3(0.0, 1.0, 0.0)), Az = Q.Rotate(Sailing::Vec3(0.0, 0.0, 1.0));
		for (int32 K = 0; K + 3 < Boxes.Boxes.Num() && In.Hulls.Num() < 8 * kMaxHulls; K += 4)
		{
			In.Hulls.Add(FVector4f(float(O.X - Anchor.X), float(O.Y - Anchor.Y), float(O.Z), float(FMath::Square(Reach + 1.0))));
			In.Hulls.Add(FVector4f(float(Ax.X), float(Ax.Y), float(Ax.Z), 0.f));
			In.Hulls.Add(FVector4f(float(Ay.X), float(Ay.Y), float(Ay.Z), 0.f));
			In.Hulls.Add(FVector4f(float(Az.X), float(Az.Y), float(Az.Z), 0.f));
			for (int32 J = 0; J < 4; ++J) In.Hulls.Add(Boxes.Boxes[K + J]);
		}
	}

	// The two running counts back to the CPU: one copy in flight at a time.
	if (GpuSprayRead && !GpuSprayRead->bInFlight)
	{
		GpuSprayRead->bInFlight = true;
		In.Readback = GpuSprayRead->Readback.Get();
	}
	bGpuSprayReset = false;

	FTextureRenderTargetResource* Res = GpuSprayMap->GameThread_GetRenderTargetResource();
	ENQUEUE_RENDER_COMMAND(SailingSpray)([State = GpuSprayState, Read = GpuSprayRead, In = MoveTemp(In), Res](FRHICommandListImmediate& RHICmdList) mutable
	{
		In.Out = Res ? Res->GetRenderTargetTexture() : nullptr;
		const bool bCopying = In.Readback != nullptr;
		const bool bRan = SailingSprayRender(RHICmdList, *State, In);
		if (bCopying && Read)
		{
			if (bRan) Read->bCopied = true;
			else
			{
				FScopeLock Lock(&Read->Guard);
				Read->bHasValue = true;
				Read->bStale = true;
			}
		}
	});
	// Ask for the readback's value (it lands a few frames on).
	if (GpuSprayRead && GpuSprayRead->bInFlight)
	{
		ENQUEUE_RENDER_COMMAND(SailingGpuSprayPoll)([Read = GpuSprayRead](FRHICommandListImmediate&)
		{
			if (!Read->bCopied || !Read->Readback->IsReady()) return;
			FScopeLock Lock(&Read->Guard);
			if (Read->bHasValue) return;
			Read->bCopied = false;
			if (const uint32* V = static_cast<const uint32*>(Read->Readback->Lock(FSailingSprayInputs::CounterCount * sizeof(uint32))))
			{
				for (uint32 K = 0; K < FSailingSprayInputs::CounterCount; ++K) Read->Totals[K] = V[K];
				Read->Readback->Unlock();
			}
			else Read->bStale = true;
			Read->bHasValue = true;
		});
	}
}

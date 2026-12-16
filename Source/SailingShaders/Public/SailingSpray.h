#pragma once

#include "CoreMinimal.h"
#include "RenderGraphResources.h"

class FRHICommandListImmediate;
class FRHITexture;
class FRHIGPUBufferReadback;

/**
 * docs/gpu-spray/ (V6): the spray's drops flown and drawn on the GPU (Shaders/Private/SailingSpray.usf; the arithmetic is
 * SailingSprayCommon.ush, which SailingPhysics' GpuSprayReference runs on the CPU for the tests). The CPU starts the drops
 * (AWaterSurface::UpdateSpray's emitters, through FGpuSprayPool) and reads back two running counts.
 */
struct FSailingSprayInputs
{
	int32 Count = 0;                    // slots (a multiple of 256)
	bool bReset = false;                // a new pool: every slot free
	float Dt = 0.f;
	FVector3f Shift = FVector3f::ZeroVector;   // the anchor moved by this (m) since the last frame
	FVector3f Wind = FVector3f::ZeroVector;    // the air at 2 m by the camera (m/s)
	FVector3f CamPos = FVector3f::ZeroVector;  // the camera, m from the new anchor
	float SpumeAlphaScale = 1.f;
	float MistAlphaScale = 1.f;
	uint32 DrawMask = 31u;
	bool bSampleKinds = false;
	static constexpr uint32 CounterCount = 6;
	TArray<uint32> SpawnSlots;          // this frame's new drops: their slots...
	TArray<FVector4f> SpawnDrops;       // ...and three float4 each, m from the old anchor (before Shift)
	int32 SeaN = 0;                     // the sea's grid: SeaN^2 nodes (height, vertical speed), x rows
	float SeaCell = 1.f;
	FVector2f SeaOrigin = FVector2f::ZeroVector;   // m from the new anchor
	float SeaAge = 0.f;                 // s since the grid's time
	TArray<FVector2f> Sea;
	TArray<FVector4f> Hulls;            // eight float4 a hull (SailingSpray.usf)
	FRHITexture* Out = nullptr;         // M_SprayGpu's SprayState: RGBA32F, 768 x Count/256, with a UAV
	/** When set, copy deck hits, lens drops and four optional sampled totals. */
	FRHIGPUBufferReadback* Readback = nullptr;
};

/** What the GPU keeps between frames (render thread only). */
class SAILINGSHADERS_API FSailingSprayState
{
public:
	TRefCountPtr<FRDGPooledBuffer> Drops;      // three float4 a slot
	TRefCountPtr<FRDGPooledBuffer> Counters;   // CounterCount running totals
	int32 Count = 0;
};

/** Render thread: spawns, steps and draws the frame's spray; false when nothing ran (no output, a bad count), so nothing
 *  was copied to In.Readback either. */
SAILINGSHADERS_API bool SailingSprayRender(FRHICommandListImmediate& RHICmdList, FSailingSprayState& State, const FSailingSprayInputs& In);

#pragma once

#include "CoreMinimal.h"
#include "RenderGraphResources.h"

class FRHICommandListImmediate;
class FRHITexture;
class FRHIGPUBufferReadback;

/**
 * docs/gpu-water/ part 2: the wake grid (FWakeGrid's solver) on the GPU, stepped at the frame's own time, so the water draws
 * this frame's wake (no 30 Hz steps, no blend of two, no upload). Shaders/Private/SailingWake.usf; the arithmetic is
 * SailingWakeCommon.ush, which SailingPhysics' FGpuWakeReference runs on the CPU for the tests. The CPU keeps the grid's
 * place and makes each frame's hull stamp (FWakeGrid::GpuStamp, FWakeGrid::GpuHullTerms).
 */
struct FSailingWakeInputs
{
	int32 N = 0;
	float Cell = 0.25f;
	bool bReset = false;                 // a new grid (size or cell): start flat
	FIntPoint Move = FIntPoint(0, 0);    // FWakeGrid::FollowCorner's shift (rows, columns), before the steps
	TArray<float> Steps;                 // this frame's steps (s): its time, cut to steps of at most FWakeGrid::kStepSeconds
	TArray<uint32> StampCells;           // FWakeGrid::GpuStamp
	TArray<FVector4f> StampValues;       // draft, stir, mid-stir, 0
	TArray<FVector4f> HullPlace;         // FWakeGrid::GpuHullTerms: x, y from the corner, reach squared
	TArray<FVector4f> HullTerms;         // near stir, Froude, waterline foam (part 3: 0 for the player's hulls)
	TArray<FVector4f> KickA;             // FWakeGrid::FKick: x, y from the corner, radius, down
	TArray<FVector4f> KickB;             // foam, calm
	bool bBowFoam = true;
	bool bFold = true;
	/** Part 3 (hull flow): the fine hull grid keeps the bubbles under the surface in the slick's channel (SW_WakeBubbles). */
	bool bBubbles = false;
	FRHITexture* Out = nullptr;          // M_WaterV4's WakeGrid: height, foam, slick, fold (RGBA16F with a UAV)
	/** When set, the frame's last state (height, velocity, foam, slick a cell, float4) is copied into it for the CPU's
	 *  readers (the bow curl, the foam grid). */
	FRHIGPUBufferReadback* Readback = nullptr;
};

/** What the GPU keeps between frames (render thread only). */
class SAILINGSHADERS_API FSailingWakeState
{
public:
	TRefCountPtr<FRDGPooledBuffer> State;    // height, velocity, foam, slick
	TRefCountPtr<FRDGPooledBuffer> Stamp;    // the last step's stamp: draft, stir, mid-stir
	int32 N = 0;
	bool bHasDepth = false;
};

/** Render thread: applies the shift and kicks, takes the steps and writes In.Out. */
SAILINGSHADERS_API void SailingWakeRender(FRHICommandListImmediate& RHICmdList, FSailingWakeState& State, const FSailingWakeInputs& In);

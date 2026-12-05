#pragma once

#include "CoreMinimal.h"
#include "RenderGraphResources.h"

class FRHICommandListImmediate;
class FRHITexture;

/**
 * docs/gpu-water/: the short waves (FWaveDetail's cascades) evaluated on the GPU at the frame's own time, straight into the
 * water's detail maps (render targets with UAVs and a full mip chain): no 30 Hz frames, no blend, no CPU packing or uploads.
 * Shaders/Private/SailingWaveFFT.usf; the arithmetic is SailingWaveFFTCommon.ush, which SailingPhysics' FGpuWaveReference
 * runs on the CPU for the tests.
 */
struct FSailingWaveFFTCascade
{
	int32 N = 0;                       // 0: not drawn this frame
	/** FWaveDetail::PackModes, as float4 pairs (2 N^2). Uploaded only when ModesId changes (a new sea or a new base time). */
	TSharedPtr<const TArray<FVector4f>, ESPMode::ThreadSafe> Modes;
	uint64 ModesId = 0;
	float LocalTime = 0.f;             // seconds since the modes' base time
	float Scale = 1.f;                 // the sea's development since the configure
	float Tile = 1.f;                  // metres
	FRHITexture* OutA = nullptr;       // chop: DetailA, long chop: DetailD (none for the ripples)
	FRHITexture* OutB = nullptr;       // slopes and their squares: DetailB, DetailE, RippleB, CapillaryB
};

struct FSailingWaveFFTInputs
{
	enum { Chop = 0, LongChop = 1, Ripple = 2, Capillary = 3, Count = 4 };
	FSailingWaveFFTCascade Cascades[Count];
	FRHITexture* OutC = nullptr;       // the chop's fold table (DetailC)
	float Choppiness = 1.5f;
	int32 BlurWhole = 2;               // the whitecap blur's radius on the chop (FGpuWaveReference::BlurRadius)
	float BlurEdge = 0.f;
	float CapFirst = 0.5f, CapStep = 0.05f, CapRamp = 0.05f;
	float LongCos = 1.f, LongSin = 0.f; // the long chop's turn (FWaveDetail::FCascadeSpec::Rotation)
};

/** What the passes keep between frames (render thread only): each cascade's modes on the GPU. */
class SAILINGSHADERS_API FSailingWaveFFTState
{
public:
	TRefCountPtr<FRDGPooledBuffer> Modes[FSailingWaveFFTInputs::Count];
	uint64 ModesId[FSailingWaveFFTInputs::Count] = { 0, 0, 0, 0 };
	int32 ModesN[FSailingWaveFFTInputs::Count] = { 0, 0, 0, 0 };
};

/** Renders every cascade with N > 0 into its maps (render thread). The maps end readable by the water material. */
SAILINGSHADERS_API void SailingWaveFFTRender(FRHICommandListImmediate& RHICmdList, FSailingWaveFFTState& State, const FSailingWaveFFTInputs& In);

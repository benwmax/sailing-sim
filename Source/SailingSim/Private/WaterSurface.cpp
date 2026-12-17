#include "WaterSurface.h"
#include "BowSplit.h"
#include "BowSplitSwitch.h"
#include "BowImpactSwitch.h"
#include "SlenderSheetsSwitch.h"
#include "SlenderSheets.h"
#include "BiminiScenery.h"
#include "HullFlow.h"
#include "RainHits.h"
#include "RainLine.h"
#include "GreenWater.h"
#include "GaleSpray.h"
#include "SailingFrame.h"
#include "SprayPolish.h"
#include "SeaState.h"
#include "ShoreWash.h"
#include "BenchRunner.h"
#include "PerfScopes.h"
#include "Ocean.h"
#include "OceanSeas.h"
#include "SailingSim.h"
#include "SailingGameMode.h"
#include "Async/Async.h"
#include "Async/ParallelFor.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "EngineUtils.h"
#include "SailboatPawn.h"
#include "CrewPose.h"
#include "SailingSettings.h"
#include "VisualPipeline.h"
#include "TrafficManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Rendering/MotionVectorSimulation.h"
#include "UObject/ConstructorHelpers.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Waves.h"
#include "Wind.h"
#include "WaterspoutLookArgs.h"
#include "HAL/IConsoleManager.h"
#include "EngineUtils.h"
#include "LakeTerrainActor.h"
#include "GpuWaveReference.h"
#include "SailingWaveFFT.h"
#include "SailingWake.h"
#include "SailingProbeCopy.h"
#include "Engine/TextureRenderTarget2D.h"
#include "TextureResource.h"
#include "RenderingThread.h"
#include "RHIGPUReadback.h"
#include "Misc/App.h"
#include "Components/InstancedStaticMeshComponent.h"

using namespace Sailing;

namespace
{
	// W2: the two-level wind map (was one 64 x 64 map over 1.6 km): near 256 x 256 over 3.2 km (12.5 m texels; 512 on
	// Ultra), far 128 x 128 over 16 km (125 m). Each texel's roughness rises over kRiseSeconds and settles over
	// kFallSeconds (the water ruffles within seconds of a puff and smooths over ten); the slow speed (slicks, windrows)
	// follows over kSlowSeconds.
	constexpr float kNearSizeM = 3200.f;
	constexpr float kFarSizeM = 16000.f;
	constexpr int32 kFarRes = 128;
	constexpr double kRiseSeconds = 2.0, kFallSeconds = 10.0, kSlowSeconds = 30.0, kWindrowSeconds = 120.0;
	constexpr int32 kWakeRes = 128;
	constexpr float kWakeSizeM = 64.f;
	constexpr int32 kRingQuads = 128;     // quads across each ring
	constexpr float kFinestSpacingM = 0.5f;
	constexpr float kTrailSeconds = 8.f;
	constexpr double kDetailStep = AWaterSurface::kDetailStepSeconds;  // FFT short waves: evaluated at 30 Hz, blended between
	constexpr float kDetailFadeM = 300.f;
	// docs/near-water/: the capillary wavelets (1 cm texels) are drawn in full to this far and faded out by the next: a pixel
	// there covers a centimetre or so at 1440p (and the mips' slope variance takes over before it).
	constexpr float kCapillaryNearM = 12.f;
	constexpr float kCapillaryFarM = 24.f;       // distance they fade over (past it their slopes become roughness)
	// docs/spray/: the pool of spray quads on High (drops, sheets and mist share it).
	constexpr int32 kMaxDroplets = 1200;
	// Graphics G8 Ultra showcase: two and a half times the bow spray on Ultra (the 4090 has the room; still CPU droplets in
	// the same ISM, so High's look and cost don't move).
	// docs/gale-spray/: on Medium only the smoking sea, in a pool of sailing.MediumSpray quads (0: no spray, as before).
	int32 MaxDroplets()
	{
		const ESailingQuality Q = USailingSettings::Get()->Quality;
		if (Q == ESailingQuality::Ultra) return 3000;
		// docs/bow-split/: with Medium bow spray on, a 300-quad pool for the player's bow (off by default).
		if (Q <= ESailingQuality::Medium)
			return FMath::Max3(SailingGaleSpray::MediumSprayCap(), SailingBowSplit::MediumBowSpray() ? SailingBowSplit::kMediumBowPool : 0, 1);
		return kMaxDroplets;
	}
	constexpr float kTornReachM = 25.f;   // storm look item 4: torn crests near the camera only (drops past it draw as mist)
	constexpr int32 kShoreRes = 512;            // shore map: 512 m around the boat at 1 m
	constexpr float kShoreCellM = 1.f;

	/** Water bodies (Single Layer Water: scattering albedo and extinction per metre, red/green/blue). */
	struct FWaterBody { FLinearColor Albedo, Extinction; };
	FWaterBody WaterBodyFor(int32 World)
	{
		switch (World)
		{
		// Galveston Bay: shallow, silty, grey-green; about 0.6 m of Secchi depth. The streamed Texas coast (4) is the bay's
		// water, with the Gulf's where the swell mask lets the open sea in (WaterAlbedoSea).
		case 1:
		case 4: return { FLinearColor(0.15f, 0.20f, 0.14f), FLinearColor(2.3f, 1.8f, 2.4f) };
		// The Gulf off Galveston: green, a few metres of visibility (river silt and plankton); red goes first. Graphics G6:
		// greener and less saturated than the V4 teal (0.04, 0.20, 0.21), which read as tropical under an overcast.
		case 2: return { FLinearColor(0.08f, 0.16f, 0.13f), FLinearColor(0.62f, 0.32f, 0.42f) };
		// Clear sandy banks in the Straits. The sea atlas blends to blue in deeper water.
		case 5: return { FLinearColor(0.045f, 0.54f, 0.47f), FLinearColor(0.44f, 0.18f, 0.145f) };
		// world-marseille: the Mediterranean off Marseille, clear blue (Secchi depths of 20 m and more offshore): nearly pure
		// water's absorption (red gone in a few metres, blue last), little scattering, and that blue.
		case 3: return { FLinearColor(0.02f, 0.09f, 0.16f), FLinearColor(0.40f, 0.075f, 0.045f) };
		// Lake Ray Hubbard: olive grey-green, about half a metre of visibility, blue absorbed most. (Seen from a boat the
		// sky's reflection dominates; the body only tints it: the drone and chase references.)
		default: return { FLinearColor(0.16f, 0.18f, 0.11f), FLinearColor(2.4f, 2.0f, 2.8f) };
		}
	}

	UTexture2D* MakeMap(int32 Size)
	{
		UTexture2D* Tex = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
		// sRGB to match the material's Color sampler (a mismatch makes the renderer fall back to the default
		// texture); values are gamma-encoded on the CPU so the GPU decodes them back to linear.
		Tex->SRGB = true;
		Tex->Filter = TF_Bilinear;
		Tex->AddressX = TA_Clamp;
		Tex->AddressY = TA_Clamp;
		Tex->UpdateResource();
		return Tex;
	}

	/** W2: a wind map stored wrap-around (a texel at world index i lives at i mod Res): the sampler wraps too. */
	UTexture2D* MakeWrapMap(int32 Size)
	{
		UTexture2D* Tex = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8);
		Tex->SRGB = true; // the material's Color sampler; RGB are gamma-encoded on the CPU, alpha stays linear
		Tex->Filter = TF_Bilinear;
		Tex->AddressX = TA_Wrap;
		Tex->AddressY = TA_Wrap;
		Tex->UpdateResource();
		return Tex;
	}

	uint8 EncodeSrgb(float Linear)
	{
		const float C = FMath::Clamp(Linear, 0.f, 1.f);
		const float S = C <= 0.0031308f ? 12.92f * C : 1.055f * FMath::Pow(C, 1.f / 2.4f) - 0.055f;
		return uint8(FMath::RoundToInt(S * 255.f));
	}

	/** A float texture (data, not colour: no sRGB), wrapping or clamped. */
	UTexture2D* MakeFloatMap(int32 Width, int32 Height, EPixelFormat Format, bool bWrap)
	{
		UTexture2D* Tex = UTexture2D::CreateTransient(Width, Height, Format);
		Tex->SRGB = false;
		Tex->Filter = TF_Bilinear;
		Tex->AddressX = bWrap ? TA_Wrap : TA_Clamp;
		Tex->AddressY = bWrap ? TA_Wrap : TA_Clamp;
		Tex->CompressionSettings = TC_HDR;
		Tex->UpdateResource();
		return Tex;
	}

	/** Whether an upload can reach the texture. UpdateTextureRegions on a texture without a resource drops the update without
	 *  calling its cleanup, so the caller's copy was never freed: every upload under -nullrhi, where FApp::CanEverRender is
	 *  false and UpdateResource makes none (the automation runs). On the PC a full SailingSim.Visual run ran out of commit in
	 *  SheetClearance (Nov 26): the editor grew 1.3 GB a boat on main and about twice that with bow wave 2, likely because
	 *  the wake grid's faster FFT finished, and so uploaded, more of its 1-4 MB frames. */
	bool CanUpload(const UTexture2D* Tex)
	{
		return Tex && Tex->GetResource();
	}

	void UploadFloats(UTexture2D* Tex, const TArray<float>& Values, int32 Width, int32 Height, int32 Channels)
	{
		if (!CanUpload(Tex)) return;
		const int32 Bytes = Values.Num() * sizeof(float);
		uint8* Copy = new uint8[Bytes];
		FMemory::Memcpy(Copy, Values.GetData(), Bytes);
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Width, Height);
		Tex->UpdateTextureRegions(0, 1, Region, Width * Channels * sizeof(float), Channels * sizeof(float), Copy, [](uint8* Data, const FUpdateTextureRegion2D* R)
		{
			delete[] Data;
			delete R;
		});
	}

	/** As UploadFloats, packed to half floats on the way (the texture is PF_FloatRGBA or PF_R16F by its channels). */
	void UploadHalfs(UTexture2D* Tex, const TArray<float>& Values, int32 Width, int32 Height, int32 Channels)
	{
		if (!CanUpload(Tex)) return;
		uint8* Copy = new uint8[Values.Num() * sizeof(FFloat16)];
		FFloat16* Halfs = reinterpret_cast<FFloat16*>(Copy);
		for (int32 I = 0; I < Values.Num(); ++I) Halfs[I] = FFloat16(Values[I]);
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Width, Height);
		Tex->UpdateTextureRegions(0, 1, Region, Width * Channels * sizeof(FFloat16), Channels * sizeof(FFloat16), Copy, [](uint8* Data, const FUpdateTextureRegion2D* R)
		{
			delete[] Data;
			delete R;
		});
	}

	/** A wrapping RGBA half-float texture with a full mip chain: the pixel shader filters it (trilinear), so distant
	 *  short waves average out instead of sparkling. Half floats halve what the anisotropic
	 *  taps fetch; centimetre heights and slopes keep three significant digits. */
	UTexture2D* MakeFloatMapMips(int32 Size)
	{
		UTexture2D* Tex = NewObject<UTexture2D>(GetTransientPackage(), NAME_None, RF_Transient);
		FTexturePlatformData* Data = new FTexturePlatformData();
		Data->SizeX = Size;
		Data->SizeY = Size;
		Data->PixelFormat = PF_FloatRGBA;
		for (int32 S = Size; S >= 1; S /= 2)
		{
			FTexture2DMipMap* Mip = new FTexture2DMipMap(S, S, 1);
			Data->Mips.Add(Mip);
			Mip->BulkData.Lock(LOCK_READ_WRITE);
			FMemory::Memzero(Mip->BulkData.Realloc(int64(S) * S * 8), int64(S) * S * 8);
			Mip->BulkData.Unlock();
		}
		Tex->SetPlatformData(Data);
		Tex->SRGB = false;
		Tex->Filter = TF_Trilinear; // no anisotropy: what a mip averages away comes back as roughness (LEAN)
		Tex->AddressX = TA_Wrap;
		Tex->AddressY = TA_Wrap;
		Tex->CompressionSettings = TC_HDR;
		Tex->NeverStream = true;
		Tex->UpdateResource();
		return Tex;
	}

	/** Level 0 (RGBA floats) and its box-filtered mips, packed to half floats: one new[] block per mip, which
	 *  UploadPackedMips hands to the render thread (Perf 1: built on a worker). */
	void PackMips(TArray<float> Level, int32 Size, TArray<uint8*>& Out)
	{
		for (int32 S = Size;;)
		{
			uint8* Bytes = new uint8[Level.Num() * sizeof(FFloat16)];
			FFloat16* Halfs = reinterpret_cast<FFloat16*>(Bytes);
			for (int32 I = 0; I < Level.Num(); ++I) Halfs[I] = FFloat16(Level[I]);
			Out.Add(Bytes);
			if (S == 1) break;
			const int32 Half = S / 2;
			TArray<float> Next;
			Next.SetNumUninitialized(Half * Half * 4);
			for (int32 R = 0; R < Half; ++R)
			{
				for (int32 C = 0; C < Half; ++C)
				{
					for (int32 K = 0; K < 4; ++K)
					{
						Next[(R * Half + C) * 4 + K] = 0.25f * (Level[((2 * R) * S + 2 * C) * 4 + K] + Level[((2 * R) * S + 2 * C + 1) * 4 + K]
							+ Level[((2 * R + 1) * S + 2 * C) * 4 + K] + Level[((2 * R + 1) * S + 2 * C + 1) * 4 + K]);
					}
				}
			}
			Level = MoveTemp(Next);
			S = Half;
		}
	}

	/** Enqueues the packed mips' upload (the render thread frees each block when done). */
	void UploadPackedMips(UTexture2D* Tex, TArray<uint8*>& Mips, int32 Size)
	{
		if (!CanUpload(Tex))
		{
			for (uint8* Block : Mips) delete[] Block;
			Mips.Reset();
			return;
		}
		for (int32 Mip = 0, S = Size; Mip < Mips.Num(); ++Mip, S = FMath::Max(1, S / 2))
		{
			FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, S, S);
			Tex->UpdateTextureRegions(Mip, 1, Region, S * 4 * sizeof(FFloat16), 4 * sizeof(FFloat16), Mips[Mip], [](uint8* Data, const FUpdateTextureRegion2D* R)
			{
				delete[] Data;
				delete R;
			});
		}
		Mips.Reset();
	}

	void Upload(UTexture2D* Tex, const TArray<uint8>& Pixels, int32 Size)
	{
		if (!CanUpload(Tex)) return;
		// Copy the pixels for the render thread; it frees them when the upload is done.
		uint8* Copy = new uint8[Pixels.Num()];
		FMemory::Memcpy(Copy, Pixels.GetData(), Pixels.Num());
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Size, Size);
		Tex->UpdateTextureRegions(0, 1, Region, Size * 4, 4, Copy, [](uint8* Data, const FUpdateTextureRegion2D* R)
		{
			delete[] Data;
			delete R;
		});
	}
}

double AWaterSurface::WaterCpuSeconds = 0.0;

namespace
{
	// W2: polarized sunglasses on the water (they cut the sky's glare, so puffs, lulls and slicks stand out):
	// -SailingPolarized, or the console's sailing.Polarized 1.
	int32 GPolarized = 0;
	FAutoConsoleVariableRef CVarPolarized(TEXT("sailing.Polarized"), GPolarized,
		TEXT("Polarized sunglasses on the water (1 on, 0 off): the sky's glare cut near Brewster's angle."));
	// Bow wave 2 (docs/bow-wave/): the release switch. 0 here ships the bow as it was before it.
	int32 GBowWave2 = 1;
	FAutoConsoleVariableRef CVarBowWave2(TEXT("sailing.BowWave2"), GBowWave2,
		TEXT("Bow wave 2 (1 on, 0 off): the bow's curl on the water as drawn, its spray from the curl's lip, foam where her bow wave presses on her side."));
}

namespace
{
	// Bow wave 3 (docs/bow-wave/): the release switch. 0 here ships her waves' crests as they were before it.
	int32 GBowWave3 = 1;
	FAutoConsoleVariableRef CVarBowWave3(TEXT("sailing.BowWave3"), GBowWave3,
		TEXT("Bow wave 3 (1 on, 0 off): her waves' crests sharpened by the water moving toward them, tipping the chop into caps, and the bow's curl breaking white at speed."));
}

namespace
{
	// docs/gpu-water/: the short waves on the GPU (Jan 15 update). Off until the Mac and PC water gates and Bean's look;
	// -SailingGpuWater (or =1) turns it on for a run, -SailingGpuWater=0 off whatever the console says.
	int32 GGpuWater = 0;
	FAutoConsoleVariableRef CVarGpuWater(TEXT("sailing.GpuWater"), GGpuWater,
		TEXT("GPU short waves (1 on, 0 off): the chop, long chop, ripples and capillaries computed on the GPU at each frame's time instead of 30 Hz CPU frames blended and uploaded."));
}

namespace
{
	// docs/frigate-teeth/ (Dec 9 2026): the release switch for the big hulls' wake. 0 here ships it as it was before.
	int32 GWakeFit = 1;
	FAutoConsoleVariableRef CVarWakeFit(TEXT("sailing.WakeFit"), GWakeFit,
		TEXT("Wake fit (1 on, 0 off): a deep hull's push on the wake grid scaled to the head the surface can hold, and her own depression left out of the drawn wake."));
}

bool AWaterSurface::WakeFitOn()
{
	static SailingArgs::FCachedFlag ClassicWakePushArg(TEXT("SailingClassicWakePush"));
	return GWakeFit != 0 && !ClassicWakePushArg.Get();
}

namespace
{
	// docs/gpu-water/ part 3 (hull flow, V5): with the GPU wake only (so off by default with it, Jan 15 update).
	int32 GHullFlow = 1;
	FAutoConsoleVariableRef CVarHullFlow(TEXT("sailing.HullFlow"), GHullFlow,
		TEXT("Hull flow (1 on, 0 off; needs sailing.GpuWater): bubbles under the wake, waterline foam on the nearest other boats, and on High and Ultra a fine wake grid and dense water at the hull."));
}

bool AWaterSurface::HullFlowOn()
{
	static SailingArgs::FCachedFlag NoHullFlowArg(TEXT("SailingNoHullFlow"));
	return GHullFlow != 0 && !NoHullFlowArg.Get();
}

bool AWaterSurface::GpuDetailWanted()
{
	int32 Arg = -1;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingGpuWater="), Arg)) return Arg != 0;
	static SailingArgs::FCachedFlag OnArg(TEXT("SailingGpuWater"));
	return OnArg.Get() || GGpuWater != 0;
}

namespace
{
	// docs/frigate-teeth/: the release switch for the hull clip's fit to the water mesh. 0 here ships it as it was before.
	int32 GHullClipFit = 1;
	FAutoConsoleVariableRef CVarHullClipFit(TEXT("sailing.HullClipFit"), GHullClipFit,
		TEXT("Hull clip fit (1 on, 0 off): over a hull 20 m or longer, the sea keeps its level within one and a half mesh squares of her waterline, so the clip's drop never shows as notches beside her."));
}

bool AWaterSurface::HullClipFitOn()
{
	static SailingArgs::FCachedFlag ClassicEdgeArg(TEXT("SailingClassicHullClipEdge"));
	return GHullClipFit != 0 && !ClassicEdgeArg.Get();
}

namespace
{
	// docs/frigate-teeth/: the release switches for the long hulls' bow sheet and the foam memory's wash. 0 ships them as before.
	int32 GBowSheetFit = 1;
	FAutoConsoleVariableRef CVarBowSheetFit(TEXT("sailing.BowSheetFit"), GBowSheetFit,
		TEXT("Bow sheet fit (1 on, 0 off): the bow curl of a hull 20 m or longer starts at her stem, reads the wake a whole cell off her side and keeps its crest pattern's size."));
	int32 GFoamWashFit = 1;
	FAutoConsoleVariableRef CVarFoamWashFit(TEXT("sailing.FoamWashFit"), GFoamWashFit,
		TEXT("Foam wash fit (1 on, 0 off): the foam memory reads the boats' wash between the wake grid's cells."));
	// Off: on the PC (Dec 9, 4K High, frigate) the 30 Hz step cost 4 fps of 76 in texture uploads, and the stutter Bean saw
	// was the rings' snap, not this layer's rate (the count of stepped frames was the same with the layer off).
	int32 GFoamWashFast = 0;
	FAutoConsoleVariableRef CVarFoamWashFast(TEXT("sailing.FoamWashFast"), GFoamWashFast,
		TEXT("Foam wash fast (0 off, 1 on): with sailing.FoamWashFit, the foam memory steps 30 times a second while a hull 20 m or longer is under way."));
}

bool AWaterSurface::BowSheetFitOn()
{
	static SailingArgs::FCachedFlag ClassicSheetArg(TEXT("SailingClassicBowSheet"));
	return GBowSheetFit != 0 && !ClassicSheetArg.Get();
}

bool AWaterSurface::FoamWashFitOn()
{
	static SailingArgs::FCachedFlag ClassicWashArg(TEXT("SailingClassicFoamWash"));
	return GFoamWashFit != 0 && !ClassicWashArg.Get();
}

bool AWaterSurface::FoamWashFastOn()
{
	return FoamWashFitOn() && GFoamWashFast != 0;
}

namespace
{
	// docs/frigate-teeth/: the release switch for the rings' snap leaving no velocity. 0 here ships the snap as it was.
	int32 GRingSnapCalm = 1;
	SailingArgs::FCachedFlag LargeHullArg(TEXT("SailingLargeHullWater"));
	SailingArgs::FCachedFlag PatchSnapArg(TEXT("SailingCalmHullPatch"));
	FAutoConsoleVariableRef CVarRingSnapCalm(TEXT("sailing.RingSnapCalm"), GRingSnapCalm,
		TEXT("Ring snap calm (1 on, 0 off): when a water ring snaps to follow the camera, the scene is told it has no velocity, so that frame's sea is not smeared by motion blur and the anti-aliasing's history."));
}

int32 AWaterSurface::RingSnapMode()
{
	// -SailingRingSnapMode=<0|1|2|3>: 0 as before, 1 reset the ring's scene velocity, 2 also remake its proxy, 3 give the
	// ring its new place as its previous transform (the default).
	static SailingArgs::FCachedFlag ClassicSnapArg(TEXT("SailingClassicRingSnap"));
	static SailingArgs::FOnce ModeParsed;
	static int32 ModeArg = 3;
	if (ModeParsed.Take())
	{
		ModeArg = 3;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingRingSnapMode="), ModeArg);
		ModeArg = FMath::Clamp(ModeArg, 0, 3);
	}
	return GRingSnapCalm != 0 && !ClassicSnapArg.Get() ? ModeArg : 0;
}

void AWaterSurface::GiveWaterPreviousLocation(UProceduralMeshComponent* Part, const FVector& At)
{
	// On before the move: the scene reads the given transform when the move is sent, now or at the frame's end.
	HoldSnapSimulation(true);
	FTransform Landed = Part->GetComponentTransform();
	Landed.SetLocation(At);
	FMotionVectorSimulation::Get().SetPreviousTransform(Part, Landed);
}

void AWaterSurface::HoldSnapSimulation(bool bOn)
{
	// FScene reads a submitted previous transform while the switch is on.
	// A pending opt-in patch move can hold it across water ticks.
	if (bOn == bSnapSimulationHeld) return;
	bSnapSimulationHeld = bOn;
	bHullPatchFenceStarted = false;
	if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionVectorSimulation")))
	{
		Var->Set(bOn ? 1 : 0, ECVF_SetByCode);
	}
}

bool AWaterSurface::BowWave3On()
{
	static SailingArgs::FCachedFlag ClassicBowWave3Arg(TEXT("SailingClassicBowWave3"));
	return GBowWave3 != 0 && !ClassicBowWave3Arg.Get();
}

namespace
{
	// Bow wave 4 (docs/bow-wave-4/): the release switch. 0 here ships the bow and her wake as before it: every hull on the
	// solver's old limits, no white water between a multihull's hulls, no foil-strut spray, no peeling sheet.
	int32 GBowWave4 = 1;
	FAutoConsoleVariableRef CVarBowWave4(TEXT("sailing.BowWave4"), GBowWave4,
		TEXT("Bow wave 4 (1 on, 0 off): white water between a multihull's hulls, foil-strut spray, the bow wave's peeling sheet (the long hulls' own limits: sailing.BowWave4Limits)."));
	// The long hulls' own wake-grid limits (FWakeGrid::LimitsFor: the frigate's 3.1 m / 0.95 m / Fr 0.14), off by default:
	// the frigate's push already sits on the old 0.6 m ceiling beside her and reads as teeth at a distance (Bean Dec 9);
	// raising the ceiling makes that shelf taller. Held until the frigate's push is sized to the solver (frigate-teeth plan).
	int32 GBowWave4Limits = 0;
	FAutoConsoleVariableRef CVarBowWave4Limits(TEXT("sailing.BowWave4Limits"), GBowWave4Limits,
		TEXT("Long hulls' own wake-grid limits (1 on, 0 off, default): the frigate's deeper push and taller ceiling (bow wave 4)."));
}

bool AWaterSurface::BowWave4On()
{
	static SailingArgs::FCachedFlag ClassicBowWave4Arg(TEXT("SailingClassicBowWave4"));
	return GBowWave4 != 0 && !ClassicBowWave4Arg.Get();
}

bool AWaterSurface::BowWave2On()
{
	static SailingArgs::FCachedFlag ClassicBowWaveArg(TEXT("SailingClassicBowWave"));
	return GBowWave2 != 0 && !ClassicBowWaveArg.Get();
}

AWaterSurface::AWaterSurface()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics; // after the boat has stepped, so the wake is current

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Water(TEXT("/Game/Materials/M_Water.M_Water"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> WaterV4(TEXT("/Game/Materials/M_WaterV4.M_WaterV4"));
	ClassicMaterial = Water.Object;
	DetailedMaterial = WaterV4.Object;
	// Spray: camera-facing quads (the engine's 1 m plane), stretched along their motion (UpdateSpray).
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Quad(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SprayMat(TEXT("/Game/Materials/M_Spray.M_Spray"));
	DropletMesh = Quad.Object;
	SprayMaterial = SprayMat.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> FarCapMat(TEXT("/Game/Materials/M_FarCap.M_FarCap"));
	FarCapMaterial = FarCapMat.Object;

	// The far water past the rings, out to the horizon: built with the rings (BuildRings).
	FarPlane = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("FarPlane"));
	FarPlane->SetupAttachment(RootComponent);
	FarPlane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FarPlane->SetCastShadow(false);
}

const FWaveField* AWaterSurface::GetWaves() const
{
	const ASailingGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ASailingGameMode>() : nullptr;
	return GM ? &GM->GetWaves() : nullptr;
}

const FWindField* AWaterSurface::GetWind() const
{
	const ASailingGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ASailingGameMode>() : nullptr;
	return GM ? &GM->GetWind() : nullptr;
}

double AWaterSurface::GetSimTime() const
{
	const ASailingGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ASailingGameMode>() : nullptr;
	return GM ? GM->GetSimTime() : GetWorld()->GetTimeSeconds();
}

double AWaterSurface::GetRenderTime() const
{
	const ASailingGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ASailingGameMode>() : nullptr;
	return GM ? GM->GetRenderTime() : GetWorld()->GetTimeSeconds();
}

void AWaterSurface::BeginPlay()
{
	Super::BeginPlay();
	// W2: the near wind map is 512 x 512 on Ultra, 256 x 256 otherwise; each tick refreshes one strip of rows (every
	// texel each 0.8 s).
	const bool bUltra = USailingSettings::Get()->Quality == ESailingQuality::Ultra;
	NearWind.Res = bUltra ? 512 : 256;
	NearWind.Strips = bUltra ? 16 : 8;
	NearWind.SizeM = kNearSizeM;
	FarWind.Res = kFarRes;
	FarWind.Strips = 8;
	FarWind.SizeM = kFarSizeM;
	for (FWindLevel* L : { &NearWind, &FarWind })
	{
		L->Texels.SetNum(L->Res * L->Res);
		L->Pixels.SetNumZeroed(L->Res * L->Res * 4);
	}
	GustMap = MakeWrapMap(NearWind.Res);
	WindFarMap = MakeWrapMap(FarWind.Res);
	GustPrevMap = MakeWrapMap(NearWind.Res);
	WindFarPrevMap = MakeWrapMap(FarWind.Res);
	WakeMap = MakeMap(kWakeRes);
	WakePixels.SetNumZeroed(kWakeRes * kWakeRes * 4);
	CreateWaterMaterial();
	BuildRings();
}

FWaveDetail::FCascadeSpec AWaterSurface::DrawnChop() const
{
	FWaveDetail::FCascadeSpec S = FWaveDetail::ChopCascade();
	if (bUltraDetail) { S.N *= 2; S.Tile *= 2.0; }
	return S;
}

FWaveDetail::FCascadeSpec AWaterSurface::DrawnLongChop() const
{
	FWaveDetail::FCascadeSpec S = FWaveDetail::LongChopCascade();
	if (bUltraDetail) { S.N *= 2; S.Tile *= 2.0; }
	return S;
}

FWaveDetail::FCascadeSpec AWaterSurface::DrawnCapillary() const
{
	return FWaveDetail::CapillaryCascade();
}

FWaveDetail::FCascadeSpec AWaterSurface::DrawnRipple() const
{
	FWaveDetail::FCascadeSpec S = FWaveDetail::RippleCascade();
	if (bUltraDetail) { S.N *= 2; S.Tile *= 2.0; }
	return S;
}

void AWaterSurface::SetQualityTier(int32 InTier)
{
	const int32 Clamped = FMath::Clamp(InTier, 0, 2);
	const bool bUltra = USailingSettings::Get()->Quality == ESailingQuality::Ultra && FParse::Param(SailingArgs::Dev(), TEXT("SailingUltraDetail")); // as CreateWaterMaterial sets bUltraDetail
	if (Clamped == Tier && bUltra == bUltraDetail && (WaterMaterial || !HasActorBegunPlay())) return;
	Tier = Clamped;
	if (HasActorBegunPlay())
	{
		CreateWaterMaterial();
	}
}

void AWaterSurface::CreateWaterMaterial()
{
	// -SailingClassicWater: M_Water on every tier (measuring the V4 water's cost).
	bV4 = Tier >= 1 && DetailedMaterial != nullptr && !FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicWater"));
	UMaterialInterface* Parent = bV4 ? WaterV4Parent() : ClassicMaterial.Get();
	if (!Parent) return;
	WaterMaterial = UMaterialInstanceDynamic::Create(Parent, this);
	FarPlane->SetMaterial(0, WaterMaterial);
	for (UProceduralMeshComponent* Ring : Rings)
	{
		if (Ring) Ring->SetMaterial(0, WaterMaterial);
	}
	bStaticParamsSet = false;
	UploadedSeaGeneration = UINT32_MAX; // W3: bind the sea atlas to the new instance
	float DebugGust = 0.f;
	FParse::Value(SailingArgs::Dev(), TEXT("SailingDebugGust="), DebugGust);
	WaterMaterial->SetScalarParameterValue(TEXT("DebugGust"), DebugGust);
	// W8: -SailingDebugFoam: M_WaterV4 draws the whitecaps alone (white on black) for counting on a screenshot.
	// (=2 the crests alone, =3 where the fold is under the threshold; -SailingDebugCaps logs the solved thresholds.)
	float DebugFoam = FParse::Param(SailingArgs::Dev(), TEXT("SailingDebugFoam")) ? 1.f : 0.f;
	FParse::Value(SailingArgs::Dev(), TEXT("SailingDebugFoam="), DebugFoam);
	WaterMaterial->SetScalarParameterValue(TEXT("DebugFoam"), DebugFoam);
	WaterMaterial->SetTextureParameterValue(TEXT("GustMap"), GustMap);
	WaterMaterial->SetTextureParameterValue(TEXT("WindFar"), WindFarMap);
	WaterMaterial->SetTextureParameterValue(TEXT("GustPrev"), GustPrevMap);
	WaterMaterial->SetTextureParameterValue(TEXT("WindFarPrev"), WindFarPrevMap);
	WaterMaterial->SetTextureParameterValue(TEXT("WakeMap"), WakeMap);
	if (OceanMaps.Num() == 2)
	{
		WaterMaterial->SetTextureParameterValue(TEXT("OceanA"), OceanMaps[0]);
		WaterMaterial->SetTextureParameterValue(TEXT("OceanB"), OceanMaps[1]);
		WaterMaterial->SetVectorParameterValue(TEXT("OceanColor"), FLinearColor(0.012f, 0.05f, 0.06f)); // W2: blended by the swell mask
	}
	bBigSeasBound = false;  // docs/big-seas/: the next ocean update binds the atlas again
	UploadedMask = nullptr; // binds the mask again on the next ocean update
	OceanMaskMap = nullptr;

	if (bV4)
	{
		bUltraDetail = USailingSettings::Get()->Quality == ESailingQuality::Ultra && FParse::Param(SailingArgs::Dev(), TEXT("SailingUltraDetail"));
		const FWaveDetail::FCascadeSpec Chop = DrawnChop(), Ripple = DrawnRipple();
		const FWaveDetail::FCascadeSpec Capillary = DrawnCapillary();
		if (!DetailAMap || DetailAMap->GetSizeX() != Chop.N || RippleBMap->GetSizeX() != Ripple.N || !CapillaryBMap)
		{
			DetailAMap = MakeFloatMapMips(Chop.N);
			DetailBMap = MakeFloatMapMips(Chop.N);
			DetailCMap = MakeFloatMapMips(Chop.N);
			DetailDMap = MakeFloatMapMips(DrawnLongChop().N);
			DetailEMap = MakeFloatMapMips(DrawnLongChop().N);
			RippleBMap = MakeFloatMapMips(Ripple.N);
			CapillaryBMap = MakeFloatMapMips(Capillary.N);
		}
		// The wake grid: 38 m around the boat on Medium (128 cells of 0.3 m), 64 m on High (256 of 0.25 m).
		// Graphics G8 Ultra showcase: 128 m (512 of 0.25 m), so a wake trails four boat lengths further before the grid's edge.
		// docs/wake-diamond/: coarser for a long boat, so the grid spans 3.5 of her lengths (UpdateWakeGrid).
		const int32 WakeN = bUltraDetail ? 512 : Tier >= 2 ? 256 : 128;
		WakeBaseCell = Tier >= 2 ? 0.25f : 0.3f;
		if (Wake.Size() != WakeN)
		{
			WaitForWorkers();
			Wake.Init(WakeN, WakeBaseCell);
			// Bow wave 3: half floats (heights to a fraction of a millimetre, the fold to 1/2000): half the upload at 30 Hz.
			// docs/wake-blend/: a ring of three, so the water can blend the last steps at the frames' own pace.
			WakeGridMaps.Reset();
			for (int32 I = 0; I < FWakeBlendClock::kSlots; ++I)
			{
				WakeGridMaps.Add(MakeFloatMap(WakeN, WakeN, PF_FloatRGBA, false));
				WakeSlotRect[I] = FLinearColor(0.f, 0.f, 0.f, float(WakeN));
			}
			WakeClock.Reset();
			for (FWakeSlotFrame& F : WakeSlotFrames) F = FWakeSlotFrame();
			WakeDrawn = FWakeBlendClock::FPick();
			WakeDrawn.Older = WakeDrawn.Newer = -1;
		}
		WaterMaterial->SetTextureParameterValue(TEXT("DetailA"), DetailAMap);
		WaterMaterial->SetTextureParameterValue(TEXT("DetailB"), DetailBMap);
		WaterMaterial->SetTextureParameterValue(TEXT("DetailC"), DetailCMap);
		// docs/chop-cascades/: the long chop, its tile and its turn (-SailingOneChop: the one 23 m tile from 0.4 to 4 m, as before).
		WaterMaterial->SetTextureParameterValue(TEXT("DetailD"), DetailDMap);
		WaterMaterial->SetTextureParameterValue(TEXT("DetailE"), DetailEMap);
		{
			const FWaveDetail::FCascadeSpec L = DrawnLongChop();
			static SailingArgs::FCachedFlag OneChopArg(TEXT("SailingOneChop"));
			WaterMaterial->SetVectorParameterValue(TEXT("DetailQ"), FLinearColor(float(L.Tile), float(FMath::Cos(L.Rotation)), float(FMath::Sin(L.Rotation)), OneChopArg.Get() ? 0.f : 1.f));
		}
		WaterMaterial->SetTextureParameterValue(TEXT("RippleB"), RippleBMap);
		WaterMaterial->SetTextureParameterValue(TEXT("CapillaryB"), CapillaryBMap);
		// docs/gpu-water/: the GPU's maps in their place when the switch is on.
		bGpuDetail = false;
		BindGpuDetailMaps();
		// docs/near-water/: the capillaries' tile and the distances they are drawn to (High and Ultra).
		WaterMaterial->SetVectorParameterValue(TEXT("CapillaryP"), FLinearColor(float(Capillary.Tile), kCapillaryNearM, kCapillaryFarM, Tier >= 2 ? 1.f : 0.f));
		// (The pair is bound by ApplyWakeBlend each frame; both on the first slot until a step arrives.)
		WaterMaterial->SetTextureParameterValue(TEXT("WakeGrid"), WakeGridMaps[0]);
		WaterMaterial->SetTextureParameterValue(TEXT("WakeGridPrev"), WakeGridMaps[0]);
		WaterMaterial->SetScalarParameterValue(TEXT("WakeBlend"), 1.f);
		WakeBoundOlder = WakeBoundNewer = -1;
		bGpuWakeReset = true;   // docs/gpu-water/ part 2: the GPU wake binds its map again (and starts flat) on its next frame
		bFineWakeReset = true;  // part 3: the fine grid too
		if (ShoreMap && bShoreValid)
		{
			WaterMaterial->SetTextureParameterValue(TEXT("ShoreMap"), ShoreMap);
			if (ShoreContacts) WaterMaterial->SetTextureParameterValue(TEXT("ShoreContacts"), ShoreContacts);
			WaterMaterial->SetVectorParameterValue(TEXT("ShoreRect"), FLinearColor(float(ShoreOrigin.X), float(ShoreOrigin.Y), kShoreRes * kShoreCellM, USailingSettings::Get()->World == 5 ? 2.f : 1.f));
		}
		WaterMaterial->SetVectorParameterValue(TEXT("DetailParams"), FLinearColor(float(Chop.Tile), float(Ripple.Tile), kDetailFadeM, Tier >= 2 ? 1.f : 0.f));
		WaterMaterial->SetScalarParameterValue(TEXT("Choppiness"), Choppiness);
		WaterMaterial->SetScalarParameterValue(TEXT("SplitOmega"), float(2.0 * UE_DOUBLE_PI * SplitHz));
		FWaterBody Body = WaterBodyFor(USailingSettings::Get()->World);
		// Measuring (docs/grazing-reflection/): -SailingWaterAlbedo=<r>,<g>,<b> and -SailingWaterExtinction=<r>,<g>,<b> (1/m)
		// replace the body's (albedo 0 and extinction 100 leave the surface's reflection alone).
		for (int32 K = 0; K < 2; ++K)
		{
			FString Arg;
			if (!FParse::Value(SailingArgs::Dev(), K == 0 ? TEXT("SailingWaterAlbedo=") : TEXT("SailingWaterExtinction="), Arg, false)) continue;
			TArray<FString> Parts;
			Arg.ParseIntoArray(Parts, TEXT(","));
			if (Parts.Num() != 3) continue;
			(K == 0 ? Body.Albedo : Body.Extinction) = FLinearColor(FCString::Atof(*Parts[0]), FCString::Atof(*Parts[1]), FCString::Atof(*Parts[2]));
		}
		// docs/lake-body/: -SailingNoBodyTransmission draws the body's light without the surface's transmission (as before).
		if (FParse::Param(SailingArgs::Dev(), TEXT("SailingNoBodyTransmission"))) WaterMaterial->SetScalarParameterValue(TEXT("BodyTransmission"), 0.f);
		WaterMaterial->SetVectorParameterValue(TEXT("WaterAlbedo"), Body.Albedo);
		WaterMaterial->SetVectorParameterValue(TEXT("WaterExtinction"), Body.Extinction);
		// W2 (the gulf-swell handoff): where the swell mask lets the open sea in, the Gulf's body (the material blends by
		// the mask; in the Gulf world both are the Gulf's, on the lake there is no mask).
		const int32 SeaWorld = USailingSettings::Get()->World;
		const FWaterBody Sea = SeaWorld == 5
			? FWaterBody{FLinearColor(0.012f, 0.105f, 0.205f), FLinearColor(0.39f, 0.082f, 0.059f)}
			: WaterBodyFor(SeaWorld == 3 ? 3 : 2);
		WaterMaterial->SetVectorParameterValue(TEXT("WaterAlbedoSea"), Sea.Albedo);
		WaterMaterial->SetVectorParameterValue(TEXT("WaterExtinctionSea"), Sea.Extinction);
		Detail.Reset(); // reconfigures (the ripples come and go with the tier)
		FramePrev.Reset();
		FrameNext.Reset();
	}
	SAIL_LOG(Display, TEXT("Water: tier %d, %s"), Tier, *Parent->GetName());
}

float AWaterSurface::WhitecapScaleFor(int32 World)
{
	switch (World)
	{
	case 1: return 0.7f; // Galveston Bay: brackish
	case 4: return 0.7f; // the streamed Texas coast: the bay's, and the Gulf's beyond the jetties (WhitecapScaleHere)
	case 2: return 1.f;  // the Gulf: sea water, Monahan's law as measured
	case 5: // Florida Straits
	case 3: return 1.f;  // the Mediterranean: sea water
	default: return 0.4f; // fresh water: bubbles coalesce and burst sooner, so caps are fewer and fade faster
	}
}

FLinearColor AWaterSurface::WaterAlbedoHere() const
{
	const int32 World = USailingSettings::Get()->World;
	const FLinearColor Local = WaterBodyFor(World).Albedo;
	if (World != 4) return Local;
	const FWaveField* Waves = GetWaves();
	const FOcean* Ocean = Waves ? Waves->GetOcean() : nullptr;
	const float Open = Ocean ? float(FMath::Clamp(Ocean->MaskAt(BoatPos.X, BoatPos.Y), 0.0, 1.0)) : 0.f;
	return FMath::Lerp(Local, WaterBodyFor(2).Albedo, Open);
}

float AWaterSurface::WhitecapScaleHere() const
{
	// World streaming: on the Texas coast the water is the bay's inside and the Gulf's outside, so the caps scale with
	// the open sea's share where the boat is (the ocean mask: 0 in the bay, 1 offshore).
	const int32 World = USailingSettings::Get()->World;
	float Base = WhitecapScaleFor(World);
	if (World == 4)
	{
		const FWaveField* W = GetWaves();
		const FOcean* O = W ? W->GetOcean() : nullptr;
		const float Open = O ? float(FMath::Clamp(O->MaskAt(BoatPos.X, BoatPos.Y), 0.0, 1.0)) : 0.f;
		Base = FMath::Lerp(WhitecapScaleFor(1), WhitecapScaleFor(2), Open);
	}
	return StormWhitecapScale(Base, StormWaterNow());
}

float AWaterSurface::StormWhitecapScale(float Base, float Storm)
{
	// Storm water look (docs/blow-sea/, #27): fresh water's fewer caps are mostly its foam bursting sooner (stage B); in a
	// blow the actively breaking crests (stage A) carry the cover, so the lake's and bay's scale rises toward kStormWhitecapScale.
	return FMath::Lerp(Base, FMath::Max(Base, kStormWhitecapScale), FMath::Clamp(Storm, 0.f, 1.f));
}

float AWaterSurface::DrawnFoldScaleAt(float MeanKnots)
{
	return FMath::Clamp(0.97f - 0.0075f * (MeanKnots - 12.f), 0.85f, 0.97f);
}

float AWaterSurface::BodyTransmission(float CosView)
{
	const float C = FMath::Clamp(CosView, 0.f, 1.f);
	const float St = FMath::Sqrt(FMath::Max(1.f - C * C, 0.f)) / 1.333f, Ct = FMath::Sqrt(FMath::Max(1.f - St * St, 0.f));
	const float Rs = (C - 1.333f * Ct) / FMath::Max(C + 1.333f * Ct, 1e-5f), Rp = (1.333f * C - Ct) / FMath::Max(1.333f * C + Ct, 1e-5f);
	return FMath::Clamp((1.f - 0.5f * (Rs * Rs + Rp * Rp)) / 0.98f, 0.f, 1.f);
}

float AWaterSurface::WhitecapOnset(float MeanKnots)
{
	constexpr float OnsetMs = 3.7f, FullMs = 12.f * float(kKnot);
	const float U = FMath::Clamp((MeanKnots * float(kKnot) - OnsetMs) / (FullMs - OnsetMs), 0.f, 1.f);
	return U * U * U;
}

double AWaterSurface::FarCapCover(double WindMs, double Scale, double Onset)
{
	// As the renderer's cap target (UpdateDetail: CapTarget), for the local wind: the caps gather in puffs (M_WaterV4's
	// capGain, (U_local / U_mean)^3.41).
	return 3.84e-6 * FMath::Pow(FMath::Max(WindMs, 0.0), 3.41) * Scale * Onset;
}

void AWaterSurface::FarCapTilePlan(double Cover, double TileArea, int32& OutSlots, float& OutProb, double CapArea)
{
	// The caps live at once: the tile's foam over one cap's, over the mean of a life (M_FarCap: 1.6 sin, clamped at 1).
	const double Live = Cover * TileArea / (CapArea * 0.7937);
	OutSlots = Live < 0.05 ? 0 : FMath::Min(FMath::CeilToInt(Live * 1.3) + 1, FarCapMaxSlots);
	OutProb = OutSlots > 0 ? float(FMath::Min(Live / OutSlots, 1.0)) : 0.f;
}

bool AWaterSurface::FarCapTileOutgrown(double Cover, double TileArea, double CapArea, int32 Slots)
{
	return Slots < FarCapMaxSlots && Cover * TileArea / (CapArea * 0.7937) > double(Slots) + 0.5;
}

double AWaterSurface::FarCapSizeStepNext(double Cur, int32 Total, double SinceChange)
{
	auto StepFor = [](double Slots, double Budget) { return Slots > Budget ? FMath::CeilToDouble(4.0 * Slots / Budget) / 4.0 : 1.0; };
	const double Budget = double(FarCapBudget), AtCur = double(Total) / FMath::Max(Cur, 1.0);
	if (AtCur > 1.5 * Budget) return StepFor(double(Total), Budget);   // far over: don't wait (the slots are real cost)
	if (SinceChange < FarCapStepHoldS) return Cur;
	if (AtCur > 1.1 * Budget) return StepFor(double(Total), Budget);
	const double Lower = FMath::Max(StepFor(double(Total), 0.9 * Budget), 1.0);
	return Lower < Cur ? Lower : Cur;
}

double AWaterSurface::StormWaterStrength(double AirKnots)
{
	return Sailing::SmoothStep(18.0, 26.0, AirKnots);
}

float AWaterSurface::SunGlowStrength(bool bClassic, float Scale)
{
	return bClassic ? 0.f : FMath::Clamp(Scale, 0.f, 10.f);
}

double AWaterSurface::LongSignificantHeightAt(const Sailing::FWaveField& Field, double X, double Y)
{
	// The trains M_WaterV4's vertices draw (LongH), with the sea map's ratios there, as FWaveField::SignificantHeightAt
	// does for all of them; no chop, no ocean.
	static_assert(LongComponents <= kSeaLongComponents, "each long train has its own sea map ratio");
	float Ratio[kSeaChannels];
	Field.SeaRatiosAt(X, Y, Ratio);
	const FWaveComponent* C = Field.GetComponents();
	double Variance = 0.0;
	for (int32 I = 0; I < LongComponents; ++I)
	{
		const double A = C[I].Amplitude * Ratio[I];
		Variance += 0.5 * A * A;
	}
	return 4.0 * FMath::Sqrt(Variance);
}

float AWaterSurface::StormWaterNow() const
{
	static SailingArgs::FCachedFlag ClassicStormWaterArg(TEXT("SailingClassicStormWater"));
	const Sailing::FWaveField* Field = GetWaves();
	return (!Field || ClassicStormWaterArg.Get()) ? 0.f : float(StormWaterStrength(Field->GetParams().AirWindKnots()));
}

float AWaterSurface::FarCapSpriteWeight(double DistM, double HeightM)
{
	// (Keep in step with M_WaterV4's FCS_W and M_FarCap.)
	const double D = FMath::Max(DistM, 1.0);
	return float(FMath::SmoothStep(300.0, 400.0, D) * (1.0 - FMath::SmoothStep(1100.0, 1250.0, D)) * (1.0 - FMath::SmoothStep(0.05, 0.14, HeightM / D)));
}

float AWaterSurface::ShoalFoldScale(float MeanKnots)
{
	return FMath::SmoothStep(3.7f, 8.2f, MeanKnots * float(kKnot));
}

float AWaterSurface::FoamThresholdAt(float MeanKnots)
{
	// Under 10 kn the crests stop breaking (Beaufort 2-3): the threshold falls 0.03 a knot instead of rising on.
	// Whitecap mask (docs/water-8/capshape-mac): the cap blur shrinks with the wind (FWaveDetail::CapBlurMeters), and the
	// finer blur folds deeper: 0.042 lower at 10 kn (3.9x Monahan at the old threshold), easing out by 16 kn.
	const float K = FMath::Clamp(MeanKnots, 4.f, 40.f);
	return 0.63f + 0.083f * FMath::Exp(-(FMath::Max(K, 10.f) - 10.f) / 5.f) - 0.042f * FMath::Exp(-(FMath::Max(K, 10.f) - 10.f) / 2.f)
		- 0.03f * FMath::Max(10.f - K, 0.f);
}

float AWaterSurface::CapSlopeAt(float MeanKnots)
{
	return 0.018f * FMath::Pow(FMath::Clamp(MeanKnots, 4.f, 40.f) / 10.f, 1.25f);
}

void AWaterSurface::CapTable(float MeanKnots, float WaterScale, float& OutFirst, float& OutStep)
{
	OutStep = FMath::Max(CapSlopeAt(MeanKnots), 0.03f);
	OutFirst = WhitecapThreshold(1.f, WaterScale, MeanKnots) - 1.5f * OutStep;
}

float AWaterSurface::CapTableEntry(float J, int32 K, float First, float Step)
{
	return FMath::Clamp((First + K * Step - J) / CapRamp + 0.5f, 0.f, 1.f);
}

float AWaterSurface::CapCover(const float Table[4], float Threshold, float MeanKnots, float Mip, float First, float Step)
{
	// Mirrors M_WaterV4: in log between the two entries about the threshold (cover is about exponential in it); under
	// the first, an e-fold per CapSlopeAt.
	const float U = (Threshold - First) / Step;
	const int32 I = FMath::Clamp(FMath::FloorToInt(U), 0, 2);
	const float Wt = FMath::Clamp(U - I, 0.f, 1.f);
	const float La = FMath::Loge(FMath::Max(Table[I], 1e-6f)), Lb = FMath::Loge(FMath::Max(Table[I + 1], 1e-6f));
	const float Lin = FMath::Lerp(Table[I], Table[I + 1], Wt);
	const float Log = Table[I + 1] > 1.5e-6f ? FMath::Exp(FMath::Lerp(La, Lb, Wt)) : 0.f;
	float Cover = FMath::Lerp(Lin, Log, FMath::Clamp(Mip / CapLogMip, 0.f, 1.f));
	if (U < 0.f) Cover *= FMath::Exp(U * Step / FMath::Max(CapSlopeAt(MeanKnots), 0.02f));
	return Cover;
}

float AWaterSurface::WhitecapThreshold(float LocalOverMean, float WaterScale, float MeanKnots)
{
	const float Gain = WaterScale * FMath::Pow(FMath::Clamp(LocalOverMean, 0.05f, 4.f), 3.41f);
	return FMath::Clamp(FoamThresholdAt(MeanKnots) + CapSlopeAt(MeanKnots) * FMath::Loge(FMath::Max(Gain, 1e-4f)), 0.3f, 0.85f);
}

void AWaterSurface::SetRingCount(int32 Count)
{
	RingCount = FMath::Clamp(Count, 2, 7);
	FParse::Value(SailingArgs::Dev(), TEXT("SailingWaterRings="), RingCount); // measuring
	if (HasActorBegunPlay())
	{
		BuildRings();
	}
}

float AWaterSurface::RingSpacingM(int32 Level)
{
	return kFinestSpacingM * float(1 << Level);
}

float AWaterSurface::RingSnapM(int32 Level)
{
	return 2.f * RingSpacingM(Level);   // twice the spacing, so the vertices don't swim
}

int32 AWaterSurface::RingQuads()
{
	return kRingQuads;
}

int32 AWaterSurface::RingHoleQuads(int32 Level)
{
	// N/4 coarse cells is the finer ring's half-width; one cell for the snaps' offset (up to a cell) and one to spare.
	return Level == 0 ? 0 : kRingQuads / 4 - 2;
}

double AWaterSurface::RingOverlapM(int32 Level, double CamX)
{
	if (Level <= 0) return 0.0;
	const double Coarse = RingSpacingM(Level), Fine = RingSpacingM(Level - 1);
	// As Tick places them (RingSnapM) and BuildRings lays them out (RingQuads across, RingHoleQuads in).
	const double CoarseAt = FMath::GridSnap(CamX, double(RingSnapM(Level))), FineAt = FMath::GridSnap(CamX, double(RingSnapM(Level - 1)));
	const double FineHalf = 0.5 * RingQuads() * Fine, HoleHalf = RingHoleQuads(Level) * Coarse;
	return FMath::Min((FineAt + FineHalf) - (CoarseAt + HoleHalf), (CoarseAt - HoleHalf) - (FineAt - FineHalf));
}

void AWaterSurface::BuildRings()
{
	for (UProceduralMeshComponent* Ring : Rings)
	{
		if (Ring) Ring->DestroyComponent();
	}
	Rings.Reset();
	RingSpacing.Reset();

	for (int32 Level = 0; Level < RingCount; ++Level)
	{
		const float Spacing = RingSpacingM(Level);
		const int32 N = RingQuads();
		// Inner hole for every ring but the first: the next finer ring fills it (RingHoleQuads: never less than one coarse
		// cell of overlap, whatever the two rings' snaps).
		const int32 Hole = RingHoleQuads(Level);

		TArray<FVector> Verts;
		TArray<int32> Tris;
		TArray<FVector> Normals;
		Verts.Reserve((N + 1) * (N + 1));
		for (int32 Y = 0; Y <= N; ++Y)
		{
			for (int32 X = 0; X <= N; ++X)
			{
				Verts.Add(FVector((X - N / 2) * Spacing, (Y - N / 2) * Spacing, 0.f) * CmPerMeter);
				Normals.Add(FVector::UpVector);
			}
		}
		for (int32 Y = 0; Y < N; ++Y)
		{
			for (int32 X = 0; X < N; ++X)
			{
				const bool bInHole = Hole > 0 && X >= N / 2 - Hole && X < N / 2 + Hole && Y >= N / 2 - Hole && Y < N / 2 + Hole;
				if (bInHole) continue;
				const int32 V0 = Y * (N + 1) + X, V1 = V0 + 1, V2 = V0 + N + 1, V3 = V2 + 1;
				Tris.Append({ V0, V2, V1, V1, V2, V3 });
			}
		}

		UProceduralMeshComponent* Ring = NewObject<UProceduralMeshComponent>(this, *FString::Printf(TEXT("WaterRing%d"), Level));
		Ring->SetupAttachment(RootComponent);
		Ring->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Ring->SetCastShadow(false);
		Ring->bUseAsyncCooking = true;
		// Tangents along +X: Single Layer Water takes its normal in tangent space.
		TArray<FProcMeshTangent> Tangents;
		Tangents.Init(FProcMeshTangent(FVector(1.0, 0.0, 0.0), false), Verts.Num());
		Ring->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, {}, {}, Tangents, false);
		// Waves can lift the surface about a meter; keep the ring from being culled.
		Ring->SetBoundsScale(1.5f);
		// docs/gpu-water/ part 3: M_WaterV4 drops a ring under the hull patch by its own spacing (HullFlow::RingDrop).
		Ring->SetCustomPrimitiveDataFloat(0, Spacing);
		Ring->RegisterComponent();
		Ring->SetMaterial(0, WaterMaterial);
		Rings.Add(Ring);
		RingSpacing.Add(Spacing);
	}

	// The far water starts one outer-ring cell inside the outer ring (the rings overlap the same way) and follows its snap.
	// It used to be the engine's plane scaled to 40 km: one quad whose corners, 20 to 28 km out, carried the curvature's 27
	// to 53 m drop across the whole quad, so past the rings the water lay tens of metres down and the shallow bay bed
	// showed above it (docs/water-8/edge-mac).
	TArray<FVector> Verts;
	TArray<int32> Tris;
	// Wide World Rendering PR 4: the far plane's size is the world's (40 km on the Texas coast, 60 km at Marseille, where
	// the sea must meet the far ring's mountains), with as many vertices per kilometre so it follows the curvature as well.
	if (const ASailingGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ASailingGameMode>() : nullptr)
	{
		if (GameMode->GetLake().IsLoaded()) FarPlaneSizeMeters = float(FMath::Clamp(GameMode->GetLake().FarPlaneKm, 20.0, 120.0) * 1000.0);
	}
	int32 PerSide = FMath::RoundToInt(FarGridPerSide * FarPlaneSizeMeters / 40000.f);
	FParse::Value(SailingArgs::Dev(), TEXT("SailingFarGrid="), PerSide); // measuring
	BuildFarGrid(FarGridInnerHalfMeters(RingCount), 0.5f * FarPlaneSizeMeters, PerSide, Verts, Tris);
	TArray<FVector> Normals;
	Normals.Init(FVector::UpVector, Verts.Num());
	TArray<FProcMeshTangent> Tangents;
	Tangents.Init(FProcMeshTangent(FVector(1.0, 0.0, 0.0), false), Verts.Num());
	FarPlane->ClearAllMeshSections();
	FarPlane->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, {}, {}, Tangents, false);
	if (WaterMaterial) FarPlane->SetMaterial(0, WaterMaterial);
}

float AWaterSurface::FarGridInnerHalfMeters(int32 InRingCount)
{
	const float OuterSpacing = kFinestSpacingM * float(1 << (FMath::Max(InRingCount, 1) - 1));
	return (0.5f * float(kRingQuads) - 1.f) * OuterSpacing;
}

void AWaterSurface::BuildFarGrid(float InnerHalfM, float OuterHalfM, int32 PerSide, TArray<FVector>& OutVerts, TArray<int32>& OutTris)
{
	OutVerts.Reset();
	OutTris.Reset();
	PerSide = FMath::Max(PerSide, 4);
	const int32 Around = 4 * PerSide;
	// Squares growing by about one cell (2 r / PerSide) each step, evenly in log distance so the last lands on the far
	// edge: the cells stay about square and grow with the distance, as the rings' do. The curvature's interpolation error
	// goes as the cell's size squared over 4R (2.5 cm at PerSide 44, 1.2 at 64), and the grid's cost with its vertices.
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(FMath::Loge(OuterHalfM / InnerHalfM) / FMath::Loge(1.f + 2.f / float(PerSide))));
	const double Ratio = FMath::Pow(double(OuterHalfM) / double(InnerHalfM), 1.0 / double(Steps));
	TArray<float> Halves;
	for (int32 K = 0; K <= Steps; ++K)
	{
		Halves.Add(K == Steps ? OuterHalfM : float(InnerHalfM * FMath::Pow(Ratio, double(K))));
	}
	OutVerts.Reserve(Halves.Num() * Around);
	for (const float R : Halves)
	{
		for (int32 P = 0; P < Around; ++P)
		{
			// Around the square from its (-, -) corner.
			const float U = -1.f + 2.f * float(P % PerSide) / float(PerSide);
			const int32 Side = P / PerSide;
			const FVector2D Q = Side == 0 ? FVector2D(U, -1.f) : Side == 1 ? FVector2D(1.f, U) : Side == 2 ? FVector2D(-U, 1.f) : FVector2D(-1.f, -U);
			OutVerts.Add(FVector(Q.X * R, Q.Y * R, 0.f) * CmPerMeter);
		}
	}
	OutTris.Reserve((Halves.Num() - 1) * Around * 6);
	for (int32 K = 0; K + 1 < Halves.Num(); ++K)
	{
		for (int32 P = 0; P < Around; ++P)
		{
			const int32 A = K * Around + P, B = K * Around + (P + 1) % Around, C = A + Around, D = B + Around;
			// Split along the shorter diagonal (at the corners the other one is half again as long, and the curvature's
			// interpolation error grows as its square).
			const bool bAD = FVector::DistSquared(OutVerts[A], OutVerts[D]) < FVector::DistSquared(OutVerts[B], OutVerts[C]);
			const FIntVector Split[2] = { bAD ? FIntVector(A, B, D) : FIntVector(A, B, C), bAD ? FIntVector(A, D, C) : FIntVector(B, D, C) };
			for (const FIntVector& T : Split)
			{
				// Wound as the rings' triangles are ((b - a) x (c - a) points down).
				const bool bDown = FVector::CrossProduct(OutVerts[T.Y] - OutVerts[T.X], OutVerts[T.Z] - OutVerts[T.X]).Z < 0.0;
				OutTris.Add(T.X);
				OutTris.Add(bDown ? T.Y : T.Z);
				OutTris.Add(bDown ? T.Z : T.Y);
			}
		}
	}
}

void AWaterSurface::SetBoatForWake(const FVector2D& PositionM, float HeadingRad, float SpeedMs, float HeelRad)
{
	BoatPos = PositionM;
	BoatHeading = HeadingRad;
	BoatSpeed = SpeedMs;
	BoatHeel = HeelRad;
}

void AWaterSurface::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	SAILING_PERF_SCOPE(Water);

	// Rings follow the camera, each snapped to twice its spacing so vertices don't swim.
	FVector CamPos = GetActorLocation();
	if (APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		CamPos = Cam->GetCameraLocation();
	}
	// docs/frigate-teeth/ (the PC's clips of Dec 9): a ring's snap moves its component a whole step (1 m on the finest
	// ring, about every 0.4 s at 5 kn) while the sea it draws stays where it was (the material works from world
	// positions). The engine's velocity pass read the move as the water travelling a metre in one frame: that frame's
	// sea smeared under motion blur and the anti-aliasing's history, then the next was sharp again, a stutter in the
	// water texture and the wash with every frame on time. RingSnapMode 3 (the default) gives the ring its new place
	// as its previous transform for that frame (the engine's FMotionVectorSimulation, read by FScene's transform
	// update only while r.MotionVectorSimulation is on, which this turns on for the snap's frame alone: left on, it
	// keeps motion blur through camera cuts). Not on a frame the camera itself jumped (a cut or an origin shift: the
	// engine's own handling stands). 1 resets the ring's scene velocity (the same frame's move puts the old transform
	// back, by the PC's read of the 5.8 source: kept for the comparison), 2 remakes its proxy as well (works, and pays
	// a ray-tracing rebuild of the ring); 0, sailing.RingSnapCalm 0 or -SailingClassicRingSnap: as before.
	const int32 SnapMode = RingSnapMode();
	const bool bSteadyCam = FVector::DistSquared(CamPos, RingCamPos) < FMath::Square(8.0 * CmPerMeter);
	WaterPlacementFrame = GFrameCounter;
	RingMovedMask = 0;
	bWaterCameraSteady = bSteadyCam;
	bHullPatchMoved = false;
	bHullPatchCompensated = false;
	bHullPatchMoveDeferred = false;
	RingCamPos = CamPos;
	bool bSnapGiven = false;
	auto Place = [this, SnapMode, bSteadyCam, &bSnapGiven](UProceduralMeshComponent* Part, const FVector& At)
	{
		if (Part->GetComponentLocation().Equals(At, 0.01)) return;
		if (SnapMode == 3 && bSteadyCam)
		{
			GiveWaterPreviousLocation(Part, At);
			bSnapGiven = true;
		}
		Part->SetWorldLocation(At);
		if (SnapMode == 1 || SnapMode == 2) Part->ResetSceneVelocity();
		if (SnapMode == 2) Part->MarkRenderStateDirty();
	};
	for (int32 I = 0; I < Rings.Num(); ++I)
	{
		const float Snap = RingSnapM(I) * CmPerMeter;
		const FVector At(FMath::GridSnap(CamPos.X, Snap), FMath::GridSnap(CamPos.Y, Snap), GetActorLocation().Z);
		if (I < 32 && !Rings[I]->GetComponentLocation().Equals(At, 0.01)) RingMovedMask |= 1u << I;
		Place(Rings[I], At);
	}
	// The far grid on the outer ring's snap, 10 cm down so the ring wins where they overlap.
	if (Rings.Num() > 0)
	{
		Place(FarPlane, Rings.Last()->GetComponentLocation() - FVector(0.f, 0.f, 10.f));
	}
	// Keep an existing hold until the opt-in patch has placed its mesh. A camera jump still releases here.
	const bool bDeferSnapRelease = bSteadyCam && SnapMode == 3 && (PatchSnapArg.Get() || bShipFineWake) && HullPatch && HullPatch->IsVisible();
	if (!bDeferSnapRelease) HoldSnapSimulation(bSnapGiven);
	UpdateHullClip();

	GustTimer -= DeltaSeconds;
	if (GustTimer <= 0.f)
	{
		UpdateGustMap();
		GustTimer = 0.1f;
	}
	TreeScanTimer -= DeltaSeconds;
	static SailingArgs::FCachedFlag NoTreeWindArg(TEXT("SailingNoTreeWind")); // measuring: trees on the global wind
	const bool bNoTreeWind = NoTreeWindArg.Get();
	if (TreeScanTimer <= 0.f && !bNoTreeWind)
	{
		BindTreeWind();
		TreeScanTimer = 3.f;
	}
	WakeTimer -= DeltaSeconds;
	if (WakeTimer <= 0.f)
	{
		if (!bV4) UpdateWakeMap(FMath::Max(DeltaSeconds, 1.f / 30.f));
		WakeTimer = 1.f / 30.f;
	}
	const double Start = FPlatformTime::Seconds();
	UpdateMaterial();
	UpdateOcean();
	if (bV4)
	{
		// docs/gpu-water/: the switch can change in a run (the console): the maps follow it.
		if (GpuDetailWanted() != bGpuDetail) BindGpuDetailMaps();
		{ SAILING_PERF_SCOPE(WaterUploads); UpdateDetail(); }
		if (bGpuDetail) UpdateGpuDetail();
		// Photo mode holds the world (ASailingGameMode::SetWorldHeld): the wake and the spray stop where they are.
		const ASailingGameMode* HeldGM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
		const float SimDt = HeldGM && HeldGM->IsWorldHeld() ? 0.f : DeltaSeconds;
		// docs/capsize-water/: a capsizing boat's contacts first, so this frame's blows go into the wake grid's next step.
		UpdateCapsizeWater(SimDt);
		// docs/bow-crash/: every boat's contact strip, so its slams' blows go into this step too (UpdateSpray throws the wings).
		UpdateBowCrash(SimDt);
		SwitchGpuWake();
		// docs/water-touches/: the animals' splashes (their blows go into this step too) and rings.
		UpdateWaterTouches(SimDt);
		UpdateStrutSpray(SimDt);
		UpdateWakeGrid(SimDt);
		UpdateFarWake();
		UpdateShoreMap();
		// docs/spray-backlit/: -SailingNoSpray draws no spray at all, to tell what on the water is spray in a still.
		static SailingArgs::FCachedFlag NoSprayArg(TEXT("SailingNoSpray"));
		// docs/gale-spray/: Medium draws no spray, except the smoking sea when sailing.MediumSpray gives it a pool, and then only
		// while the sea smokes (29 kn and up on the open sea) or its last streamers are still alive: in fair weather Medium
		// does no spray work at all, as before.
		bSmokeOnlySpray = false;
		// docs/bow-split/: Medium bow spray (off by default) runs the whole spray step for the player's boat on Medium.
		const bool bMediumBow = Tier == 1 && SailingBowSplit::MediumBowSpray();
		if (Tier == 1 && SailingGaleSpray::MediumSprayCap() > 0 && !bMediumBow)
		{
			const FWaveField* SmokeWaves = GetWaves();
			const ASailingGameMode* SmokeGM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
			const bool bSmoking = SmokeWaves && SmokeGM && SailingGaleSpray::SmokeFor(SmokeWaves->GetParams().AirWindKnots(), SmokeGM->GetLake().bOcean) > 0.f;
			bSmokeOnlySpray = bSmoking || Droplets.Num() > 0;
		}
		if ((Tier >= 2 || bSmokeOnlySpray || bMediumBow) && !NoSprayArg.Get()) UpdateSpray(SimDt);
		else if (bGpuSpray) StopGpuSpray();
		const double FarCapStart = FPlatformTime::Seconds();
		UpdateFarCaps(DeltaSeconds);
		FarCapCpuSeconds += FPlatformTime::Seconds() - FarCapStart;
	}
	if (bDeferSnapRelease) HoldSnapSimulation(bSnapGiven || bHullPatchCompensated || bHullPatchMoveDeferred);
	WaterCpuSeconds += FPlatformTime::Seconds() - Start;
}

void AWaterSurface::UpdateDetail()
{
	const FWaveField* Waves = GetWaves();
	if (!Waves || !WaterMaterial || !DetailAMap) return;

	// The sea the short waves belong to: the physics' wind, fetch and how far the sea has grown toward its target.
	const FWaveParams& WP = Waves->GetParams();
	const double WindMs = WP.WindSpeedKnots * kKnot;
	double Variance = 0.0;
	const FWaveComponent* C = Waves->GetComponents();
	for (int32 I = 0; I < kWaveComponents; ++I) Variance += 0.5 * C[I].Amplitude * C[I].Amplitude;
	// W3: with a sea map the components grow toward the map's reference sea (15 km of fetch); each point scales the
	// short waves by the map's short channel (SShort in the shader).
	const double Fetch = Waves->ReferenceFetch();
	const double Target = FWaveField::TargetSignificantHeight(WindMs, Fetch);
	const double Development = Target > 1e-4 ? FMath::Clamp(4.0 * FMath::Sqrt(Variance) / Target, 0.0, 1.5) : 0.0;
	FWaveDetailParams P;
	P.WindMs = WindMs;
	P.TravelDirRad = FMath::DegreesToRadians(WP.WindFromDegrees) + UE_DOUBLE_PI;
	P.FetchMeters = Fetch;
	P.SplitHz = SplitHz;
	P.Development = FMath::Max(Development, 0.05);
	P.Choppiness = Choppiness;
	DetailDevelopmentNow = P.Development;
	// Reconfigure when the sea changes (same seed: the same random field, rescaled and turned); the development in
	// between is an amplitude scale on the evaluation.
	const FWaveDetailParams& Q = DetailConfigured;
	const bool bReconfigure = !Detail || Detail->Spec(0).N != DrawnChop().N || FMath::Abs(P.WindMs - Q.WindMs) > 0.25 || FMath::Abs(FMath::FindDeltaAngleRadians(P.TravelDirRad, Q.TravelDirRad)) > 0.05
		|| FMath::Abs(P.FetchMeters / Q.FetchMeters - 1.0) > 0.1 || FMath::Abs(P.Development / Q.Development - 1.0) > 0.3;
	static SailingArgs::FCachedFlag OneChopArg(TEXT("SailingOneChop"));
	// The cascades this tier draws, and the long chop's index among them.
	auto MakeSpecs = [this](int32& OutLongIndex)
	{
		FWaveDetail::FCascadeSpec ChopSpec = DrawnChop();
		if (OneChopArg.Get()) ChopSpec.MaxWavelength = 4.0;   // (the one tile, as before docs/chop-cascades/)
		std::vector<FWaveDetail::FCascadeSpec> Specs = { ChopSpec };
		if (Tier >= 2) { Specs.push_back(DrawnRipple()); Specs.push_back(DrawnCapillary()); }
		OutLongIndex = OneChopArg.Get() ? -1 : int32(Specs.size());
		if (OutLongIndex >= 0) Specs.push_back(DrawnLongChop());
		return Specs;
	};
	// One detail frame of D at time At (its amplitude scaled by Scale): on a worker, or here at a start.
	// docs/gpu-water/: with the GPU drawing the short waves the CPU evaluates only what it reads itself (the chop and the long
	// chop, for the cap thresholds and the foam grid): no ripples or capillaries.
	const bool bCpuSlopes = !bGpuDetail;
	auto EvaluateWith = [bCpuSlopes](const TSharedPtr<FWaveDetail, ESPMode::ThreadSafe>& D, double Scale, int32 LongIndex, double At) -> FDetailFramePtr
	{
		FDetailFramePtr F = MakeShared<FDetailFrame, ESPMode::ThreadSafe>();
		F->Source = D.Get();
		F->Time = At;
		D->Evaluate(0, At, F->Chop, Scale);
		if (bCpuSlopes && D->NumCascades() > 1 && LongIndex != 1) D->Evaluate(1, At, F->Ripple, Scale);
		if (bCpuSlopes && D->NumCascades() > 2 && LongIndex != 2) D->Evaluate(2, At, F->Capillary, Scale);
		if (LongIndex > 0 && LongIndex < D->NumCascades()) D->Evaluate(LongIndex, At, F->LongChop, Scale);
		return F;
	};
	const double TNow = GetRenderTime();
	// The first detail, or a new tier's grid size (the textures follow N): here, at once. A sea that moved: on a worker,
	// the old detail drawn meanwhile (26-35 ms of game thread per reconfigure on the PC's 4K storm traces).
	const bool bSyncConfigure = !Detail || Detail->Spec(0).N != DrawnChop().N;
	if (bReconfigure && bSyncConfigure)
	{
		if (bFramePending) { PendingFrame.Wait(); bFramePending = false; }
		if (bConfigPending) { PendingConfig.Wait(); bConfigPending = false; }
		ReadyConfig.Reset();
		TSharedPtr<FWaveDetail, ESPMode::ThreadSafe> New = MakeShared<FWaveDetail, ESPMode::ThreadSafe>();
		New->Configure(P, MakeSpecs(LongChopCascade));
		Detail = New;
		DetailConfigured = P;
		FramePrev.Reset();
		FrameNext.Reset();
	}
	else if (bReconfigure && !bConfigPending && !ReadyConfig)
	{
		// Its first frames on the next step boundaries past now (the worker takes a few frames); the swap waits for the
		// clock to reach the first, so what is drawn never steps back in time.
		int32 NewLongIndex = -1;
		std::vector<FWaveDetail::FCascadeSpec> Specs = MakeSpecs(NewLongIndex);
		// (DetailConfigLead steps ahead: one, more after a config arrived too late, a slow CPU or a busy pool.)
		const double T0 = (FMath::FloorToDouble(TNow / kDetailStep) + double(DetailConfigLead)) * kDetailStep;
		PendingConfig = Async(EAsyncExecution::ThreadPool, [P, Specs = MoveTemp(Specs), NewLongIndex, T0, EvaluateWith]() -> FDetailConfigPtr
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_WaterDetailConfigure);
			FDetailConfigPtr Cfg = MakeShared<FDetailConfig, ESPMode::ThreadSafe>();
			Cfg->Detail = MakeShared<FWaveDetail, ESPMode::ThreadSafe>();
			Cfg->Detail->Configure(P, Specs);
			Cfg->Params = P;
			Cfg->LongIndex = NewLongIndex;
			Cfg->Prev = EvaluateWith(Cfg->Detail, 1.0, NewLongIndex, T0);
			Cfg->Next = EvaluateWith(Cfg->Detail, 1.0, NewLongIndex, T0 + kDetailStep);
			return Cfg;
		});
		bConfigPending = true;
	}
	if (bConfigPending && PendingConfig.IsReady())
	{
		ReadyConfig = PendingConfig.Get();
		bConfigPending = false;
	}
	if (ReadyConfig && TNow >= ReadyConfig->Prev->Time - 1e-6)
	{
		const FDetailConfigPtr Cfg = ReadyConfig;
		ReadyConfig.Reset();
		// (Past its second frame by more than a step, a long hitch or a jump in time: dropped; the next frame asks again.)
		if (TNow <= Cfg->Next->Time + kDetailStep)
		{
			// The pending frame belongs to the old detail: dropped (its worker holds the old detail until it is done).
			bFramePending = false;
			PendingFrame = TFuture<FDetailFramePtr>();
			Detail = Cfg->Detail;
			DetailConfigured = Cfg->Params;
			LongChopCascade = Cfg->LongIndex;
			FramePrev = Cfg->Prev;
			FrameNext = Cfg->Next;
			DetailConfigLead = FMath::Max(DetailConfigLead - 1, 1);   // on time: ease the lead back
		}
		else
		{
			DetailConfigLead = FMath::Min(DetailConfigLead + 2, 9);
		}
	}
	const double Scale = P.Development / DetailConfigured.Development;

	TSharedPtr<FWaveDetail, ESPMode::ThreadSafe> D = Detail;
	const int32 LongIndex = LongChopCascade;
	auto Evaluate = [D, Scale, LongIndex, EvaluateWith](double At) -> FDetailFramePtr { return EvaluateWith(D, Scale, LongIndex, At); };
	auto Launch = [&](double At)
	{
		PendingFrame = Async(EAsyncExecution::ThreadPool, [Evaluate, At]() { return Evaluate(At); });
		bFramePending = true;
	};

	const double T = GetRenderTime();
	// docs/small-wave-stutter/: the blend made this frame is drawn next frame, so it aims at that frame's instant (Ahead,
	// this one plus the render clock's smoothed step), and the frame pair follows Ahead, not T. Following T, the pair
	// lagged Ahead by up to a frame and the clamped blend held the chop on the newer frame, then jumped (about half of
	// the PC's frames under half or over 1.5 times speed; every fourth frame held at a 40 fps cap).
	// -SailingClassicDetailBlend is the old way, for side-by-side recordings.
	static SailingArgs::FCachedFlag ClassicBlendArg(TEXT("SailingClassicDetailBlend"));
	const bool bClassicBlend = ClassicBlendArg.Get();
	const double Ahead = bClassicBlend ? T + FMath::Clamp(double(GetWorld()->GetDeltaSeconds()), 0.0, kDetailStep)
		: DetailAhead(DetailClock, T, GetWorld()->GetDeltaSeconds());
	const double PairClock = bClassicBlend ? T : Ahead;
	const bool bRestart = bClassicBlend
		? (!FramePrev || !FrameNext || T < FramePrev->Time - 1e-6 || T > FrameNext->Time + 3.0 * kDetailStep)
		: DetailNeedsRestart(FramePrev && FrameNext, FramePrev ? FramePrev->Time : 0.0, FrameNext ? FrameNext->Time : 0.0, Ahead);
	if (bRestart)
	{
		// Start (or a jump in time): the two frames around the blend's instant on this thread, the next one in the background.
		if (bFramePending) { PendingFrame.Wait(); bFramePending = false; }
		const double T0 = bClassicBlend ? FMath::FloorToDouble(T / kDetailStep) * kDetailStep : DetailRestartBase(Ahead);
		FramePrev = Evaluate(T0);
		FrameNext = Evaluate(T0 + kDetailStep);
		Launch(T0 + 2.0 * kDetailStep);
	}
	// (After a swap no frame is in flight: the new detail's next one starts here.)
	if (!bFramePending) Launch(FrameNext->Time + kDetailStep);
	while (DetailAdvanceDue(FrameNext->Time, PairClock) && bFramePending && PendingFrame.IsReady())
	{
		FDetailFramePtr Ready = PendingFrame.Get();
		bFramePending = false;
		FramePrev = FrameNext;
		FrameNext = Ready->Source == Detail.Get() ? Ready : Evaluate(FramePrev->Time + kDetailStep);
		Launch(FrameNext->Time + kDetailStep);
	}

	// Perf 1 fix 5: hand last frame's blend (made on a worker for this frame's time) to the render thread, then start the
	// next one. A worker still busy (a long hitch) keeps what is drawn.
	if (bUploadPending && PendingUpload.IsReady())
	{
		bUploadPending = false;
		if (const FDetailUploadPtr Done = PendingUpload.Get())
		{
			UploadPackedMips(DetailAMap, Done->A, Done->N);
			UploadPackedMips(DetailBMap, Done->B, Done->N);
			UploadPackedMips(DetailCMap, Done->C, Done->N);
			WaterMaterial->SetVectorParameterValue(TEXT("CapTable"), FLinearColor(Done->CapFirst, Done->CapStep, 0.f, 0.f));
			GpuCapFirst = Done->CapFirst;   // docs/gpu-water/: the GPU's fold table uses the same thresholds
			GpuCapStep = Done->CapStep;
			for (int32 K = 0; K < 4; ++K) CapsLast[K] = Done->CapThr[K];
			CapsLastSlope = Done->CapSlope;
			// W8: the threshold for this sea's share of caps, eased (each frame's quantile is of 16k samples).
			if (Done->CapSlope > 0.f)
			{
				const float A = CapSlopeSmooth > 0.f ? 0.08f : 1.f;
				for (int32 K = 0; K < 4; ++K) CapThrSmooth[K] += A * (Done->CapThr[K] - CapThrSmooth[K]);
				CapSlopeSmooth += A * (Done->CapSlope - CapSlopeSmooth);
				WaterMaterial->SetVectorParameterValue(TEXT("CapCalib"), FLinearColor(CapThrSmooth[0], CapSlopeSmooth, 0.f, 0.f));
				WaterMaterial->SetVectorParameterValue(TEXT("CapCalibFar"), FLinearColor(CapThrSmooth[1], CapThrSmooth[2], CapThrSmooth[3], 0.f));
				static SailingArgs::FCachedFlag DebugCapsArg(TEXT("SailingDebugCaps"));
				static int32 Logged = 0;
				if (DebugCapsArg.Get() && (++Logged % 30) == 0)
					SAIL_LOG(Display, TEXT("Caps: thresholds %.3f %.3f %.3f %.3f, slope %.3f"), CapThrSmooth[0], CapThrSmooth[1], CapThrSmooth[2], CapThrSmooth[3], CapSlopeSmooth);
			}
			if (Done->LongN > 0)
			{
				UploadPackedMips(DetailDMap, Done->D, Done->LongN);
				UploadPackedMips(DetailEMap, Done->E, Done->LongN);
			}
			if (Done->RippleN > 0) UploadPackedMips(RippleBMap, Done->Ripple, Done->RippleN);
			if (Done->CapillaryN > 0) UploadPackedMips(CapillaryBMap, Done->Capillary, Done->CapillaryN);
			UpdateFoamGrid(Done);
			UpdateFoamMemory(Done);
		}
	}
	if (bUploadPending) return;

	// Blend the two frames to the next frame's instant (this one plus this frame's length): A = height, displacement,
	// Jacobian; B = slopes and their squares.
	const float W = DetailBlendWeight(FramePrev->Time, Ahead);
	const FDetailFramePtr Prev = FramePrev, Next = FrameNext;
	const bool bRipple = Prev->Ripple.N > 0 && Next->Ripple.N == Prev->Ripple.N;
	const bool bCapillary = Prev->Capillary.N > 0 && Next->Capillary.N == Prev->Capillary.N;
	const bool bLongChop = Prev->LongChop.N > 0 && Next->LongChop.N == Prev->LongChop.N;
	const FWaveDetail::FCascadeSpec LongSpec = DrawnLongChop();
	// W8: Monahan's whitecap cover for the sea's mean wind times the water body's share: the renderer solves the fold
	// threshold that caps it on the sea it draws (the long trains here, the chop's whitecap Jacobian there). Below 12 kn
	// only the share that breaks (WhitecapOnset); never quite zero, so the threshold is extrapolated below every sample.
	const double MeanMs = Waves->GetParams().WindSpeedKnots * kKnot;
	const double CapTarget = FMath::Max(3.84e-6 * FMath::Pow(FMath::Max(MeanMs, 0.0), 3.41) * WhitecapScaleHere()
		* WhitecapOnset(float(Waves->GetParams().WindSpeedKnots)), 1e-7);
	const double CapTime = Ahead;
	TArray<FWaveComponent> Long(Waves->GetComponents(), kWaveComponents);
	// As M_WaterV4 draws them around the camera: each long train scaled by the sea map's ratio there (W3), the chop by
	// its short scale.
	float CapShort = 1.f;
	if (const FSeaMap* Sea = Waves->GetSeaMap(); Sea && Sea->IsValid())
	{
		const FVector2D Cam = SailingFrame::ToMap(GetWorld(), UGameplayStatics::GetPlayerCameraManager(this, 0) ? UGameplayStatics::GetPlayerCameraManager(this, 0)->GetCameraLocation() : GetActorLocation());
		float Ratio[kSeaChannels];
		Sea->Sample(Cam.X, Cam.Y, Ratio);
		for (int32 I = 0; I < kSeaLongComponents && I < Long.Num(); ++I) Long[I].Amplitude *= Ratio[I];
		CapShort = Ratio[kSeaLongComponents];
	}
	const float FoldScale = DrawnFoldScaleAt(float(Waves->GetParams().WindSpeedKnots));
	// The cap thresholds are solved at the short waves' rate (each solve is eased into what is drawn over about 12 frames,
	// CapThrSmooth); between solves the blend reuses the last.
	const bool bSolveCaps = CapsSolvedAt < 0.0 || CapsLastSlope <= 0.f || Ahead < CapsSolvedAt || Ahead - CapsSolvedAt >= 0.999 * kDetailStep;
	if (bSolveCaps) CapsSolvedAt = Ahead;
	const double LastThr[4] = { CapsLast[0], CapsLast[1], CapsLast[2], CapsLast[3] };
	const double LastSlope = CapsLastSlope;
	const bool bMaps = !bGpuDetail;   // docs/gpu-water/: the GPU makes the maps; the CPU only the caps' inputs
	PendingUpload = Async(EAsyncExecution::ThreadPool, [bMaps, Prev, Next, W, bRipple, bCapillary, bLongChop, LongSpec, CapTarget, CapTime, CapShort, FoldScale, Long = MoveTemp(Long), bSolveCaps, LastThr0 = LastThr[0], LastThr1 = LastThr[1], LastThr2 = LastThr[2], LastThr3 = LastThr[3], LastSlope]() -> FDetailUploadPtr
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_WaterDetailBlend);
		auto Blend = [W](const std::vector<float>& A, const std::vector<float>& B, size_t I) { return A[I] + W * (B[I] - A[I]); };
		FDetailUploadPtr Out = MakeShared<FDetailUpload, ESPMode::ThreadSafe>();
		// docs/chop-cascades/: the long chop first (the caps' samples fold it in): D = height, displacement, whitecap
		// Jacobian; E = slopes and their squares, as the chop's A and B, in its own turned frame.
		if (bLongChop)
		{
			const FWaveDetail::FGrid& A = Prev->LongChop;
			const FWaveDetail::FGrid& B = Next->LongChop;
			const int32 NN = A.N * A.N;
			TArray<float> PixD, PixE;
			PixD.SetNumUninitialized(bMaps ? NN * 4 : 0);
			PixE.SetNumUninitialized(bMaps ? NN * 4 : 0);
			FWaveDetail::FGrid& L = Out->LongCap;
			L.N = A.N;
			L.Tile = A.Tile;
			L.JCap.resize(NN);
			for (int32 I = 0; I < NN; ++I)
			{
				L.JCap[I] = Blend(A.JCap, B.JCap, I);
				if (!bMaps) continue;
				PixD[4 * I + 0] = Blend(A.H, B.H, I);
				PixD[4 * I + 1] = Blend(A.Dx, B.Dx, I);
				PixD[4 * I + 2] = Blend(A.Dy, B.Dy, I);
				PixD[4 * I + 3] = L.JCap[I];
				const float Sx = Blend(A.Sx, B.Sx, I), Sy = Blend(A.Sy, B.Sy, I);
				PixE[4 * I + 0] = Sx;
				PixE[4 * I + 1] = Sy;
				PixE[4 * I + 2] = Sx * Sx;
				PixE[4 * I + 3] = Sy * Sy;
			}
			Out->LongN = A.N;
			Out->LongSpec = LongSpec;
			if (bMaps)
			{
				PackMips(MoveTemp(PixD), A.N, Out->D);
				PackMips(MoveTemp(PixE), A.N, Out->E);
			}
		}
		{
			const FWaveDetail::FGrid& A = Prev->Chop;
			const FWaveDetail::FGrid& B = Next->Chop;
			const int32 NN = A.N * A.N;
			TArray<float> PixA, PixB, PixC;
			PixA.SetNumUninitialized(bMaps ? NN * 4 : 0);
			PixB.SetNumUninitialized(bMaps ? NN * 4 : 0);
			PixC.SetNumUninitialized(bMaps ? NN * 4 : 0);
			// W8: the whitecap Jacobian of the drawn sea (long trains, as the mesh draws them, times the chop's) at every
			// other grid point, for the thresholds that cap CapTarget of it at four vertex spacings (0.5 m: within 32 m of
			// the camera; 1, 2, 4 m: about 64, 128, 256 m, M_WaterV4's dist / 64, with its distance fade over 900 m). The
			// fold table is centred on the nearest.
			std::vector<float> JCap(NN);
			for (int32 I = 0; I < NN; ++I) JCap[I] = Blend(A.JCap, B.JCap, I);
			// docs/chop-cascades/: the fold table and the foam grid's caps read both chops: the long chop's fold at each
			// texel's place on the map (the table is read only where its mips average cover, so its own 23 m repeat doesn't
			// show).
			std::vector<float> JCapBoth = JCap;
			if (Out->LongN > 0)
			{
				const double CellA = A.Tile / A.N;
				for (int32 R = 0; R < A.N; ++R)
					for (int32 Cc = 0; Cc < A.N; ++Cc)
					{
						double GX, GY;
						FWaveDetail::ToGrid(Out->LongSpec, R * CellA, Cc * CellA, GX, GY);
						JCapBoth[R * A.N + Cc] *= float(FWaveDetail::SampleCapJ(Out->LongCap, GX, GY));
					}
			}
			const double Cell = A.Tile / A.N, OmegaMax = 2.0 * UE_DOUBLE_PI * SplitHz;
			double CapThr[4] = { LastThr0, LastThr1, LastThr2, LastThr3 }, CapSlope = LastSlope;
			if (bSolveCaps)
			{
				// The four spacings sample the same points: each train's terms once, its sine once per point for all four
				// (FWaveDetail::FLongJacobians; the PC's Ultra trace had this blend at 6-8 ms of worker time a frame, most of it
				// these sines).
				double Spacings[4], Fades[4];
				std::vector<float> Samples[4];
				for (int32 K = 0; K < 4; ++K)
				{
					Spacings[K] = 0.5 * double(1 << K);
					Fades[K] = FMath::Clamp(1.0 - 64.0 * Spacings[K] / 900.0, 0.0, 1.0);
					Samples[K].reserve(NN / 4);
				}
				const FWaveDetail::FLongJacobians LongJ(Long.GetData(), Long.Num(), OmegaMax, Choppiness, Spacings, Fades, 4);
				for (int32 R = 0; R < A.N; R += 2)
					for (int32 Cc = 0; Cc < A.N; Cc += 2)
					{
						const int32 I = R * A.N + Cc;
						double Chop = 1.0 - FMath::Min(CapShort, 2.f) * (1.0 - JCap[I]); // the shader's jd
						// The long trains sampled over about 1.7 km, the chop at its own texel. The chop's 23 m tile holds about one
						// of their wavelengths, so a frame's sample sat on whatever crests crossed it; the 170 m patch before
						// (docs/whitecaps-cascade/) still sat on a few wave groups, and with #374's jittered trains a quiet stretch at
						// 14 kn solved a threshold that capped 1.37x the target everywhere else.
						const double SX = R * Cell * 73.1, SY = Cc * Cell * 73.7;
						// docs/chop-cascades/: and the long chop where that sample is (its own tile and turn), folded in as the
						// shader folds it.
						if (Out->LongN > 0)
						{
							double GX, GY;
							FWaveDetail::ToGrid(Out->LongSpec, R * Cell, Cc * Cell, GX, GY);
							Chop *= 1.0 - FMath::Min(CapShort, 2.f) * (1.0 - FWaveDetail::SampleCapJ(Out->LongCap, GX, GY));
						}
						double Jl[4];
						LongJ.Evaluate(SX, SY, CapTime, Jl);
						for (int32 K = 0; K < 4; ++K) Samples[K].push_back(float(1.0 - FoldScale * (1.0 - Jl[K] * Chop)));
					}
				for (int32 K = 0; K < 4; ++K)
				{
					double Slope = 0.0;
					FWaveDetail::CapThreshold(MoveTemp(Samples[K]), CapTarget, CapThr[K], Slope);
					if (K == 0) CapSlope = Slope;
				}
			}
			// The table holds the chop's own J: centred on the nearest threshold.
			const float CapStep = FMath::Max(float(CapSlope), 0.03f), CapFirst = float(CapThr[0]) - 1.5f * CapStep;
			for (int32 I = 0; bMaps && I < NN; ++I)
			{
				PixA[4 * I + 0] = Blend(A.H, B.H, I);
				PixA[4 * I + 1] = Blend(A.Dx, B.Dx, I);
				PixA[4 * I + 2] = Blend(A.Dy, B.Dy, I);
				// W8: the Jacobian the foam reads is the whitecaps' (FWaveDetail::CapBlurTexels: caps on whole crests).
				PixA[4 * I + 3] = JCap[I];
				// W8: the fold table (CapTableEntry): its mips are whitecap cover.
				for (int32 K = 0; K < 4; ++K) PixC[4 * I + K] = CapTableEntry(JCapBoth[I], K, CapFirst, CapStep);
				// Slopes and their squares (LEAN mapping: a mip's mean square minus its squared mean is the slope variance
				// it averaged away, which the material turns into roughness).
				const float Sx = Blend(A.Sx, B.Sx, I), Sy = Blend(A.Sy, B.Sy, I);
				PixB[4 * I + 0] = Sx;
				PixB[4 * I + 1] = Sy;
				PixB[4 * I + 2] = Sx * Sx;
				PixB[4 * I + 3] = Sy * Sy;
			}
			Out->N = A.N;
			if (bMaps)
			{
				PackMips(MoveTemp(PixA), A.N, Out->A);
				PackMips(MoveTemp(PixB), A.N, Out->B);
				PackMips(MoveTemp(PixC), A.N, Out->C);
			}
			Out->CapFirst = CapFirst;
			Out->CapStep = CapStep;
			for (int32 K = 0; K < 4; ++K) Out->CapThr[K] = float(CapThr[K]);
			Out->CapSlope = float(CapSlope);
			Out->JCap = JCap; // W4: the foam grid reads the caps from it
			Out->Tile = float(A.Tile);
			Out->CapShort = CapShort;
			Out->FoldScale = FoldScale;
			// Foam memory (docs/foam-memory/): what its feed needs to fold the long trains in as this solve did.
			Out->LongTrains = Long;
			Out->TrainOmegaMax = OmegaMax;
			Out->TrainChop = Choppiness;
			Out->CapTime = CapTime;
			Out->CapTarget = CapTarget;
		}
		if (bRipple)
		{
			const FWaveDetail::FGrid& A = Prev->Ripple;
			const FWaveDetail::FGrid& B = Next->Ripple;
			const int32 NN = A.N * A.N;
			TArray<float> Pix;
			Pix.SetNumUninitialized(NN * 4);
			for (int32 I = 0; I < NN; ++I)
			{
				const float Sx = Blend(A.Sx, B.Sx, I), Sy = Blend(A.Sy, B.Sy, I);
				Pix[4 * I + 0] = Sx;
				Pix[4 * I + 1] = Sy;
				Pix[4 * I + 2] = Sx * Sx;
				Pix[4 * I + 3] = Sy * Sy;
			}
			Out->RippleN = A.N;
			PackMips(MoveTemp(Pix), A.N, Out->Ripple);
		}
		if (bCapillary)
		{
			// docs/near-water/: the capillary wavelets as the ripples: slopes and their squares (LEAN).
			const FWaveDetail::FGrid& A = Prev->Capillary;
			const FWaveDetail::FGrid& B = Next->Capillary;
			const int32 NN = A.N * A.N;
			TArray<float> Pix;
			Pix.SetNumUninitialized(NN * 4);
			for (int32 I = 0; I < NN; ++I)
			{
				const float Sx = Blend(A.Sx, B.Sx, I), Sy = Blend(A.Sy, B.Sy, I);
				Pix[4 * I + 0] = Sx;
				Pix[4 * I + 1] = Sy;
				Pix[4 * I + 2] = Sx * Sx;
				Pix[4 * I + 3] = Sy * Sy;
			}
			Out->CapillaryN = A.N;
			PackMips(MoveTemp(Pix), A.N, Out->Capillary);
		}
		return Out;
	});
	bUploadPending = true;
}

// ---- docs/gpu-water/: the short waves on the GPU --------------------------------------------------------------------------

/** -SailingGpuWaterCheck: a row of the GPU's DetailA read back and held against FWaveDetail::Evaluate. */
struct FGpuDetailCheck
{
	TUniquePtr<FRHIGPUBufferReadback> Readback = MakeUnique<FRHIGPUBufferReadback>(TEXT("SailingGpuWaterCheck"));
	FCriticalSection Guard;
	bool bInFlight = false;    // game thread
	bool bHasValue = false;    // under Guard
	TArray<FVector4f> Row;     // under Guard
	// What the row was drawn from (game thread).
	TSharedPtr<FWaveDetail, ESPMode::ThreadSafe> Detail;
	double T = 0.0, Scale = 1.0;
	int32 N = 0;
};

namespace
{
	/** A detail map for the GPU: half floats, wrapping, a full mip chain the passes write (UAVs), trilinear as the CPU maps. */
	UTextureRenderTarget2D* MakeGpuDetailMap(int32 Size)
	{
		UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient);
		RT->RenderTargetFormat = RTF_RGBA16f;
		RT->bCanCreateUAV = true;
		RT->bAutoGenerateMips = true;   // the full chain (the passes fill it; the engine's own mip pass runs only on a clear)
		RT->MipsSamplerFilter = TF_Bilinear;
		RT->MipsAddressU = TA_Wrap;
		RT->MipsAddressV = TA_Wrap;
		RT->Filter = TF_Trilinear;      // no anisotropy: what a mip averages away comes back as roughness (LEAN)
		RT->AddressX = TA_Wrap;
		RT->AddressY = TA_Wrap;
		RT->SRGB = false;
		RT->ClearColor = FLinearColor(0.f, 0.f, 0.f, 1.f);   // flat water (DetailA's alpha is the Jacobian, 1 when flat)
		RT->InitAutoFormat(Size, Size);
		RT->UpdateResourceImmediate(true);
		return RT;
	}
}

void AWaterSurface::BindGpuDetailMaps()
{
	const bool bWant = bV4 && WaterMaterial && DetailAMap && FApp::CanEverRender() && GpuDetailWanted();
	if (!bWant)
	{
		if (bGpuDetail && WaterMaterial && DetailAMap)
		{
			// Back to the CPU's maps (they fill again within a frame or two).
			WaterMaterial->SetTextureParameterValue(TEXT("DetailA"), DetailAMap);
			WaterMaterial->SetTextureParameterValue(TEXT("DetailB"), DetailBMap);
			WaterMaterial->SetTextureParameterValue(TEXT("DetailC"), DetailCMap);
			WaterMaterial->SetTextureParameterValue(TEXT("DetailD"), DetailDMap);
			WaterMaterial->SetTextureParameterValue(TEXT("DetailE"), DetailEMap);
			WaterMaterial->SetTextureParameterValue(TEXT("RippleB"), RippleBMap);
			WaterMaterial->SetTextureParameterValue(TEXT("CapillaryB"), CapillaryBMap);
			// The CPU's next frames have to evaluate the ripples again.
			FramePrev.Reset();
			FrameNext.Reset();
		}
		bGpuDetail = false;
		GpuDetailMaps.Reset();
		GpuModes.Reset();
		return;
	}
	const FWaveDetail::FCascadeSpec Chop = DrawnChop(), Long = DrawnLongChop(), Ripple = DrawnRipple(), Capillary = DrawnCapillary();
	const int32 Sizes[GpuMapCount] = { Chop.N, Chop.N, Chop.N, Long.N, Long.N, Ripple.N, Capillary.N };
	bool bRemake = GpuDetailMaps.Num() != GpuMapCount;
	for (int32 I = 0; !bRemake && I < GpuMapCount; ++I) bRemake = !GpuDetailMaps[I] || GpuDetailMaps[I]->SizeX != Sizes[I];
	if (bRemake)
	{
		GpuDetailMaps.Reset();
		for (int32 I = 0; I < GpuMapCount; ++I) GpuDetailMaps.Add(MakeGpuDetailMap(Sizes[I]));
	}
	if (!GpuDetailState) GpuDetailState = MakeShared<FSailingWaveFFTState, ESPMode::ThreadSafe>();
	static const TCHAR* Names[GpuMapCount] = { TEXT("DetailA"), TEXT("DetailB"), TEXT("DetailC"), TEXT("DetailD"), TEXT("DetailE"), TEXT("RippleB"), TEXT("CapillaryB") };
	for (int32 I = 0; I < GpuMapCount; ++I) WaterMaterial->SetTextureParameterValue(Names[I], GpuDetailMaps[I]);
	if (!bGpuDetail)
	{
		// The CPU's frames stop evaluating the ripples from the next pair on.
		FramePrev.Reset();
		FrameNext.Reset();
		SAIL_LOG(Display, TEXT("Water: GPU short waves on (chop %d, long chop %d, ripples %d, capillaries %d)"), Chop.N, Long.N, Ripple.N, Capillary.N);
	}
	bGpuDetail = true;
}

AWaterSurface::FGpuDetailModesPtr AWaterSurface::PackGpuModes(const TSharedPtr<FWaveDetail, ESPMode::ThreadSafe>& D, int32 LongIndex, double TBase, double Development, uint64 Id)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_WaterGpuModes);
	FGpuDetailModesPtr M = MakeShared<FGpuDetailModes, ESPMode::ThreadSafe>();
	M->Source = D.Get();
	M->Keep = D;
	M->TBase = TBase;
	M->Development = Development;
	M->Id = Id;
	if (!D) return M;
	std::vector<float> Packed;
	for (int32 C = 0; C < D->NumCascades(); ++C)
	{
		// UpdateDetail's MakeSpecs: the chop, then the ripples and capillaries (High and up), then the long chop.
		const int32 Slot = C == 0 ? int32(FSailingWaveFFTInputs::Chop) : C == LongIndex ? int32(FSailingWaveFFTInputs::LongChop)
			: C == 1 ? int32(FSailingWaveFFTInputs::Ripple) : int32(FSailingWaveFFTInputs::Capillary);
		D->PackModes(C, TBase, Packed);
		TSharedPtr<TArray<FVector4f>, ESPMode::ThreadSafe> Arr = MakeShared<TArray<FVector4f>, ESPMode::ThreadSafe>();
		Arr->SetNumUninitialized(int32(Packed.size() / 4));
		FMemory::Memcpy(Arr->GetData(), Packed.data(), Packed.size() * sizeof(float));
		M->Modes[Slot] = Arr;
		M->N[Slot] = D->Spec(C).N;
		M->Tile[Slot] = D->Spec(C).Tile;
	}
	return M;
}

void AWaterSurface::UpdateGpuDetail()
{
	if (!bGpuDetail || !Detail || GpuDetailMaps.Num() != GpuMapCount || !GpuDetailState) return;
	const double T = GetRenderTime();
	if (bGpuModesPending && PendingGpuModes.IsReady())
	{
		FGpuDetailModesPtr Ready = PendingGpuModes.Get();
		bGpuModesPending = false;
		if (Ready && Ready->Source == Detail.Get()) GpuModes = Ready;
	}
	// The modes follow the drawn detail (a new sea swaps in with the CPU's) and the minute (the phase stays small in float).
	// A new sea or minute is packed on a worker, the old modes drawn meanwhile at their own development; the first, a new
	// tier's grid or a jump in time, here at once.
	const double Base = GpuModesBase(T);
	const bool bStale = !GpuModes || GpuModes->Source != Detail.Get() || GpuModes->TBase != Base;
	if (bStale && !bGpuModesPending)
	{
		const bool bNow = !GpuModes || GpuModes->N[FSailingWaveFFTInputs::Chop] != Detail->Spec(0).N || FMath::Abs(T - GpuModes->TBase) > 300.0;
		if (bNow)
		{
			GpuModes = PackGpuModes(Detail, LongChopCascade, Base, DetailConfigured.Development, ++GpuModesCounter);
		}
		else
		{
			const TSharedPtr<FWaveDetail, ESPMode::ThreadSafe> D = Detail;
			const int32 LongIndex = LongChopCascade;
			const double Development = DetailConfigured.Development;
			const uint64 Id = ++GpuModesCounter;
			PendingGpuModes = Async(EAsyncExecution::ThreadPool, [D, LongIndex, Base, Development, Id]() { return PackGpuModes(D, LongIndex, Base, Development, Id); });
			bGpuModesPending = true;
		}
	}
	if (!GpuModes) return;
	const FGpuDetailModes& M = *GpuModes;
	const double Scale = FMath::Max(DetailDevelopmentNow, 0.0) / FMath::Max(M.Development, 1e-6);
	FSailingWaveFFTInputs In;
	const int32 OutA[FSailingWaveFFTInputs::Count] = { GpuMapA, GpuMapD, -1, -1 };
	const int32 OutB[FSailingWaveFFTInputs::Count] = { GpuMapB, GpuMapE, GpuMapRipple, GpuMapCapillary };
	for (int32 S = 0; S < FSailingWaveFFTInputs::Count; ++S)
	{
		FSailingWaveFFTCascade& C = In.Cascades[S];
		// A cascade whose maps are another size (a tier change under way) waits a frame.
		const UTextureRenderTarget2D* B = GpuDetailMaps[OutB[S]];
		C.N = B && M.N[S] == int32(B->SizeX) ? M.N[S] : 0;
		C.Modes = M.Modes[S];
		C.ModesId = M.Id;
		C.LocalTime = float(T - M.TBase);
		C.Scale = float(Scale);
		C.Tile = float(M.Tile[S]);
	}
	In.Choppiness = Choppiness;
	if (M.Keep && M.N[FSailingWaveFFTInputs::Chop] > 0)
	{
		FGpuWaveReference::BlurRadius(FWaveDetail::CapBlurMeters(M.Keep->GetParams().WindMs), M.Tile[FSailingWaveFFTInputs::Chop],
			M.N[FSailingWaveFFTInputs::Chop], In.BlurWhole, In.BlurEdge);
	}
	In.CapFirst = GpuCapFirst;
	In.CapStep = GpuCapStep;
	In.CapRamp = CapRamp;
	const FWaveDetail::FCascadeSpec LongSpec = DrawnLongChop();
	In.LongCos = float(FMath::Cos(LongSpec.Rotation));
	In.LongSin = float(FMath::Sin(LongSpec.Rotation));

	struct FMaps { FTextureRenderTargetResource* R[GpuMapCount]; } Maps;
	for (int32 I = 0; I < GpuMapCount; ++I) Maps.R[I] = GpuDetailMaps[I] ? GpuDetailMaps[I]->GameThread_GetRenderTargetResource() : nullptr;
	ENQUEUE_RENDER_COMMAND(SailingWaveFFT)([State = GpuDetailState, In, Maps, OutA0 = OutA[0], OutA1 = OutA[1], OutB](FRHICommandListImmediate& RHICmdList) mutable
	{
		auto Tex = [&Maps](int32 I) -> FRHITexture* { return I >= 0 && Maps.R[I] ? Maps.R[I]->GetRenderTargetTexture() : nullptr; };
		In.Cascades[FSailingWaveFFTInputs::Chop].OutA = Tex(OutA0);
		In.Cascades[FSailingWaveFFTInputs::LongChop].OutA = Tex(OutA1);
		for (int32 S = 0; S < FSailingWaveFFTInputs::Count; ++S) In.Cascades[S].OutB = Tex(OutB[S]);
		In.OutC = Tex(GpuMapC);
		SailingWaveFFTRender(RHICmdList, *State, In);
	});
	UpdateGpuDetailCheck(T, Scale);
}

void AWaterSurface::UpdateGpuDetailCheck(double T, double Scale)
{
	static SailingArgs::FCachedFlag CheckArg(TEXT("SailingGpuWaterCheck"));
	if (!CheckArg.Get() || !GpuModes || !GpuModes->Keep || GpuDetailMaps.Num() != GpuMapCount) return;
	if (!GpuCheck) GpuCheck = MakeShared<FGpuDetailCheck, ESPMode::ThreadSafe>();
	FGpuDetailCheck& C = *GpuCheck;
	if (!C.bInFlight)
	{
		if (T < GpuCheckNext) return;
		GpuCheckNext = T + 2.0;
		C.bInFlight = true;
		C.Detail = GpuModes->Keep;
		C.T = T;
		C.Scale = Scale;
		C.N = GpuModes->N[FSailingWaveFFTInputs::Chop];
		FTextureRenderTargetResource* Res = GpuDetailMaps[GpuMapA]->GameThread_GetRenderTargetResource();
		const int32 Count = C.N;
		ENQUEUE_RENDER_COMMAND(SailingGpuWaterCheckCopy)([Check = GpuCheck, Res, Count](FRHICommandListImmediate& RHICmdList)
		{
			if (Res && Res->GetRenderTargetTexture()) SailingCopyTexelsToReadback(RHICmdList, Res->GetRenderTargetTexture(), Count, *Check->Readback);
		});
		return;
	}
	bool bHas = false;
	TArray<FVector4f> Row;
	{
		FScopeLock Lock(&C.Guard);
		bHas = C.bHasValue;
		if (bHas) { Row = MoveTemp(C.Row); C.bHasValue = false; }
	}
	if (!bHas)
	{
		ENQUEUE_RENDER_COMMAND(SailingGpuWaterCheckPoll)([Check = GpuCheck, Count = C.N](FRHICommandListImmediate&)
		{
			if (!Check->Readback->IsReady()) return;
			{
				FScopeLock Lock(&Check->Guard);
				if (Check->bHasValue) return;
				if (const FVector4f* Px = static_cast<const FVector4f*>(Check->Readback->Lock(Count * sizeof(FVector4f))))
				{
					Check->Row.SetNumUninitialized(Count);
					FMemory::Memcpy(Check->Row.GetData(), Px, Count * sizeof(FVector4f));
					Check->bHasValue = true;
				}
			}
			Check->Readback->Unlock();
		});
		return;
	}
	C.bInFlight = false;
	// The CPU water's chop at the same instant (FWaveDetail::Evaluate), row 0 (texel (c, 0) is grid point (0, c)).
	FWaveDetail::FGrid G;
	C.Detail->Evaluate(0, C.T, G, C.Scale);
	double MaxH = 0.0, MaxD = 0.0, MaxJ = 0.0, RefH = 0.0;
	for (int32 Col = 0; Col < FMath::Min(C.N, Row.Num()); ++Col)
	{
		const FVector4f& P = Row[Col];
		MaxH = FMath::Max(MaxH, double(FMath::Abs(P.X - G.H[Col])));
		MaxD = FMath::Max(MaxD, double(FMath::Max(FMath::Abs(P.Y - G.Dx[Col]), FMath::Abs(P.Z - G.Dy[Col]))));
		MaxJ = FMath::Max(MaxJ, double(FMath::Abs(P.W - G.JCap[Col])));
		RefH = FMath::Max(RefH, double(FMath::Abs(G.H[Col])));
	}
	SAIL_LOG(Display, TEXT("GPU water check at %.2f s: chop row 0, max |dH| %.2f mm (largest |H| %.1f mm), |dDisp| %.2f mm, |dJcap| %.4f (half floats: under 1%% of |H| is a match)"),
		C.T, 1000.0 * MaxH, 1000.0 * RefH, 1000.0 * MaxD, MaxJ);
}

void AWaterSurface::UpdateHullClip()
{
	if (!WaterMaterial) return;
	for (TActorIterator<ASailboatPawn> It(GetWorld()); It; ++It)
	{
		if (It->bGhost || It->bTrafficBoat) continue;
		const FBoatModel& M = It->GetBoatModel();
		const std::vector<FHullShape>& Hulls = M.GetConfig().Hulls;
		if (Hulls.empty()) return;
		const FHullShape& S = Hulls[0];
		// Where she is drawn (between her steps at the render time, feedback #26), so the clip stays on the drawn hull.
		const Vec3 O = It->GetDrawnOrigin();
		const Quat& Q = It->GetDrawnOrientation();
		const Vec3 Ax = Q.Rotate(Vec3(1.0, 0.0, 0.0)), Ay = Q.Rotate(Vec3(0.0, 1.0, 0.0)), Az = Q.Rotate(Vec3(0.0, 0.0, 1.0));
		// Every hull on one map in her frame (a catamaran's two, a trimaran's amas, the maxi's sections), built once
		// per boat and canoe depth.
		const int32 Type = int32(M.GetConfig().Type);
		bool bUpload = false;
		if (!HullClipTexture || Type != HullClipBoatType || FMath::Abs(HullClip.MainDepth - M.HullDepth()) > 0.005)
		{
			HullClip.Build(Hulls, M.HullDepth());
			if (Type != HullClipBoatType) ClipOverSwitch.Reset();   // a new boat starts upright, clipped
			HullClipBoatType = Type;
			if (!HullClipTexture)
			{
				HullClipTexture = MakeFloatMap(FHullClipMap::Cols, FHullClipMap::Rows, PF_A32B32G32R32F, false);
			}
			HullClipMargins.clear();
			bUpload = true;
		}
		// docs/frigate-teeth/: over a long hull the map is fitted to the water mesh where it lies on her now (the rings
		// follow the camera, she moves through them): the margins are decided per block of texels from the rings Tick
		// has just placed, and the texture is sent again only when a held margin changes (never for a boat under 20 m).
		std::vector<float> Margins;
		bLongHull = FHullClipMap::FitsMesh(Hulls);
		// -SailingHullClipFitCoarseOnly: the fit only under the coarser squares (the finest as built, whatever the camera).
		static SailingArgs::FCachedFlag CoarseOnlyArg(TEXT("SailingHullClipFitCoarseOnly"));
		static SailingArgs::FCachedFlag ClassicArg(TEXT("SailingClassicHullClip"));
		static SailingArgs::FCachedFlag PixelCutArg(TEXT("SailingShipPixelCut"));
		// The optional masked build samples the original bottom in the pixel shader.
		// Opaque assets always keep the fitted vertex cut, even with the flag set.
		const bool bPixelCut = bLongHull && Tier >= 2 && LargeHullArg.Get() && PixelCutArg.Get()
			&& !ClassicArg.Get() && GpuWakeWanted() && HullFlowOn() && WaterMaterial->GetBlendMode() == BLEND_Masked;
		if (bUpload && bLongHull && LargeHullArg.Get() && PixelCutArg.Get())
			UE_LOG(LogSailing, Display, TEXT("Large hull water cut: %s"), bPixelCut ? TEXT("pixel") : TEXT("vertex fallback"));
		if (!bPixelCut && HullClipFitOn() && bLongHull && Rings.Num() > 0)
		{
			const FVector2D CamMap = SailingFrame::ToMap(GetWorld(), RingCamPos);
			const double CamUp = SailingFrame::ToMapCm(GetWorld(), RingCamPos).Z / CmPerMeter;
			const Vec3 CamRel(CamMap.X - O.X, CamMap.Y - O.Y, CamUp - O.Z);
			const bool bAboard = CoarseOnlyArg.Get() || HullClip.IsAboard(CamRel.Dot(Ax), CamRel.Dot(Ay), CamRel.Dot(Az));
			std::vector<FHullClipMap::FMeshRing> MeshRings;
			MeshRings.reserve(size_t(Rings.Num()));
			for (int32 I = 0; I < Rings.Num(); ++I)
			{
				const FVector2D At = SailingFrame::ToMap(GetWorld(), Rings[I]->GetComponentLocation());
				FHullClipMap::FMeshRing Ring;
				Ring.CenterX = At.X - O.X;
				Ring.CenterY = At.Y - O.Y;
				Ring.Spacing = RingSpacingM(I);
				Ring.HoleHalf = RingHoleQuads(I) * RingSpacingM(I);
				MeshRings.push_back(Ring);
			}
			// Held steady between what the rings need now and a roomier set (FHullClipMap::HoldMargins): a ring's edge
			// jumps with every snap and she yaws through it, and each change of a margin is the map fitted and sent again.
			// -SailingHullClipFitExact: the margins exactly as needed each frame, for the cost comparison.
			static SailingArgs::FCachedFlag ExactArg(TEXT("SailingHullClipFitExact"));
			HullClip.FitBlocks(MeshRings, Ax.X, Ax.Y, Ay.X, Ay.Y, bAboard, Margins);
			if (ExactArg.Get())
			{
				if (Margins != HullClipMargins)
				{
					HullClipMargins = Margins;
					bUpload = true;
				}
			}
			else
			{
				std::vector<float> Roomy;
				HullClip.FitBlocks(MeshRings, Ax.X, Ax.Y, Ay.X, Ay.Y, bAboard, Roomy, FHullClipMap::HoldGuardSquares);
				if (FHullClipMap::HoldMargins(Margins, Roomy, HullClipMargins)) bUpload = true;
			}
		}
		else if (!HullClipMargins.empty())
		{
			HullClipMargins.clear();
			bUpload = true;
		}
		if (bUpload)
		{
			const bool bAnyMargin = std::any_of(HullClipMargins.begin(), HullClipMargins.end(), [](float Value) { return Value > 0.f; });
			const std::vector<float> Pixels = bAnyMargin ? HullClip.Fitted(HullClipMargins).Pixels() : HullClip.Pixels();
			UploadFloats(HullClipTexture, TArray<float>(Pixels.data(), int32(Pixels.size())), FHullClipMap::Cols, FHullClipMap::Rows, 4);
		}
		WaterMaterial->SetTextureParameterValue(TEXT("HullClipMap"), HullClipTexture);
		// Flow follows the player. The lake's suspended sediment tint is local
		// to Ray Hubbard, independent of which boat is being sailed.
		if (bV4 && Tier >= 2)
		{
			static SailingArgs::FCachedFlag ClassicLake(TEXT("SailingClassicLakeWater"));
			const bool bDetail = !ClassicLake.Get();
			const FBoatTelemetry& Tm = M.GetTelemetry();
			WaterMaterial->SetScalarParameterValue(TEXT("LakeTint"), bDetail && USailingSettings::Get()->World == 0 ? 1.f : 0.f);
			WaterMaterial->SetVectorParameterValue(TEXT("WakeFlow"), bDetail
				? FLinearColor(1.f, float(Tm.SpeedThroughWater), float(Tm.Leeway), float(M.GetConfig().WaterlineLength))
				: FLinearColor::Transparent);

			// Each hull sheds its own pair of shoulders. Test immersion aft of
			// midships, where a lifted float can clear the water entirely.
			static const FName WakeHulls[] = { TEXT("WakeHull0"), TEXT("WakeHull1"), TEXT("WakeHull2") };
			const FWaveField* Field = GetWaves();
			for (int32 I = 0; I < UE_ARRAY_COUNT(WakeHulls); ++I)
			{
				FLinearColor Source = FLinearColor::Transparent;
				if (bDetail && size_t(I) < Hulls.size())
				{
					const FHullShape& H = Hulls[I];
					const double X = H.WaterlineMidX - 0.48 * H.WaterlineHalfLength;
					const Vec3 Bottom = O + Ax * X + Ay * H.CenterY + Az * H.BottomZ(X, 0.0, M.HullDepth());
					const double Surface = Field ? Field->Height(Bottom.X, Bottom.Y, GetRenderTime()) : 0.0;
					const float Wet = FMath::SmoothStep(-0.03f, 0.09f, float(Surface - Bottom.Z));
					const bool bJ22 = M.GetConfig().Type == EBoatType::J22;
					const float Width = bJ22 ? 0.58f : float(FMath::Max(0.075, 0.58 * H.DeckHalfBeam(X)));
					Source = FLinearColor(float(H.SternX), float(H.CenterY), Width, bJ22 ? 1.f : Wet);
				}
				WaterMaterial->SetVectorParameterValue(WakeHulls[I], Source);
			}
		}
		// docs/spray/: her velocity and speed for the white water she makes (M_WaterV4's hullFoam).
		const Vec3 Vel = M.GetState().Velocity;
		WaterMaterial->SetVectorParameterValue(TEXT("HullClipV"), FLinearColor(float(Vel.X), float(Vel.Y), float(FMath::Sqrt(Vel.X * Vel.X + Vel.Y * Vel.Y)), 1.f));
		WaterMaterial->SetVectorParameterValue(TEXT("HullClipRect"),
			FLinearColor(float(HullClip.X0), float(HullClip.Y0), float(HullClip.SizeX), float(HullClip.SizeY)));
		// -SailingClassicHullClip: V7's flat 2 m drop over 80% of the deck plan (compare the pit it opened at the bow).
		auto Set = [this](const TCHAR* Name, double X, double Y, double Z, double W)
		{
			WaterMaterial->SetVectorParameterValue(Name, FLinearColor(float(X), float(Y), float(Z), float(W)));
		};
		// The material drops the water below her bottom (FHullClipMap) wherever it is inside a hull; the main hull's
		// shape is only for the V7 clip.
		// -SailingNoHullClip: the sea drawn through every hull (compare what the clip hides, with -SailingHideBoat).
		static SailingArgs::FCachedFlag NoClipArg(TEXT("SailingNoHullClip"));
		// docs/capsize-water/: far over, the clip comes off. FHullClipMap::Drop drops any water point inside her plan, over the
		// sheer too (upright that is the water over a buried lee deck); lying on her side, the sea beside her deck is inside
		// her plan, and the clip dug a trench there down to its cap (the dark pit beside a knocked-down Sunfish in the PC's
		// stills, classic too). A boat that far over has her cockpit flooded anyway. Off past 60 deg of tilt, on again
		// after 1.5 s under 57 (FHullClipOverSwitch; docs/cabin-water-knockdown/: waiting for 50 left the sea in
		// her cabin while she sailed on at 55 after a knockdown).
		if (CapsizeWaterOn())
		{
			const double Dt = GetWorld() ? double(GetWorld()->GetDeltaSeconds()) : 0.0;
			const double TiltDeg = Q.Tilt() / kDegToRad;
			const bool bWasOff = bClipOffOver;
			bClipOffOver = ClipOverSwitch.Update(TiltDeg, Dt);
			// One line per change, to match a still to the clip's state (a knockdown's cabin, the trench beside her deck).
			if (bClipOffOver != bWasOff) UE_LOG(LogTemp, Display, TEXT("Hull clip %s at tilt %.1f deg"), bClipOffOver ? TEXT("off") : TEXT("on"), TiltDeg);
		}
		else
		{
			ClipOverSwitch.Reset();
			bClipOffOver = false;
		}
		Set(TEXT("HullClipA"), O.X, O.Y, O.Z, NoClipArg.Get() || bClipOffOver ? 0.0 : 1.0);
		Set(TEXT("HullClipB"), Ax.X, Ax.Y, Ax.Z, S.SheerZ);
		Set(TEXT("HullClipC"), Ay.X, Ay.Y, Ay.Z, S.SheerRise);
		Set(TEXT("HullClipD"), Az.X, Az.Y, Az.Z, S.SheerRiseFromX);
		Set(TEXT("HullClipE"), S.BowX, S.SternX, S.MaxBeamX, S.MaxHalfBeam);
		Set(TEXT("HullClipF"), S.AftLength, S.TransomBeamLoss, S.CenterY, S.BilgePower);
		Set(TEXT("HullClipG"), S.WaterlineMidX, S.WaterlineHalfLength, M.HullDepth() * S.DepthScale, S.DepthOffset);
		// w: the drop's cap (FHullClipMap::MaxDrop: deeper for a deep canoe like Bluebonnet's).
		Set(TEXT("HullClipH"), S.BowOverhangSlope, S.SternOverhangSlope, bPixelCut ? 2.0 : (ClassicArg.Get() ? 1.0 : 0.0), HullClip.MaxDrop());
		return;
	}
}

float AWaterSurface::DrawnWakeHeightAt(double MapX, double MapY) const
{
	// docs/wake-blend/: the water draws two steps blended (ApplyWakeBlend's pick), so the bow curl reads the same two.
	auto HeightIn = [MapX, MapY](const FWakeSlotFrame& F) -> float
	{
		const int32 N = F.N;
		if (!F.Pixels.IsValid() || N < 2 || F.Cell <= 0.f || F.Pixels->Num() < 4 * N * N) return 0.f;
		// As M_WaterV4's V4_WPO samples it: rows north (X), columns east (Y), texel centres half a cell in.
		const double Lx = (MapX - F.Origin.X) / F.Cell - 0.5, Ly = (MapY - F.Origin.Y) / F.Cell - 0.5;
		if (Lx <= -0.5 || Ly <= -0.5 || Lx >= N - 0.5 || Ly >= N - 0.5) return 0.f;
		const int32 R0 = FMath::Clamp(FMath::FloorToInt(Lx), 0, N - 1), C0 = FMath::Clamp(FMath::FloorToInt(Ly), 0, N - 1);
		const int32 R1 = FMath::Min(R0 + 1, N - 1), C1 = FMath::Min(C0 + 1, N - 1);
		const float Tx = float(FMath::Clamp(Lx - R0, 0.0, 1.0)), Ty = float(FMath::Clamp(Ly - C0, 0.0, 1.0));
		const TArray<float>& P = *F.Pixels;
		const float A = FMath::Lerp(P[4 * (R0 * N + C0)], P[4 * (R0 * N + C1)], Ty);
		const float B = FMath::Lerp(P[4 * (R1 * N + C0)], P[4 * (R1 * N + C1)], Ty);
		return FMath::Lerp(A, B, Tx);
	};
	if (WakeDrawn.Newer < 0) return 0.f;
	const float New = HeightIn(WakeSlotFrames[WakeDrawn.Newer]);
	if (WakeDrawn.Blend >= 0.999f || WakeDrawn.Older == WakeDrawn.Newer) return New;
	return FMath::Lerp(HeightIn(WakeSlotFrames[WakeDrawn.Older]), New, WakeDrawn.Blend);
}

// ---- docs/gpu-water/ part 2: the wake grid on the GPU -------------------------------------------------------------------

struct FGpuWakeReadback
{
	TUniquePtr<FRHIGPUBufferReadback> Readback = MakeUnique<FRHIGPUBufferReadback>(TEXT("SailingGpuWake"));
	FCriticalSection Guard;
	bool bInFlight = false;      // game thread
	// What the copy in flight shows (game thread).
	FVector2D Origin = FVector2D::ZeroVector;
	float Cell = 0.f;
	int32 N = 0;
	// The arrived frame, as the CPU grid's upload: height, foam, slick, fold (under Guard).
	bool bHasValue = false;
	TArray<float> Pixels;
};

bool AWaterSurface::GpuWakeWanted() const
{
	static SailingArgs::FCachedFlag CpuWakeArg(TEXT("SailingCpuWake"));
	return bV4 && WaterMaterial && Wake.IsValid() && FApp::CanEverRender() && GpuDetailWanted() && !CpuWakeArg.Get();
}

void AWaterSurface::SwitchGpuWake()
{
	const bool bWant = GpuWakeWanted();
	if (bWant == bGpuWake) return;
	// The CPU's step in flight finishes first (it owns Wake until then).
	if (bWakePending)
	{
		PendingWake.Wait();
		bWakePending = false;
	}
	if (bWant)
	{
		if (!GpuWakeState) GpuWakeState = MakeShared<FSailingWakeState, ESPMode::ThreadSafe>();
		if (!GpuWakeRead) GpuWakeRead = MakeShared<FGpuWakeReadback, ESPMode::ThreadSafe>();
		bGpuWakeReset = true;
		bGpuWake = true;
		return;
	}
	// Back to the CPU: its grid starts flat and the ring is bound again on the next step.
	StopFineWake();
	bGpuWake = false;
	Wake.Init(Wake.Size(), Wake.CellSize());
	WakeClock.Reset();
	for (FWakeSlotFrame& F : WakeSlotFrames) F = FWakeSlotFrame();
	WakeDrawn = FWakeBlendClock::FPick();
	WakeDrawn.Older = WakeDrawn.Newer = -1;
	WakeBoundOlder = WakeBoundNewer = -1;
	if (WaterMaterial && WakeGridMaps.Num() > 0)
	{
		WaterMaterial->SetTextureParameterValue(TEXT("WakeGrid"), WakeGridMaps[0]);
		WaterMaterial->SetTextureParameterValue(TEXT("WakeGridPrev"), WakeGridMaps[0]);
	}
	GpuWakeMap = nullptr;
}

void AWaterSurface::UpdateGpuWake(float DeltaSeconds)
{
	PollGpuWakeReadback();
	if (!GpuWakeState || !WaterMaterial) return;
	TSharedPtr<TArray<FHullShape>, ESPMode::ThreadSafe> Shapes;
	TArray<FWakeGrid::FHull> Hulls;
	GatherWakeHulls(Shapes, Hulls);   // may start the CPU grid afresh at a new cell (a boat change)

	const int32 N = Wake.Size();
	const bool bReset = bGpuWakeReset || N != GpuWakeN || !FMath::IsNearlyEqual(Wake.CellSize(), GpuWakeCell, 1e-5f) || !GpuWakeMap;
	if (bReset)
	{
		if (!GpuWakeMap || int32(GpuWakeMap->SizeX) != N)
		{
			// As the CPU's ring: half floats, clamped, bilinear, no mips; written by SlickCS.
			UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient);
			RT->RenderTargetFormat = RTF_RGBA16f;
			RT->bCanCreateUAV = true;
			RT->bAutoGenerateMips = false;
			RT->Filter = TF_Bilinear;
			RT->AddressX = TA_Clamp;
			RT->AddressY = TA_Clamp;
			RT->SRGB = false;
			RT->ClearColor = FLinearColor(0.f, 0.f, 0.f, 1.f);   // flat: the fold (alpha) is 1
			RT->InitAutoFormat(N, N);
			RT->UpdateResourceImmediate(true);
			GpuWakeMap = RT;
		}
		WaterMaterial->SetTextureParameterValue(TEXT("WakeGrid"), GpuWakeMap);
		WaterMaterial->SetTextureParameterValue(TEXT("WakeGridPrev"), GpuWakeMap);
		WaterMaterial->SetScalarParameterValue(TEXT("WakeBlend"), 1.f);
		GpuWakeN = N;
		GpuWakeCell = Wake.CellSize();
		bGpuWakeReset = false;
	}

	// docs/gpu-water/ part 3: the nearest other boats' waterline foam (0 for the player's and without hull flow).
	bHullFlow = HullFlowOn();
	TArray<float> Laps;
	if (bHullFlow) WakeLaps(Hulls, Laps);

	FSailingWakeInputs In;
	In.N = N;
	In.Cell = Wake.CellSize();
	In.bReset = bReset;
	In.bBowFoam = BowWave2On();
	In.bFold = BowWave3On();
	// The frame's own time (none while the world is held), at most four of the CPU's steps, cut into steps of at most one.
	const float Dt = FMath::Min(FMath::Max(DeltaSeconds, 0.f), 4.f * FWakeGrid::kStepSeconds);
	if (Dt > 0.f || bReset)
	{
		const FIntPoint Move = Wake.FollowCorner(BoatPos);
		In.Move = bReset ? FIntPoint(0, 0) : Move;
	}
	if (Dt > 0.f)
	{
		const int32 Count = FMath::Max(1, FMath::CeilToInt(Dt / FWakeGrid::kStepSeconds - 1e-3f));
		for (int32 I = 0; I < Count; ++I) In.Steps.Add(Dt / float(Count));
		FillGpuWakeStamp(Wake, Hulls, Laps, In);
	}
	// docs/capsize-water/: the blows and marks since the last frame, after the grid has moved (as FWakeGrid::Step).
	const TArray<FWakeGrid::FKick> Kicks = MoveTemp(PendingKicks);
	PendingKicks.Reset();
	for (const FWakeGrid::FKick& K : Kicks)
	{
		const FVector2D At = K.At - Wake.Origin();
		In.KickA.Add(FVector4f(float(At.X), float(At.Y), K.Radius, K.Down));
		In.KickB.Add(FVector4f(K.Foam, K.Calm, 0.f, 0.f));
	}

	// The surface back to the CPU (the bow curl, the foam grid): one copy in flight at a time.
	FRHIGPUBufferReadback* Readback = nullptr;
	if (GpuWakeRead && !GpuWakeRead->bInFlight)
	{
		GpuWakeRead->bInFlight = true;
		GpuWakeRead->Origin = Wake.Origin();
		GpuWakeRead->Cell = Wake.CellSize();
		GpuWakeRead->N = N;
		Readback = GpuWakeRead->Readback.Get();
	}
	In.Readback = Readback;

	const FVector2D O = Wake.Origin();
	const FLinearColor Rect(float(O.X), float(O.Y), N * Wake.CellSize(), float(N));
	WaterMaterial->SetVectorParameterValue(TEXT("WakeGridRect"), Rect);
	WaterMaterial->SetVectorParameterValue(TEXT("WakeGridRectPrev"), Rect);

	FTextureRenderTargetResource* Res = GpuWakeMap->GameThread_GetRenderTargetResource();
	ENQUEUE_RENDER_COMMAND(SailingWake)([State = GpuWakeState, In = MoveTemp(In), Res](FRHICommandListImmediate& RHICmdList) mutable
	{
		In.Out = Res ? Res->GetRenderTargetTexture() : nullptr;
		SailingWakeRender(RHICmdList, *State, In);
	});

	// docs/gpu-water/ part 3: the fine hull grid and its patch (High and Ultra), after the main grid has rebound its maps.
	if (bHullFlow) UpdateFineWake(Dt, bReset, Hulls, Laps, Kicks);
	else StopFineWake();
}

void AWaterSurface::WakeLaps(const TArray<FWakeGrid::FHull>& Hulls, TArray<float>& OutLaps) const
{
	// A boat is the hulls at one position (a catamaran's two share her origin); the player's is at BoatPos.
	OutLaps.Init(0.f, Hulls.Num());
	TArray<TPair<double, FVector2D>> Boats;
	for (const FWakeGrid::FHull& H : Hulls)
	{
		const double D = FVector2D::Distance(H.Position, BoatPos);
		if (D < 0.5) continue;
		if (!Boats.ContainsByPredicate([&H](const TPair<double, FVector2D>& B) { return B.Value.Equals(H.Position, 0.01); })) Boats.Add({ D, H.Position });
	}
	Boats.Sort([](const TPair<double, FVector2D>& A, const TPair<double, FVector2D>& B) { return A.Key < B.Key; });
	const int32 Count = FMath::Min(Boats.Num(), Sailing::HullFlow::kLapBoats);
	for (int32 I = 0; I < Hulls.Num(); ++I)
	{
		for (int32 B = 0; B < Count; ++B)
		{
			if (Hulls[I].Position.Equals(Boats[B].Value, 0.01)) { OutLaps[I] = Sailing::HullFlow::LapFor(Hulls[I].Speed); break; }
		}
	}
}

void AWaterSurface::StopFineWake()
{
	if (bFineWakeOn && WaterMaterial)
	{
		// The main grid alone again (WakeBlend 1: WakeGridPrev unread).
		if (GpuWakeMap) WaterMaterial->SetTextureParameterValue(TEXT("WakeGridPrev"), GpuWakeMap);
		WaterMaterial->SetScalarParameterValue(TEXT("WakeBlend"), 1.f);
		WaterMaterial->SetVectorParameterValue(TEXT("HullPatch"), FLinearColor(0.f, 0.f, 0.f, 0.f));
	}
	if (HullPatch) HullPatch->SetVisibility(false);
	bFineWakeOn = false;
	bShipFineWake = false;
	bFineWakeReset = true;
}

void AWaterSurface::UpdateFineWake(float Dt, bool bMainReset, const TArray<FWakeGrid::FHull>& Hulls, const TArray<float>& Laps,
	const TArray<FWakeGrid::FKick>& Kicks)
{
	using namespace Sailing::HullFlow;
	// High and Ultra only (Bean, Nov 25: the finest bow detail there); never past half the main grid's cell (the frigate).
	const int32 N = bUltraDetail ? kFineCellsUltra : kFineCellsHigh;
	const bool bShip = LargeHullArg.Get() && WakePlayerLength >= FHullClipMap::FitMinLength;
	const float Cell = bShip ? ShipCellFor(N, WakePlanRadius)
		: FineCellFor(N, bUltraDetail ? kFineBaseUltra : kFineBaseHigh, WakePlayerLength);
	const bool bUseful = bShip ? ShipWorthIt(Cell, Wake.CellSize()) : FineWorthIt(Cell, Wake.CellSize());
	if (Tier < 2 || WakePlayerLength <= 0.f || !bUseful || !WaterMaterial)
	{
		StopFineWake();
		return;
	}
	if (FineWake.Size() != N || !FMath::IsNearlyEqual(FineWake.CellSize(), Cell, 1e-5f))
	{
		FineWake.Init(N, Cell);
		FineWake.FollowShare = kFineFollowShare;
		bFineWakeReset = true;
	}
	if (bShip != bShipFineWake) bFineWakeReset = true;
	bShipFineWake = bShip;
	const bool bReset = bFineWakeReset || !FineWakeMap || FineWakeN != N || !FMath::IsNearlyEqual(FineWakeCell, Cell, 1e-5f);
	if (bReset)
	{
		if (!FineWakeMap || int32(FineWakeMap->SizeX) != N)
		{
			UTextureRenderTarget2D* RT = NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient);
			RT->RenderTargetFormat = RTF_RGBA16f;
			RT->bCanCreateUAV = true;
			RT->bAutoGenerateMips = false;
			RT->Filter = TF_Bilinear;
			RT->AddressX = TA_Clamp;
			RT->AddressY = TA_Clamp;
			RT->SRGB = false;
			RT->ClearColor = FLinearColor(0.f, 0.f, 0.f, 1.f);
			RT->InitAutoFormat(N, N);
			RT->UpdateResourceImmediate(true);
			FineWakeMap = RT;
		}
		if (!FineWakeState) FineWakeState = MakeShared<FSailingWakeState, ESPMode::ThreadSafe>();
	}
	// M_WaterV4's fine mode: WakeGridPrev is the fine grid (the GPU wake never blends two steps, so the slot is free).
	if (bReset || bMainReset || !bFineWakeOn)
	{
		WaterMaterial->SetTextureParameterValue(TEXT("WakeGridPrev"), FineWakeMap);
		WaterMaterial->SetScalarParameterValue(TEXT("WakeBlend"), bShip ? 3.f : 2.f);
		if (bShip)
		{
			UE_LOG(LogSailing, Display, TEXT("Large hull water: %.2f m hull, %d cells at %.3f m, main %.3f m"),
				WakePlayerLength, N, Cell, Wake.CellSize());
		}
	}

	FSailingWakeInputs In;
	In.N = N;
	In.Cell = Cell;
	In.bReset = bReset;
	In.bBowFoam = BowWave2On();
	In.bFold = BowWave3On();
	In.bBubbles = true;
	if (Dt > 0.f || bReset)
	{
		const FIntPoint Move = FineWake.FollowCorner(BoatPos);
		In.Move = bReset ? FIntPoint(0, 0) : Move;
	}
	if (Dt > 0.f)
	{
		const int32 Count = FMath::Max(1, FMath::CeilToInt(Dt / FWakeGrid::kStepSeconds - 1e-3f));
		for (int32 I = 0; I < Count; ++I) In.Steps.Add(Dt / float(Count));
		FillGpuWakeStamp(FineWake, Hulls, Laps, In);
	}
	// The same blows and marks, white water only: the slick's channel holds bubbles here.
	for (const FWakeGrid::FKick& K : Kicks)
	{
		const FVector2D At = K.At - FineWake.Origin();
		In.KickA.Add(FVector4f(float(At.X), float(At.Y), K.Radius, K.Down));
		In.KickB.Add(FVector4f(K.Foam, 0.f, 0.f, 0.f));
	}

	const FVector2D O = FineWake.Origin();
	WaterMaterial->SetVectorParameterValue(TEXT("WakeGridRectPrev"), FLinearColor(float(O.X), float(O.Y), N * Cell, float(N)));
	FTextureRenderTargetResource* Res = FineWakeMap->GameThread_GetRenderTargetResource();
	ENQUEUE_RENDER_COMMAND(SailingFineWake)([State = FineWakeState, In = MoveTemp(In), Res](FRHICommandListImmediate& RHICmdList) mutable
	{
		In.Out = Res ? Res->GetRenderTargetTexture() : nullptr;
		SailingWakeRender(RHICmdList, *State, In);
	});
	FineWakeN = N;
	FineWakeCell = Cell;
	bFineWakeReset = false;
	bFineWakeOn = true;
	UpdateHullPatch();
}

void AWaterSurface::UpdateHullPatch()
{
	using namespace Sailing::HullFlow;
	const int32 MaxQuads = bShipFineWake ? (bUltraDetail ? kShipQuadsUltra : kShipQuadsHigh)
		: (bUltraDetail ? kPatchQuadsUltra : kPatchQuadsHigh);
	const float BaseSpacing = bUltraDetail ? kPatchSpacingUltra : kPatchSpacingHigh;
	const float Spacing = PatchSpacingFor(FineWakeN, FineWakeCell, MaxQuads, BaseSpacing);
	const int32 Quads = PatchQuadsFor(FineWakeN, FineWakeCell, MaxQuads, BaseSpacing);
	const bool bBuildPatch = !HullPatch || Quads != HullPatchQuads || !FMath::IsNearlyEqual(Spacing, HullPatchSpacing, 1e-4f);
	if (bBuildPatch)
	{
		if (HullPatch) HullPatch->DestroyComponent();
		// As a ring without a hole (BuildRings), centred on its pivot.
		TArray<FVector> Verts;
		TArray<int32> Tris;
		TArray<FVector> Normals;
		Verts.Reserve((Quads + 1) * (Quads + 1));
		for (int32 Y = 0; Y <= Quads; ++Y)
		{
			for (int32 X = 0; X <= Quads; ++X)
			{
				Verts.Add(FVector((X - Quads / 2) * Spacing, (Y - Quads / 2) * Spacing, 0.f) * CmPerMeter);
				Normals.Add(FVector::UpVector);
			}
		}
		Tris.Reserve(6 * Quads * Quads);
		for (int32 Y = 0; Y < Quads; ++Y)
		{
			for (int32 X = 0; X < Quads; ++X)
			{
				const int32 V0 = Y * (Quads + 1) + X, V1 = V0 + 1, V2 = V0 + Quads + 1, V3 = V2 + 1;
				Tris.Append({ V0, V2, V1, V1, V2, V3 });
			}
		}
		TArray<FProcMeshTangent> Tangents;
		Tangents.Init(FProcMeshTangent(FVector(1.0, 0.0, 0.0), false), Verts.Num());
		UProceduralMeshComponent* Patch = NewObject<UProceduralMeshComponent>(this, TEXT("WaterHullPatch"));
		Patch->SetupAttachment(RootComponent);
		Patch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Patch->SetCastShadow(false);
		Patch->bUseAsyncCooking = true;
		Patch->CreateMeshSection_LinearColor(0, Verts, Tris, Normals, {}, {}, Tangents, false);
		Patch->SetBoundsScale(1.5f);
		// M_WaterV4's HullPatch: -1 is the patch itself (never dropped); the rings carry their spacing.
		Patch->SetCustomPrimitiveDataFloat(0, -1.f);
		Patch->RegisterComponent();
		Patch->SetMaterial(0, WaterMaterial);
		HullPatch = Patch;
		HullPatchQuads = Quads;
		HullPatchSpacing = Spacing;
	}
	// On the fine grid's centre (it follows her within a few cells), snapped to two spacings so the vertices don't swim.
	const double Side = double(Quads) * Spacing;
	const FVector2D Centre = FineWake.Origin() + FVector2D(0.5 * FineWakeN * FineWakeCell, 0.5 * FineWakeN * FineWakeCell);
	const double Snap = 2.0 * Spacing;
	const double CX = FMath::GridSnap(Centre.X, Snap), CY = FMath::GridSnap(Centre.Y, Snap);
	const FVector W = SailingFrame::ToWorld(GetWorld(), CX, CY, 0.0);
	const FVector At(W.X, W.Y, GetActorLocation().Z);
	bHullPatchMoved = !bBuildPatch && HullPatch->IsVisible() && !HullPatch->GetComponentLocation().Equals(At, 0.01);
	// A recenter moves the mesh under a world-space surface, just like a ring.
	if (bHullPatchMoved && bWaterCameraSteady && (PatchSnapArg.Get() || bShipFineWake) && RingSnapMode() == 3)
	{
		HoldSnapSimulation(true);
		const IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("r.MotionVectorSimulation"));
		if (Var && Var->GetInt() != 0)
		{
			if (!bHullPatchFenceStarted)
			{
				HullPatchSnapFence.BeginFence();
				bHullPatchFenceStarted = true;
			}
			// Keep the mesh and its ring cutout together while the queued enable reaches the render thread.
			// On the next tick, recompute the target and recheck the camera guard before submitting a move.
			if (!HullPatchSnapFence.IsFenceComplete())
			{
				bHullPatchMoveDeferred = true;
				bHullPatchMoved = false;
				return;
			}
		}
		GiveWaterPreviousLocation(HullPatch, At);
		bHullPatchCompensated = true;
	}
	HullPatch->SetWorldLocation(At);
	if (HullPatch->GetMaterial(0) != WaterMaterial) HullPatch->SetMaterial(0, WaterMaterial);
	HullPatch->SetVisibility(true);
	if (WaterMaterial) WaterMaterial->SetVectorParameterValue(TEXT("HullPatch"), FLinearColor(float(CX - 0.5 * Side), float(CY - 0.5 * Side), float(Side), 1.f));
}

void AWaterSurface::PollGpuWakeReadback()
{
	if (!GpuWakeRead || !GpuWakeRead->bInFlight) return;
	FGpuWakeReadback& R = *GpuWakeRead;
	TArray<float> Pixels;
	bool bHas = false;
	{
		FScopeLock Lock(&R.Guard);
		bHas = R.bHasValue;
		if (bHas)
		{
			Pixels = MoveTemp(R.Pixels);
			R.bHasValue = false;
		}
	}
	if (!bHas)
	{
		ENQUEUE_RENDER_COMMAND(SailingGpuWakePoll)([Read = GpuWakeRead, Count = R.N * R.N](FRHICommandListImmediate&)
		{
			if (Count <= 0 || !Read->Readback->IsReady()) return;
			FScopeLock Lock(&Read->Guard);
			if (Read->bHasValue) return;
			if (const FVector4f* Px = static_cast<const FVector4f*>(Read->Readback->Lock(Count * sizeof(FVector4f))))
			{
				// State (height, velocity, foam, slick) to the upload's layout (height, foam, slick, fold).
				Read->Pixels.SetNumUninitialized(4 * Count);
				for (int32 I = 0; I < Count; ++I)
				{
					Read->Pixels[4 * I] = Px[I].X;
					Read->Pixels[4 * I + 1] = Px[I].Z;
					Read->Pixels[4 * I + 2] = Px[I].W;
					Read->Pixels[4 * I + 3] = 1.f;
				}
				Read->bHasValue = true;
			}
			Read->Readback->Unlock();
		});
		return;
	}
	R.bInFlight = false;
	if (Pixels.Num() != 4 * R.N * R.N) return;
	// As a CPU step that arrived: the foam grid's wake channel and the drawn wake for the bow curl.
	WakeFoamN = R.N;
	WakeFoamOrigin = R.Origin;
	WakeFoamCell = R.Cell;
	WakeFoamPixels = MakeShared<const TArray<float>, ESPMode::ThreadSafe>(MoveTemp(Pixels));
	WakeSlotFrames[0].Pixels = WakeFoamPixels;
	WakeSlotFrames[0].Origin = R.Origin;
	WakeSlotFrames[0].Cell = R.Cell;
	WakeSlotFrames[0].N = R.N;
	WakeDrawn.Older = WakeDrawn.Newer = 0;
	WakeDrawn.Blend = 1.f;
}

void AWaterSurface::GatherWakeHulls(TSharedPtr<TArray<FHullShape>, ESPMode::ThreadSafe>& Shapes, TArray<FWakeGrid::FHull>& Hulls)
{
	const FWaveField* Waves = GetWaves();
	const double T = GetSimTime();

	// docs/wake-diamond/ (Bean, Nov 28): the grid spans several of the player's boat lengths (the frigate's 55 m hull filled
	// High's 64 m and overran Medium's 38 m, and her waves wrapped round to draw her wake ahead of her bow). The player's
	// boat is the hull at BoatPos; a new length (a boat change) starts the grid afresh at the cell it needs. No step is
	// pending here, so the grid is the game thread's.
	// -SailingClassicWakeGrid: the tier's grid whatever the boat, as before (compares).
	static SailingArgs::FCachedFlag ClassicWakeGridArg(TEXT("SailingClassicWakeGrid"));
	{
		float PlayerLength = 0.f, Nearest = 5.f;
		WakePlanRadius = 0.f;
		for (TActorIterator<ASailboatPawn> It(GetWorld()); It; ++It)
		{
			if (It->bGhost) continue;
			const Vec3 O = It->GetBoatModel().OriginPosition();
			const float Dist = float(FVector2D::Distance(FVector2D(O.X, O.Y), BoatPos));
			if (Dist >= Nearest) continue;
			Nearest = Dist;
			PlayerLength = 0.f;
			WakePlanRadius = 0.f;
			for (const FHullShape& S : It->GetBoatModel().GetConfig().Hulls)
			{
				PlayerLength = FMath::Max(PlayerLength, float(S.BowX - S.SternX));
				if (LargeHullArg.Get())
				{
					WakePlanRadius = FMath::Max(WakePlanRadius, HullFlow::ShipRadius(S.BowX, S.SternX, S.CenterY, S.MaxHalfBeam));
				}
			}
		}
		// docs/gpu-water/ part 3: her length sizes the fine hull grid too.
		WakePlayerLength = PlayerLength;
		const float Cell = FWakeGrid::CellFor(Wake.Size(), WakeBaseCell, PlayerLength);
		if (!ClassicWakeGridArg.Get() && !FMath::IsNearlyEqual(Cell, Wake.CellSize(), 1e-4f)) Wake.Init(Wake.Size(), Cell);
	}
	const float Reach = 0.75f * Wake.Size() * Wake.CellSize();

	// Every hull in range: the player's and the AI sailboats (their physics hulls, heeled and heaved on the waves) and
	// the power vessels (a hull of their length and beam). Shapes are copied: the step runs on another thread.
	Shapes = MakeShared<TArray<FHullShape>, ESPMode::ThreadSafe>();
	Hulls.Reset();
	for (TActorIterator<ASailboatPawn> It(GetWorld()); It; ++It)
	{
		if (It->bGhost) continue;
		const FBoatModel& M = It->GetBoatModel();
		const Vec3 O = M.OriginPosition();
		if (FVector2D::Distance(FVector2D(O.X, O.Y), BoatPos) > Reach) continue;
		const FBoatTelemetry& Tm = M.GetTelemetry();
		const double Surface = Waves ? Waves->Height(O.X, O.Y, T) : 0.0;
		// docs/capsize-water/: far over or turned turtle, her draft comes from her whole attitude (the heel formula holds
		// only near upright, and turned turtle the heel reads near 0).
		const Quat& Q = M.GetState().Orientation;
		const bool bAttitude = CapsizeWaterOn() && Q.Tilt() > 40.0 * kDegToRad;
		const Vec3 Ax = Q.Rotate(Vec3(1.0, 0.0, 0.0)), Ay = Q.Rotate(Vec3(0.0, 1.0, 0.0)), Az = Q.Rotate(Vec3(0.0, 0.0, 1.0));
		// Bow wave 4 (docs/bow-wave-4/): her own limits by her waterline (the frigate's bone in her teeth) and the water
		// between a multihull's hulls (on her first hull only). Off: the old limits, no tunnel.
		const bool bFour = BowWave4On();
		const FWakeGrid::FLimits Limits = bFour && GBowWave4Limits != 0 ? FWakeGrid::LimitsFor(float(M.GetConfig().WaterlineLength)) : FWakeGrid::FLimits();
		float TX0 = 0.f, TX1 = 0.f, TY0 = 0.f, TY1 = 0.f;
		const bool bTunnel = bFour && FWakeGrid::TunnelFor(M.GetConfig().Hulls, TX0, TX1, TY0, TY1);
		bool bFirstHull = true;
		for (const FHullShape& S : M.GetConfig().Hulls)
		{
			FWakeGrid::FHull H;
			H.Position = FVector2D(O.X, O.Y);
			H.Heading = float(Tm.Heading);
			H.Heel = float(Tm.Heel);
			H.Sink = float(Surface - O.Z);
			H.CanoeDepth = float(M.HullDepth());
			H.Speed = float(Tm.SpeedThroughWater);
			H.bAttitude = bAttitude;
			H.AxisX = FVector3f(float(Ax.X), float(Ax.Y), float(Ax.Z));
			H.AxisY = FVector3f(float(Ay.X), float(Ay.Y), float(Ay.Z));
			H.AxisZ = FVector3f(float(Az.X), float(Az.Y), float(Az.Z));
			H.MaxDepth = Limits.MaxDepth;
			H.MaxHeight = Limits.MaxHeight;
			H.BowFoamFroude = Limits.BowFoamFroude;
			if (bTunnel && bFirstHull)
			{
				H.TunnelX0 = TX0; H.TunnelX1 = TX1; H.TunnelY0 = TY0; H.TunnelY1 = TY1;
			}
			bFirstHull = false;
			Shapes->Add(S);
			Hulls.Add(H);
		}
	}
	for (TActorIterator<ATrafficManager> It(GetWorld()); It; ++It)
	{
		for (const FTrafficVessel& V : It->GetSim().GetVessels())
		{
			if (V.IsSail() || FVector2D::Distance(FVector2D(V.Power.X, V.Power.Y), BoatPos) > Reach + 0.5f * float(V.Length())) continue;
			FHullShape S;
			const double L = V.Length(), B = V.Beam();
			S.BowX = 0.5 * L;
			S.SternX = -0.5 * L;
			S.WaterlineMidX = 0.0;
			S.WaterlineHalfLength = 0.47 * L;
			S.MaxHalfBeam = 0.5 * B;
			S.MaxBeamX = -0.1 * L;
			S.AftLength = 0.4 * L;
			S.TransomBeamLoss = 0.1 * B;
			S.BilgePower = 3.0;
			FWakeGrid::FHull H;
			H.Position = FVector2D(V.Power.X, V.Power.Y);
			H.Heading = float(V.Power.Heading);
			H.CanoeDepth = float(0.6 * V.Draft());
			H.Speed = float(V.Power.Speed);
			Shapes->Add(S);
			Hulls.Add(H);
		}
	}
	for (int32 I = 0; I < Hulls.Num(); ++I) Hulls[I].Shape = &(*Shapes)[I];
}

void AWaterSurface::ApplyWakeSwitches(FWakeGrid& Grid)
{
	Grid.bBowFoam = BowWave2On();
	Grid.bFold = BowWave3On();
	Grid.bTunnelFoam = BowWave4On();
	static SailingArgs::FCachedFlag ClassicWakeFoamArg(TEXT("SailingClassicWakeFoam"));
	Grid.bFoamSpread = !ClassicWakeFoamArg.Get();
	static SailingArgs::FCachedFlag ClassicFoamContactArg(TEXT("SailingClassicFoamContact"));
	Grid.bFoamHullContact = !ClassicFoamContactArg.Get();
	// docs/frigate-teeth/: -SailingClassicWakePush is the wake as before; -SailingNoWakeFill keeps the fitted push and
	// draws her depression under her as before (which of the two changed a still).
	static SailingArgs::FCachedFlag NoWakeFillArg(TEXT("SailingNoWakeFill"));
	Grid.bFitPush = WakeFitOn();
	Grid.bFillFitted = Grid.bFitPush && !NoWakeFillArg.Get();
	// -SailingWakeFitHead=<0.3..1.2 m>: the head a deep hull's push is scaled to (FWakeGrid::kFitHead, 0.45), for stills
	// that compare how tall a ship's own waves should stand.
	static SailingArgs::FOnce FitHeadParsed;
	static float FitHeadArg = FWakeGrid::kFitHead;
	if (FitHeadParsed.Take())
	{
		FitHeadArg = FWakeGrid::kFitHead;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingWakeFitHead="), FitHeadArg);
		FitHeadArg = FMath::Clamp(FitHeadArg, 0.3f, 1.2f);
	}
	Grid.FitHead = FitHeadArg;
}

void AWaterSurface::FillGpuWakeStamp(FWakeGrid& Grid, const TArray<FWakeGrid::FHull>& Hulls, const TArray<float>& Laps, FSailingWakeInputs& In)
{
	// docs/gpu-water/: the same switches as the CPU step (frigate teeth's fitted push, fill and lane; bow waves 2-4).
	ApplyWakeSwitches(Grid);
	In.bBowFoam = Grid.bBowFoam;
	In.bFold = Grid.bFold;
	In.bFillFitted = Grid.bFillFitted;
	In.StateLimit = Grid.StateLimit();
	In.LaneLife = Grid.LaneLifeFor(Hulls);
	FWakeGrid::FGpuStamp Stamp;
	Grid.GpuStamp(Hulls, Stamp);
	In.StampCells.Reserve(Stamp.Cells.Num());
	for (int32 I = 0; I < Stamp.Cells.Num(); ++I) In.StampCells.Add(uint32(Stamp.Cells[I]));
	In.StampValues = MoveTemp(Stamp.Values);
	for (int32 I = 0; I < Hulls.Num(); ++I)
	{
		FVector4f Place, Terms;
		if (!Grid.GpuHullTerms(Hulls[I], Place, Terms)) continue;
		Terms.Z = Laps.IsValidIndex(I) ? Laps[I] : 0.f;
		In.HullPlace.Add(Place);
		In.HullTerms.Add(Terms);
	}
}

void AWaterSurface::UpdateWakeGrid(float DeltaSeconds)
{
	if (!Wake.IsValid() || WakeGridMaps.Num() != FWakeBlendClock::kSlots || !WaterMaterial) return;
	// docs/gpu-water/ part 2: the GPU steps the wake at the frame's own time.
	if (bGpuWake)
	{
		UpdateGpuWake(DeltaSeconds);
		return;
	}
	WakeDtPending += DeltaSeconds;
	// The grid steps on a worker (two FFTs of up to 256^2 a step); the game thread only gathers the hulls and uploads
	// the last finished step, a frame behind. docs/wake-blend/: into the ring's slot for its step (a new step into the
	// oldest; a frame with no new step over the newest again), then the water blends two steps on the render clock.
	if (bWakePending && PendingWake.IsReady())
	{
		FWakeFrame Done = PendingWake.Consume();
		bWakePending = false;
		const int32 Slot = WakeClock.Arrive(double(Done.Steps) * double(FWakeGrid::kStepSeconds));
		UploadHalfs(WakeGridMaps[Slot], Done.Pixels, Done.N, Done.N, 4);
		WakeSlotRect[Slot] = FLinearColor(float(Done.Origin.X), float(Done.Origin.Y), Done.N * Done.Cell, float(Done.N));
		// W4: keep its foam channel for the foam grid (the newest step: unchanged).
		WakeFoamN = Done.N;
		WakeFoamOrigin = Done.Origin;
		WakeFoamCell = Done.Cell;
		WakeFoamPixels = MakeShared<const TArray<float>, ESPMode::ThreadSafe>(MoveTemp(Done.Pixels));
		WakeSlotFrames[Slot].Pixels = WakeFoamPixels;
		WakeSlotFrames[Slot].Origin = Done.Origin;
		WakeSlotFrames[Slot].Cell = Done.Cell;
		WakeSlotFrames[Slot].N = Done.N;
	}
	ApplyWakeBlend(DeltaSeconds);
	if (bWakePending) return;

	TSharedPtr<TArray<FHullShape>, ESPMode::ThreadSafe> Shapes;
	TArray<FWakeGrid::FHull> Hulls;
	GatherWakeHulls(Shapes, Hulls);

	FWakeGrid* Grid = &Wake;
	ApplyWakeSwitches(*Grid);
	const FVector2D Centre = BoatPos;
	const float Dt = WakeDtPending;
	WakeDtPending = 0.f;
	// docs/capsize-water/: the blows and marks since the last step (UpdateCapsizeWater, the splash's drops landing).
	TArray<FWakeGrid::FKick> Kicks = MoveTemp(PendingKicks);
	PendingKicks.Reset();
	PendingWake = Async(EAsyncExecution::ThreadPool, [Grid, Shapes, Hulls, Centre, Dt, Kicks]()
	{
		Grid->Follow(Centre);
		Grid->Step(Dt, Hulls, Kicks);
		FWakeFrame Out;
		Out.N = Grid->Size();
		Out.Cell = Grid->CellSize();
		Out.Origin = Grid->Origin();
		Out.Steps = Grid->StepCount();
		const TArray<float>& F = Grid->Foam();
		const TArray<float>& Sl = Grid->Slick();
		const TArray<float>& Fo = Grid->Fold();
		// RGBA: height, foam, the wake's smooth lane (docs/wake-slick/), the fold (bow wave 3: how her waves bunch into crests).
		Out.Pixels.SetNumUninitialized(Out.N * Out.N * 4);
		for (int32 I = 0; I < Out.N * Out.N; ++I)
		{
			Out.Pixels[4 * I] = Grid->DrawnHeight(I);
			Out.Pixels[4 * I + 1] = F[I];
			Out.Pixels[4 * I + 2] = Sl[I];
			Out.Pixels[4 * I + 3] = Fo[I];
		}
		return Out;
	});
	bWakePending = true;
}

FLinearColor AWaterSurface::FarCapsParams(bool bClassic, double MeanPeriodS, double WindMs, float StormStrength, float WhitecapScale)
{
	// The peak period from the mean (Tm01 is about 0.83 Tp for a JONSWAP sea); deep-water wavelength and group speed.
	const double Tp = FMath::Clamp(1.2 * MeanPeriodS, 1.5, 16.0);
	const double G = 9.81;
	const double Wavelength = G * Tp * Tp / (2.0 * UE_DOUBLE_PI);
	const double GroupSpeed = G * Tp / (4.0 * UE_DOUBLE_PI);
	// A real cap's size: W8's by the wind (FWaveDetail::CapBlurMeters, held from 20 kn up), bigger in a blow (the storm
	// look's strength, 18 to 26 kn) and on a long fetch (the body's whitecap share: lake 0.4, Gulf 1).
	const double Ref = FWaveDetail::CapBlurMeters(20.0 * kKnot);
	const double ByWind = Ref > 0.0 ? FWaveDetail::CapBlurMeters(FMath::Max(WindMs, 0.0)) / Ref : 1.0;
	const double BySea = FMath::Lerp(0.85, 1.25, FMath::Clamp((double(WhitecapScale) - 0.4) / 0.6, 0.0, 1.0));
	const double Size = FMath::Clamp(ByWind * (1.0 + 0.6 * FMath::Clamp(double(StormStrength), 0.0, 1.0)) * BySea, 0.4, 2.2);
	return FLinearColor(bClassic ? 0.f : 1.f, float(Wavelength), float(GroupSpeed), float(Size));
}

void AWaterSurface::ApplyWakeBlend(float Dt)
{
	// docs/wake-blend/ (Dec 4 2026): the grid's steps are 1/30 s apart and the water drew the newest as it came, so at
	// 45-60 fps her wake moved on some frames and held on others. The clock (FWakeBlendClock) runs about a step behind
	// the newest and the water blends the two steps around it, so the wake moves every frame by that frame's length.
	// -SailingClassicWakeBlend draws the newest alone, as before (side-by-side recordings, the Dec 9-10 sweep).
	static SailingArgs::FCachedFlag ClassicWakeBlendArg(TEXT("SailingClassicWakeBlend"));
	FWakeBlendClock::FPick Pick = WakeClock.Advance(Dt);
	if (WakeClock.NewestSlot() < 0) return;
	if (ClassicWakeBlendArg.Get())
	{
		Pick.Older = Pick.Newer = WakeClock.NewestSlot();
		Pick.Blend = 1.f;
	}
	if (Pick.Older != WakeBoundOlder)
	{
		WaterMaterial->SetTextureParameterValue(TEXT("WakeGridPrev"), WakeGridMaps[Pick.Older]);
		WakeBoundOlder = Pick.Older;
	}
	if (Pick.Newer != WakeBoundNewer)
	{
		WaterMaterial->SetTextureParameterValue(TEXT("WakeGrid"), WakeGridMaps[Pick.Newer]);
		WakeBoundNewer = Pick.Newer;
	}
	WaterMaterial->SetVectorParameterValue(TEXT("WakeGridRectPrev"), WakeSlotRect[Pick.Older]);
	WaterMaterial->SetVectorParameterValue(TEXT("WakeGridRect"), WakeSlotRect[Pick.Newer]);
	WaterMaterial->SetScalarParameterValue(TEXT("WakeBlend"), FMath::Clamp(Pick.Blend, 0.f, 1.f));
	WakeDrawn.Older = Pick.Older;
	WakeDrawn.Newer = Pick.Newer;
	WakeDrawn.Blend = FMath::Clamp(Pick.Blend, 0.f, 1.f);
}

void AWaterSurface::BuildShoreDepth(const FLakeData& Lake, const Sailing::FLakeTerrain& Terrain, const FVector2D& Origin, int32 Res, float CellM,
	TArray<float>& OutDepth, TArray<float>* Contacts)
{
	// Reconstruct the Bimini beach from the same 10 m grid as the visible mesh.
	// Filter once per terrain node, not at every 1 m wave texel.
	TArray<double> Beach;
	FVector2D Corner = FVector2D::ZeroVector;
	constexpr double Pitch = 10;
	const int BeachSide = FMath::CeilToInt(Res * CellM / Pitch) + 2;
	if (Lake.FileName == TEXT("MiamiBimini") && Terrain.GetTiles()
		&& Origin.Y > Lake.Anchor.ToMap({25.727, -79.298}).East - 6000)
	{
		const FVector2D Grid(Terrain.GetTiles()->GetOriginX(), Terrain.GetTiles()->GetOriginY());
		Corner = Grid + FVector2D(FMath::FloorToDouble((Origin.X - Grid.X) / Pitch), FMath::FloorToDouble((Origin.Y - Grid.Y) / Pitch)) * Pitch;
		auto H = [&](int R, int C) { return Terrain.HeightAt(Corner.X + R * Pitch, Corner.Y + C * Pitch); };
		Beach.SetNumUninitialized(BeachSide * BeachSide);
		for (int R = 0; R < BeachSide; ++R)
			for (int C = 0; C < BeachSide; ++C)
				Beach[R * BeachSide + C] = BiminiScenery::BeachHeight(H, R, C, Terrain.GetLevelBelowPool());
	}
	OutDepth.SetNumUninitialized(Res * Res);
	// docs/frame-pacing/: built on a worker and only polled, so at background priority (frame work goes first).
	ParallelFor(Res, [&](int32 R)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_ShoreDepthRows);
		for (int32 C = 0; C < Res; ++C)
		{
			const double X = Origin.X + (R + 0.5) * CellM, Y = Origin.Y + (C + 0.5) * CellM;
			if (Beach.IsEmpty())
			{
				OutDepth[R * Res + C] = float(Terrain.DepthAt(X, Y));
				continue;
			}
			const double U = (X - Corner.X) / Pitch, V = (Y - Corner.Y) / Pitch;
			const int I = int(U) * BeachSide + int(V);
			const double A = FMath::Lerp(Beach[I], Beach[I + 1], V - int(V));
			const double B = FMath::Lerp(Beach[I + BeachSide], Beach[I + BeachSide + 1], V - int(V));
			OutDepth[R * Res + C] = float(FMath::Max(0., -FMath::Lerp(A, B, U - int(U))));
		}
	}, EParallelForFlags::BackgroundPriority);
	// Keep real depth separate from artificial shoaling under structures.
	auto VisitCells = [&](FVector2D Lo, FVector2D Hi, double Reach, TFunctionRef<void(int32, const FVector2D&)> Visit)
	{
		Lo -= FVector2D(Reach, Reach);
		Hi += FVector2D(Reach, Reach);
		const int32 R0 = FMath::Max(0, FMath::FloorToInt((Lo.X - Origin.X) / CellM)), R1 = FMath::Min(Res - 1, FMath::CeilToInt((Hi.X - Origin.X) / CellM));
		const int32 C0 = FMath::Max(0, FMath::FloorToInt((Lo.Y - Origin.Y) / CellM)), C1 = FMath::Min(Res - 1, FMath::CeilToInt((Hi.Y - Origin.Y) / CellM));
		for (int32 R = R0; R <= R1; ++R)
		{
			for (int32 C = C0; C <= C1; ++C)
			{
				Visit(R * Res + C, FVector2D(Origin.X + (R + 0.5) * CellM, Origin.Y + (C + 0.5) * CellM));
			}
		}
	};
	if (Contacts)
	{
		Contacts->SetNumZeroed(Res * Res * 4);
		for (int32 I = 0; I < OutDepth.Num(); ++I)
			(*Contacts)[4*I] = FMath::Clamp(OutDepth[I], 0.f, 16.f);
		Lake.Marina.ForEachObstacleLine([&](const TArray<FVector2D>& Points, const FString& Kind, float Radius)
		{
			if (Kind == TEXT("ramp")) return;
			const int32 Channel = Kind == TEXT("breakwater") ? 2 : Kind == TEXT("boat") ? 3 : 1;
			const float Reach = Channel == 2 ? 3.2f : Channel == 3 ? 1.6f : 2.6f;
			for (int32 J = 1; J < Points.Num(); ++J)
			{
				const FVector2D A = Points[J-1], B = Points[J];
				if (A.Equals(B)) continue;
				FBox2D Box(ForceInit);
				Box += A;
				Box += B;
				VisitCells(Box.Min, Box.Max, Radius + Reach, [&](int32 I, const FVector2D& P)
				{
					const float Gap = float(FVector2D::Distance(P, FMath::ClosestPointOnSegment2D(P,A,B))) - Radius;
					float& Weight = (*Contacts)[4*I + Channel];
					Weight = FMath::Max(Weight, 1.f - FMath::SmoothStep(0.f, Reach, Gap));
				});
			}
		});
	}
	auto Stamp = [&](FVector2D Lo, FVector2D Hi, double Reach, TFunctionRef<float(const FVector2D&)> Depth)
	{
		VisitCells(Lo, Hi, Reach, [&](int32 I, const FVector2D& P)
		{
			OutDepth[I] = FMath::Min(OutDepth[I], Depth(P));
		});
	};
	// A launch ramp's dry part is an obstacle (FMarina::ForEachObstacleLine) but its slab runs on under the water: the
	// ramp is stamped as the slab below, not as a structure standing in the water (its capsule's round end lay 2.65 m
	// past the waterline, over the slab, as a disc of lapping foam).
	const TArray<FMarinaRamp>& Ramps = Lake.Marina.Ramps;
	auto IsRamp = [&Ramps](const Sailing::FObstacleSegment& S)
	{
		for (const FMarinaRamp& Ramp : Ramps)
		{
			const FVector2D Head = 0.5 * (Ramp.In + Ramp.Out), Wet = Head + Ramp.Dir * Ramp.DryLength();
			if (FVector2D::Distance(FVector2D(S.AX, S.AY), Head) < 0.01 && FVector2D::Distance(FVector2D(S.BX, S.BY), Wet) < 0.01) return true;
		}
		return false;
	};
	// Docks, piers and breakwaters standing in the water: the waves lap against them too. Out to ShoreReachM past the
	// radius the stamp is 2 m deep, where the shading stops reading the depth (shoal), so it meets the terrain's
	// without a step. (It stopped 2 m past the segment's ends: inside the ramp's 2.65 m half width, a hard-edged square.)
	for (const Sailing::FObstacleSegment& S : Lake.Obstacles)
	{
		if (S.Bottom > 0.0) continue; // bridge decks overhead
		if (IsRamp(S)) continue;
		const FVector2D A(S.AX, S.AY), B(S.BX, S.BY);
		const FVector2D AB = B - A;
		const double Len2 = AB.SizeSquared();
		Stamp(FVector2D(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y)), FVector2D(FMath::Max(A.X, B.X), FMath::Max(A.Y, B.Y)), S.Radius + ShoreReachM,
			[&](const FVector2D& P)
			{
				const double T = Len2 > 1e-6 ? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / Len2, 0.0, 1.0) : 0.0;
				const float Gap = float(FMath::Max(0.0, FVector2D::Distance(P, A + AB * T) - S.Radius));
				return 0.05f + 0.6f * Gap;
			});
	}
	// The ramps: the water over the slab (0.05 m where it stands out of the water, so the waves lap up it at the
	// waterline), and beside and past it the slab's own depth there plus 0.6 m a metre out, as for a dock.
	for (const FMarinaRamp& Ramp : Ramps)
	{
		const FVector2D Head = 0.5 * (Ramp.In + Ramp.Out), Side(-Ramp.Dir.Y, Ramp.Dir.X);
		const FVector2D Corners[] = { Ramp.In, Ramp.Out, Ramp.In + Ramp.Dir * Ramp.Length, Ramp.Out + Ramp.Dir * Ramp.Length };
		FBox2D Box(ForceInit);
		for (const FVector2D& K : Corners) Box += K;
		Stamp(Box.Min, Box.Max, ShoreReachM, [&](const FVector2D& P)
		{
			const double T = FVector2D::DotProduct(P - Head, Ramp.Dir), Across = FMath::Abs(FVector2D::DotProduct(P - Head, Side));
			const double Z = Ramp.ZAt(T);
			const double Gap = FVector2D(FMath::Max(0.0, Across - 0.5 * FMarinaRamp::Width), FMath::Max(0.0, -T) + FMath::Max(0.0, T - Ramp.Length)).Size();
			return float(FMath::Max(0.05, -Z) + 0.6 * Gap);
		});
	}
}

void AWaterSurface::BuildShoreField(const TArray<float>& Depth, int32 Res, float CellM, TArray<float>& OutPixels)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_ShoreField);
	const std::vector<float> D(Depth.GetData(), Depth.GetData() + Depth.Num());
	std::vector<float> Time, DirRow, DirCol;
	Sailing::FShoreTravel::Build(D, Res, CellM, Time, DirRow, DirCol);
	OutPixels.SetNumUninitialized(Res * Res * 4);
	for (int32 I = 0; I < Res * Res; ++I)
	{
		OutPixels[4 * I] = Depth[I];
		OutPixels[4 * I + 1] = Time[I];
		OutPixels[4 * I + 2] = DirRow[I];
		OutPixels[4 * I + 3] = DirCol[I];
	}
}

void AWaterSurface::UpdateShoreMap()
{
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM || !GM->GetLake().IsLoaded() || !WaterMaterial) return;
	if (bShorePending)
	{
		if (!PendingShore.IsReady()) return;
		const FShoreFrame& Done = PendingShore.Get();
		bShorePending = false;
		// docs/shore-wash/: four floats a cell (depth, seconds to the waterline, the way the wave travels); 4 MB, uploaded
		// only when the map is rebuilt.
		if (!ShoreMap) ShoreMap = MakeFloatMap(kShoreRes, kShoreRes, PF_A32B32G32R32F, false);
		UploadFloats(ShoreMap, Done.Pixels, kShoreRes, kShoreRes, 4);
		if (!Done.Contacts.IsEmpty())
		{
			if (!ShoreContacts) ShoreContacts = MakeFloatMap(kShoreRes, kShoreRes, PF_FloatRGBA, false);
			UploadHalfs(ShoreContacts, Done.Contacts, kShoreRes, kShoreRes, 4);
			WaterMaterial->SetTextureParameterValue(TEXT("ShoreContacts"), ShoreContacts);
		}
		WaterMaterial->SetTextureParameterValue(TEXT("ShoreMap"), ShoreMap);
		WaterMaterial->SetVectorParameterValue(TEXT("ShoreRect"), FLinearColor(float(Done.Origin.X), float(Done.Origin.Y), kShoreRes * kShoreCellM, USailingSettings::Get()->World == 5 ? 2.f : 1.f));
		bShoreValid = true;
		ShoreOrigin = Done.Origin;
		ShoreLevel = Done.Level;
		return;
	}
	// Rebuilt when the boat is a quarter of the map from its centre, or the water has risen or fallen (the tide).
	const FLakeData* Lake = &GM->GetLake();
	const double Level = Lake->Terrain.GetLevelBelowPool();
	const float Half = 0.5f * kShoreRes * kShoreCellM;
	const FVector2D Centre = ShoreOrigin + FVector2D(Half, Half);
	if (bShoreValid && FMath::Abs(BoatPos.X - Centre.X) < 0.25f * Half * 2.f && FMath::Abs(BoatPos.Y - Centre.Y) < 0.25f * Half * 2.f
		&& FMath::Abs(Level - ShoreLevel) < 0.05)
	{
		return;
	}
	const FVector2D Origin(FMath::GridSnap(BoatPos.X - Half, 16.f), FMath::GridSnap(BoatPos.Y - Half, 16.f));
	// World streaming: a copy of the terrain (it shares the heights): the tiles may be swapped while the worker reads.
	PendingShore = Async(EAsyncExecution::ThreadPool, [Lake, Terrain = Lake->Terrain, Origin, Level]()
	{
		// Reads only data the game thread doesn't change while sailing (the tide moves the level, read once here).
		FShoreFrame Out;
		Out.Origin = Origin;
		Out.Level = Level;
		TArray<float> Depth;
		BuildShoreDepth(*Lake, Terrain, Origin, kShoreRes, kShoreCellM, Depth,
			Lake->ShoreResponse == FLinearColor::Transparent ? nullptr : &Out.Contacts);
		BuildShoreField(Depth, kShoreRes, kShoreCellM, Out.Pixels);
		return Out;
	});
	bShorePending = true;
}

void AWaterSurface::UpdateFarCaps(float DeltaSeconds)
{
	// docs/far-cap-sprites/: High and Ultra (Medium keeps M_WaterV4's flecks alone). -SailingNoFarCaps compares.
	static SailingArgs::FCachedFlag NoFarCapsArg(TEXT("SailingNoFarCaps"));
	const bool bOn = Tier >= 2 && FarCapMaterial && DropletMesh && WaterMaterial && !NoFarCapsArg.Get();
	if (bOn != bFarCaps)
	{
		bFarCaps = bOn;
		if (WaterMaterial) WaterMaterial->SetScalarParameterValue(TEXT("FarCapSprites"), bOn ? 1.f : 0.f);
		if (!bOn)
		{
			for (TPair<FIntPoint, FFarCapTile>& T : FarCapTiles) if (T.Value.Mesh) T.Value.Mesh->DestroyComponent();
			FarCapTiles.Reset();
			FarCapKeep.Reset();
		}
	}
	if (!bOn) return;
	const FWaveField* Waves = GetWaves();
	const FWindField* Wind = GetWind();
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!Waves || !Wind) return;
	APlayerCameraManager* CamMgr = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FVector CamW = CamMgr ? CamMgr->GetCameraLocation() : GetActorLocation();
	// Planned every half second, and at once when the view turns (only the tiles in view are held).
	const float Yaw = CamMgr ? float(CamMgr->GetCameraRotation().Yaw) : 0.f;
	FarCapTimer -= DeltaSeconds;
	if (FarCapTimer > 0.f && FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, FarCapYaw)) < 8.f) return;
	FarCapTimer = 0.5f;
	FarCapYaw = Yaw;
	const FVector2D Cam = SailingFrame::ToMap(GetWorld(), CamW);
	const double CamH = (CamW.Z - SailingFrame::MapAnchor(GetWorld()).Z) / CmPerMeter;
	const double T = GetSimTime();
	const double Scale = WhitecapScaleHere(), Onset = WhitecapOnset(float(Waves->GetParams().WindSpeedKnots));
	// Blow sea (docs/blow-sea/): the tiles read the air's wind from the wind maps; the sea is built in a stronger one, so
	// their cover is scaled by the same ratio as the near water's cap target (UpdateDetail's MeanMs).
	const double Air = Waves->GetParams().AirWindKnots();
	const double Blow = Air > 0.1 ? Waves->GetParams().WindSpeedKnots / Air : 1.0;
	const Sailing::FLakeTerrain* Terrain = GM && GM->GetLake().IsLoaded() ? &GM->GetLake().Terrain : nullptr;
	const double WaterZ = Terrain ? -Terrain->GetLevelBelowPool() : 0.0;
	constexpr double Near = 300.0, Far = 1250.0;
	const double TileM = FarCapTileM, Area = TileM * TileM;
	const int32 Reach = FMath::CeilToInt(Far / TileM) + 1;
	const FIntPoint Here(FMath::FloorToInt(Cam.X / TileM), FMath::FloorToInt(Cam.Y / TileM));
	// The view's cone on the map (map +X north, +Y east; Unreal's yaw is the same bearing): a tile is wanted when it
	// reaches inside the half field of view plus 25 deg, and kept until it is 40 deg out (no churn at the edge).
	const double HalfFov = 0.5 * (CamMgr ? CamMgr->GetFOVAngle() : 90.0);
	const FVector2D Fwd = SailingFrame::ToMap(GetWorld(), CamW + FRotator(0.0, Yaw, 0.0).Vector() * 100.0) - Cam;
	const double Bearing = FMath::RadiansToDegrees(FMath::Atan2(Fwd.Y, Fwd.X));
	struct FPlan { FIntPoint Key; double Cover, CX, CY; int32 Slots; float Prob = 0.f; int32 Need = 0; double Dist = 0.0; };
	TArray<FPlan> Plans;
	TSet<FIntPoint> Want;
	int32 Total = 0;
	for (int32 I = -Reach; I <= Reach; ++I)
	{
		for (int32 J = -Reach; J <= Reach; ++J)
		{
			const FIntPoint Key(Here.X + I, Here.Y + J);
			const double X0 = Key.X * TileM, Y0 = Key.Y * TileM;
			const double NX = FMath::Clamp(Cam.X, X0, X0 + TileM) - Cam.X, NY = FMath::Clamp(Cam.Y, Y0, Y0 + TileM) - Cam.Y;
			const double FX = FMath::Max(FMath::Abs(X0 - Cam.X), FMath::Abs(X0 + TileM - Cam.X)), FY = FMath::Max(FMath::Abs(Y0 - Cam.Y), FMath::Abs(Y0 + TileM - Cam.Y));
			const double DNear = FMath::Sqrt(NX * NX + NY * NY), DFar = FMath::Sqrt(FX * FX + FY * FY);
			// (Only where the sprites can have a share: in the ring, and with the view low enough over its far side.)
			if (DNear > Far || DFar < Near || CamH > 0.14 * DFar) continue;
			double Lo = 180.0, Hi = -180.0;
			for (int32 K = 0; K < 4; ++K)
			{
				const double A = FMath::FindDeltaAngleDegrees(Bearing, FMath::RadiansToDegrees(FMath::Atan2(Y0 + (K & 1) * TileM - Cam.Y, X0 + (K >> 1) * TileM - Cam.X)));
				Lo = FMath::Min(Lo, A); Hi = FMath::Max(Hi, A);
			}
			const double Edge = HalfFov + (FarCapTiles.Contains(Key) ? 40.0 : 25.0);
			if ((Hi - Lo) < 180.0 && (Lo > Edge || Hi < -Edge)) continue;
			const double CX = X0 + 0.5 * TileM, CY = Y0 + 0.5 * TileM;
			double From = 0.0, Factor = 1.0;
			Wind->ReadableAt(CX, CY, T, From, Factor);
			FPlan P{Key, FarCapCover(Wind->MeanSurfaceRoughnessAt(CX, CY, T) * 8.0 * Factor * Blow, Scale, Onset), CX, CY, 0};
			float Prob0 = 0.f;
			FarCapTilePlan(P.Cover, Area, P.Slots, Prob0);
			Total += P.Slots;
			Plans.Add(P);
			Want.Add(Key);
		}
	}
	// Over the budget (a storm), fewer and bigger caps: the same foam. Stepped by quarters, with hysteresis and a hold
	// (FarCapSizeStepNext): a step sends every tile in view to a rebuild, and a storm's cover wandering across a quarter
	// rebuilt about 30 tiles in one frame (28-37 ms of game thread on the PC's 4K storm traces).
	const double Now = GetWorld()->GetTimeSeconds();
	{
		const double Next = FarCapSizeStepNext(FarCapSizeStep, Total, Now - FarCapStepChanged);
		if (Next != FarCapSizeStep) { FarCapSizeStep = Next; FarCapStepChanged = Now; }
	}
	const double SizeStep = FarCapSizeStep;
	const double CapArea = FarCapArea * SizeStep;
	// Builds are spread over frames: missing tiles first (nearest first), then tiles whose cover outgrew their slots, then
	// tiles still at an old size step (they keep drawing their own size, with the same cover, until their turn). A replan
	// builds until FarCapBuildBudgetMs is spent (at least one tile) and plans again next frame while any wait.
	for (FPlan& P : Plans)
	{
		FarCapTilePlan(P.Cover, Area, P.Slots, P.Prob, CapArea);
		const FFarCapTile* Tile = FarCapTiles.Find(P.Key);
		// Outgrown only when its slots can no longer carry the cover even all live (probability past 1), at the tile's own
		// size. (Comparing against a fresh plan, whose slots carry 30% headroom, rebuilt a tile at every rise of the cover:
		// on the PC's storm traces a build nearly every replan on main, and every frame once replans ran back to back.)
		const bool bOutgrown = Tile && FarCapTileOutgrown(P.Cover, Area, FarCapArea * Tile->Size, Tile->Slots);
		P.Need = !Tile ? 1 : bOutgrown ? 2 : Tile->Size != SizeStep ? 3 : 0;
		P.Dist = FMath::Square(P.CX - Cam.X) + FMath::Square(P.CY - Cam.Y);
	}
	TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_FarCapBuild);   // (to the end: the sort, builds, slot count and tile drops; before it, the plan)
	Plans.Sort([](const FPlan& A, const FPlan& B) { return A.Need != B.Need ? (A.Need == 0 ? false : B.Need == 0 ? true : A.Need < B.Need) : A.Dist < B.Dist; });
	const double BuildStart = FPlatformTime::Seconds();
	int32 Built = 0;
	bool bWaiting = false;
	for (FPlan& P : Plans)
	{
		{
			const FIntPoint Key = P.Key;
			const double X0 = Key.X * TileM, Y0 = Key.Y * TileM, CX = P.CX, CY = P.CY, Cover = P.Cover;
			const int32 Slots = P.Slots;
			FFarCapTile* Tile = FarCapTiles.Find(Key);
			// Rebuilt only when the cover needs more slots than it holds (or the caps' size steps). Not shrunk in place: the
			// slots past the new count would vanish mid-life; a tile is dropped when it leaves the view or the ring instead.
			bool bRebuild = P.Need != 0;
			if (bRebuild && Built > 0 && (FPlatformTime::Seconds() - BuildStart) * 1000.0 > FarCapBuildBudgetMs)
			{
				bRebuild = false;
				bWaiting = true;
				if (!Tile) continue;   // not built yet: next frame
			}
			if (bRebuild) ++Built;
			// The probability in effect before (a cap's life is decided at its start, M_FarCap's ProbA and ProbB), and the
			// slots that already stood (the rest stay dark until their next life).
			const float ProbBefore = Tile ? Tile->Prob : -1.f;
			const int32 SlotsBefore = Tile && Tile->Size == SizeStep ? Tile->Slots : 0;
			if (bRebuild)
			{
				if (Tile && Tile->Mesh) { FarCapKeep.Remove(Tile->Mesh); FarCapKeep.Remove(Tile->Mid); Tile->Mesh->DestroyComponent(); }
				FFarCapTile& New = FarCapTiles.FindOrAdd(Key);
				New = FFarCapTile();
				New.Slots = Slots;
				New.Size = SizeStep;
				New.Prob = ProbBefore;
				if (Slots > 0)
				{
					UInstancedStaticMeshComponent* Mesh = NewObject<UInstancedStaticMeshComponent>(this);
					Mesh->SetMobility(EComponentMobility::Static);
					// Not attached: a Static tile can't attach to the movable root, and each refusal was a message-log warning
					// (300 to 600 a minute on Ultra as the tiles turn over: the PC's soak grew its MessageLog and Localization).
					// Its placement is absolute anyway.
					Mesh->SetUsingAbsoluteLocation(true);
					Mesh->SetUsingAbsoluteRotation(true);
					Mesh->SetStaticMesh(DropletMesh);
					Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Mesh->SetCastShadow(false);
					Mesh->bAffectDistanceFieldLighting = false;
					// (Out of ray tracing and the captures: their moving vertices made each tile dynamic ray-tracing geometry, 0.5 ms
					// of render thread on High for no visible light.)
					Mesh->bVisibleInRayTracing = false;
					Mesh->bAffectDynamicIndirectLighting = false;
					Mesh->bVisibleInReflectionCaptures = false;
					Mesh->bVisibleInRealTimeSkyCaptures = false;
					Mesh->SetCanEverAffectNavigation(false);
					Mesh->BoundsScale = 3.f; // the material stands each quad up and moves it a few metres a life
					Mesh->NumCustomDataFloats = 2; // the seed, and 1 on a slot added by a rebuild
					UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(FarCapMaterial, this);
					Mesh->SetMaterial(0, Mid);
					Mesh->RegisterComponent();
					// Slots over the tile from its own seed (a tile rebuilt keeps its places), none on land.
					FRandomStream Rng(int32(uint32(Key.X) * 73856093u ^ uint32(Key.Y) * 19349663u));
					TArray<FTransform> Xf;
					TArray<float> Seeds, Born;
					Xf.Reserve(Slots);
					for (int32 K = 0; K < Slots; ++K)
					{
						const double PX = X0 + Rng.FRand() * TileM, PY = Y0 + Rng.FRand() * TileM;
						const float Seed = Rng.FRand();
						// (Off the shore by more than a life's hop, in a metre of water: at the water's edge they hopped onto the beach.)
						if (Terrain)
						{
							bool bDry = Terrain->HeightAt(PX, PY) > WaterZ - 1.0;
							for (int32 A = 0; A < 4 && !bDry; ++A) bDry = Terrain->HeightAt(PX + (A < 2 ? (A ? 7.0 : -7.0) : 0.0), PY + (A >= 2 ? (A == 3 ? 7.0 : -7.0) : 0.0)) > WaterZ - 0.5;
							if (bDry) continue;
						}
						// (Stood on end: flat at the water, a tile's bounds were a thin box the water occluded, so the GPU culled all
						// but the tiles reaching onto land. M_FarCap places every vertex from the pivot, so this changes nothing else.)
						Xf.Add(FTransform(FRotator(0.0, 0.0, 90.0).Quaternion(), SailingFrame::ToWorld(GetWorld(), PX, PY, WaterZ + 0.5), FVector::OneVector));
						Seeds.Add(Seed);
						Born.Add(Tile && K >= SlotsBefore ? 1.f : 0.f);
					}
					Mesh->AddInstances(Xf, false, true);
					for (int32 K = 0; K < Seeds.Num(); ++K)
					{
						Mesh->SetCustomDataValue(K, 0, Seeds[K], false);
						Mesh->SetCustomDataValue(K, 1, Born[K], false);
					}
					Mesh->MarkRenderStateDirty();
					New.Mesh = Mesh;
					New.Mid = Mid;
					FarCapKeep.Add(Mesh);
					FarCapKeep.Add(Mid);
				}
				Tile = &New;
			}
			Tile->Cover = Cover;
			if (Tile->Mid)
			{
				// (The live probability carries what the slots planned for now: slots fixed, probability moving.)
				// -SailingDebugFarCaps: every slot live and ten times as tall, to see where they stand.
				static SailingArgs::FCachedFlag DebugFarCapsArg(TEXT("SailingDebugFarCaps"));
				const bool bDebug = DebugFarCapsArg.Get();
				Tile->Mid->SetScalarParameterValue(TEXT("DebugAll"), bDebug ? 1.f : 0.f);
				// A cap's life is decided as it starts: lives begun before SwitchT keep ProbA (the slots a rebuild added none),
				// later ones take ProbB. Changing the probability under a living cap made it blink out (or in) mid-life.
				// (The tile's own size step: a tile waiting for its rebuild after a step keeps its caps' area, and the cover.)
				const float NewProb = bDebug ? 1.f : Tile->Slots > 0 ? float(FMath::Min(Cover * Area / (FarCapArea * Tile->Size * 0.7937) / Tile->Slots, 1.0)) : 0.f;
				if (bRebuild || FMath::Abs(NewProb - Tile->Prob) > 0.01f)
				{
					Tile->Mid->SetScalarParameterValue(TEXT("ProbA"), Tile->Prob < 0.f ? NewProb : Tile->Prob);
					Tile->Mid->SetScalarParameterValue(TEXT("ProbB"), NewProb);
					Tile->Mid->SetScalarParameterValue(TEXT("SwitchT"), GetWorld()->GetTimeSeconds());
					Tile->Prob = NewProb;
				}
				Tile->Mid->SetScalarParameterValue(TEXT("Size"), float(FMath::Sqrt(Tile->Size)));
				Tile->Mid->SetScalarParameterValue(TEXT("CapH"), float(FMath::Lerp(0.2, 0.45, FMath::Clamp((Waves->GetParams().WindSpeedKnots - 12.0) / 10.0, 0.0, 1.0))) * (bDebug ? 10.f : 1.f));
				// A cap rides a crest: stood at the mean level, the crests between it and a low eye hid it.
				Tile->Mid->SetScalarParameterValue(TEXT("StormWater"), StormWaterNow());   // docs/blow-sea/: the caps' white, as M_WaterV4's
				Tile->Mid->SetScalarParameterValue(TEXT("Lift"), float(0.6 * Waves->SignificantHeightAt(CX, CY) * CmPerMeter));
			}
		}
	}
	if (bWaiting) FarCapTimer = 0.f;   // tiles still to build: plan again next frame
	FarCapSlotsHeld = 0;
	for (const FPlan& P : Plans) if (const FFarCapTile* Tl = FarCapTiles.Find(P.Key)) FarCapSlotsHeld += Tl->Slots;
	static SailingArgs::FCachedFlag DebugFarCapsLog(TEXT("SailingDebugFarCaps"));
	if (DebugFarCapsLog.Get())
	{
		int32 Placed = 0;
		for (const TPair<FIntPoint, FFarCapTile>& Tl : FarCapTiles) Placed += Tl.Value.Mesh ? Tl.Value.Mesh->GetInstanceCount() : 0;
		SAIL_LOG(Display, TEXT("FarCaps: cam (%.0f, %.0f) h %.1f m, %d tiles wanted, %d held, %d sprites, water %.2f, cover at cam %.5f"), Cam.X, Cam.Y, CamH, Want.Num(), FarCapTiles.Num(), Placed, WaterZ,
			FarCapCover(Wind->MeanSurfaceRoughnessAt(Cam.X, Cam.Y, T) * 8.0 * Blow, Scale, Onset));
	}
	for (auto It = FarCapTiles.CreateIterator(); It; ++It)
	{
		if (Want.Contains(It.Key())) continue;
		if (It.Value().Mesh) { FarCapKeep.Remove(It.Value().Mesh); FarCapKeep.Remove(It.Value().Mid); It.Value().Mesh->DestroyComponent(); }
		It.RemoveCurrent();
	}
}

AWaterSurface::FGaleSpray AWaterSurface::GaleSprayFor(double MeanKnots)
{
	FGaleSpray G;
	G.Gale = FMath::SmoothStep(24.f, 32.f, float(MeanKnots));
	G.Spindrift = FMath::SmoothStep(33.f, 41.f, float(MeanKnots));
	G.Torn = FMath::SmoothStep(22.f, 30.f, float(MeanKnots));
	G.Samples = 24 + FMath::RoundToInt32(72.f * G.Gale);
	G.Spume = FMath::Lerp(kSpumeShareBelowGale, 1.f, G.Gale * G.Gale);
	G.SpumeScale = FMath::Lerp(kSpumeScaleBelowGale, 1.f, G.Gale * G.Gale);
	return G;
}

float AWaterSurface::SprayInkPerAlpha(float Grain)
{
	// Measured from SPRAY_CODE (the quad's whole square, 24 seeds): near enough linear between mist, sheet and drops.
	const float G = FMath::Clamp(Grain, 0.f, 1.f);
	return G < 0.6f ? FMath::Lerp(0.131f, 0.057f, G / 0.6f) : FMath::Lerp(0.057f, 0.026f, (G - 0.6f) / 0.4f);
}

AWaterSurface::FSprayQuad AWaterSurface::SprayQuadFor(ESprayKind Kind, float Size, float LifeFrac, float DistM, float AcrossMs, float RiseMs)
{
	FSprayQuad Quad;
	const float Life = FMath::Clamp(LifeFrac, 0.f, 1.f);
	// Mist and spume: in quickly, then thinning as they spread.
	const float Puff = FMath::Sin(UE_PI * FMath::Min(Life * 1.4f, 1.f)) * (1.f - Life);
	float Drawn = Size;
	switch (Kind)
	{
	case ESprayKind::Mist:
		Drawn *= 1.f + 1.5f * Life;                                   // spreading as it drifts
		Quad.Alpha = kMistAlpha * Puff;   // docs/spray-backlit/: 0.22 drew a tan puff in a low sun
		Quad.Grain = 0.f;
		break;
	case ESprayKind::Spume:
	{
		// docs/storm-look/crest-spray/: spray torn off a crest streams downwind in a low streak a few metres long (Beaufort 7
		// and 8: foam and spray blown in streaks along the wind). Half as wide as mist of its size and as long as
		// SpumeStreakSeconds of its level motion across the view, so seen along the wind it is short and faint, never a
		// round puff: the mist puffs it replaces read as steam over the crests in BEN-PC's 4K stills.
		const float Spread = Size * (1.f + 1.5f * Life);
		Quad.Width = 0.5f * Spread;
		Quad.Length = Quad.Width + SpumeStreakSeconds * FMath::Max(AcrossMs, 0.f);
		Quad.Alpha = kSpumeAlpha * Puff;  // docs/spray-backlit/: 0.18 drew tan streaks in a low sun
		Quad.Grain = 0.f;
		return Quad;
	}
	case ESprayKind::Sheet:
		Drawn *= 1.f + 0.8f * Life;
		Quad.Alpha = 0.45f * (1.f - Life);
		Quad.Grain = 0.6f;
		break;
	default:
	{
		Quad.Alpha = 0.85f * (1.f - Life * Life) * (RiseMs < 0.f ? FMath::Clamp(1.f + RiseMs * 0.12f, 0.5f, 1.f) : 1.f);
		// Past 25 m a clump's millimetre drops are under a pixel: it is drawn as a smooth disc, wider so it doesn't alias, and
		// as much fainter as keeps its ink (cover times area). It was 0.4 as opaque at 2.5 times the size with five times the
		// cover per unit opacity, twelve times the ink, so the spray off every breaking crest out there was a white puff.
		const float Far = FMath::Clamp((DistM - 25.f) / 25.f, 0.f, 1.f);
		const float Grow = 1.f + 1.5f * Far;
		Drawn *= Grow;
		Quad.Grain = 1.f - Far;
		Quad.Alpha *= SprayInkPerAlpha(1.f) / (SprayInkPerAlpha(Quad.Grain) * Grow * Grow);
		break;
	}
	}
	Quad.Width = Drawn;
	Quad.Length = Drawn + FMath::Max(AcrossMs, 0.f) / 60.f;   // the blur of a 1/60 s exposure
	return Quad;
}

void AWaterSurface::UpdateSpray(float DeltaSeconds)
{
	const FWaveField* Waves = GetWaves();
	const FWindField* Wind = GetWind();
	if (!Waves || !DropletMesh) return;
	const FVector Cam = UGameplayStatics::GetPlayerCameraManager(this, 0) ? UGameplayStatics::GetPlayerCameraManager(this, 0)->GetCameraLocation() : GetActorLocation();
	if (!Spray)
	{
		Spray = NewObject<UInstancedStaticMeshComponent>(this, TEXT("Spray"));
		Spray->SetupAttachment(RootComponent);
		Spray->SetStaticMesh(DropletMesh);
		if (SprayMaterial) Spray->SetMaterial(0, SprayMaterial);
		// pc/ultra-spray (docs/ultra-spray): Ultra's spray close up, mist torn into wisps and sheets beading into drops (M_Spray's
		// Fine; 0, as it was, on the other tiers). -SailingNoUltraSpray compares.
		// docs/spray-backlit/: -SailingClassicSprayLight lights the spray by the quad's own facing again (M_Spray's UpNormal 0):
		// with a low sun behind the camera it took the full orange sun and lay on the sea as tan veils.
		const bool bUltraFine = USailingSettings::Get()->Quality == ESailingQuality::Ultra && !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoUltraSpray"));
		const bool bClassicLight = FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicSprayLight"));
		if (SprayMaterial && (bUltraFine || bClassicLight))
		{
			if (UMaterialInstanceDynamic* Mid = Spray->CreateDynamicMaterialInstance(0, SprayMaterial))
			{
				if (bUltraFine) Mid->SetScalarParameterValue(TEXT("Fine"), 1.f);
				if (bClassicLight) Mid->SetScalarParameterValue(TEXT("UpNormal"), 0.f);
			}
		}
		Spray->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Spray->SetCastShadow(false);
		Spray->SetUsingAbsoluteLocation(true);
		Spray->SetUsingAbsoluteRotation(true);
		// M_Spray's per-instance data: opacity, grain (1 a clump of droplets, 0 smooth mist), a seed for the speckle.
		Spray->NumCustomDataFloats = 3;
		Spray->RegisterComponent();
		TArray<FTransform> Hidden;
		// (Unused instances are parked at the camera, at zero scale: parked 10 km down at the world's origin they stretched the
		// component's bounds to a 5 km sphere under the lake, the PC's finding.)
		Hidden.Init(FTransform(FQuat::Identity, Cam, FVector::ZeroVector), MaxDroplets());
		Spray->AddInstances(Hidden, false, true);
	}
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	const double T = GetSimTime();
	const FVector2D CamM = SailingFrame::ToMap(GetWorld(), Cam);   // droplets fly in the map frame
	const Vec3 WindV = Wind ? Wind->VelocityAt(Vec3(CamM.X, CamM.Y, 2.0), T) : Vec3();
	const FVector WindAt2m(WindV.X, WindV.Y, 0.0);
	// docs/gpu-spray/ (V6): with the GPU spray on, Emit and EmitBow hand their drops to the GPU's pool (GpuSprayVisuals.cpp).
	const bool bGpuRoute = BeginGpuSpray(T, CamM);
	// docs/gale-spray/: the smoking sea's streamers keep their share of the pool. Emitted last, they found it full of the near
	// crests' and bows' spray every frame on High (the Mac's log, Dec 6: 0 streamers at 35 kn, drops ~800, spume ~300);
	// the other emitters stop short of the share the streamers have yet to take (set below, once the smoke is known).
	int32 SmokeReserve = 0;
	auto Emit = [&](const FVector& P, const FVector& V, float Size, ESprayKind Kind, float Life)
	{
		if (bGpuRoute)
		{
			EmitGpuSpray(P, V, Size, uint8(Kind), Life, false, WindAt2m, T);
			return;
		}
		if (Droplets.Num() >= Spray->GetInstanceCount() - SmokeReserve) return;
		FDroplet D;
		D.P = P;
		D.V = V;
		D.Life = Life;
		D.Size = Size;
		D.Kind = uint8(Kind);
		D.Seed = SprayRng.FRand();
		Droplets.Add(D);
	};

	// Bows slamming into the waves: the closing speed between the bow and the water surface throws up spray to each side,
	// carried forward with the boat: a sheet off the bow wave first, which tears into clumps of droplets, and the mist
	// they leave drifting downwind. How much and how high follow the slam and the speed.
	// The bow crash kit (docs/bow-crash/, BowCrashOn): the slam is each hull's contact strip's (UpdateBowCrash), its spray
	// thrown as wings from both skin points of every station that hit, within its share of the pool; the peel comes off
	// every hull in the water.
	const bool bBowCrash = BowCrashOn();
	// Bow split (docs/bow-split/, BowSplit.h; -SailingClassicBowSplit): the wings and peel favour her lee side more strongly,
	// and at speed the apparent wind tears fine mist off her bow wave.
	const bool bBowSplit = SailingBowSplit::On();
	// Bow impact timing (BowImpact.h; -SailingClassicBowImpact): a hard forward entry throws its jet at the contact and the
	// rest of its water as the bow buries, a beat later, more for a bow falling back out of the air.
	const bool bBowImpact = bBowSplit && SailingBowImpact::On();
	// Slender-hull sheets (SlenderSheets.h; -SailingClassicSlenderSheets): a cat's slender hulls get a low, short-lived wall and
	// wing sheets that tear into drops and mist (a keelboat's hull, under 4.5 beams long, is untouched).
	const bool bSlender = bBowCrash && SailingSlenderSheets::On();
	int32 BowHeld = 0;
	if (bBowCrash) for (const FDroplet& D : Droplets) BowHeld += D.bBowCrash;
	const int32 BowShare = FMath::RoundToInt(float(Sailing::kBowCrashPoolShare) * float(Spray->GetInstanceCount()));
	auto EmitBow = [&](const FVector& P, const FVector& V, float Size, ESprayKind Kind, float Life)
	{
		if (bGpuRoute)
		{
			if (EmitGpuSpray(P, V, Size, uint8(Kind), Life, true, WindAt2m, T)) ++BowCrashStats.Emitted;
			else ++BowCrashStats.Refused;
			return;
		}
		if (BowHeld >= BowShare || Droplets.Num() >= Spray->GetInstanceCount() - SmokeReserve) { ++BowCrashStats.Refused; return; }
		++BowCrashStats.Emitted;
		FDroplet D;
		D.P = P;
		D.V = V;
		D.Life = Life;
		D.Size = Size;
		D.Kind = uint8(Kind);
		D.Seed = SprayRng.FRand();
		D.bBowCrash = 1;
		Droplets.Add(D);
		++BowHeld;
	};
	// Ocean gale extras (docs/gale-spray/, GaleSpray.h): how much the sea smokes, on the open sea only, from about 29 kn of
	// the air's mean wind. 0 (and nothing below changes) on the lake, in lighter wind or with -SailingClassicGaleSpray.
	const ASailingGameMode* SprayGM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const bool bGaleExtras = SailingGaleSpray::On();
	const float Smoke = bGaleExtras ? SailingGaleSpray::SmokeFor(Waves->GetParams().AirWindKnots(), SprayGM && SprayGM->GetLake().bOcean) : 0.f;
	if (Smoke > 0.f && !bSmokeOnlySpray)
	{
		int32 SmokeNow = 0;
		for (const FDroplet& D : Droplets) SmokeNow += D.bSmoke;
		SmokeReserve = FMath::Max(0, FMath::RoundToInt(SailingGaleSpray::SmokeShare() * float(Spray->GetInstanceCount())) - SmokeNow);
	}
	// docs/bow-split/: Medium bow spray sprays the player's boat only.
	const bool bPlayerOnlySpray = USailingSettings::Get()->Quality <= ESailingQuality::Medium;
	for (TActorIterator<ASailboatPawn> It(GetWorld()); It && !bSmokeOnlySpray; ++It)   // (Medium's smoke-only pool: no boat spray)
	{
		if (It->bGhost || (bPlayerOnlySpray && It->bTrafficBoat)) continue;
		const FBoatModel& M = It->GetBoatModel();
		const FHullShape& Hull = M.GetConfig().Hulls[0];
		const Vec3 B = M.BodyToWorld(Vec3(0.85 * Hull.BowX, 0.0, 0.0));
		const FVector Bow(B.X, B.Y, B.Z);
		if (FVector2D::Distance(FVector2D(Bow.X, Bow.Y), CamM) > 120.0) { LastBow.Remove(*It); continue; }
		// Storm look 2 (docs/storm-look/green-water/): a sea over her sheer comes aboard: sheets of water and torn drops
		// thrown up off the rail where it is deepest, left behind by the boat (so they sweep aft across her deck) and
		// pushed inboard, off the rail they came over. The pawn's deck film (MPC_Boat Wash) carries what runs over the deck.
		{
			const FGreenWater Green = M.GetTelemetry().bCapsized ? FGreenWater() : GreenWaterOn(M, Waves, T);
			if (Green.DepthM > 0.02)
			{
				const float Dense = float(MaxDroplets()) / float(kMaxDroplets);
				// docs/gale-spray/ (O8): in a gale at sea solid water comes over thicker (more and bigger sheets; 1 below it).
				const SailingGaleSpray::FGreenStorm GreenK = SailingGaleSpray::GreenFor(Smoke);
				const int32 Count = FMath::Min(FMath::RoundToInt(Dense * Dt * 500.f * GreenK.Count * FMath::Min(float(Green.DepthM), 0.3f) + SprayRng.FRand()),
					FMath::RoundToInt(10.f * Dense * GreenK.Count));
				const Vec3 BoatV = M.GetState().Velocity;
				const Vec3 Inboard = M.GetState().Orientation.Rotate(Vec3(0.0, Green.Side < 0.0 ? 1.0 : -1.0, 0.0));
				for (int32 I = 0; I < Count; ++I)
				{
					// (Each seeded draw its own const: the order of draws inside one expression differs between compilers.)
					const float Along = SprayRng.FRandRange(-0.6f, 0.6f);
					const float Push = SprayRng.FRandRange(0.6f, 1.8f) * float(FMath::Abs(Green.Side));
					const float Up = SprayRng.FRandRange(0.4f, 1.4f) * FMath::Sqrt(FMath::Min(float(Green.DepthM) / 0.1f, 2.f));
					const float Size = SprayRng.FRandRange(0.3f, 0.6f) * GreenK.Size;
					const float Life = SprayRng.FRandRange(0.3f, 0.55f) * GreenK.Size;
					const Vec3 A = M.BodyToWorld(Vec3(Green.X + Along, 0.0, 0.0)) - M.BodyToWorld(Vec3(Green.X, 0.0, 0.0));
					const FVector P(Green.At.X + A.X, Green.At.Y + A.Y, Green.At.Z + 0.05);
					const FVector V = FVector(BoatV.X, BoatV.Y, 0.0) * 0.15f + FVector(Inboard.X, Inboard.Y, 0.0) * Push + FVector(0, 0, Up);
					Emit(P, V, Size, ESprayKind::Sheet, Life);
					const float DropSize = SprayRng.FRandRange(0.08f, 0.2f);
					const float DropLife = SprayRng.FRandRange(0.5f, 1.1f);
					Emit(P + FVector(0, 0, 0.1f), V * 1.2f + FVector(0, 0, 0.6f), DropSize, ESprayKind::Drops, DropLife);
				}
			}
		}
		FVector* Last = LastBow.Find(*It);
		const FVector BowV = Last && Dt > 0.f ? (Bow - *Last) / Dt : FVector::ZeroVector;
		LastBow.Add(*It, Bow);
		if (!Last) continue;
		double H, Vz, Sx, Sy;
		Waves->Sample(Bow.X, Bow.Y, T, H, Vz, Sx, Sy);
		const double Closing = Vz - BowV.Z; // water rising past the bow, or the bow plunging into it
		const double Speed = FVector2D(BowV.X, BowV.Y).Size();
		const float Dense = float(MaxDroplets()) / float(kMaxDroplets); // Ultra: a fuller sheet, the same shape
		const FVector Fwd = FVector(BowV.X, BowV.Y, 0.0).GetSafeNormal();
		const FVector Side(-Fwd.Y, Fwd.X, 0.0);
		// Hull size: a dinghy's bow throws less and lower than a keelboat's.
		const float Scale = FMath::Clamp(float(Hull.MaxHalfBeam) / 1.2f, 0.5f, 1.5f);
		// The bow wave: at speed a thin sheet of water peels off each side of the bow where it meets the water and breaks
		// into drops, slam or no slam (it grows with the speed past 2 m/s, about 4 kn).
		if (Speed > 2.0)
		{
			const float Rate = Dense * float(Speed - 2.0) * 14.f * Scale;
			// The speed wall (reference footage E1, water/visuals-dec4/reference-targets.md): at speed a keelboat carries white
			// water beside her to about 0.55 V^2/2g (shin high at 6 kn, deck high at 10, shoulder high at 14 on a J/22), standing
			// further aft (shrouds to quarter) as she speeds up. Wall grows with her Froude number, 0.25 to 0.65 (a J/22 from 4
			// to 10 kn: 0.4 to 0.8 began past 6 kn, and the PC's 7-9 kn stills showed next to none); bow crash only.
			// Heel (E2): past about 10 deg the leeward side carries the white and the windward waterline is nearly clean.
			const double FrL = FMath::Max(M.GetConfig().WaterlineLength, 1.0);
			const float Wall = bBowCrash ? FMath::SmoothStep(0.25f, 0.65f, float(Speed / FMath::Sqrt(9.81 * FrL))) : 0.f;
			const double HeelNow = M.GetTelemetry().Heel;
			const float HeelK = bBowCrash ? FMath::SmoothStep(5.f, 10.f, FMath::RadiansToDegrees(float(FMath::Abs(HeelNow)))) : 0.f;
			const float Lee = HeelNow > 0.0 ? -1.f : 1.f;                     // positive heel lifts starboard: port is to leeward
			// (The wall stands with bigger, longer-lived sheets, not more of them: at 12 a frame it filled the whole pool and
			// starved the slams' wings on the PC's 26 kn run.)
			const int32 Peel = FMath::Min(int32(Rate * (1.f + 0.5f * Wall) * Dt + SprayRng.FRand()), FMath::RoundToInt(6.f * Dense));
			// Bow wave 2 (docs/bow-wave/): the sheets peel from the curl's lip as the pawn drew it (where its crest stands, the
			// formula's or the wake grid's, on the water as drawn), picked by the crest's share; without a curl (Low, far AI
			// boats) from the deck edge on the bare waves, as before.
			const TArray<FVector4>& BowLip = It->GetBowLip();
			const TArray<float>& BowLipSide = It->GetBowLipSide();
			double LipSum = 0.0;
			if (BowWave2On()) for (const FVector4& L : BowLip) LipSum += L.W;
			// The bow crash kit: without a lip, the peel leaves every hull whose bow is in the water (the rate shared).
			TArray<int32, TInlineAllocator<4>> PeelHulls;
			const Sailing::FBowCrash* PeelStrip = bBowCrash ? BowCrashFor(*It) : nullptr;
			if (PeelStrip) for (int32 HI = 0; HI < int32(M.GetConfig().Hulls.size()); ++HI) if (PeelStrip->BowInWater(HI)) PeelHulls.Add(HI);
			for (int32 I = 0; I < Peel; ++I)
			{
				const float SideRoll = SprayRng.FRand();
				const float LeeShare = bBowSplit ? 0.5f + 0.35f * float(Sailing::BowSplitHeelK(HeelNow)) : 0.5f + 0.25f * HeelK;
				float S = (HeelK > 0.f || LeeShare > 0.5f) ? (SideRoll < LeeShare ? Lee : -Lee) : (SideRoll < 0.5f ? -1.f : 1.f);
				const FHullShape& PH = PeelHulls.Num() > 0 ? M.GetConfig().Hulls[PeelHulls[SprayRng.RandHelper(PeelHulls.Num())]] : Hull;
				const double BowAt = PH.BowX * SprayRng.FRandRange(0.55f, 0.8f);
				const float PK = bSlender ? SailingSlenderSheets::Slender(PH.BowX - PH.SternX, PH.MaxHalfBeam) : 0.f;
				const SailingSlenderSheets::FSheetShape PShape = SailingSlenderSheets::ShapeFor(PK, float(Speed));
				const float PWall = Wall * PShape.Wall;
				// (Extra draws only with the wall or heel on, so the classic path keeps its sequence.)
				const bool bWallDrop = PWall > 0.f && SprayRng.FRand() < PWall;    // this sheet stands beside her, aft of the bow
				const double X = bWallDrop ? PH.SternX + (PH.BowX - PH.SternX) * SprayRng.FRandRange(0.15f, 0.55f) : BowAt;
				const Vec3 W = M.BodyToWorld(Vec3(X, PH.CenterY + S * 0.9 * PH.DeckHalfBeam(X), 0.0));
				FVector P(W.X, W.Y, Waves->Height(W.X, W.Y, T) + 0.02);
				if (LipSum > 0.05 && !bWallDrop)
				{
					double Pick = double(SprayRng.FRand()) * LipSum;
					int32 K = 0;
					for (; K + 1 < BowLip.Num() && Pick > BowLip[K].W; ++K) Pick -= BowLip[K].W;
					P = FVector(BowLip[K].X, BowLip[K].Y, BowLip[K].Z + 0.02);
					// (Each lip point's own side when the pawn gives it: a catamaran's second hull lies all to one side of the first's bow.)
					S = BowLipSide.IsValidIndex(K) && bBowCrash ? BowLipSide[K]
						: (FVector::DotProduct(FVector(P.X - Bow.X, P.Y - Bow.Y, 0.0), Side) < 0.0 ? -1.f : 1.f);
					// (Heeled, most of the windward lip's sheets are dropped: about 70% of the white goes to leeward.)
					if (HeelK > 0.f && S != Lee && SprayRng.FRand() < 0.6f * HeelK) continue;
				}
				const float OutK = SprayRng.FRandRange(0.15f, 0.3f);
				const float UpOld = SprayRng.FRandRange(0.3f, 0.9f) * FMath::Sqrt(float(Speed) / 3.f);
				const float UpWall = PWall > 0.f ? float(Speed) * SprayRng.FRandRange(0.35f, 0.75f) * FMath::Sqrt(Scale) : 0.f;
				const FVector V = FVector(BowV.X, BowV.Y, 0.0) * 0.85f + Side * S * float(Speed) * OutK
					+ FVector(0, 0, FMath::Lerp(UpOld, UpWall, PWall) * PShape.Up);
				const float SheetLife = FMath::Min(SprayRng.FRandRange(0.25f, 0.45f) + 0.5f * PWall, 0.9f) * PShape.Life;
				// Slender hulls: a share of the sheets tears at once, thrown as drops with a puff of mist.
				if (PK > 0.f && SprayRng.FRand() < PShape.Break)
				{
					const float TornSize = SprayRng.FRandRange(0.08f, 0.16f) * Scale;
					const float TornLife = SprayRng.FRandRange(0.35f, 0.7f);
					Emit(P, V * 1.05f, TornSize, ESprayKind::Drops, TornLife);
					const float PuffSize = SprayRng.FRandRange(0.2f, 0.45f) * Scale;
					const float PuffLife = SprayRng.FRandRange(0.8f, 1.5f);
					Emit(P + FVector(0, 0, 0.1f), V * 0.4f, PuffSize, ESprayKind::Mist, PuffLife);
					continue;
				}
				Emit(P, V, SprayRng.FRandRange(0.15f, 0.35f) * Scale * (1.f + PWall) * PShape.Size, ESprayKind::Sheet, SheetLife);
				if (SprayRng.FRand() < 0.5f) Emit(P, V * 1.1f, SprayRng.FRandRange(0.08f, 0.18f) * Scale, ESprayKind::Drops, SprayRng.FRandRange(0.4f, 0.8f));
			}
			// Bow split: the fine mist the apparent wind tears off her bow wave (BowMistPerSecond), from the lip, small and
			// faint, drifting downwind with the air (the droplet step carries mist to the wind); none in light air or slow.
			if (bBowSplit && LipSum > 0.05)
			{
				const FVector AppWind = WindAt2m - FVector(BowV.X, BowV.Y, 0.0);
				const double FroudeHere = Speed / FMath::Sqrt(9.81 * FrL);
				const double SplitHere = Sailing::BowSplitStrength(FroudeHere, 0.0, 0.0, double(Scale));
				const double MistRate = Sailing::BowMistPerSecond(FroudeHere, AppWind.Size(), SplitHere) * Dense;
				const int32 MistN = FMath::Min(int32(MistRate * Dt + SprayRng.FRand()), FMath::RoundToInt(3.f * Dense));
				for (int32 I = 0; I < MistN; ++I)
				{
					double Pick = double(SprayRng.FRand()) * LipSum;
					int32 K = 0;
					for (; K + 1 < BowLip.Num() && Pick > BowLip[K].W; ++K) Pick -= BowLip[K].W;
					const float MistS = BowLipSide.IsValidIndex(K) ? BowLipSide[K] : 1.f;
					if (HeelK > 0.f && MistS != Lee && SprayRng.FRand() < 0.6f * HeelK) continue;
					const float MistUp = SprayRng.FRandRange(0.4f, 1.1f);
					const float MistOut = SprayRng.FRandRange(0.2f, 0.7f);
					const float MistSize = SprayRng.FRandRange(0.25f, 0.5f) * Scale;
					const float MistLife = SprayRng.FRandRange(0.8f, 1.6f);
					const FVector MP(BowLip[K].X, BowLip[K].Y, BowLip[K].Z + 0.08);
					EmitBow(MP, FVector(BowV.X, BowV.Y, 0.0) * 0.7f + Side * MistS * MistOut + FVector(0, 0, MistUp), MistSize, ESprayKind::Mist, MistLife);
				}
			}
		}
		if (bBowCrash)
		{
			// The wings: each contact throws from both skin points of its station, out along the side's normal and up by the
			// closing speed, carried with the boat; the stem's two stations throw ahead too, the shoulder out. Sheets first,
			// then drops, mist only past 1.2 m/s. A slap on her side is a short sheet up the topsides and outward. The per-boat
			// cap a frame is the one-point slam's (80 drops, 6 bursts at the High pool's size).
			const Sailing::FBowCrash* Strip = BowCrashFor(*It);
			if (!Strip) continue;
			const bool bPlayer = !It->bTrafficBoat;
			int32 Budget = FMath::RoundToInt(float(Sailing::kBowCrashDropsPerFrame) * Dense);
			int32 Bursts = FMath::RoundToInt(6.f * Dense);
			const FVector BoatV(BowV.X, BowV.Y, 0.0);
			// Bow split: her leeward side's contacts throw more, the windward side's less (BowSplitSideGain by heel).
			const double SplitHeelK = bBowSplit ? Sailing::BowSplitHeelK(M.GetTelemetry().Heel) : 0.0;
			const Vec3 LeeWorld = M.GetState().Orientation.Rotate(Vec3(0.0, M.GetTelemetry().Heel > 0.0 ? -1.0 : 1.0, 0.0));
			for (const Sailing::FBowCrashEvent& E : Strip->Events())
			{
				if (Budget <= 0) break;
				const FHullShape& EH = M.GetConfig().Hulls[E.Hull];
				const float HS = FMath::Clamp(float(EH.MaxHalfBeam) / 1.2f, 0.5f, 1.5f);
				const float RootHS = FMath::Sqrt(HS);
				const float C = float(FMath::Min(E.Closing, 3.0));
				const bool bLeeHit = E.Outward.X * LeeWorld.X + E.Outward.Y * LeeWorld.Y > 0.0;
				const float HeelGain = bBowSplit ? float(Sailing::BowSplitSideGain(bLeeHit, SplitHeelK)) : 1.f;
				const int32 N = FMath::Min(FMath::RoundToInt(float(Sailing::BowCrashDropCount(E, Dense * (bPlayer ? 1.f : 0.5f), Speed)) * HeelGain), Budget);
				Budget -= N;
				if (N <= 0) continue;
				const FVector Out(E.Outward.X, E.Outward.Y, 0.0), Ahead(E.Forward.X, E.Forward.Y, 0.0);
				const double SeaAt = Waves->Height(E.At.X, E.At.Y, T);
				// Spread along the station's share of the hull (the strip's stations are 0.2-0.5 m apart on a keelboat).
				const float Spacing = 0.07f * float(FMath::Max(EH.BowX - EH.SternX, 1.0));
				const float Stem = E.bFore ? (E.Index == 0 ? 1.f : E.Index == 1 ? 0.6f : 0.f) : 0.f;
				const bool bSideSlap = E.Kind == Sailing::EBowCrashKind::Slap && !E.bFore;
				const int32 Sheets = FMath::Max(1, N / 3);
				// Bow impact timing: the prompt jet now (all the sheets, the jet's share of the drops), the plunge's drops and
				// mist queued in her body frame for BowImpactDelaySeconds (falling back to all at once when the queue is full).
				int32 NowDrops = N;
				bool bPlungeQueued = false;
				if (bBowImpact && E.Kind == Sailing::EBowCrashKind::Entry && E.bFore)
				{
					const int32 Prompt = FMath::RoundToInt(float(N) * float(Sailing::BowImpactPromptShare(E.Closing)));
					if (Prompt < N)
					{
						Sailing::FBowPlunge Plunge;
						Plunge.Release = T + Sailing::BowImpactDelaySeconds(E.Closing, E.HalfBeam);
						Plunge.Hull = E.Hull;
						Plunge.Body = E.Body;
						Plunge.Side = E.Side;
						Plunge.Closing = E.Closing;
						Plunge.HalfBeam = E.HalfBeam;
						Plunge.Count = FMath::RoundToInt(float(N - Prompt) * float(Sailing::BowImpactReentryGain(E.DrySeconds)));
						Plunge.bStem = Stem > 0.f;
						if (SailingBowImpact::QueueFor(*It).Push(Plunge)) { NowDrops = Prompt; bPlungeQueued = true; }
					}
				}
				// Reference footage (water/visuals-dec4/reference-targets.md A1): a hard slam's wings clear the deck by half a
				// beam to a beam; Wagner's wedge entry sends the water off faster than the bow falls (1.6x at 45 deg deadrise,
				// 2.7x at 30). So past 1.2 m/s the bow's up-speed range grows from 0.8-2.2 to 1.2-3.5 times the closing speed,
				// held under 7 m/s x sqrt(size) (about 2.5 m above the sea on a J/22); light slams stay under the deck edge.
				const float Wedge = bSideSlap ? 0.f : FMath::Clamp((C - 1.2f) / 0.8f, 0.f, 1.f);
				const float UpLo = FMath::Lerp(0.8f, 1.2f, Wedge), UpHi = FMath::Lerp(2.2f, 3.5f, Wedge);
				const float UpMax = 7.f * RootHS;
				const float EK = bSlender ? SailingSlenderSheets::Slender(EH.BowX - EH.SternX, EH.MaxHalfBeam) : 0.f;
				const SailingSlenderSheets::FSheetShape EShape = SailingSlenderSheets::ShapeFor(EK, C);
				for (int32 I = 0; I < NowDrops + Sheets; ++I)
				{
					const bool bSheet = I < Sheets;
					// (Each seeded draw its own const: the order of draws inside one expression differs between compilers.)
					const float Along = SprayRng.FRandRange(-0.5f, 0.5f) * Spacing;
					const float OutK = bSideSlap ? SprayRng.FRandRange(0.3f, 0.9f) : SprayRng.FRandRange(0.8f, 2.6f);
					const float UpK = bSideSlap ? SprayRng.FRandRange(1.f, 2.f) : SprayRng.FRandRange(UpLo, UpHi);
					const float AheadK = SprayRng.FRandRange(0.5f, 1.2f) * Stem;
					const FVector P = FVector(E.At.X, E.At.Y, SeaAt + 0.03) + Ahead * Along;
					const FVector V = BoatV * 0.6f + (Out * OutK + Ahead * AheadK) * C * RootHS + FVector(0, 0, FMath::Min(UpK * C * RootHS, UpMax));
					if (bSheet)
					{
						// (Half as big again as first built: the PC's stills could not tell the wings from the one-point slam.)
						const float Size = SprayRng.FRandRange(0.25f, 0.5f) * HS * (bSideSlap ? 0.7f : 1.5f);
						// A real sheet stays whole to about deck height before it tears (A2): it lives past its rise.
						const float Life = bSideSlap ? SprayRng.FRandRange(0.25f, 0.4f) : FMath::Min(SprayRng.FRandRange(0.3f, 0.45f) + 0.2f * C, 0.9f);
						// Slender hulls (SlenderSheets.h): smaller, lower, shorter-lived, and a share torn at once into drops and mist.
						if (EK > 0.f && SprayRng.FRand() < EShape.Break)
						{
							const float TornSize = SprayRng.FRandRange(0.1f, 0.2f) * HS;
							const float TornLife = SprayRng.FRandRange(0.5f, 1.f);
							EmitBow(P + FVector(0, 0, 0.05f), V * 0.9f, TornSize, ESprayKind::Drops, TornLife);
							const float PuffSize = SprayRng.FRandRange(0.3f, 0.6f) * HS;
							const float PuffLife = SprayRng.FRandRange(1.f, 2.f);
							EmitBow(P + FVector(0, 0, 0.2f), V * 0.35f, PuffSize, ESprayKind::Mist, PuffLife);
						}
						else
						{
							const FVector SV(V.X * 0.8f, V.Y * 0.8f, V.Z * 0.8f * EShape.Up);
							EmitBow(P, SV, Size * EShape.Size, ESprayKind::Sheet, Life * EShape.Life);
						}
					}
					else
					{
						const float Size = SprayRng.FRandRange(0.1f, 0.25f) * HS * (0.7f + 0.3f * C / 2.5f);
						const float Life = SprayRng.FRandRange(0.6f, 1.4f);
						EmitBow(P + FVector(0, 0, 0.05f), V, Size, ESprayKind::Drops, Life);
						// One drop in four leaves a puff of mist, as the one-point slam's did: the white mass that reads as a slam
						// (the PC's burst crops on bac9e16: the wings alone were a thin sheet beside the classic's white).
						if (!bSideSlap && SprayRng.FRand() < 0.25f)
						{
							const float PuffSize = SprayRng.FRandRange(0.35f, 0.8f) * HS;
							const float PuffLife = SprayRng.FRandRange(1.2f, 2.4f);
							EmitBow(P + FVector(0, 0, 0.2f), V * 0.35f, PuffSize, ESprayKind::Mist, PuffLife);
						}
					}
				}
				// A hard hit (past 1.2 m/s): a puff of mist that hangs over the bow and blows aft.
				if (C > 1.2f && Bursts > 0 && !bSideSlap && !bPlungeQueued && SprayRng.FRand() < 0.5f)
				{
					--Bursts;
					const float MistOut = SprayRng.FRandRange(0.3f, 1.f);
					const float MistUp = SprayRng.FRandRange(1.f, 2.f) * C / 2.5f;
					const float MistSize = SprayRng.FRandRange(0.6f, 1.2f) * HS * (1.f + 0.5f * C);   // as big as the bow section in a gale (A3)
					const float MistLife = SprayRng.FRandRange(1.5f, 2.8f);
					EmitBow(FVector(E.At.X, E.At.Y, SeaAt + 0.2), BoatV * 0.4f + Out * MistOut + FVector(0, 0, MistUp), MistSize, ESprayKind::Mist, MistLife);
				}
			}
			// Bow impact timing: the plunges due now leave from where her skin met the sea, carried on with her: drops thrown higher
			// than the contact's jet (the bow buried, the water forced up its flare), a puff of mist with one drop in three, and a
			// hard one's hanging mist mass (the contact's burst, moved here).
			if (bBowImpact)
			{
				const int32 NumHulls = int32(M.GetConfig().Hulls.size());
				for (const Sailing::FBowPlunge& Pl : SailingBowImpact::QueueFor(*It).TakeDue(T))
				{
					if (Pl.Hull < 0 || Pl.Hull >= NumHulls || Pl.Count <= 0) continue;
					const FHullShape& PlH = M.GetConfig().Hulls[Pl.Hull];
					const float PlHS = FMath::Clamp(float(PlH.MaxHalfBeam) / 1.2f, 0.5f, 1.5f);
					const float PlRoot = FMath::Sqrt(PlHS);
					const float PlC = float(FMath::Min(Pl.Closing, 3.0));
					const Vec3 PlW = M.BodyToWorld(Pl.Body);
					const Vec3 PlO3 = M.GetState().Orientation.Rotate(Vec3(0.0, Pl.Side, 0.0));
					const Vec3 PlF3 = M.GetState().Orientation.Rotate(Vec3(1.0, 0.0, 0.0));
					const FVector PlOut = FVector(PlO3.X, PlO3.Y, 0.0).GetSafeNormal();
					const FVector PlAhead = FVector(PlF3.X, PlF3.Y, 0.0).GetSafeNormal();
					const FVector PlBase(PlW.X, PlW.Y, Waves->Height(PlW.X, PlW.Y, T) + 0.05);
					const float PlUpMax = 7.7f * PlRoot;
					for (int32 I = 0; I < Pl.Count; ++I)
					{
						// (Each seeded draw its own const: the order of draws inside one expression differs between compilers.)
						const float OutK = SprayRng.FRandRange(0.5f, 1.8f);
						const float UpK = SprayRng.FRandRange(1.4f, 3.2f);
						const float AheadK = Pl.bStem ? SprayRng.FRandRange(0.3f, 0.9f) : 0.f;
						const float Along = SprayRng.FRandRange(-0.25f, 0.25f);
						const FVector PlV = BoatV * 0.6f + (PlOut * OutK + PlAhead * AheadK) * PlC * PlRoot + FVector(0, 0, FMath::Min(UpK * PlC * PlRoot, PlUpMax));
						const float Size = SprayRng.FRandRange(0.12f, 0.28f) * PlHS;
						const float Life = SprayRng.FRandRange(0.7f, 1.5f);
						EmitBow(PlBase + PlAhead * Along + FVector(0, 0, 0.05f), PlV, Size, ESprayKind::Drops, Life);
						if (SprayRng.FRand() < 0.33f)
						{
							const float PuffSize = SprayRng.FRandRange(0.4f, 0.9f) * PlHS;
							const float PuffLife = SprayRng.FRandRange(1.2f, 2.4f);
							EmitBow(PlBase + FVector(0, 0, 0.25f), PlV * 0.35f, PuffSize, ESprayKind::Mist, PuffLife);
						}
					}
					if (PlC > 1.2f && Bursts > 0)
					{
						--Bursts;
						const float MistOut = SprayRng.FRandRange(0.3f, 1.f);
						const float MistUp = SprayRng.FRandRange(1.f, 2.f) * PlC / 2.5f;
						const float MistSize = SprayRng.FRandRange(0.6f, 1.2f) * PlHS * (1.f + 0.5f * PlC);
						const float MistLife = SprayRng.FRandRange(1.5f, 2.8f);
						EmitBow(PlBase + FVector(0, 0, 0.15f), BoatV * 0.4f + PlOut * MistOut + FVector(0, 0, MistUp), MistSize, ESprayKind::Mist, MistLife);
					}
				}
			}
			// docs/gale-spray/ (O1 slam bursts): in a gale at sea the hardest hit at her bow this frame throws a plume taller than
			// the boat, and its mist hangs for several seconds as it blows downwind. One a boat every PlumeRestSeconds; within the
			// bow crash's share of the pool.
			if (Smoke > 0.f)
			{
				const Sailing::FBowCrashEvent* Hit = nullptr;
				for (const Sailing::FBowCrashEvent& E : Strip->Events())
				{
					if (E.bFore && E.Index <= 2 && E.Kind == Sailing::EBowCrashKind::Entry && (!Hit || E.Closing > Hit->Closing)) Hit = &E;
				}
				double* LastT = LastPlume.Find(*It);
				const bool bRested = !LastT || T - *LastT > double(SailingGaleSpray::PlumeRestSeconds) || T < *LastT;
				const FHullShape* PH = Hit ? &M.GetConfig().Hulls[Hit->Hull] : nullptr;
				const float PHS = PH ? FMath::Clamp(float(PH->MaxHalfBeam) / 1.2f, 0.5f, 1.5f) : 1.f;
				const SailingGaleSpray::FSlamPlume Plume = Hit && bRested ? SailingGaleSpray::PlumeFor(float(Hit->Closing), Smoke, PHS) : SailingGaleSpray::FSlamPlume();
				if (Plume.Strength > 0.f)
				{
					LastPlume.Add(*It, T);
					const float Share = Dense * (bPlayer ? 1.f : 0.5f);
					const FVector POut(Hit->Outward.X, Hit->Outward.Y, 0.0), PAhead(Hit->Forward.X, Hit->Forward.Y, 0.0);
					const FVector Base(Hit->At.X, Hit->At.Y, Waves->Height(Hit->At.X, Hit->At.Y, T) + 0.05);
					const int32 Sheets = FMath::RoundToInt(float(Plume.Sheets) * Share), Drops = FMath::RoundToInt(float(Plume.Drops) * Share);
					const int32 Mists = FMath::Max(1, FMath::RoundToInt(float(Plume.Mists) * Share));
					for (int32 I = 0; I < Sheets + Drops; ++I)
					{
						// (Each seeded draw its own const: the order of draws inside one expression differs between compilers.)
						const float PSide = SprayRng.FRand() < 0.5f ? -1.f : 1.f;
						const float POutK = SprayRng.FRandRange(0.2f, 1.f);
						const float PAheadK = SprayRng.FRandRange(-0.3f, 0.6f);
						const float PUpK = SprayRng.FRandRange(0.7f, 1.f);
						const FVector PAcross = FVector(-PAhead.Y, PAhead.X, 0.0) * PSide;
						const FVector PV = BoatV * 0.6f + (POut * 0.5f + PAcross * 0.5f) * POutK * float(FMath::Min(Hit->Closing, 3.0)) + PAhead * PAheadK
							+ FVector(0, 0, Plume.UpMs * PUpK);
						if (I < Sheets)
						{
							const float PSize = SprayRng.FRandRange(0.4f, 0.8f) * PHS;
							const float PLife = SprayRng.FRandRange(0.5f, 0.9f);
							EmitBow(Base, PV * 0.85f, PSize, ESprayKind::Sheet, PLife);
						}
						else
						{
							const float PSize = SprayRng.FRandRange(0.1f, 0.25f) * PHS;
							const float PLife = SprayRng.FRandRange(1.2f, 2.f);
							EmitBow(Base + FVector(0, 0, 0.1f), PV, PSize, ESprayKind::Drops, PLife);
						}
					}
					for (int32 I = 0; I < Mists; ++I)
					{
						const float PUp = SprayRng.FRandRange(0.3f, 0.8f) * Plume.TopM;
						const float Rise = SprayRng.FRandRange(0.5f, 1.5f);
						const float PSize = SprayRng.FRandRange(0.8f, 1.2f) * Plume.MistSize;
						const float PLife = SprayRng.FRandRange(Plume.MistLifeLo, Plume.MistLifeHi);
						EmitBow(Base + FVector(0, 0, PUp), BoatV * 0.3f + FVector(0, 0, Rise), PSize, ESprayKind::Mist, PLife);
					}
				}
			}
			continue;
		}
		if (Bow.Z > H + 0.15 || Closing < 0.45 || Speed < 1.5) continue;
		const float Slam = float(FMath::Min(Closing, 2.5));
		const float Fast = FMath::Min(float(Speed) / 3.f, 1.5f);
		const int32 Count = FMath::Clamp(FMath::RoundToInt(Dense * Dt * 1800.f * float(Closing - 0.45) * Fast), 0, FMath::RoundToInt(80.f * Dense));
		// A hard slam (the bow falling onto a wave faster than 1.2 m/s): a splash, a burst of mist and torn sheets that
		// hangs over the bow and blows aft.
		if (Closing > 1.2)
		{
			const int32 Burst = FMath::Min(FMath::RoundToInt(Dense * Dt * 60.f * float(Closing - 1.2) * Fast * 4.f), FMath::RoundToInt(6.f * Dense));
			for (int32 I = 0; I < Burst; ++I)
			{
				const FVector P = FVector(Bow.X, Bow.Y, H) + Side * SprayRng.FRandRange(-0.5f, 0.5f) * Scale + FVector(0, 0, 0.2f);
				const FVector V = FVector(BowV.X, BowV.Y, 0.0) * 0.4f + Side * SprayRng.FRandRange(-1.5f, 1.5f)
					+ FVector(0, 0, SprayRng.FRandRange(1.5f, 3.f) * Slam / 2.5f);
				Emit(P, V, SprayRng.FRandRange(0.6f, 1.2f) * Scale, ESprayKind::Mist, SprayRng.FRandRange(1.5f, 2.8f));
				Emit(P, V * 1.3f, SprayRng.FRandRange(0.3f, 0.6f) * Scale, ESprayKind::Sheet, SprayRng.FRandRange(0.3f, 0.5f));
			}
		}
		for (int32 I = 0; I < Count; ++I)
		{
			const float S = SprayRng.FRand() < 0.5f ? -1.f : 1.f;
			const FVector P = FVector(Bow.X, Bow.Y, H) + Side * S * SprayRng.FRandRange(0.2f, 0.6f) * Scale - Fwd * SprayRng.FRandRange(0.f, 0.8f);
			const FVector V = FVector(BowV.X, BowV.Y, 0.0) * 0.6f + Side * S * SprayRng.FRandRange(0.8f, 2.6f)
				+ FVector(0, 0, SprayRng.FRandRange(0.8f, 2.2f) * Slam * FMath::Sqrt(Scale));
			Emit(P, V, SprayRng.FRandRange(0.1f, 0.25f) * Scale * (0.7f + 0.3f * Slam / 2.5f), ESprayKind::Drops, SprayRng.FRandRange(0.6f, 1.4f));
			// One in four leaves mist; one in six starts as a sheet of the bow wave, wide and short-lived.
			if (SprayRng.FRand() < 0.25f)
			{
				Emit(P + FVector(0, 0, 0.2f), V * 0.35f, SprayRng.FRandRange(0.35f, 0.8f) * Scale, ESprayKind::Mist, SprayRng.FRandRange(1.2f, 2.4f));
			}
			if (SprayRng.FRand() < 0.16f)
			{
				Emit(P, V * 0.8f, SprayRng.FRandRange(0.25f, 0.5f) * Scale, ESprayKind::Sheet, SprayRng.FRandRange(0.25f, 0.4f));
			}
		}
	}

	// docs/gale-spray/ (O1 and O8, driving spray): in a gale at sea fine drops torn off the crests just upwind of the player's
	// boat fly flat across her, past the camera (the lens takes them, below) and onto her deck (counted where they land, and
	// the pawn rings the wet deck with them). Started on the sea's upper half (the crests' side), carried at most of the wind.
	if (Smoke > 0.f && !bSmokeOnlySpray && FVector2D(WindAt2m.X, WindAt2m.Y).Size() > 1.0)
	{
		const ASailboatPawn* Player = nullptr;
		for (TActorIterator<ASailboatPawn> It(GetWorld()); It; ++It) if (!It->bTrafficBoat && !It->bGhost) { Player = *It; break; }
		const Vec3 PO = Player ? Player->GetBoatModel().OriginPosition() : Vec3();
		if (Player && FVector2D::Distance(FVector2D(PO.X, PO.Y), CamM) < 60.0)
		{
			const float Dense = float(MaxDroplets()) / float(kMaxDroplets);
			DrivingCarry += SailingGaleSpray::DrivingRate(Smoke) * Dense * Dt;
			const int32 N = FMath::Min(int32(DrivingCarry), FMath::RoundToInt(12.f * Dense));
			DrivingCarry = FMath::Min(DrivingCarry - float(N), 1.f);
			const FVector Downwind = FVector(WindAt2m.X, WindAt2m.Y, 0.0).GetSafeNormal();
			const FVector Across(-Downwind.Y, Downwind.X, 0.0);
			for (int32 I = 0; I < N; ++I)
			{
				// (Each seeded draw its own const: the order of draws inside one expression differs between compilers.)
				const float Up = SprayRng.FRandRange(SailingGaleSpray::DriveUpwindLo, SailingGaleSpray::DriveUpwindHi);
				const float Side = SprayRng.FRandRange(-SailingGaleSpray::DriveAcross, SailingGaleSpray::DriveAcross);
				const float Lift = SprayRng.FRandRange(SailingGaleSpray::DriveLiftLo, SailingGaleSpray::DriveLiftHi);
				const float Carry = SprayRng.FRandRange(0.7f, 0.95f);
				const float Rise = SprayRng.FRandRange(0.2f, 1.f);
				const float Size = SprayRng.FRandRange(0.03f, 0.08f);
				const float Life = SprayRng.FRandRange(1.f, 1.6f);
				const FVector At = FVector(PO.X, PO.Y, 0.0) - Downwind * Up + Across * Side;
				const double Sea = Waves->Height(At.X, At.Y, T);
				if (Sea < 0.0) continue;   // a trough: nothing to tear off
				Emit(FVector(At.X, At.Y, Sea + Lift), WindAt2m * Carry + FVector(0, 0, Rise), Size, ESprayKind::Drops, Life);
			}
		}
	}

	// -SailingDebugSpray (stills and tuning): a steady fountain of every kind 3 m ahead of the camera.
	static SailingArgs::FCachedFlag DebugSprayArg(TEXT("SailingDebugSpray"));
	if (DebugSprayArg.Get() && UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		const FVector Ahead = UGameplayStatics::GetPlayerCameraManager(this, 0)->GetCameraRotation().Vector() * 300.0 + Cam;
		const FVector2D AM = SailingFrame::ToMap(GetWorld(), Ahead);
		const FVector P(AM.X, AM.Y, Waves->Height(AM.X, AM.Y, T));
		for (int32 I = 0; I < 6; ++I)
		{
			const FVector V(SprayRng.FRandRange(-1.5f, 1.5f), SprayRng.FRandRange(-1.5f, 1.5f), SprayRng.FRandRange(2.f, 4.f));
			Emit(P, V, SprayRng.FRandRange(0.1f, 0.25f), ESprayKind::Drops, SprayRng.FRandRange(0.6f, 1.4f));
			if (I == 0) Emit(P, V * 0.35f, 0.6f, ESprayKind::Mist, 2.f);
			if (I == 1) Emit(P, V * 0.8f, 0.4f, ESprayKind::Sheet, 0.35f);
		}
	}

	// Breaking crests in a breeze (where the drawn waves fold, as the whitecaps): the wind tears spray off them.
	// Storm water step 6: in a gale the spray sits on the caps the water draws (the fold under the threshold solved for this
	// sea, CapCalib's; the old fixed 0.45 below 24 kn, so a breezy day is as it was), more crests are tried, more is torn off
	// each, and from Beaufort 8 their edges blow off as spindrift: low sheets of mist streaming downwind.
	const double WindMs = FVector2D(WindAt2m.X, WindAt2m.Y).Size();
	// (Blow sea: the onsets Bean approved are in the air's wind, not the stronger one the sea is built in.)
	const FGaleSpray Gale = GaleSprayFor(Waves->GetParams().AirWindKnots());
	// docs/spray-backlit/: -SailingClassicSpume leaves a full-size spume streak on every breaking crest at any wind, as before.
	static SailingArgs::FCachedFlag ClassicSpumeArg(TEXT("SailingClassicSpume"));
	const bool bClassicSpume = ClassicSpumeArg.Get();
	const bool bSolved = CapSlopeSmooth > 0.f;
	const bool bCalmSea = bSolved && CapThrSmooth[0] < -0.5f;   // FWaveDetail::CapThreshold: nothing breaks
	const double CapAt = FMath::Lerp(0.45, bSolved ? double(CapThrSmooth[0]) : 0.45, double(Gale.Gale));
	if (WindMs > 6.5 && FramePrev && !bCalmSea && !bSmokeOnlySpray)
	{
		const FWaveComponent* C = Waves->GetComponents();
		for (int32 K = 0; K < Gale.Samples; ++K)
		{
			const float R = SprayRng.FRandRange(4.f, 60.f), A = SprayRng.FRandRange(0.f, 2.f * UE_PI);
			const double X = CamM.X + R * FMath::Cos(A), Y = CamM.Y + R * FMath::Sin(A);
			double Jxx = 1.0, Jyy = 1.0, Jxy = 0.0;
			for (int32 I = 0; I < LongComponents; ++I)
			{
				const double Kk = FMath::Sqrt(C[I].Kx * C[I].Kx + C[I].Ky * C[I].Ky);
				const double Q = Choppiness * C[I].Amplitude * FMath::Sin(C[I].Kx * X + C[I].Ky * Y - C[I].Omega * T + C[I].Phase) / Kk;
				Jxx -= Q * C[I].Kx * C[I].Kx;
				Jyy -= Q * C[I].Ky * C[I].Ky;
				Jxy -= Q * C[I].Kx * C[I].Ky;
			}
			double Hd, Dx, Dy, Jd;
			FWaveDetail::Sample(FramePrev->Chop, X, Y, Hd, Dx, Dy, Jd);
			if ((Jxx * Jyy - Jxy * Jxy) * Jd > CapAt) continue;
			const double H = Waves->Height(X, Y, T) + Hd;
			const int32 Count = FMath::RoundToInt(FMath::Clamp(float(WindMs - 6.5) * 2.f, 2.f, 14.f) * (1.f + Gale.Gale));
			for (int32 I = 0; I < Count; ++I)
			{
				const FVector P(X + SprayRng.FRandRange(-0.4f, 0.4f), Y + SprayRng.FRandRange(-0.4f, 0.4f), H);
				const FVector V = WindAt2m * SprayRng.FRandRange(0.3f, 0.7f) + FVector(0, 0, SprayRng.FRandRange(0.5f, 1.6f));
				Emit(P, V, SprayRng.FRandRange(0.08f, 0.2f), ESprayKind::Drops, SprayRng.FRandRange(0.6f, 1.4f));
				if (I == 0 && (bClassicSpume || Gale.Spume >= 1.f || SprayRng.FRand() < Gale.Spume))
				{
					// The spray the wind takes off the crest: a low streak carried along the wind (docs/storm-look/crest-spray/;
					// it was a mist puff rising off the crest). Each seeded draw its own const (compilers order them differently).
					const float SpumeSize = SprayRng.FRandRange(0.6f, 1.2f) * (bClassicSpume ? 1.f : Gale.SpumeScale);
					const float SpumeLife = SprayRng.FRandRange(1.5f, 2.5f);
					const float SpumeCarry = SprayRng.FRandRange(0.4f, 0.7f);
					Emit(P, WindAt2m * SpumeCarry + FVector(0, 0, 0.2f), SpumeSize, ESprayKind::Spume, SpumeLife);
				}
			}
			// Storm look item 4: from about 25 kn the wind tears the lip off a share of the breaking crests: a short torn sheet
			// off the top and a few fine drops streaking downwind with it. Only within kTornReachM of the camera, where drops are
			// drawn as drops (past 25 m the spray draws them as mist), and no mist of its own: BEN-PC's 4K stills showed the first
			// cut's spume wisps, and its far drops, as white puffs like steam all over the sea.
			if (Gale.Torn > 0.f && R < kTornReachM && SprayRng.FRand() < Gale.Torn)
			{
				const FVector Lip(X, Y, H + 0.15);
				const float SheetCarry = SprayRng.FRandRange(0.6f, 0.8f);
				const float SheetLift = SprayRng.FRandRange(0.4f, 1.f);
				const float SheetSize = SprayRng.FRandRange(0.2f, 0.4f);
				const float SheetLife = SprayRng.FRandRange(0.2f, 0.4f);
				Emit(Lip, WindAt2m * SheetCarry + FVector(0, 0, SheetLift), SheetSize, ESprayKind::Sheet, SheetLife);
				const int32 Fine = 2 + FMath::Min(2, int32(SprayRng.FRand() * 3.f));
				for (int32 F = 0; F < Fine; ++F)
				{
					const float DropX = SprayRng.FRandRange(-0.3f, 0.3f);
					const float DropY = SprayRng.FRandRange(-0.3f, 0.3f);
					const float DropCarry = SprayRng.FRandRange(0.55f, 0.85f);
					const float DropLift = SprayRng.FRandRange(0.6f, 1.4f);
					const float DropSize = SprayRng.FRandRange(0.04f, 0.1f);
					const float DropLife = SprayRng.FRandRange(0.4f, 0.9f);
					Emit(Lip + FVector(DropX, DropY, 0.0), WindAt2m * DropCarry + FVector(0, 0, DropLift), DropSize, ESprayKind::Drops, DropLife);
				}
			}
			// Spindrift: a sheet of mist torn off the crest, carried at most of the wind's speed, low over the water. (docs/gale-spray/:
			// with the smoking sea it starts with the smoke, from about 30 kn.)
			const float Spindrift = SailingGaleSpray::NearSpindrift(Gale.Spindrift, Smoke);
			if (Spindrift > 0.f && SprayRng.FRand() < Spindrift)
			{
				// (Each seeded draw its own const: the order of draws inside one expression differs between compilers.)
				const FVector P(X, Y, H + 0.25);
				const float Carry = SprayRng.FRandRange(0.6f, 0.85f);
				const float Lift = SprayRng.FRandRange(0.1f, 0.5f);
				const FVector V = WindAt2m * Carry + FVector(0, 0, Lift);
				const float MistSize = SprayRng.FRandRange(1.2f, 2.4f);
				const float MistLife = SprayRng.FRandRange(1.5f, 3.f);
				Emit(P, V, MistSize, ESprayKind::Spume, MistLife);
				const float SheetSize = SprayRng.FRandRange(0.4f, 0.8f);
				const float SheetLife = SprayRng.FRandRange(0.3f, 0.6f);
				Emit(P, V * 0.9f, SheetSize, ESprayKind::Sheet, SheetLife);
			}
		}
	}

	// docs/gale-spray/ (O1 smoking sea): past the near crests' spray, out to SmokeFarM, the wind takes the tops off the breaking
	// crests in long low streamers of spume, so the sea seems to smoke downwind. The same fold test as the near crests (the long
	// trains' Jacobian times the chop's); within the streamers' share of the pool; bigger the farther out.
	if (Smoke > 0.f && FramePrev && !bCalmSea && WindMs > 6.5)
	{
		int32 SmokeHeld = 0;
		for (const FDroplet& D : Droplets) SmokeHeld += D.bSmoke;
		// (Medium's smoke-only pool is all streamers.)
		const int32 SmokeShare = bSmokeOnlySpray ? Spray->GetInstanceCount() : FMath::RoundToInt(SailingGaleSpray::SmokeShare() * float(Spray->GetInstanceCount()));
		const FWaveComponent* C = Waves->GetComponents();
		const int32 Tries = FMath::RoundToInt(float(SailingGaleSpray::SmokeSamples) * Smoke);
		const float SmokeNear = USailingSettings::Get()->Quality == ESailingQuality::High ? SailingGaleSpray::SmokeNearMHigh : SailingGaleSpray::SmokeNearM;
		// In the camera's view and a margin either side (SmokeConeHalfDeg), not all round.
		float ConeYaw = 0.f, ConeHalf = 180.f;
		if (const APlayerCameraManager* PCM = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			ConeYaw = FMath::DegreesToRadians(PCM->GetCameraRotation().Yaw);
			ConeHalf = SailingGaleSpray::SmokeConeHalfDeg(PCM->GetFOVAngle());
		}
		ConeHalf = FMath::DegreesToRadians(ConeHalf);
		for (int32 K = 0; K < Tries && SmokeHeld < SmokeShare && Droplets.Num() < Spray->GetInstanceCount(); ++K)
		{
			const float R = SailingGaleSpray::SmokeRadius(SprayRng.FRand(), SmokeNear);
			const float A = ConeYaw + SprayRng.FRandRange(-ConeHalf, ConeHalf);
			const double X = CamM.X + R * FMath::Cos(A), Y = CamM.Y + R * FMath::Sin(A);
			double Jxx = 1.0, Jyy = 1.0, Jxy = 0.0;
			for (int32 I = 0; I < LongComponents; ++I)
			{
				const double Kk = FMath::Sqrt(C[I].Kx * C[I].Kx + C[I].Ky * C[I].Ky);
				const double Q = Choppiness * C[I].Amplitude * FMath::Sin(C[I].Kx * X + C[I].Ky * Y - C[I].Omega * T + C[I].Phase) / Kk;
				Jxx -= Q * C[I].Kx * C[I].Kx;
				Jyy -= Q * C[I].Ky * C[I].Ky;
				Jxy -= Q * C[I].Kx * C[I].Ky;
			}
			double Hd, Dx, Dy, Jd;
			FWaveDetail::Sample(FramePrev->Chop, X, Y, Hd, Dx, Dy, Jd);
			if ((Jxx * Jyy - Jxy * Jxy) * Jd > CapAt) continue;
			const float U1 = SprayRng.FRand();
			const float U2 = SprayRng.FRand();
			const float U3 = SprayRng.FRand();
			const float U4 = SprayRng.FRand();
			const SailingGaleSpray::FStreamer S = SailingGaleSpray::StreamerFor(R, U1, U2, U3, U4);
			FDroplet D;
			D.P = FVector(X, Y, Waves->Height(X, Y, T) + Hd + 0.2);
			D.V = WindAt2m * S.Carry + FVector(0, 0, S.Lift);
			D.Life = S.Life;
			D.Size = S.Size;
			D.Kind = uint8(ESprayKind::Spume);
			D.Seed = SprayRng.FRand();
			D.bSmoke = 1;
			Droplets.Add(D);
			++SmokeHeld;
		}
	}

	// Spray reaching the camera's glass (lens drops on High, SailingEnvironment).
	LensSpray = FMath::Max(0.f, LensSpray - 0.35f * Dt);
	const FVector CamM3(CamM.X, CamM.Y, (Cam.Z - GetActorLocation().Z) / CmPerMeter);
	for (const FDroplet& D : Droplets)
	{
		if (D.Kind == uint8(ESprayKind::Drops) && D.Age < 0.6f && FVector::DistSquared(D.P, CamM3) < 4.f) { LensSpray = 1.f; break; }
	}
	// docs/hull-spray/: the boats near the camera. Spray that blows into one (the cabin, the hull below the deck) stops
	// there: the crests' mist drifted downwind straight through the hull and hung in the cabin, a milky haze with drops
	// in it under the companionway (Bean's playtest, rough seas). Spray over the deck and into the cockpit well stays.
	struct FSprayBoat { const FBoatConfig* Config; Vec3 Origin; Quat Orientation; double Reach2, Depth; };
	TArray<FSprayBoat, TInlineAllocator<8>> SprayBoats;
	for (TActorIterator<ASailboatPawn> It(GetWorld()); It; ++It)
	{
		const FBoatModel& M = It->GetBoatModel();
		const Vec3 O = M.OriginPosition();
		if (FVector2D::Distance(FVector2D(O.X, O.Y), CamM) > 80.0) continue;
		double Reach = 0.0;
		for (const FHullShape& H : M.GetConfig().Hulls) Reach = FMath::Max(Reach, FMath::Max(H.BowX, -H.SternX) + FMath::Abs(H.CenterY) + H.MaxHalfBeam);
		SprayBoats.Add({ &M.GetConfig(), O, M.GetState().Orientation, FMath::Square(Reach + 1.0), M.HullDepth() });
	}
	auto InsideABoat = [&SprayBoats](const FVector& P)
	{
		for (const FSprayBoat& B : SprayBoats)
		{
			const Vec3 R(P.X - B.Origin.X, P.Y - B.Origin.Y, P.Z - B.Origin.Z);
			if (R.X * R.X + R.Y * R.Y + R.Z * R.Z > B.Reach2) continue;
			const Vec3 L = B.Orientation.Unrotate(R);
			if (CrewInsideBoat(*B.Config, B.Depth, FVector(L.X, L.Y, L.Z))) return true;
		}
		return false;
	};
	// Fly: gravity, the air dragging them toward the wind's speed; gone when they fall back into the water, or into a
	// boat (after their first 0.15 s: the bow wave's sheets start at her skin). Mist hangs: it barely falls and follows
	// the wind closely.
	const FVector G(0, 0, -9.81);
	// docs/gale-spray/: the sea under a streamer, long waves and the chop on them (spawned on both).
	auto SeaUnder = [&](double X, double Y) -> double
	{
		double H = Waves->Height(X, Y, T);
		if (FramePrev)
		{
			double Hd, Dx, Dy, Jd;
			FWaveDetail::Sample(FramePrev->Chop, X, Y, Hd, Dx, Dy, Jd);
			H += Hd;
		}
		return H;
	};
	for (int32 I = Droplets.Num() - 1; I >= 0; --I)
	{
		FDroplet& D = Droplets[I];
		const bool bMist = D.Kind == uint8(ESprayKind::Mist) || D.Kind == uint8(ESprayKind::Spume);
		if (D.bSmoke)
		{
			// docs/gale-spray/: a streamer keeps its carry (V.xy) and rides the sea under it (V.z is its lift), never under it.
			D.Age += Dt;
			D.P.X += D.V.X * Dt;
			D.P.Y += D.V.Y * Dt;
			D.P.Z = SeaUnder(D.P.X, D.P.Y) + SailingGaleSpray::SmokeRootAbove(D.V.Z, D.Age);
			if (D.Age > D.Life) Droplets.RemoveAtSwap(I);
			continue;
		}
		D.V += ((bMist ? G * 0.05f : G) + (WindAt2m - D.V) * (bMist ? 2.5f : 1.2f)) * Dt;
		D.P += D.V * Dt;
		D.Age += Dt;
		const bool bLanded = !bMist && D.P.Z < Waves->Height(D.P.X, D.P.Y, T) - 0.05;
		// docs/capsize-water/: a capsize splash's drop falling back leaves a fleck of foam and a tiny ring where it lands.
		if (bLanded && D.bCapsize && D.Kind == uint8(ESprayKind::Drops) && SprayRng.FRand() < 0.3f) AddKick({ FVector2D(D.P.X, D.P.Y), 0.15f, 0.02f, 0.35f, 0.f });
		const bool bAboard = D.Age > 0.15f && InsideABoat(D.P);
		// docs/gale-spray/: a drop landing on a boat near the camera (the pawn rings her wet deck with them).
		if (bAboard && D.Kind == uint8(ESprayKind::Drops)) ++DeckSprayHitsFrame;
		if (D.Age > D.Life || bLanded || bAboard) Droplets.RemoveAtSwap(I);
	}
	if (bGpuRoute)
	{
		// docs/gpu-spray/: the GPU's drops on the boats' decks and at the lens since the last readback.
		int32 GpuDeck = 0, GpuLens = 0;
		TakeGpuSprayCounts(GpuDeck, GpuLens);
		DeckSprayHitsFrame += GpuDeck;
		if (GpuLens > 0) LensSpray = 1.f;
	}
	if (Dt > 0.f)
	{
		DeckSprayRate = FMath::Lerp(DeckSprayRate, float(DeckSprayHitsFrame) / Dt, FMath::Min(1.f, 2.f * Dt));
		DeckSprayHitsFrame = 0;
	}
	// Draw: each a quad facing the camera, stretched along its motion across the view (the blur of a 1/60 s exposure),
	// fading with age and as it falls back (SprayQuadFor). Past 25 m the droplets read as mist (no grain, wider, and fainter
	// by as much, so their ink stays); spume lies along the water, a streak along its level motion.
	TArray<FTransform> Xf;
	const int32 Pool = Spray->GetInstanceCount();
	Xf.SetNumUninitialized(Pool);
	const double Z0 = GetActorLocation().Z;
	float Data[3];
	// docs/spray-backlit/: -SailingSprayOnly=<kinds> draws only those kinds (drops = clumps within 25 m, fardrops = past it,
	// sheet, mist, spume), to tell in a still which one is which. The simulation and its random draws are untouched.
	static SailingArgs::FOnce SprayOnlyParsed;
	static TArray<FString> SprayOnlyKinds;
	if (SprayOnlyParsed.Take())
	{
		FString V;
		SprayOnlyKinds.Reset();
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingSprayOnly="), V, false)) V.ToLower().ParseIntoArray(SprayOnlyKinds, TEXT(","));
	}
	const TArray<FString>& Kinds = SprayOnlyKinds;
	// -SailingSpumeAlpha=<f> and -SailingMistAlpha=<f> scale those kinds' opacity at draw time (A/B stills of a fainter spray);
	// -SailingDebugSprayLog logs the spray's wind, gale shares and live counts by kind every 5 s.
	static SailingArgs::FOnce SprayAlphaParsed;
	static float SpumeAlphaScale = 1.f, MistAlphaScale = 1.f, SmokeAlphaScale = 1.f;
	if (SprayAlphaParsed.Take())
	{
		SpumeAlphaScale = 1.f;
		MistAlphaScale = 1.f;
		SmokeAlphaScale = 1.f;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingSpumeAlpha="), SpumeAlphaScale);
		FParse::Value(SailingArgs::Dev(), TEXT("SailingMistAlpha="), MistAlphaScale);
		// docs/gale-spray/: -SailingSmokeAlpha=<f> scales the smoking sea's streamers alone.
		FParse::Value(SailingArgs::Dev(), TEXT("SailingSmokeAlpha="), SmokeAlphaScale);
	}
	static SailingArgs::FCachedFlag SprayLogArg(TEXT("SailingDebugSprayLog"));
	static double NextSprayLog = 0.0;
	bool bSprayLogFrame = false;
	if (SprayLogArg.Get() && (T >= NextSprayLog || T < NextSprayLog - 10.0))
	{
		bSprayLogFrame = true;
		NextSprayLog = T + 5.0;
		int32 ByKind[4] = {0, 0, 0, 0};
		int32 SmokeLive = 0;
		for (const FDroplet& D : Droplets) { ++ByKind[FMath::Min<int32>(D.Kind, 3)]; SmokeLive += D.bSmoke; }
		UE_LOG(LogTemp, Display, TEXT("Spray: air %.1f kn, gale %.2f, torn %.2f, spume share %.2f scale %.2f; live drops %d sheet %d mist %d spume %d (smoke %.2f: %d streamers; deck hits %.0f/s)"),
			Waves->GetParams().AirWindKnots(), Gale.Gale, Gale.Torn, Gale.Spume, Gale.SpumeScale, ByKind[0], ByKind[1], ByKind[2], ByKind[3], Smoke, SmokeLive, DeckSprayRate);
		if (bGpuRoute) UE_LOG(LogTemp, Display, TEXT("Spray: GPU pool %d of %d slots held (bow crash %d), last sample drops %u sheet %u mist %u spume %u"),
			GpuSprayPool.LiveCount(), GpuSprayPool.Count(), GpuSprayPool.BowLiveCount(), GpuLiveByKind[0], GpuLiveByKind[1], GpuLiveByKind[2], GpuLiveByKind[3]);
	}
	auto Shown = [&Kinds](uint8 Kind, float DistM)
	{
		if (Kinds.IsEmpty()) return true;
		switch (ESprayKind(Kind))
		{
		case ESprayKind::Drops: return Kinds.Contains(DistM > 25.f ? TEXT("fardrops") : TEXT("drops"));
		case ESprayKind::Sheet: return Kinds.Contains(TEXT("sheet"));
		case ESprayKind::Mist: return Kinds.Contains(TEXT("mist"));
		default: return Kinds.Contains(TEXT("spume"));
		}
	};
	// (-SailingDebugSprayLog: which streamers get a line this frame, on the log's own 5 s beat.)
	const bool bLogSmoke = SprayLogArg.Get() && bSprayLogFrame;
	int32 SmokeLogged = 0;
	const APlayerController* LogPC = bLogSmoke ? UGameplayStatics::GetPlayerController(this, 0) : nullptr;
	for (int32 I = 0; I < Pool; ++I)
	{
		if (I < Droplets.Num())
		{
			const FDroplet& D = Droplets[I];
			const FVector W = SailingFrame::ToWorld(GetWorld(), D.P.X, D.P.Y, D.P.Z) + FVector(0.0, 0.0, Z0);
			const FVector ToCam = Cam - W;
			const float Dist = float(ToCam.Size()) / CmPerMeter;
			// (docs/gale-spray/: the smoking sea's streamers are "smoke" to -SailingSprayOnly, not spume.)
			if (D.bSmoke ? !(Kinds.IsEmpty() || Kinds.Contains(TEXT("smoke"))) : !Shown(D.Kind, Dist))
			{
				Xf[I] = FTransform(FQuat::Identity, Cam, FVector::ZeroVector);
				continue;
			}
			if (D.bSmoke)
			{
				// docs/gale-spray/: a streamer runs downwind of its root over the sea (its tail as high over the wave there as the
				// root is over its own), and turns about that line to face the camera.
				const FVector Level = FVector(D.V.X, D.V.Y, 0.0).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
				const SailingGaleSpray::FSmokeQuad SQ = SailingGaleSpray::SmokeQuadFor(D.Size, D.Age / D.Life, Smoke);
				const double TailX = D.P.X + Level.X * SQ.Length, TailY = D.P.Y + Level.Y * SQ.Length;
				const double Rise = SeaUnder(TailX, TailY) + SailingGaleSpray::SmokeRootAbove(D.V.Z, D.Age) - D.P.Z;
				const FVector Span = SailingFrame::ToWorld(GetWorld(), TailX, TailY, D.P.Z + Rise) + FVector(0.0, 0.0, Z0) - W;
				const FVector Along = Span.GetSafeNormal(UE_SMALL_NUMBER, Level);
				const float SpanM = float(Span.Size() / CmPerMeter);
				const float NearestM = float(FMath::PointDistToSegment(Cam, W, W + Span) / CmPerMeter);
				// Faces the camera about its own line; looking straight along it, it lies as flat as its tilt lets it (straight up
				// with the streak's own tilt taken out: Up as it was made a skewed basis, the ensure of Dec 11).
				const FVector SN = SailingGaleSpray::SquareTo(Along, ToCam, FVector::UpVector, 1.0);
				// Its root at the droplet (the crest it was torn from), the streak running downwind of it.
				const FVector Centre = W + 0.5 * Span;
				const float Alpha = SQ.Alpha * SmokeAlphaScale * SailingGaleSpray::SmokeNearFade(NearestM);
				Xf[I] = FTransform(SailingGaleSpray::BasisQuat(Along, SN), Centre, FVector(SpanM, SQ.Width, 1.f));
				// -SailingDebugSprayLog: five live streamers a log, to tell off-screen, sub-pixel and under-water apart.
				if (bLogSmoke && SmokeLogged < 5)
				{
					++SmokeLogged;
					// Root and tail on screen: "on" only inside the viewport (a point outside it, or behind the camera, projects to
					// numbers that mean nothing for the streak's drawn length).
					int32 VX = 0, VY = 0;
					if (LogPC) LogPC->GetViewportSize(VX, VY);
					auto InView = [&](const FVector& P, FVector2D& Px)
					{
						return LogPC && LogPC->ProjectWorldLocationToScreen(P, Px) && Px.X >= 0.0 && Px.Y >= 0.0 && Px.X <= VX && Px.Y <= VY;
					};
					FVector2D PxRoot(-1.0, -1.0), PxTail(-1.0, -1.0);
					const bool bRoot = InView(W, PxRoot);
					const bool bTail = InView(W + Span, PxTail);
					const double AboveWave = D.P.Z - SeaUnder(D.P.X, D.P.Y);
					UE_LOG(LogTemp, Display, TEXT("Spray: streamer %d at map %.0f,%.0f,%.1f m, %.1f m from the camera (nearest %.1f), %.1f x %.1f m, alpha %.2f, %.2f m above the wave, root %s %.0f,%.0f, tail %s %.0f,%.0f, %.0f px long"),
						SmokeLogged, D.P.X, D.P.Y, D.P.Z, Dist, NearestM, SpanM, SQ.Width, Alpha, AboveWave,
						bRoot ? TEXT("on") : TEXT("off"), PxRoot.X, PxRoot.Y, bTail ? TEXT("on") : TEXT("off"), PxTail.X, PxTail.Y,
						bRoot && bTail ? FVector2D::Distance(PxRoot, PxTail) : -1.0);
				}
				Data[0] = Alpha;
				Data[1] = SailingGaleSpray::kSmokeGrain;
				Data[2] = D.Seed;
				Spray->SetCustomData(I, MakeArrayView(Data, 3), false);
				continue;
			}
			const FVector N = ToCam.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			// Its motion across the view (m/s); spume's level motion only, so its streak lies along the water.
			const FVector Vel = D.Kind == uint8(ESprayKind::Spume) ? FVector(D.V.X, D.V.Y, 0.0) : D.V;
			const FVector Across = Vel - FVector::DotProduct(Vel, N) * N;
			const float Smear = float(Across.Size());
			// Still drops lie level across the view (Cross(N, Up), square to N): SquareTo keeps X unit and square to N even
			// when the camera looks straight down at them.
			const FVector X = SailingGaleSpray::SquareTo(N, Smear < 1e-3f ? FVector::CrossProduct(N, FVector::UpVector) : Across, FVector::ForwardVector);
			const FQuat Q = SailingGaleSpray::BasisQuat(X, N);
			FSprayQuad Quad = SprayQuadFor(ESprayKind(D.Kind), D.Size, D.Age / D.Life, Dist, Smear, float(D.V.Z));
			// Spray polish (SprayPolish.h): near sheets and drops capped and softened, keeping their ink.
			if (SailingSprayPolish::On())
			{
				SailingSprayPolish::Polish(D.Kind == uint8(ESprayKind::Sheet), D.Kind == uint8(ESprayKind::Drops), Dist,
					&AWaterSurface::SprayInkPerAlpha, Quad.Length, Quad.Width, Quad.Alpha, Quad.Grain);
			}
			Xf[I] = FTransform(Q, W, FVector(Quad.Length, Quad.Width, 1.f));
			Data[0] = Quad.Alpha * (D.Kind == uint8(ESprayKind::Spume) ? SpumeAlphaScale : D.Kind == uint8(ESprayKind::Mist) ? MistAlphaScale : 1.f);
			Data[1] = Quad.Grain;
			Data[2] = D.Seed;
			Spray->SetCustomData(I, MakeArrayView(Data, 3), false);
		}
		else
		{
			Xf[I] = FTransform(FQuat::Identity, Cam, FVector::ZeroVector);
		}
	}
	Spray->BatchUpdateInstancesTransforms(0, Xf, true, true, true);
	if (bGpuRoute)
	{
		GpuSprayDrawMask = Shown(uint8(ESprayKind::Drops), 26.f) ? 16u : 0u;
		for (uint8 Kind = 0; Kind < 4; ++Kind)
			if (Shown(Kind, 0.f)) GpuSprayDrawMask |= 1u << Kind;
		RenderGpuSpray(Dt, T, Cam, CamM, WindAt2m, SpumeAlphaScale, MistAlphaScale);
	}
}

void AWaterSurface::WaitForWorkers()
{
	if (bShorePending) { PendingShore.Wait(); bShorePending = false; }
	if (bWakePending) { PendingWake.Wait(); bWakePending = false; }
	if (bFramePending) { PendingFrame.Wait(); bFramePending = false; }
	if (bConfigPending) { PendingConfig.Wait(); bConfigPending = false; }
	if (bUploadPending) { PendingUpload.Wait(); bUploadPending = false; }
	if (bFoamPending) { PendingFoam.Wait(); bFoamPending = false; }
	if (bGpuModesPending) { PendingGpuModes.Wait(); bGpuModesPending = false; }
	if (bFoamMemoryPending) { PendingFoamMemory.Wait(); bFoamMemoryPending = false; }
}

void AWaterSurface::EndPlay(const EEndPlayReason::Type Reason)
{
	HoldSnapSimulation(false);
	WaitForWorkers();
	// docs/gpu-water/: the GPU's buffers are let go on the render thread, after any pass still queued.
	if (GpuDetailState || GpuCheck || GpuWakeState || GpuWakeRead || FineWakeState || GpuSprayState || GpuSprayRead)
	{
		ENQUEUE_RENDER_COMMAND(SailingWaveFFTRelease)([State = MoveTemp(GpuDetailState), Check = MoveTemp(GpuCheck), Wake = MoveTemp(GpuWakeState), Read = MoveTemp(GpuWakeRead),
			Fine = MoveTemp(FineWakeState), Spray = MoveTemp(GpuSprayState), SprayRead = MoveTemp(GpuSprayRead)](FRHICommandListImmediate&) mutable
		{
			State.Reset();
			Check.Reset();
			Wake.Reset();
			Read.Reset();
			Fine.Reset();
			Spray.Reset();
			SprayRead.Reset();
		});
	}
	Super::EndPlay(Reason);
}

void AWaterSurface::UpdateOcean()
{
	const FWaveField* Waves = GetWaves();
	const FOcean* Ocean = Waves ? Waves->GetOcean() : nullptr;
	if (!WaterMaterial) return;
	if (!Ocean)
	{
		WaterMaterial->SetVectorParameterValue(TEXT("OceanParams"), FLinearColor(480.f, 60.f, 0.f, 6000.f));
		return;
	}
	if (OceanMaps.Num() == 0)
	{
		for (int32 C = 0; C < FOcean::NumCascades; ++C) OceanMaps.Add(MakeFloatMap(FOcean::N, FOcean::N, PF_A32B32G32R32F, true));
		// M_Water's tint; M_WaterV4 colours the Gulf by its water body (WaterBodyFor).
		WaterMaterial->SetTextureParameterValue(TEXT("OceanA"), OceanMaps[0]);
		WaterMaterial->SetTextureParameterValue(TEXT("OceanB"), OceanMaps[1]);
		// Open Gulf water: bluer and clearer than the bay.
		WaterMaterial->SetVectorParameterValue(TEXT("OceanColor"), FLinearColor(0.012f, 0.05f, 0.06f)); // W2: blended by the swell mask
	}
	// The grids at the frame's time, blended between the ocean's 30 Hz evaluations exactly as the physics does.
	const double T = GetRenderTime();
	// docs/big-seas/ (sailing.BigSeas): the physics reads FOceanSeas' ladder, so the water draws it: cascade 0 (the 60 m
	// tile, as classic) in OceanB, cascades 1 to 12 in one atlas bound to OceanA (FOceanSeas::PackAtlas; BIG_SEAS_HLSL in
	// make_materials.py reads it when OceanParams.z is 2). Back in classic, OceanA is the 480 m tile again.
	if (const FOceanSeas* Seas = Ocean->GetSeas())
	{
		if (!BigSeasAtlas) BigSeasAtlas = MakeFloatMap(FOceanSeas::AtlasWidth, FOceanSeas::AtlasHeight, PF_A32B32G32R32F, false);
		if (!bBigSeasBound)
		{
			WaterMaterial->SetTextureParameterValue(TEXT("OceanA"), BigSeasAtlas);
			bBigSeasBound = true;
		}
		std::vector<float> Packed;
		Seas->PackAtlas(T, Packed);
		TArray<float> Atlas(Packed.data(), int32(Packed.size()));
		UploadFloats(BigSeasAtlas, Atlas, FOceanSeas::AtlasWidth, FOceanSeas::AtlasHeight, 4);
		Seas->PackShort(T, Packed);
		TArray<float> Short(Packed.data(), int32(Packed.size()));
		UploadFloats(OceanMaps[1], Short, FOcean::N, FOcean::N, 4);
	}
	else if (bBigSeasBound)
	{
		WaterMaterial->SetTextureParameterValue(TEXT("OceanA"), OceanMaps[0]);
		bBigSeasBound = false;
	}
	const double T0 = FMath::FloorToDouble(T * 30.0) / 30.0, W = (T - T0) * 30.0;
	TArray<float> Pixels;
	Pixels.SetNumUninitialized(FOcean::N * FOcean::N * 4);
	for (int32 C = 0; C < FOcean::NumCascades && !bBigSeasBound; ++C)
	{
		const FOcean::FGrid& A = Ocean->Evaluate(C, T0);
		const FOcean::FGrid& B = Ocean->Evaluate(C, T0 + 1.0 / 30.0);
		for (int32 I = 0; I < FOcean::N * FOcean::N; ++I)
		{
			Pixels[4 * I + 0] = float((1.0 - W) * A.H[I] + W * B.H[I]);
			Pixels[4 * I + 1] = float((1.0 - W) * A.Sx[I] + W * B.Sx[I]);
			Pixels[4 * I + 2] = float((1.0 - W) * A.Sy[I] + W * B.Sy[I]);
			Pixels[4 * I + 3] = 0.f;
		}
		UploadFloats(OceanMaps[C], Pixels, FOcean::N, FOcean::N, 4);
	}
	// The mask (where the open sea reaches), uploaded again only when the ocean rebuilt it.
	const FOcean::FMask& M = Ocean->GetMask();
	const size_t Hash = M.Values.size() ^ (M.Values.empty() ? 0 : size_t(M.Values[M.Values.size() / 2] * 1e6f + M.Values[M.Values.size() / 3] * 1e3f));
	if (M.Rows > 0 && (UploadedMask != M.Values.data() || Hash != UploadedMaskHash))
	{
		if (!OceanMaskMap || OceanMaskMap->GetSizeX() != M.Cols || OceanMaskMap->GetSizeY() != M.Rows)
		{
			OceanMaskMap = MakeFloatMap(M.Cols, M.Rows, PF_R32_FLOAT, false);
			WaterMaterial->SetTextureParameterValue(TEXT("OceanMask"), OceanMaskMap);
		}
		TArray<float> Mask(M.Values.data(), int32(M.Values.size()));
		UploadFloats(OceanMaskMap, Mask, M.Cols, M.Rows, 1);
		WaterMaterial->SetVectorParameterValue(TEXT("OceanMaskRect"), FLinearColor(M.X0, M.Y0, (M.Rows - 1) * M.Cell, (M.Cols - 1) * M.Cell));
		UploadedMask = M.Values.data();
		UploadedMaskHash = Hash;
	}
	// The sea runs out to the horizon: fade it only far away.
	WaterMaterial->SetVectorParameterValue(TEXT("OceanParams"), FLinearColor(float(FOcean::Tile[0]), float(FOcean::Tile[1]), bBigSeasBound ? 2.f : 1.f, 8000.f));
}

void AWaterSurface::UpdateSeaMap()
{
	// W3: each long wave train scaled by its own direction's fetch and the depth where it is (SeaState.h). The atlas is
	// rebuilt only when the game mode gave the field a new map (the mean wind changed); between maps the shader reads the
	// same texels as FSeaMap::Sample. The packing runs on a worker; the field switches to the new map at once and the
	// water a frame or two later.
	const FWaveField* Waves = GetWaves();
	if (bSeaPending && PendingSea.IsReady())
	{
		bSeaPending = false;
		const TSharedPtr<FSeaPixels, ESPMode::ThreadSafe> P = PendingSea.Get();
		if (!SeaAtlas || SeaAtlas->GetSizeX() != P->Width || SeaAtlas->GetSizeY() != P->Rows)
		{
			SeaAtlas = MakeFloatMap(P->Width, P->Rows, PF_FloatRGBA, false);
		}
		if (CanUpload(SeaAtlas))
		{
			const int32 Bytes = P->Pixels.Num() * int32(sizeof(FFloat16));
			uint8* Copy = new uint8[Bytes];
			FMemory::Memcpy(Copy, P->Pixels.GetData(), Bytes);
			FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, P->Width, P->Rows);
			SeaAtlas->UpdateTextureRegions(0, 1, Region, P->Width * 4 * sizeof(FFloat16), 4 * sizeof(FFloat16), Copy,
				[](uint8* Data, const FUpdateTextureRegion2D* Rg)
				{
					delete[] Data;
					delete Rg;
				});
		}
		WaterMaterial->SetTextureParameterValue(TEXT("SeaMap"), SeaAtlas);
		WaterMaterial->SetVectorParameterValue(TEXT("SeaRect"), FLinearColor(float(P->OriginX), float(P->OriginY), float(P->Cell), float(P->Rows)));
		WaterMaterial->SetVectorParameterValue(TEXT("SeaParams"), FLinearColor(float(P->Cols), float(P->Width), float(P->Rows), 1.f));
	}
	const uint32 Generation = Waves ? Waves->GetSeaMapGeneration() : 0;
	if (Generation == UploadedSeaGeneration || bSeaPending)
	{
		return;
	}
	UploadedSeaGeneration = Generation;
	std::shared_ptr<const FSeaMap> Map = Waves ? Waves->GetSeaMapShared() : nullptr;
	if (!Map || !Map->IsValid())
	{
		WaterMaterial->SetVectorParameterValue(TEXT("SeaParams"), FLinearColor(1.f, 7.f, 1.f, 0.f));
		return;
	}
	bSeaPending = true;
	// The worker keeps a snapshot of the same streamed tiles used for grounding.
	const ASailingGameMode* Mode = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const bool bBanks = Mode && Mode->GetLake().FileName == TEXT("MiamiBimini");
	const FLakeTerrain BankTerrain = bBanks ? Mode->GetLake().Terrain : FLakeTerrain();
	const double BankStart = bBanks ? Mode->GetLake().Anchor.ToMap({25.727, -79.298}).East - 6000 : 0;
	PendingSea = Async(EAsyncExecution::ThreadPool, [Map, Generation, BankTerrain, BankStart]()
	{
		// Texel (tile t, column c, row r) holds channels 4t..4t+3 of cell (r, c); the short scale is tile 6's R.
		constexpr int32 Tiles = 7;
		TSharedPtr<FSeaPixels, ESPMode::ThreadSafe> P = MakeShared<FSeaPixels, ESPMode::ThreadSafe>();
		P->Rows = Map->GetRows();
		P->Cols = Map->GetCols();
		P->Width = Tiles * P->Cols;
		P->OriginX = Map->GetOriginX();
		P->OriginY = Map->GetOriginY();
		P->Cell = Map->GetCell();
		P->Generation = Generation;
		P->Pixels.SetNumUninitialized(P->Width * P->Rows * 4);
		for (int32 R = 0; R < P->Rows; ++R)
		{
			for (int32 C = 0; C < P->Cols; ++C)
			{
				const float* Cell = Map->CellAt(R, C);
				for (int32 T = 0; T < Tiles; ++T)
				{
					FFloat16* Out = P->Pixels.GetData() + (size_t(R) * P->Width + size_t(T) * P->Cols + C) * 4;
					for (int32 K = 0; K < 4; ++K)
					{
						const int32 Channel = 4 * T + K;
						Out[K] = FFloat16(Channel < kSeaChannels ? Cell[Channel] : 0.f);
					}
					// Tile 6 G shares the short-wave sample. Zero retains the ordinary swell-based blend.
					static_assert(kSeaChannels == 25);
					if (T == 6 && BankTerrain.IsValid())
					{
						const double X = P->OriginX + R * P->Cell, Y = P->OriginY + C * P->Cell;
						const double Depth = BankTerrain.HasGroundAt(X, Y) ? BankTerrain.DepthAt(X, Y) : 100.0;
						Out[1] = FFloat16(2.f - FMath::SmoothStep(0.f, 13.f, float(Depth)));
						if (Y > BankStart) Out[2] = FFloat16(BiminiScenery::ReefCover(X, Y, Depth));
					}
				}
			}
		}
		return P;
	});
}

namespace ShipVariantLocal
{
	// How long the water keeps the ShipWakes permutation after the last wake source has gone (s): a ship turning back into
	// range, or two passing one after the other, doesn't swap the material back and forth.
	constexpr double kQuietSeconds = 30.0;

	/** -SailingShipVariant=on|off|auto (measuring): always the ShipWakes permutation, never, or by the sources (default). */
	int32 Forced()
	{
		static int32 Value = [] {
			FString Arg;
			if (FParse::Value(SailingArgs::Dev(), TEXT("SailingShipVariant="), Arg))
			{
				if (Arg.Equals(TEXT("on"), ESearchCase::IgnoreCase)) return 1;
				if (Arg.Equals(TEXT("off"), ESearchCase::IgnoreCase)) return 0;
			}
			return -1;
		}();
		return Value;
	}
}

UMaterialInterface* AWaterSurface::WaterV4Parent()
{
	static const TCHAR* const Names[4] = { nullptr, TEXT("MI_WaterV4_Ships"), TEXT("MI_WaterV4_FarWake"), TEXT("MI_WaterV4_ShipsFarWake") };
	const int32 Index = (bShipVariant ? 1 : 0) + (FarWakeOn() ? 2 : 0);
	if (!bWaterV4VariantTried[Index])
	{
		bWaterV4VariantTried[Index] = true;
		const FString Path = FString::Printf(TEXT("/Game/Materials/%s.%s"), Names[Index], Names[Index]);
		WaterV4Variants[Index] = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!WaterV4Variants[Index]) UE_LOG(LogSailing, Log, TEXT("Water: %s is not built yet; M_WaterV4 draws (no ship wakes or far lanes)"), Names[Index]);
	}
	return Index > 0 && WaterV4Variants[Index] ? WaterV4Variants[Index].Get() : DetailedMaterial.Get();
}

void AWaterSurface::UpdateWaterVariant(int32 SourceCount)
{
	// docs/ship-wake/, docs/far-wake/: code a branch skips still costs the shader (the ship wakes 0.3-0.5 ms with no ship
	// about, Mac Dec 5), so each is compiled only into its permutation and the water swaps to the one it needs.
	if (!bV4 || !WaterMaterial) return;
	const double Now = GetRenderTime();
	if (SourceCount > 0) LastShipWakeTime = Now;
	const int32 ForcedMode = ShipVariantLocal::Forced();
	bShipVariant = ForcedMode >= 0 ? ForcedMode == 1 : (SourceCount > 0 || (bShipVariant && Now - LastShipWakeTime < ShipVariantLocal::kQuietSeconds));
	UMaterialInterface* Parent = WaterV4Parent();
	if (!Parent || Parent == WaterMaterial->Parent) return;
	UMaterialInstanceDynamic* Next = UMaterialInstanceDynamic::Create(Parent, this);
	Next->CopyParameterOverrides(WaterMaterial);   // every map, rect and value bound so far
	WaterMaterial = Next;
	FarPlane->SetMaterial(0, WaterMaterial);
	for (UProceduralMeshComponent* Ring : Rings)
	{
		if (Ring) Ring->SetMaterial(0, WaterMaterial);
	}
	// docs/gpu-water/ part 3: the dense hull patch draws the same water.
	if (HullPatch) HullPatch->SetMaterial(0, WaterMaterial);
	UE_LOG(LogSailing, Log, TEXT("Water material %s (%d ship wake sources)"), *Parent->GetName(), SourceCount);
}

void AWaterSurface::UpdateMaterial()
{
	const FWaveField* Waves = GetWaves();
	if (!WaterMaterial || !Waves)
	{
		return;
	}
	const FWaveComponent* C = Waves->GetComponents();
	if (!bStaticParamsSet || UploadedDirections != Waves->GetDirectionGeneration())
	{
		UploadedDirections = Waves->GetDirectionGeneration();
		for (int32 I = 0; I < kWaveComponents; ++I)
		{
			WaterMaterial->SetVectorParameterValue(*FString::Printf(TEXT("Wave%02d"), I), FLinearColor(C[I].Kx, C[I].Ky, C[I].Omega, C[I].Phase));
		}
		bStaticParamsSet = true;
	}
	UpdateSeaMap();
	for (int32 I = 0; I < kWaveComponents / 4; ++I)
	{
		WaterMaterial->SetVectorParameterValue(*FString::Printf(TEXT("WaveAmp%02d"), I),
			FLinearColor(C[4 * I].Amplitude, C[4 * I + 1].Amplitude, C[4 * I + 2].Amplitude, C[4 * I + 3].Amplitude));
	}
	WaterMaterial->SetScalarParameterValue(TEXT("WaveTime"), float(GetRenderTime()));
	{
		// docs/ship-wake/: the passing power vessels' Kelvin wakes the boats float on (FWaveField's wake sources), drawn by
		// M_WaterV4 from the same formula: each one's position carried on to the render clock, heading, speed, length and
		// amplitude (0 = none). sailing.ShipWakes 0 / -SailingNoShipWakes leave the game mode's list empty, so nothing draws.
		const double Now = GetRenderTime();
		const int32 Count = Waves->GetWakeSourceCount();
		UpdateWaterVariant(Count);
		for (int32 I = 0; I < Sailing::FKelvinWake::MaxSources; ++I)
		{
			FLinearColor A(0.f, 0.f, 1.f, 0.f), B(0.f, 0.f, 0.f, 0.f);
			if (I < Count)
			{
				const Sailing::FWakeSource& S = Waves->GetWakeSource(I);
				const double Dt = Now - S.T0;
				A = FLinearColor(float(S.X + S.VX * Dt), float(S.Y + S.VY * Dt), float(FMath::Cos(S.Heading)), float(FMath::Sin(S.Heading)));
				B = FLinearColor(float(S.Speed), float(S.Length), float(S.Amplitude), 0.f);
			}
			WaterMaterial->SetVectorParameterValue(*FString::Printf(TEXT("ShipWakeA%d"), I), A);
			WaterMaterial->SetVectorParameterValue(*FString::Printf(TEXT("ShipWakeB%d"), I), B);
		}
	}
	// W2: the near and far wind maps (centre, size; both wrap-around, sampled at world position / size) and the
	// windrows' slow downwind direction.
	// docs/lake-streaks/: the centres of the passes the water shows (the edge fades), how far it has blended from each map's
	// previous pass to its newest (x near, y far), and the slicks' and windrows' two fixed frames with their cross-fade.
	const double RenderNow = GetRenderTime();
	WaterMaterial->SetVectorParameterValue(TEXT("GustRect"), FLinearColor(NearWind.ShownCenter.X, NearWind.ShownCenter.Y, NearWind.SizeM, 1.f));
	WaterMaterial->SetVectorParameterValue(TEXT("WindFarRect"), FLinearColor(FarWind.ShownCenter.X, FarWind.ShownCenter.Y, FarWind.SizeM, 1.f));
	WaterMaterial->SetVectorParameterValue(TEXT("WindBlend"), FLinearColor(NearWind.BlendAt(RenderNow), FarWind.BlendAt(RenderNow), 0.f, 0.f));
	WaterMaterial->SetVectorParameterValue(TEXT("WindSlow"), FLinearColor(RowFrameA.X, RowFrameA.Y, RowFrameB.X, RowFrameB.Y));
	{
		// The windrows drift downwind with the surface water (a couple of percent of the wind), smoothly on the render clock.
		const double Dt = LastRowRender < 0.0 ? 0.0 : FMath::Clamp(RenderNow - LastRowRender, 0.0, 0.5);
		LastRowRender = RenderNow;
		const double MeanMs = Waves->GetParams().AirWindKnots() * kKnot;
		RowDrift = FMath::Fmod(RowDrift + Dt * 0.02 * MeanMs, 100000.0);
		static SailingArgs::FCachedFlag NoWindrowsArg(TEXT("SailingNoWindrows"));
		WaterMaterial->SetVectorParameterValue(TEXT("WindRowFade"), FLinearColor(RowFadeAt(RenderNow), float(RowDrift), NoWindrowsArg.Get() ? 1.f : 0.f, 0.f));
	}
	for (const TPair<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>>& Tree : TreeWindMids)
	{
		if (Tree.Value) Tree.Value->SetVectorParameterValue(TEXT("WindFarRect"), FLinearColor(FarWind.Center.X, FarWind.Center.Y, FarWind.SizeM, 1.f));
	}
	// Storm look 1 (docs/storm-look/whitecaps/): -SailingClassicFoam draws the caps as before (M_WaterV4's FoamLife 0).
	static SailingArgs::FCachedFlag ClassicFoamArg(TEXT("SailingClassicFoam"));
	WaterMaterial->SetScalarParameterValue(TEXT("FoamLife"), ClassicFoamArg.Get() ? 0.f : 1.f);
	// docs/wake-foam-cover/: the spread wake foam drawn as cover (M_WaterV4's WakeFoamCover); off with the spread
	// (-SailingClassicWakeFoam, ApplyWakeSwitches), so the classic foam is drawn as before.
	static SailingArgs::FCachedFlag ClassicWakeFoamCoverArg(TEXT("SailingClassicWakeFoam"));
	WaterMaterial->SetScalarParameterValue(TEXT("WakeFoamCover"), ClassicWakeFoamCoverArg.Get() ? 0.f : 1.f);
	// Foam memory (docs/foam-memory/): x the bubble glow under fresh foam (O4; -SailingNoBubbleGlow), y the gale streaks'
	// cover by StreakCover past 40 kn (O2; -SailingClassicGaleStreaks keeps the rows that stop growing at 40 kn).
	static SailingArgs::FCachedFlag NoBubbleGlowArg(TEXT("SailingNoBubbleGlow"));
	static SailingArgs::FCachedFlag ClassicGaleStreaksArg(TEXT("SailingClassicGaleStreaks"));
	WaterMaterial->SetVectorParameterValue(TEXT("FoamMemoryP"), FLinearColor(NoBubbleGlowArg.Get() ? 0.f : 1.f, ClassicGaleStreaksArg.Get() ? 0.f : 1.f, 0.f, 0.f));
	static SailingArgs::FCachedFlag PolarizedArg(TEXT("SailingPolarized"));
	const bool bPolarizedArg = PolarizedArg.Get();
	WaterMaterial->SetScalarParameterValue(TEXT("Polarized"), (GPolarized != 0 || bPolarizedArg) ? 1.f : 0.f);
	{
		// Graphics G8 cinematic look: a sharper glitter lobe on High and Ultra (M_WaterV4's Glitter; a constant, no cost).
		const USailingSettings* S = USailingSettings::Get();
		const ASailboatPawn* Pawn = Cast<ASailboatPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
		const bool bGlitter = S->Quality >= ESailingQuality::High && UsesCinematicLook(S->Quality, S->bCinematicLook, Pawn && Pawn->IsPhotoMode(), Pawn && Pawn->IsCaptureMode());
		WaterMaterial->SetScalarParameterValue(TEXT("Glitter"), bGlitter ? 1.f : 0.f);
	}
	WaterMaterial->SetVectorParameterValue(TEXT("WakeRect"), FLinearColor(WakeCenter.X, WakeCenter.Y, kWakeSizeM, 0.f));

	if (const FWindField* Wind = GetWind())
	{
		const FWindParams& P = Wind->GetParams();
		const float From = FMath::DegreesToRadians(P.FromDegrees);
		// W0: the sea's mean wind (what the drawn waves were grown for), not the wind at the boat: cat's paws darken and
		// whitecaps gather against it, so a puff at the boat no longer turns the whole lake to a lull. W is the water
		// body's whitecap scale.
		// Blow sea (docs/blow-sea/): the air's mean, as the wind maps hold the air's wind; the stronger sea's extra caps come
		// through the cap target (UpdateDetail), not through the gust ratio, which would cancel them and pale the gusts.
		const float MeanMs = float(Waves->GetParams().AirWindKnots() * kKnot);
		WaterMaterial->SetVectorParameterValue(TEXT("WindParams"), FLinearColor(-FMath::Cos(From), -FMath::Sin(From), MeanMs,
			WhitecapScaleHere()));
	}
	{
		// Storm water look (docs/blow-sea/, sailing-feedback #27): M_WaterV4's StormWater (strength, Hs m). From 18 to 26 kn of
		// the air's mean wind the foam keeps more of its white, the crests lighten and the troughs darken against the long
		// waves' height over the sea's significant height near the camera. -SailingClassicStormWater draws the water as before.
		const float Strength = StormWaterNow();
		const float Hs = float(FMath::Max(LongSignificantHeightAt(*Waves, GustCenter.X, GustCenter.Y), 0.1));
		WaterMaterial->SetVectorParameterValue(TEXT("StormWater"), FLinearColor(Strength, Hs, 0.f, 0.f));
		// docs/far-grain/: the far caps' fixes (M_WaterV4's FarCaps): on, the sea's peak wavelength and group speed (the
		// caps' groups), their size against the lake's 20 kn. -SailingClassicFarCaps draws the far caps as before.
		static SailingArgs::FCachedFlag ClassicFarCapsArg(TEXT("SailingClassicFarCaps"));
		// (The wind sea's peak by the growth law, not the field's mean period: in the Gulf that includes the swell, whose
		// groups would be kilometres long.)
		const double SeaWindMs = Waves->GetParams().WindSpeedKnots * kKnot;
		const double WindSeaTp = FWaveField::TargetPeakPeriod(SeaWindMs, Waves->ReferenceFetch());
		WaterMaterial->SetVectorParameterValue(TEXT("FarCaps"), FarCapsParams(ClassicFarCapsArg.Get(), WindSeaTp / 1.2,
			Waves->GetParams().AirWindKnots() * kKnot, Strength, WhitecapScaleHere()));
	}
	{
		// Sun glow (docs/sun-glow/): M_WaterV4's SunGlow (strength, Hs m): low sun through the crests, looking toward it. The
		// whole drawn sea's significant height near the camera (swell included), against which the shader finds the crests.
		// -SailingClassicSunGlow draws the water as before; -SailingSunGlow=<f> sets the strength for compared stills.
		static SailingArgs::FCachedFlag ClassicSunGlowArg(TEXT("SailingClassicSunGlow"));
		static SailingArgs::FOnce SunGlowParsed;
		static float SunGlowScale = 1.f;
		if (SunGlowParsed.Take())
		{
			SunGlowScale = 1.f;
			FParse::Value(SailingArgs::Dev(), TEXT("SailingSunGlow="), SunGlowScale);
		}
		const float Hs = float(FMath::Max(Waves->SignificantHeightAt(GustCenter.X, GustCenter.Y), 0.1));
		// docs/gpu-water/ part 3: z, the bubbles' glow under the wake (with hull flow; -SailingWakeBubbles=<f> for stills).
		static SailingArgs::FOnce BubblesParsed;
		static float BubbleScale = 1.f;
		if (BubblesParsed.Take())
		{
			BubbleScale = 1.f;
			FParse::Value(SailingArgs::Dev(), TEXT("SailingWakeBubbles="), BubbleScale);
		}
		const float Bubbles = (bGpuWake && bHullFlow) ? FMath::Max(BubbleScale, 0.f) : 0.f;
		WaterMaterial->SetVectorParameterValue(TEXT("SunGlow"), FLinearColor(SunGlowStrength(ClassicSunGlowArg.Get(), SunGlowScale), Hs, Bubbles, StormWaterFade));
	}
	{
		// Waves at the shore (docs/shore-wash/): one wave clock for M_WaterV4's wave train and foam at the bank and for the
		// banks' own sheet of water (M_Ground and M_ShoreEdge read it from MPC_World: ASailingEnvironment). It runs on the
		// render clock (so it stops with the world: photo mode), at the period and height of the sea at the boat.
		// -SailingClassicShore draws the shore as before (the pulsing foam line, the fixed wet band).
		const double Dt = LastShoreRender < 0.0 ? 0.0 : FMath::Clamp(RenderNow - LastShoreRender, 0.0, 0.5);
		LastShoreRender = RenderNow;
		ShoreDrive.Advance(Dt, Waves->SignificantHeightAt(GustCenter.X, GustCenter.Y), Waves->MeanPeriod());
		static SailingArgs::FCachedFlag ClassicShoreArg(TEXT("SailingClassicShore"));
		ShoreWashNow = FLinearColor(float(ShoreDrive.Clock), float(ShoreDrive.Period), float(ShoreDrive.Height), (bV4 && !ClassicShoreArg.Get()) ? 1.f : 0.f);
		WaterMaterial->SetVectorParameterValue(TEXT("ShoreWash"), ShoreWashNow);
		const auto* ShoreGM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
		WaterMaterial->SetVectorParameterValue(TEXT("ShoreResponse"), ShoreContacts && bShoreValid && Tier >= 2 &&
			ShoreWashNow.A > 0.f && ShoreGM ? ShoreGM->GetLake().ShoreResponse : FLinearColor::Transparent);
		static SailingArgs::FCachedFlag DebugShoreArg(TEXT("SailingDebugShore"));
		static int32 ShoreLogged = 0;
		if (DebugShoreArg.Get() && (++ShoreLogged % 120) == 0)
			SAIL_LOG(Display, TEXT("Shore wash: clock %.2f cycles, period %.2f s, height %.3f m, on %.0f"), ShoreWashNow.R, ShoreWashNow.G, ShoreWashNow.B, ShoreWashNow.A);
	}
	if (const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>())
	{
		if (bV4 && GM->GetLake().FileName == TEXT("MiamiBimini"))
		{
			const auto Town = GM->GetLake().Anchor.ToMap({25.727, -79.298});
			WaterMaterial->SetVectorParameterValue(TEXT("SurfAnchor"), FLinearColor(Town.North, Town.East, 0.f, 1.f));
		}
		WaterMaterial->SetScalarParameterValue(TEXT("Rain"), float(GM->GetWeatherState().Rain));
		// Rain hits (docs/rain-hits/, RainHits.h): the rings and stipple by the rain's rate, the tier's sizes and reach.
		// -SailingClassicRainHits keeps the old rings, -SailingRainHits=<gain> scales the new ones, -SailingRainHitsPlan=a,b,c,d
		// sets the tier's plan, -SailingDebugRainHits
		// draws them without the wind and footprint fades and logs the counts.
		static SailingArgs::FCachedFlag ClassicRainHitsArg(TEXT("SailingClassicRainHits"));
		static SailingArgs::FCachedFlag DebugRainHitsArg(TEXT("SailingDebugRainHits"));
		static SailingArgs::FOnce RainHitsParsed;
		static float RainHitsGain = 1.f;
		static bool bRainHitsPlan = false;
		static FLinearColor RainHitsPlan(2.f, 12.f, 1.f, 30.f);
		if (RainHitsParsed.Take())
		{
			RainHitsGain = 1.f;
			FParse::Value(SailingArgs::Dev(), TEXT("SailingRainHits="), RainHitsGain);
			// -SailingRainHitsPlan=<ring sizes>,<ring reach m>,<stipple layers>,<stipple and fizz reach m>: a tier's plan
			// from the command line, for pricing each part (0 sizes: no rings; 0 layers: no near specks; reach 0: no fizz).
			bRainHitsPlan = false;
			FString PlanText;
			TArray<FString> PlanParts;
			if (FParse::Value(SailingArgs::Dev(), TEXT("SailingRainHitsPlan="), PlanText, false) && PlanText.ParseIntoArray(PlanParts, TEXT(",")) == 4)
			{
				RainHitsPlan = FLinearColor(FCString::Atof(*PlanParts[0]), FCString::Atof(*PlanParts[1]), FCString::Atof(*PlanParts[2]), FCString::Atof(*PlanParts[3]));
				bRainHitsPlan = true;
			}
		}
		const int32 HitsTier = int32(USailingSettings::Get()->Quality);
		const FLinearColor Hits = SailingRainHits::Params(GM->GetWeatherState().Rain, ClassicRainHitsArg.Get() || !bV4, RainHitsGain, DebugRainHitsArg.Get());
		WaterMaterial->SetVectorParameterValue(TEXT("RainHits"), Hits);
		WaterMaterial->SetVectorParameterValue(TEXT("RainHitsP"), bRainHitsPlan ? RainHitsPlan : SailingRainHits::TierParams(HitsTier));
		// The rain line (RainLine.h, step 2): the rain's edge on the water where a front carries the rain. Sampled along the
		// front's travel through the camera four times a second; -SailingNoRainLine keeps one rain for the whole water.
		{
			static SailingArgs::FCachedFlag FrontArg(TEXT("SailingRainFront"));
			static SailingArgs::FCachedFlag NoRainLineArg(TEXT("SailingNoRainLine"));
			static SailingArgs::FOnce RainMistParsed;
			static float RainMistGain = 0.f;
			static int32 Probe = 0;
			if (RainMistParsed.Take())
			{
				RainMistGain = FrontArg.Get() ? 1.f : 0.f;
				FParse::Value(SailingArgs::Dev(), TEXT("SailingRainMist="), RainMistGain);
				Probe = 0;
				FParse::Value(SailingArgs::Dev(), TEXT("SailingRainProbe="), Probe);
			}
			const Sailing::FWeatherState& WS = GM->GetWeatherState();
			double EdgeAdvance = 0.0;
			const bool bEnabled = bV4 && !ClassicRainHitsArg.Get();
			if (bEnabled && FrontArg.Get() && WS.Front.bActive && WS.bStormRain && !NoRainLineArg.Get())
			{
				const double Now = GM->GetSimTime();
				const FVector2D CamMapM = SailingFrame::ToMap(GetWorld(), RingCamPos);
				if (!RainLineSamples || Now < RainLineTime || Now - RainLineTime >= 0.25 ||
					(CamMapM - RainLineCamera).SizeSquared() > 25.0 * 25.0)
				{
					RainLineTime = Now;
					RainLineCamera = CamMapM;
					const double DirX = FMath::Cos(FMath::DegreesToRadians(WS.Front.MoveDegrees)), DirY = FMath::Sin(FMath::DegreesToRadians(WS.Front.MoveDegrees));
					const double S0 = CamMapM.X * DirX + CamMapM.Y * DirY;
					auto Sample = [&](double S) { return WS.RainAt(CamMapM.X + (S - S0) * DirX, CamMapM.Y + (S - S0) * DirY, Now); };
					const SailingRainLine::FLine Line = SailingRainLine::FitRainLine(Sample, S0, 3000.0);
					RainLineV = FLinearColor(float(DirX), float(DirY), float(Line.EdgeS), Line.bOn ? float(Line.HalfWidthM) : 0.f);
					const FLinearColor HA = SailingRainHits::Params(Line.RainA, false, RainHitsGain, false), HB = SailingRainHits::Params(Line.RainB, false, RainHitsGain, false);
					RainLineA = FLinearColor(float(Line.RainA), HA.G, HA.B, 0.f);
					RainLineB = FLinearColor(float(Line.RainB), HB.G, HB.B, 0.f);
					if (RainLineSamples % 4 == 0 && (DebugRainHitsArg.Get() || Probe > 0))
					{
						const double Dry = FRotator::ClampAxis(WS.Front.MoveDegrees + (Line.RainA < Line.RainB ? 180.0 : 0.0));
						SAIL_LOG(Display, TEXT("Rain line %s: camera %.3f, fitted %.3f, edge offset %.0f m along travel, half width %.0f m, dry bearing %.1f, wet %.1f, mist %.2f"),
							Line.bOn ? TEXT("on") : TEXT("off"), Sample(S0), SailingRainLine::Amount(Line, S0, WS.Rain),
							Line.bOn ? Line.EdgeS - S0 : 0.0, Line.HalfWidthM, Dry, FRotator::ClampAxis(Dry + 180.0), RainMistGain);
					}
					++RainLineSamples;
				}
				// FGustFront::DistanceAhead translates continuously between fits.
				// Recorded radar has its own clock and motion.
				if (!WS.Day) EdgeAdvance = (Now - RainLineTime) * WS.Front.SpeedMs;
			}
			else
			{
				RainLineSamples = 0;
				RainLineV = FLinearColor(1.f, 0.f, 0.f, 0.f);
			}
			RainLineA.A = bEnabled ? FMath::Max(RainMistGain, 0.f) : 0.f;
			RainLineB.A = bEnabled ? float(FMath::Clamp(Probe, 0, 2)) : 0.f;
			FLinearColor MovingLine = RainLineV;
			MovingLine.B += float(EdgeAdvance);
			WaterMaterial->SetVectorParameterValue(TEXT("RainLine"), MovingLine);
			WaterMaterial->SetVectorParameterValue(TEXT("RainLineA"), RainLineA);
			WaterMaterial->SetVectorParameterValue(TEXT("RainLineB"), RainLineB);
		}
		static int32 RainHitsLogged = 0;
		if (DebugRainHitsArg.Get() && (++RainHitsLogged % 120) == 0)
		{
			const SailingRainHits::FTier HT = SailingRainHits::TierFor(HitsTier);
			SAIL_LOG(Display, TEXT("Rain hits: rain %.2f = %.1f mm/h, gain %.2f, ring drops %.0f /m2/s (%.1f drawn, %d sizes to %.0f m), specks %.0f /m2/s (%.0f drawn, %d layers to %.0f m), far veil %.3f"),
				float(GM->GetWeatherState().Rain), float(SailingRainHits::MmPerHour(GM->GetWeatherState().Rain)), Hits.R, Hits.G,
				float(SailingRainHits::RingsDrawnPerM2S(Hits.G, HT.RingSizes)), HT.RingSizes, HT.RingReachM, Hits.B,
				float(SailingRainHits::SpecksDrawnPerM2S(Hits.B, HT.StippleLayers)), HT.StippleLayers, HT.StippleReachM, float(SailingRainHits::FarVeil(Hits.B)));
		}
	}
}

void AWaterSurface::UpdateGustMap()
{
	const FWindField* Wind = GetWind();
	if (!Wind || !GustMap || !WindFarMap)
	{
		return;
	}
	const double Start = FPlatformTime::Seconds();
	const double T = GetSimTime();
	UpdateWindLevel(NearWind, true, T);
	UpdateWindLevel(FarWind, false, T);
	GustCenter = NearWind.Center;

	// The windrows' direction: the readable wind at the boat, smoothed over minutes (they realign slowly after a shift).
	double From = 0.0, Factor = 1.0;
	Wind->ReadableAt(BoatPos.X, BoatPos.Y, T, From, Factor);
	const FVector2D Down(-FMath::Cos(From), -FMath::Sin(From));
	if (!bWindrowDirSet)
	{
		WindrowDir = Down;
		bWindrowDirSet = true;
	}
	else
	{
		const double A = 1.0 - FMath::Exp(-FMath::Max(T - LastWindrowTime, 0.0) / kWindrowSeconds);
		const FVector2D Blend = WindrowDir + (Down - WindrowDir) * A;
		WindrowDir = Blend.IsNearlyZero() ? Down : Blend.GetSafeNormal();
	}
	LastWindrowTime = T;
	// docs/lake-streaks/: the slicks and windrows follow WindrowDir by cross-fading between two fixed frames, never by
	// turning one (which swung the whole pattern round the map origin, in 10 Hz steps).
	if (!bRowFramesSet)
	{
		RowFrameA = RowFrameB = WindrowDir;
		RowFadeStart = -1e9;
		bRowFramesSet = true;
	}
	else
	{
		StepRowFrames(RowFrameA, RowFrameB, RowFadeStart, WindrowDir, GetRenderTime());
	}
	WindMapCpuSeconds += FPlatformTime::Seconds() - Start;

	// -SailingDumpGust: write the near map's roughness around the boat once as a PGM image, to check what the water shows.
	static SailingArgs::FOnce Dumped;
	if (!Dumped.Taken() && T > 4.0 && FParse::Param(SailingArgs::Dev(), TEXT("SailingDumpGust")))
	{
		Dumped.Take();
		const int32 Res = NearWind.Res;
		const double Texel = NearWind.SizeM / Res;
		const int32 I0 = FMath::RoundToInt(NearWind.Center.X / Texel) - Res / 2, J0 = FMath::RoundToInt(NearWind.Center.Y / Texel) - Res / 2;
		FString Pgm = FString::Printf(TEXT("P2\n%d %d\n255\n"), Res, Res);
		for (int32 R = Res - 1; R >= 0; --R)
		{
			for (int32 C = 0; C < Res; ++C)
			{
				const int32 Slot = (((J0 + R) % Res + Res) % Res) * Res + ((I0 + C) % Res + Res) % Res;
				Pgm += FString::Printf(TEXT("%d "), FMath::Clamp(FMath::RoundToInt(NearWind.Texels[Slot].Rough / 20.f * 255.f), 0, 255));
			}
			Pgm += TEXT("\n");
		}
		FFileHelper::SaveStringToFile(Pgm, *(FPaths::ProjectSavedDir() / TEXT("Bench/gust.pgm")));
	}
}

double AWaterSurface::WindMapCpuSeconds = 0.0;
double AWaterSurface::FarCapCpuSeconds = 0.0;
int32 AWaterSurface::FarCapSlotsHeld = 0;

void AWaterSurface::BindTreeWind()
{
	if (!WindFarMap) return;
	for (TActorIterator<ALakeTerrainActor> It(GetWorld()); It; ++It)
	{
		TArray<UInstancedStaticMeshComponent*> Comps;
		It->GetComponents(Comps);
		for (UInstancedStaticMeshComponent* Comp : Comps)
		{
			for (int32 I = 0; I < Comp->GetNumMaterials(); ++I)
			{
				UMaterialInterface* M = Comp->GetMaterial(I);
				if (!M || Cast<UMaterialInstanceDynamic>(M)) continue;
				const UMaterial* Base = M->GetBaseMaterial();
				if (!Base || !Base->GetName().StartsWith(TEXT("M_Tree"))) continue;
				TObjectPtr<UMaterialInstanceDynamic>& Mid = TreeWindMids.FindOrAdd(M);
				if (!Mid)
				{
					Mid = UMaterialInstanceDynamic::Create(M, this);
					Mid->SetTextureParameterValue(TEXT("WindFar"), WindFarMap);
					Mid->SetVectorParameterValue(TEXT("WindFarRect"), FLinearColor(FarWind.Center.X, FarWind.Center.Y, FarWind.SizeM, 1.f));
					SAIL_LOG(Display, TEXT("Water: trees read the local wind (%s)"), *M->GetName());
				}
				Comp->SetMaterial(I, Mid);
			}
		}
	}
}

void AWaterSurface::UpdateWindLevel(FWindLevel& Level, bool bNear, double T)
{
	const FWindField* Wind = GetWind();
	const int32 Res = Level.Res;
	const double Texel = Level.SizeM / Res;
	const FVector2D Center(FMath::GridSnap(BoatPos.X, Texel), FMath::GridSnap(BoatPos.Y, Texel));
	// A jump of more than a quarter of the map (the start, a teleport) refreshes it all at once; otherwise one strip.
	const bool bAll = !Level.bStarted || FVector2D::Distance(Center, Level.Center) > 0.25 * Level.SizeM;
	Level.bStarted = true;
	Level.Center = Center;
	// World index of the window's first texel along X (u) and Y (v): the window is Res texels centred on the boat.
	const int32 I0 = FMath::RoundToInt(Center.X / Texel) - Res / 2, J0 = FMath::RoundToInt(Center.Y / Texel) - Res / 2;
	const int32 Rows = Res / Level.Strips;
	const int32 RowStart = bAll ? 0 : Level.NextStrip * Rows;
	const int32 RowCount = bAll ? Res : Rows;
	Level.NextStrip = (Level.NextStrip + 1) % Level.Strips;
	// docs/waterspouts/ (first stages): a young spout's marks on the water, in the near map's roughness only (not the
	// direction, not the slow speed, never the boats' wind): a dark ragged patch round a calmer centre, then spiral bands.
	// Nothing is read with no spout alive or under -SailingClassicWaterspout.
	const Sailing::FWaterspoutLook* SpoutLookV = bNear ? SailingSpoutLookArgs::Get() : nullptr;
	const Sailing::FWaterspoutField* SpoutsV = SpoutLookV && Wind->GetSpouts().Num > 0 ? &Wind->GetSpouts() : nullptr;
	const double SpoutMarkScale = SailingSpoutLookArgs::DebugLevel() >= 2 ? 3.0 : 1.0;
	ParallelFor(RowCount, [&](int32 K)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_WindMapRows); // docs/frame-pacing/: named for traces
		const int32 IY = J0 + RowStart + K;
		const int32 SlotY = (IY % Res + Res) % Res;
		for (int32 C = 0; C < Res; ++C)
		{
			const int32 IX = I0 + C;
			const int32 SlotX = (IX % Res + Res) % Res;
			const double WX = (IX + 0.5) * Texel, WY = (IY + 0.5) * Texel;
			double Speed, DX, DY;
			if (bNear)
			{
				// The full wind at 10 m: puffs, cells, fine turbulence, shifts, lee, the gust front, and a waterspout's swirl
				// (SceneVelocityAt: drawn even when the spout is kept off the boats, docs/waterspouts/).
				const Vec3 V = Wind->SceneVelocityAt(Vec3(WX, WY, 10.0), T);
				Speed = FMath::Sqrt(V.X * V.X + V.Y * V.Y);
				DX = Speed > 1e-3 ? V.X / Speed : 1.0;
				DY = Speed > 1e-3 ? V.Y / Speed : 0.0;
			}
			else
			{
				// Far off only what reads at that range: the puffs and slow shifts, the lee, the front's outflow.
				double From = 0.0, Factor = 1.0;
				Wind->ReadableAt(WX, WY, T, From, Factor);
				Speed = Wind->MeanSurfaceRoughnessAt(WX, WY, T) * 8.0 * Factor;
				DX = -FMath::Cos(From);
				DY = -FMath::Sin(From);
			}
			double RoughSpeed = Speed;
			if (SpoutsV)
			{
				for (int32 Sp = 0; Sp < SpoutsV->Num; ++Sp)
				{
					const Sailing::FSpoutMark Mark = Sailing::SpoutLook::MarkAt(SpoutsV->Spouts[Sp], *SpoutLookV, WX, WY, T);
					RoughSpeed = RoughSpeed * (1.0 - Mark.Calm) + SpoutMarkScale * Mark.Add;
				}
			}
			FWindTexel& X = Level.Texels[SlotY * Res + SlotX];
			if (X.IX != IX || X.IY != IY)
			{
				// Newly in view: it starts settled.
				X.IX = IX;
				X.IY = IY;
				X.Rough = float(RoughSpeed);
				X.Slow = float(Speed);
			}
			else
			{
				const double Dt = FMath::Max(T - X.T, 0.0);
				const double Tau = RoughSpeed > X.Rough ? kRiseSeconds : kFallSeconds;
				X.Rough += float((RoughSpeed - X.Rough) * (1.0 - FMath::Exp(-Dt / Tau)));
				X.Slow += float((Speed - X.Slow) * (1.0 - FMath::Exp(-Dt / kSlowSeconds)));
			}
			X.T = T;
			X.DirX = float(DX);
			X.DirY = float(DY);
			// BGRA: R the roughness the water shows (speed / 20 m/s, so 2.5 x it is the old speed / 8 scale), G and B the
			// local downwind direction (X, Y), A (linear in an sRGB texture) the slow speed / 20 m/s.
			uint8* Px = &Level.Pixels[(SlotY * Res + SlotX) * 4];
			Px[0] = EncodeSrgb(0.5f + 0.5f * X.DirY);
			Px[1] = EncodeSrgb(0.5f + 0.5f * X.DirX);
			Px[2] = EncodeSrgb(FMath::Clamp(X.Rough / 20.f, 0.f, 1.f));
			Px[3] = uint8(FMath::Clamp(FMath::RoundToInt(X.Slow / 20.f * 255.f), 0, 255));
		}
	});
	// docs/lake-streaks/: the water is handed whole passes, not strips. When a pass completes (the strip index has come
	// round, or the map was refilled at once), the pass it showed becomes the previous one and this pass the newest; the
	// material blends from one to the other over the time a pass takes (WindBlend), so nothing ticks.
	// -SailingClassicWindMap draws each strip as it is written, as before.
	UTexture2D* NextTex = bNear ? GustMap.Get() : WindFarMap.Get();
	UTexture2D* PrevTex = bNear ? GustPrevMap.Get() : WindFarPrevMap.Get();
	static SailingArgs::FCachedFlag ClassicWindMapArg(TEXT("SailingClassicWindMap"));
	if (ClassicWindMapArg.Get())
	{
		Upload(NextTex, Level.Pixels, Res);
		Level.ShownCenter = Center;
		Level.bKeyed = false;
		return;
	}
	if (bAll || Level.NextStrip == 0 || !Level.bKeyed)
	{
		const double Now = GetRenderTime();
		const bool bRestart = bAll || !Level.bKeyed;
		Upload(PrevTex, bRestart ? Level.Pixels : Level.Shown, Res);
		Level.Shown = Level.Pixels;
		Upload(NextTex, Level.Shown, Res);
		Level.KeyPeriod = bRestart ? 0.1 * Level.Strips : FMath::Clamp(Now - Level.KeyTime, 0.05, 5.0);
		Level.KeyTime = bRestart ? Now - Level.KeyPeriod : Now; // a restart shows the new pass at once
		Level.ShownCenter = Center;
		Level.bKeyed = true;
	}
}

float AWaterSurface::RowFadeAt(double Now) const
{
	return float(FMath::Clamp((Now - RowFadeStart) / kRowFadeSeconds, 0.0, 1.0));
}

double AWaterSurface::DetailAhead(FDetailClock& Clock, double RenderNow, double FallbackDt)
{
	// The next frame's length, predicted from the render clock's steps smoothed over about six frames: the last step
	// alone doubled the error on the PC's traces (frame times alternate), no prediction lags a frame. A repeated time
	// (the world held) or one that went back leaves the estimate alone; a long step counts as one detail step.
	const double Step = RenderNow - Clock.LastRender;
	if (Clock.LastRender >= 0.0 && Step > 0.0)
	{
		const double D = FMath::Min(Step, kDetailStepSeconds);
		Clock.StepSmooth = Clock.StepSmooth < 0.0 ? D : Clock.StepSmooth + 0.15 * (D - Clock.StepSmooth);
	}
	Clock.LastRender = RenderNow;
	const double Predict = Clock.StepSmooth >= 0.0 ? Clock.StepSmooth : FallbackDt;
	return RenderNow + FMath::Clamp(Predict, 0.0, kDetailStepSeconds);
}

bool AWaterSurface::DetailNeedsRestart(bool bHaveFrames, double PrevTime, double NextTime, double Ahead)
{
	// Tested on Ahead (up to a step past the clock): the older frame can be past the clock now, so testing the clock
	// against it would evaluate two frames on the game thread every time the pair advanced early. Four steps past the
	// newer frame = the old guard's three past it on the clock, plus Ahead's lead.
	return !bHaveFrames || Ahead < PrevTime - 1e-6 || Ahead > NextTime + 4.0 * kDetailStepSeconds;
}

bool AWaterSurface::StepRowFrames(FVector2D& A, FVector2D& B, double& FadeStart, const FVector2D& Dir, double Now)
{
	if (Now - FadeStart < kRowFadeSeconds) return false; // one cross-fade at a time
	const double Turn = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2D::DotProduct(B.GetSafeNormal(), Dir.GetSafeNormal()), -1.0, 1.0)));
	if (Turn < kRowTurnDegrees) return false;
	A = B;
	B = Dir.GetSafeNormal();
	FadeStart = Now;
	return true;
}

void AWaterSurface::UpdateWakeMap(float DeltaSeconds)
{
	if (!WakeMap)
	{
		return;
	}
	// Trail of stern positions.
	for (FWakePoint& P : WakeTrail) P.Age += DeltaSeconds;
	WakeTrail.RemoveAll([](const FWakePoint& P) { return P.Age > kTrailSeconds; });
	const FVector2D Fwd(FMath::Cos(BoatHeading), FMath::Sin(BoatHeading));
	const FVector2D Stern = BoatPos - Fwd * 3.0f;
	TrailTimer -= DeltaSeconds;
	if (TrailTimer <= 0.f)
	{
		WakeTrail.Add({ Stern, 0.f, BoatSpeed });
		TrailTimer = 0.1f;
	}

	const float Texel = kWakeSizeM / kWakeRes;
	WakeCenter = FVector2D(FMath::GridSnap(BoatPos.X, Texel), FMath::GridSnap(BoatPos.Y, Texel));
	const FVector2D Center = WakeCenter;
	const FVector2D Side(-Fwd.Y, Fwd.X);
	const float SpeedFactor = FMath::Clamp((BoatSpeed - 0.5f) / 3.0f, 0.f, 1.f);
	const FVector2D Bow = BoatPos + Fwd * 3.3f;
	const FVector2D Origin = Center - FVector2D(kWakeSizeM * 0.5f, kWakeSizeM * 0.5f);

	// Turbulent wake: stamp each trail segment into the texels it can reach (a widening, fading band).
	TArray<float> Foam;
	Foam.SetNumZeroed(kWakeRes * kWakeRes);
	for (int32 I = 1; I < WakeTrail.Num(); ++I)
	{
		const FWakePoint& PA = WakeTrail[I - 1];
		const FWakePoint& PB = WakeTrail[I];
		const float Speed = 0.5f * (PA.Speed + PB.Speed);
		const float Age = 0.5f * (PA.Age + PB.Age);
		// A small boat's wake is a faint, broken trail of bubbles that is gone a few lengths astern; what lasts is a
		// smooth slick, not foam (Phase 8: RH-004, TXL-005, J22-H-006 from a drone; the blind test's ILCA frame).
		const float Strength = FMath::Clamp((Speed - 0.5f) / 3.f, 0.f, 1.f) * FMath::Exp(-Age / 2.f) * 0.3f;
		if (Strength < 0.01f) continue;
		const float Width = 0.35f + 0.06f * Age * FMath::Max(Speed, 0.5f);
		const float Reach = 2.5f * Width;
		const FVector2D A = PA.Pos, AB = PB.Pos - PA.Pos;
		const float Len2 = AB.SizeSquared();
		const int32 X0 = FMath::Max(0, FMath::FloorToInt((FMath::Min(A.X, PB.Pos.X) - Reach - Origin.X) / Texel));
		const int32 X1 = FMath::Min(kWakeRes - 1, FMath::CeilToInt((FMath::Max(A.X, PB.Pos.X) + Reach - Origin.X) / Texel));
		const int32 Y0 = FMath::Max(0, FMath::FloorToInt((FMath::Min(A.Y, PB.Pos.Y) - Reach - Origin.Y) / Texel));
		const int32 Y1 = FMath::Min(kWakeRes - 1, FMath::CeilToInt((FMath::Max(A.Y, PB.Pos.Y) + Reach - Origin.Y) / Texel));
		for (int32 Y = Y0; Y <= Y1; ++Y)
		{
			for (int32 X = X0; X <= X1; ++X)
			{
				const FVector2D P(Origin.X + (X + 0.5f) * Texel, Origin.Y + (Y + 0.5f) * Texel);
				const float T = Len2 > 1e-6f ? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / Len2, 0.f, 1.f) : 0.f;
				const float D2 = FVector2D::DistSquared(P, A + AB * T);
				float& F = Foam[Y * kWakeRes + X];
				F = FMath::Max(F, Strength * FMath::Exp(-D2 / (Width * Width)));
			}
		}
	}

	// Kelvin wake arms (19.5 degrees each side) and the bow wave, near the bow only.
	if (SpeedFactor > 0.f)
	{
		const float Range = 22.f;
		const int32 X0 = FMath::Max(0, FMath::FloorToInt((Bow.X - Range - Origin.X) / Texel)), X1 = FMath::Min(kWakeRes - 1, FMath::CeilToInt((Bow.X + Range - Origin.X) / Texel));
		const int32 Y0 = FMath::Max(0, FMath::FloorToInt((Bow.Y - Range - Origin.Y) / Texel)), Y1 = FMath::Min(kWakeRes - 1, FMath::CeilToInt((Bow.Y + Range - Origin.Y) / Texel));
		for (int32 Y = Y0; Y <= Y1; ++Y)
		{
			for (int32 X = X0; X <= X1; ++X)
			{
				const FVector2D R(Origin.X + (X + 0.5f) * Texel - Bow.X, Origin.Y + (Y + 0.5f) * Texel - Bow.Y);
				const float Along = FVector2D::DotProduct(R, Fwd);
				const float Across = FMath::Abs(FVector2D::DotProduct(R, Side));
				float& F = Foam[Y * kWakeRes + X];
				if (Along < 0.f)
				{
					const float Behind = -Along;
					const float Arm = Behind * 0.3536f + 0.9f; // tan(19.47 deg), starting at the beam
					const float Band = (Across - Arm) / (0.25f + 0.02f * Behind);
					F = FMath::Max(F, SpeedFactor * SpeedFactor * 0.35f * FMath::Exp(-Band * Band) * FMath::Exp(-Behind / 10.f));
				}
				const float BowBand = (Along + 0.6f) / 0.9f;
				const float SideBand = (Across - 1.05f) / 0.45f;
				F = FMath::Max(F, SpeedFactor * 0.5f * FMath::Exp(-BowBand * BowBand - SideBand * SideBand));
			}
		}
	}

	for (int32 I = 0; I < kWakeRes * kWakeRes; ++I)
	{
		const uint8 V = EncodeSrgb(Foam[I]);
		uint8* Px = &WakePixels[I * 4];
		Px[0] = V; Px[1] = V; Px[2] = V; Px[3] = 255;
	}
	Upload(WakeMap, WakePixels, kWakeRes);
}

int32 AWaterSurface::FoamMemoryCells(bool bClassic, int32 InTier, bool bUltra)
{
	if (bClassic || InTier < 1) return 0;
	return FFoamMemory::CellsForTier(bUltra ? 3 : InTier);
}

void AWaterSurface::UpdateFoamMemory(const FDetailUploadPtr& Done)
{
	// Foam memory (docs/foam-memory/). Upload the last step if it is done; then step again from this detail frame.
	if (bFoamMemoryPending && PendingFoamMemory.IsReady())
	{
		FFoamFrame Frame = PendingFoamMemory.Consume();
		bFoamMemoryPending = false;
		// An empty layer (calm water, or the foam all faded) is not uploaded and its rect's w is 0: M_WaterV4 skips the read
		// on that per-frame value, so a calm marina pays nothing for the layer.
		bFoamMemoryEmpty = Frame.Peak < 1e-3f;
		if (Frame.N > 0 && WaterMaterial && bFoamMemoryEmpty)
		{
			WaterMaterial->SetVectorParameterValue(TEXT("FoamMemoryRect"), FLinearColor(Frame.X0, Frame.Y0, Frame.Size, 0.f));
		}
		else if (Frame.N > 0 && WaterMaterial)
		{
			if (!FoamMemoryMap || FoamMemoryMap->GetSizeX() != Frame.N)
			{
				FoamMemoryMap = MakeFloatMap(Frame.N, Frame.N, PF_FloatRGBA, false);
				WaterMaterial->SetTextureParameterValue(TEXT("FoamMemory"), FoamMemoryMap);
			}
			UploadHalfs(FoamMemoryMap, Frame.Pixels, Frame.N, Frame.N, 4);
			WaterMaterial->SetVectorParameterValue(TEXT("FoamMemoryRect"), FLinearColor(Frame.X0, Frame.Y0, Frame.Size, 1.f));
		}
	}
	static SailingArgs::FCachedFlag NoFoamMemoryArg(TEXT("SailingNoFoamMemory"));
	int32 Cells = FoamMemoryCells(NoFoamMemoryArg.Get() || !bV4, Tier, USailingSettings::Get()->Quality == ESailingQuality::Ultra);
	// -SailingFoamMemoryCells=<64..1024> (measuring: High's 384 against its default 256), whole lattice blocks of 8.
	static SailingArgs::FOnce CellsParsed;
	static int32 CellsArg = 0;
	if (CellsParsed.Take())
	{
		CellsArg = 0;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingFoamMemoryCells="), CellsArg);
		if (CellsArg > 0) CellsArg = FMath::Clamp(CellsArg / 8 * 8, 64, 1024);
	}
	if (Cells > 0 && CellsArg > 0) Cells = CellsArg;
	if (Cells <= 0)
	{
		if (WaterMaterial) WaterMaterial->SetVectorParameterValue(TEXT("FoamMemoryRect"), FLinearColor(0.f, 0.f, 256.f, 0.f));
		FoamMemoryState.Reset();
		bFoamMemoryEmpty = true;
		return;
	}
	if (bFoamMemoryPending || !Done || Done->JCap.empty() || Done->N <= 0) return;
	// At the layer's rate (10 Hz; -SailingFoamMemoryHz=<2..30> for the worker-time comparison) on the render clock (the world
	// held: no step, so the lines don't wander under a still).
	static SailingArgs::FOnce HzParsed;
	static double ArgStepSeconds = FFoamMemory::kStepSeconds;
	static bool bHzGiven = false;
	if (HzParsed.Take())
	{
		float Hz = float(1.0 / FFoamMemory::kStepSeconds);
		bHzGiven = FParse::Value(SailingArgs::Dev(), TEXT("SailingFoamMemoryHz="), Hz); // measuring
		ArgStepSeconds = 1.0 / FMath::Clamp(double(Hz), 2.0, 30.0);
	}
	// docs/frigate-teeth/: a long hull's wash is laid into this layer as she goes; at 10 Hz and 9 kn its edge moves on
	// 0.46 m a step. sailing.FoamWashFast 1 steps the layer at the wake grid's own 30 Hz while she is under way
	// (FFoamMemory::WashStepSeconds: a third of the jump). Off by default: three times the uploads cost the PC 4 fps of
	// 76. -SailingFoamMemoryHz=<2..30> sets the rate whatever the boat.
	const bool bWashFit = FoamWashFitOn();
	const double StepSeconds = bHzGiven ? ArgStepSeconds : FFoamMemory::WashStepSeconds(FoamWashFastOn() && bLongHull, double(BoatSpeed));
	// Idle: no cap breaks anywhere (every band's threshold is the calm sentinel) and nothing is left to fade: no step, no
	// upload (a boat's wash in calm water is the wake grid's and W4's foam grid's, not this layer's).
	if (bFoamMemoryEmpty && CapThrSmooth[0] < -0.5f && CapThrSmooth[1] < -0.5f && CapThrSmooth[2] < -0.5f && CapThrSmooth[3] < -0.5f)
	{
		FoamMemoryStepAt = -1.0;
		return;
	}
	const double Now = GetRenderTime();
	const double Dt = FoamMemoryStepAt < 0.0 ? StepSeconds : Now - FoamMemoryStepAt;
	if (FoamMemoryStepAt >= 0.0 && Now >= FoamMemoryStepAt && Dt < 0.999 * StepSeconds) return;
	FoamMemoryStepAt = Now;
	if (!FoamMemoryState || FoamMemoryState->Size() != Cells)
	{
		FoamMemoryState = MakeShared<FFoamMemory, ESPMode::ThreadSafe>();
		FoamMemoryState->Init(Cells);
	}
	const FVector CamCm = UGameplayStatics::GetPlayerCameraManager(this, 0) ? UGameplayStatics::GetPlayerCameraManager(this, 0)->GetCameraLocation() : GetActorLocation();
	const FVector2D Cam = SailingFrame::ToMap(GetWorld(), CamCm);
	FFoamMemoryParams P;
	P.CapTarget = Done->CapTarget;
	// The air's mean wind (what blows the foam: M_WaterV4's WindParams.z), not the sea's (a blow sea's is stronger).
	const FWaveField* Field = GetWaves();
	P.WindMs = Field ? Field->GetParams().AirWindKnots() * kKnot : 0.0;
	if (const FWindField* Wind = GetWind())
	{
		// The sea's mean wind sets the streaks' direction (as M_WaterV4's patterns: WindParams); the drift is W4's, at the camera.
		const float From = FMath::DegreesToRadians(Wind->GetParams().FromDegrees);
		P.DownwindX = -FMath::Cos(From);
		P.DownwindY = -FMath::Sin(From);
		const Vec3 V = Wind->VelocityAt(Vec3(Cam.X, Cam.Y, 10.0), Now);
		P.DriftX = V.X * 0.035;
		P.DriftY = V.Y * 0.035;
	}
	// A paused or hitched frame: at most half a second of foam (FFoamMemory::Step's own cap).
	const double StepDt = FMath::Clamp(Dt, 0.0, 0.5);
	if (StepDt <= 0.0) return;
	TSharedPtr<FFoamMemory, ESPMode::ThreadSafe> M = FoamMemoryState;
	const FDetailUploadPtr D = Done;
	// The caps' thresholds by vertex spacing, as M_WaterV4's capSolved (CapCal, CapCalFar: eased on the game thread).
	const float CapThrNow[4] = { CapThrSmooth[0], CapThrSmooth[1], CapThrSmooth[2], CapThrSmooth[3] };
	TSharedPtr<const TArray<float>, ESPMode::ThreadSafe> WakeF = WakeFoamPixels;
	const FVector2D WakeO = WakeFoamOrigin;
	const float WakeC = WakeFoamCell;
	const int32 WakeN = WakeFoamN;
	bFoamMemoryPending = true;
	PendingFoamMemory = Async(EAsyncExecution::ThreadPool, [M, D, Cam, P, StepDt, Thr0 = CapThrNow[0], Thr1 = CapThrNow[1], Thr2 = CapThrNow[2], Thr3 = CapThrNow[3], WakeF, WakeO, WakeC, WakeN, bWashFit]() -> FFoamFrame
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_WaterFoamMemory);
		FFoamMemory& F = *M;
		const int32 N = F.Size();
		const double Cell = F.CellSize();
		// The long trains' fold and the cap threshold on a lattice every 8 m over the layer (they change over tens of metres),
		// each at the vertex spacing the mesh has there (M_WaterV4: max(0.5, dist / 64)), as the solve and the shader take them.
		constexpr int32 kLat = 8;
		const int32 LN = N / kLat + 2;
		int32 GX0 = 0, GY0 = 0;
		F.NextOrigin(Cam.X, Cam.Y, GX0, GY0);   // over the grid the step will source (it recentres only now and then)
		const double LX0 = GX0 * Cell, LY0 = GY0 * Cell;
		TArray<float> LatJ, LatThr;
		LatJ.SetNumUninitialized(LN * LN);
		LatThr.SetNumUninitialized(LN * LN);
		{
			double Spacings[4], Fades[4];
			for (int32 K = 0; K < 4; ++K)
			{
				Spacings[K] = 0.5 * double(1 << K);
				Fades[K] = FMath::Clamp(1.0 - 64.0 * Spacings[K] / 900.0, 0.0, 1.0);
			}
			const bool bTrains = D->LongTrains.Num() > 0;
			const FWaveDetail::FLongJacobians LongJ(D->LongTrains.GetData(), D->LongTrains.Num(), D->TrainOmegaMax, D->TrainChop, Spacings, Fades, 4);
			const float Thrs[4] = { Thr0, Thr1, Thr2, Thr3 };
			for (int32 A = 0; A < LN; ++A)
				for (int32 B = 0; B < LN; ++B)
				{
					const double X = LX0 + A * kLat * Cell, Y = LY0 + B * kLat * Cell;
					const double Dist = FMath::Sqrt(FMath::Square(X - Cam.X) + FMath::Square(Y - Cam.Y));
					const double SpK = FMath::Clamp(FMath::Log2(FMath::Max(Dist / 64.0, 0.5) / 0.5), 0.0, 2.999);
					const int32 K0 = FMath::FloorToInt(SpK);
					const double W = SpK - K0;
					double Jl[4] = { 1.0, 1.0, 1.0, 1.0 };
					if (bTrains) LongJ.Evaluate(X, Y, D->CapTime, Jl);
					LatJ[A * LN + B] = float(FMath::Lerp(Jl[K0], Jl[K0 + 1], W));
					// A band still calm (FWaveDetail's sentinel, under -0.5) keeps the point calm: never blend it into a threshold.
					LatThr[A * LN + B] = (Thrs[K0] < -0.5f || Thrs[K0 + 1] < -0.5f) ? -1.f : FMath::Lerp(Thrs[K0], Thrs[K0 + 1], float(W));
				}
		}
		const int32 DN = D->N;
		const float Tile = D->Tile;
		const float Ks = FMath::Min(D->CapShort, 2.f);
		const float FoldScale = D->FoldScale;
		auto Lattice = [&](const TArray<float>& V, double X, double Y)
		{
			const double U = FMath::Clamp((X - LX0) / (kLat * Cell), 0.0, LN - 1.001), Vv = FMath::Clamp((Y - LY0) / (kLat * Cell), 0.0, LN - 1.001);
			const int32 A = FMath::FloorToInt(U), B = FMath::FloorToInt(Vv);
			const float FA = float(U - A), FB = float(Vv - B);
			const float Top = FMath::Lerp(V[A * LN + B], V[A * LN + B + 1], FB), Bot = FMath::Lerp(V[(A + 1) * LN + B], V[(A + 1) * LN + B + 1], FB);
			return FMath::Lerp(Top, Bot, FA);
		};
		// The caps' cover at a point: the chop's whitecap Jacobian (nearest texel, as W4's foam grid) times the long chop's and
		// the long trains', folded at the drawn scale, against the threshold there (the shader's 0.05 ramp).
		auto Source = [&](double X, double Y) -> float
		{
			const int32 DR = ((FMath::FloorToInt(float(X / Tile * DN)) % DN) + DN) % DN;
			const int32 DC = ((FMath::FloorToInt(float(Y / Tile * DN)) % DN) + DN) % DN;
			float Jd = 1.f - Ks * (1.f - D->JCap[DR * DN + DC]);
			if (D->LongN > 0)
			{
				double GX, GY;
				FWaveDetail::ToGrid(D->LongSpec, X, Y, GX, GY);
				Jd *= 1.f - Ks * (1.f - float(FWaveDetail::SampleCapJ(D->LongCap, GX, GY)));
			}
			const float Jt = 1.f - FoldScale * (1.f - Lattice(LatJ, X, Y) * Jd);
			const float Thr = Lattice(LatThr, X, Y);
			if (Thr < -0.25f) return 0.f;   // FWaveDetail::CapThreshold: calm water, nothing breaks (a calm corner blends past -0.25)
			return FMath::Clamp((Thr - Jt) / 0.05f + 0.5f, 0.f, 1.f);
		};
		// The boats' wash (the wake grid's foam, as W4's foam grid takes it).
		// docs/frigate-teeth/: read between the grid's cells (FFoamMemory::WashAt), not from the nearest: a long hull's grid
		// has cells of 0.75 to 1.5 m, which the layer's 1 m cells copied as blocks with a stair-stepped edge.
		auto Wash = [&](double X, double Y) -> float
		{
			if (!WakeF || WakeN <= 0) return 0.f;
			return FFoamMemory::WashAt(WakeF->GetData() + 1, 4, WakeN, WakeO.X, WakeO.Y, WakeC, X, Y, bWashFit);
		};
		auto Rows = [](int32 Count, auto&& Fn) { ParallelFor(Count, [&Fn](int32 R) { Fn(R); }, EParallelForFlags::BackgroundPriority); };
		F.Step(StepDt, Cam.X, Cam.Y, P, Source, Wash, 1, Rows);
		FFoamFrame Out;
		Out.N = N;
		Out.Pixels.SetNumZeroed(N * N * 4);
		const std::vector<float>& Foam = F.Foam();
		const std::vector<float>& Fresh = F.Fresh();
		// RGBA: R foam, G freshness, B and A spare.
		float Peak = 0.f;
		for (int32 I = 0; I < N * N; ++I)
		{
			Out.Pixels[4 * I + 0] = Foam[I];
			Out.Pixels[4 * I + 1] = Fresh[I];
			Peak = FMath::Max(Peak, FMath::Max(Foam[I], Fresh[I]));
		}
		Out.Peak = Peak;
		Out.X0 = float(F.OriginX());
		Out.Y0 = float(F.OriginY());
		Out.Size = float(N * Cell);
		return Out;
	});
}

void AWaterSurface::UpdateFoamGrid(const FDetailUploadPtr& Done)
{
	// W4 (docs/water-4). Upload the last step if it is done; then step again from this detail frame.
	if (bFoamPending && PendingFoam.IsReady())
	{
		FFoamFrame Frame = PendingFoam.Consume();
		bFoamPending = false;
		if (Frame.N > 0 && WaterMaterial)
		{
			if (!FoamGridMap || FoamGridMap->GetSizeX() != Frame.N)
			{
				FoamGridMap = MakeFloatMap(Frame.N, Frame.N, PF_R32_FLOAT, false);
				WaterMaterial->SetTextureParameterValue(TEXT("FoamGrid"), FoamGridMap);
			}
			UploadFloats(FoamGridMap, Frame.Pixels, Frame.N, Frame.N, 1);
			WaterMaterial->SetVectorParameterValue(TEXT("FoamGridRect"), FLinearColor(Frame.X0, Frame.Y0, Frame.Size, 1.f));
		}
	}
	static SailingArgs::FCachedFlag NoFoamGridArg(TEXT("SailingNoFoamGrid"));
	if (NoFoamGridArg.Get() || Tier < 1)
	{
		if (WaterMaterial) WaterMaterial->SetVectorParameterValue(TEXT("FoamGridRect"), FLinearColor(0.f, 0.f, 64.f, 0.f));
		return;
	}
	if (bFoamPending || !Done || Done->JCap.empty() || Done->N <= 0) return;
	// At the short waves' 30 Hz (the caps it takes in change at that rate; the residual foam fades and drifts over seconds).
	const double FoamNow = GetRenderTime();
	if (FoamStepAt >= 0.0 && FoamNow >= FoamStepAt && FoamNow - FoamStepAt < 0.999 * kDetailStep) return;
	FoamStepAt = FoamNow;
	if (!FoamState) FoamState = MakeShared<FFoamGrid, ESPMode::ThreadSafe>();
	const FVector CamCm = UGameplayStatics::GetPlayerCameraManager(this, 0) ? UGameplayStatics::GetPlayerCameraManager(this, 0)->GetCameraLocation() : GetActorLocation();
	const FVector2D Cam = SailingFrame::ToMap(GetWorld(), CamCm);
	const double T = GetRenderTime();
	FVector2D Drift = FVector2D::ZeroVector;
	if (const FWindField* Wind = GetWind())
	{
		// Foam drifts with the surface: the wind drift is about 3% of the wind speed (Wu 1975), plus the Stokes drift the
		// small waves add; 3.5% here.
		const Vec3 V = Wind->VelocityAt(Vec3(Cam.X, Cam.Y, 10.0), T);
		Drift = FVector2D(V.X, V.Y) * 0.035;
	}
	TSharedPtr<FFoamGrid, ESPMode::ThreadSafe> G = FoamState;
	const FDetailUploadPtr D = Done;
	const float Thr = Done->CapThr[0];
	bFoamPending = true;
	TSharedPtr<const TArray<float>, ESPMode::ThreadSafe> WakeF = WakeFoamPixels;
	const FVector2D WakeO = WakeFoamOrigin;
	const float WakeC = WakeFoamCell;
	const int32 WakeN = WakeFoamN;
	PendingFoam = Async(EAsyncExecution::ThreadPool, [G, D, Cam, T, Drift, Thr, WakeF, WakeO, WakeC, WakeN]() -> FFoamFrame
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_WaterFoamGrid);
		FFoamGrid& F = *G;
		const int32 N = F.N;
		if (F.F.Num() != N * N) F.F.Init(0.f, N * N);
		const double Dt = F.LastTime < 0.0 ? 0.0 : FMath::Clamp(T - F.LastTime, 0.0, 0.25);
		F.LastTime = T;
		// Recentre on the camera in whole cells (the foam stays put in the world).
		const int32 NX = FMath::FloorToInt(Cam.X / F.Cell) - N / 2, NY = FMath::FloorToInt(Cam.Y / F.Cell) - N / 2;
		const int32 SX = NX - F.OX, SY = NY - F.OY;
		TArray<float> Next;
		Next.Init(0.f, N * N);
		// Residual foam fades with an e-folding time of about 4 s (Monahan and Lu 1990: stage-B whitecaps; Callaghan,
		// de Leeuw, Cohen and O'Dowd 2008 give 2-6 s from video, longer for bigger breakers).
		const float Keep = float(FMath::Exp(-Dt / 4.0));
		// Moved with the drift (semi-Lagrangian: each cell takes the foam from upwind, bilinear): a cap's patch trails off
		// downwind as it fades, and M_WaterV4 draws it through the streak pattern along the wind.
		const float BX = float(-Drift.X * Dt / F.Cell), BY = float(-Drift.Y * Dt / F.Cell);
		auto Old = [&F, N](int32 R, int32 C) { return (R >= 0 && R < N && C >= 0 && C < N) ? F.F[R * N + C] : 0.f; };
		for (int32 R = 0; R < N; ++R)
			for (int32 C = 0; C < N; ++C)
			{
				const float SR = float(R + SX) + BX, SC = float(C + SY) + BY;
				const int32 R0 = FMath::FloorToInt(SR), C0 = FMath::FloorToInt(SC);
				const float FR = SR - R0, FC = SC - C0;
				const float V = FMath::Lerp(FMath::Lerp(Old(R0, C0), Old(R0, C0 + 1), FC), FMath::Lerp(Old(R0 + 1, C0), Old(R0 + 1, C0 + 1), FC), FR);
				Next[R * N + C] = V * Keep;
			}
		F.OX = NX;
		F.OY = NY;
		// The caps feed it: the whitecap Jacobian of the chop (as M_WaterV4's jd, with the drawn fold scale) against the
		// nearest solved threshold, the long trains' fold left out (they fold in tens of metres, the grid holds 64).
		const int32 DN = D->N;
		const float Tile = D->Tile;
		const float Ks = FMath::Min(D->CapShort, 2.f);
		// Each column's detail and wake columns, worked out once for every row.
		TArray<int32> DCs, WCs;
		DCs.SetNumUninitialized(N);
		WCs.SetNumUninitialized(N);
		for (int32 C = 0; C < N; ++C)
		{
			const double Y = (F.OY + C + 0.5) * F.Cell;
			DCs[C] = ((FMath::FloorToInt(float(Y / Tile * DN)) % DN) + DN) % DN;
			WCs[C] = WakeN > 0 ? FMath::FloorToInt(float((Y - WakeO.Y) / WakeC)) : -1;
		}
		for (int32 R = 0; R < N; ++R)
		{
			const double X = (F.OX + R + 0.5) * F.Cell;
			const int32 DR = ((FMath::FloorToInt(float(X / Tile * DN)) % DN) + DN) % DN;
			const int32 WR = WakeN > 0 ? FMath::FloorToInt(float((X - WakeO.X) / WakeC)) : -1;
			const bool bWakeRow = WakeF && WR >= 0 && WR < WakeN;
			for (int32 C = 0; C < N; ++C)
			{
				float Jd = 1.f - Ks * (1.f - D->JCap[DR * DN + DCs[C]]);
				if (D->LongN > 0)
				{
					double GX, GY;
					FWaveDetail::ToGrid(D->LongSpec, X, (F.OY + C + 0.5) * F.Cell, GX, GY);
					Jd *= 1.f - Ks * (1.f - float(FWaveDetail::SampleCapJ(D->LongCap, GX, GY)));
				}
				const float Jt = 1.f - D->FoldScale * (1.f - Jd);
				float Src = FMath::Clamp((Thr - Jt) / 0.05f + 0.5f, 0.f, 1.f);
				// The boats' wash (the wake grid's foam, as M_WaterV4's wakeBreak without its bubble pattern).
				const int32 WC = WCs[C];
				if (bWakeRow && WC >= 0 && WC < WakeN) Src = FMath::Max(Src, FMath::Clamp((*WakeF)[4 * (WR * WakeN + WC) + 1] * 2.f - 0.4f, 0.f, 1.f) * 0.85f);
				float& V = Next[R * N + C];
				V = FMath::Max(V, Src);
			}
		}
		F.F = Next;
		FFoamFrame Out;
		Out.Pixels = MoveTemp(Next);
		Out.N = N;
		Out.X0 = float(F.OX * F.Cell);
		Out.Y0 = float(F.OY * F.Cell);
		Out.Size = N * F.Cell;
		return Out;
	});
}
FString AWaterSurface::FilmDebugState() const
{
	const int32 WakeNewest = WakeClock.NewestSlot();
	return FString::Printf(TEXT("detail %.6f..%.6f ahead-step %.6f frame-pending %d upload-pending %d, wake render %.6f newest %.6f waterframe %llu ringmask %u steady %d fine %d patchmove %d patchoverride %d"),
		FramePrev ? FramePrev->Time : -1.0, FrameNext ? FrameNext->Time : -1.0, DetailClock.StepSmooth, bFramePending ? 1 : 0,
		bUploadPending ? 1 : 0, WakeClock.RenderTime(), WakeNewest >= 0 ? WakeClock.SlotTime(WakeNewest) : -1.0,
		static_cast<unsigned long long>(WaterPlacementFrame), RingMovedMask, bWaterCameraSteady ? 1 : 0,
		bFineWakeOn ? 1 : 0, bHullPatchMoved ? 1 : 0, bHullPatchCompensated ? 1 : 0);
}

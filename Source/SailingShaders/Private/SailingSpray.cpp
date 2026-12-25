#include "SailingSpray.h"
#include "GlobalShader.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RenderTargetPool.h"
#include "RHIGPUReadback.h"
#include "ShaderParameterStruct.h"

// docs/gpu-spray/ (V6): one global shader per entry point of SailingSpray.usf.
namespace SailingSpray
{
	class FSpawnCS : public FGlobalShader
	{
	public:
		DECLARE_GLOBAL_SHADER(FSpawnCS);
		SHADER_USE_PARAMETER_STRUCT(FSpawnCS, FGlobalShader);
		static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters&) { return true; }
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, Count)
			SHADER_PARAMETER(uint32, SpawnCount)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint>, SpawnSlots)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, SpawnDrops)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>, DropsRW)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FSpawnCS, "/SailingShaders/Private/SailingSpray.usf", "SpawnCS", SF_Compute);

	class FStepCS : public FGlobalShader
	{
	public:
		DECLARE_GLOBAL_SHADER(FStepCS);
		SHADER_USE_PARAMETER_STRUCT(FStepCS, FGlobalShader);
		static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters&) { return true; }
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, Count)
			SHADER_PARAMETER(float, Dt)
			SHADER_PARAMETER(FVector3f, Shift)
			SHADER_PARAMETER(FVector3f, Wind)
			SHADER_PARAMETER(FVector3f, CamPos)
			SHADER_PARAMETER(float, SpumeAlphaScale)
			SHADER_PARAMETER(float, MistAlphaScale)
			SHADER_PARAMETER(uint32, DrawMask)
			SHADER_PARAMETER(uint32, SampleKinds)
			SHADER_PARAMETER(uint32, SeaN)
			SHADER_PARAMETER(float, SeaCell)
			SHADER_PARAMETER(FVector2f, SeaOrigin)
			SHADER_PARAMETER(float, SeaAge)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float2>, Sea)
			SHADER_PARAMETER(uint32, HullCount)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, Hulls)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>, DropsRW)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>, Counters)
			SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, DrawOut)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FStepCS, "/SailingShaders/Private/SailingSpray.usf", "StepCS", SF_Compute);

	/** A list as a structured buffer (one zero element when empty: a shader still binds it, its count says 0). */
	template <typename T>
	FRDGBufferRef Upload(FRDGBuilder& GraphBuilder, const TArray<T>& Items, const TCHAR* Name)
	{
		static const T Zero = T(ForceInitToZero);
		const bool bEmpty = Items.Num() == 0;
		return CreateStructuredBuffer(GraphBuilder, Name, sizeof(T), bEmpty ? 1 : Items.Num(), bEmpty ? &Zero : Items.GetData(), sizeof(T) * (bEmpty ? 1 : Items.Num()));
	}

	FRDGBufferRef UploadSlots(FRDGBuilder& GraphBuilder, const TArray<uint32>& Items, const TCHAR* Name)
	{
		static const uint32 Zero = 0u;
		const bool bEmpty = Items.Num() == 0;
		return CreateStructuredBuffer(GraphBuilder, Name, sizeof(uint32), bEmpty ? 1 : Items.Num(), bEmpty ? &Zero : Items.GetData(), sizeof(uint32) * (bEmpty ? 1 : Items.Num()));
	}
}

bool SailingSprayRender(FRHICommandListImmediate& RHICmdList, FSailingSprayState& State, const FSailingSprayInputs& In)
{
	using namespace SailingSpray;
	check(IsInRenderingThread());
	const int32 Count = In.Count;
	if (Count < 256 || Count % 256 != 0 || !In.Out)
	{
		if (In.bReset) State.Count = 0;  // retry the reset when the target exists
		return false;
	}
	FRDGBuilder GraphBuilder(RHICmdList, RDG_EVENT_NAME("SailingSpray"));
	FGlobalShaderMap* ShaderMap = GetGlobalShaderMap(GMaxRHIFeatureLevel);

	FRDGTextureRef Out = GraphBuilder.RegisterExternalTexture(CreateRenderTarget(In.Out, TEXT("SailingSprayState")));
	GraphBuilder.SetTextureAccessFinal(Out, ERHIAccess::SRVMask);

	FRDGBufferRef Drops = nullptr;
	FRDGBufferRef Counters = nullptr;
	if (In.bReset || State.Count != Count || !State.Drops.IsValid() || !State.Counters.IsValid())
	{
		// Zeros: age 0 and life 0 is a free slot.
		Drops = GraphBuilder.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FVector4f), 3u * uint32(Count)), TEXT("SailingSprayDrops"));
		Counters = GraphBuilder.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32), FSailingSprayInputs::CounterCount), TEXT("SailingSprayCounters"));
		AddClearUAVPass(GraphBuilder, GraphBuilder.CreateUAV(Drops), 0u);
		AddClearUAVPass(GraphBuilder, GraphBuilder.CreateUAV(Counters), 0u);
		State.Count = Count;
	}
	else
	{
		Drops = GraphBuilder.RegisterExternalBuffer(State.Drops);
		Counters = GraphBuilder.RegisterExternalBuffer(State.Counters);
	}

	const int32 SpawnCount = FMath::Min(In.SpawnSlots.Num(), In.SpawnDrops.Num() / 3);
	if (SpawnCount > 0)
	{
		FSpawnCS::FParameters* P = GraphBuilder.AllocParameters<FSpawnCS::FParameters>();
		P->Count = uint32(Count);
		P->SpawnCount = uint32(SpawnCount);
		P->SpawnSlots = GraphBuilder.CreateSRV(UploadSlots(GraphBuilder, In.SpawnSlots, TEXT("SailingSpraySpawnSlots")));
		P->SpawnDrops = GraphBuilder.CreateSRV(Upload(GraphBuilder, In.SpawnDrops, TEXT("SailingSpraySpawnDrops")));
		P->DropsRW = GraphBuilder.CreateUAV(Drops);
		FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingSpraySpawn"), TShaderMapRef<FSpawnCS>(ShaderMap), P,
			FIntVector(FMath::DivideAndRoundUp(SpawnCount, 64), 1, 1));
	}

	{
		FStepCS::FParameters* P = GraphBuilder.AllocParameters<FStepCS::FParameters>();
		P->Count = uint32(Count);
		P->Dt = In.Dt;
		P->Shift = In.Shift;
		P->Wind = In.Wind;
		P->CamPos = In.CamPos;
		P->SpumeAlphaScale = In.SpumeAlphaScale;
		P->MistAlphaScale = In.MistAlphaScale;
		P->DrawMask = In.DrawMask;
		P->SampleKinds = In.bSampleKinds && In.Readback ? 1u : 0u;
		const bool bSea = In.SeaN >= 2 && In.Sea.Num() == In.SeaN * In.SeaN;
		P->SeaN = bSea ? uint32(In.SeaN) : 0u;   // (0: no grid, no drop is in it)
		P->SeaCell = FMath::Max(In.SeaCell, 1e-3f);
		P->SeaOrigin = In.SeaOrigin;
		P->SeaAge = In.SeaAge;
		const TArray<FVector2f> EmptySea;
		P->Sea = GraphBuilder.CreateSRV(Upload(GraphBuilder, bSea ? In.Sea : EmptySea, TEXT("SailingSpraySea")));
		P->HullCount = uint32(In.Hulls.Num() / 8);
		P->Hulls = GraphBuilder.CreateSRV(Upload(GraphBuilder, In.Hulls, TEXT("SailingSprayHulls")));
		P->DropsRW = GraphBuilder.CreateUAV(Drops);
		P->Counters = GraphBuilder.CreateUAV(Counters);
		P->DrawOut = GraphBuilder.CreateUAV(FRDGTextureUAVDesc(Out, 0));
		FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingSprayStep"), TShaderMapRef<FStepCS>(ShaderMap), P,
			FIntVector(FMath::DivideAndRoundUp(Count, 64), 1, 1));
	}

	if (In.Readback) AddEnqueueCopyPass(GraphBuilder, In.Readback, Counters, FSailingSprayInputs::CounterCount * sizeof(uint32));
	State.Drops = GraphBuilder.ConvertToExternalBuffer(Drops);
	State.Counters = GraphBuilder.ConvertToExternalBuffer(Counters);
	GraphBuilder.Execute();
	return true;
}

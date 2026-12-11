#include "SailingWake.h"
#include "SailingWaveFFTPasses.h"
#include "GlobalShader.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RHIGPUReadback.h"
#include "ShaderParameterStruct.h"

// docs/gpu-water/ part 2: one global shader per entry point of SailingWake.usf, each with only the parameters it reads.
namespace SailingWake
{
#define SAILING_WAKE_SHADER(Name) \
	public: \
		DECLARE_GLOBAL_SHADER(Name); \
		SHADER_USE_PARAMETER_STRUCT(Name, FGlobalShader); \
		static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters&) { return true; }

	class FClearStampCS : public FGlobalShader
	{
		SAILING_WAKE_SHADER(FClearStampCS)
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, N)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>, StampDst)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FClearStampCS, "/SailingShaders/Private/SailingWake.usf", "ClearStampCS", SF_Compute);

	class FScatterStampCS : public FGlobalShader
	{
		SAILING_WAKE_SHADER(FScatterStampCS)
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, N)
			SHADER_PARAMETER(uint32, StampCount)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint>, StampCells)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, StampValues)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>, StampDst)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FScatterStampCS, "/SailingShaders/Private/SailingWake.usf", "ScatterStampCS", SF_Compute);

	class FShiftCS : public FGlobalShader
	{
		SAILING_WAKE_SHADER(FShiftCS)
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, N)
			SHADER_PARAMETER(FIntPoint, Move)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, ShiftSrc)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>, ShiftDst)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FShiftCS, "/SailingShaders/Private/SailingWake.usf", "ShiftCS", SF_Compute);

	class FKickCS : public FGlobalShader
	{
		SAILING_WAKE_SHADER(FKickCS)
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, N)
			SHADER_PARAMETER(float, Cell)
			SHADER_PARAMETER(uint32, KickCount)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, KickA)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, KickB)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>, StateRW)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FKickCS, "/SailingShaders/Private/SailingWake.usf", "KickCS", SF_Compute);

	class FPressureCS : public FGlobalShader
	{
		SAILING_WAKE_SHADER(FPressureCS)
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, N)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, StateIn)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, StampCur)
			SHADER_PARAMETER(uint32, bFillFitted)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float2>, PressureOut)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float2>, Spec)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FPressureCS, "/SailingShaders/Private/SailingWake.usf", "PressureCS", SF_Compute);

	class FModeCS : public FGlobalShader
	{
		SAILING_WAKE_SHADER(FModeCS)
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, N)
			SHADER_PARAMETER(float, Cell)
			SHADER_PARAMETER(float, Dt)
			SHADER_PARAMETER(uint32, bFold)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float2>, SpecIn)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float2>, ModesOut)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FModeCS, "/SailingShaders/Private/SailingWake.usf", "ModeCS", SF_Compute);

	class FUpdateCS : public FGlobalShader
	{
		SAILING_WAKE_SHADER(FUpdateCS)
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, N)
			SHADER_PARAMETER(float, Cell)
			SHADER_PARAMETER(float, Dt)
			SHADER_PARAMETER(uint32, bFold)
			SHADER_PARAMETER(uint32, bBowFoam)
			SHADER_PARAMETER(uint32, bFirst)
			SHADER_PARAMETER(uint32, HullCount)
			SHADER_PARAMETER(float, StateLimit)
			SHADER_PARAMETER(float, LaneLife)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float2>, Back)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float2>, PressureIn)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, StateIn)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, StampCur)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, StampPrev)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, HullPlace)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, HullTerms)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>, StateOut)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float>, FoldOut)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FUpdateCS, "/SailingShaders/Private/SailingWake.usf", "UpdateCS", SF_Compute);

	class FSlickCS : public FGlobalShader
	{
		SAILING_WAKE_SHADER(FSlickCS)
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, N)
			SHADER_PARAMETER(float, Cell)
			SHADER_PARAMETER(float, Dt)
			SHADER_PARAMETER(uint32, bWriteOut)
			SHADER_PARAMETER(uint32, bBubbles)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, SlickIn)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, StampCur)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float>, FoldIn)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>, SlickOut)
			SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, WakeOut)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FSlickCS, "/SailingShaders/Private/SailingWake.usf", "SlickCS", SF_Compute);

	constexpr int32 kMaxN = 512;   // FftCS's SW_FFT_MAX

	FIntVector Groups8(int32 N, int32 Layers = 1) { return FIntVector(FMath::DivideAndRoundUp(N, 8), FMath::DivideAndRoundUp(N, 8), Layers); }
	/** Stamp and state buffers hold two float4 layers of N^2 (SailingWake.usf's header). */
	constexpr int32 kLayers = 2;

	FRDGBufferRef Float4Buffer(FRDGBuilder& GraphBuilder, uint32 Count, const TCHAR* Name)
	{
		return GraphBuilder.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FVector4f), FMath::Max(Count, 1u)), Name);
	}

	/** A list as a structured buffer (one zero element when empty: a shader still binds it, its count says 0). */
	template <typename T>
	FRDGBufferRef Upload(FRDGBuilder& GraphBuilder, const TArray<T>& Items, const TCHAR* Name)
	{
		static const T Zero = T();
		const bool bEmpty = Items.Num() == 0;
		return CreateStructuredBuffer(GraphBuilder, Name, sizeof(T), bEmpty ? 1 : Items.Num(), bEmpty ? &Zero : Items.GetData(), sizeof(T) * (bEmpty ? 1 : Items.Num()));
	}
}

void SailingWakeRender(FRHICommandListImmediate& RHICmdList, FSailingWakeState& State, const FSailingWakeInputs& In)
{
	using namespace SailingWake;
	check(IsInRenderingThread());
	const int32 N = In.N;
	if (N < 16 || N > kMaxN || !FMath::IsPowerOfTwo(N) || !In.Out) return;
	const uint32 NN = uint32(N) * uint32(N);
	FRDGBuilder GraphBuilder(RHICmdList, RDG_EVENT_NAME("SailingWake"));
	FGlobalShaderMap* ShaderMap = GetGlobalShaderMap(GMaxRHIFeatureLevel);

	FRDGTextureRef Out = GraphBuilder.RegisterExternalTexture(CreateRenderTarget(In.Out, TEXT("SailingWakeGrid")));
	GraphBuilder.SetTextureAccessFinal(Out, ERHIAccess::SRVMask);

	// The surface and the last stamp: flat on a new grid.
	FRDGBufferRef StateBuf = nullptr;
	FRDGBufferRef Cur = nullptr;
	if (In.bReset || State.N != N || State.Layers != kLayers || !State.State.IsValid() || !State.Stamp.IsValid())
	{
		StateBuf = Float4Buffer(GraphBuilder, kLayers * NN, TEXT("SailingWakeState"));
		Cur = Float4Buffer(GraphBuilder, kLayers * NN, TEXT("SailingWakeStamp"));
		AddClearUAVPass(GraphBuilder, GraphBuilder.CreateUAV(StateBuf), 0u);
		AddClearUAVPass(GraphBuilder, GraphBuilder.CreateUAV(Cur), 0u);
		AddClearUAVPass(GraphBuilder, GraphBuilder.CreateUAV(FRDGTextureUAVDesc(Out, 0)), FVector4f(0.f, 0.f, 0.f, 1.f));
		State.N = N;
		State.Layers = kLayers;
		State.bHasDepth = false;
	}
	else
	{
		StateBuf = GraphBuilder.RegisterExternalBuffer(State.State);
		Cur = GraphBuilder.RegisterExternalBuffer(State.Stamp);
	}

	// FWakeGrid::Follow: the surface and the last stamp move by whole cells.
	if (In.Move != FIntPoint(0, 0))
	{
		for (FRDGBufferRef* Field : { &StateBuf, &Cur })
		{
			FRDGBufferRef Moved = Float4Buffer(GraphBuilder, kLayers * NN, TEXT("SailingWakeShifted"));
			FShiftCS::FParameters* P = GraphBuilder.AllocParameters<FShiftCS::FParameters>();
			P->N = uint32(N);
			P->Move = In.Move;
			P->ShiftSrc = GraphBuilder.CreateSRV(*Field);
			P->ShiftDst = GraphBuilder.CreateUAV(Moved);
			FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingWakeShift"), TShaderMapRef<FShiftCS>(ShaderMap), P, Groups8(N, kLayers));
			*Field = Moved;
		}
	}

	if (In.KickA.Num() > 0 && In.KickA.Num() == In.KickB.Num())
	{
		FKickCS::FParameters* P = GraphBuilder.AllocParameters<FKickCS::FParameters>();
		P->N = uint32(N);
		P->Cell = In.Cell;
		P->KickCount = uint32(In.KickA.Num());
		P->KickA = GraphBuilder.CreateSRV(Upload(GraphBuilder, In.KickA, TEXT("SailingWakeKickA")));
		P->KickB = GraphBuilder.CreateSRV(Upload(GraphBuilder, In.KickB, TEXT("SailingWakeKickB")));
		P->StateRW = GraphBuilder.CreateUAV(StateBuf);
		FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingWakeKicks"), TShaderMapRef<FKickCS>(ShaderMap), P, Groups8(N));
	}

	const int32 StampCount = FMath::Min(In.StampCells.Num(), In.StampValues.Num() / 2);
	FRDGBufferRef StampCells = Upload(GraphBuilder, In.StampCells, TEXT("SailingWakeStampCells"));
	FRDGBufferRef StampValues = Upload(GraphBuilder, In.StampValues, TEXT("SailingWakeStampValues"));
	const int32 HullCount = FMath::Min(In.HullPlace.Num(), In.HullTerms.Num());
	FRDGBufferRef HullPlace = Upload(GraphBuilder, In.HullPlace, TEXT("SailingWakeHullPlace"));
	FRDGBufferRef HullTerms = Upload(GraphBuilder, In.HullTerms, TEXT("SailingWakeHullTerms"));

	for (int32 S = 0; S < In.Steps.Num(); ++S)
	{
		const float Dt = In.Steps[S];
		if (!(Dt > 0.f)) continue;
		const bool bLast = S == In.Steps.Num() - 1;
		// The last step's stamp becomes the previous one; this step's is scattered into a fresh buffer.
		FRDGBufferRef Prev = Cur;
		Cur = Float4Buffer(GraphBuilder, kLayers * NN, TEXT("SailingWakeStamp"));
		{
			FClearStampCS::FParameters* P = GraphBuilder.AllocParameters<FClearStampCS::FParameters>();
			P->N = uint32(N);
			P->StampDst = GraphBuilder.CreateUAV(Cur);
			FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingWakeClearStamp"), TShaderMapRef<FClearStampCS>(ShaderMap), P, Groups8(N, kLayers));
		}
		if (StampCount > 0)
		{
			FScatterStampCS::FParameters* P = GraphBuilder.AllocParameters<FScatterStampCS::FParameters>();
			P->N = uint32(N);
			P->StampCount = uint32(StampCount);
			P->StampCells = GraphBuilder.CreateSRV(StampCells);
			P->StampValues = GraphBuilder.CreateSRV(StampValues);
			P->StampDst = GraphBuilder.CreateUAV(Cur);
			FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingWakeScatterStamp"), TShaderMapRef<FScatterStampCS>(ShaderMap), P,
				FIntVector(FMath::DivideAndRoundUp(StampCount, 64), 1, 1));
		}

		FRDGBufferRef Pressure = GraphBuilder.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FVector2f), NN), TEXT("SailingWakePressure"));
		FRDGBufferRef Spec = GraphBuilder.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FVector2f), NN), TEXT("SailingWakeSpec"));
		{
			FPressureCS::FParameters* P = GraphBuilder.AllocParameters<FPressureCS::FParameters>();
			P->N = uint32(N);
			P->StateIn = GraphBuilder.CreateSRV(StateBuf);
			P->StampCur = GraphBuilder.CreateSRV(Cur);
			P->bFillFitted = In.bFillFitted ? 1u : 0u;
			P->PressureOut = GraphBuilder.CreateUAV(Pressure);
			P->Spec = GraphBuilder.CreateUAV(Spec);
			FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingWakePressure"), TShaderMapRef<FPressureCS>(ShaderMap), P, Groups8(N));
		}
		SailingWaveFFT::AddFft2(GraphBuilder, ShaderMap, Spec, N, 1, -1.f);

		FRDGBufferRef Modes = GraphBuilder.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FVector2f), 2 * NN), TEXT("SailingWakeModes"));
		{
			FModeCS::FParameters* P = GraphBuilder.AllocParameters<FModeCS::FParameters>();
			P->N = uint32(N);
			P->Cell = In.Cell;
			P->Dt = Dt;
			P->bFold = In.bFold ? 1u : 0u;
			P->SpecIn = GraphBuilder.CreateSRV(Spec);
			P->ModesOut = GraphBuilder.CreateUAV(Modes);
			FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingWakeModes"), TShaderMapRef<FModeCS>(ShaderMap), P, Groups8(N));
		}
		SailingWaveFFT::AddFft2(GraphBuilder, ShaderMap, Modes, N, In.bFold ? 2 : 1, 1.f);

		FRDGBufferRef Updated = Float4Buffer(GraphBuilder, kLayers * NN, TEXT("SailingWakeUpdated"));
		FRDGBufferRef Fold = GraphBuilder.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(float), NN), TEXT("SailingWakeFold"));
		{
			FUpdateCS::FParameters* P = GraphBuilder.AllocParameters<FUpdateCS::FParameters>();
			P->N = uint32(N);
			P->Cell = In.Cell;
			P->Dt = Dt;
			P->bFold = In.bFold ? 1u : 0u;
			P->bBowFoam = In.bBowFoam ? 1u : 0u;
			P->bFirst = State.bHasDepth ? 0u : 1u;
			P->HullCount = uint32(HullCount);
			P->StateLimit = In.StateLimit;
			P->LaneLife = FMath::Max(In.LaneLife, 0.1f);
			P->Back = GraphBuilder.CreateSRV(Modes);
			P->PressureIn = GraphBuilder.CreateSRV(Pressure);
			P->StateIn = GraphBuilder.CreateSRV(StateBuf);
			P->StampCur = GraphBuilder.CreateSRV(Cur);
			P->StampPrev = GraphBuilder.CreateSRV(Prev);
			P->HullPlace = GraphBuilder.CreateSRV(HullPlace);
			P->HullTerms = GraphBuilder.CreateSRV(HullTerms);
			P->StateOut = GraphBuilder.CreateUAV(Updated);
			P->FoldOut = GraphBuilder.CreateUAV(Fold);
			FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingWakeUpdate"), TShaderMapRef<FUpdateCS>(ShaderMap), P, Groups8(N));
		}
		State.bHasDepth = true;

		FRDGBufferRef Next = Float4Buffer(GraphBuilder, kLayers * NN, TEXT("SailingWakeState"));
		{
			FSlickCS::FParameters* P = GraphBuilder.AllocParameters<FSlickCS::FParameters>();
			P->N = uint32(N);
			P->Cell = In.Cell;
			P->Dt = Dt;
			P->bWriteOut = bLast ? 1u : 0u;
			P->bBubbles = In.bBubbles ? 1u : 0u;
			P->SlickIn = GraphBuilder.CreateSRV(Updated);
			P->StampCur = GraphBuilder.CreateSRV(Cur);
			P->FoldIn = GraphBuilder.CreateSRV(Fold);
			P->SlickOut = GraphBuilder.CreateUAV(Next);
			P->WakeOut = GraphBuilder.CreateUAV(FRDGTextureUAVDesc(Out, 0));
			FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingWakeSlick"), TShaderMapRef<FSlickCS>(ShaderMap), P, Groups8(N));
		}
		StateBuf = Next;
	}

	if (In.Readback) AddEnqueueCopyPass(GraphBuilder, In.Readback, StateBuf, NN * sizeof(FVector4f));
	State.State = GraphBuilder.ConvertToExternalBuffer(StateBuf);
	State.Stamp = GraphBuilder.ConvertToExternalBuffer(Cur);
	GraphBuilder.Execute();
}

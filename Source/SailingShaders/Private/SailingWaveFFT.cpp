#include "SailingWaveFFT.h"
#include "SailingWaveFFTPasses.h"
#include "GlobalShader.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RenderTargetPool.h"
#include "ShaderParameterStruct.h"

// docs/gpu-water/: one global shader per entry point of SailingWaveFFT.usf, each with only the parameters it reads.
namespace SailingWaveFFT
{
	// Every pass runs wherever the water does (SM5 on the Mac and the PC), as SailingProbeCopy's shader.
#define SAILING_WAVE_SHADER(Name) \
	public: \
		DECLARE_GLOBAL_SHADER(Name); \
		SHADER_USE_PARAMETER_STRUCT(Name, FGlobalShader); \
		static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters&) { return true; }

	class FSpectrumCS : public FGlobalShader
	{
		SAILING_WAVE_SHADER(FSpectrumCS)
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, N)
			SHADER_PARAMETER(float, LocalTime)
			SHADER_PARAMETER(float, Scale)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, Modes)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float2>, Work)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FSpectrumCS, "/SailingShaders/Private/SailingWaveFFT.usf", "SpectrumCS", SF_Compute);

	class FFftCS : public FGlobalShader
	{
		SAILING_WAVE_SHADER(FFftCS)
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, N)
			SHADER_PARAMETER(uint32, Log2N)
			SHADER_PARAMETER(float, Sign)
			SHADER_PARAMETER(uint32, bColumns)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float2>, Lines)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FFftCS, "/SailingShaders/Private/SailingWaveFFT.usf", "FftCS", SF_Compute);

	class FAssembleChopCS : public FGlobalShader
	{
		SAILING_WAVE_SHADER(FAssembleChopCS)
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, N)
			SHADER_PARAMETER(float, Choppiness)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float2>, Spectra)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>, Surf)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float2>, Disp)
			SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, OutB)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FAssembleChopCS, "/SailingShaders/Private/SailingWaveFFT.usf", "AssembleChopCS", SF_Compute);

	class FAssembleLongCS : public FGlobalShader
	{
		SAILING_WAVE_SHADER(FAssembleLongCS)
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, N)
			SHADER_PARAMETER(float, Choppiness)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float2>, Spectra)
			SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, OutA)
			SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, OutB)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float>, LongJ)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FAssembleLongCS, "/SailingShaders/Private/SailingWaveFFT.usf", "AssembleLongCS", SF_Compute);

	class FAssembleSlopesCS : public FGlobalShader
	{
		SAILING_WAVE_SHADER(FAssembleSlopesCS)
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, N)
			SHADER_PARAMETER(float, Choppiness)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float2>, Spectra)
			SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, OutB)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FAssembleSlopesCS, "/SailingShaders/Private/SailingWaveFFT.usf", "AssembleSlopesCS", SF_Compute);

	class FBlurCS : public FGlobalShader
	{
		SAILING_WAVE_SHADER(FBlurCS)
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, N)
			SHADER_PARAMETER(int32, BlurWhole)
			SHADER_PARAMETER(float, BlurEdge)
			SHADER_PARAMETER(uint32, bVertical)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float2>, BlurSrc)
			SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float2>, BlurDst)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FBlurCS, "/SailingShaders/Private/SailingWaveFFT.usf", "BlurCS", SF_Compute);

	class FCapJCS : public FGlobalShader
	{
		SAILING_WAVE_SHADER(FCapJCS)
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, N)
			SHADER_PARAMETER(float, H2)
			SHADER_PARAMETER(float, ChopCell)
			SHADER_PARAMETER(uint32, LongN)
			SHADER_PARAMETER(float, LongCell)
			SHADER_PARAMETER(float, LongCos)
			SHADER_PARAMETER(float, LongSin)
			SHADER_PARAMETER(uint32, bHasLong)
			SHADER_PARAMETER(float, CapFirst)
			SHADER_PARAMETER(float, CapStep)
			SHADER_PARAMETER(float, CapRamp)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float2>, Blurred)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>, SurfIn)
			SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float>, LongJIn)
			SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, OutA)
			SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, OutC)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FCapJCS, "/SailingShaders/Private/SailingWaveFFT.usf", "CapJCS", SF_Compute);

	class FMipCS : public FGlobalShader
	{
		SAILING_WAVE_SHADER(FMipCS)
		BEGIN_SHADER_PARAMETER_STRUCT(FParameters, )
			SHADER_PARAMETER(uint32, DstSize)
			SHADER_PARAMETER_RDG_TEXTURE_SRV(Texture2D<float4>, MipSrc)
			SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>, MipDst)
		END_SHADER_PARAMETER_STRUCT()
	};
	IMPLEMENT_GLOBAL_SHADER(FMipCS, "/SailingShaders/Private/SailingWaveFFT.usf", "MipCS", SF_Compute);

	constexpr int32 kMaxN = 512; // SW_FFT_MAX

	uint32 Log2(int32 N)
	{
		uint32 L = 0;
		while ((1 << L) < N) ++L;
		return L;
	}

	FIntVector Groups8(int32 N) { return FIntVector(FMath::DivideAndRoundUp(N, 8), FMath::DivideAndRoundUp(N, 8), 1); }

	FRDGTextureRef Register(FRDGBuilder& GraphBuilder, FRHITexture* Tex, const TCHAR* Name)
	{
		if (!Tex) return nullptr;
		FRDGTextureRef R = GraphBuilder.RegisterExternalTexture(CreateRenderTarget(Tex, Name));
		// The water material samples it after this graph: leave it readable.
		GraphBuilder.SetTextureAccessFinal(R, ERHIAccess::SRVMask);
		return R;
	}

	/** Every mip below the first, each from the one above. */
	void AddMips(FRDGBuilder& GraphBuilder, FGlobalShaderMap* ShaderMap, FRDGTextureRef Tex)
	{
		if (!Tex) return;
		const FRDGTextureDesc& Desc = Tex->Desc;
		TShaderMapRef<FMipCS> Shader(ShaderMap);
		for (int32 Mip = 1; Mip < int32(Desc.NumMips); ++Mip)
		{
			const int32 Size = FMath::Max(1, Desc.Extent.X >> Mip);
			FMipCS::FParameters* P = GraphBuilder.AllocParameters<FMipCS::FParameters>();
			P->DstSize = uint32(Size);
			P->MipSrc = GraphBuilder.CreateSRV(FRDGTextureSRVDesc::CreateForMipLevel(Tex, Mip - 1));
			P->MipDst = GraphBuilder.CreateUAV(FRDGTextureUAVDesc(Tex, uint8(Mip)));
			FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingWaveMip %d", Mip), Shader, P, Groups8(Size));
		}
	}

	/** Spectrum and both transforms: the four transformed grids of a cascade (Work, 4 N^2 complex). */
	FRDGBufferRef Transform(FRDGBuilder& GraphBuilder, FGlobalShaderMap* ShaderMap, FSailingWaveFFTState& State, int32 Slot, const FSailingWaveFFTCascade& C)
	{
		const int32 N = C.N;
		const uint32 NN = uint32(N) * uint32(N);
		FRDGBufferRef ModesBuf = nullptr;
		if (C.Modes.IsValid() && (State.ModesId[Slot] != C.ModesId || State.ModesN[Slot] != N || !State.Modes[Slot].IsValid()) && C.Modes->Num() >= int32(2 * NN))
		{
			ModesBuf = CreateStructuredBuffer(GraphBuilder, TEXT("SailingWaveModes"), sizeof(FVector4f), 2 * NN, C.Modes->GetData(), sizeof(FVector4f) * 2 * NN);
			State.Modes[Slot] = ConvertToExternalBuffer(GraphBuilder, ModesBuf);
			State.ModesId[Slot] = C.ModesId;
			State.ModesN[Slot] = N;
		}
		else if (State.Modes[Slot].IsValid() && State.ModesN[Slot] == N)
		{
			ModesBuf = GraphBuilder.RegisterExternalBuffer(State.Modes[Slot]);
		}
		if (!ModesBuf) return nullptr;

		FRDGBufferRef Work = GraphBuilder.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FVector2f), 4 * NN), TEXT("SailingWaveSpectra"));
		{
			FSpectrumCS::FParameters* P = GraphBuilder.AllocParameters<FSpectrumCS::FParameters>();
			P->N = uint32(N);
			P->LocalTime = C.LocalTime;
			P->Scale = C.Scale;
			P->Modes = GraphBuilder.CreateSRV(ModesBuf);
			P->Work = GraphBuilder.CreateUAV(Work);
			FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingWaveSpectrum N=%d", N), TShaderMapRef<FSpectrumCS>(ShaderMap), P, Groups8(N));
		}
		AddFft2(GraphBuilder, ShaderMap, Work, N, 4, 1.f);   // FWaveDetail's transform: inverse sense, no normalization
		return Work;
	}

	void AddFft2(FRDGBuilder& GraphBuilder, FGlobalShaderMap* ShaderMap, FRDGBufferRef Lines, int32 N, int32 Fields, float Sign)
	{
		for (uint32 Columns = 0; Columns < 2; ++Columns)
		{
			FFftCS::FParameters* P = GraphBuilder.AllocParameters<FFftCS::FParameters>();
			P->N = uint32(N);
			P->Log2N = Log2(N);
			P->Sign = Sign;
			P->bColumns = Columns;
			P->Lines = GraphBuilder.CreateUAV(Lines);
			FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingFFT %s", Columns ? TEXT("columns") : TEXT("rows")), TShaderMapRef<FFftCS>(ShaderMap), P, FIntVector(N, Fields, 1));
		}
	}
}

void SailingWaveFFTRender(FRHICommandListImmediate& RHICmdList, FSailingWaveFFTState& State, const FSailingWaveFFTInputs& In)
{
	using namespace SailingWaveFFT;
	check(IsInRenderingThread());
	FRDGBuilder GraphBuilder(RHICmdList, RDG_EVENT_NAME("SailingWaveFFT"));
	FGlobalShaderMap* ShaderMap = GetGlobalShaderMap(GMaxRHIFeatureLevel);
	auto Valid = [](const FSailingWaveFFTCascade& C) { return C.N >= 2 && C.N <= kMaxN && FMath::IsPowerOfTwo(C.N) && C.OutB; };

	// The long chop first: the chop's fold table reads its whitecap Jacobian.
	FRDGBufferRef LongJ = nullptr;
	int32 LongN = 0;
	const FSailingWaveFFTCascade& Long = In.Cascades[FSailingWaveFFTInputs::LongChop];
	if (Valid(Long) && Long.OutA)
	{
		if (FRDGBufferRef Work = Transform(GraphBuilder, ShaderMap, State, FSailingWaveFFTInputs::LongChop, Long))
		{
			const uint32 NN = uint32(Long.N) * uint32(Long.N);
			FRDGTextureRef OutA = Register(GraphBuilder, Long.OutA, TEXT("SailingDetailD"));
			FRDGTextureRef OutB = Register(GraphBuilder, Long.OutB, TEXT("SailingDetailE"));
			LongJ = GraphBuilder.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(float), NN), TEXT("SailingWaveLongJ"));
			FAssembleLongCS::FParameters* P = GraphBuilder.AllocParameters<FAssembleLongCS::FParameters>();
			P->N = uint32(Long.N);
			P->Choppiness = In.Choppiness;
			P->Spectra = GraphBuilder.CreateSRV(Work);
			P->OutA = GraphBuilder.CreateUAV(FRDGTextureUAVDesc(OutA, 0));
			P->OutB = GraphBuilder.CreateUAV(FRDGTextureUAVDesc(OutB, 0));
			P->LongJ = GraphBuilder.CreateUAV(LongJ);
			FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingWaveAssembleLong"), TShaderMapRef<FAssembleLongCS>(ShaderMap), P, Groups8(Long.N));
			AddMips(GraphBuilder, ShaderMap, OutA);
			AddMips(GraphBuilder, ShaderMap, OutB);
			LongN = Long.N;
		}
	}

	const FSailingWaveFFTCascade& Chop = In.Cascades[FSailingWaveFFTInputs::Chop];
	if (Valid(Chop) && Chop.OutA && In.OutC)
	{
		if (FRDGBufferRef Work = Transform(GraphBuilder, ShaderMap, State, FSailingWaveFFTInputs::Chop, Chop))
		{
			const int32 N = Chop.N;
			const uint32 NN = uint32(N) * uint32(N);
			FRDGTextureRef OutA = Register(GraphBuilder, Chop.OutA, TEXT("SailingDetailA"));
			FRDGTextureRef OutB = Register(GraphBuilder, Chop.OutB, TEXT("SailingDetailB"));
			FRDGTextureRef OutC = Register(GraphBuilder, In.OutC, TEXT("SailingDetailC"));
			FRDGBufferRef Surf = GraphBuilder.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FVector4f), NN), TEXT("SailingWaveSurf"));
			FRDGBufferRef Disp = GraphBuilder.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FVector2f), NN), TEXT("SailingWaveDisp"));
			{
				FAssembleChopCS::FParameters* P = GraphBuilder.AllocParameters<FAssembleChopCS::FParameters>();
				P->N = uint32(N);
				P->Choppiness = In.Choppiness;
				P->Spectra = GraphBuilder.CreateSRV(Work);
				P->Surf = GraphBuilder.CreateUAV(Surf);
				P->Disp = GraphBuilder.CreateUAV(Disp);
				P->OutB = GraphBuilder.CreateUAV(FRDGTextureUAVDesc(OutB, 0));
				FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingWaveAssembleChop"), TShaderMapRef<FAssembleChopCS>(ShaderMap), P, Groups8(N));
			}
			// W8: the whitecap Jacobian from the displacement blurred along the rows, then the columns.
			FRDGBufferRef Rows = GraphBuilder.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FVector2f), NN), TEXT("SailingWaveBlurRows"));
			FRDGBufferRef Blurred = GraphBuilder.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(FVector2f), NN), TEXT("SailingWaveBlurred"));
			for (uint32 Vertical = 0; Vertical < 2; ++Vertical)
			{
				FBlurCS::FParameters* P = GraphBuilder.AllocParameters<FBlurCS::FParameters>();
				P->N = uint32(N);
				P->BlurWhole = In.BlurWhole;
				P->BlurEdge = In.BlurEdge;
				P->bVertical = Vertical;
				P->BlurSrc = GraphBuilder.CreateSRV(Vertical ? Rows : Disp);
				P->BlurDst = GraphBuilder.CreateUAV(Vertical ? Blurred : Rows);
				FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingWaveCapBlur"), TShaderMapRef<FBlurCS>(ShaderMap), P, Groups8(N));
			}
			if (!LongJ)
			{
				const float One = 1.f;
				LongJ = CreateStructuredBuffer(GraphBuilder, TEXT("SailingWaveNoLongJ"), sizeof(float), 1, &One, sizeof(float));
			}
			{
				FCapJCS::FParameters* P = GraphBuilder.AllocParameters<FCapJCS::FParameters>();
				P->N = uint32(N);
				P->H2 = 2.f * Chop.Tile / float(N);
				P->ChopCell = Chop.Tile / float(N);
				P->LongN = uint32(FMath::Max(LongN, 1));
				P->LongCell = LongN > 0 ? Long.Tile / float(LongN) : 1.f;
				P->LongCos = In.LongCos;
				P->LongSin = In.LongSin;
				P->bHasLong = LongN > 0 ? 1u : 0u;
				P->CapFirst = In.CapFirst;
				P->CapStep = In.CapStep;
				P->CapRamp = In.CapRamp;
				P->Blurred = GraphBuilder.CreateSRV(Blurred);
				P->SurfIn = GraphBuilder.CreateSRV(Surf);
				P->LongJIn = GraphBuilder.CreateSRV(LongJ);
				P->OutA = GraphBuilder.CreateUAV(FRDGTextureUAVDesc(OutA, 0));
				P->OutC = GraphBuilder.CreateUAV(FRDGTextureUAVDesc(OutC, 0));
				FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingWaveCapJ"), TShaderMapRef<FCapJCS>(ShaderMap), P, Groups8(N));
			}
			AddMips(GraphBuilder, ShaderMap, OutA);
			AddMips(GraphBuilder, ShaderMap, OutB);
			AddMips(GraphBuilder, ShaderMap, OutC);
		}
	}

	for (int32 Slot : { int32(FSailingWaveFFTInputs::Ripple), int32(FSailingWaveFFTInputs::Capillary) })
	{
		const FSailingWaveFFTCascade& C = In.Cascades[Slot];
		if (!Valid(C)) continue;
		FRDGBufferRef Work = Transform(GraphBuilder, ShaderMap, State, Slot, C);
		if (!Work) continue;
		FRDGTextureRef OutB = Register(GraphBuilder, C.OutB, Slot == FSailingWaveFFTInputs::Ripple ? TEXT("SailingRippleB") : TEXT("SailingCapillaryB"));
		FAssembleSlopesCS::FParameters* P = GraphBuilder.AllocParameters<FAssembleSlopesCS::FParameters>();
		P->N = uint32(C.N);
		P->Choppiness = In.Choppiness;
		P->Spectra = GraphBuilder.CreateSRV(Work);
		P->OutB = GraphBuilder.CreateUAV(FRDGTextureUAVDesc(OutB, 0));
		FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("SailingWaveAssembleSlopes"), TShaderMapRef<FAssembleSlopesCS>(ShaderMap), P, Groups8(C.N));
		AddMips(GraphBuilder, ShaderMap, OutB);
	}
	GraphBuilder.Execute();
}

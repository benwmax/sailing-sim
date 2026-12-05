#include "GpuWaveReference.h"
#include "HlslShim.h"
#include <cmath>

// The shader's own text (docs/gpu-water/). MSVC: the text's double literals narrow to float, as HLSL reads them.
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4244 4305)
#endif
namespace SailingHlsl
{
#define SW_FUNC inline
#include "../../../Shaders/Private/SailingWaveFFTCommon.ush"
#undef SW_FUNC
}
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace Sailing
{
	namespace
	{
		using SailingHlsl::float2;
		using SailingHlsl::float4;

		int Log2(int N)
		{
			int L = 0;
			while ((1 << L) < N) ++L;
			return L;
		}

		/** One line as a thread group runs it (SailingWaveFFT.usf FftCS): bit-reversed load, then the stages in place. */
		void FftLine(std::vector<float2>& Line, float Sign)
		{
			const int N = int(Line.size());
			const SailingHlsl::uint L = SailingHlsl::uint(Log2(N));
			std::vector<float2> Shared(static_cast<size_t>(N));
			for (int I = 0; I < N; ++I) Shared[size_t(I)] = Line[SailingHlsl::SW_BitReverse(SailingHlsl::uint(I), L)];
			for (SailingHlsl::uint Stage = 0; Stage < L; ++Stage)
			{
				for (int B = 0; B < N / 2; ++B)
				{
					const SailingHlsl::FSWButterfly Bf = SailingHlsl::SW_Butterfly(SailingHlsl::uint(B), Stage, Sign);
					const float2 U = Shared[Bf.I0];
					const float2 V = SailingHlsl::SW_CMul(Shared[Bf.I1], Bf.W);
					Shared[Bf.I0] = U + V;
					Shared[Bf.I1] = U - V;
				}
			}
			Line = Shared;
		}
	}

	void FGpuWaveReference::Fft2(std::vector<float>& ReIm, int N, float Sign)
	{
		const size_t NN = size_t(N) * size_t(N);
		const size_t Fields = ReIm.size() / (2 * NN);
		std::vector<float2> Line(static_cast<size_t>(N));
		for (size_t F = 0; F < Fields; ++F)
		{
			float* Base = &ReIm[F * NN * 2];
			// Rows (the second index, y), then columns (x): as FftCS's two dispatches.
			for (int R = 0; R < N; ++R)
			{
				for (int C = 0; C < N; ++C) Line[size_t(C)] = float2(Base[2 * (size_t(R) * N + C)], Base[2 * (size_t(R) * N + C) + 1]);
				FftLine(Line, Sign);
				for (int C = 0; C < N; ++C) { Base[2 * (size_t(R) * N + C)] = Line[size_t(C)].x; Base[2 * (size_t(R) * N + C) + 1] = Line[size_t(C)].y; }
			}
			for (int C = 0; C < N; ++C)
			{
				for (int R = 0; R < N; ++R) Line[size_t(R)] = float2(Base[2 * (size_t(R) * N + C)], Base[2 * (size_t(R) * N + C) + 1]);
				FftLine(Line, Sign);
				for (int R = 0; R < N; ++R) { Base[2 * (size_t(R) * N + C)] = Line[size_t(R)].x; Base[2 * (size_t(R) * N + C) + 1] = Line[size_t(R)].y; }
			}
		}
	}

	void FGpuWaveReference::Evaluate(const std::vector<float>& Packed, int N, float LocalT, float Scale, float Choppiness, FGrid& Out)
	{
		const size_t NN = size_t(N) * size_t(N);
		// Four complex fields, field-major (the spectrum pass's Work buffer).
		std::vector<float> Work(NN * 8, 0.f);
		for (size_t I = 0; I < NN; ++I)
		{
			const float* P = &Packed[I * 8];
			const SailingHlsl::FSWModeTerms T = SailingHlsl::SW_ModeTerms(float4(P[0], P[1], P[2], P[3]), float4(P[4], P[5], P[6], P[7]), LocalT, Scale);
			const float2 Fields[4] = { T.A, T.B, T.C, T.D };
			for (size_t F = 0; F < 4; ++F)
			{
				Work[2 * (F * NN + I)] = Fields[F].x;
				Work[2 * (F * NN + I) + 1] = Fields[F].y;
			}
		}
		Fft2(Work, N, 1.f);
		Out.N = N;
		for (std::vector<float>* V : { &Out.H, &Out.Dx, &Out.Dy, &Out.Sx, &Out.Sy, &Out.J }) V->assign(NN, 0.f);
		Out.JCap.clear();
		for (size_t I = 0; I < NN; ++I)
		{
			auto At = [&Work, NN, I](size_t F) { return float2(Work[2 * (F * NN + I)], Work[2 * (F * NN + I) + 1]); };
			const SailingHlsl::FSWSurface S = SailingHlsl::SW_Assemble(At(0), At(1), At(2), At(3), Choppiness);
			Out.H[I] = S.H;
			Out.Dx[I] = S.Dx;
			Out.Dy[I] = S.Dy;
			Out.Sx[I] = S.Sx;
			Out.Sy[I] = S.Sy;
			Out.J[I] = S.J;
		}
	}

	void FGpuWaveReference::BlurRadius(double BlurMeters, double Tile, int N, int& OutWhole, float& OutEdge)
	{
		const double Rm = BlurMeters / (Tile / N);
		OutWhole = int(std::floor(Rm));
		OutEdge = float(Rm - OutWhole);
	}

	void FGpuWaveReference::CapJacobian(FGrid& G, double Tile, int Rb, float Edge)
	{
		const int N = G.N;
		const size_t NN = size_t(N) * size_t(N);
		const float Norm = SailingHlsl::SW_BoxNorm(Rb, Edge);
		auto Idx = [N](int R, int C) { return size_t(((R % N) + N) % N) * size_t(N) + size_t(((C % N) + N) % N); };
		// Along each row (columns C +- K), then along each column: SailingWaveFFT.usf BlurCS, twice.
		std::vector<float2> Disp(NN), Rows(NN), Both(NN);
		for (size_t I = 0; I < NN; ++I) Disp[I] = float2(G.Dx[I], G.Dy[I]);
		for (int R = 0; R < N; ++R)
			for (int C = 0; C < N; ++C)
			{
				float2 Sum(0.f, 0.f);
				for (int K = -Rb; K <= Rb; ++K) Sum = Sum + Disp[Idx(R, C + K)];
				Sum = Sum + (Disp[Idx(R, C - Rb - 1)] + Disp[Idx(R, C + Rb + 1)]) * Edge;
				Rows[size_t(R) * N + C] = Sum * Norm;
			}
		for (int R = 0; R < N; ++R)
			for (int C = 0; C < N; ++C)
			{
				float2 Sum(0.f, 0.f);
				for (int K = -Rb; K <= Rb; ++K) Sum = Sum + Rows[Idx(R + K, C)];
				Sum = Sum + (Rows[Idx(R - Rb - 1, C)] + Rows[Idx(R + Rb + 1, C)]) * Edge;
				Both[size_t(R) * N + C] = Sum * Norm;
			}
		const float H2 = float(2.0 * Tile / N);
		G.JCap.assign(NN, 1.f);
		for (int R = 0; R < N; ++R)
			for (int C = 0; C < N; ++C)
				G.JCap[size_t(R) * N + C] = SailingHlsl::SW_CapJacobian(Both[Idx(R + 1, C)], Both[Idx(R - 1, C)], Both[Idx(R, C + 1)], Both[Idx(R, C - 1)], H2);
	}

	void FGpuWaveReference::FoldTable(const FGrid& Chop, double ChopTile, const FGrid* Long, double LongTile, double CosR, double SinR,
		float First, float Step, float Ramp, std::vector<float>& Out)
	{
		const int N = Chop.N;
		const size_t NN = size_t(N) * size_t(N);
		Out.assign(NN * 4, 0.f);
		const float CellA = float(ChopTile / N);
		for (int R = 0; R < N; ++R)
			for (int C = 0; C < N; ++C)
			{
				const size_t I = size_t(R) * N + C;
				float J = Chop.JCap[I];
				if (Long && Long->N > 0)
				{
					const float2 G = SailingHlsl::SW_ToGrid(float(R) * CellA, float(C) * CellA, float(CosR), float(SinR));
					const SailingHlsl::FSWBilinear B = SailingHlsl::SW_PeriodicBilinear(G.x, G.y, float(LongTile / Long->N), Long->N);
					const int LN = Long->N;
					J *= SailingHlsl::SW_Bilinear(B, Long->JCap[size_t(B.U0) * LN + B.W0], Long->JCap[size_t(B.U0) * LN + B.W1],
						Long->JCap[size_t(B.U1) * LN + B.W0], Long->JCap[size_t(B.U1) * LN + B.W1]);
				}
				for (int K = 0; K < 4; ++K) Out[4 * I + K] = SailingHlsl::SW_CapTableEntry(J, K, First, Step, Ramp);
			}
	}

	void FGpuWaveReference::MipChain(const std::vector<float>& Level0, int N, std::vector<std::vector<float>>& Out)
	{
		Out.clear();
		Out.push_back(Level0);
		for (int S = N; S > 1; S /= 2)
		{
			const std::vector<float>& Up = Out.back();
			const int Half = S / 2;
			std::vector<float> Next(size_t(Half) * Half * 4, 0.f);
			auto At = [&Up, S](int R, int C) { const float* P = &Up[(size_t(R) * S + C) * 4]; return float4(P[0], P[1], P[2], P[3]); };
			for (int R = 0; R < Half; ++R)
				for (int C = 0; C < Half; ++C)
				{
					const float4 M = SailingHlsl::SW_MipAverage(At(2 * R, 2 * C), At(2 * R, 2 * C + 1), At(2 * R + 1, 2 * C), At(2 * R + 1, 2 * C + 1));
					float* P = &Next[(size_t(R) * Half + C) * 4];
					P[0] = M.x;
					P[1] = M.y;
					P[2] = M.z;
					P[3] = M.w;
				}
			Out.push_back(std::move(Next));
		}
	}
}

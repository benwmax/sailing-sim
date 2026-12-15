#include "OceanSeas.h"
#include "Ocean.h"
#include "PortableRandom.h"
#include "SailingMath.h"
#include <algorithm>
#include <cmath>

// No fused multiply-adds: the same grids on arm64 as on x64 MSVC (docs/long-wave-fft/, determinism).
#if defined(__clang__)
#pragma clang fp contract(off)
#endif

namespace Sailing
{
	namespace
	{
		constexpr double G = 9.81;   // FOcean's
		constexpr double GridRate = 30.0;
		constexpr double TwoPi = 2.0 * kPi;
		/** A long cascade runs only if it carries this share of the sea's variance. */
		constexpr double kMinCascadeShare = 1e-3;

		/** FOcean's JONSWAP shape (unnormalized), angular frequency. */
		double Jonswap(double Omega, double OmegaP, double Gamma)
		{
			if (Omega <= 0.0) return 0.0;
			const double Sigma = Omega <= OmegaP ? 0.07 : 0.09;
			const double R = std::exp(-(Omega - OmegaP) * (Omega - OmegaP) / (2.0 * Sigma * Sigma * OmegaP * OmegaP));
			return std::pow(Omega, -5.0) * std::exp(-1.25 * std::pow(OmegaP / Omega, 4.0)) * std::pow(Gamma, R);
		}

		struct FLadder
		{
			FOceanSeas::FCascade C[FOceanSeas::NumCascades];
			char Names[FOceanSeas::NumCascades][8] = {};
			FLadder()
			{
				C[0].Name = "S60";
				C[0].Tile = 60.0;
				C[0].RotationDeg = 0.0;
				C[0].MinWavelength = 0.0;
				C[0].MaxWavelength = FOceanSeas::SplitWavelength;
				for (int I = 1; I < FOceanSeas::NumCascades; ++I)
				{
					const double Lo = FOceanSeas::SplitWavelength * std::pow(2.0, 0.5 * (I - 1));
					const double Golden = std::fmod(I * 0.6180339887498949, 1.0);
					Names[I][0] = 'L';
					Names[I][1] = char('0' + I / 10);
					Names[I][2] = char('0' + I % 10);
					C[I].Name = Names[I];
					C[I].Tile = FOceanSeas::TileRule * Lo * (1.0 - 0.06 * Golden);
					C[I].RotationDeg = std::fmod(137.50776405003785 * I, 360.0);
					C[I].MinWavelength = Lo;
					C[I].MaxWavelength = I + 1 < FOceanSeas::NumCascades ? Lo * std::sqrt(2.0) : 0.5 * C[I].Tile;
				}
			}
		};

		const FLadder& Ladder()
		{
			static const FLadder L;
			return L;
		}

		/** One of three packed transforms: two real fields as the real and imaginary parts. */
		inline void Scatter(double* Acc, int Index, int Mirror, double PRe, double PIm, double QRe, double QIm)
		{
			// Re(sum P e^{ikx}) is the transform of the Hermitian (P(k) + conj P(-k)) / 2: each mode adds half its value at k
			// and half its conjugate at -k; Q the same times i, so the real part is P's field and the imaginary part Q's.
			Acc[2 * Index] += 0.5 * (PRe - QIm);
			Acc[2 * Index + 1] += 0.5 * (PIm + QRe);
			Acc[2 * Mirror] += 0.5 * (PRe + QIm);
			Acc[2 * Mirror + 1] += 0.5 * (QRe - PIm);
		}

		/** A map point's bilinear corners and weights on a cascade's grid (shared by every field and both keys). */
		struct FTap
		{
			int I00 = 0, I01 = 0, I10 = 0, I11 = 0;
			double TU = 0.0, TW = 0.0;
		};

		FTap TapAt(int N, double U, double W)
		{
			const double FU = std::floor(U), FW = std::floor(W);
			FTap T;
			T.TU = U - FU;
			T.TW = W - FW;
			// N is a power of two: the mask is the wrapped index for negative cells too (two's complement), without a divide.
			static_assert((FOceanSeas::N & (FOceanSeas::N - 1)) == 0, "the grid wraps by mask");
			const int Mask = N - 1;
			const int U0 = int(int64_t(FU) & Mask), W0 = int(int64_t(FW) & Mask);
			const int U1 = (U0 + 1) & Mask, W1 = (W0 + 1) & Mask;
			const int S = FOceanSeas::NumFields;
			T.I00 = (U0 * N + W0) * S;
			T.I01 = (U0 * N + W1) * S;
			T.I10 = (U1 * N + W0) * S;
			T.I11 = (U1 * N + W1) * S;
			return T;
		}

		/** One field's bilinear read (the arithmetic of the old per-field read, so the values are unchanged). */
		double Bilinear(const float* F, const FTap& T, int Field)
		{
			return (1.0 - T.TU) * ((1.0 - T.TW) * F[T.I00 + Field] + T.TW * F[T.I01 + Field])
				+ T.TU * ((1.0 - T.TW) * F[T.I10 + Field] + T.TW * F[T.I11 + Field]);
		}
	}

	constexpr int FOceanSeas::N;
	constexpr int FOceanSeas::NumCascades;
	constexpr int FOceanSeas::NumFields;
	constexpr int FOceanSeas::AtlasBlock;
	constexpr int FOceanSeas::AtlasCols;
	constexpr int FOceanSeas::AtlasRows;
	constexpr int FOceanSeas::AtlasWidth;
	constexpr int FOceanSeas::AtlasHeight;

	const FOceanSeas::FCascade& FOceanSeas::Cascade(int C)
	{
		return Ladder().C[C];
	}

	FOceanSeas::FOceanSeas()
		: Fft(new FFft2D(N))
	{
		for (auto& W : Work) W.resize(size_t(N) * N);
		for (auto& C : CacheTime) for (std::atomic<double>& Time : C) Time.store(-1e30);
		for (int C = 0; C < NumCascades; ++C)
		{
			const double Rot = Cascade(C).RotationDeg * kDegToRad;
			Cos[C] = std::cos(Rot);
			Sin[C] = std::sin(Rot);
			CellSize[C] = Cascade(C).Tile / N;
		}
	}

	FOceanSeas::~FOceanSeas() = default;

	int FOceanSeas::TotalModes() const
	{
		int Count = 0;
		for (const auto& M : Modes) Count += int(M.size());
		return Count;
	}

	void FOceanSeas::Configure(const FOceanParams& Params)
	{
		for (auto& C : Cache) for (FGrid& Grid : C) Grid.Time = -1e30;
		for (auto& C : CacheTime) for (std::atomic<double>& Time : C) Time.store(-1e30);
		CacheNext.fill(0);

		// FOcean::Configure's spectrum, to the letter.
		const double U = std::max(Params.WindMs, 0.5);
		const bool bGiven = Params.WindSeaHs > 0.0 && Params.WindSeaTp > 0.0;
		const double HsWindTarget = bGiven ? Params.WindSeaHs : 0.21 * U * U / G * Clamp(Params.WindSeaFraction, 0.0, 1.0);
		const double OmegaPWind = bGiven ? 2.0 * kPi / std::max(Params.WindSeaTp, 2.0) : 0.877 * G / U / std::sqrt(std::max(Params.WindSeaFraction, 0.2));
		const double OmegaPSwell = 2.0 * kPi / std::max(Params.SwellTp, 3.0);
		const double WindTo = Params.WindFromRad + kPi, SwellTo = Params.SwellFromRad + kPi;
		const double Depth = std::max(Params.DepthMeters, 0.0);

		struct FRaw { double Wind, Swell; };
		std::array<std::vector<FRaw>, NumCascades> Raw;
		double SumWind = 0.0, SumSwell = 0.0;
		for (int C = 0; C < NumCascades; ++C)
		{
			const FCascade& Spec = Cascade(C);
			Modes[C].clear();
			Raw[C].clear();
			// Every node's phase, drawn in index order whether it carries energy or not: the sea doesn't reshuffle with the weather.
			FPortableRandom Rng(HashCombine(Params.Seed, HashString(Spec.Name)));
			const double Dk = 2.0 * kPi / Spec.Tile;
			const double KLo = C == 0 ? 2.0 * kPi / SplitWavelength : (C + 1 < NumCascades ? 2.0 * kPi / Spec.MaxWavelength : 0.0);
			const double KHi = C == 0 ? 1e30 : 2.0 * kPi / Spec.MinWavelength;
			for (int I = 0; I < N; ++I)
			{
				for (int J = 0; J < N; ++J)
				{
					const double Phase = Rng.Uniform(0.0, 2.0 * kPi);
					if (I == N / 2 || J == N / 2) continue;        // Nyquist rows: no partner at -k
					const int MI = I < N / 2 ? I : I - N, MJ = J < N / 2 ? J : J - N;
					const double Lx = MI * Dk, Ly = MJ * Dk;
					const double K = std::sqrt(Lx * Lx + Ly * Ly);
					// Each wavelength belongs to one cascade: (KLo, KHi], as FOcean's split (short: K > 2 pi / 30).
					if (K < 1e-9 || K <= KLo || K > KHi) continue;
					FMode M;
					M.Index = I * N + J;
					M.Mirror = ((N - I) % N) * N + (N - J) % N;
					M.Kx = Cos[C] * Lx - Sin[C] * Ly;
					M.Ky = Sin[C] * Lx + Cos[C] * Ly;
					M.K = K;
					const double Th = Depth > 0.0 ? std::tanh(K * Depth) : 1.0;
					M.Omega = std::sqrt(G * K * Th);
					M.Along = M.Omega / (K * Th);    // omega coth(kh) / k: deep, omega / k
					M.Phase = Phase;
					const double Theta = std::atan2(M.Ky, M.Kx);
					// Energy per unit wavenumber area: S(omega) D(theta) (d omega / d k) / k.
					const double DOmegaDk = Depth > 0.0 ? 0.5 * G / M.Omega * (Th + K * Depth * (1.0 - Th * Th)) : 0.5 * G / M.Omega;
					const double Jac = DOmegaDk / K * Dk * Dk;
					const double DW = WrapAngle(Theta - WindTo), DS = WrapAngle(Theta - SwellTo);
					const double SpreadWind = std::fabs(DW) < 0.5 * kPi ? std::pow(std::cos(DW), 2.0) : 0.0;
					const double SpreadSwell = std::fabs(DS) < 0.5 * kPi ? std::pow(std::cos(DS), 40.0) : 0.0;
					FRaw R;
					R.Wind = Jonswap(M.Omega, OmegaPWind, 3.3) * SpreadWind * Jac;
					R.Swell = Jonswap(M.Omega, OmegaPSwell, 7.0) * SpreadSwell * Jac;
					if (R.Wind <= 0.0 && R.Swell <= 0.0) continue;
					SumWind += R.Wind;
					SumSwell += R.Swell;
					Modes[C].push_back(M);
					Raw[C].push_back(R);
				}
			}
		}
		// m0 = Hs^2 / 16 = sum a^2 / 2. A long cascade with under a thousandth of the sea doesn't run (three transforms a key
		// for nothing you could feel); the rest is scaled up by what it carried, so Hs stays exact. Modes under a billionth
		// of the sea are dropped too.
		const double ScaleWind = SumWind > 0.0 ? HsWindTarget * HsWindTarget / 16.0 / SumWind : 0.0;
		const double ScaleSwell = SumSwell > 0.0 ? Params.SwellHs * Params.SwellHs / 16.0 / SumSwell : 0.0;
		const double Total = (HsWindTarget * HsWindTarget + Params.SwellHs * Params.SwellHs) / 16.0;
		std::array<double, NumCascades> CasE{};
		for (int C = 0; C < NumCascades; ++C)
			for (const FRaw& R : Raw[C]) CasE[C] += R.Wind * ScaleWind + R.Swell * ScaleSwell;
		double Kept = 0.0;
		std::array<bool, NumCascades> bRun{};
		for (int C = 0; C < NumCascades; ++C)
		{
			bRun[C] = CasE[C] > 0.0 && (C == 0 || CasE[C] >= kMinCascadeShare * Total);
			if (bRun[C]) Kept += CasE[C];
		}
		const double Renorm = Kept > 0.0 ? Total / Kept : 1.0;
		const double Floor = 1e-9 * Total;
		double M0 = 0.0, M1 = 0.0, M0W = 0.0, DirX = 0.0, DirY = 0.0;
		const int Bins = 16;
		std::vector<double> BV(Bins, 0.0), BX(Bins, 0.0), BY(Bins, 0.0);
		for (int C = 0; C < NumCascades; ++C)
		{
			std::vector<FMode> Live;
			Live.reserve(bRun[C] ? Modes[C].size() : 0);
			double VelE = 0.0, VelEK = 0.0, Var = 0.0;
			for (size_t I = 0; bRun[C] && I < Modes[C].size(); ++I)
			{
				FMode M = Modes[C][I];
				const double EW = Raw[C][I].Wind * ScaleWind * Renorm;
				const double E = EW + Raw[C][I].Swell * ScaleSwell * Renorm; // a^2 / 2
				if (E < Floor) continue;
				M.Amplitude = std::sqrt(2.0 * E);
				Live.push_back(M);
				Var += E;
				M0 += E;
				M0W += EW;
				M1 += E * M.Omega;
				DirX += E * M.Kx / M.K;
				DirY += E * M.Ky / M.K;
				VelE += E * M.Omega * M.Omega;
				VelEK += E * M.Omega * M.Omega * M.K;
				// FOcean's 16 wavelength bins (2 to 500 m, log spaced), for added resistance.
				const int B = Clamp(int(std::floor(std::log(2.0 * kPi / M.K / 2.0) / std::log(250.0) * Bins)), 0, Bins - 1);
				BV[B] += E;
				BX[B] += E * M.Kx / M.K;
				BY[B] += E * M.Ky / M.K;
			}
			Modes[C] = std::move(Live);
			CasVariance[C] = Var;
			VelocityK[C] = VelE > 0.0 ? VelEK / VelE : 0.0;
		}
		BandList.clear();
		for (int B = 0; B < Bins; ++B)
		{
			if (BV[B] <= 0.0) continue;
			FWaveBand Band;
			Band.Wavelength = 2.0 * std::pow(250.0, (B + 0.5) / Bins);
			Band.Variance = BV[B];
			Band.Direction = std::atan2(BY[B], BX[B]);
			BandList.push_back(Band);
		}
		HsTotal = 4.0 * std::sqrt(M0);
		HsWind = 4.0 * std::sqrt(M0W);
		Tm01 = M1 > 0.0 ? 2.0 * kPi * M0 / M1 : 0.0;
		MeanDir = std::atan2(DirY, DirX);
	}

	const FOceanSeas::FGrid& FOceanSeas::Evaluate(int C, double T) const
	{
		for (int S = 0; S < CacheSize; ++S) if (CacheTime[C][S].load(std::memory_order_acquire) == T) return Cache[C][S];
		std::lock_guard<std::mutex> Lock(CacheLock);
		for (int S = 0; S < CacheSize; ++S) if (CacheTime[C][S].load(std::memory_order_relaxed) == T) return Cache[C][S]; // made meanwhile
		const int Slot = CacheNext[C];
		CacheNext[C] = (Slot + 1) % CacheSize;
		CacheTime[C][Slot].store(-1e30, std::memory_order_relaxed);
		FGrid& Grid = Cache[C][Slot];
		Grid.Time = T;
		const size_t Count = size_t(N) * N;
		// Three packed transforms: (H, Vz), (Sx, Sy), (U, V). Accumulated in double, in the modes' fixed order.
		std::vector<double> Acc(Count * 2 * 3, 0.0);
		double* A0 = Acc.data();
		double* A1 = A0 + Count * 2;
		double* A2 = A1 + Count * 2;
		for (const FMode& M : Modes[C])
		{
			// The phase reduced in double before anything is rounded: a clock days long keeps millimetre heights.
			const double Theta = std::fmod(M.Phase - std::fmod(M.Omega * T, TwoPi), TwoPi);
			const double Re = M.Amplitude * std::cos(Theta), Im = M.Amplitude * std::sin(Theta);
			// H = F; Vz = -i omega F; Sx = i kx F; Sy = i ky F; U = Along kx F; V = Along ky F.
			Scatter(A0, M.Index, M.Mirror, Re, Im, M.Omega * Im, -M.Omega * Re);
			Scatter(A1, M.Index, M.Mirror, -M.Kx * Im, M.Kx * Re, -M.Ky * Im, M.Ky * Re);
			Scatter(A2, M.Index, M.Mirror, M.Along * M.Kx * Re, M.Along * M.Kx * Im, M.Along * M.Ky * Re, M.Along * M.Ky * Im);
		}
		Grid.F.resize(Count * NumFields);
		for (int P = 0; P < 3; ++P)
		{
			const double* Src = Acc.data() + Count * 2 * P;
			FComplexF* W = Work[P].data();
			for (size_t I = 0; I < Count; ++I) W[I] = { float(Src[2 * I]), float(Src[2 * I + 1]) };
			Fft->Inverse(W);
			for (size_t I = 0; I < Count; ++I)
			{
				Grid.F[I * NumFields + 2 * P] = W[I].Re;
				Grid.F[I * NumFields + 2 * P + 1] = W[I].Im;
			}
		}
		CacheTime[C][Slot].store(T, std::memory_order_release);
		return Grid;
	}

	void FOceanSeas::ReadKeys(int C, double T, double X, double Y, int First, int Count, double* Out, double* OutRate) const
	{
		// docs/big-seas/ (cost): one tap per cascade for both keys and only the fields asked for. Reading all six fields of
		// both keys with the corners worked out per field made Height 18 times classic's (PC Ultra: +4.4 ms of water CPU).
		const double T0 = std::floor(T * GridRate) / GridRate, W = (T - T0) * GridRate;
		const FGrid& A = Evaluate(C, T0);
		const FGrid& B = Evaluate(C, T0 + 1.0 / GridRate);
		// The grid's node (I, J) sits at I, J cells along the cascade's own axes: the map point turned back onto them.
		const double U = (Cos[C] * X + Sin[C] * Y) / CellSize[C];
		const double V = (-Sin[C] * X + Cos[C] * Y) / CellSize[C];
		const FTap Tap = TapAt(N, U, V);
		for (int K = 0; K < Count; ++K)
		{
			const float Fa = float(Bilinear(A.F.data(), Tap, First + K)), Fb = float(Bilinear(B.F.data(), Tap, First + K));
			Out[K] = (1.0 - W) * Fa + W * Fb;
			if (OutRate) OutRate[K] = GridRate * (double(Fb) - double(Fa));
		}
	}

	void FOceanSeas::PackAtlas(double T, std::vector<float>& Out) const
	{
		Out.assign(size_t(AtlasWidth) * AtlasHeight * 4, 0.f);
		const double T0 = std::floor(T * GridRate) / GridRate, W = (T - T0) * GridRate;
		for (int C = 1; C < NumCascades; ++C)
		{
			const int K = C - 1, BX = (K % AtlasCols) * AtlasBlock, BY = (K / AtlasCols) * AtlasBlock;
			float* Table = &Out[(size_t(AtlasHeight - 1) * AtlasWidth + K) * 4];
			Table[0] = float(Cos[C] / CellSize[C]);
			Table[1] = float(Sin[C] / CellSize[C]);
			Table[2] = Modes[C].empty() ? 0.f : 1.f;
			if (Modes[C].empty()) continue;
			const FGrid& A = Evaluate(C, T0);
			const FGrid& B = Evaluate(C, T0 + 1.0 / GridRate);
			// Texel (BX + Tx, BY + Ty), Tx, Ty in 0..65: node ((Ty - 1) mod N, (Tx - 1) mod N); 0 and 65 are the gutter.
			for (int Ty = 0; Ty < AtlasBlock; ++Ty)
			{
				const int I = (Ty - 1 + N) % N;
				for (int Tx = 0; Tx < AtlasBlock; ++Tx)
				{
					const int J = (Tx - 1 + N) % N;
					const size_t Node = (size_t(I) * N + J) * NumFields;
					float* Px = &Out[(size_t(BY + Ty) * AtlasWidth + BX + Tx) * 4];
					Px[0] = float((1.0 - W) * A.F[Node + 0] + W * B.F[Node + 0]);
					Px[1] = float((1.0 - W) * A.F[Node + 2] + W * B.F[Node + 2]);
					Px[2] = float((1.0 - W) * A.F[Node + 3] + W * B.F[Node + 3]);
				}
			}
		}
	}

	void FOceanSeas::PackShort(double T, std::vector<float>& Out) const
	{
		Out.assign(size_t(N) * N * 4, 0.f);
		if (Modes[0].empty()) return;
		const double T0 = std::floor(T * GridRate) / GridRate, W = (T - T0) * GridRate;
		const FGrid& A = Evaluate(0, T0);
		const FGrid& B = Evaluate(0, T0 + 1.0 / GridRate);
		for (int I = 0; I < N * N; ++I)
		{
			const size_t Node = size_t(I) * NumFields;
			Out[4 * I + 0] = float((1.0 - W) * A.F[Node + 0] + W * B.F[Node + 0]);
			Out[4 * I + 1] = float((1.0 - W) * A.F[Node + 2] + W * B.F[Node + 2]);
			Out[4 * I + 2] = float((1.0 - W) * A.F[Node + 3] + W * B.F[Node + 3]);
		}
	}

	void FOceanSeas::AtlasRead(const float* Atlas, double X, double Y, double& OutHeight, double& OutSlopeX, double& OutSlopeY)
	{
		// BIG_SEAS_HLSL line for line (float throughout, as the vertex shader).
		const float Px = float(X), Py = float(Y);
		float Bh = 0.f, Bsx = 0.f, Bsy = 0.f;
		auto Tap = [Atlas](float Tx, float Ty, int Ch) -> float   // a bilinear read at texel coordinates (centres at +0.5)
		{
			const float Fx = Tx - 0.5f, Fy = Ty - 0.5f;
			const int X0 = std::max(0, std::min(AtlasWidth - 1, int(std::floor(Fx)))), Y0 = std::max(0, std::min(AtlasHeight - 1, int(std::floor(Fy))));
			const int X1 = std::min(AtlasWidth - 1, X0 + 1), Y1 = std::min(AtlasHeight - 1, Y0 + 1);
			const float Ax = Fx - std::floor(Fx), Ay = Fy - std::floor(Fy);
			auto V = [Atlas, Ch](int Cx, int Cy) { return Atlas[(size_t(Cy) * AtlasWidth + Cx) * 4 + Ch]; };
			return (1.f - Ay) * ((1.f - Ax) * V(X0, Y0) + Ax * V(X1, Y0)) + Ay * ((1.f - Ax) * V(X0, Y1) + Ax * V(X1, Y1));
		};
		for (int Bc = 0; Bc < NumCascades - 1; ++Bc)
		{
			const float* Q = &Atlas[(size_t(AtlasHeight - 1) * AtlasWidth + Bc) * 4];
			if (Q[2] <= 0.5f) continue;
			const float Bu = Q[0] * Px + Q[1] * Py, Bw = -Q[1] * Px + Q[0] * Py;
			const float Fu = (Bu / 64.f - std::floor(Bu / 64.f)) * 64.f, Fw = (Bw / 64.f - std::floor(Bw / 64.f)) * 64.f;
			const float Ox = float(Bc % AtlasCols) * float(AtlasBlock) + 1.5f, Oy = float(Bc / AtlasCols) * float(AtlasBlock) + 1.5f;
			Bh += Tap(Fw + Ox, Fu + Oy, 0);
			Bsx += Tap(Fw + Ox, Fu + Oy, 1);
			Bsy += Tap(Fw + Ox, Fu + Oy, 2);
		}
		OutHeight = Bh;
		OutSlopeX = Bsx;
		OutSlopeY = Bsy;
	}

	double FOceanSeas::Height(double X, double Y, double T) const
	{
		// Sample's height alone (the same sum in the same order).
		double H = 0.0;
		for (int C = 0; C < NumCascades; ++C)
		{
			if (Modes[C].empty()) continue;
			double V;
			ReadKeys(C, T, X, Y, 0, 1, &V);
			H += V;
		}
		return H;
	}

	void FOceanSeas::Sample(double X, double Y, double T, double& OutHeight, double& OutVz, double& OutSlopeX, double& OutSlopeY) const
	{
		OutHeight = OutVz = OutSlopeX = OutSlopeY = 0.0;
		for (int C = 0; C < NumCascades; ++C)
		{
			if (Modes[C].empty()) continue;
			double V[4];
			ReadKeys(C, T, X, Y, 0, 4, V);
			OutHeight += V[0];
			OutVz += V[1];
			OutSlopeX += V[2];
			OutSlopeY += V[3];
		}
	}

	void FOceanSeas::SampleExact(double X, double Y, double T, double& OutHeight, double& OutVz, double& OutSlopeX, double& OutSlopeY) const
	{
		OutHeight = OutVz = OutSlopeX = OutSlopeY = 0.0;
		for (int C = 0; C < NumCascades; ++C)
		{
			for (const FMode& M : Modes[C])
			{
				const double Theta = M.Phase - M.Omega * T + M.Kx * X + M.Ky * Y;
				const double S = std::sin(Theta), Co = std::cos(Theta);
				OutHeight += M.Amplitude * Co;
				OutVz += M.Amplitude * M.Omega * S;
				OutSlopeX -= M.Amplitude * M.Kx * S;
				OutSlopeY -= M.Amplitude * M.Ky * S;
			}
		}
	}

	void FOceanSeas::OrbitalVelocity(double X, double Y, double T, double Depth, double& OutU, double& OutV) const
	{
		OutU = OutV = 0.0;
		for (int C = 0; C < NumCascades; ++C)
		{
			if (Modes[C].empty()) continue;
			double V[2];
			ReadKeys(C, T, X, Y, 4, 2, V);
			const double Decay = std::exp(-VelocityK[C] * std::max(Depth, 0.0));
			OutU += Decay * V[0];
			OutV += Decay * V[1];
		}
	}

	void FOceanSeas::OrbitalAcceleration(double X, double Y, double T, double Depth, double& OutAx, double& OutAy) const
	{
		OutAx = OutAy = 0.0;
		for (int C = 0; C < NumCascades; ++C)
		{
			if (Modes[C].empty()) continue;
			double V[2], Rate[2];
			ReadKeys(C, T, X, Y, 4, 2, V, Rate);
			const double Decay = std::exp(-VelocityK[C] * std::max(Depth, 0.0));
			OutAx += Decay * Rate[0];
			OutAy += Decay * Rate[1];
		}
	}

	void FOceanSeas::ModeList(std::vector<FOceanModeInfo>& Out) const
	{
		Out.clear();
		for (int C = 0; C < NumCascades; ++C)
			for (const FMode& M : Modes[C])
			{
				FOceanModeInfo I;
				I.Kx = M.Kx;
				I.Ky = M.Ky;
				I.Omega = M.Omega;
				I.Variance = 0.5 * M.Amplitude * M.Amplitude;
				I.Phase = M.Phase;
				I.Along = M.Along;
				I.Cascade = C;
				Out.push_back(I);
			}
	}

	void FOceanSeas::NodePosition(int C, int I, int J, double& OutX, double& OutY) const
	{
		const double Lx = I * CellSize[C], Ly = J * CellSize[C];
		OutX = Cos[C] * Lx - Sin[C] * Ly;
		OutY = Sin[C] * Lx + Cos[C] * Ly;
	}
}

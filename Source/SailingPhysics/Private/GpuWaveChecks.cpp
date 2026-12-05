#include "GpuWaveChecks.h"
#include "GpuWaveReference.h"
#include "GpuWakeReference.h"
#include "PortableRandom.h"
#include "WaveDetail.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Sailing
{
	namespace
	{
		std::string Format(const char* Fmt, double A = 0.0, double B = 0.0, double C = 0.0, double D = 0.0, double E = 0.0, double F = 0.0)
		{
			char Buf[512];
			std::snprintf(Buf, sizeof(Buf), Fmt, A, B, C, D, E, F);
			return Buf;
		}

		FWaveDetail Configured(double WindMs)
		{
			FWaveDetailParams P;
			P.WindMs = WindMs;
			P.TravelDirRad = 0.7;
			P.FetchMeters = 8000.0;
			P.SplitHz = 0.65727;      // AWaterSurface::SplitHz
			P.Choppiness = 1.5;       // AWaterSurface::Choppiness
			P.Development = 0.8;
			FWaveDetail D;
			D.Configure(P, { FWaveDetail::ChopCascade(), FWaveDetail::RippleCascade(), FWaveDetail::CapillaryCascade(), FWaveDetail::LongChopCascade() });
			return D;
		}

		/** The largest difference over the largest value of the CPU's field. */
		double Relative(const std::vector<float>& Gpu, const std::vector<float>& Cpu)
		{
			double Diff = 0.0, Ref = 0.0;
			for (size_t I = 0; I < Cpu.size() && I < Gpu.size(); ++I)
			{
				Diff = std::max(Diff, double(std::fabs(Gpu[I] - Cpu[I])));
				Ref = std::max(Ref, double(std::fabs(Cpu[I])));
			}
			return Ref > 0.0 ? Diff / Ref : Diff;
		}

		double Absolute(const std::vector<float>& Gpu, const std::vector<float>& Cpu)
		{
			double Diff = 0.0;
			for (size_t I = 0; I < Cpu.size() && I < Gpu.size(); ++I) Diff = std::max(Diff, double(std::fabs(Gpu[I] - Cpu[I])));
			return Diff;
		}

		const char* CascadeName(int C) { return C == 0 ? "chop" : C == 1 ? "ripples" : C == 2 ? "capillaries" : "long chop"; }

		/** One cascade at T on both sides; returns the worst relative field error and the Jacobian's absolute one. */
		void Compare(const FWaveDetail& D, int C, double TBase, double T, double Scale, double& OutRel, double& OutJ)
		{
			std::vector<float> Packed;
			D.PackModes(C, TBase, Packed);
			FWaveDetail::FGrid Cpu;
			D.Evaluate(C, T, Cpu, Scale);
			FGpuWaveReference::FGrid Gpu;
			FGpuWaveReference::Evaluate(Packed, D.Spec(C).N, float(T - TBase), float(Scale), 1.5f, Gpu);
			OutRel = std::max({ Relative(Gpu.H, Cpu.H), Relative(Gpu.Dx, Cpu.Dx), Relative(Gpu.Dy, Cpu.Dy), Relative(Gpu.Sx, Cpu.Sx), Relative(Gpu.Sy, Cpu.Sy) });
			OutJ = Absolute(Gpu.J, Cpu.J);
		}
	}

	FGpuWaveCheck GpuWaveChecks::MatchesCpu()
	{
		FGpuWaveCheck R{ "MatchesCpu", true, {} };
		for (double Wind : { 5.0, 10.0, 15.0 })
		{
			const FWaveDetail D = Configured(Wind);
			double WorstRel = 0.0, WorstJ = 0.0;
			int WorstC = 0;
			for (double T : { 0.0, 12.34, 3600.5, 86400.75 })
			{
				const double TBase = std::floor(T / 60.0) * 60.0;
				for (int C = 0; C < D.NumCascades(); ++C)
				{
					double Rel = 0.0, J = 0.0;
					Compare(D, C, TBase, T, 0.9, Rel, J);
					if (Rel > WorstRel) { WorstRel = Rel; WorstC = C; }
					WorstJ = std::max(WorstJ, J);
				}
			}
			R.Lines.push_back(Format("%.0f m/s: worst field error %.2e of its largest value, Jacobian %.2e", Wind, WorstRel, WorstJ)
				+ " (" + CascadeName(WorstC) + ")");
			R.bPass = R.bPass && WorstRel < 1e-4 && WorstJ < 1e-4;
		}
		return R;
	}

	FGpuWaveCheck GpuWaveChecks::LongClock()
	{
		FGpuWaveCheck R{ "LongClock", true, {} };
		const FWaveDetail D = Configured(10.0);
		struct FCase { double TBase, T; };
		for (const FCase& K : { FCase{ 3600.0, 3689.9 }, FCase{ 1.0e6, 1.0e6 + 59.5 }, FCase{ 1.0e6, 1.0e6 + 89.9 } })
		{
			double WorstRel = 0.0, WorstJ = 0.0;
			for (int C = 0; C < D.NumCascades(); ++C)
			{
				double Rel = 0.0, J = 0.0;
				Compare(D, C, K.TBase, K.T, 1.0, Rel, J);
				WorstRel = std::max(WorstRel, Rel);
				WorstJ = std::max(WorstJ, J);
			}
			R.Lines.push_back(Format("base %.1f s, %.1f s after it: worst field error %.2e, Jacobian %.2e", K.TBase, K.T - K.TBase, WorstRel, WorstJ));
			// The phase omega t in float loses about 6e-8 of itself: 4e-4 rad for the capillaries (73 rad/s) at 90 s. Still
			// under half a half-float step (the maps' storage, 4.9e-4 of the value).
			R.bPass = R.bPass && WorstRel < 4.9e-4 && WorstJ < 2.5e-4;
		}
		return R;
	}

	FGpuWaveCheck GpuWaveChecks::CapJacobian()
	{
		FGpuWaveCheck R{ "CapJacobian", true, {} };
		for (double Wind : { 3.0, 6.0, 10.0, 15.0 })
		{
			const FWaveDetail D = Configured(Wind);
			const double T = 1234.567, TBase = 1200.0;
			std::vector<float> Packed;
			D.PackModes(0, TBase, Packed);
			FWaveDetail::FGrid Cpu;
			D.Evaluate(0, T, Cpu, 1.0);
			FGpuWaveReference::FGrid Gpu;
			FGpuWaveReference::Evaluate(Packed, D.Spec(0).N, float(T - TBase), 1.f, 1.5f, Gpu);
			int Whole = 0;
			float Edge = 0.f;
			FGpuWaveReference::BlurRadius(FWaveDetail::CapBlurMeters(Wind), D.Spec(0).Tile, D.Spec(0).N, Whole, Edge);
			FGpuWaveReference::CapJacobian(Gpu, D.Spec(0).Tile, Whole, Edge);
			const double Err = Absolute(Gpu.JCap, Cpu.JCap);
			R.Lines.push_back(Format("%.0f m/s: blur %.2f texels, whitecap Jacobian within %.2e", Wind, Whole + Edge, Err));
			R.bPass = R.bPass && Err < 1e-4;
		}
		return R;
	}

	FGpuWaveCheck GpuWaveChecks::FoldTable()
	{
		FGpuWaveCheck R{ "FoldTable", true, {} };
		const FWaveDetail D = Configured(12.0);
		const double T = 77.7, TBase = 60.0;
		const int Long = 3;
		std::vector<float> Packed;
		FWaveDetail::FGrid CpuChop, CpuLong;
		D.Evaluate(0, T, CpuChop, 1.0);
		D.Evaluate(Long, T, CpuLong, 1.0);
		FGpuWaveReference::FGrid Chop, LongG;
		D.PackModes(0, TBase, Packed);
		FGpuWaveReference::Evaluate(Packed, D.Spec(0).N, float(T - TBase), 1.f, 1.5f, Chop);
		D.PackModes(Long, TBase, Packed);
		FGpuWaveReference::Evaluate(Packed, D.Spec(Long).N, float(T - TBase), 1.f, 1.5f, LongG);
		int Whole = 0;
		float Edge = 0.f;
		FGpuWaveReference::BlurRadius(FWaveDetail::CapBlurMeters(12.0), D.Spec(0).Tile, D.Spec(0).N, Whole, Edge);
		FGpuWaveReference::CapJacobian(Chop, D.Spec(0).Tile, Whole, Edge);
		FGpuWaveReference::CapJacobianExact(LongG);
		const FWaveDetail::FCascadeSpec LS = D.Spec(Long);
		// The CPU's (UpdateDetail's blend task): the chop's JCap times the long chop's sampled where the texel is.
		const int N = D.Spec(0).N;
		const double Cell = D.Spec(0).Tile / N;
		std::vector<double> CpuJ(size_t(N) * N);
		for (int Row = 0; Row < N; ++Row)
			for (int Col = 0; Col < N; ++Col)
			{
				double GX = 0.0, GY = 0.0;
				FWaveDetail::ToGrid(LS, Row * Cell, Col * Cell, GX, GY);
				CpuJ[size_t(Row) * N + Col] = CpuChop.JCap[size_t(Row) * N + Col] * FWaveDetail::SampleCapJ(CpuLong, GX, GY);
			}
		// Thresholds where this sea's folds are (its lowest 2% on the first entry), so the ramps are well populated.
		std::vector<double> Sorted = CpuJ;
		std::sort(Sorted.begin(), Sorted.end());
		const float Step = 0.04f, Ramp = 0.05f;   // AWaterSurface::CapRamp
		const float First = float(Sorted[Sorted.size() / 50]);
		std::vector<float> Table;
		FGpuWaveReference::FoldTable(Chop, D.Spec(0).Tile, &LongG, LS.Tile, std::cos(LS.Rotation), std::sin(LS.Rotation), First, Step, Ramp, Table);
		double Worst = 0.0;
		int Ramped = 0;
		for (size_t I = 0; I < CpuJ.size(); ++I)
			for (int K = 0; K < 4; ++K)
			{
				// AWaterSurface::CapTableEntry
				const double Cpu = std::min(1.0, std::max(0.0, (First + K * Step - CpuJ[I]) / Ramp + 0.5));
				if (Cpu > 0.0 && Cpu < 1.0) ++Ramped;
				Worst = std::max(Worst, std::fabs(Cpu - Table[4 * I + K]));
			}
		R.Lines.push_back(Format("fold table within %.2e of the CPU's (%.0f entries on the ramp)", Worst, double(Ramped)));
		R.bPass = Worst < 2e-3 && Ramped > 100;
		return R;
	}

	FGpuWaveCheck GpuWaveChecks::Mips()
	{
		FGpuWaveCheck R{ "Mips", true, {} };
		const int N = 64;
		FPortableRandom Rng(11);
		std::vector<float> Level(size_t(N) * N * 4);
		for (float& V : Level) V = float(Rng.Gaussian());
		std::vector<std::vector<float>> Chain;
		FGpuWaveReference::MipChain(Level, N, Chain);
		double Worst = 0.0;
		std::vector<double> Up(Level.begin(), Level.end());
		int S = N;
		for (size_t M = 1; M < Chain.size(); ++M)
		{
			const int H = S / 2;
			std::vector<double> Next(size_t(H) * H * 4);
			for (int Row = 0; Row < H; ++Row)
				for (int Col = 0; Col < H; ++Col)
					for (int K = 0; K < 4; ++K)
					{
						const double V = 0.25 * (Up[(size_t(2 * Row) * S + 2 * Col) * 4 + K] + Up[(size_t(2 * Row) * S + 2 * Col + 1) * 4 + K]
							+ Up[(size_t(2 * Row + 1) * S + 2 * Col) * 4 + K] + Up[(size_t(2 * Row + 1) * S + 2 * Col + 1) * 4 + K]);
						Next[(size_t(Row) * H + Col) * 4 + K] = V;
						Worst = std::max(Worst, std::fabs(V - Chain[M][(size_t(Row) * H + Col) * 4 + K]));
					}
			Up = Next;
			S = H;
		}
		R.Lines.push_back(Format("%.0f levels from %.0f^2, box averages within %.2e", double(Chain.size()), double(N), Worst));
		R.bPass = Worst < 1e-6 && Chain.size() == 7 && Chain.back().size() == 4;
		return R;
	}

	FGpuWaveCheck GpuWaveChecks::RoundTrip()
	{
		FGpuWaveCheck R{ "RoundTrip", true, {} };
		for (int N : { 64, 256, 512 })
		{
			FPortableRandom Rng(static_cast<uint32_t>(N));
			std::vector<float> In(size_t(N) * N * 2);
			for (float& V : In) V = float(Rng.Gaussian());
			std::vector<float> Work = In;
			FGpuWaveReference::Fft2(Work, N, -1.f);
			FGpuWaveReference::Fft2(Work, N, 1.f);
			double Worst = 0.0;
			const double Norm = 1.0 / (double(N) * N);
			for (size_t I = 0; I < In.size(); ++I) Worst = std::max(Worst, std::fabs(Work[I] * Norm - In[I]));
			R.Lines.push_back(Format("%.0f^2: forward then inverse within %.2e", double(N), Worst));
			R.bPass = R.bPass && Worst < 1e-5;
		}
		return R;
	}

	namespace
	{
		/** A hull-like pressure patch for the wake checks: an elliptic draft (half length A, half beam B, 0.25 m deep at its
		 *  middle) at (X, Y) m from the grid's corner, heading north, stirring at Speed (FWakeGrid's rules: full from 2.5 m/s,
		 *  mid-stir fading from 20% to 65% of the half beam). */
		FGpuWakeReference::FStamp PatchStamp(const FGpuWakeReference& W, double X, double Y, double Speed, std::vector<FGpuWakeReference::FHullNear>& OutNear)
		{
			const double A = 1.2, B = 0.45, Deep = 0.25;
			const size_t NN = size_t(W.N) * size_t(W.N);
			FGpuWakeReference::FStamp S;
			S.Depth.assign(NN, 0.f);
			S.Stir.assign(NN, 0.f);
			S.StirMid.assign(NN, 0.f);
			const float St = float(std::min(std::fabs(Speed) / 2.5, 1.0));
			for (int R = 0; R < W.N; ++R)
			{
				for (int C = 0; C < W.N; ++C)
				{
					const double Px = (R + 0.5) * W.Cell - X, Py = (C + 0.5) * W.Cell - Y;
					const double E = 1.0 - (Px * Px) / (A * A) - (Py * Py) / (B * B);
					if (E <= 0.0) continue;
					const size_t I = size_t(R) * W.N + C;
					S.Depth[I] = float(Deep * E);
					if (S.Depth[I] > 0.02f)
					{
						S.Stir[I] = St;
						const double Side = std::min(std::fabs(Py) / B, 1.0);
						const double T = std::min(std::max((Side - 0.2) / 0.45, 0.0), 1.0);
						S.StirMid[I] = float(St * (1.0 - T * T * (3.0 - 2.0 * T)));
					}
				}
			}
			FGpuWakeReference::FHullNear Hn;
			Hn.X = float(X);
			Hn.Y = float(Y);
			Hn.ReachSq = float((2.0 * A + 2.0) * (2.0 * A + 2.0));
			Hn.NearStir = St;
			Hn.Froude = float(std::fabs(Speed) / std::sqrt(9.81 * 2.0 * A));
			OutNear.assign(1, Hn);
			return S;
		}

		/** Runs the patch north at Speed from X0 for Seconds, each step of the list in turn (cycled), the patch placed at each
		 *  step's middle time. */
		void RunPatch(FGpuWakeReference& W, double X0, double Y0, double Speed, double Seconds, const std::vector<float>& Steps)
		{
			double T = 0.0;
			size_t K = 0;
			std::vector<FGpuWakeReference::FHullNear> Near;
			while (T < Seconds - 1e-9)
			{
				const float Dt = float(std::min(double(Steps[K++ % Steps.size()]), Seconds - T));
				const FGpuWakeReference::FStamp S = PatchStamp(W, X0 + Speed * (T + 0.5 * Dt), Y0, Speed, Near);
				W.Step(Dt, S, Near);
				T += Dt;
			}
		}
	}

	FGpuWaveCheck GpuWaveChecks::WakeExactSteps()
	{
		FGpuWaveCheck Out;
		Out.Name = "WakeExactSteps";
		const int N = 64;
		const float Cell = 0.25f;
		auto Run = [&](int Count)
		{
			FGpuWakeReference W;
			W.Init(N, Cell);
			for (int R = 0; R < N; ++R)
			{
				for (int C = 0; C < N; ++C)
				{
					const double Dx = (R + 0.5 - 0.5 * N) * Cell, Dy = (C + 0.5 - 0.5 * N) * Cell;
					W.H[size_t(R) * N + C] = float(0.1 * std::exp(-(Dx * Dx + Dy * Dy) / 1.0));
				}
			}
			FGpuWakeReference::FStamp Flat;
			Flat.Depth.assign(size_t(N) * N, 0.f);
			Flat.Stir = Flat.Depth;
			Flat.StirMid = Flat.Depth;
			for (int I = 0; I < Count; ++I) W.Step(float(4.0 / 30.0 / Count), Flat, {});
			return W.H;
		};
		const std::vector<float> One = Run(1), Two = Run(2), Four = Run(4);
		double Ref = 0.0, D2 = 0.0, D4 = 0.0;
		for (int R = 16; R < N - 16; ++R)
		{
			for (int C = 16; C < N - 16; ++C)
			{
				const size_t I = size_t(R) * N + C;
				Ref = std::max(Ref, double(std::fabs(One[I])));
				D2 = std::max(D2, double(std::fabs(Two[I] - One[I])));
				D4 = std::max(D4, double(std::fabs(Four[I] - One[I])));
			}
		}
		const double Rel = std::max(D2, D4) / std::max(Ref, 1e-12);
		Out.bPass = Ref > 0.01 && Rel < 1e-4;
		Out.Lines.push_back(Format("a 0.1 m bump after 4/30 s: one step vs two %.2e, vs four %.2e of its height %.4f m", D2 / Ref, D4 / Ref, Ref));
		return Out;
	}

	FGpuWaveCheck GpuWaveChecks::WakeKelvin()
	{
		FGpuWaveCheck Out;
		Out.Name = "WakeKelvin";
		const int N = 256;
		const float Cell = 0.25f;
		const double Speed = 1.5, Seconds = 22.0, X0 = 10.0, Y0 = 0.5 * N * Cell;
		FGpuWakeReference W;
		W.Init(N, Cell);
		RunPatch(W, X0, Y0, Speed, Seconds, { float(1.0 / 15.0) });
		const double Bow = X0 + Speed * Seconds;
		std::vector<double> Angles;
		for (double Astern = 4.0; Astern <= 14.0 + 1e-9; Astern += 0.5)
		{
			const int R = int((Bow - Astern) / Cell);
			for (int Side = -1; Side <= 1; Side += 2)
			{
				double Best = 0.0, BestY = 0.0;
				for (int K = 2; K < int(0.45 * N); ++K)
				{
					const int C = int(Y0 / Cell) + Side * K;
					if (C < 0 || C >= N) break;
					const double A = std::fabs(W.H[size_t(R) * N + C]);
					if (A > Best) { Best = A; BestY = (K + 0.5) * Cell; }
				}
				Angles.push_back(std::atan2(BestY, Astern) * 180.0 / 3.14159265358979);
			}
		}
		std::sort(Angles.begin(), Angles.end());
		const double Median = Angles[Angles.size() / 2];
		Out.bPass = Median > 15.0 && Median < 24.0;
		Out.Lines.push_back(Format("highest waves %.1f deg off the track (median of %.0f rows, quartiles %.1f to %.1f); Kelvin 19.5",
			Median, double(Angles.size()), Angles[Angles.size() / 4], Angles[3 * Angles.size() / 4]));
		return Out;
	}

	FGpuWaveCheck GpuWaveChecks::WakeFrameTime()
	{
		FGpuWaveCheck Out;
		Out.Name = "WakeFrameTime";
		const int N = 128;
		const float Cell = 0.25f;
		const double Speed = 1.8, Seconds = 8.0, X0 = 6.0, Y0 = 0.5 * N * Cell;
		FGpuWakeReference Fixed, Frames;
		Fixed.Init(N, Cell);
		Frames.Init(N, Cell);
		RunPatch(Fixed, X0, Y0, Speed, Seconds, { float(1.0 / 30.0) });
		RunPatch(Frames, X0, Y0, Speed, Seconds, { float(1.0 / 60.0), float(1.0 / 45.0), float(1.0 / 75.0), float(1.0 / 52.0), float(1.0 / 48.0) });
		double Sq = 0.0, DiffSq = 0.0, FoamA = 0.0, FoamB = 0.0;
		for (size_t I = 0; I < Fixed.H.size(); ++I)
		{
			Sq += double(Fixed.H[I]) * Fixed.H[I];
			DiffSq += double(Frames.H[I] - Fixed.H[I]) * (Frames.H[I] - Fixed.H[I]);
			FoamA += Fixed.Foam[I];
			FoamB += Frames.Foam[I];
		}
		const double Rel = std::sqrt(DiffSq / std::max(Sq, 1e-20));
		const double FoamRel = std::fabs(FoamB - FoamA) / std::max(FoamA, 1e-9);
		Out.bPass = Sq > 0.0 && Rel < 0.1 && FoamRel < 0.15;
		Out.Lines.push_back(Format("heights: RMS difference %.3f of the wake's RMS %.4f m; foam total %.1f vs %.1f at 30 Hz (%.3f)",
			Rel, std::sqrt(Sq / double(Fixed.H.size())), FoamB, FoamA, FoamRel));
		return Out;
	}

	std::vector<FGpuWaveCheck> GpuWaveChecks::RunAll()
	{
		return { MatchesCpu(), LongClock(), CapJacobian(), FoldTable(), Mips(), RoundTrip(), WakeExactSteps(), WakeKelvin(), WakeFrameTime() };
	}
}

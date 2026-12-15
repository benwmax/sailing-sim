#include "GpuWaveChecks.h"
#include "HullFlow.h"
#include "GpuWaveReference.h"
#include "GpuWakeReference.h"
#include "GpuSprayReference.h"
#include "BoatModel.h"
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

	FGpuWaveCheck GpuWaveChecks::WakeBubbles()
	{
		FGpuWaveCheck Out;
		Out.Name = "WakeBubbles";
		const int N = 128;
		const float Cell = 0.25f;
		const double Speed = 2.6, Seconds = 10.0, X0 = 2.0, Y0 = 0.5 * N * Cell;
		FGpuWakeReference W;
		W.Init(N, Cell);
		W.bBubbles = true;
		RunPatch(W, X0, Y0, Speed, Seconds, { float(1.0 / 30.0) });
		// How far astern of her stern each reaches (the last row behind her with any cell over 0.2), and how much water (over 0.1).
		const double Stern = X0 + Speed * Seconds - 1.2;
		auto Reach = [&](const std::vector<float>& F)
		{
			double Far = 0.0;
			for (int R = 0; R < N; ++R)
			{
				const double X = (R + 0.5) * Cell;
				if (X >= Stern) continue;
				for (int C = 0; C < N; ++C)
				{
					if (W.At(F, R, C) > 0.2f) { Far = std::max(Far, Stern - X); break; }
				}
			}
			return Far;
		};
		auto Cover = [&](const std::vector<float>& F)
		{
			int Count = 0;
			for (float V : F) Count += V > 0.1f ? 1 : 0;
			return Count;
		};
		const double FoamReach = Reach(W.Foam), BubbleReach = Reach(W.Slick);
		const int FoamCover = Cover(W.Foam), BubbleCover = Cover(W.Slick);
		float Lo = 1e9f, Hi = -1e9f;
		for (float V : W.Slick) { Lo = std::min(Lo, V); Hi = std::max(Hi, V); }
		// She leaves (no stamp): 6 s later what is left.
		double Before = 0.0, After = 0.0;
		for (float V : W.Slick) Before += V;
		FGpuWakeReference::FStamp Flat;
		Flat.Depth.assign(size_t(N) * N, 0.f);
		Flat.Stir = Flat.Depth;
		Flat.StirMid = Flat.Depth;
		for (int I = 0; I < 180; ++I) W.Step(float(1.0 / 30.0), Flat, {});
		for (float V : W.Slick) After += V;
		const double Left = After / std::max(Before, 1e-9);
		Out.bPass = BubbleReach > FoamReach + 2.0 && BubbleCover > FoamCover && Lo >= 0.f && Hi <= 1.f && Hi > 0.5f && Left > 0.1 && Left < 0.75;
		Out.Lines.push_back(Format("astern of her (over 0.2): bubbles reach %.1f m, foam %.1f m; cells over 0.1: bubbles %.0f, foam %.0f; range %.3f..%.3f",
			BubbleReach, FoamReach, BubbleCover, FoamCover, double(Lo), double(Hi)));
		Out.Lines.push_back(Format("6 s after she has gone: %.3f of the bubbles left", Left));
		return Out;
	}

	FGpuWaveCheck GpuWaveChecks::WakeLap()
	{
		FGpuWaveCheck Out;
		Out.Name = "WakeLap";
		const int N = 64;
		const float Cell = 0.25f;
		const double X = 0.5 * N * Cell, Y = 0.5 * N * Cell;
		auto Run = [&](float Lap)
		{
			FGpuWakeReference W;
			W.Init(N, Cell);
			std::vector<FGpuWakeReference::FHullNear> Near;
			const FGpuWakeReference::FStamp S = PatchStamp(W, X, Y, 0.0, Near);
			Near[0].Lap = Lap;
			for (int I = 0; I < 10; ++I) W.Step(float(1.0 / 30.0), S, Near);
			int Ring = 0, Under = 0, Off = 0;
			float RingMin = 1.f;
			for (int R = 0; R < N; ++R)
			{
				for (int C = 0; C < N; ++C)
				{
					const size_t I = size_t(R) * N + C;
					const float D = S.Depth[I];
					float Beside = 0.f;
					if (R > 0) Beside = std::max(Beside, S.Depth[I - N]);
					if (R < N - 1) Beside = std::max(Beside, S.Depth[I + N]);
					if (C > 0) Beside = std::max(Beside, S.Depth[I - 1]);
					if (C < N - 1) Beside = std::max(Beside, S.Depth[I + 1]);
					const double Px = (R + 0.5) * Cell - X, Py = (C + 0.5) * Cell - Y;
					const double E = Px * Px / (2.2 * 2.2) + Py * Py / (1.45 * 1.45);   // a metre off her (A 1.2, B 0.45)
					if (D < 0.005f && Beside > 0.02f)
					{
						++Ring;
						RingMin = std::min(RingMin, W.Foam[I]);
					}
					else if (D > 0.02f) Under += W.Foam[I] > 0.05f ? 1 : 0;
					else if (E > 1.0) Off += W.Foam[I] > 0.05f ? 1 : 0;
				}
			}
			struct FResult { int Ring, Under, Off; float RingMin; };
			return FResult{ Ring, Under, Off, RingMin };
		};
		const auto With = Run(0.5f), Without = Run(0.f);
		// The first step's push churns a little foam under her and round her with or without it: the waterline foam adds none there.
		Out.bPass = With.Ring > 8 && With.RingMin >= 0.499f && With.Under == Without.Under && With.Off == Without.Off && Without.RingMin < 0.05f;
		Out.Lines.push_back(Format("Lap 0.5: %.0f waterline cells, the least foam there %.3f; foamy cells under her %.0f, a metre off %.0f",
			With.Ring, double(With.RingMin), With.Under, With.Off));
		Out.Lines.push_back(Format("Lap 0 (the player's boat): the least foam on her waterline cells %.3f; under her %.0f, a metre off %.0f",
			double(Without.RingMin), Without.Under, Without.Off));
		return Out;
	}

	FGpuWaveCheck GpuWaveChecks::WakeFineGrid()
	{
		FGpuWaveCheck Out;
		Out.Name = "WakeFineGrid";
		const int NMain = 128, NFine = 256, Ratio = 4;
		const float CellMain = 0.25f, CellFine = CellMain / float(Ratio);
		const double Speed = 2.6, Seconds = 6.0, X0 = 6.0, Y0 = 0.5 * NMain * CellMain;
		FGpuWakeReference Main, Fine;
		Main.Init(NMain, CellMain);
		Fine.Init(NFine, CellFine);
		// The fine grid's corner in the main grid's frame, on the main lattice at the start (so its cells nest 4 x 4).
		const double Size = NFine * CellFine;
		double CornerX = X0 - 0.5 * Size, CornerY = Y0 - 0.5 * Size;
		std::vector<FGpuWakeReference::FHullNear> NearM, NearF;
		const double Dt = 1.0 / 30.0;
		int Moves = 0;
		for (double T = 0.0; T < Seconds - 1e-9; T += Dt)
		{
			const double X = X0 + Speed * (T + 0.5 * Dt);
			// FWakeGrid::FollowCorner at HullFlow::kFineFollowShare: whole fine cells, before the step.
			const double OffX = X - (CornerX + 0.5 * Size), OffY = Y0 - (CornerY + 0.5 * Size);
			if (std::fabs(OffX) >= HullFlow::kFineFollowShare * Size || std::fabs(OffY) >= HullFlow::kFineFollowShare * Size)
			{
				const int DR = int(std::lround(OffX / CellFine)), DC = int(std::lround(OffY / CellFine));
				Fine.Shift(DR, DC);
				CornerX += DR * CellFine;
				CornerY += DC * CellFine;
				++Moves;
			}
			Main.Step(float(Dt), PatchStamp(Main, X, Y0, Speed, NearM), NearM);
			Fine.Step(float(Dt), PatchStamp(Fine, X - CornerX, Y0 - CornerY, Speed, NearF), NearF);
		}
		// The fine grid averaged onto the main cells it covers wholly, where it is drawn alone (FineWeight 1).
		const int OffR = int(std::lround(CornerX / CellMain * Ratio)), OffC = int(std::lround(CornerY / CellMain * Ratio));
		double Sab = 0.0, Saa = 0.0, Sbb = 0.0, Sa = 0.0, Sb = 0.0;
		int Count = 0;
		for (int R = 0; R < NMain; ++R)
		{
			for (int C = 0; C < NMain; ++C)
			{
				const int FR = R * Ratio - OffR, FC = C * Ratio - OffC;
				if (FR < 0 || FC < 0 || FR + Ratio > NFine || FC + Ratio > NFine) continue;
				const float Edge = std::min(std::min(float(FR), float(NFine - FR - Ratio)), std::min(float(FC), float(NFine - FC - Ratio))) * CellFine;
				if (HullFlow::FineWeight(Edge, CellFine) < 1.f) continue;
				double Avg = 0.0;
				for (int Y = 0; Y < Ratio; ++Y)
					for (int X = 0; X < Ratio; ++X) Avg += Fine.At(Fine.H, FR + Y, FC + X);
				Avg /= double(Ratio * Ratio);
				const double M = Main.At(Main.H, R, C);
				Sab += Avg * M; Saa += Avg * Avg; Sbb += M * M; Sa += Avg; Sb += M;
				++Count;
			}
		}
		const double Corr = Count > 1 ? (Sab - Sa * Sb / Count) / std::sqrt(std::max((Saa - Sa * Sa / Count) * (Sbb - Sb * Sb / Count), 1e-30)) : 0.0;
		// Slope RMS over the same water, each from its own cells.
		auto SlopeRms = [](const FGpuWakeReference& W, int R0, int R1, int C0, int C1)
		{
			double Sum = 0.0;
			int K = 0;
			for (int R = std::max(R0, 1); R < std::min(R1, W.N - 1); ++R)
				for (int C = std::max(C0, 1); C < std::min(C1, W.N - 1); ++C)
				{
					const double Gx = (W.At(W.H, R + 1, C) - W.At(W.H, R - 1, C)) / (2.0 * W.Cell);
					const double Gy = (W.At(W.H, R, C + 1) - W.At(W.H, R, C - 1)) / (2.0 * W.Cell);
					Sum += Gx * Gx + Gy * Gy;
					++K;
				}
			return std::sqrt(Sum / std::max(K, 1));
		};
		const int Inner = int(std::ceil((HullFlow::kSponge * CellFine + HullFlow::kFineInsetM + HullFlow::kFineBlendM) / CellFine));
		const double FineSlope = SlopeRms(Fine, Inner, NFine - Inner, Inner, NFine - Inner);
		const int MR0 = (Inner + OffR) / Ratio + 1, MR1 = (NFine - Inner + OffR) / Ratio - 1;
		const int MC0 = (Inner + OffC) / Ratio + 1, MC1 = (NFine - Inner + OffC) / Ratio - 1;
		const double MainSlope = SlopeRms(Main, MR0, MR1, MC0, MC1);
		float FineMax = 0.f, MainMax = 0.f;
		for (float V : Fine.H) FineMax = std::max(FineMax, V);
		for (float V : Main.H) MainMax = std::max(MainMax, V);
		Out.bPass = Count > 100 && Corr > 0.8 && FineSlope > MainSlope && Moves > 10;
		Out.Lines.push_back(Format("fine (0.0625 m, %.0f moves) averaged onto %.0f main cells: correlation %.3f with the main grid (0.25 m)",
			Moves, Count, Corr));
		Out.Lines.push_back(Format("slope RMS over her water: fine %.4f, main %.4f; highest crest fine %.4f m, main %.4f m",
			FineSlope, MainSlope, double(FineMax), double(MainMax)));
		return Out;
	}

	FGpuWaveCheck GpuWaveChecks::HullFlowLayout()
	{
		FGpuWaveCheck Out;
		Out.Name = "HullFlowLayout";
		bool bOk = true;
		struct FBoat { const char* Name; float Length, MainCell; bool bWanted; };
		// Overall lengths (m) and the main grid's cell on High (FWakeGrid::CellFor: 3.5 lengths over 256 cells, 0.25 m least).
		const FBoat Boats[] = { { "J/22", 6.86f, 0.25f, true }, { "Hobie 16", 5.05f, 0.25f, true }, { "a 12.8 m cat", 12.8f, 0.25f, true },
			{ "the frigate", 55.f, 0.76f, false } };
		for (int Ultra = 0; Ultra < 2; ++Ultra)
		{
			const int N = Ultra ? HullFlow::kFineCellsUltra : HullFlow::kFineCellsHigh;
			const int MaxQuads = Ultra ? HullFlow::kPatchQuadsUltra : HullFlow::kPatchQuadsHigh;
			const float BaseSpacing = Ultra ? HullFlow::kPatchSpacingUltra : HullFlow::kPatchSpacingHigh;
			for (const FBoat& B : Boats)
			{
				const float Cell = HullFlow::FineCellFor(N, Ultra ? HullFlow::kFineBaseUltra : HullFlow::kFineBaseHigh, B.Length);
				const bool bOn = HullFlow::FineWorthIt(Cell, B.MainCell);
				bOk = bOk && bOn == B.bWanted;
				char Buf[256];
				if (!bOn)
				{
					std::snprintf(Buf, sizeof(Buf), "%s %s: off (fine cell %.3f m of a %.2f m main cell)", Ultra ? "Ultra" : "High", B.Name,
						double(Cell), double(B.MainCell));
					Out.Lines.push_back(Buf);
					continue;
				}
				const float Size = float(N) * Cell;
				const float Spacing = HullFlow::PatchSpacingFor(N, Cell, MaxQuads, BaseSpacing);
				const int Quads = HullFlow::PatchQuadsFor(N, Cell, MaxQuads, BaseSpacing);
				const float Side = float(Quads) * Spacing;
				// The patch's edge (centred, off by up to a spacing): out of the grid's sponge; the hull inside the full-weight
				// water with a metre to spare each end.
				const float PatchEdge = 0.5f * (Size - Side) - Spacing;
				const float Full = float(HullFlow::kSponge) * Cell + HullFlow::kFineInsetM + HullFlow::kFineBlendM;
				const bool bFits = PatchEdge >= float(HullFlow::kSponge) * Cell && Size - 2.f * Full >= B.Length + 2.f;
				bOk = bOk && bFits;
				std::snprintf(Buf, sizeof(Buf), "%s %s: fine grid %d x %.3f m = %.1f m, patch %d x %.3f m = %.1f m, full-weight water %.1f m (her %.1f m)%s",
					Ultra ? "Ultra" : "High", B.Name, N, double(Cell), double(Size), Quads, double(Spacing), double(Side), double(Size - 2.f * Full),
					double(B.Length), bFits ? "" : " DOES NOT FIT");
				Out.Lines.push_back(Buf);
			}
		}
		// The rings: none dropped at the patch's edge or within a ring cell of it, the whole drop two cells in, a ring a
		// quarter of the patch never dropped; the fine weight 0 in the sponge and 1 past the blend.
		bOk = bOk && HullFlow::RingDrop(0.f, 0.5f, 14.f) == 0.f && HullFlow::RingDrop(0.5f, 0.5f, 14.f) == 0.f
			&& HullFlow::RingDrop(1.f, 0.5f, 14.f) == HullFlow::kRingDropM && HullFlow::RingDrop(5.f, 4.f, 14.f) == 0.f
			&& HullFlow::FineWeight(0.4f, 0.06f) == 0.f && HullFlow::FineWeight(1.8f, 0.06f) == 1.f
			&& HullFlow::BubblesFromSlick(1.f) == HullFlow::kSlickBubbles && HullFlow::BubblesFromSlick(-1.f) == 0.f;
		Out.Lines.push_back(Format("ring drop at 0.25 / 0.75 / 1.25 m in (0.5 m ring): %.2f / %.2f / %.2f m; fine weight at 0.9 m in: %.2f",
			double(HullFlow::RingDrop(0.25f, 0.5f, 14.f)), double(HullFlow::RingDrop(0.75f, 0.5f, 14.f)), double(HullFlow::RingDrop(1.25f, 0.5f, 14.f)),
			double(HullFlow::FineWeight(0.9f, 0.06f))));
		Out.bPass = bOk;
		return Out;
	}

	FGpuWaveCheck GpuWaveChecks::SprayFly()
	{
		FGpuWaveCheck Out;
		Out.Name = "SprayFly";
		bool bOk = true;
		// UpdateSpray: V += (g' + (wind - V) k) Dt; P += V Dt (g' = g, k = 1.2; mist and spume g/20, k = 2.5).
		const double Wind[3] = { 9.0, -4.0, 0.0 };
		const float WindF[3] = { 9.f, -4.f, 0.f };
		const struct { int Kind; const char* Name; double V0[3]; } Cases[] = {
			{ 0, "drops", { 1.5, 2.0, 5.5 } }, { 1, "sheet", { -3.0, 1.0, 3.0 } }, { 2, "mist", { 0.5, 0.5, 1.2 } }, { 3, "spume", { 4.0, -1.0, 0.2 } } };
		const double Dt = 1.0 / 60.0;
		for (const auto& C : Cases)
		{
			double P[3] = { 12.0, -30.0, 0.3 }, V[3] = { C.V0[0], C.V0[1], C.V0[2] };
			float PF[3] = { 12.f, -30.f, 0.3f }, VF[3] = { float(C.V0[0]), float(C.V0[1]), float(C.V0[2]) };
			const bool bMist = C.Kind >= 2;
			const double G = bMist ? -9.81 * 0.05 : -9.81, K = bMist ? 2.5 : 1.2;
			double DP = 0.0, DV = 0.0;
			for (int S = 0; S < 90; ++S)
			{
				for (int A = 0; A < 3; ++A) V[A] += ((A == 2 ? G : 0.0) + (Wind[A] - V[A]) * K) * Dt;
				for (int A = 0; A < 3; ++A) P[A] += V[A] * Dt;
				GpuSpray::Fly(PF, VF, C.Kind, WindF, float(Dt));
				for (int A = 0; A < 3; ++A)
				{
					DP = std::max(DP, std::fabs(double(PF[A]) - P[A]));
					DV = std::max(DV, std::fabs(double(VF[A]) - V[A]));
				}
			}
			bOk = bOk && DP < 0.01 && DV < 0.01;
			char Buf[256];
			std::snprintf(Buf, sizeof(Buf), "%s: after 1.5 s at %.1f, %.1f, %.1f m; worst %.2e m, %.2e m/s off", C.Name, P[0], P[1], P[2], DP, DV);
			Out.Lines.push_back(Buf);
		}
		Out.bPass = bOk;
		return Out;
	}

	FGpuWaveCheck GpuWaveChecks::SprayHull()
	{
		FGpuWaveCheck Out;
		Out.Name = "SprayHull";
		bool bOk = true;
		const EBoatType Types[] = { EBoatType::J22, EBoatType::Hobie16, EBoatType::Commonwealth };
		FPortableRandom Rng(20261211u);
		for (EBoatType Type : Types)
		{
			const FBoatModel Model(FBoatConfig::Make(Type));
			const double Depth = Model.HullDepth();
			int Agree = 0, Tried = 0, InsideMissed = 0, OutsideTaken = 0, Deep = 0, Clear = 0;
			for (const FHullShape& H : Model.GetConfig().Hulls)
			{
				// (Well inside: 0.25 m, or a fifth of a slim hull's half beam.)
				const double Margin = std::min(0.25, 0.2 * H.MaxHalfBeam);
				const GpuSpray::FHullBox Box = GpuSpray::HullBoxFor(H, Depth);
				const double Len = H.BowX - H.SternX;
				for (int I = 0; I < 4000; ++I)
				{
					const double X = H.SternX - 0.5 + (Len + 1.0) * Rng.Uniform01();
					const double Half = H.DeckHalfBeam(std::min(std::max(X, H.SternX), H.BowX));
					const double Y = H.CenterY + (Rng.Uniform01() * 2.0 - 1.0) * (H.MaxHalfBeam + 0.5);
					const double Bottom = H.BottomZ(std::min(std::max(X, H.SternX), H.BowX), Y - H.CenterY, Depth);
					const double Sheer = H.SheerHeight(std::min(std::max(X, H.SternX), H.BowX));
					const double Z = Bottom - 0.5 + (Sheer - Bottom + 1.0) * Rng.Uniform01();
					const double AbsY = std::fabs(Y - H.CenterY);
					const bool bTrue = X > H.SternX && X < H.BowX && AbsY < Half && Z < Sheer && Z > Bottom;
					const float L[3] = { float(X), float(Y), float(Z) };
					const bool bGpu = GpuSpray::InsideHull(Box, L);
					++Tried;
					Agree += bTrue == bGpu;
					// Well inside: every surface 0.25 m away (and 0.25 m from her ends); well outside: past one by 0.25 m.
					const double In = std::min({ X - H.SternX, H.BowX - X, Half - AbsY, Sheer - Z, Z - Bottom });
					if (In > Margin) { ++Deep; InsideMissed += !bGpu; }
					const double Past = std::max({ H.SternX - X, X - H.BowX, AbsY - Half, Z - Sheer });
					// (Under her bottom where it rises over the water at her ends, a head or a counter, counts as hers.)
					if (Past > Margin && Z > Bottom) { ++Clear; OutsideTaken += bGpu; }
				}
			}
			const double Share = Tried > 0 ? double(Agree) / Tried : 0.0;
			bOk = bOk && Share >= 0.9 && InsideMissed == 0 && OutsideTaken == 0 && Deep > 50 && Clear > 50;
			char Buf[256];
			std::snprintf(Buf, sizeof(Buf), "%s: %.1f%% of %d points agree; well inside missed %d of %d, well outside taken %d of %d",
				BoatTypeName(Type), 100.0 * Share, Tried, InsideMissed, Deep, OutsideTaken, Clear);
			Out.Lines.push_back(Buf);
		}
		Out.bPass = bOk;
		return Out;
	}

	std::vector<FGpuWaveCheck> GpuWaveChecks::RunAll()
	{
		return { MatchesCpu(), LongClock(), CapJacobian(), FoldTable(), Mips(), RoundTrip(), WakeExactSteps(), WakeKelvin(), WakeFrameTime(),
			WakeBubbles(), WakeLap(), WakeFineGrid(), HullFlowLayout(), SprayFly(), SprayHull() };
	}
}

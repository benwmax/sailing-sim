#include "GpuWakeReference.h"
#include "GpuWaveReference.h"
#include "HlslShim.h"
#include <algorithm>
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
#include "../../../Shaders/Private/SailingWakeCommon.ush"
#undef SW_FUNC
}
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace Sailing
{
	using namespace SailingHlsl;

	void FGpuWakeReference::Init(int InN, float InCell)
	{
		N = InN;
		Cell = InCell;
		const size_t NN = size_t(N) * size_t(N);
		for (std::vector<float>* A : { &H, &Velocity, &Foam, &Slick, &Depth, &Stir, &StirMid, &PrevDepth, &PrevStir, &PrevStirMid, &Push, &Tunnel, &Lane, &PrevLane, &LaneFoam, &Fill }) A->assign(NN, 0.f);
		Fold.assign(NN, 1.f);
		bHasDepth = false;
	}

	void FGpuWakeReference::Shift(int DR, int DC)
	{
		// SailingWake.usf ShiftCS: each cell takes the one DR rows and DC columns on, 0 from outside.
		auto Move = [this, DR, DC](std::vector<float>& A)
		{
			std::vector<float> B(A.size(), 0.f);
			for (int R = 0; R < N; ++R)
			{
				const int SR = R + DR;
				if (SR < 0 || SR >= N) continue;
				for (int C = 0; C < N; ++C)
				{
					const int SC = C + DC;
					if (SC >= 0 && SC < N) B[size_t(R) * N + C] = A[size_t(SR) * N + SC];
				}
			}
			A.swap(B);
		};
		// FWakeGrid::Follow moves these (the previous stirs are taken from the current ones at the next step).
		// The second layers (SailingWake.usf): the stamp's push, tunnel and lane; the state's lane foam and fill.
		for (std::vector<float>* A : { &H, &Velocity, &Foam, &Slick, &Depth, &Stir, &StirMid, &PrevDepth, &Push, &Tunnel, &Lane, &LaneFoam, &Fill }) Move(*A);
	}

	void FGpuWakeReference::ApplyKicks(const std::vector<FKick>& Kicks)
	{
		// SailingWake.usf KickCS: every cell outside the sponge sums nothing, it takes each kick in turn.
		if (Kicks.empty()) return;
		for (int R = SW_WAKE_SPONGE; R <= N - 1 - SW_WAKE_SPONGE; ++R)
		{
			for (int C = SW_WAKE_SPONGE; C <= N - 1 - SW_WAKE_SPONGE; ++C)
			{
				const size_t I = size_t(R) * N + C;
				const float2 P((float(R) + 0.5f) * Cell, (float(C) + 0.5f) * Cell);
				for (const FKick& K : Kicks)
				{
					const float W = SW_WakeKickWeight(P, float2(K.X, K.Y), K.Radius, Cell);
					if (W <= 0.f) continue;
					Velocity[I] -= K.Down * W;
					Foam[I] = std::max(Foam[I], std::min(std::max(K.Foam, 0.f), 1.f) * W);
					Slick[I] = std::max(Slick[I], std::min(std::max(K.Calm, 0.f), 1.f) * W);
				}
			}
		}
	}

	void FGpuWakeReference::Step(float Dt, const FStamp& Stamp, const std::vector<FHullNear>& Hulls)
	{
		const size_t NN = size_t(N) * size_t(N);
		if (N < 2 || Dt <= 0.f || Stamp.Depth.size() != NN) return;
		// StampCS: last step's stamp becomes the previous one, this step's is scattered in (the GPU swaps two buffers).
		PrevDepth = Depth;
		PrevStir = Stir;
		PrevStirMid = StirMid;
		PrevLane = Lane;
		Depth = Stamp.Depth;
		Stir = Stamp.Stir;
		StirMid = Stamp.StirMid;
		Push = Stamp.Push.size() == NN ? Stamp.Push : Stamp.Depth;
		Tunnel = Stamp.Tunnel.size() == NN ? Stamp.Tunnel : std::vector<float>(NN, 0.f);
		Lane = Stamp.Lane.size() == NN ? Stamp.Lane : std::vector<float>(NN, 0.f);
		if (!bHasDepth)
		{
			PrevDepth = Depth;
			bHasDepth = true;
		}

		// PressureCS: the draft softened over a cell, and q + i v packed for the transform.
		std::vector<float> Pressure(NN, 0.f);
		std::vector<float> Spec(2 * NN, 0.f);
		for (int R = 0; R < N; ++R)
		{
			for (int C = 0; C < N; ++C)
			{
				float Sum = 0.f, Weight = 0.f, Fitted = 0.f;
				for (int Y = -1; Y <= 1; ++Y)
				{
					for (int X = -1; X <= 1; ++X)
					{
						const int RR = R + Y, CC = C + X;
						if (RR < 0 || RR >= N || CC < 0 || CC >= N) continue;
						const float K = SW_WakeBlurWeight(X, Y);
						const size_t J = size_t(RR) * N + CC;
						Sum += K * Push[J];
						if (Push[J] != Depth[J]) Fitted += K * Push[J];
						Weight += K;
					}
				}
				const size_t I = size_t(R) * N + C;
				Pressure[I] = float(SW_WAKE_PRESSURE) * Sum / Weight;
				Fill[I] = bFillFitted ? float(SW_WAKE_PRESSURE) * Fitted / Weight : 0.f;
				Spec[2 * I] = H[I] + Pressure[I];
				Spec[2 * I + 1] = Velocity[I];
			}
		}
		FGpuWaveReference::Fft2(Spec, N, -1.f);

		// ModeCS: each mode over the step; the displacement beside it when the fold is on.
		const int Fields = bFold ? 2 : 1;
		std::vector<float> Out(size_t(Fields) * 2 * NN, 0.f);
		const float Dk = float(SW_TWO_PI) / (float(N) * Cell);
		const float Norm = 1.f / float(NN);
		for (int R = 0; R < N; ++R)
		{
			const int Rm = (N - R) % N;
			const int Kr = SW_WakeSignedIndex(R, N);
			for (int C = 0; C < N; ++C)
			{
				const int Kc = SW_WakeSignedIndex(C, N);
				const size_t I = size_t(R) * N + C, Im = size_t(Rm) * N + size_t((N - C) % N);
				const float2 Z(Spec[2 * I], Spec[2 * I + 1]);
				const float2 Zm(Spec[2 * Im], -Spec[2 * Im + 1]);
				const FSWWakeMode M = SW_WakeModeStep(Z, Zm, SW_WakeOmega(Kr, Kc, Dk), Kr, Kc, R == N / 2 || C == N / 2, bFold, Dt, Norm);
				Out[2 * I] = M.Out.x;
				Out[2 * I + 1] = M.Out.y;
				if (bFold)
				{
					Out[2 * (NN + I)] = M.Disp.x;
					Out[2 * (NN + I) + 1] = M.Disp.y;
				}
			}
		}
		FGpuWaveReference::Fft2(Out, N, 1.f);

		// UpdateCS: the fold, then each cell's height, velocity and foam.
		std::vector<float> NewH(NN), NewV(NN), NewFoam(NN), NewLane(NN);
		const float LaneDecay = std::exp(-Dt / std::max(LaneLife, 0.1f));
		for (int R = 0; R < N; ++R)
		{
			const int Ru = std::max(R - 1, 0), Rd = std::min(R + 1, N - 1);
			for (int C = 0; C < N; ++C)
			{
				const int Cl = std::max(C - 1, 0), Cr = std::min(C + 1, N - 1);
				const size_t I = size_t(R) * N + C;
				if (bFold)
				{
					auto D = [&Out, NN](size_t J) { return float2(Out[2 * (NN + J)], Out[2 * (NN + J) + 1]); };
					const float Sx = float(SW_WAKE_CHOP) / (float(Rd - Ru) * Cell), Sy = float(SW_WAKE_CHOP) / (float(Cr - Cl) * Cell);
					Fold[I] = SW_WakeFold(D(size_t(Rd) * N + C) - D(size_t(Ru) * N + C), D(size_t(R) * N + Cr) - D(size_t(R) * N + Cl), Sx, Sy);
				}
				else
				{
					Fold[I] = 1.f;
				}
				float2 Near(0.f, 0.f);
				float2 Limits(0.f, float(SW_WAKE_HEIGHT_CLAMP));
				float Lap = 0.f;
				const float2 P((float(R) + 0.5f) * Cell, (float(C) + 0.5f) * Cell);
				for (const FHullNear& Hl : Hulls)
				{
					const float4 Place(Hl.X, Hl.Y, Hl.ReachSq, Hl.MaxHeight);
					const float4 Terms(Hl.NearStir, Hl.Froude, Hl.Lap, Hl.BowFoamFroude);
					Near = SW_WakeNear(P, Place, float2(Hl.NearStir, Hl.Froude), Near);
					Limits = SW_WakeNearLimits(P, Place, Terms, Limits);
					Lap = SW_WakeLap(P, Place, Hl.Lap, Lap);
				}
				FSWWakeCellIn In;
				In.Out = float2(Out[2 * I], Out[2 * I + 1]);
				In.Pressure = Pressure[I];
				In.OldH = H[I];
				In.Foam = Foam[I];
				In.Depth = Depth[I];
				In.PrevDepth = PrevDepth[I];
				In.Beside = std::max(std::max(Depth[size_t(Ru) * N + C], Depth[size_t(Rd) * N + C]), std::max(Depth[size_t(R) * N + Cl], Depth[size_t(R) * N + Cr]));
				In.NearBowFoam = Limits.x;
				In.Limit = std::max(Limits.y, StateLimit);
				In.Tunnel = Tunnel[I];
				In.Stir = Stir[I];
				In.PrevStir = PrevStir[I];
				In.PrevStirMid = PrevStirMid[I];
				In.NearStir = Near.x;
				In.PrevLane = PrevLane[I];
				In.LaneFoam = LaneFoam[I];
				In.LaneDecay = LaneDecay;
				In.Lap = Lap;
				In.Edge = SW_WakeEdge(R, C, N);
				In.Dt = Dt;
				In.bBowFoam = bBowFoam;
				const FSWWakeCellOut O = SW_WakeCell(In);
				NewH[I] = O.H;
				NewV[I] = O.Velocity;
				NewFoam[I] = O.Foam;
				NewLane[I] = O.LaneFoam;
			}
		}
		H.swap(NewH);
		Velocity.swap(NewV);
		Foam.swap(NewFoam);
		LaneFoam.swap(NewLane);

		// SlickCS: the lane, from the old lane's neighbours (part 3: the bubbles on the fine hull grid, from this step's foam).
		std::vector<float> NewSlick(NN);
		for (int R = 0; R < N; ++R)
		{
			for (int C = 0; C < N; ++C)
			{
				const size_t I = size_t(R) * N + C;
				const float Up = R > 0 ? Slick[I - N] : 0.f, Down = R < N - 1 ? Slick[I + N] : 0.f;
				const float Left = C > 0 ? Slick[I - 1] : 0.f, Right = C < N - 1 ? Slick[I + 1] : 0.f;
				const int Edge = SW_WakeEdge(R, C, N);
				NewSlick[I] = bBubbles ? SW_WakeBubbles(Slick[I], Up, Down, Left, Right, Stir[I], Foam[I], Edge, Dt, Cell)
				                       : SW_WakeSlick(Slick[I], Up, Down, Left, Right, Stir[I], Edge, Dt, Cell);
			}
		}
		Slick.swap(NewSlick);
	}

	float FGpuWakeReference::DrawnAt(int R, int C) const
	{
		const size_t I = size_t(R) * size_t(N) + size_t(C);
		return SW_WakeDrawnHeight(H[I], Fill[I]);
	}
}

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Sailing
{
	/**
	 * Waves at the shore (docs/shore-wash/): what the water and the bank need to draw waves that travel to the bank, run up
	 * it and drain back. Plain and header-only, so the tests hold exactly what the game uploads and the materials mirror.
	 *
	 * Two parts:
	 *  - FShoreTravel: from the shore map's depths, how long a wave takes from each cell to the waterline and which way
	 *    it travels. Crests are lines of equal time, so they bend to the ground on their own: they lag over a shelf, lead
	 *    off a steep bank and wrap a rock.
	 *  - FShoreWash: the run-up itself (how high the water climbs the bank for a wave height, period and bank slope, and
	 *    where in its fast-in, slow-out cycle it is).
	 */
	struct FShoreTravel
	{
		/** At or under this depth a wet cell counts as the waterline (a dock's stamp is 0.05 m at its edge). */
		static constexpr float SeedDepth = 0.055f;
		/** Waves that have broken run in as bores: they do not slow to nothing as the depth goes to zero. */
		static constexpr float MinDepth = 0.08f;
		/** Past this depth the speed is held: the shore's wave train has faded out by then (lake chop feels the bed from
		 *  about a metre), so the map does not depend on the day's period. */
		static constexpr float DeepDepth = 1.5f;
		/** Cells no wave reaches the shore from inside the map (no waterline in it) read this. */
		static constexpr float FarSeconds = 60.f;
		static constexpr double Gravity = 9.81;

		static float SpeedAt(float Depth)
		{
			return float(std::sqrt(Gravity * double(std::min(std::max(Depth, MinDepth), DeepDepth))));
		}

		/**
		 * Depth: Res x Res cells of CellM, row major (the shore map: 0 on land). OutTime: seconds to the waterline
		 * (0 on land and at the waterline). OutDirRow, OutDirCol: the unit direction the wave travels (toward the
		 * waterline) along the rows and the columns; zero where there is none.
		 * A fast-sweeping solve of |grad T| = 1 / speed from the waterline out: 8 sweeps, about 10 ms at 512 x 512.
		 */
		static void Build(const std::vector<float>& Depth, int Res, float CellM, std::vector<float>& OutTime, std::vector<float>& OutDirRow,
			std::vector<float>& OutDirCol)
		{
			const float Big = 1e9f;
			const size_t Count = size_t(Res) * size_t(Res);
			OutTime.assign(Count, Big);
			OutDirRow.assign(Count, 0.f);
			OutDirCol.assign(Count, 0.f);
			if (Res < 2 || Depth.size() < Count) return;
			std::vector<float> Slow(Count, 0.f);     // seconds to cross a cell; 0 marks a fixed cell
			auto Dry = [&](int R, int C) { return Depth[size_t(R) * Res + C] <= 0.f; };
			for (int R = 0; R < Res; ++R)
			{
				for (int C = 0; C < Res; ++C)
				{
					const size_t I = size_t(R) * Res + C;
					const float D = Depth[I];
					if (D <= 0.f) { OutTime[I] = 0.f; continue; }
					const bool bEdge = (R > 0 && Dry(R - 1, C)) || (R < Res - 1 && Dry(R + 1, C)) || (C > 0 && Dry(R, C - 1)) || (C < Res - 1 && Dry(R, C + 1));
					if (bEdge || D <= SeedDepth) { OutTime[I] = 0.5f * CellM / SpeedAt(D); continue; }
					Slow[I] = CellM / SpeedAt(D);
				}
			}
			auto Relax = [&](int R, int C)
			{
				const size_t I = size_t(R) * Res + C;
				const float S = Slow[I];
				if (S <= 0.f) return;
				float A = R > 0 ? OutTime[I - Res] : Big;
				if (R < Res - 1) A = std::min(A, OutTime[I + Res]);
				float B = C > 0 ? OutTime[I - 1] : Big;
				if (C < Res - 1) B = std::min(B, OutTime[I + 1]);
				if (A > B) std::swap(A, B);
				if (A > 1e8f) return;
				const float Gap = B - A;
				const float T = Gap >= S ? A + S : 0.5f * (A + B + std::sqrt(2.f * S * S - Gap * Gap));
				if (T < OutTime[I]) OutTime[I] = T;
			};
			for (int Round = 0; Round < 2; ++Round)
			{
				for (int R = 0; R < Res; ++R) for (int C = 0; C < Res; ++C) Relax(R, C);
				for (int R = 0; R < Res; ++R) for (int C = Res - 1; C >= 0; --C) Relax(R, C);
				for (int R = Res - 1; R >= 0; --R) for (int C = 0; C < Res; ++C) Relax(R, C);
				for (int R = Res - 1; R >= 0; --R) for (int C = Res - 1; C >= 0; --C) Relax(R, C);
			}
			for (float& T : OutTime) T = std::min(T, FarSeconds);
			// The way the wave travels: down the time field, toward the waterline.
			for (int R = 0; R < Res; ++R)
			{
				for (int C = 0; C < Res; ++C)
				{
					const size_t I = size_t(R) * Res + C;
					if (Depth[I] <= 0.f) continue;
					const float GR = OutTime[size_t(std::min(R + 1, Res - 1)) * Res + C] - OutTime[size_t(std::max(R - 1, 0)) * Res + C];
					const float GC = OutTime[size_t(R) * Res + std::min(C + 1, Res - 1)] - OutTime[size_t(R) * Res + std::max(C - 1, 0)];
					const float Len = std::sqrt(GR * GR + GC * GC);
					if (Len > 1e-6f) { OutDirRow[I] = -GR / Len; OutDirCol[I] = -GC / Len; }
				}
			}
		}
	};

	/**
	 * The run-up on a bank. Heights in metres above the calm waterline. The materials mirror these formulas
	 * (Tools/envloop/shore-wash/shore_wash.py, whose check_shore_wash.py runs the shader text against these numbers);
	 * keep them in step.
	 */
	struct FShoreWash
	{
		static constexpr double Gravity = 9.81;
		static constexpr double TwoPi = 6.283185307179586;
		/** A bank's slope as the run-up sees it: never flatter than 1 in 50 or steeper than 1 in 3.3. */
		static constexpr double MinSlope = 0.02;
		static constexpr double MaxSlope = 0.3;
		/** The share of a wave's cycle the water takes to run in (the rest it drains). */
		static constexpr double RiseShare = 0.3;
		/** The run-up starts this share of a cycle after the wave's phase at the waterline is zero: just before its crest. */
		static constexpr double Lag = 0.13;
		/** A bank the waves wetted dries in this long (Bean's pick from the preview, Dec 3 2026). */
		static constexpr double DrySeconds = 12.0;
		/** The water surface itself climbs the bank: on land it takes the whole level on a 1 in 10 bank (LandShare), so the
		 *  real surface meets the real ground where the level is; over water it rises and falls by BreathShare of it, gone
		 *  by the depth the waves break in (a dock's stamp in the shore map is water, so a piling only sees this). */
		static constexpr double LandShare = 1.0;
		static constexpr double BreathShare = 0.4;
		static constexpr double BreathSlope = 0.1;
		/** The wave sizes repeat after this many waves (FShoreWashDrive wraps its clock there). */
		static constexpr double SizeCycle = 1024.0;

		double Setup = 0.0;   // the mean water level's rise at the bank
		double Swing = 0.0;   // the swash's full height, trough to top, of a typical wave
		double R2 = 0.0;      // the run-up only 2% of waves pass

		/** Stockdon, Holman, Howd and Sallenger 2006 (Coastal Engineering 53): set-up and swash from the wave height
		 *  offshore, its period and the bank's slope. Fitted to ocean beaches; on a lake it is a guide. The swash is held to
		 *  what a bore can cover in the time it has to run in (twice the slope times sqrt(g H) for RiseShare of the period):
		 *  Stockdon's constant term is the long-period surge of an ocean beach, and on a lake's mud flat it sent a sheet
		 *  metres up the flat with every two-second wave. */
		static FShoreWash For(double WaveHeightM, double PeriodS, double Slope)
		{
			FShoreWash W;
			const double B = std::min(std::max(Slope, MinSlope), MaxSlope);
			const double H = std::max(WaveHeightM, 0.0);
			const double HL = H * Gravity * PeriodS * PeriodS / TwoPi;
			W.Setup = 0.35 * B * std::sqrt(HL);
			W.Swing = std::min(std::sqrt(HL * (0.563 * B * B + 0.004)), 2.0 * B * RiseShare * PeriodS * std::sqrt(Gravity * H));
			W.R2 = 1.1 * (W.Setup + 0.5 * W.Swing);
			return W;
		}

		/** Where the water is in one wave's cycle (Cycle 0..1): 0 at the start, 1 at the top, back to 0. Fast in, slow out. */
		static double Stroke(double Cycle)
		{
			const double F = Cycle - std::floor(Cycle);
			if (F < RiseShare) return std::sin(F / RiseShare * 0.25 * TwoPi);
			return std::pow(std::max(std::cos((F - RiseShare) / (1.0 - RiseShare) * 0.25 * TwoPi), 0.0), 1.3);
		}

		/** The water's level on the bank: Size is this wave's size against the typical one (0.55 to 1.3). */
		double Level(double Cycle, double Size) const
		{
			return Setup + Swing * (0.5 * Size * Stroke(Cycle) - 0.12);
		}

		/** A wave's size from its number and a place along the shore (0..1 noise in, 0.55..1.3 out). */
		static double SizeFor(double Noise01) { return 0.55 + 0.75 * std::min(std::max(Noise01, 0.0), 1.0); }

		/** How early or late (in cycles) a wave arrives along the shore: smooth, on a 64 m tile. The water and the banks
		 *  are different materials and read this at the same place, so it is sines, not hashed noise (swPsi). */
		static double PhaseAt(double X, double Y)
		{
			const double Qx = X / 64.0 - std::floor(X / 64.0), Qy = Y / 64.0 - std::floor(Y / 64.0);
			return 0.10 * std::sin(TwoPi * (3.0 * Qx + 2.0 * Qy)) + 0.07 * std::sin(TwoPi * (5.0 * Qy - 2.0 * Qx) + 1.7);
		}

		/** Wave number N's size at a place (0.55 to 1.3): the same for every SizeCycle waves (swS0). */
		static double SizeAt(double N, double X, double Y)
		{
			const double Qx = X / 64.0 - std::floor(X / 64.0), Qy = Y / 64.0 - std::floor(Y / 64.0);
			const double A = 5.0 * Qx - 3.0 * Qy, B = 2.0 * Qx + 7.0 * Qy;
			return SizeFor(0.5 + 0.3 * std::sin(TwoPi * (N * 391.0 / SizeCycle + A)) + 0.2 * std::sin(TwoPi * (N * 157.0 / SizeCycle - B) + 1.1));
		}

		/** The water's level on the bank at a place, at the shore's wave clock (cycles: FShoreWashDrive): swZ. */
		double LevelAt(double Clock, double X, double Y) const
		{
			const double Cyc = Clock + PhaseAt(X, Y) - Lag;
			const double N = std::floor(Cyc);
			return Level(Cyc - N, SizeAt(N, X, Y));
		}

		/** The top a wave of this size reaches. */
		double TopOf(double Size) const { return Setup + Swing * (0.5 * Size - 0.12); }

		/** How high the bank is still wet: this wave so far and the tops of the two before it, each falling R2 in
		 *  DrySeconds (swTop). */
		double WetTopAt(double Clock, double PeriodS, double X, double Y) const
		{
			const double Cyc = Clock + PhaseAt(X, Y) - Lag;
			const double N = std::floor(Cyc);
			const double Fr = Cyc - N;
			const double Fall = std::max(R2, 0.01) * PeriodS / DrySeconds;
			const double Here = Level(Fr, SizeAt(N, X, Y));
			const double Now = Fr < RiseShare ? Here : TopOf(SizeAt(N, X, Y)) - Fall * (Fr - RiseShare);
			const double Before = std::max(TopOf(SizeAt(N - 1.0, X, Y)) - Fall * (Fr + 1.0 - RiseShare), TopOf(SizeAt(N - 2.0, X, Y)) - Fall * (Fr + 2.0 - RiseShare));
			return std::max(std::max(Now, Here), Before);
		}

		/** The depth a wave of this height breaks in (McCowan: height 0.78 of the depth, after shoaling by Green's law
		 *  from where it first feels the bed). */
		static double BreakDepth(double WaveHeightM, double PeriodS)
		{
			const double DeepSpeed = Gravity * PeriodS / TwoPi;
			const double FeelDepth = DeepSpeed * DeepSpeed / Gravity;
			const double Break = std::pow(0.5 * std::max(WaveHeightM, 0.0) * std::pow(FeelDepth, 0.25) / 0.39, 0.8);
			return std::min(Break, 0.95 * FeelDepth);
		}
	};

	/**
	 * The shore's wave clock: what the water and the banks' materials are given each frame (the ShoreWash parameter:
	 * the clock in wave cycles, the period, the wave height). The clock is the running sum of dt / period, so the waves
	 * don't jump when the sea's period changes, and it wraps where the wave sizes repeat. The height and period follow the
	 * sea at the boat over a few seconds. This is the lake's version: the height and period are held to a lake's (an
	 * ocean beach's surf is a later step, docs/shore-wash/).
	 */
	struct FShoreWashDrive
	{
		static constexpr double MaxHeight = 0.5;
		static constexpr double MinPeriod = 1.2;
		static constexpr double MaxPeriod = 3.5;
		/** The waves that reach the bank are the sea's longer ones: its peak period over its mean period. */
		static constexpr double PeakOverMean = 1.15;
		static constexpr double SettleSeconds = 4.0;

		double Clock = 0.0;    // cycles, 0 to FShoreWash::SizeCycle
		double Height = 0.0;   // m
		double Period = 2.0;   // s
		bool bStarted = false;

		void Advance(double Dt, double SignificantHeightM, double MeanPeriodS)
		{
			const double H = SignificantHeightM > 0.0 ? std::min(SignificantHeightM, MaxHeight) : 0.0;
			const double T = MeanPeriodS > 0.0 ? std::min(std::max(PeakOverMean * MeanPeriodS, MinPeriod), MaxPeriod) : MinPeriod;
			const double Step = Dt > 0.0 ? Dt : 0.0;
			if (!bStarted) { Height = H; Period = T; bStarted = true; }
			const double K = 1.0 - std::exp(-Step / SettleSeconds);
			Height += (H - Height) * K;
			Period += (T - Period) * K;
			Clock = std::fmod(Clock + Step / Period, FShoreWash::SizeCycle);
		}
	};
}

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Sailing
{
	/**
	 * Foam memory (docs/foam-memory/; storm deep dive rank 5, O2 and O4): the foam a sea's breakers leave, remembered for
	 * tens of seconds over a few hundred metres round the camera, so a gale's streaks trail from real breakers and line up
	 * down the wind instead of being a pattern printed on the sea.
	 *
	 * W4's foam grid (AWaterSurface::FFoamGrid) already remembers each cap for about 4 s over 64 m at 0.25 m: Monahan's
	 * stage-B residue. This is the layer under it: 1 m cells, 256 / 384 / 512 of them a side on Medium / High / Ultra,
	 * stepped at 10 Hz. Two channels:
	 *  - Foam (0..1): the share of the cell under old foam. Fed by the caps (and the boats' wash), carried by the surface
	 *    drift, gathered across the wind into lines by Langmuir circulation (windrows: the surface converges along lines
	 *    parallel to the wind, Langmuir 1938; the convergence is about 1% of the wind, Thorpe 2004), spread a little down
	 *    the wind, and fading over FoamLifeSeconds (20 s up to 25 kn, 40 s from 45 kn: the deep dive's 20 to 40 s).
	 *  - Fresh (0..1): how freshly the water there broke. 1 where a cap is breaking now, fading with an e-fold of
	 *    kFreshLifeSeconds (8 s: seen for some 10 to 25 s), carried with the foam. M_WaterV4 turns the water under it pale
	 *    turquoise (O4: the bubbles a breaker mixes in scatter light back before the water can absorb it; BubbleAlbedo).
	 *
	 * How much foam the layer holds follows StreakCover, O2's curve: none to speak of below a gale, 10% of the sea at 35 kn,
	 * 29% at 45, 59% at 55, almost all of it white near 80 kn (whitecap cover levels off near 45 kn, streak cover keeps
	 * climbing: Holthuijsen, Powell and Pietrzak 2012). Below a gale the layer still keeps a faint trail behind each cap
	 * (TrailShare of the cap cover, at most TrailMax). The feed is scaled to reach that cover at equilibrium (Gain), and a slow correction
	 * holds it there as the caps' own clumping and the lines' saturation move it.
	 *
	 * Plain and header-only: the game steps it on a worker (AWaterSurface::UpdateFoamMemory) with a source that reads the
	 * caps the water draws; SailingSim.Visual.FoamMemory.* and the offline harness drive it with made-up seas.
	 * Map frame: X north (rows), Y east (columns), metres.
	 */
	struct FFoamMemoryParams
	{
		double WindMs = 0.0;               // the sea's mean wind (what the drawn caps were grown for), m/s at 10 m
		double DownwindX = 1.0, DownwindY = 0.0; // unit vector the wind blows toward (map frame)
		double DriftX = 0.0, DriftY = 0.0; // the surface drift (m/s, map frame): W4 uses 3.5% of the wind at the camera
		double CapTarget = 0.0;            // the caps' share of the sea (Monahan x the water body's share), as the water solves it
	};

	class FFoamMemory
	{
	public:
		static constexpr float kCellM = 1.f;
		/** Cells a side by quality tier (0 Low: off, 1 Medium, 2 High, 3 Ultra). */
		// Medium 256, High 384, Ultra (3) 512 (Mac Dec 6: 384 on High free on the GPU, no frame-time tail; storm ledger).
		static int CellsForTier(int Tier) { return Tier <= 0 ? 0 : (Tier == 1 ? 256 : (Tier == 2 ? 384 : 512)); }
		/** The layer's step (s): 10 Hz. Lines form over seconds; a faster step only costs worker time. */
		static constexpr double kStepSeconds = 0.1;
		/**
		 * docs/frigate-teeth/: the step while a long hull lays her wash into the layer (bLongHull, her speed in m/s): the
		 * wake grid's own 30 Hz once she makes a metre a second, so her wash's edge moves on a third as far a step.
		 */
		static double WashStepSeconds(bool bLongHull, double SpeedMs) { return bLongHull && SpeedMs > 1.0 ? 1.0 / 30.0 : kStepSeconds; }
		/**
		 * The boats' wash at a map point, from the wake grid's foam (WakeFoam: its first cell's value, Stride floats a cell,
		 * WakeN cells a side from (WakeX, WakeY), WakeCell m each; rows along X): the foam past 0.2, doubled, at 85%, as W4's
		 * foam grid takes it. bBetween reads between the cells' centres (docs/frigate-teeth/: a long hull's cells are 0.75
		 * to 1.5 m, and the nearest cell's value drew her wash in blocks); otherwise the cell the point is in, as before.
		 */
		static float WashAt(const float* WakeFoam, int Stride, int WakeN, double WakeX, double WakeY, double WakeCell, double X, double Y, bool bBetween)
		{
			if (!WakeFoam || WakeN <= 0 || WakeCell <= 0.0) return 0.f;
			const double Row = (X - WakeX) / WakeCell, Col = (Y - WakeY) / WakeCell;
			if (Row < 0.0 || Row >= double(WakeN) || Col < 0.0 || Col >= double(WakeN)) return 0.f;
			auto Read = [WakeFoam, Stride, WakeN](int R, int C) { return WakeFoam[size_t(Stride) * (size_t(R) * WakeN + C)]; };
			float Wake = 0.f;
			if (bBetween)
			{
				const double Rc = std::min(std::max(Row - 0.5, 0.0), double(WakeN - 1)), Cc = std::min(std::max(Col - 0.5, 0.0), double(WakeN - 1));
				const int R0 = std::min(int(Rc), WakeN - 1), C0 = std::min(int(Cc), WakeN - 1);
				const int R1 = std::min(R0 + 1, WakeN - 1), C1 = std::min(C0 + 1, WakeN - 1);
				const float Tr = float(Rc - R0), Tc = float(Cc - C0);
				const float Lo = Read(R0, C0) + (Read(R0, C1) - Read(R0, C0)) * Tc, Hi = Read(R1, C0) + (Read(R1, C1) - Read(R1, C0)) * Tc;
				Wake = Lo + (Hi - Lo) * Tr;
			}
			else
			{
				Wake = Read(std::min(int(Row), WakeN - 1), std::min(int(Col), WakeN - 1));
			}
			return std::min(std::max(Wake * 2.f - 0.4f, 0.f), 1.f) * 0.85f;
		}
		/** The freshness e-fold (s). */
		static constexpr double kFreshLifeSeconds = 8.0;
		/** Below a gale the layer keeps this many times the caps' own cover as a faint trail. */
		static constexpr double TrailShare = 2.0;
		/** ... up to this share of the sea (the caps' own cover passes 4% from about 30 kn on open water). */
		static constexpr double TrailMax = 0.03;
		/** How fast the bubbles build under a breaking cap (per second at full cover). */
		static constexpr double kFreshRate = 0.5;
		/** The second, wider set of lines: its spacing against the first's, and its strength. */
		static constexpr double kSecondSpacing = 2.7;
		static constexpr double kSecondShare = 0.6;
		/** How far the lines wander (radians of their phase, peak to peak: 6 is about a spacing). */
		static constexpr double kWander = 6.0;
		/** The lines' wander is worked out every this many cells. */
		static constexpr int kLattice = 8;
		static constexpr double kPi = 3.14159265358979323846;
		/** Langmuir convergence at the surface as a share of the wind (Thorpe 2004: about 1%; 0.8% here). */
		static constexpr double kConvergeShare = 0.008;
		/** Spread down the wind (m^2/s per m/s of wind): a patch is drawn out along the wind as it ages. */
		static constexpr double kAlongSpread = 0.012;
		/** The recentre slack: the grid moves (in whole cells) once the camera is this share of its size off centre. */
		static constexpr double kRecentreShare = 0.125;

		static double Knots(double Ms) { return Ms / 0.514444; }
		static double SmoothStep(double A, double B, double X)
		{
			const double T = std::min(std::max((X - A) / (B - A), 0.0), 1.0);
			return T * T * (3.0 - 2.0 * T);
		}

		/**
		 * O2: the share of the sea under wind-drawn foam streaks at a mean wind (knots). A logistic centred at 52 kn,
		 * 8 kn wide, faded in from 26 to 32 kn (WMO force 7, 28-33 kn: "foam begins to be blown in streaks"). Kept in step
		 * with M_WaterV4's STREAK_COVER (make_materials.py: the far fallback's density).
		 */
		static double StreakCover(double Kn)
		{
			return SmoothStep(26.0, 32.0, Kn) / (1.0 + std::exp(-(Kn - 52.0) / 8.0));
		}
		/**
		 * The far gale rows' density (M_WaterV4's galeDens: the share of rows drawn) at a mean wind (knots). Classic: 0.35 to
		 * 0.85 from 30 to 40 kn, held there. O2: the same up to 32 kn, then StreakCover scaled to meet it there (0.402 /
		 * StreakCover(32) = 0.0758 in the shader), every row drawn from about 41 kn; past that the shader whitens the sea.
		 */
		static double GaleRowDensity(double Kn, bool bClassic)
		{
			const double Old = 0.35 + 0.5 * SmoothStep(30.0, 40.0, std::min(std::max(Kn, 4.0), 40.0));
			if (bClassic || Kn <= 32.0) return Old;
			return std::min(0.402 * StreakCover(Kn) / 0.0758, 1.0);
		}
		/** How long the layer's foam lasts (its e-fold, s) at a mean wind (knots): 20 s to 25 kn, 40 s from 45 kn. */
		static double FoamLifeSeconds(double Kn) { return 20.0 + 20.0 * SmoothStep(25.0, 45.0, Kn); }
		/** The cover the layer aims at (0..1): O2's streaks in a gale, a faint trail of the caps below one. */
		static double TargetCover(double Kn, double CapTarget)
		{
			return std::min(std::max(StreakCover(Kn), std::min(TrailShare * std::max(CapTarget, 0.0), TrailMax)), 0.98);
		}
		/** The windrows' spacing (m) at a wind (m/s): 0.4 m per m/s, 4 to 12 m (four cells at least, so a line resolves). */
		static double LangmuirSpacingM(double WindMs) { return std::min(std::max(0.4 * WindMs, 4.0), 12.0); }
		/**
		 * O4: the water's albedo where it has just broken (Fresh 1): the bubbles scatter the light back after a short path,
		 * so the body's own colour shows paler, filtered by about 0.9 m of its extinction (the open sea's teal turns pale
		 * turquoise, the lake's silt a paler khaki), and never darker than 1.6 times the body. Mirrors M_WaterV4's
		 * BUBBLE_GLOW (make_materials.py); SailingSim.Visual.FoamMemory.BubbleColour holds the colours.
		 */
		static void BubbleAlbedo(const float Albedo[3], const float Extinction[3], float Out[3])
		{
			for (int I = 0; I < 3; ++I) Out[I] = std::min(std::max(1.6f * Albedo[I], 0.85f * std::exp(-0.9f * Extinction[I])), 0.9f);
		}
		/** How far M_WaterV4 moves the albedo toward BubbleAlbedo at a freshness (0..1). */
		static float BubbleMix(float Fresh) { return 0.75f * std::min(std::max(Fresh, 0.f), 1.f); }

		void Init(int InN, float InCell = kCellM)
		{
			N = std::max(InN, 0);
			Cell = InCell;
			FoamField.assign(size_t(N) * N, 0.f);
			FreshField.assign(size_t(N) * N, 0.f);
			bPlaced = false;
			Steps = 0;
			Clock = 0.0;
			Correction = 1.0;
			SourceMean = -1.0;
		}
		bool IsValid() const { return N > 0; }
		int Size() const { return N; }
		float CellSize() const { return Cell; }
		/** Map position (m) of cell (0, 0)'s corner; rows run north (X), columns east (Y). */
		double OriginX() const { return OX * double(Cell); }
		double OriginY() const { return OY * double(Cell); }
		const std::vector<float>& Foam() const { return FoamField; }
		const std::vector<float>& Fresh() const { return FreshField; }
		int64_t StepCount() const { return Steps; }
		/** The grid's first cell after a Step with the camera here (unchanged until the camera is kRecentreShare of the
		 *  grid off centre; the first step centres it): build anything the step's source reads over this grid. */
		void NextOrigin(double CamX, double CamY, int& OutX, int& OutY) const
		{
			const int CX = int(std::floor(CamX / Cell)) - N / 2, CY = int(std::floor(CamY / Cell)) - N / 2;
			OutX = OX;
			OutY = OY;
			if (!bPlaced || std::abs(CX - OX) > int(kRecentreShare * N) || std::abs(CY - OY) > int(kRecentreShare * N)) { OutX = CX; OutY = CY; }
		}
		/** The feed's slow correction (1 = the analytic gain alone). */
		double GainCorrection() const { return Correction; }

		/** Mean foam over the grid's inner half (the outer cells have just come in from outside and hold little). */
		double MeanFoam() const { return InnerMean(FoamField); }
		double MeanFresh() const { return InnerMean(FreshField); }
		float FoamAt(double X, double Y) const { return SampleField(FoamField, X, Y); }
		float FreshAt(double X, double Y) const { return SampleField(FreshField, X, Y); }

		/** Runs Fn(Row) for every row in [0, Count): serially (the default) or, in the game, on the task graph. */
		struct FSerialRows
		{
			template <class FFn> void operator()(int Count, FFn&& Fn) const { for (int R = 0; R < Count; ++R) Fn(R); }
		};

		/**
		 * Advances the layer by Dt (s) round the camera at (CamX, CamY). Source(X, Y) is the caps' cover (0..1) at a map
		 * point now; it is read at SamplesPerCell points in each cell, jittered differently each step (the caps are finer
		 * than the cells: over a few steps a cell's feed averages the cover over its area). Wash(X, Y) is the boats' wash
		 * (0..1), laid as fresh foam at full strength (no gain: a wake is foam wherever it is). Rows(Count, Fn) runs a row
		 * function over the rows (each row writes only its own cells), Source and Wash must be safe to call from it.
		 */
		template <class FSource, class FWash, class FRows = FSerialRows>
		void Step(double Dt, double CamX, double CamY, const FFoamMemoryParams& P, FSource&& Source, FWash&& Wash, int SamplesPerCell = 1,
			FRows&& Rows = FSerialRows())
		{
			if (N <= 0) return;
			Dt = std::min(std::max(Dt, 0.0), 0.5);
			++Steps;
			// Recentre in whole cells (the foam stays put in the world), only once the camera is well off centre.
			int NX = OX, NY = OY;
			NextOrigin(CamX, CamY, NX, NY);
			const int SX = bPlaced ? NX - OX : 0, SY = bPlaced ? NY - OY : 0;
			OX = NX;
			OY = NY;
			bPlaced = true;
			Clock += Dt;
			const double Kn = Knots(P.WindMs);
			const double Life = FoamLifeSeconds(Kn);
			const float Keep = float(std::exp(-Dt / Life));
			const float KeepFresh = float(std::exp(-Dt / kFreshLifeSeconds));
			double Wx = P.DownwindX, Wy = P.DownwindY;
			const double Wl = std::sqrt(Wx * Wx + Wy * Wy);
			if (Wl > 1e-9) { Wx /= Wl; Wy /= Wl; } else { Wx = 1.0; Wy = 0.0; }
			const double Nx = -Wy, Ny = Wx;   // across the wind
			// Langmuir lines: a convergence across the wind toward lines, in two sizes (LangmuirSpacingM and kSecondSpacing
			// times it; real windrows nest, small cells between big ones), each line's place wandering by up to half a spacing
			// along the wind and in time, and the smaller set's strength coming and going along the wind: the streaks bend, join
			// and break off instead of lying in ruled rows.
			const double L = LangmuirSpacingM(P.WindMs);
			const double K = 2.0 * kPi / L, K2 = K / kSecondSpacing;
			const double Uc = kConvergeShare * std::max(P.WindMs, 0.0);
			const double Spread = std::sqrt(2.0 * kAlongSpread * std::max(P.WindMs, 0.0) * Dt) / Cell;   // cells, either way along the wind
			const double T = Clock;
			// The wander (a phase, radians) and strength on a lattice every kLattice cells, over the previous grid (the foam
			// moves from there): each set's strength times the sine and cosine of its wander, interpolated per cell.
			const int OXo = OX - SX, OYo = OY - SY;   // the previous grid's first cell
			const int LN = N / kLattice + 2;
			std::vector<float> Lat1S(size_t(LN) * LN), Lat1C(size_t(LN) * LN), Lat2S(size_t(LN) * LN), Lat2C(size_t(LN) * LN);
			for (int A = 0; A < LN; ++A)
				for (int B = 0; B < LN; ++B)
				{
					const double X = (OXo + A * kLattice) * double(Cell), Y = (OYo + B * kLattice) * double(Cell);
					const double Al = X * Wx + Y * Wy, Ac = X * Nx + Y * Ny;
					const double W1 = kWander * (WaveNoise(Al / (2.0 * L), Ac / (1.5 * L), T / 30.0) - 0.5)
						+ 0.4 * kWander * (WaveNoise(Al / (0.7 * L) + 17.0, Ac / (0.6 * L), T / 12.0) - 0.5);
					const double W2 = kWander * (WaveNoise(Al / (4.0 * L) + 31.0, Ac / (3.0 * L) + 5.0, T / 50.0) - 0.5);
					const double M1 = SmoothStep(0.25, 0.75, WaveNoise(Al / (5.0 * L) + 63.0, Ac / (2.0 * L) + 9.0, T / 45.0));
					const size_t I = size_t(A) * LN + B;
					Lat1S[I] = float(M1 * std::sin(W1));
					Lat1C[I] = float(M1 * std::cos(W1));
					Lat2S[I] = float(kSecondShare * std::sin(W2));
					Lat2C[I] = float(kSecondShare * std::cos(W2));
				}
			std::vector<float> NextFoam(size_t(N) * N, 0.f), NextFresh(size_t(N) * N, 0.f), Src(size_t(N) * N);
			std::vector<double> RowSum(size_t(N), 0.0);
			// The phases' steps along a row (one column).
			const double SinD = std::sin(K * Ny * Cell), CosD = std::cos(K * Ny * Cell);
			const double SinD2 = std::sin(K2 * Ny * Cell), CosD2 = std::cos(K2 * Ny * Cell);
			// Moved forward and laid down (a splat): each cell's foam goes, split bilinearly, to where the drift and the
			// convergence take it, half either way along the wind (the spread). Every cell's foam lands somewhere, so the
			// converging water gathers it into lines: the continuity equation, exactly, with no mass made or lost (a
			// semi-Lagrangian gather multiplied it threefold at 30 kn: a line narrower than a cell, interpolated). A cell moves
			// under a cell a step (the move and the spread together held under 0.95 of a cell, either way), so source row R lands in
			// rows R - SX - 1 to R - SX + 1: rows three apart run at once and never write the same row.
			const double AR = std::min(std::max(Wx * Spread, -0.45), 0.45), AC = std::min(std::max(Wy * Spread, -0.45), 0.45);
			const double MaxMoveR = 0.95 - std::abs(AR), MaxMoveC = 0.95 - std::abs(AC);
			auto Deposit = [this](std::vector<float>& To, double R, double C, float V)
			{
				const int R0 = int(std::floor(R)), C0 = int(std::floor(C));
				const float FR = float(R - R0), FC = float(C - C0);
				auto Add = [&](int Rr, int Cc, float W) { if (Rr >= 0 && Rr < N && Cc >= 0 && Cc < N) To[size_t(Rr) * N + Cc] += V * W; };
				Add(R0, C0, (1.f - FR) * (1.f - FC));
				Add(R0, C0 + 1, (1.f - FR) * FC);
				Add(R0 + 1, C0, FR * (1.f - FC));
				Add(R0 + 1, C0 + 1, FR * FC);
			};
			for (int Pass = 0; Pass < 3; ++Pass)
			{
				const int First = (((Pass + SX) % 3) + 3) % 3;   // the first row R with R - SX = Pass (mod 3)
				const int Count = First < N ? (N - 1 - First) / 3 + 1 : 0;
				Rows(Count, [&](int Index)
				{
					const int R = First + 3 * Index;
					const double X = (OXo + R + 0.5) * Cell;
					// sin and cos of K x across the wind along the row, by rotation (no sine per cell).
					const double A0 = X * Nx + (OYo + 0.5) * Cell * Ny;
					double Sa = std::sin(K * A0), Ca = std::cos(K * A0), Sb = std::sin(K2 * A0), Cb = std::cos(K2 * A0);
					const int LA = R / kLattice;
					const float FA = float(R - LA * kLattice) / kLattice;
					for (int C = 0; C < N; ++C)
					{
						const size_t I = size_t(R) * N + C;
						const float F = FoamField[I], Fr = FreshField[I];
						if (F > 0.f || Fr > 0.f)
						{
							const int LB = C / kLattice;
							const float FB = float(C - LB * kLattice) / kLattice;
							auto Lat = [&](const std::vector<float>& V)
							{
								const size_t J = size_t(LA) * LN + LB;
								const float Top = V[J] + FB * (V[J + 1] - V[J]), Bot = V[J + LN] + FB * (V[J + LN + 1] - V[J + LN]);
								return double(Top + FA * (Bot - Top));
							};
							const double Vn = -Uc * (Sa * Lat(Lat1C) + Ca * Lat(Lat1S) + Sb * Lat(Lat2C) + Cb * Lat(Lat2S));
							const double MR = std::min(std::max((P.DriftX + Vn * Nx) * Dt / Cell, -MaxMoveR), MaxMoveR);
							const double MC = std::min(std::max((P.DriftY + Vn * Ny) * Dt / Cell, -MaxMoveC), MaxMoveC);
							const double DR = R - SX + MR, DC = C - SY + MC;
							Deposit(NextFoam, DR + AR, DC + AC, 0.5f * F * Keep);
							Deposit(NextFoam, DR - AR, DC - AC, 0.5f * F * Keep);
							Deposit(NextFresh, DR + AR, DC + AC, 0.5f * Fr * KeepFresh);
							Deposit(NextFresh, DR - AR, DC - AC, 0.5f * Fr * KeepFresh);
						}
						const double Rot = Sa * CosD + Ca * SinD;
						Ca = Ca * CosD - Sa * SinD;
						Sa = Rot;
						const double Rot2 = Sb * CosD2 + Cb * SinD2;
						Cb = Cb * CosD2 - Sb * SinD2;
						Sb = Rot2;
					}
				});
			}
			// The caps' cover in each cell (jittered points), and the foam held to a whole cell.
			const int Samples = std::max(SamplesPerCell, 1);
			Rows(N, [&](int R)
			{
				const double X0 = (OX + R) * double(Cell);
				double Sum = 0.0;
				for (int C = 0; C < N; ++C)
				{
					const size_t I = size_t(R) * N + C;
					NextFoam[I] = std::min(NextFoam[I], 1.f);
					NextFresh[I] = std::min(NextFresh[I], 1.f);
					float S = 0.f;
					for (int J = 0; J < Samples; ++J)
					{
						const uint32_t H = Hash(uint32_t(OX + R), uint32_t(OY + C), uint32_t(Steps * 7 + J));
						const double JX = (H & 0xFFFF) / 65536.0, JY = (H >> 16) / 65536.0;
						S += float(std::min(std::max(double(Source(X0 + JX * Cell, (OY + C + JY) * double(Cell))), 0.0), 1.0));
					}
					S /= float(Samples);
					Src[I] = S;
					Sum += S;
				}
				RowSum[size_t(R)] = Sum;
			});
			double SrcSum = 0.0;
			for (double V : RowSum) SrcSum += V;
			const double SrcMeanNow = SrcSum / (double(N) * N);
			SourceMean = SourceMean < 0.0 ? SrcMeanNow : SourceMean + std::min(Dt / 2.0, 1.0) * (SrcMeanNow - SourceMean);
			const double Target = TargetCover(Kn, P.CapTarget);
			// Uniformly fed, a cell settles where its feed g s Life balances (1 - F): F = g s Life / (1 + g s Life). The gain
			// that puts the mean there; the caps' clumping (they saturate their own cells) and the lines' piling move the
			// real mean, which the correction (an e-fold of 20 s) follows. (The lines lose cover where they fill a cell: it
			// is held to 1.)
			double Gain = 0.0;
			if (SourceMean > 1e-7 && Target > 0.0)
				Gain = Correction * Target / ((1.0 - Target) * SourceMean * Life);
			Rows(N, [&](int R)
			{
				const double X = (OX + R + 0.5) * Cell;
				for (int C = 0; C < N; ++C)
				{
					const size_t I = size_t(R) * N + C;
					float& F = NextFoam[I];
					float& Fr = NextFresh[I];
					F += float(std::min(Gain * Src[I] * Dt, 1.0)) * (1.f - F);
					// Fresh: the bubbles a breaker mixes in build while it breaks (kFreshRate per second under a cap: a
					// second-long cap leaves about 0.4, a big breaker's three seconds about 0.8).
					Fr += float(std::min(kFreshRate * Src[I] * Dt, 1.0)) * (1.f - Fr);
					// The boats' wash: fresh foam where it is.
					const float Wv = std::min(std::max(float(Wash(X, (OY + C + 0.5) * Cell)), 0.f), 1.f);
					if (Wv > 0.f)
					{
						F = std::max(F, Wv);
						Fr = std::max(Fr, Wv);
					}
				}
			});
			FoamField.swap(NextFoam);
			FreshField.swap(NextFresh);
			// The slow correction toward the target (clamped: a calm sea has no caps to feed it, and the first seconds have
			// not filled the layer yet, so it only moves once the layer has had a foam life to settle).
			const double Mean = MeanFoam();
			if (Gain > 0.0 && Clock > Life && Mean > 1e-6)
			{
				const double Rate = std::min(Dt / 20.0, 1.0);
				Correction *= std::exp(Rate * std::log(Target / Mean));
				Correction = std::min(std::max(Correction, 0.25), 8.0);
			}
		}
		template <class FSource>
		void Step(double Dt, double CamX, double CamY, const FFoamMemoryParams& P, FSource&& Source)
		{
			Step(Dt, CamX, CamY, P, Source, [](double, double) { return 0.f; });
		}

		/** Smooth value noise in [0, 1] on a 3D lattice (cheap, deterministic, plain). */
		static double WaveNoise(double X, double Y, double Z)
		{
			const double FX = std::floor(X), FY = std::floor(Y), FZ = std::floor(Z);
			const double TX = X - FX, TY = Y - FY, TZ = Z - FZ;
			const double SX = TX * TX * (3.0 - 2.0 * TX), SY = TY * TY * (3.0 - 2.0 * TY), SZ = TZ * TZ * (3.0 - 2.0 * TZ);
			const int IX = int(FX), IY = int(FY), IZ = int(FZ);
			auto V = [](int A, int B, int C) { return (Hash(uint32_t(A), uint32_t(B), uint32_t(C)) & 0xFFFFFF) / double(0x1000000); };
			auto Lerp = [](double A, double B, double S) { return A + (B - A) * S; };
			const double A = Lerp(Lerp(V(IX, IY, IZ), V(IX + 1, IY, IZ), SX), Lerp(V(IX, IY + 1, IZ), V(IX + 1, IY + 1, IZ), SX), SY);
			const double B = Lerp(Lerp(V(IX, IY, IZ + 1), V(IX + 1, IY, IZ + 1), SX), Lerp(V(IX, IY + 1, IZ + 1), V(IX + 1, IY + 1, IZ + 1), SX), SY);
			return Lerp(A, B, SZ);
		}
		static uint32_t Hash(uint32_t A, uint32_t B, uint32_t C)
		{
			uint32_t H = A * 0x8DA6B343u ^ B * 0xD8163841u ^ C * 0xCB1AB31Fu;
			H ^= H >> 16; H *= 0x7FEB352Du; H ^= H >> 15; H *= 0x846CA68Bu; H ^= H >> 16;
			return H;
		}

	private:
		float Bilinear(const std::vector<float>& F, double R, double C) const
		{
			const int R0 = int(std::floor(R)), C0 = int(std::floor(C));
			const float FR = float(R - R0), FC = float(C - C0);
			auto At = [&](int Rr, int Cc) { return (Rr >= 0 && Rr < N && Cc >= 0 && Cc < N) ? F[size_t(Rr) * N + Cc] : 0.f; };
			const float A = At(R0, C0) + FC * (At(R0, C0 + 1) - At(R0, C0));
			const float B = At(R0 + 1, C0) + FC * (At(R0 + 1, C0 + 1) - At(R0 + 1, C0));
			return A + FR * (B - A);
		}
		float SampleField(const std::vector<float>& F, double X, double Y) const
		{
			if (N <= 0) return 0.f;
			return Bilinear(F, (X - OriginX()) / Cell - 0.5, (Y - OriginY()) / Cell - 0.5);
		}
		double InnerMean(const std::vector<float>& F) const
		{
			if (N <= 0) return 0.0;
			const int A = N / 4, B = N - N / 4;
			double Sum = 0.0;
			for (int R = A; R < B; ++R)
				for (int C = A; C < B; ++C) Sum += F[size_t(R) * N + C];
			return Sum / (double(B - A) * (B - A));
		}

		int N = 0;
		float Cell = kCellM;
		int OX = 0, OY = 0;     // the grid's first cell, in whole cells of the world
		std::vector<float> FoamField, FreshField;
		int64_t Steps = 0;
		double Clock = 0.0;   // seconds stepped
		bool bPlaced = false;
		double Correction = 1.0;
		double SourceMean = -1.0;
	};
}

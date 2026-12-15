#include "OceanSeasChecks.h"
#include "BoatModel.h"
#include "Ocean.h"
#include "OceanSeas.h"
#include "PortableRandom.h"
#include "SailingMath.h"
#include "SeaTrials.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>

// docs/big-seas/: checks of FOcean's BigSeas layout. Thresholds and the five seas are in the docs' tables.
namespace Sailing
{
	namespace
	{
		std::string Format(const char* Fmt, ...)
#if defined(__clang__) || defined(__GNUC__)
			__attribute__((format(printf, 1, 2)))
#endif
			;
		std::string Format(const char* Fmt, ...)
		{
			char Buffer[512];
			va_list Args;
			va_start(Args, Fmt);
			std::vsnprintf(Buffer, sizeof(Buffer), Fmt, Args);
			va_end(Args);
			return Buffer;
		}

		constexpr double G = 9.81;   // FOcean's

		/** The five seas: a fair Gulf day (the game's), the prologue's gale, a storm, two hurricane seas (O7's targets). */
		struct FSeaCase
		{
			const char* Name;
			double WindMs, WindFromDeg, WindSeaHs, WindSeaTp, SwellHs, SwellTp, SwellFromDeg;
		};
		constexpr FSeaCase kSeas[] = {
			{ "Gulf fair (15 kn, 0.9 m swell)", 7.7, 160.0, 0.0, 0.0, 0.9, 9.0, 135.0 },
			{ "Gale 3.5 m", 16.5, 160.0, 3.3, 7.0, 1.2, 9.0, 160.0 },
			{ "Storm 6 m", 22.0, 160.0, 5.5, 10.0, 2.5, 12.0, 135.0 },
			{ "Hurricane 10 m", 30.0, 160.0, 9.0, 13.0, 4.0, 15.0, 135.0 },
			{ "Hurricane 14 m", 36.0, 160.0, 13.0, 15.0, 5.0, 17.0, 135.0 },
		};

		FOceanParams ParamsFor(const FSeaCase& S, EOceanLayout Layout, double Depth = 0.0)
		{
			FOceanParams P;
			P.WindMs = S.WindMs;
			P.WindFromRad = S.WindFromDeg * kDegToRad;
			P.WindSeaHs = S.WindSeaHs;
			P.WindSeaTp = S.WindSeaTp;
			P.SwellHs = S.SwellHs;
			P.SwellTp = S.SwellTp;
			P.SwellFromRad = S.SwellFromDeg * kDegToRad;
			P.Layout = Layout;
			P.DepthMeters = Depth;
			return P;
		}

		std::unique_ptr<FOcean> OceanFor(const FSeaCase& S, EOceanLayout Layout, double Depth = 0.0)
		{
			auto O = std::make_unique<FOcean>();
			O->Configure(ParamsFor(S, Layout, Depth));
			return O;
		}

		/** FOcean's JONSWAP shape (unnormalized). */
		double Jonswap(double Omega, double OmegaP, double Gamma)
		{
			if (Omega <= 0.0) return 0.0;
			const double Sigma = Omega <= OmegaP ? 0.07 : 0.09;
			const double R = std::exp(-(Omega - OmegaP) * (Omega - OmegaP) / (2.0 * Sigma * Sigma * OmegaP * OmegaP));
			return std::pow(Omega, -5.0) * std::exp(-1.25 * std::pow(OmegaP / Omega, 4.0)) * std::pow(Gamma, R);
		}

		/** The continuous frequency spectrum the modes sample (variance density, m^2 s), on Count points from 0.05 rad/s to
		 *  the short cascade's shortest waves (about 1.9 m). */
		struct FContinuous
		{
			std::vector<double> Omega, Density;
			double Dw = 0.0;
			double Hs = 0.0, Tm01 = 0.0, Tp = 0.0;
		};
		FContinuous Continuous(const FSeaCase& S, int Count = 20000)
		{
			const double U = std::max(S.WindMs, 0.5);
			const bool bGiven = S.WindSeaHs > 0.0 && S.WindSeaTp > 0.0;
			const double HsW = bGiven ? S.WindSeaHs : 0.21 * U * U / G;
			const double WpW = bGiven ? 2.0 * kPi / std::max(S.WindSeaTp, 2.0) : 0.877 * G / U;
			const double WpS = 2.0 * kPi / std::max(S.SwellTp, 3.0);
			FContinuous C;
			const double W0 = 0.05, W1 = std::sqrt(G * 2.0 * kPi / 1.9);
			C.Dw = (W1 - W0) / Count;
			std::vector<double> JW(static_cast<size_t>(Count)), JS(static_cast<size_t>(Count));
			double SW = 0.0, SS = 0.0;
			for (int I = 0; I < Count; ++I)
			{
				const double W = W0 + (I + 0.5) * C.Dw;
				C.Omega.push_back(W);
				JW[size_t(I)] = Jonswap(W, WpW, 3.3);
				JS[size_t(I)] = Jonswap(W, WpS, 7.0);
				SW += JW[size_t(I)] * C.Dw;
				SS += JS[size_t(I)] * C.Dw;
			}
			double M0 = 0.0, M1 = 0.0, Peak = 0.0;
			for (int I = 0; I < Count; ++I)
			{
				const double D = HsW * HsW / 16.0 * JW[size_t(I)] / SW + S.SwellHs * S.SwellHs / 16.0 * JS[size_t(I)] / SS;
				C.Density.push_back(D);
				M0 += D * C.Dw;
				M1 += D * C.Omega[size_t(I)] * C.Dw;
				if (D > Peak) { Peak = D; C.Tp = 2.0 * kPi / C.Omega[size_t(I)]; }
			}
			C.Hs = 4.0 * std::sqrt(M0);
			C.Tm01 = 2.0 * kPi * M0 / M1;
			return C;
		}

		double PeakWavelength(const FSeaCase& S)
		{
			const double Tp = Continuous(S, 4000).Tp;
			return G * Tp * Tp / (2.0 * kPi);
		}

		/** The modes carrying 99.9% of the variance, biggest first (the correlations' sums). */
		std::vector<FOceanModeInfo> TopModes(const FOcean& O, double Share = 0.999)
		{
			std::vector<FOceanModeInfo> M;
			O.ModeList(M);
			std::sort(M.begin(), M.end(), [](const FOceanModeInfo& A, const FOceanModeInfo& B) { return A.Variance > B.Variance; });
			double Total = 0.0, Sum = 0.0;
			for (const FOceanModeInfo& I : M) Total += I.Variance;
			size_t N = 0;
			while (N < M.size() && Sum < Share * Total) Sum += M[N++].Variance;
			M.resize(N);
			return M;
		}

		/** The layout's own repeat vectors: each cascade's tile x (i, j), turned, from MinR to MaxR (half plane), for the cascades
		 *  carrying 2% or more of the sea, at most 3,000 each (shortest first). */
		void RepeatLags(const FOcean& O, double MinR, double MaxR, std::vector<double>& X, std::vector<double>& Y)
		{
			std::vector<FOceanModeInfo> All;
			O.ModeList(All);
			double Total = 0.0;
			std::map<int, double> Share;
			for (const FOceanModeInfo& I : All) { Share[I.Cascade] += I.Variance; Total += I.Variance; }
			const bool bBig = O.GetSeas() != nullptr;
			for (const auto& KV : Share)
			{
				if (KV.second < 0.02 * Total) continue;
				const double Tile = bBig ? FOceanSeas::Cascade(KV.first).Tile : FOcean::Tile[KV.first];
				const double Rot = bBig ? FOceanSeas::Cascade(KV.first).RotationDeg * kDegToRad : 0.0;
				const int M = std::min(int(MaxR / Tile) + 1, 40);
				int Added = 0;
				for (int R = 1; R <= M && Added < 3000; ++R)          // rings of the lattice, nearest first
					for (int I = -R; I <= R && Added < 3000; ++I)
						for (int J = 0; J <= R && Added < 3000; ++J)
						{
							if (std::max(std::abs(I), J) != R) continue;
							if (J == 0 && I < 0) continue;
							const double Lx = I * Tile, Ly = J * Tile;
							const double Px = std::cos(Rot) * Lx - std::sin(Rot) * Ly, Py = std::sin(Rot) * Lx + std::cos(Rot) * Ly;
							const double D = std::hypot(Px, Py);
							if (D < MinR || D > MaxR) continue;
							X.push_back(Px);
							Y.push_back(Py);
							++Added;
						}
			}
		}

		/** Largest |rho| over the lags: rho(r) = sum E cos(k.r) / sum E. */
		double MaxCorrelation(const std::vector<FOceanModeInfo>& M, const std::vector<double>& X, const std::vector<double>& Y, double& OutAt)
		{
			double Total = 0.0;
			for (const FOceanModeInfo& I : M) Total += I.Variance;
			double Best = 0.0;
			OutAt = 0.0;
			for (size_t L = 0; L < X.size(); ++L)
			{
				double R = 0.0;
				for (const FOceanModeInfo& I : M) R += I.Variance * std::cos(I.Kx * X[L] + I.Ky * Y[L]);
				R = std::fabs(R / Total);
				if (R > Best) { Best = R; OutAt = std::hypot(X[L], Y[L]); }
			}
			return Best;
		}

		/** A point's height, every Dt for Seconds, from the modes (or, Reference, from Count random frequencies). */
		std::vector<double> Series(const std::vector<FOceanModeInfo>& M, double Seconds, double Dt)
		{
			const int N = int(Seconds / Dt);
			std::vector<double> H(static_cast<size_t>(N), 0.0);
			for (const FOceanModeInfo& I : M)
			{
				const double A = std::sqrt(2.0 * I.Variance);
				// cos(Phase - omega t) stepped by rotation: exact enough over 3 h (renormalized every 1,000 steps).
				const double C = std::cos(I.Omega * Dt), S = -std::sin(I.Omega * Dt);
				double Re = std::cos(I.Phase), Im = std::sin(I.Phase);
				for (int T = 0; T < N; ++T)
				{
					H[size_t(T)] += A * Re;
					const double NRe = Re * C - Im * S, NIm = Re * S + Im * C;
					Re = NRe;
					Im = NIm;
					if ((T & 1023) == 1023)
					{
						const double Phase = I.Phase - I.Omega * Dt * (T + 1);
						Re = std::cos(Phase);
						Im = std::sin(Phase);
					}
				}
			}
			return H;
		}

		std::vector<FOceanModeInfo> ReferenceModes(const FSeaCase& S, int Count = 4000)
		{
			const FContinuous C = Continuous(S, Count * 4);
			FPortableRandom Rng(HashCombine(11, HashString(S.Name)));
			std::vector<FOceanModeInfo> M;
			// Count frequencies at random in each of Count equal slices, each carrying its slice's variance.
			const int Per = int(C.Omega.size()) / Count;
			for (int I = 0; I < Count; ++I)
			{
				double V = 0.0;
				for (int J = 0; J < Per; ++J) V += C.Density[size_t(I * Per + J)] * C.Dw;
				FOceanModeInfo Mode;
				Mode.Omega = C.Omega[size_t(I * Per)] + Rng.Uniform01() * Per * C.Dw;
				Mode.Variance = V;
				Mode.Phase = Rng.Uniform(0.0, 2.0 * kPi);
				M.push_back(Mode);
			}
			return M;
		}

		struct FWaveStats { double GF = 0.0, Run = 0.0, HmaxOverHs = 0.0; int Waves = 0; };
		FWaveStats WaveStats(const std::vector<double>& Eta, double Dt, double Tp, double Hs)
		{
			FWaveStats R;
			// Zero up-crossing waves.
			std::vector<double> H;
			int Last = -1;
			for (size_t I = 1; I < Eta.size(); ++I)
			{
				if (Eta[I - 1] <= 0.0 && Eta[I] > 0.0)
				{
					if (Last >= 0)
					{
						double Lo = 1e30, Hi = -1e30;
						for (size_t J = size_t(Last); J < I; ++J) { Lo = std::min(Lo, Eta[J]); Hi = std::max(Hi, Eta[J]); }
						H.push_back(Hi - Lo);
					}
					Last = int(I);
				}
			}
			R.Waves = int(H.size());
			if (H.empty()) return R;
			std::vector<double> Sorted = H;
			std::sort(Sorted.begin(), Sorted.end());
			const double Median = Sorted[Sorted.size() / 2];
			R.HmaxOverHs = Sorted.back() / Hs;
			int Runs = 0, InRun = 0, Total = 0;
			for (double V : H)
			{
				if (V > Median) ++InRun;
				else if (InRun > 0) { ++Runs; Total += InRun; InRun = 0; }
			}
			if (InRun > 0) { ++Runs; Total += InRun; }
			R.Run = Runs > 0 ? double(Total) / Runs : 0.0;
			// SIWEH (Funke & Mansard): eta^2 smoothed by a Bartlett window of +-Tp, groupiness factor = its std / its mean.
			const int Half = std::max(1, int(std::lround(Tp / Dt)));
			std::vector<double> W(static_cast<size_t>(2 * Half + 1));
			double WS = 0.0;
			for (int I = -Half; I <= Half; ++I) { W[size_t(I + Half)] = 1.0 - std::fabs(double(I)) / (Half + 1); WS += W[size_t(I + Half)]; }
			double Sum = 0.0, Sum2 = 0.0;
			int Count = 0;
			for (size_t I = size_t(Half); I + size_t(Half) < Eta.size(); ++I)
			{
				double E = 0.0;
				for (int J = -Half; J <= Half; ++J) E += W[size_t(J + Half)] * Eta[I + size_t(J)] * Eta[I + size_t(J)];
				E /= WS;
				Sum += E;
				Sum2 += E * E;
				++Count;
			}
			const double Mean = Sum / Count;
			R.GF = std::sqrt(std::max(Sum2 / Count - Mean * Mean, 0.0)) / Mean;
			return R;
		}

		/** Largest |rho(tau)| of a point's height for tau in [T0, T1] every Dt: modes of one frequency add first. */
		double MaxTimeCorrelation(const std::vector<FOceanModeInfo>& M, double T0, double T1, double Dt, double& OutAt, int& OutFrequencies)
		{
			std::map<int64_t, double> ByOmega;
			double Total = 0.0;
			for (const FOceanModeInfo& I : M) { ByOmega[int64_t(std::llround(I.Omega * 1e9))] += I.Variance; Total += I.Variance; }
			OutFrequencies = int(ByOmega.size());
			std::vector<double> W, E;
			for (const auto& KV : ByOmega) { W.push_back(KV.first * 1e-9); E.push_back(KV.second / Total); }
			double Best = 0.0;
			OutAt = 0.0;
			for (double Tau = T0; Tau <= T1; Tau += Dt)
			{
				double R = 0.0;
				for (size_t I = 0; I < W.size(); ++I) R += E[I] * std::cos(W[I] * Tau);
				if (std::fabs(R) > Best) { Best = std::fabs(R); OutAt = Tau; }
			}
			return Best;
		}
	}

	namespace OceanSeasChecks
	{
		FLongWaveCheck ClassicUnchanged()
		{
			FLongWaveCheck R;
			R.Name = "ClassicUnchanged";
			// Height, Vz, Sx, Sy, U, V (1 m down) at x = 37 i - 90, y = 29 i - 55, t = 3.7 + 11.3 i, from main 8eddba2:
			// rows 0-7 the default FOceanParams, 8-15 the gale (wind 16.5 m/s from 2.8 rad, wind sea 3.3 m at 7 s, swell 1.2 m at 9 s).
			static const double Golden[16][6] = {
				{ -0.54233926037947344, 0.14346303790807732, 0.034160898377498028, -0.031819345759383291, -0.17076855690815129, 0.031647703338120808 },
				{ 0.018112247520022828, 0.1176689645316869, -0.031359366706261937, 0.029304309552535379, -0.029725424831531788, -0.083170666501639151 },
				{ -0.28608273943265283, -0.17818170567353556, 0.0019591890896360452, -0.0037809886783361484, 0.40410792252494943, -0.27996948537907579 },
				{ 0.17617162831748662, 0.18316792463262999, -0.027630850864611325, -0.064037877147396616, -0.058573604038535024, -0.054667584733528535 },
				{ 0.04189151412910791, -0.11214991033078026, -0.057579424361078824, 0.007240657049437528, -0.33119974130072455, -0.075398561506572787 },
				{ -0.38960646092891676, 0.081326941649118245, -0.02772169746458546, -0.015253691351972598, -0.029337813577801339, 0.05971750060227881 },
				{ 0.2314539630897372, 0.18203275320430809, 0.035839075818658604, 0.0045473905280224367, 0.23713602278786375, -0.1128213224330946 },
				{ -0.18183715346787643, -0.63091248035430048, -0.03113084798057434, -0.038338197281374706, -0.061788219567428623, 0.17897135453556384 },
				{ -0.358746938407421, 0.23176985979080167, -0.0092560805690783954, 0.072011878927393427, -0.15912699116740966, 0.41887036654264354 },
				{ 0.31488415093885525, 0.23064410295751361, 0.0093701935807864734, 0.052796847182843526, 0.078390339546634866, -0.38510390509118664 },
				{ -0.069646997849146533, 0.33537959809104584, -0.024941003099083842, -0.023445501253008844, -0.22483054524999863, -0.38604586472911129 },
				{ 0.25026679992676543, 1.0947692506760236, -0.055785633235547444, 0.082498979866502453, 0.097970353464404039, -0.23482260111509903 },
				{ 0.59846422188812354, 0.79295593046478385, -0.019288024393218049, -0.0019565997603847897, 0.43573841970016081, -0.11546105534418563 },
				{ -0.65169806778430917, 0.25136523445447484, -0.014144313832124665, -0.016469967861970462, -0.65916711503819903, 0.33772664217879478 },
				{ 0.92255206724008643, 0.55690083225566545, -0.093445795749623889, 0.044690064042804803, 0.55277408021097885, -0.51058963587085993 },
				{ -0.86244010600780596, -1.3592898301283438, 0.15783448768469172, -0.082907234372368216, -0.50852186571946012, 0.13002317955071277 },
			};
			FOcean O;
			double Worst = 0.0;
			for (int Set = 0; Set < 2; ++Set)
			{
				if (Set == 1)
				{
					FOceanParams P;
					P.WindMs = 16.5;
					P.WindFromRad = 2.8;
					P.WindSeaHs = 3.3;
					P.WindSeaTp = 7.0;
					P.SwellHs = 1.2;
					P.SwellTp = 9.0;
					P.SwellFromRad = 2.8;
					O.Configure(P);
				}
				for (int I = 0; I < 8; ++I)
				{
					const double X = 37.0 * I - 90.0, Y = -55.0 + 29.0 * I, T = 3.7 + 11.3 * I;
					double V[6];
					O.Sample(X, Y, T, V[0], V[1], V[2], V[3]);
					O.OrbitalVelocity(X, Y, T, 1.0, V[4], V[5]);
					for (int F = 0; F < 6; ++F) Worst = std::max(Worst, std::fabs(V[F] - Golden[Set * 8 + I][F]));
				}
			}
			R.Lines.push_back(Format("Classic layout against main's table (96 values): worst difference %.2g (limit 1e-7)", Worst));
			// A non-const default (a temporary's constant fields fold, and clang's -Wunreachable-code then calls the "NO" arm dead).
			FOceanParams Defaults;
			const bool bDefaults = Defaults.Layout == EOceanLayout::Classic && Defaults.DepthMeters == 0.0;
			R.Lines.push_back(Format("FOceanParams' new fields default to Classic and deep water: %s", bDefaults ? "yes" : "NO"));
			R.bPass = Worst <= 1e-7 && bDefaults;
			return R;
		}

		FLongWaveCheck Spectrum()
		{
			FLongWaveCheck R;
			R.Name = "Spectrum";
			R.bPass = true;
			for (const FSeaCase& S : kSeas)
			{
				const FContinuous C = Continuous(S);
				auto Big = OceanFor(S, EOceanLayout::BigSeas);
				auto Old = OceanFor(S, EOceanLayout::Classic);
				const double U = std::max(S.WindMs, 0.5);
				const double HsW = S.WindSeaHs > 0.0 && S.WindSeaTp > 0.0 ? S.WindSeaHs : 0.21 * U * U / G;
				const double Target = std::sqrt(HsW * HsW + S.SwellHs * S.SwellHs);
				const double HsErr = Big->SignificantHeight() / Target - 1.0;
				const double TmErr = Big->MeanPeriod() / C.Tm01 - 1.0;
				const double TmErrOld = Old->MeanPeriod() / C.Tm01 - 1.0;
				// Every long cascade's modes inside its wavelength range.
				std::vector<FOceanModeInfo> M;
				Big->ModeList(M);
				int Outside = 0, Running = 0;
				for (const FOceanModeInfo& I : M)
				{
					if (I.Cascade == 0) continue;
					const FOceanSeas::FCascade& Cas = FOceanSeas::Cascade(I.Cascade);
					const double L = 2.0 * kPi / std::hypot(I.Kx, I.Ky);
					if (L < Cas.MinWavelength * (1.0 - 1e-9) || L > Cas.MaxWavelength * (1.0 + 1e-9)) ++Outside;
				}
				for (int Cas = 0; Cas < FOceanSeas::NumCascades; ++Cas) Running += Big->GetSeas()->IsRunning(Cas) ? 1 : 0;
				R.Lines.push_back(Format("%s: Hs %.3f m (asked %.3f, %+.2f%%), Tm01 %.2f s against the spectrum's %.2f (%+.1f%%; classic %+.1f%%), Tp %.1f s; %d modes in %d cascades, %d outside their range",
					S.Name, Big->SignificantHeight(), Target, 100.0 * HsErr, Big->MeanPeriod(), C.Tm01, 100.0 * TmErr, 100.0 * TmErrOld, C.Tp,
					int(M.size()), Running, Outside));
				if (std::fabs(HsErr) > 0.005 || std::fabs(TmErr) > 0.03 || Outside > 0) R.bPass = false;
			}
			return R;
		}

		FLongWaveCheck MatchesDirectSum()
		{
			FLongWaveCheck R;
			R.Name = "MatchesDirectSum";
			R.bPass = true;
			for (const FSeaCase& S : { kSeas[1], kSeas[4] })
			{
				auto O = OceanFor(S, EOceanLayout::BigSeas);
				const FOceanSeas* B = O->GetSeas();
				std::vector<FOceanModeInfo> M;
				B->ModeList(M);
				double WorstRel = 0.0;
				for (int C = 0; C < FOceanSeas::NumCascades; ++C)
				{
					if (!B->IsRunning(C)) continue;
					// The field's scale: its RMS from the cascade's modes.
					double Scale[6] = {};
					for (const FOceanModeInfo& I : M)
					{
						if (I.Cascade != C) continue;
						const double K2 = I.Kx * I.Kx + I.Ky * I.Ky;
						Scale[0] += I.Variance;
						Scale[1] += I.Variance * I.Omega * I.Omega;
						Scale[2] += I.Variance * K2;
						Scale[3] += I.Variance * K2;
						Scale[4] += I.Variance * I.Along * I.Along * K2;
						Scale[5] += I.Variance * I.Along * I.Along * K2;
					}
					for (double& V : Scale) V = std::sqrt(V);
					for (double T : { 0.0, 47.0 / 30.0, 3600.0 })
					{
						const FOceanSeas::FGrid& Grid = B->Evaluate(C, T);
						for (int Node = 0; Node < 24; ++Node)
						{
							const int I = (Node * 37) % FOceanSeas::N, J = (Node * 23 + 5) % FOceanSeas::N;
							double X, Y;
							B->NodePosition(C, I, J, X, Y);
							double Exact[6] = {};
							for (const FOceanModeInfo& Mo : M)
							{
								if (Mo.Cascade != C) continue;
								const double A = std::sqrt(2.0 * Mo.Variance);
								const double Th = Mo.Phase - Mo.Omega * T + Mo.Kx * X + Mo.Ky * Y;
								const double Co = std::cos(Th), Si = std::sin(Th);
								Exact[0] += A * Co;
								Exact[1] += A * Mo.Omega * Si;
								Exact[2] -= A * Mo.Kx * Si;
								Exact[3] -= A * Mo.Ky * Si;
								Exact[4] += A * Mo.Along * Mo.Kx * Co;
								Exact[5] += A * Mo.Along * Mo.Ky * Co;
							}
							for (int F = 0; F < 6; ++F)
								WorstRel = std::max(WorstRel, std::fabs(Grid.F[size_t(I * FOceanSeas::N + J) * FOceanSeas::NumFields + F] - Exact[F]) / std::max(Scale[F], 1e-12));
						}
					}
				}
				R.Lines.push_back(Format("%s: every field at 24 nodes of each running cascade, at 0 s, a key later and an hour on: worst %.2g of the field's RMS (limit 1e-4)", S.Name, WorstRel));
				if (WorstRel > 1e-4) R.bPass = false;
			}
			return R;
		}

		FLongWaveCheck Interpolation()
		{
			FLongWaveCheck R;
			R.Name = "Interpolation";
			R.bPass = true;
			for (const FSeaCase& S : kSeas)
			{
				double Err[2] = {}, SlopeErr[2] = {}, Norm = 0.0, SlopeNorm = 0.0;
				for (int L = 0; L < 2; ++L)
				{
					auto O = OceanFor(S, L == 0 ? EOceanLayout::Classic : EOceanLayout::BigSeas);
					FPortableRandom Rng(5);
					for (int K = 0; K < 2000; ++K)
					{
						// 20 times between keys, 100 points each (a new time evaluates every cascade's two keys).
						const double X = Rng.Uniform(-3000.0, 3000.0), Y = Rng.Uniform(-3000.0, 3000.0), T = 15.0 * (K / 100) + 0.0123;
						double H, Vz, Sx, Sy, He, Vze, Sxe, Sye;
						O->Sample(X, Y, T, H, Vz, Sx, Sy);
						O->SampleExact(X, Y, T, He, Vze, Sxe, Sye);
						Err[L] += (H - He) * (H - He);
						SlopeErr[L] += (Sx - Sxe) * (Sx - Sxe) + (Sy - Sye) * (Sy - Sye);
						if (L == 1) { Norm += He * He; SlopeNorm += Sxe * Sxe + Sye * Sye; }
					}
				}
				// Each against the big sea's exact surface: the same sea, so the same scale.
				const double Big = std::sqrt(Err[1] / Norm), Old = std::sqrt(Err[0] / Norm);
				R.Lines.push_back(Format("%s: height %.1f%% RMS from the exact surface (classic %.1f%%), slopes %.1f%% (classic %.1f%%)",
					S.Name, 100.0 * Big, 100.0 * Old, 100.0 * std::sqrt(SlopeErr[1] / SlopeNorm), 100.0 * std::sqrt(SlopeErr[0] / SlopeNorm)));
				if (Big > 0.06) R.bPass = false;
			}
			return R;
		}

		FLongWaveCheck NoRepeat()
		{
			FLongWaveCheck R;
			R.Name = "NoRepeat";
			R.bPass = true;
			for (const FSeaCase& S : kSeas)
			{
				const double Lp = PeakWavelength(S), MinR = 3.0 * Lp, MaxR = 12000.0;
				double Worst[2] = {}, At[2] = {};
				for (int L = 0; L < 2; ++L)
				{
					auto O = OceanFor(S, L == 0 ? EOceanLayout::Classic : EOceanLayout::BigSeas);
					std::vector<double> X, Y;
					RepeatLags(*O, MinR, MaxR, X, Y);
					FPortableRandom Rng(3);
					for (int K = 0; K < 20000; ++K)
					{
						const double D = std::sqrt(Rng.Uniform(MinR * MinR, MaxR * MaxR)), A = Rng.Uniform(0.0, kPi);
						X.push_back(D * std::cos(A));
						Y.push_back(D * std::sin(A));
					}
					Worst[L] = MaxCorrelation(TopModes(*O), X, Y, At[L]);
				}
				R.Lines.push_back(Format("%s (peak wavelength %.0f m): largest correlation %.0f m to 12 km away %.2f at %.0f m (classic %.2f at %.0f m)",
					S.Name, Lp, MinR, Worst[1], At[1], Worst[0], At[0]));
				if (Worst[1] > 0.6) R.bPass = false;
			}
			return R;
		}

		FLongWaveCheck NoTimeRepeat()
		{
			FLongWaveCheck R;
			R.Name = "NoTimeRepeat";
			R.bPass = true;
			for (const FSeaCase& S : kSeas)
			{
				double Worst[2] = {}, At[2] = {};
				int Freq[2] = {};
				for (int L = 0; L < 2; ++L)
				{
					auto O = OceanFor(S, L == 0 ? EOceanLayout::Classic : EOceanLayout::BigSeas);
					Worst[L] = MaxTimeCorrelation(TopModes(*O), 120.0, 10800.0, 0.25, At[L], Freq[L]);
				}
				R.Lines.push_back(Format("%s: a point's largest self-correlation 2 min to 3 h later %.2f at %.0f s from %d frequencies (classic %.2f at %.0f s, %d frequencies)",
					S.Name, Worst[1], At[1], Freq[1], Worst[0], At[0], Freq[0]));
				if (Worst[1] > 0.5) R.bPass = false;
			}
			return R;
		}

		FLongWaveCheck Groups()
		{
			FLongWaveCheck R;
			R.Name = "Groups";
			R.bPass = true;
			const double Dt = 0.5, Seconds = 10800.0;
			for (const FSeaCase& S : kSeas)
			{
				const FContinuous C = Continuous(S, 4000);
				const FWaveStats Ref = WaveStats(Series(ReferenceModes(S), Seconds, Dt), Dt, C.Tp, C.Hs);
				FWaveStats St[2];
				for (int L = 0; L < 2; ++L)
				{
					auto O = OceanFor(S, L == 0 ? EOceanLayout::Classic : EOceanLayout::BigSeas);
					St[L] = WaveStats(Series(TopModes(*O), Seconds, Dt), Dt, C.Tp, O->SignificantHeight());
				}
				R.Lines.push_back(Format("%s, 3 h at a point: groupiness %.2f (reference %.2f, classic %.2f), run of high waves %.2f (reference %.2f, classic %.2f), biggest wave %.2f Hs (reference %.2f, classic %.2f), %d waves",
					S.Name, St[1].GF, Ref.GF, St[0].GF, St[1].Run, Ref.Run, St[0].Run, St[1].HmaxOverHs, Ref.HmaxOverHs, St[0].HmaxOverHs, St[1].Waves));
				if (std::fabs(St[1].GF - Ref.GF) > 0.15 || std::fabs(St[1].Run - Ref.Run) > 0.6 || St[1].HmaxOverHs < 1.45 || St[1].HmaxOverHs > 2.3) R.bPass = false;
			}
			return R;
		}

		FLongWaveCheck Determinism()
		{
			FLongWaveCheck R;
			R.Name = "Determinism";
			auto A = OceanFor(kSeas[3], EOceanLayout::BigSeas);
			auto B = OceanFor(kSeas[3], EOceanLayout::BigSeas);
			const FOceanSeas* SA = A->GetSeas();
			const FOceanSeas* SB = B->GetSeas();
			int Differ = 0, Compared = 0;
			const double Times[3] = { 12.0, 12.0 + 1.0 / 30.0, 86400.0 };
			for (int C = 0; C < FOceanSeas::NumCascades; ++C)
				for (double T : Times) if (SA->IsRunning(C)) SA->Evaluate(C, T);
			for (int C = FOceanSeas::NumCascades - 1; C >= 0; --C)
				for (int K = 2; K >= 0; --K)
				{
					if (!SB->IsRunning(C)) continue;
					const FOceanSeas::FGrid& GB = SB->Evaluate(C, Times[K]);
					const FOceanSeas::FGrid& GA = SA->Evaluate(C, Times[K]);
					++Compared;
					if (GA.F.size() != GB.F.size() || std::memcmp(GA.F.data(), GB.F.data(), GA.F.size() * sizeof(float)) != 0) ++Differ;
				}
			// A long clock: the biggest cascade's node at t = 1e6 s against its straight sum.
			int Big = 0;
			for (int C = 1; C < FOceanSeas::NumCascades; ++C) if (SA->CascadeVariance(C) > SA->CascadeVariance(Big)) Big = C;
			std::vector<FOceanModeInfo> M;
			SA->ModeList(M);
			const double T = 1e6;
			const FOceanSeas::FGrid& G1 = SA->Evaluate(Big, T);
			double Worst = 0.0;
			for (int Node = 0; Node < 16; ++Node)
			{
				const int I = (Node * 29) % FOceanSeas::N, J = (Node * 41 + 3) % FOceanSeas::N;
				double X, Y;
				SA->NodePosition(Big, I, J, X, Y);
				double H = 0.0;
				for (const FOceanModeInfo& Mo : M)
					if (Mo.Cascade == Big) H += std::sqrt(2.0 * Mo.Variance) * std::cos(Mo.Phase - Mo.Omega * T + Mo.Kx * X + Mo.Ky * Y);
				Worst = std::max(Worst, std::fabs(G1.F[size_t(I * FOceanSeas::N + J) * FOceanSeas::NumFields] - H));
			}
			R.Lines.push_back(Format("Two oceans, cascades and keys evaluated in opposite orders: %d of %d grids differ", Differ, Compared));
			R.Lines.push_back(Format("At t = 1e6 s (11.6 days) the biggest cascade (%s) is within %.2g m of its straight sum (limit 1 mm)", FOceanSeas::Cascade(Big).Name, Worst));
			R.bPass = Differ == 0 && Compared > 0 && Worst < 1e-3;
			return R;
		}

		FLongWaveCheck Depth()
		{
			FLongWaveCheck R;
			R.Name = "Depth";
			const double H = 20.0;
			auto O = OceanFor(kSeas[3], EOceanLayout::BigSeas, H);
			auto Deep = OceanFor(kSeas[3], EOceanLayout::BigSeas);
			std::vector<FOceanModeInfo> M;
			O->ModeList(M);
			double WorstDisp = 0.0, SlowRatio = 0.0, BestL = 1e30;
			for (const FOceanModeInfo& I : M)
			{
				const double K = std::hypot(I.Kx, I.Ky);
				WorstDisp = std::max(WorstDisp, std::fabs(I.Omega * I.Omega / (G * K * std::tanh(K * H)) - 1.0));
				const double L = 2.0 * kPi / K;
				if (std::fabs(L - 300.0) < BestL) { BestL = std::fabs(L - 300.0); SlowRatio = (I.Omega / K) / std::sqrt(G / K); }
			}
			R.Lines.push_back(Format("At 20 m: worst dispersion error %.2g; Hs %.3f m (deep %.3f); waves near 300 m run at %.2f of their deep-water speed (limit 0.75)",
				WorstDisp, O->SignificantHeight(), Deep->SignificantHeight(), SlowRatio));
			R.bPass = WorstDisp < 1e-9 && std::fabs(O->SignificantHeight() / Deep->SignificantHeight() - 1.0) < 0.005 && SlowRatio < 0.75;
			return R;
		}

		FLongWaveCheck SeaTrials()
		{
			FLongWaveCheck R;
			R.Name = "SeaTrials";
			R.bPass = true;
			struct FTrial { const char* Name; EBoatType Boat; int Sea; double Knots, Twa; int Reefs; };
			const FTrial Trials[] = {
				{ "J/22 close-hauled, 20 kn, gale sea 3.5 m", EBoatType::J22, 1, 20.0, 50.0, 0 },
				{ "Maxi reaching, 30 kn, storm sea 6 m", EBoatType::Maxi, 2, 30.0, 110.0, 2 },
			};
			for (const FTrial& Tr : Trials)
			{
				FSeaRunResult Res[2];
				for (int L = 0; L < 2; ++L)
				{
					FTrialSeaSpec Spec;
					Spec.WindKnots = Tr.Knots;
					Spec.WindFromDeg = kSeas[Tr.Sea].WindFromDeg;
					Spec.FetchMeters = 200.0;
					Spec.Seed = 3;
					Spec.bOcean = true;
					Spec.Ocean = ParamsFor(kSeas[Tr.Sea], L == 0 ? EOceanLayout::Classic : EOceanLayout::BigSeas);
					const FBoatConfig Config = Tr.Boat == EBoatType::J22 ? FBoatConfig() : FBoatConfig::Make(Tr.Boat);
					Res[L] = RunInSea(Config, Spec, Tr.Twa, Tr.Reefs, false, 60.0, 240.0);
				}
				R.Lines.push_back(Format("%s: speed %.2f kn (classic %.2f), slowest second %.2f (%.2f), pitch %.1f deg RMS (%.1f), heel %.1f (%.1f), most tilt %.0f (%.0f), Hs where she sailed %.2f m (%.2f)%s",
					Tr.Name, Res[1].MeanKnots, Res[0].MeanKnots, Res[1].MinKnots, Res[0].MinKnots, Res[1].PitchRmsDeg, Res[0].PitchRmsDeg,
					Res[1].MeanHeelDeg, Res[0].MeanHeelDeg, Res[1].MaxTiltDeg, Res[0].MaxTiltDeg, Res[1].Hs, Res[0].Hs,
					Res[1].bCapsized ? ", CAPSIZED in big seas" : (Res[0].bCapsized ? ", capsized in classic" : "")));
				for (const FSeaRunResult& X : Res)
					if (!std::isfinite(X.MeanKnots) || !(X.MeanKnots > 0.5)) R.bPass = false;
			}
			return R;
		}

		FLongWaveCheck Cost()
		{
			FLongWaveCheck R;
			R.Name = "Cost";
			R.bPass = true;
			for (const FSeaCase& S : kSeas)
			{
				double Ms[2] = {};
				for (int L = 0; L < 2; ++L)
				{
					auto O = OceanFor(S, L == 0 ? EOceanLayout::Classic : EOceanLayout::BigSeas);
					const int Keys = 30;
					const auto T0 = std::chrono::steady_clock::now();
					for (int K = 0; K < Keys; ++K)
					{
						const double T = 500.0 + K / 30.0;
						if (L == 0) for (int C = 0; C < FOcean::NumCascades; ++C) O->Evaluate(C, T);
						else for (int C = 0; C < FOceanSeas::NumCascades; ++C) if (O->GetSeas()->IsRunning(C)) O->GetSeas()->Evaluate(C, T);
					}
					Ms[L] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count() / Keys;
				}
				// A height read: spray, far caps and everything placed on the water call it many times a frame (PC Ultra, Dec 15: reading
				// all six fields per key cost +4.4 ms of water CPU). Both grids already made: only the reads are timed.
				double Us[2] = {};
				double Sum = 0.0;
				for (int L = 0; L < 2; ++L)
				{
					auto O = OceanFor(S, L == 0 ? EOceanLayout::Classic : EOceanLayout::BigSeas);
					const double T = 500.0 + 0.5 / 30.0;
					Sum += O->Height(0.0, 0.0, T);
					const int Reads = 100000;
					const auto T0 = std::chrono::steady_clock::now();
					for (int K = 0; K < Reads; ++K) Sum += O->Height(37.1 * K, -11.3 * K, T);
					Us[L] = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - T0).count() / Reads;
				}
				const double Ratio = Us[1] / std::max(Us[0], 1e-6);
				R.Lines.push_back(Format("%s: a key's grids %.2f ms on one thread (classic %.2f ms); a height read %.3f us (classic %.3f us, %.1f times; limit 16)",
					S.Name, Ms[1], Ms[0], Us[1], Us[0], Ratio));
				volatile double Sink = Sum;   // the reads are used, so none is optimized away
				(void)Sink;
				if (Ratio > 16.0) R.bPass = false;   // the six-field read was 18 times classic in the gale
			}
			return R;
		}

		FLongWaveCheck Drawn()
		{
			// docs/big-seas/ (drawing): what the water draws is what the boats float on. The shader's reads (FOceanSeas::
			// AtlasRead, BIG_SEAS_HLSL's mirror, plus OceanB's 60 m tile as M_WaterV4 reads it) against FOceanSeas::Sample,
			// across tiles, gutters and keys; and the atlas' table and gutters themselves.
			FLongWaveCheck R;
			R.Name = "Drawn";
			R.bPass = true;
			for (const FSeaCase& S : { kSeas[0], kSeas[2], kSeas[4] })
			{
				auto O = OceanFor(S, EOceanLayout::BigSeas);
				const FOceanSeas* B = O->GetSeas();
				FPortableRandom Rng(77);
				double WorstH = 0.0, WorstS = 0.0, SlopeVar = 0.0;
				std::vector<FOceanModeInfo> M;
				B->ModeList(M);
				for (const FOceanModeInfo& I : M) SlopeVar += I.Variance * (I.Kx * I.Kx + I.Ky * I.Ky);
				const double SlopeRms = std::sqrt(SlopeVar);
				std::vector<float> Atlas, Short;
				int Points = 0;
				for (int Key = 0; Key < 6; ++Key)
				{
					const double T = 17.0 + Key * 431.7 + Rng.Uniform01() / 30.0;
					B->PackAtlas(T, Atlas);
					B->PackShort(T, Short);
					for (int K = 0; K < 200; ++K)
					{
						const double X = (Rng.Uniform01() - 0.5) * 20000.0, Y = (Rng.Uniform01() - 0.5) * 20000.0;
						double H, Sx, Sy;
						FOceanSeas::AtlasRead(Atlas.data(), X, Y, H, Sx, Sy);
						// OceanB as the shaders read it (texel i, j = node at x = i cell, y = j cell, wrapping bilinear).
						const double Cell = FOceanSeas::Cascade(0).Tile / FOceanSeas::N;
						const double U = X / Cell, W = Y / Cell;
						const double FU = std::floor(U), FW = std::floor(W);
						const int U0 = int(((int64_t(FU) % FOceanSeas::N) + FOceanSeas::N) % FOceanSeas::N), W0 = int(((int64_t(FW) % FOceanSeas::N) + FOceanSeas::N) % FOceanSeas::N);
						const int U1 = (U0 + 1) % FOceanSeas::N, W1 = (W0 + 1) % FOceanSeas::N;
						const double TU = U - FU, TW = W - FW;
						for (int Ch = 0; Ch < 3; ++Ch)
						{
							auto V = [&](int A, int Bn) { return double(Short[(size_t(A) * FOceanSeas::N + Bn) * 4 + Ch]); };
							const double Sb = (1.0 - TU) * ((1.0 - TW) * V(U0, W0) + TW * V(U0, W1)) + TU * ((1.0 - TW) * V(U1, W0) + TW * V(U1, W1));
							(Ch == 0 ? H : Ch == 1 ? Sx : Sy) += Sb;
						}
						double Ph, Pv, Psx, Psy;
						B->Sample(X, Y, T, Ph, Pv, Psx, Psy);
						WorstH = std::max(WorstH, std::abs(H - Ph) / O->SignificantHeight());
						WorstS = std::max(WorstS, std::max(std::abs(Sx - Psx), std::abs(Sy - Psy)) / SlopeRms);
						++Points;
					}
				}
				// The table and the gutters: each running cascade's turn and cell, each gutter its wrapped node.
				bool bTable = true, bGutter = true;
				for (int C = 1; C < FOceanSeas::NumCascades; ++C)
				{
					const float* Q = &Atlas[(size_t(FOceanSeas::AtlasHeight - 1) * FOceanSeas::AtlasWidth + C - 1) * 4];
					const double Cell = FOceanSeas::Cascade(C).Tile / FOceanSeas::N, Rot = FOceanSeas::Cascade(C).RotationDeg * kDegToRad;
					if (std::abs(Q[0] - std::cos(Rot) / Cell) > 1e-6 || std::abs(Q[1] - std::sin(Rot) / Cell) > 1e-6 || (Q[2] > 0.5f) != B->IsRunning(C)) bTable = false;
					const int BX = ((C - 1) % FOceanSeas::AtlasCols) * FOceanSeas::AtlasBlock, BY = ((C - 1) / FOceanSeas::AtlasCols) * FOceanSeas::AtlasBlock;
					auto At = [&](int Tx, int Ty, int Ch) { return Atlas[(size_t(BY + Ty) * FOceanSeas::AtlasWidth + BX + Tx) * 4 + Ch]; };
					for (int K = 0; K < FOceanSeas::AtlasBlock; ++K)
						for (int Ch = 0; Ch < 3; ++Ch)
							if (At(0, K, Ch) != At(FOceanSeas::N, K, Ch) || At(FOceanSeas::N + 1, K, Ch) != At(1, K, Ch)
								|| At(K, 0, Ch) != At(K, FOceanSeas::N, Ch) || At(K, FOceanSeas::N + 1, Ch) != At(K, 1, Ch)) bGutter = false;
				}
				const bool bOk = WorstH < 3e-4 && WorstS < 1e-3 && bTable && bGutter;
				R.bPass = R.bPass && bOk;
				R.Lines.push_back(Format("%s: drawn against the physics at %d points over 20 km and six keys: height %.1e Hs, slopes %.1e of their RMS (limits 3e-4, 1e-3); table %s, gutters %s",
					S.Name, Points, WorstH, WorstS, bTable ? "ok" : "WRONG", bGutter ? "ok" : "WRONG"));
			}
			return R;
		}

		std::vector<FLongWaveCheck> RunAll()
		{
			return { ClassicUnchanged(), Spectrum(), MatchesDirectSum(), Interpolation(), NoRepeat(), NoTimeRepeat(), Groups(), Determinism(),
				Depth(), SeaTrials(), Cost(), Drawn() };
		}
	}
}

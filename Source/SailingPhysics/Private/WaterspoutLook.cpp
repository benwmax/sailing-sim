#include "WaterspoutLook.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace Sailing
{
	namespace
	{
		double Smooth(double A, double B, double X)
		{
			const double T = std::clamp((X - A) / (B - A), 0.0, 1.0);
			return T * T * (3.0 - 2.0 * T);
		}

		bool SameKey(const char* A, size_t ALen, const char* B)
		{
			if (std::strlen(B) != ALen) return false;
			for (size_t I = 0; I < ALen; ++I)
			{
				if (std::tolower(static_cast<unsigned char>(A[I])) != std::tolower(static_cast<unsigned char>(B[I]))) return false;
			}
			return true;
		}

		// The main funnel lowering from the cloud (FWaterspout::FunnelReach without main's own end, which the look replaces).
		double LowerReach(double F)
		{
			return Smooth(0.5 * (FWaterspout::kSpiralAt + FWaterspout::kSprayAt), FWaterspout::kMatureAt, F);
		}
	}

	void FWaterspoutLook::Parse(const char* Text, int& Rejected)
	{
		struct FKey { const char* Name; double* D; int* I; };
		const FKey Keys[] = {
			{ "StubDark", &StubDark, nullptr }, { "StubSpiral", &StubSpiral, nullptr }, { "StubOpacity", &StubOpacity, nullptr },
			{ "SmokeAcrossM", &SmokeAcrossM, nullptr }, { "SmokeHeightM", &SmokeHeightM, nullptr },
			{ "SmokeOpacity", &SmokeOpacity, nullptr }, { "SmokeFrom", &SmokeFrom, nullptr },
			{ "DecayFrom", &DecayFrom, nullptr }, { "EndFrom", &EndFrom, nullptr }, { "DecayWidth", &DecayWidth, nullptr },
			{ "DecayLeanDeg", &DecayLeanDeg, nullptr }, { "DecayBend", &DecayBend, nullptr },
			{ "SprayFrom", &SprayFrom, nullptr }, { "SprayEnd", &SprayEnd, nullptr }, { "EndMode", nullptr, &EndMode },
			{ "MarkGain", &MarkGain, nullptr }, { "MarkRadiusM", &MarkRadiusM, nullptr }, { "SpotRadiusM", &SpotRadiusM, nullptr },
			{ "SpotCalm", &SpotCalm, nullptr }, { "Arms", nullptr, &Arms }, { "ArmWind", &ArmWind, nullptr },
			{ "ArmTurnS", &ArmTurnS, nullptr }, { "ArmContrast", &ArmContrast, nullptr },
			{ "BelowFromDeg", &BelowFromDeg, nullptr }, { "BelowToDeg", &BelowToDeg, nullptr },
			{ "BelowNormal", &BelowNormal, nullptr }, { "BelowOpacity", &BelowOpacity, nullptr }, { "BelowMelt", &BelowMelt, nullptr },
			{ "BelowKeepMature", &BelowKeepMature, nullptr },
		};
		const char* P = Text ? Text : "";
		while (*P)
		{
			const char* End = P;
			while (*End && *End != ',' && *End != ';') ++End;
			const char* Eq = P;
			while (Eq < End && *Eq != '=') ++Eq;
			while (P < Eq && std::isspace(static_cast<unsigned char>(*P))) ++P;
			const char* KeyEnd = Eq;
			while (KeyEnd > P && std::isspace(static_cast<unsigned char>(KeyEnd[-1]))) --KeyEnd;
			bool bTaken = false;
			if (Eq < End && KeyEnd > P)
			{
				char Num[64] = {};
				const size_t N = std::min(static_cast<size_t>(End - Eq - 1), sizeof(Num) - 1);
				std::memcpy(Num, Eq + 1, N);
				char* Stop = nullptr;
				const double V = std::strtod(Num, &Stop);
				if (Stop != Num && std::isfinite(V))
				{
					for (const FKey& K : Keys)
					{
						if (!SameKey(P, static_cast<size_t>(KeyEnd - P), K.Name)) continue;
						if (K.D) *K.D = V;
						if (K.I) *K.I = static_cast<int>(std::lround(V));
						bTaken = true;
						break;
					}
				}
			}
			if (!bTaken && End > P) ++Rejected;
			P = *End ? End + 1 : End;
		}
		// Keep the shares in order and the counts sane, whatever was asked.
		DecayFrom = std::clamp(DecayFrom, 0.3, 0.98);
		EndFrom = std::clamp(EndFrom, DecayFrom, 0.99);
		SprayEnd = std::clamp(SprayEnd, 0.3, 1.0);
		SprayFrom = std::clamp(SprayFrom, 0.2, SprayEnd - 0.01);
		DecayWidth = std::clamp(DecayWidth, 0.05, 1.0);
		DecayLeanDeg = std::clamp(DecayLeanDeg, 0.0, 70.0);
		StubDark = std::clamp(StubDark, 0.0, 0.9);
		StubSpiral = std::clamp(StubSpiral, StubDark, 0.9);
		SmokeFrom = std::clamp(SmokeFrom, 0.0, FWaterspout::kSpiralAt - 0.01);   // (its ramp ends at the spiral)
		EndMode = std::clamp(EndMode, 0, 1);
		Arms = std::clamp(Arms, 1, 8);
		ArmTurnS = std::max(ArmTurnS, 5.0);
		MarkRadiusM = std::max(MarkRadiusM, 10.0);
		SpotRadiusM = std::clamp(SpotRadiusM, 1.0, MarkRadiusM);
		BelowFromDeg = std::clamp(BelowFromDeg, 0.0, 85.0);
		BelowToDeg = std::clamp(BelowToDeg, BelowFromDeg + 1.0, 90.0);
		BelowNormal = std::clamp(BelowNormal, 0.0, 1.0);
		BelowOpacity = std::clamp(BelowOpacity, 0.0, 3.0);
		BelowMelt = std::clamp(BelowMelt, 0.0, 1.0);
		BelowKeepMature = std::clamp(BelowKeepMature, 0.0, 1.0);
	}

	void FWaterspoutLook::Describe(char* Out, int OutSize) const
	{
		std::snprintf(Out, static_cast<size_t>(std::max(OutSize, 1)),
			"below %.0f-%.0f deg normal %.2f op %.2f melt %.2f keep %.2f, stub %.2f/%.2f op %.2f, smoke %.0f m x %.1f m op %.2f from %.2f, decay from %.2f end %.2f (mode %d) width %.2f lean %.0f bend %.2f, spray %.2f-%.2f, mark gain %.1f r %.0f spot %.0f calm %.2f arms %d wind %.2f turn %.0f s contrast %.2f",
			BelowFromDeg, BelowToDeg, BelowNormal, BelowOpacity, BelowMelt, BelowKeepMature, StubDark, StubSpiral, StubOpacity, SmokeAcrossM, SmokeHeightM, SmokeOpacity, SmokeFrom, DecayFrom, EndFrom, EndMode,
			DecayWidth, DecayLeanDeg, DecayBend, SprayFrom, SprayEnd, MarkGain, MarkRadiusM, SpotRadiusM, SpotCalm, Arms, ArmWind,
			ArmTurnS, ArmContrast);
	}

	namespace SpoutLook
	{
		double DecayPhase(const FWaterspout& S, const FWaterspoutLook& L, double T)
		{
			if (!S.Alive(T)) return 0.0;
			return std::clamp((S.LifeFrac(T) - L.DecayFrom) / std::max(1.0 - L.DecayFrom, 1e-3), 0.0, 1.0);
		}

		double EndPhase(const FWaterspout& S, const FWaterspoutLook& L, double T)
		{
			return S.Alive(T) ? Smooth(L.EndFrom, 1.0, S.LifeFrac(T)) : 0.0;
		}

		double StubLength(const FWaterspout& S, const FWaterspoutLook& L, double T)
		{
			if (!S.Alive(T)) return 0.0;
			const double F = S.LifeFrac(T);
			return L.StubDark * Smooth(0.0, FWaterspout::kSpiralAt, F)
				+ (L.StubSpiral - L.StubDark) * Smooth(FWaterspout::kSpiralAt, FWaterspout::kSprayAt, F);
		}

		double TipS(const FWaterspout& S, const FWaterspoutLook& L, double T)
		{
			if (!S.Alive(T)) return 1.0;
			const double Lowered = 1.0 - 0.98 * LowerReach(S.LifeFrac(T));
			const double Tip = std::min(Lowered, 1.0 - StubLength(S, L, T));
			// The end: the foot draws back up into the cloud (the gap mode keeps it down and breaks the middle instead).
			return L.EndMode == 0 ? Lerp(Tip, 1.0, EndPhase(S, L, T)) : Tip;
		}

		double RadiusAt(const FWaterspout& S, const FWaterspoutLook& L, double Sh, double T)
		{
			const double Sc = std::clamp(Sh, 0.0, 1.0);
			// Main's shape (FWaterspout::FunnelRadiusAt) without its unravelling: a rope at the foot, widening as the 2.5th
			// power up the height, a collar under the cloud.
			const double Grow = 0.6 + 0.4 * S.Strength(T);
			const double Foot = 0.55 * S.CoreRadius * Grow;
			const double Top = 4.0 * S.CoreRadius;
			const double Collar = 3.0 * S.CoreRadius * Smooth(0.82, 1.0, Sc);
			double R = Foot + (Top - Foot) * std::pow(Sc, 2.5) + Collar;
			// Forming: a cone tapering to a point at its tip, until the funnel reaches the water.
			const double F = S.LifeFrac(T);
			const double Tip = TipS(S, L, T);
			const double Formed = Smooth(FWaterspout::kSprayAt, FWaterspout::kMatureAt, F);
			const double Taper = std::pow(std::clamp((Sc - Tip) / std::max(1.0 - Tip, 1e-3), 0.0, 1.0), 0.8);
			R *= Lerp(Taper, 1.0, Formed);
			// Decay: thinning to DecayWidth of itself.
			R *= 1.0 - (1.0 - L.DecayWidth) * Smooth(0.0, 1.0, DecayPhase(S, L, T));
			return R;
		}

		double BelowWeight(const FWaterspoutLook& L, double ElevationDeg)
		{
			return Smooth(L.BelowFromDeg, L.BelowToDeg, ElevationDeg);
		}

		double OpacityAt(const FWaterspout& S, const FWaterspoutLook& L, double Sh, double T, double Below)
		{
			if (!S.Alive(T)) return 0.0;
			const double Tip = TipS(S, L, T);
			if (Sh < Tip || Tip >= 0.999) return 0.0;
			const double F = S.LifeFrac(T);
			// In over 3% of the base above the tip; into the cloud over its top (from 0.85, or later under a short stub so the
			// stub stays solid).
			// From below (BelowMelt): the tip comes in over a longer stretch and the top melts into the cloud from lower down,
			// all the way rather than to 30%.
			// (BelowKeepMature takes the melt back between the spray and mature stages: the mature column keeps its body.)
			const double Melt = std::clamp(L.BelowMelt * Below
				* (1.0 - L.BelowKeepMature * Smooth(FWaterspout::kSprayAt, FWaterspout::kMatureAt, F)), 0.0, 1.0);
			const double In = Smooth(Tip, std::min(Tip + 0.03 + 0.25 * Melt * (1.0 - Tip), 1.0), Sh);
			const double TopFrom0 = std::max(0.85, Tip + 0.6 * (1.0 - Tip));
			const double TopFrom = TopFrom0 - Melt * 0.6 * (TopFrom0 - Tip);
			// Keep the mature core dense but still fade the final ring into the cloud.
			const double Cap = std::clamp(L.BelowMelt * Below, 0.0, 1.0);
			const double TopFade = 1.0 - (0.7 + 0.3 * Cap) * Smooth(TopFrom, 1.0, Sh);
			const double Solid = Lerp(L.StubOpacity, 1.0, Smooth(FWaterspout::kSprayAt, FWaterspout::kMatureAt, F));
			// Decay: breaking into pieces (slow seeded gaps along it) and fading.
			const double D = Smooth(0.0, 1.0, DecayPhase(S, L, T));
			const double Wave = 0.5 + 0.5 * std::sin(Sh * 23.0 + 6.2832 * S.Seed + 0.15 * (T - S.StartTime));
			const double Gaps = 1.0 - 0.6 * D * Smooth(0.25, 0.6, Wave * D + 0.2 * D);
			double A = In * TopFade * Solid * Gaps * (1.0 - 0.5 * D) * (1.0 + (L.BelowOpacity - 1.0) * std::clamp(Below, 0.0, 1.0));
			// The gap mode's end: a break at mid height opening up and down.
			if (L.EndMode == 1)
			{
				const double E = EndPhase(S, L, T);
				const double Half = 0.3 * E;
				const double Open = Smooth(0.0, 0.15, E);
				A *= 1.0 - Open * (1.0 - Smooth(Half, Half + 0.06, std::abs(Sh - 0.45)));
				// (and what is left fades out over the last 3% rather than going at the end of the life)
				A *= 1.0 - Smooth(0.97, 1.0, F);
			}
			return std::clamp(A, 0.0, 1.0);
		}

		Vec3 AxisOffsetAt(const FWaterspout& S, const FWaterspoutLook& L, double Sh, double T)
		{
			const double Sc = std::clamp(Sh, 0.0, 1.0);
			const double DriftL = std::sqrt(S.DriftX * S.DriftX + S.DriftY * S.DriftY);
			const double Ax = DriftL > 1e-6 ? S.DriftX / DriftL : 1.0, Ay = DriftL > 1e-6 ? S.DriftY / DriftL : 0.0;
			const double H = std::max(S.CloudBaseM, 1.0);
			// Mature: main's lean (the cloud 15 s of drift ahead of the foot). Decay: to DecayLeanDeg foot to top.
			const double D = Smooth(0.0, 1.0, DecayPhase(S, L, T));
			const double Mature = 15.0 * DriftL;
			const double Lead = Lerp(Mature, std::max(Mature, H * std::tan(L.DecayLeanDeg * kPi / 180.0)), D);
			const double B = std::pow(Sc, 1.6);
			// The S-bend: one full sine along it (nothing at the foot or the top), mostly in the lean's plane.
			const double Sway = L.DecayBend * H * D * std::sin(2.0 * kPi * Sc);
			const double Along = Lead * B + Sway, Across = 0.4 * Sway * S.Spin;
			return Vec3(Ax * Along - Ay * Across, Ay * Along + Ax * Across, 0.0);
		}

		void Skirt(const FWaterspout& S, const FWaterspoutLook& L, double T, double& Strength, double& RadiusM, double& HeightM)
		{
			Strength = RadiusM = HeightM = 0.0;
			if (!S.Alive(T)) return;
			const double F = S.LifeFrac(T);
			// The forming smoke: a thin low sheet of spray, growing through the spiral.
			const double Smoke = Smooth(L.SmokeFrom, FWaterspout::kSpiralAt, F);
			const double SmokeH = L.SmokeHeightM * (0.5 + 0.5 * Smooth(FWaterspout::kSpiralAt, FWaterspout::kSprayAt, F));
			// Main's spray ring growing in (FWaterspout::SprayRingRadius/Height without main's own end).
			const double Ring = Smooth(FWaterspout::kSprayAt - 0.02, FWaterspout::kSprayAt + 0.04, F);
			const double Str = S.Strength(T);
			const double RingR = (10.0 + 10.0 * S.Seed) * (0.4 + 0.6 * Ring) * (0.5 + 0.5 * Str) * std::sqrt(S.CoreRadius / 8.0);
			const double RingH = (8.0 + 12.0 * Str) * Ring;
			// Dying before the funnel goes.
			const double Live = 1.0 - Smooth(L.SprayFrom, L.SprayEnd, F);
			Strength = Lerp(L.SmokeOpacity * Smoke, 1.0, Ring) * Live;
			RadiusM = Lerp(0.5 * L.SmokeAcrossM, RingR, Ring) * (0.6 + 0.4 * Live);
			HeightM = std::max(Lerp(SmokeH, RingH, Ring), SmokeH * Smoke) * (0.3 + 0.7 * Live);
		}

		double MarkWeight(const FWaterspout& S, double T)
		{
			if (!S.Alive(T)) return 0.0;
			const double F = S.LifeFrac(T);
			return Smooth(0.0, 0.02, F) * (1.0 - Smooth(FWaterspout::kSprayAt, FWaterspout::kSprayAt + 0.05, F));
		}

		FSpoutMark MarkAt(const FWaterspout& S, const FWaterspoutLook& L, double X, double Y, double T)
		{
			FSpoutMark M;
			const double W = MarkWeight(S, T);
			if (!(W > 0.0)) return M;
			const Vec3 Foot = S.FootAt(T);
			const double Dx = X - Foot.X, Dy = Y - Foot.Y;
			const double R = std::sqrt(Dx * Dx + Dy * Dy);
			if (R > 1.25 * L.MarkRadiusM) return M;
			const double Th = std::atan2(Dy, Dx);
			// A ragged dark patch (rough water) round a calmer centre.
			const double Rout = L.MarkRadiusM * (1.0 + 0.15 * std::sin(3.0 * Th + 6.2832 * S.Seed) + 0.1 * std::sin(5.0 * Th + 2.0 + 3.0 * S.Seed));
			const double Patch = 1.0 - Smooth(0.55 * Rout, Rout, R);
			const double Centre = 1.0 - Smooth(0.7 * L.SpotRadiusM, 1.4 * L.SpotRadiusM, R);
			// The spiral: Arms bands on a log spiral, turning with the spin; the light bands are calmer water.
			const double F = S.LifeFrac(T);
			const double Sp = Smooth(FWaterspout::kSpiralAt - 0.02, FWaterspout::kSpiralAt + 0.02, F);
			const double Turn = S.Spin * 2.0 * kPi * (T - S.StartTime) / L.ArmTurnS;
			const double Phase = L.Arms * (Th - Turn) - S.Spin * L.ArmWind * std::log(std::max(R, 1.0) / L.SpotRadiusM);
			const double Band = 0.5 + 0.5 * std::cos(Phase);
			const double Light = Sp * L.ArmContrast * (1.0 - Band);
			M.Add = W * L.MarkGain * Patch * (1.0 - Centre) * (1.0 - Light);
			M.Calm = std::clamp(W * (L.SpotCalm * Centre + 0.5 * Light * Patch * (1.0 - Centre)), 0.0, 0.9);
			return M;
		}
	}
}

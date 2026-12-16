// Bow split (docs/bow-split/, Christmas V1 boat-water pass, Bean Dec 16 2026: "AAA boat-water visuals; polish over strict
// realism where they conflict"). Plain numbers for the bow's look, shared by the pawn's curl (UpdateBowWave) and the spray
// (AWaterSurface::UpdateSpray), so SailingSim.Visual.BowSplit can hold them without a world:
//  - how hard the stem splits the water (speed by hull Froude number, how deep the stem is buried, the slam pulse);
//  - the cleft at the stem: the water climbing her stem with a trough just outboard, so the split reads from the helm;
//  - an earlier peel: the curl's lip overturns down both shoulders from a hull Froude number of about 0.24, not 0.38;
//  - heel: the leeward side throws and stands more, the windward side less (stronger than the bow crash kit's 1.3 / 0.6);
//  - the slam's crest travelling aft along her side (a short trail of the slam pulse, read with a delay by station);
//  - the fine mist the apparent wind tears off the bow wave at speed.
// Everything is 0 below about 1.2 m/s through the water and with the bow out of the water, so a boat at rest, in her
// slip or ghosting in a calm keeps the old quiet bow. Off with sailing.BowSplit 0 or -SailingClassicBowSplit.

#pragma once

#include <algorithm>
#include <cmath>

namespace Sailing
{
	namespace BowSplitMath
	{
		inline double Clamp01(double X) { return X < 0.0 ? 0.0 : (X > 1.0 ? 1.0 : X); }
		inline double Smooth(double A, double B, double X)
		{
			const double T = Clamp01((X - A) / (B - A));
			return T * T * (3.0 - 2.0 * T);
		}
	}

	/** 0..1: how strongly her stem splits the water. Speed by hull Froude number (from 0.15, full by 0.38), raised by her stem
	 *  buried under the sea (StemImmersionM: the sea's height over her design waterline at the stem, m; 0.35 m x Scale
	 *  counts full) and by the slam pulse (0..1). Scale is the hull's size factor (half beam / 1.2 m, 0.5..1.5). A slam or a
	 *  buried stem adds only once she is moving (Froude 0.08 to 0.2): a moored boat slapped by the chop stays quiet. */
	inline double BowSplitStrength(double HullFroude, double StemImmersionM, double Pulse, double Scale)
	{
		using namespace BowSplitMath;
		const double Moving = Smooth(0.08, 0.2, HullFroude);
		const double Fast = Smooth(0.15, 0.38, HullFroude);
		const double Buried = Clamp01(StemImmersionM / (0.35 * std::max(Scale, 0.25)));
		return Clamp01(Fast * (0.75 + 0.25 * Buried) + Moving * (0.35 * Buried + 0.5 * Clamp01(Pulse)));
	}

	/** The cleft at the stem, as a share of the sheet's height over the sea: the water climbing her stem along the first
	 *  rows of the sheet (U under about 0.3) and a trough outboard of it (U about 0.55), both fading aft over the first
	 *  quarter of the sheet (T 0 at the stem, 1 at its aft end). Multiply by the split strength and the sheet's height. */
	inline double StemCleft(double T, double U)
	{
		const double Climb = 0.45 * std::exp(-T / 0.07) * (1.0 - BowSplitMath::Smooth(0.15, 0.35, U));
		const double D = (U - 0.55) / 0.17;
		const double Trough = 0.3 * std::exp(-D * D) * std::exp(-T / 0.12);
		return Climb - Trough;
	}

	/** The share of the curl's lip that overturns (0..1, Sailing::PeelSection's blend): from a hull Froude number of 0.24,
	 *  most of it by 0.42, more with the stem buried and with a slam. The bow wave 4 peel (BowPeelFor) is the floor. */
	inline double BowSplitPeel(double HullFroude, double Split, double Pulse)
	{
		using namespace BowSplitMath;
		return Clamp01(0.8 * Smooth(0.24, 0.42, HullFroude) * (0.6 + 0.4 * Split) + 0.4 * Clamp01(Pulse) * Smooth(0.15, 0.3, HullFroude));
	}

	/** A side's gain for the curl's height and the spray it throws, by heel: HeelK 0..1 (0 upright, 1 past about 12 deg).
	 *  Leeward 1 to 1.5, windward 1 to 0.4. */
	inline double BowSplitSideGain(bool bLeeward, double HeelK)
	{
		const double K = BowSplitMath::Clamp01(HeelK);
		return bLeeward ? 1.0 + 0.5 * K : 1.0 - 0.6 * K;
	}

	/** The heel's weight for BowSplitSideGain: from 4 deg, full by 12. */
	inline double BowSplitHeelK(double HeelRad)
	{
		return BowSplitMath::Smooth(4.0, 12.0, std::abs(HeelRad) * 57.29577951308232);
	}

	/** The slam's crest travelling aft: the last second of one hull's slam pulse, read back at a delay. The water a slam
	 *  throws up at her stem passes aft along her side at her speed through the water, so a station Aft metres aft of the
	 *  stem shows the pulse from Aft / Speed seconds ago (DelayFor), fading as it goes (half by 3 m aft). */
	class FSlamTrail
	{
	public:
		static constexpr int kSamples = 64;
		static constexpr double kStepSeconds = 1.0 / 40.0;   // one sample kept per 25 ms: 64 of them hold 1.6 s

		void Reset() { Count = 0; Head = 0; }

		void Push(double Time, double Pulse)
		{
			if (Count > 0)
			{
				const int Newest = (Head + kSamples - 1) % kSamples;
				if (Time < Times[Newest]) Reset();                                    // time ran back (a restart): start afresh
				else if (Time - Times[Newest] < kStepSeconds)
				{
					Values[Newest] = std::max(Values[Newest], Pulse);                 // within a step: keep its peak
					return;
				}
			}
			Times[Head] = Time;
			Values[Head] = Pulse;
			Head = (Head + 1) % kSamples;
			Count = std::min(Count + 1, kSamples);
		}

		/** The pulse at Time (linear between samples; 0 before the oldest kept). */
		double At(double Time) const
		{
			if (Count == 0) return 0.0;
			const int Newest = (Head + kSamples - 1) % kSamples;
			if (Time >= Times[Newest]) return Values[Newest];
			for (int I = 1; I < Count; ++I)
			{
				const int B = (Head + kSamples - I) % kSamples;          // newer
				const int A = (Head + kSamples - I - 1) % kSamples;      // older
				if (Time >= Times[A])
				{
					if (Times[B] - Times[A] < 1e-6) return Values[B];
					const double W = (Time - Times[A]) / (Times[B] - Times[A]);
					return Values[A] + (Values[B] - Values[A]) * W;
				}
			}
			return 0.0;
		}

		/** Seconds the crest takes to reach a station Aft metres aft of the stem at Speed m/s (at least 1.5 m/s: a slow boat's
		 *  crest still runs off along her side). */
		static double DelayFor(double Aft, double Speed) { return std::max(Aft, 0.0) / std::max(Speed, 1.5); }

		/** The travelling pulse at a station Aft metres aft of the stem, Now. */
		double TravellingAt(double Now, double Aft, double Speed) const
		{
			const double Fade = 1.0 / (1.0 + std::max(Aft, 0.0) / 3.0);
			return At(Now - DelayFor(Aft, Speed)) * Fade;
		}

	private:
		double Times[kSamples] = {};
		double Values[kSamples] = {};
		int Head = 0;
		int Count = 0;
	};

	/** Fine mist the apparent wind tears off the bow wave's lip, in quads a second at the High pool's size: none below
	 *  hull Froude 0.2 or 6 m/s of apparent wind, up to 14 by Froude 0.45 in 14 m/s, times the split strength. */
	inline double BowMistPerSecond(double HullFroude, double ApparentWindMs, double Split)
	{
		using namespace BowSplitMath;
		return 14.0 * Smooth(0.2, 0.45, HullFroude) * Smooth(6.0, 14.0, ApparentWindMs) * Clamp01(Split);
	}
}

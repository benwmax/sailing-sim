// Bow impact timing (docs/bow-split/, Christmas V1 boat-water pass 2, Bean Dec 17 2026: "visual bow splitting and wave
// impact timing"). Plain numbers and a small queue for when a slam's water leaves the bow, shared by AWaterSurface::
// UpdateSpray and SailingSim.Visual.BowImpact:
//  - the prompt jet: the thin sheet a forefoot throws the instant it meets the water (Wagner's jet) is all a light touch
//    makes, but only part of a hard slam's water;
//  - the plunge: the rest of a hard slam's white (the drops and the mist mass) leaves as the bow buries, a beat later: the
//    time the bow takes to sink through the wedge of its flare at the closing speed, 0.05 to 0.3 s;
//  - re-entry: a bow that left the water (dry past a quarter second) and falls back throws more than one that dipped and
//    rose again, up to 1.6 times after a second in the air.
// Visual only: nothing here reaches the physics. Off with sailing.BowImpact 0 or -SailingClassicBowImpact (then every slam
// throws all of its water at the contact, as before).

#pragma once

#include "BoatModel.h"

#include <algorithm>
#include <vector>

namespace Sailing
{
	namespace BowImpactMath
	{
		inline double Clamp01(double X) { return X < 0.0 ? 0.0 : (X > 1.0 ? 1.0 : X); }
		inline double Smooth(double A, double B, double X)
		{
			const double T = Clamp01((X - A) / (B - A));
			return T * T * (3.0 - 2.0 * T);
		}
	}

	/** The share of a forward entry's water thrown at the contact (the prompt jet): all of it up to 1 m/s of closing, falling
	 *  to 0.45 by 2 m/s (the rest is the plunge, BowImpactDelaySeconds later). */
	inline double BowImpactPromptShare(double Closing)
	{
		return 1.0 - 0.55 * BowImpactMath::Smooth(1.0, 2.0, Closing);
	}

	/** Seconds from the contact to the plunge's water: the bow sinking through the wedge of its flare (0.35 x the half-beam
	 *  at the sea, at least 10 cm) at the closing speed, held to 0.05..0.3 s (a hard slam's white follows within a few
	 *  frames, a soft one's a little later). */
	inline double BowImpactDelaySeconds(double Closing, double HalfBeam)
	{
		const double Depth = 0.35 * std::max(HalfBeam, 0.29);
		return std::min(std::max(Depth / std::max(Closing, 0.3), 0.05), 0.3);
	}

	/** The plunge's gain for a bow falling back after DrySeconds out of the water: 1 up to 0.25 s, 1.6 from 1 s. */
	inline double BowImpactReentryGain(double DrySeconds)
	{
		return 1.0 + 0.6 * BowImpactMath::Smooth(0.25, 1.0, DrySeconds);
	}

	/** One plunge waiting to leave: where on her (body frame, so it goes with her), which way is out, how hard, how much. */
	struct FBowPlunge
	{
		double Release = 0.0;     // sim time (s) it leaves
		int Hull = 0;
		Vec3 Body;                // the skin point in her body frame (m)
		double Side = 1.0;        // +1 starboard, -1 port
		double Closing = 0.0;     // m/s at the contact
		double HalfBeam = 0.0;    // m at the contact
		int Count = 0;            // drops to throw (the pool's share was already taken at the contact)
		bool bStem = false;       // one of the stem's two stations (throws ahead too)
	};

	/** The plunges one boat has waiting (at most kMax: a full queue drops the newest, so a gale can't pile them up). */
	class FBowPlungeQueue
	{
	public:
		static constexpr int kMax = 48;

		void Reset() { Waiting.clear(); LastTime = -1e9; }
		bool Push(const FBowPlunge& P)
		{
			if (int(Waiting.size()) >= kMax) return false;
			Waiting.push_back(P);
			return true;
		}
		/** The plunges due by Now, oldest release first; removes them. Time running back (a restart) forgets the queue. */
		std::vector<FBowPlunge> TakeDue(double Now)
		{
			std::vector<FBowPlunge> Due;
			if (Now < LastTime) Waiting.clear();
			LastTime = Now;
			for (size_t I = 0; I < Waiting.size();)
			{
				if (Waiting[I].Release <= Now)
				{
					Due.push_back(Waiting[I]);
					Waiting[I] = Waiting.back();
					Waiting.pop_back();
				}
				else ++I;
			}
			std::sort(Due.begin(), Due.end(), [](const FBowPlunge& A, const FBowPlunge& B) { return A.Release < B.Release; });
			return Due;
		}
		int Num() const { return int(Waiting.size()); }

	private:
		std::vector<FBowPlunge> Waiting;
		double LastTime = -1e9;
	};
}

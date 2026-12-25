// Deck wash and runoff (docs/deck-runoff/, Christmas V1 boat-water pass, Bean Dec 17 2026: "deck wash and runoff"). Plain
// numbers for ASailboatPawn::UpdateBoatWetness and UpdateDrips, held by SailingSim.Visual.DeckRunoff:
//  - slam wash: a hard slam with the bow buried throws a short sheet over the foredeck (MPC_Boat Wash, over the bow), not
//    only solid green water over the sheer; light hits wet the deck without a sheet;
//  - drain: water aboard runs off faster with heel (to leeward, over the low rail) and slower on a level deck;
//  - the low side: as it drains, what is left gathers on the lee side (WashSide eases toward the heel's low rail);
//  - runoff: while a sheet drains it pours off the lee rail and out of the cockpit's transom (drops a second by the water
//    aboard, independent of speed, unlike the rain's slow drips).
// Visual only. Off with sailing.DeckRunoff 0 or -SailingClassicDeckRunoff (then the green water's wash, as before).

#pragma once

namespace SailingDeckRunoff
{
	namespace Math
	{
		inline float Clamp01(float X) { return X < 0.f ? 0.f : (X > 1.f ? 1.f : X); }
		inline float Smooth(float A, float B, float X)
		{
			const float T = Clamp01((X - A) / (B - A));
			return T * T * (3.f - 2.f * T);
		}
	}

	/** The foredeck sheet a slam throws aboard (0..1 of Wash): none below 1.4 m/s of closing, half a sheet by 2.6 m/s; only
	 *  with the stem at or under the sea (BowUnderM >= 0) and way on (2 m/s and up: hove-to she rises to them). */
	inline float SlamWash(float Closing, float BowUnderM, float SpeedMs)
	{
		if (BowUnderM < 0.f) return 0.f;
		return 0.5f * Math::Smooth(1.4f, 2.6f, Closing) * Math::Smooth(1.5f, 2.5f, SpeedMs);
	}

	/** Seconds for a full sheet to drain: BaseSeconds level (the gale's longer drain passed in), halved by 20 degrees of heel. */
	inline float DrainSeconds(float BaseSeconds, float HeelRad)
	{
		const float H = HeelRad < 0.f ? -HeelRad : HeelRad;
		return BaseSeconds * (1.f - 0.5f * Math::Smooth(0.f, 0.35f, H));
	}

	/** The low rail's side (-1 port, +1 starboard) for a heel (positive heel = starboard side up: the port rail is low). */
	inline float LowSide(float HeelRad) { return HeelRad > 0.f ? -1.f : 1.f; }

	/** WashSide after Dt: eases toward the low rail at a rate set by the heel (half a second at 15 degrees; none level). */
	inline float DrainSide(float Side, float HeelRad, float Dt)
	{
		const float H = HeelRad < 0.f ? -HeelRad : HeelRad;
		const float K = Math::Clamp01(Dt * 2.f * Math::Smooth(0.03f, 0.26f, H));
		return Side + (LowSide(HeelRad) * Math::Smooth(0.03f, 0.26f, H) - Side) * K;
	}

	/** Runoff drops a second while water drains off her: up to 90 for a full sheet, none under a twentieth. */
	inline float RunoffRate(float Wash) { return 90.f * Math::Smooth(0.05f, 0.6f, Wash); }

	/** The share of the runoff over the lee rail (the rest leaves by the transom): more the more she heels. */
	inline float RailShare(float HeelRad)
	{
		const float H = HeelRad < 0.f ? -HeelRad : HeelRad;
		return 0.3f + 0.6f * Math::Smooth(0.03f, 0.3f, H);
	}
}

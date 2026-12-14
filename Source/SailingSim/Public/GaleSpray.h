#pragma once

#include "CoreMinimal.h"

/**
 * Ocean gale extras (docs/gale-spray/; storm visuals plan items O1 and O8, batch 6 of the Dec 18 2026 release): what a gale at
 * sea does that the spray, the deck and the sails did not show yet.
 *
 *  - O1 smoking sea: from about 30 kn the wind takes the tops off the crests out to a few hundred metres, so the sea seems
 *    to smoke downwind. Low streamers of spume torn off breaking crests 30 to 250 m from the camera (the near crests'
 *    spray stays as it was, with the spindrift reaching down to 30 kn), each a few metres long and growing with its
 *    distance so the far ones still read, held to their own share of the spray pool.
 *  - O1 slam bursts: a hard slam in a gale (closing past about 1.4 m/s) throws a plume taller than the boat, and the mist
 *    it leaves hangs for several seconds as it drifts downwind.
 *  - O1 and O8 driving spray: fine drops torn off the crests just upwind of the player's boat fly flat across her, past the
 *    camera (its lens takes them) and onto her deck, where they ring the wet deck as rain does.
 *  - O8 the boat in the storm: green water comes aboard thicker and lies on the deck longer; slack sails flog harder
 *    above a fresh breeze (the cloth's flog was capped at 24 kn of apparent wind).
 *
 * Everything here is keyed on the air's mean wind over open-sea worlds only (as the spray haze, SprayHaze.h), so the lake
 * and its storm gate are untouched; below about 29 kn nothing changes anywhere. The GPU spray part of O1 (a Niagara system
 * for many more drops) is the Jan 15 update's. Starting numbers, to be tuned against stills; not measured.
 * -SailingClassicGaleSpray (or the console's sailing.GaleSpray 0) keeps the spray, deck and sails as they were.
 *
 * Plain functions (no world), for SailingSim.Visual.GaleExtras.
 */
namespace SailingGaleSpray
{
	/** Whether the extras run (sailing.GaleSpray, default 1, and no -SailingClassicGaleSpray). GaleSpray.cpp. */
	SAILINGSIM_API bool On();
	/** The smoking sea on Medium (which draws no other spray): the spray pool's size there, 150 by default (300 until
	 * Dec 8: drawn in view only, 300 cost 0.29 ms on the Medium gale view; 0 turns it off). sailing.MediumSpray or -SailingMediumSpray=<n> (quads, at most 1200). On Medium the spray update runs the smoke
	 * streamers only, with the whole of that pool, and only while the sea smokes or streamers are alive. */
	SAILINGSIM_API int32 MediumSprayCap();
	/** The streamers' share of the pool on High and Ultra: SmokePoolShare, or -SailingSmokeShare=<0..1> for the judge clips. */
	SAILINGSIM_API float SmokeShare();

	/** How much the sea smokes (0..1) at the air's mean wind (kn) on the open sea: nothing below 29 kn, 0.74 at the Ocean gale
	 *  card's 35 kn, all of it from 38 kn (Beaufort 8 to 9: "spray blown in dense streaks", "spray may affect visibility"). */
	inline float SmokeFor(double AirKnots, bool bOpenSea)
	{
		if (!bOpenSea || !(AirKnots > 0.0)) return 0.f;
		return FMath::SmoothStep(29.f, 38.f, float(AirKnots));
	}

	/** The smoking sea's band (m from the camera). It was 30-250 m: out there a gale sea is mostly foam and the streamers
	 *  vanished into it (the Mac, Dec 8: ~360 alive, none seen); in storm footage what reads is the crest torn off within
	 *  some tens of metres, crossing the dark back of the next wave. */
	inline constexpr float SmokeNearM = 10.f;
	inline constexpr float SmokeFarM = 80.f;
	/** A streamer rides the sea: its root kSmokeHoverM over the wave under it, rising at its Lift to kSmokeRiseMaxM at most
	 *  (the Mac, Dec 8: left at their birth height, the next crest passed over most of them, up to 1.5 m under the water). */
	inline constexpr float kSmokeHoverM = 0.15f;
	inline constexpr float kSmokeRiseMaxM = 0.6f;
	inline float SmokeRootAbove(float Lift, float Age) { return kSmokeHoverM + FMath::Clamp(Lift * Age, 0.f, kSmokeRiseMaxM); }
	/** Streamers passing close to the lens fade out (one edge-on a few metres off read as a bright shard): none within 5 m
	 *  of the camera, full from 15 m (nearest point of the streak). */
	inline float SmokeNearFade(float NearestM) { return FMath::SmoothStep(5.f, 15.f, NearestM); }
	/** Streamers are tried in the camera's view and a margin either side (half-angle, degrees, from its horizontal field of
	 *  view): the Mac, Dec 8: tried all round, all but a handful of the ~360 alive were outside a chase frame. They live 2.5
	 *  to 4.5 s, so a camera turning at a normal pace keeps finding them. */
	inline float SmokeConeHalfDeg(float FovDeg)
	{
		return FMath::Clamp(0.5f * (FovDeg > 1.f ? FovDeg : 90.f) + 25.f, 30.f, 180.f);
	}
	/** Crests tried for streamers each frame at full smoke (the near spray tries up to 96 within 60 m). */
	inline constexpr int32 SmokeSamples = 48;
	/** The share of the spray pool the streamers may hold at once (the bow crash keeps 45%, the near crests the rest). 0.15
	 *  since they are tried only in view (SmokeConeHalfDeg): at 0.3 the Mac measured +0.75 ms on the gale's High view
	 *  (Dec 8, b8d577341), all of it streamers drawn in view; half as many keeps about 1.5 times the density seen before. */
	inline constexpr float SmokePoolShare = 0.15f;

	/** One streamer torn off a crest R metres from the camera: its size (m, the spume quad's spread: half of it is its width,
	 *  and its length runs on along its motion), life (s), the share of the wind it is carried at, and its lift (m/s). */
	struct FStreamer { float Size = 0.f, Life = 0.f, Carry = 0.f, Lift = 0.f; };
	/** U1..U4 uniform 0..1 (the caller's seeded draws). Far streamers are bigger (fewer pixels each), never fewer. */
	inline FStreamer StreamerFor(float R, float U1, float U2, float U3, float U4)
	{
		FStreamer S;
		const float Grow = FMath::Clamp(R / 60.f, 1.f, 3.5f);
		S.Size = FMath::Lerp(1.5f, 3.f, FMath::Clamp(U1, 0.f, 1.f)) * Grow;
		S.Life = FMath::Lerp(2.5f, 4.5f, FMath::Clamp(U2, 0.f, 1.f));
		S.Carry = FMath::Lerp(0.65f, 0.9f, FMath::Clamp(U3, 0.f, 1.f));
		S.Lift = FMath::Lerp(0.15f, 0.6f, FMath::Clamp(U4, 0.f, 1.f));
		return S;
	}
	/**
	 * How a streamer is drawn (docs/gale-spray/, Dec 6 fix): a long soft streak lying along the wind, turned about that line
	 * to face the camera as far as it can (an axial billboard), so it keeps its length seen from behind or across; drawn as
	 * the old camera-facing spume quad it was a round puff (the Mac's Medium eye check: faint smudges, no streaks). Length
	 * 3 to 6 times its size as it is carried, width a third of it growing to two thirds; in fast (12% of its life), held,
	 * then gone over its last 45%. Alpha is the peak opacity: kSmokeAlpha at full smoke, half of it where the smoke starts
	 * (-SailingSmokeAlpha scales it). M_Spray's mist covers only 0.131 of its quad per unit opacity (SprayInkPerAlpha), so
	 * 0.16 was about 2% cover: the streamers spawned but could not be picked out (the Mac, Dec 8). 0.5 is about 6.5%.
	 */
	inline constexpr float kSmokeAlpha = 0.8f;
	/** M_Spray's grain for a streamer: 0.6 is the torn sheet's look, strands along the quad's length broken where torn (the
	 *  Mac, Dec 8: with grain 0, M_Spray's smooth mist, they read as a faint veil, not streaks along the wind). */
	inline constexpr float kSmokeGrain = 0.6f;
	struct FSmokeQuad { float Length = 0.f, Width = 0.f, Alpha = 0.f; };
	inline FSmokeQuad SmokeQuadFor(float Size, float LifeFrac, float Smoke = 1.f)
	{
		const float L = FMath::Clamp(LifeFrac, 0.f, 1.f);
		FSmokeQuad Q;
		Q.Length = Size * (3.f + 3.f * L);
		Q.Width = Size * (0.33f + 0.33f * L);
		Q.Alpha = kSmokeAlpha * (0.5f + 0.5f * FMath::Clamp(Smoke, 0.f, 1.f)) * FMath::SmoothStep(0.f, 0.12f, L) * (1.f - FMath::SmoothStep(0.55f, 1.f, L));
		return Q;
	}
	/** A unit vector square to the unit vector A, along Hint with its A part taken out. When less than MinSq of Hint is left
	 *  (it runs along A, or is zero), Fallback's square part stands in, and when that fails too, any axis square to A. Used to
	 *  build the spray quads' rotations: FQuat(FMatrix) wants three unit, mutually square axes. Outside Shipping it checks the
	 *  axes are unit length (Quat.h's ensure) and falls back to no rotation; in Shipping it doesn't check and a skewed basis
	 *  gives a skewed quad. (Dec 11: a streamer seen end-on, its normal set to straight up without taking out the streak's
	 *  tilt, fired that ensure 42 min into the PC's Gulf hurricane soak.) */
	inline FVector SquareTo(const FVector& A, const FVector& Hint, const FVector& Fallback, double MinSq = UE_SMALL_NUMBER)
	{
		FVector V = Hint - FVector::DotProduct(Hint, A) * A;
		if (V.SizeSquared() > MinSq && !V.ContainsNaN()) return V.GetUnsafeNormal();
		V = Fallback - FVector::DotProduct(Fallback, A) * A;
		if (V.SizeSquared() > UE_SMALL_NUMBER && !V.ContainsNaN()) return V.GetUnsafeNormal();
		FVector B, C;
		A.FindBestAxisVectors(B, C);
		return B;
	}
	/** The rotation of a quad whose X axis runs along X and whose Z faces along Z (both unit and square to each other, as
	 *  SquareTo makes them); Y = Z x X. No rotation when either holds a NaN (the quad is then wrong, but no ensure). */
	inline FQuat BasisQuat(const FVector& X, const FVector& Z)
	{
		if (X.ContainsNaN() || Z.ContainsNaN()) return FQuat::Identity;
		const FVector Y = FVector::CrossProduct(Z, X).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector);
		return FMatrix(X, Y, Z, FVector::ZeroVector).ToQuat();
	}
	/** Where to try a crest: R from the camera, uniform over the band's area (U uniform 0..1). */
	inline float SmokeRadius(float U, float NearM = SmokeNearM)
	{
		return FMath::Sqrt(FMath::Lerp(NearM * NearM, SmokeFarM * SmokeFarM, FMath::Clamp(U, 0.f, 1.f)));
	}
	/** High's band starts farther out (Dec 8 ledger: +0.53 ms on the gale's High view, all fill; a streamer at 10 m covers
	 *  about four times the pixels of one at 20 m). Medium and Ultra keep SmokeNearM. */
	inline constexpr float SmokeNearMHigh = 20.f;
	/** The near crests' spindrift share with the smoking sea on: it starts with the smoke (30 kn), not at 33. */
	inline float NearSpindrift(float Spindrift, float Smoke) { return FMath::Max(Spindrift, 0.6f * Smoke); }

	/**
	 * The top a drop thrown straight up at V0 (m/s) reaches against gravity and the spray's drag toward still air (k = 1.2 /s,
	 * AWaterSurface::UpdateSpray's for drops): dv/dt = -g - k v, so h = V0 / k - g / k^2 ln(1 + k V0 / g).
	 */
	inline constexpr float DropDrag = 1.2f;
	inline float DropTop(float V0)
	{
		const float G = 9.81f, K = DropDrag;
		if (!(V0 > 0.f)) return 0.f;
		return V0 / K - G / (K * K) * FMath::Loge(1.f + K * V0 / G);
	}
	/** The launch speed (m/s) that reaches Height (m) in DropTop's air: bisection, to a centimetre. */
	inline float LaunchFor(float Height)
	{
		if (!(Height > 0.f)) return 0.f;
		float Lo = 0.f, Hi = 60.f;
		for (int32 I = 0; I < 40; ++I)
		{
			const float Mid = 0.5f * (Lo + Hi);
			(DropTop(Mid) < Height ? Lo : Hi) = Mid;
		}
		return 0.5f * (Lo + Hi);
	}

	/**
	 * A slam burst in a gale (reference footage: a keelboat driving into a big head sea throws white water over her
	 * spreaders, and the mist off it blows down the deck for seconds). Strength 0..1 = the smoke x how hard the bow hit,
	 * 1.4 to 2.4 m/s of closing. The plume's top is 2 m over the sea at a light one and 4 m at a hard one, times sqrt of the
	 * hull's size (a J/22 is 1), held under 5 m x sqrt(size): taller than her freeboard and cabin, under a J/22's spreaders.
	 * Counts are at the High pool's size (the caller scales by its density); the mist lives 4 to 7 s.
	 */
	struct FSlamPlume
	{
		float Strength = 0.f;
		float TopM = 0.f;       // m over the sea
		float UpMs = 0.f;       // m/s, LaunchFor(TopM)
		int32 Sheets = 0, Drops = 0, Mists = 0;
		float MistLifeLo = 4.f, MistLifeHi = 7.f;
		float MistSize = 0.f;   // m
	};
	inline constexpr float PlumeClosingLo = 1.4f;
	inline constexpr float PlumeClosingHi = 2.4f;
	/** One plume a hull at most this often (s): a buried bow fires several stations in a row. */
	inline constexpr float PlumeRestSeconds = 0.6f;
	inline FSlamPlume PlumeFor(float Closing, float Smoke, float HullScale)
	{
		FSlamPlume P;
		const float Hit = (Closing - PlumeClosingLo) / (PlumeClosingHi - PlumeClosingLo);
		if (!(Smoke > 0.f) || !(Hit > 0.f)) return P;
		P.Strength = FMath::Clamp(Smoke, 0.f, 1.f) * FMath::Clamp(Hit, 0.f, 1.f);
		const float Root = FMath::Sqrt(FMath::Clamp(HullScale, 0.5f, 1.5f));
		P.TopM = FMath::Min((2.f + 2.f * P.Strength) * Root, 5.f * Root);
		P.UpMs = LaunchFor(P.TopM);
		P.Sheets = FMath::RoundToInt32(3.f + 5.f * P.Strength);
		P.Drops = FMath::RoundToInt32(16.f + 32.f * P.Strength);
		P.Mists = FMath::RoundToInt32(1.f + 3.f * P.Strength);
		P.MistSize = (1.2f + 1.0f * P.Strength) * Root;
		return P;
	}

	/**
	 * Driving spray over the player's boat: fine drops a second (at the High pool's size) torn off the crests within about
	 * 15 m upwind of her and carried flat across her at most of the wind's speed. 0 without smoke; 150 a second in full.
	 */
	inline float DrivingRate(float Smoke) { return 150.f * FMath::Clamp(Smoke, 0.f, 1.f); }
	/** Where they start: this far upwind of the boat (m), this far either side, this high over the sea. */
	inline constexpr float DriveUpwindLo = 4.f, DriveUpwindHi = 15.f, DriveAcross = 6.f, DriveLiftLo = 0.3f, DriveLiftHi = 1.4f;

	/** The deck's rain rings from spray landing on her (0..1, MPC_Boat Rain's scale): drops a second hitting the deck.
	 *  Steady rain's 1 is about 40 hits a second in this sense; never more than the rain's full value. */
	inline float DeckRainFor(float HitsPerSecond)
	{
		if (!(HitsPerSecond > 0.f)) return 0.f;
		return 1.f - FMath::Exp(-HitsPerSecond / 40.f);
	}

	/** Green water in a gale: how many more sheets come over the rail (x), how much bigger, how much longer the deck stays
	 *  awash (the Wash film drains over 1.8 s x this). */
	struct FGreenStorm { float Count = 1.f, Size = 1.f, Drain = 1.f; };
	inline FGreenStorm GreenFor(float Smoke)
	{
		const float S = FMath::Clamp(Smoke, 0.f, 1.f);
		return { 1.f + 1.5f * S, 1.f + 0.4f * S, 1.f + 0.8f * S };
	}

	/**
	 * O8 flogging: a slack panel's flog (SailCloth.cpp) was its amplitude times clamp(apparent / 15 kn, 0.2, 1.6) at 4 Hz:
	 * capped from 24 kn. A sail's flog grows with the dynamic pressure and its frequency with the wind over the panel's
	 * size (a flag's Strouhal-like scaling). Up to 24 kn as before; then the amplitude grows to 2.4 at 44 kn. The beat stays
	 * 4 Hz: the flog is a push per substep, so the cloth's travel falls with the beat (about as Hz^1.5) and a faster beat made
	 * the 40 kn flog move 13% less, not more (PC, Dec 5: GaleExtras.Cloth). Hz stays in FFlog for a later compensated beat.
	 */
	struct FFlog { float Amp = 1.f, Hz = 4.f; };
	inline FFlog FlogFor(float ApparentKnots, bool bGale)
	{
		FFlog F;
		F.Amp = FMath::Clamp(ApparentKnots / 15.f, 0.2f, 1.6f);
		if (!bGale || !(ApparentKnots > 24.f)) return F;
		F.Amp = FMath::Min(1.6f + (ApparentKnots - 24.f) * 0.04f, 2.4f);
		return F;
	}
}

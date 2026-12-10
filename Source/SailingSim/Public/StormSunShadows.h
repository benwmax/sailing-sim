#pragma once

#include "CoreMinimal.h"

/**
 * No sun shadows under a closed storm deck (docs/storm-sun-shadows/, storm plan extra, Dec 10 2026).
 *
 * The sun light keeps an intensity floor of 0.35 for the storm sky's sake, and ASailingEnvironment::UpdateSun takes the
 * direct light off the scene with the light's diffuse scale (Direct = CloudShade / Intensity). That scale moves in steps
 * of 0.04 (each change rebuilds the light and its shadow cache), so under a closed deck, where Direct is 0, it rested one
 * step above it: the Mac read 0.04 on the gate's storm view (weather time 200). The light kept casting full shadows, and
 * the boat laid a hard, near-black shadow of its sails and hull on the water in a downpour, which no real storm deck
 * casts; the sun's shadows there cost about 3 ms on High.
 *
 * Two parts, both plain logic so SailingSim.Visual.StormSunShadows can hold them:
 *  1. NextDiffuse: the applied scale reaches exactly 0 when the wanted Direct is under SnapZeroBelow, the way it already
 *     snaps to exactly 1 in sunshine.
 *  2. FRule: the sun's shadows go off once the applied scale has been exactly 0 for OffAfterSeconds, and at least
 *     MinOnSeconds after they last came on (so a ragged shelf edge crossing the sun cannot flicker them); at once when a
 *     session starts, or the weather time jumps, under the deck (bFresh: UpdateSun seeds the sun's smoothed visibility
 *     from the cloud map's first sample instead of fading it down from full sun over ~4 s). They come back
 *     the moment the wanted Direct passes OnAbove, with the applied scale held at 0 for that frame: the shadows exist
 *     before any sunlight shows. Coming back is never delayed, so light never lands without its shadows.
 *
 * The rule follows the light, not the weather's name: Direct is the cloud map's transmittance toward the sun, so it rises
 * the moment the deck breaks or a low sun shines in under the shelf. The clock is the sim clock (deterministic with
 * -SailingWeatherTime=, held in photo mode).
 *
 * 3. ShadowAmountFor / NextShadowAmount / SourceAngleFor: a fade weight follows Direct (full from ShadowFullAt) and
 *    drives the light's ShadowAmount and its source angle (wider, softer as the light goes), so the switch should not
 *    be seen. The Mac found ShadowAmount alone does not lighten the water's shadow (p930b); the source angle is the
 *    second lever, under test.
 *
 * -SailingClassicSunShadows (or -SailingStormSunShadows=0) keeps today's behaviour; -SailingStormSunShadows=1 snaps the
 * scale to 0 but leaves the shadows on (to see whether the water's shadow follows the diffuse scale); 2 is the default.
 */
namespace SailingSunShadows
{
	/** The applied diffuse scale's step (each change rebuilds the light: Perf 2 in UpdateSun). */
	inline constexpr float Step = 0.04f;
	/** A wanted Direct under this snaps the applied scale to exactly 0. */
	inline constexpr float SnapZeroBelow = 0.01f;
	/** Shadows come back as soon as the wanted Direct passes this. Above SnapZeroBelow, under one Step: the shadows are
	 *  back before the applied scale moves off 0. */
	inline constexpr float OnAbove = 0.02f;
	/** The applied scale must have been exactly 0 this long (s, sim clock) before the shadows go. */
	inline constexpr double OffAfterSeconds = 3.0;
	/** Shadows stay on at least this long (s) after they came back, so a shelf's ragged edge cannot flicker them. */
	inline constexpr double MinOnSeconds = 5.0;

	/** A jump in weather time larger than this (s) between frames seeds the sun's smoothed visibility afresh. */
	inline constexpr double ReseedAfterJumpSeconds = 2.0;

	/** The shadows' strength (UDirectionalLightComponent::ShadowAmount) follows the wanted Direct up to this, then is
	 *  full. The Mac's clips of 495bb6f58 showed the water's shadow does not follow the diffuse scale, so without a fade
	 *  it vanished at once at OFF and came back at full darkness about 2 s after ON, under a storm-dark sky. With the fade
	 *  it thins to nothing before OFF and grows with the light after ON. -SailingNoSunShadowFade compares. */
	inline constexpr float ShadowFullAt = 0.3f;
	/** ShadowAmount's step (each change rebuilds the light, like the diffuse scale's 0.04). */
	inline constexpr float ShadowStep = 0.05f;

	/** The sun's source angle (deg) at no direct light: a wide, overcast-soft source, so the shadow blurs out as the
	 *  light goes instead of staying sharp to the switch. */
	inline constexpr float SoftSourceAngleDeg = 20.f;

	/** The source angle for a fade weight (0 none .. 1 full light): the light's own angle at 1, SoftSourceAngleDeg at 0. */
	inline float SourceAngleFor(float Weight, float BaseAngleDeg)
	{
		// Exact endpoints, so full sun keeps the light's own angle bit for bit (no rebuild in sunshine).
		const float Soft = FMath::Max(SoftSourceAngleDeg, BaseAngleDeg);
		if (Weight >= 1.f) return BaseAngleDeg;
		if (Weight <= 0.f) return Soft;
		return FMath::Lerp(Soft, BaseAngleDeg, Weight);
	}

	/** The wanted shadow strength (the fade weight) for a wanted Direct. */
	inline float ShadowAmountFor(float Want)
	{
		return FMath::Clamp(Want / ShadowFullAt, 0.f, 1.f);
	}

	/** The applied shadow strength from the current one: steps of ShadowStep, snapping to exactly 0 and 1. Returns true and
	 *  sets Out when the light should change. */
	inline bool NextShadowAmount(float Current, float Want, float& Out)
	{
		Want = FMath::Clamp(Want, 0.f, 1.f);
		if ((Want <= 0.f && Current != 0.f) || (Want >= 1.f && Current != 1.f) || FMath::Abs(Current - Want) > ShadowStep)
		{
			Out = Want;
			return true;
		}
		return false;
	}

	/** Mode from the command line: 0 classic (today), 1 snap only (shadows always on), 2 snap and rule (default). */
	enum class EMode : uint8 { Classic = 0, SnapOnly = 1, Full = 2 };

	/**
	 * The applied diffuse scale for a wanted Direct, from the current one. Returns true and sets Out when the light should
	 * change. Classic (bSnapZero false) is UpdateSun's old rule exactly.
	 */
	inline bool NextDiffuse(float Current, float Want, bool bSnapZero, float& Out)
	{
		Want = FMath::Clamp(Want, 0.f, 1.f);
		if (bSnapZero && Want < SnapZeroBelow)
		{
			if (Current != 0.f) { Out = 0.f; return true; }
			return false;
		}
		if (FMath::Abs(Current - Want) > Step || (Want >= 1.f && Current < 1.f))
		{
			Out = Want;
			return true;
		}
		return false;
	}

	enum class EChange : uint8 { None, TurnedOff, TurnedOn };

	/** Whether the sun may cast shadows, by the applied diffuse scale and the wanted Direct. */
	struct FRule
	{
		bool bOn = true;
		double ZeroSince = -1.0;     // sim time the applied scale was first seen at exactly 0 (-1: not at 0)
		double LastChange = -1e9;    // sim time of the last change

		void Reset() { *this = FRule(); }

		/** Steps the rule at Now with the scale applied so far and this frame's wanted Direct. On TurnedOn the caller
		 *  keeps the applied scale at 0 this frame. bFresh: Want was just seeded from the cloud map (the session's first
		 *  sample, or after a weather-time jump), not smoothed toward it; with nothing wanted the shadows go at once (the
		 *  caller snaps the scale to 0 the same frame), so a session that starts under the deck never draws them. */
		EChange Update(double Now, float Applied, float Want, bool bFresh = false)
		{
			// A clock that went back (a restart, a bench list's next view) starts the timers again, shadows as they are.
			if (Now < LastChange || (ZeroSince >= 0.0 && Now < ZeroSince))
			{
				LastChange = -1e9;
				ZeroSince = -1.0;
			}
			if (bFresh && bOn && Want < SnapZeroBelow)
			{
				bOn = false;
				LastChange = Now;
				ZeroSince = -1.0;
				return EChange::TurnedOff;
			}
			if (!bOn)
			{
				if (Want > OnAbove)
				{
					bOn = true;
					LastChange = Now;
					ZeroSince = -1.0;
					return EChange::TurnedOn;
				}
				return EChange::None;
			}
			if (Applied != 0.f || Want > OnAbove)
			{
				ZeroSince = -1.0;
				return EChange::None;
			}
			if (ZeroSince < 0.0) ZeroSince = Now;
			if (Now - ZeroSince >= OffAfterSeconds && Now - LastChange >= MinOnSeconds)
			{
				bOn = false;
				LastChange = Now;
				return EChange::TurnedOff;
			}
			return EChange::None;
		}
	};
}

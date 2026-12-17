// Copyright Ben Maxwell. All rights reserved.
#pragma once

#include <cmath>

namespace Sailing
{
	/**
	 * When the crew hoists after casting off from a slip where the sails were stowed (docs/leave-the-dock-hoist/).
	 * Hoisted with the lines (the old rule), a following wind pinned the J/22 on the pier ahead of her home slip: her sails
	 * drive 290-340 N at 10 kn, her outboard backs with 248 N. Now she motors clear with the sails furled and the crew
	 * hoists once she is clear of where she cast off, or at once with her bow near the wind (the lesson's advice: hoist
	 * head to wind, use the outboard). Plain so the tests run the game's own rule.
	 */
	struct FHoistAfterCastOff
	{
		static constexpr double BowToWindDeg = 60.0;   // within this of the wind the sails luff: no drive to pin her
		static constexpr double ClearMeters = 20.0;    // swept 7-30 m (Dec 17): 15 left 13 kn at TWA +140 on a pile, 20 and 30 clean in all nine winds

		bool bPending = false;
		double X = 0.0, Y = 0.0;   // where she cast off (map m)

		void CastOff(double InX, double InY) { bPending = true; X = InX; Y = InY; }
		void Cancel() { bPending = false; }

		/** True on the step the crew hoists. ClearM: how far from the cast-off point; TwaRad: the true wind angle. */
		bool Update(double PosX, double PosY, double TwaRad, double ClearM)
		{
			if (!bPending) return false;
			const double Off = std::hypot(PosX - X, PosY - Y);
			if (Off < ClearM && std::fabs(TwaRad) > BowToWindDeg * 0.017453292519943295) return false;
			bPending = false;
			return true;
		}
	};
}

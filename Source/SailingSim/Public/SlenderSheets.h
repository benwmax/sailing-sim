// Slender-hull sheets (docs/bow-split/, Christmas V1 boat-water pass 2; the Hobie's pale ribbons in bench xcap1/xiso1). The
// bow wave's "speed wall" and the slam wings' sheets were sized for a keelboat: a wall that grows with the Froude number on
// her waterline, sheets that stay whole to deck height. A light catamaran's hulls are slender (length about eight times
// the beam): they part the water with a thin, low sheet that tears at once into drops and mist, and at 12 kn and more her
// Froude number put the keelboat's wall at full height beside each hull, as tall pale standing ribbons in chop.
// Per hull, by its slenderness (length over beam) and the closing speed, these numbers shape the sheets AWaterSurface::
// UpdateSpray throws: a lower, shorter wall; smaller, shorter-lived sheets; and a share of them thrown as drops and a puff
// of mist instead. A keelboat's hull (length under 4.5 beams: the J/22's is 2.8) is untouched. Visual only; off with
// sailing.SlenderSheets 0 or -SailingClassicSlenderSheets.

#pragma once

namespace SailingSlenderSheets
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

	/** How slender a hull is, 0 (a keelboat's beamy hull, length under 4.5 beams) to 1 (a cat's, 8 beams and more). */
	inline float Slender(double LengthM, double HalfBeamM)
	{
		const double Beam = 2.0 * (HalfBeamM > 0.01 ? HalfBeamM : 0.01);
		return Math::Smooth(4.5f, 8.f, float(LengthM / Beam));
	}

	struct FSheetShape
	{
		float Wall = 1.f;    // x the speed wall (its share, height and size)
		float Life = 1.f;    // x a sheet's life
		float Size = 1.f;    // x a sheet's size
		float Up = 1.f;      // x a sheet's rise
		float Break = 0.f;   // the share of sheets thrown as drops and a puff of mist instead
	};

	/** The shape for a hull of slenderness K (Slender) at Speed (m/s through the water) or Closing (m/s, a slam's): the
	 *  faster or harder, the more of it tears into drops at once. K = 0 is the keelboat's sheet, unchanged. */
	inline FSheetShape ShapeFor(float K, float SpeedOrClosing)
	{
		FSheetShape S;
		const float Fast = Math::Smooth(1.5f, 5.f, SpeedOrClosing);
		S.Wall = 1.f - 0.8f * K;
		S.Life = 1.f - 0.55f * K;
		S.Size = 1.f - 0.35f * K;
		S.Up = 1.f - 0.4f * K;
		S.Break = K * (0.35f + 0.35f * Fast);
		return S;
	}
}

#pragma once

#include "Hurricane.h"
#include <cmath>

namespace SailingSound
{
	// Game thread. Sample the actual spirals and ring in the same time frame
	// as the wind, including when a crossing is started partway through a sail.
	struct FHurricaneLevels
	{
		float Band = 0.f;
		float Wall = 0.f;
		bool bEye = false;

		static FHurricaneLevels At(const Sailing::FHurricane& H, double X, double Y, double T)
		{
			if (!H.bActive || H.RmaxM <= 0.) return {};
			double Cx, Cy;
			H.CentreAt(T, Cx, Cy);
			const double R = std::hypot(X - Cx, Y - Cy) / H.RmaxM;
			// Fade the inner edge to silence at the HUD's eye boundary.
			const double Edge = (R - (H.kEyeR + 0.1)) / 0.2;
			if (Edge <= 0.) return {0.f, 0.f, true};
			const double Fade = Edge >= 1. ? 1. : Edge * Edge * (3. - 2. * Edge);
			const double Wall = Fade * H.EyewallPresence(X, Y, T);
			return {float(H.BandPresence(X, Y, T)), Wall > 1.e-5 ? float(Wall) : 0.f};
		}
	};

	enum class ERoarCue : uint8_t { None, Band, Wall, Lull };

	// Announce an arrival once. Require a clear gap before another cell
	// can trigger the same caption, even when riding along its edge.
	struct FRoarCaptions
	{
		bool bBand = false;
		bool bWall = false;
		bool bCrossedWall = false;

		ERoarCue Update(FHurricaneLevels L)
		{
			if (L.bEye)
			{
				const bool Heard = bCrossedWall;
				bCrossedWall = bWall = bBand = false;
				return Heard ? ERoarCue::Lull : ERoarCue::None;
			}
			if (L.Wall < 0.15f) bWall = false;
			if (L.Band < 0.12f) bBand = false;
			if (!bWall && L.Wall >= 0.5f) { bCrossedWall = bWall = true; return ERoarCue::Wall; }
			if (!bBand && L.Band >= 0.3f)
			{
				bCrossedWall = false;
				bBand = true;
				return ERoarCue::Band;
			}
			return ERoarCue::None;
		}
	};

	// Audio thread, 48 kHz like USailingSynthWave. Independent noise keeps
	// the timing of hull slaps and rain drops unchanged. Two differences of
	// low passes leave space below the roar for thunder and above it for rain.
	struct FHurricaneRoar
	{
		uint32_t Seed = 0xc5379b1du;
		float Bass = 0.f, Body = 0.f, Middle = 0.f, Spray = 0.f;
		float Band = 0.f, Wall = 0.f;

		bool Active(float BandTarget, float WallTarget) const
		{
			return BandTarget > 0.f || WallTarget > 0.f || Band > 1.e-5f || Wall > 1.e-5f;
		}

		float Sample(float BandTarget, float WallTarget)
		{
			// About 180 ms for rain bands and 300 ms for the deeper wall.
			Band += (BandTarget - Band) / 8640.f;
			Wall += (WallTarget - Wall) / 14400.f;
			Seed = 1664525u * Seed + 1013904223u;
			const float White = float(Seed >> 8) / 8388608.f - 1.f;
			Bass += 0.012f * (White - Bass);
			Body += 0.052f * (White - Body);
			Middle += 0.095f * (White - Middle);
			Spray += 0.27f * (White - Spray);
			return (Body - Bass) * (0.17f * Band + 0.52f * Wall)
				+ (Spray - Middle) * (0.13f * Band + 0.09f * Wall);
		}
	};
}

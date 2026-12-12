#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace Sailing
{
	/**
	 * Wet world (docs/wet-world/, storm plan item 4): how wet the land is, as three numbers the land materials read from
	 * MPC_World.Wetness. Plain and header-only so SailingSim.Visual.WetWorld holds exactly what the game uploads, and
	 * Tools/envloop/wet-world/check_wet_world.py reads the constants below to keep the shader text in step.
	 *
	 *  - Sheen: the film of water on everything while it rains. Comes in within seconds and runs off within a minute or
	 *    two of the rain stopping: the glossy look.
	 *  - Wet:   the ground soaked dark. Comes in over a minute or so of rain and dries over several minutes after it.
	 *  - Soak:  puddles on flat ground. Only in steady rain once the ground is wet, and the last thing to dry.
	 *
	 * Game time, not real time: real ground can take hours to dry. A session is short, so the rates are compressed so a
	 * player sees the land go dark when a shower arrives and dry out after it passes, the way the shore wash's band dries
	 * in 12 s (Bean's number, Dec 3) rather than at nature's pace. Drying is faster in wind and in daylight.
	 */
	struct FGroundWetness
	{
		// Time constants (seconds) at full rain (Rain 1) or, for drying, in still air at night.
		static constexpr double SheenWetSeconds = 12.0;
		static constexpr double SheenDrySeconds = 50.0;
		static constexpr double WetWetSeconds = 45.0;
		static constexpr double WetDrySeconds = 420.0;
		static constexpr double SoakWetSeconds = 150.0;
		static constexpr double SoakDrySeconds = 900.0;
		/** Rain under this is a drizzle that wets but never pools. */
		static constexpr double PuddleRain = 0.25;
		/** Wind speeds up drying by this share per m/s (a gale dries about three times as fast as still air). */
		static constexpr double WindDryPerMs = 0.1;
		/** Full daylight dries this many times as fast as night. */
		static constexpr double SunDryFactor = 2.0;

		double Sheen = 0.0;
		double Wet = 0.0;
		double Soak = 0.0;
		bool bSettled = false;

		/** How strongly rain of this amount wets, 0..1: light rain wets slowly, a downpour at once. */
		static double RainDrive(double Rain)
		{
			const double R = std::clamp(Rain, 0.0, 1.0);
			return std::sqrt(R);
		}

		/** Drying speed-up for the wind (m/s) and daylight (0 night .. 1 full sun). */
		static double DryRate(double WindMs, double Daylight)
		{
			return (1.0 + WindDryPerMs * std::clamp(WindMs, 0.0, 30.0)) * (1.0 + (SunDryFactor - 1.0) * std::clamp(Daylight, 0.0, 1.0));
		}

		/** Where the numbers sit after a long spell of this rain (the first frame of a session that starts in rain). */
		void Settle(double Rain)
		{
			const double D = RainDrive(Rain);
			Sheen = D > 0.0 ? 1.0 : 0.0;
			Wet = D > 0.0 ? 1.0 : 0.0;
			Soak = Rain >= PuddleRain ? std::min(1.0, (Rain - PuddleRain) / (1.0 - PuddleRain) * 1.5) : 0.0;
			bSettled = true;
		}

		/** One step of Dt seconds: Rain 0..1 where the camera is, the wind there (m/s) and the daylight. */
		void Step(double Dt, double Rain, double WindMs, double Daylight)
		{
			if (!bSettled) { Settle(Rain); return; }
			if (Dt <= 0.0) return;
			const double D = RainDrive(Rain);
			const double Dry = DryRate(WindMs, Daylight);
			// Each number relaxes toward its target: 1 while it rains (sooner the harder it rains), 0 once it stops.
			auto Relax = [Dt](double X, double Target, double Seconds) { return Target + (X - Target) * std::exp(-Dt / std::max(Seconds, 1e-3)); };
			if (D > 0.0)
			{
				Sheen = Relax(Sheen, 1.0, SheenWetSeconds / D);
				Wet = Relax(Wet, 1.0, WetWetSeconds / D);
			}
			else
			{
				Sheen = Relax(Sheen, 0.0, SheenDrySeconds / Dry);
				Wet = Relax(Wet, 0.0, WetDrySeconds / Dry);
			}
			// Puddles fill only once the ground is soaked and the rain is steady; a drizzle holds them, it doesn't fill them.
			const double PoolTarget = Rain >= PuddleRain ? std::min(1.0, (Rain - PuddleRain) / (1.0 - PuddleRain) * 1.5) : 0.0;
			if (PoolTarget > Soak && Wet > 0.7) Soak = Relax(Soak, PoolTarget, SoakWetSeconds / std::max(D, 0.1));
			else if (D <= 0.0) Soak = Relax(Soak, 0.0, SoakDrySeconds / Dry);
			// The ground can't be less wet than its puddles are full.
			Wet = std::max(Wet, Soak);
			Sheen = std::clamp(Sheen, 0.0, 1.0);
			Wet = std::clamp(Wet, 0.0, 1.0);
			Soak = std::clamp(Soak, 0.0, 1.0);
		}
	};

	/**
	 * Blown leaves, second design (docs/wet-world/blown-leaves.md, Dec 11): a burst of leaves stripped off the trees by a
	 * gust, seen streaming past within a small box that travels with the camera (like the rain's drop box), only downwind of
	 * trees in a strong wind and on the same 70 m gust wave that flips the crowns (wet_world.TREE_FLIP). The first design
	 * (5 to 8 cm leaves torn off the bank up to 120 m upwind, flying at the wind's speed) was never seen: a 5 cm leaf at 10 m
	 * is 6 pixels and at 20 m/s it moves six times its size a frame. These are drawn larger than life, at half the wind's
	 * speed, stretched along their motion by a frame's travel, and flash pale and dark as they turn.
	 *
	 * Every number is in FLeafLook, read at run time (-SailingLeafLook=...) so the eye-check ladder needs no rebuild.
	 */
	struct FLeafLook
	{
		int Count = 80;             // pieces in the box at full burst (Medium, High, Ultra; Low none: BlownLeaves.cpp)
		double BoxM = 30.0;         // m across (along and across the wind), centred on the camera
		double HeightM = 10.0;      // m from the water up (the box's floor follows the camera, never under the water)
		double SizeCm = 24.0;       // drawn size, 18 to 30 cm with each piece's spread (W939L4 pick G4, Dec 12)
		double SpeedShare = 0.5;    // of the wind's speed: a tumbling leaf lags the air
		double TurnsPerS = 4.5;     // tumble, 3 to 6 turns a second with each piece's spread
		double MinPx = 3.0;         // a piece is never drawn smaller than this; past where it would be, it fades
		double WindFromMs = 9.0;    // no burst below (m/s, about 18 kn)
		double WindFullMs = 13.0;   // a full burst from (about 25 kn: the crowns' FLIP_FULL)
		double TreeNearM = 150.0;   // trees upwind within this: full burst
		double TreeFarM = 200.0;    // none past this
		double Between = 0.1;       // share of a burst between gusts (a trickle)

		/** "count,box,height,size cm,speed share,turns/s,min px,wind from,wind full" (any prefix; empty fields keep). */
		static FLeafLook Parse(const char* Text, FLeafLook L)
		{
			double* Fields[8] = { &L.BoxM, &L.HeightM, &L.SizeCm, &L.SpeedShare, &L.TurnsPerS, &L.MinPx, &L.WindFromMs, &L.WindFullMs };
			int Index = 0;
			const char* P = Text;
			while (P && *P)
			{
				const char* End = P;
				while (*End && *End != ',') ++End;
				if (End > P)
				{
					char* Stop = nullptr;
					const double V = std::strtod(P, &Stop);
					if (Stop != P)
					{
						if (Index == 0) L.Count = int(std::clamp(V, 0.0, 1000.0));
						else if (Index <= 8) *Fields[Index - 1] = V;
					}
				}
				++Index;
				P = *End ? End + 1 : End;
			}
			L.BoxM = std::clamp(L.BoxM, 4.0, 200.0);
			L.HeightM = std::clamp(L.HeightM, 1.0, 60.0);
			L.SizeCm = std::clamp(L.SizeCm, 1.0, 200.0);
			L.SpeedShare = std::clamp(L.SpeedShare, 0.05, 1.0);
			L.TurnsPerS = std::clamp(L.TurnsPerS, 0.0, 20.0);
			L.MinPx = std::clamp(L.MinPx, 0.0, 20.0);
			L.WindFullMs = std::max(L.WindFullMs, L.WindFromMs + 0.5);
			return L;
		}
	};

	/** The crowns' gust wave at a map point (0..1, 1 in a gust's core): wet_world.TREE_FLIP's flG, line for line, so the
	 *  burst arrives with the pale wash in the trees. Dir: unit, the way the wind blows; Travel: MPC_World.GustTravel. */
	inline double LeafGustWave(double X, double Y, double DirX, double DirY, double Travel)
	{
		constexpr double FlipLenM = 70.0;   // wet_world.FLIP_LEN
		const double Along = X * DirX + Y * DirY;
		const double Across = -X * DirY + Y * DirX;
		const double G0 = std::clamp(0.5 + 0.5 * std::sin(6.2831853 * (Along - Travel) / FlipLenM + 1.3 * std::sin(Across / 60.0)), 0.0, 1.0);
		return G0 * G0 * (3.0 - 2.0 * G0);
	}

	/** How strong the burst is where a piece would be born (0..1): the wind's gate, the trees upwind (TreeDistM: the
	 *  nearest crowns upwind of the camera, or a large number for none), and the gust wave there, a trickle between. */
	inline double LeafBurst(double WindMs, double TreeDistM, double Wave, const FLeafLook& L)
	{
		auto Smooth = [](double E0, double E1, double X) { const double T = std::clamp((X - E0) / (E1 - E0), 0.0, 1.0); return T * T * (3.0 - 2.0 * T); };
		const double Wind = Smooth(L.WindFromMs, L.WindFullMs, WindMs);
		const double Trees = 1.0 - Smooth(L.TreeNearM, std::max(L.TreeFarM, L.TreeNearM + 1.0), TreeDistM);
		const double Gust = L.Between + (1.0 - L.Between) * Smooth(0.3, 0.8, Wave);
		return Wind * Trees * Gust;
	}

	/** One piece in the box: it relaxes to SpeedShare of the air (a third of a second), falls 1 to 2 m/s, flutters across
	 *  and tumbles. Plain, so SailingSim.Visual.BlownLeaves flies it. Map metres. */
	struct FLeafPiece
	{
		static constexpr double DragSeconds = 0.35;
		double Pos[3] = { 0, 0, 0 };
		double Vel[3] = { 0, 0, 0 };
		double Turn = 0.0;          // tumble angle (rad)
		double TurnRate = 28.0;     // rad/s (4.5 turns a second)
		double Fall = 1.5;          // m/s
		double Flutter = 0.0;       // phase of the sideways flutter
		double Size = 1.0;          // share of FLeafLook::SizeCm (0.75..1.25)
		double Age = 0.0;
		bool bAlive = false;

		void Step(double Dt, const double Air[2], double SpeedShare)
		{
			if (!bAlive || Dt <= 0.0) return;
			Age += Dt;
			const double K = 1.0 - std::exp(-Dt / DragSeconds);
			const double U = std::sqrt(Air[0] * Air[0] + Air[1] * Air[1]);
			const double Ax = U > 1e-6 ? -Air[1] / U : 0.0, Ay = U > 1e-6 ? Air[0] / U : 0.0;
			// The flutter: a leaf side-slips back and forth about once a second, a tenth of its speed.
			const double Side = 0.1 * SpeedShare * U * std::sin(Flutter + 6.0 * Age);
			const double Bob = 0.6 * std::sin(Flutter * 1.7 + 4.1 * Age);
			const double Target[3] = { SpeedShare * Air[0] + Side * Ax, SpeedShare * Air[1] + Side * Ay, Bob - Fall };
			for (int A = 0; A < 3; ++A)
			{
				Vel[A] += (Target[A] - Vel[A]) * K;
				Pos[A] += Vel[A] * Dt;
			}
			Turn = std::fmod(Turn + TurnRate * Dt, 6.283185307179586);
		}
		/** Which face shows: 1 the pale underside, 0 the dark top; sharpened so a turn reads as a flash, not a fade. */
		double Pale() const
		{
			const double C = std::cos(Turn);
			return std::clamp(0.5 + 1.5 * C, 0.0, 1.0);
		}
		/** How wide the piece shows across its length as it turns (edge-on is thin, never nothing). */
		double Width() const { return std::max(0.3, std::fabs(std::cos(Turn))); }
	};

	/** The drawn size and its fade (m and 0..1) for a piece of SizeM at DistM from a camera whose pixel spans PixelRad: never
	 *  under MinPx pixels; once that floor is over the real size, it fades out by twice the real size. */
	inline void LeafDrawSize(double SizeM, double DistM, double PixelRad, double MinPx, double& OutSizeM, double& OutAlpha)
	{
		const double Floor = MinPx * PixelRad * std::max(DistM, 0.0);
		OutSizeM = std::max(SizeM, Floor);
		OutAlpha = std::clamp(2.0 - Floor / std::max(SizeM, 1e-6), 0.0, 1.0);
		// Inside a metre and a half it fades too, so nothing flaps in the lens.
		OutAlpha *= std::clamp((DistM - 0.8) / 0.7, 0.0, 1.0);
	}

	/** The gust waves' run downwind (m) for the plants' and trees' materials (MPC_World.GustTravel; wet_world.py's GUST).
	 *  Summed here at the waves' speed so a change of wind changes how fast they run, not where they are: speed x time in
	 *  the shader jumps every plant's phase by dU x T at each puff. Wrapped at WrapM, a whole number of both of GUST's
	 *  waves (14 m and its 2.3x harmonic), so the wrap never shows and the float stays exact. */
	struct FGustTravel
	{
		static constexpr double SpeedShare = 0.8;	// wet_world.GUST_SPEED
		static constexpr double FloorMs = 1.0;		// light air still moves them
		static constexpr double WrapM = 140.0;		// wet_world.GUST_WRAP_M
		double M = 0.0;

		static double Speed(double WindMs) { return SpeedShare * std::max(WindMs, 0.0) + FloorMs; }
		void Step(double Dt, double WindMs)
		{
			M = std::fmod(M + Speed(WindMs) * std::max(Dt, 0.0), WrapM);
		}
	};

}

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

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
	 * Blown leaves (docs/wet-world/): a leaf torn off the trees on the bank in a gale, carried downwind over the water. One
	 * leaf's flight, plain so the test can fly it: it relaxes to the air's velocity (a leaf weighs nothing: about a third of a
	 * second), falls at its own slow speed through it, is lifted by the gusts' updraughts, tumbles, and once it touches the
	 * water lies on it and drifts with the wind at a few percent of its speed until it sinks.
	 */
	struct FBlownLeaf
	{
		static constexpr double DragSeconds = 0.35;
		static constexpr double FallSpeed = 1.1;      // m/s, a dry oak leaf's tumbling fall
		static constexpr double WaterDrift = 0.03;    // share of the wind a floating leaf drifts at
		static constexpr double FloatSeconds = 25.0;  // then it sinks (fades out)

		double Pos[3] = { 0, 0, 0 };   // map metres
		double Vel[3] = { 0, 0, 0 };
		double Spin[3] = { 0, 0, 0 };  // radians: pitch, yaw, roll
		double SpinRate[3] = { 0, 0, 0 };
		double Age = 0.0;
		double OnWater = -1.0;         // seconds since it landed, or -1 in the air
		bool bAlive = false;

		/** Lift from the gusts' turbulence: the air under a gust rises and falls about the leaf's fall speed. */
		static double Updraught(double WindMs, double Phase)
		{
			const double Turb = std::clamp((WindMs - 8.0) / 12.0, 0.0, 1.0);
			return Turb * (1.2 * std::sin(Phase) + 0.6 * std::sin(2.7 * Phase + 1.3));
		}

		/**
		 * One step: Air (map m/s, horizontal), the ground or water height under the leaf (m) and whether that is water.
		 * Returns false once the leaf is gone (sunk, or far below anything).
		 */
		bool Step(double Dt, const double Air[2], double WindMs, double FloorZ, bool bWater)
		{
			if (!bAlive || Dt <= 0.0) return bAlive;
			Age += Dt;
			if (OnWater >= 0.0)
			{
				OnWater += Dt;
				Vel[0] = Air[0] * WaterDrift;
				Vel[1] = Air[1] * WaterDrift;
				Vel[2] = 0.0;
				Pos[0] += Vel[0] * Dt;
				Pos[1] += Vel[1] * Dt;
				Pos[2] = FloorZ;
				for (int K = 0; K < 3; ++K) SpinRate[K] *= std::exp(-Dt / 0.4);
				if (OnWater > FloatSeconds) bAlive = false;
				return bAlive;
			}
			const double K = 1.0 - std::exp(-Dt / DragSeconds);
			const double Lift = Updraught(WindMs, Age * 2.1 + Spin[1]);
			Vel[0] += (Air[0] - Vel[0]) * K;
			Vel[1] += (Air[1] - Vel[1]) * K;
			Vel[2] += ((Lift - FallSpeed) - Vel[2]) * K;
			for (int A = 0; A < 3; ++A)
			{
				Pos[A] += Vel[A] * Dt;
				Spin[A] += SpinRate[A] * Dt;
			}
			if (Pos[2] <= FloorZ)
			{
				Pos[2] = FloorZ;
				if (bWater) { OnWater = 0.0; Spin[0] = 0.0; Spin[2] = 0.0; }
				else
				{
					// On land it skitters along and is picked up again by the next gust.
					Vel[2] = std::max(Vel[2], 0.0);
					Vel[0] *= 0.6;
					Vel[1] *= 0.6;
				}
			}
			if (Age > 120.0) bAlive = false;
			return bAlive;
		}

		/** How big the leaf draws: full size, shrinking as it sinks over its last few seconds afloat. */
		double Scale() const
		{
			if (!bAlive) return 0.0;
			if (OnWater < 0.0) return 1.0;
			return std::clamp((FloatSeconds - OnWater) / 5.0, 0.0, 1.0);
		}
	};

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

	/** How many leaves a gale tears off: none below about 25 kn, all of the budget by about 40 kn (m/s in, 0..1 out). */
	inline double BlownLeafShare(double WindMs)
	{
		const double T = std::clamp((WindMs - 12.5) / 8.0, 0.0, 1.0);
		return T * T * (3.0 - 2.0 * T);
	}
}

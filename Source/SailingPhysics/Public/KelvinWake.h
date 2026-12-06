#pragma once

#include "SailingPhysicsApi.h"
#include "SailingMath.h"

namespace Sailing
{
	struct FTrafficVessel;

	/**
	 * One vessel making a wake (docs/ship-wake/, vessel water Build 3): where she was at T0 and how she moves, in the map
	 * frame. Heading (rad, from north toward east, as FPowerVessel's) and Speed (through the water, m/s) shape the pattern;
	 * VX, VY (over the ground) carry it, so between two updates it slides on with her instead of jumping a frame at a time.
	 * Amplitude: the height of her diverging waves one length astern (m).
	 */
	struct SAILINGPHYSICS_API FWakeSource
	{
		double X = 0.0, Y = 0.0, T0 = 0.0;
		double VX = 0.0, VY = 0.0;
		double Heading = 0.0, Speed = 0.0;
		double Length = 10.0, Beam = 3.0;
		double Amplitude = 0.0;
	};

	/**
	 * The far-field Kelvin wake of a vessel on a steady course, in closed form, so the physics (FWaveField) and the water
	 * shader (M_WaterV4's V4_WPO, which mirrors Sample) draw and float on the same waves.
	 *
	 * At a point a distance r astern of her at angle th off her track, inside the Kelvin angle asin(1/3) = 19.47 deg, two
	 * waves stand still in her frame: with t = tan(psi) the roots of 2 tan(th) t^2 - t + tan(th) = 0 (psi the angle between
	 * a wave's travel and her heading; the smaller root the transverse wave, the larger the diverging one), each of
	 * wavenumber k = g / (V^2 cos^2 psi) and phase k (x cos psi + |y| sin psi) (x along her heading, negative astern). A wave
	 * at psi keeps pace with her at phase speed V cos psi and its energy runs at half that, which puts it at
	 * tan(th) = tan(psi) / (1 + 2 tan^2 psi). Phase is stationary in psi there, so its gradient is k (cos psi, sin psi).
	 *
	 * Heights: transverse 0.35 A sqrt(L / r), diverging A (L / r)^(1/3); the transverse fade out toward the edge of the V and
	 * everything dies a few degrees past it; waves shorter than 3% of her length (or 0.4 m) are cut, and waves longer than
	 * about one and a half lengths fade (Rabaud and Moisy 2013: past hull Froude 0.5 a fast small boat's V narrows, its long
	 * transverse waves vanish); the wake fades in from a quarter to one length astern (the wake grid draws the near field)
	 * and out from 1 to 1.5 km. Vertical speed: the pattern moves with her, dh/dt = -(her velocity . grad h).
	 */
	class SAILINGPHYSICS_API FKelvinWake
	{
	public:
		static constexpr double KelvinAngle = 0.339836909454122;   // asin(1/3), rad (19.47 deg)
		static constexpr double FadeStartM = 1000.0;
		static constexpr double FadeEndM = 1500.0;
		static constexpr int MaxSources = 4;

		/** Adds this source's height, vertical speed and slopes (dh/dx, dh/dy) at (X, Y) at time T to the outputs. */
		static void Add(const FWakeSource& S, double X, double Y, double T, double& InOutHeight, double& InOutVz, double& InOutSlopeX, double& InOutSlopeY);
		/** Height only. */
		static double Height(const FWakeSource& S, double X, double Y, double T);
		/** Her diverging waves' height one length astern (m) for a kind of traffic at a speed: 0 for sailboats and anything stopped. */
		static double AmplitudeFor(const FTrafficVessel& V);
		/** A source for a power vessel of the traffic at time T (Amplitude 0 when she makes none). */
		static FWakeSource SourceFor(const FTrafficVessel& V, double T);
		/** About the highest of her diverging waves that will pass (X, Y) while she holds her course (m): 0 when the point is
		 *  astern and outside her V (a few degrees past the Kelvin angle: she is drawing away), else A (L / r)^(1/3) at the
		 *  distance her waves reach it from (abeam: the offset from her track; astern: the distance), faded as Add fades. */
		static double ReachHeight(const FWakeSource& S, double X, double Y);
		/** Sources whose ReachHeight at the player is under this are left out (m): they hardly rock her and would cost the
		 *  water's vertex shader its ship-wake permutation (Mac, Dec 6: 0.4-0.6 ms at the slip for one powerboat 940 m off,
		 *  reach 6 cm, lost in the lake's own chop). 7 cm keeps a powerboat's wake within about 600 m at cruise, a tug's
		 *  within about 1 km, a ship's out to the 1.5 km fade, a trawler's only as she passes close. */
		static constexpr double MinReachHeight = 0.07;
		/** Where the transverse waves along her track repeat (m): 2 pi V^2 / g. */
		static double TransverseWavelength(double Speed) { return 2.0 * kPi * Speed * Speed / kGravity; }
	};
}

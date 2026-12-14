#pragma once

#include "SailingPhysicsApi.h"
#include <cstdint>

namespace Sailing
{
	/** Where a point is in the storm, for the HUD and the logbook (plain words: FHurricane::ZoneName). */
	enum class EHurricaneZone : uint8_t { Outside, OuterBands, RainBand, Eyewall, Eye };

	/**
	 * Hurricane weather (docs/hurricane/, storm visuals plan item O7): a tropical cyclone with a moving centre, as plain
	 * functions of place and time (map frame: +X north, +Y east, metres; bearings clockwise from north). Its offline twin is
	 * Tools/weather/hurricane_profile.py (same formulas; SailingSim.Physics.Hurricane.Golden holds the numbers).
	 *
	 *  - Wind: Holland's (1980) profile V(r) = Vmax sqrt((Rmax/r)^B e^(1 - (Rmax/r)^B)) as the 10 m, 10-minute mean (no
	 *    separate boundary-layer reduction: Vmax is given at the surface), turning cyclonically (counterclockwise, northern
	 *    hemisphere) with a surface inflow of 22 deg outside 1.5 Rmax easing to 10 deg at the eyewall (Zhang and Uhlhorn
	 *    2012), plus 0.55 of the track's velocity scaled by V/Vmax (the right-hand side of the track is the stronger), plus a
	 *    rain band's extra 8%. The eye is calm because the profile goes to zero at the centre.
	 *  - Rain bands: three trailing logarithmic spirals (pitch 15 deg) from 1.8 to 8 Rmax, turning once in three hours, with
	 *    convective cells strung along them; the eyewall is a ring at 1.05 Rmax; a clear eye inside 0.6 Rmax; a central
	 *    dense overcast to 3.5 Rmax and showers out to 10 Rmax.
	 *  - Sea: the local wind sea (JONSWAP fetch-limited on an equivalent fetch of about the distance to the centre, at most
	 *    fully developed) and the storm's swell (Hsu et al. 2000: Hmax = 0.2 dp, falling off as sqrt(2 Rmax / d)) from the
	 *    centre's direction, scaled together under a cap the FFT ocean can draw today (kSeaCapM; the FFT seas work raises it).
	 *
	 * The default storm is a category 1 hurricane (75 kn 10-minute mean, about 81 kn as the 1-minute wind the National
	 * Hurricane Center quotes), 30 km to the strongest wind. Its outer bands, 90 to 140 km out, blow Force 9 to 10.
	 */
	struct SAILINGPHYSICS_API FHurricane
	{
		// One per line: MSVC rejects a second declarator in a static constexpr member of a dllexport class (C2487).
		static constexpr double kInflowOuterDeg = 22.0;
		static constexpr double kInflowInnerDeg = 10.0;
		static constexpr double kAsymmetry = 0.55;      // share of the track's speed added (scaled by V / Vmax)
		static constexpr double kGustFactor = 1.25;     // 3 s gust over the 10 min mean at sea (WMO 2010: 1.23)
		static constexpr double kBandGustAdd = 0.10;    // a rain band's convective gusts on top
		static constexpr double kBandWindBoost = 0.08;  // and its mean wind
		static constexpr int kBandArms = 3;
		static constexpr double kBandPitchDeg = 15.0;
		static constexpr double kBandPeriodS = 3.0 * 3600.0;
		static constexpr double kBandInner = 1.8;       // bands from this many Rmax
		static constexpr double kBandOuter = 8.0;       // to this many (fading)
		static constexpr double kBandArriveS = 240.0;   // PlaceForWind: a band reaches the start about four minutes in
		static constexpr double kEyeR = 0.6;            // clear eye inside this many Rmax
		static constexpr double kEyewallR = 1.05;
		static constexpr double kEyewallW = 0.35;
		static constexpr double kEyewallMmH = 60.0;
		static constexpr double kBandMmH = 25.0;
		static constexpr double kCdoR = 3.5;            // the central dense overcast's reach (Rmax)
		static constexpr double kCdoMmH = 4.0;
		static constexpr double kOuterMmH = 1.0;
		static constexpr double kSeaCapM = 5.0;         // what today's FFT ocean can draw (docs/hurricane/: FFT seas)
		static constexpr double kAirDensity = 1.15;     // warm moist air, for Holland's pressure drop

		bool bActive = false;
		double VmaxKnots = 75.0;   // strongest 10 min mean wind at 10 m
		double RmaxM = 30000.0;    // radius of the strongest wind
		double B = 1.4;            // Holland's shape (1 to 2.5: larger is a sharper peak)
		double TrackDeg = 0.0;     // where the centre moves toward (bearing)
		double TrackMs = 5.0;      // its real speed over the ground (sets the asymmetry)
		double TimeScale = 1.0;    // how much faster than real the centre moves (the eye set piece compresses the approach)
		double X0 = 0.0, Y0 = 0.0; // the centre at T0 (map frame, m)
		double T0 = 0.0;           // s, on the clock the caller passes (the game shifts it onto the sim clock)
		double BandPhase = 0.0;    // rad: the spiral bands' phase at T0

		/** Holland's profile alone (m/s or knots: same units as Vmax). */
		static double HollandSpeed(double R, double Vmax, double Rmax, double B);

		/** The centre at time T. */
		void CentreAt(double T, double& OutX, double& OutY) const;
		/** Distance (m) and bearing (rad, of the point seen from the centre) at time T. */
		void Polar(double X, double Y, double T, double& OutR, double& OutBearing) const;
		/** The surface inflow angle (deg) at a radius. */
		double InflowDeg(double R) const;
		/** Holland's central pressure drop (hPa) for Vmax and B: Vmax^2 = B dp / (rho e). */
		double CentralDropHpa() const;

		/** Mean 10 m wind (m/s, the air's motion: X north, Y east). */
		void WindAt(double X, double Y, double T, double& OutVx, double& OutVy) const;
		/** The same as a sailor reads it: knots and where it blows from (deg). */
		void WindKnotsFrom(double X, double Y, double T, double& OutKnots, double& OutFromDeg) const;
		/** The 3 s gust over the mean here (a rain band gusts harder). */
		double GustFactorAt(double X, double Y, double T) const;

		/** 0..1: inside a spiral rain band (not the eyewall). */
		double BandPresence(double X, double Y, double T) const;
		/** 0..1: the eyewall ring. */
		double EyewallPresence(double X, double Y, double T) const;
		/** Rain rate (mm/h) at the surface. */
		double RainRateAt(double X, double Y, double T) const;
		/** 0..1: the low deck the sky draws here (the eyewall, bands, central overcast; broken between the outer bands). */
		double DeckPresence(double X, double Y, double T) const;
		/** Where the point is in the storm. */
		EHurricaneZone ZoneAt(double X, double Y, double T) const;
		static const char* ZoneName(EHurricaneZone Zone);

		/** The sea here: wind sea and swell (Hs m, Tp s; the swell from SwellFromDeg), scaled together under CapM (<= 0: no cap). */
		void SeaAt(double X, double Y, double T, double CapM, double& OutWindHs, double& OutWindTp, double& OutSwellHs, double& OutSwellTp, double& OutSwellFromDeg) const;

		/**
		 * Puts the storm for a start at (BoatX, BoatY) at T0 = 0: the boat has StartKnots blowing from FromDeg, in the
		 * right-front quadrant (45 deg right of the track, ahead: the storm closes in over the hours), with a rain band
		 * reaching her about four minutes in. EyeMinutes > 0 is the set piece: the boat dead ahead on the track, the centre
		 * running to her in that many minutes (TimeScale; the asymmetry keeps the real TrackMs). Returns the distance (m).
		 */
		double PlaceForWind(double BoatX, double BoatY, double StartKnots, double FromDeg, double EyeMinutes = 0.0);
	};
}

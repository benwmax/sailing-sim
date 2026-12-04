#pragma once

#include "SailingPhysicsApi.h"
#include "BoatModel.h"
#include <cstdint>

namespace Sailing
{
	/**
	 * docs/moth-physics/: sea trials for a foiler (the Lacewing 11), standalone like SeaTrials.h. One run sails her with the
	 * polar's crew (autopilot, ideal trim, the sailor's balance and twist grip in FAutoTrim) and can ramp the wind, start her
	 * slow or flying, and force one of the three ways a moth crashes partway through.
	 */
	enum class EMothCrash : unsigned char
	{
		None,
		Nosedive,      // the ride height wound far too high: the main foil breaks the surface, ventilates, and the bow drops
		LeewardCapsize,// the sailor slips in off the wing (Hike held at -1): she rolls over to leeward
		WindwardCapsize// the sheet let go while hiked out on the wing: the rig's push is gone and she rolls onto the sailor
	};

	struct FMothRunSpec
	{
		double TrueWindKnots = 12.0;
		double RampToKnots = 0.0;     // > 0: the wind grows steadily from TrueWindKnots to this over the run
		double TwaDeg = 90.0;
		double Seconds = 60.0;
		double SettleSeconds = 10.0;  // the statistics start after this
		double StartKnots = -1.0;     // boat speed at the start; < 0 = 1.4 x the wind (flying)
		double Gust = 0.0;            // FWindParams::GustIntensity
		double FetchMeters = 5000.0;  // the polar's lake chop (calibration sea)
		bool bFlatWater = false;
		double RideHeight = 0.0;      // FBoatControls::RideHeight (the wand's setting)
		EMothCrash Crash = EMothCrash::None;
		double CrashAt = 20.0;        // s: the crash's control is forced from here ...
		double CrashHold = 3.0;       // ... for this long; then the sailor rights her (bRighting) if she is over
		uint32_t Seed = 1;
	};

	struct FMothRun
	{
		double MeanKnots = 0.0, PeakKnots = 0.0;  // the peak a GPS's one-second mean
		double FoilingShare = 0.0;                // share of the time flying (hull clear)
		double MeanRide = 0.0, MinRide = 0.0, MaxRide = 0.0, RideStdDev = 0.0; // m, hull bottom over the water while flying
		int Touchdowns = 0;                       // times the hull came down after flying a second or more
		double MeanHeelDeg = 0.0;                 // + = to leeward, - = to windward
		double MaxTiltDeg = 0.0;
		double TakeoffKnots = -1.0, TakeoffWindKnots = -1.0; // boat and true wind speed when she first flew a whole second
		bool bVentilated = false;                 // a foil ventilated at some point
		// The crash: whether it came (a capsize, or for a nosedive the speed halved inside 3 s with the hull in), its worst
		// tilt and bow-down pitch, and the seconds until she was sailing again (upright, or for a nosedive flying again).
		bool bCrashed = false;
		double CrashSpeedBefore = 0.0, CrashSpeedAfter = 0.0, CrashMaxPitchDeg = 0.0;
		double RecoverSeconds = -1.0;
		double MeanVmgKnots = 0.0;
	};

	SAILINGPHYSICS_API FMothRun RunMoth(const FBoatConfig& Config, const FMothRunSpec& Spec);
}

#pragma once

#include "SailingPhysicsApi.h"
#include "SailingMath.h"

#include <functional>

namespace Sailing
{
	/**
	 * Power vessels ride the sea (docs/vessel-ride/, vessel water Build 2): how a drawn powerboat, trawler, tug or ship sits
	 * on the waves. The sea's height at five points of her (bow and stern 0.4 of her length from the middle, each beam 0.4
	 * of her beam out, the middle) gives her height (their mean) and her pitch and roll (their slopes), each low-passed with
	 * a time constant that grows with her length: a 6 m boat follows the chop, a 230 m ship hardly moves. Drawing only: her
	 * track (FPowerVessel) and the traffic rules are untouched. Plain C++ (no Unreal), for the tests.
	 */
	class SAILINGPHYSICS_API FVesselRide
	{
	public:
		/** s: how slowly a hull this long (m) follows the sea (0.1 s + 0.02 s a metre: 0.22 s at 6 m, 4.7 s at 230 m). */
		static double TimeConstant(double Length) { return 0.1 + 0.02 * Length; }

		/**
		 * One frame. X, Y her middle in the map frame (m), Heading (rad, + = from north toward east, as FPowerVessel's),
		 * Length and Beam (m), SeaHeight(x, y) the sea's height. The first update (or after Reset) takes the sea as it is.
		 */
		void Update(double Dt, double X, double Y, double Heading, double Length, double Beam, const std::function<double(double, double)>& SeaHeight);
		void Reset() { bHave = false; }

		double Heave() const { return Z; }        // m above the still water
		double PitchDown() const { return Pitch; } // rad, + = bow down (as the physics' pitch about +Y)
		double RollUp() const { return Roll; }     // rad, + = starboard side up (as the physics' heel)
		/** Body to world for her, at this heading and her pitch and roll (FQuat's algebra: copy straight across). */
		Quat Orientation(double Heading) const { return Quat::FromYawPitchRoll(Heading, Pitch, Roll); }

	private:
		double Z = 0.0, Pitch = 0.0, Roll = 0.0;
		bool bHave = false;
	};
}

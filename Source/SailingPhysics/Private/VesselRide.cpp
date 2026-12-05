#include "VesselRide.h"

#include <algorithm>
#include <cmath>

namespace Sailing
{
	void FVesselRide::Update(double Dt, double X, double Y, double Heading, double Length, double Beam, const std::function<double(double, double)>& SeaHeight)
	{
		const double L = std::max(Length, 1.0), B = std::max(Beam, 0.5);
		const double Fx = std::cos(Heading), Fy = std::sin(Heading);   // ahead
		const double Rx = -Fy, Ry = Fx;                                // to starboard
		const double Half = 0.4 * L, Side = 0.4 * B;
		const double Bow = SeaHeight(X + Fx * Half, Y + Fy * Half);
		const double Stern = SeaHeight(X - Fx * Half, Y - Fy * Half);
		const double Stbd = SeaHeight(X + Rx * Side, Y + Ry * Side);
		const double Port = SeaHeight(X - Rx * Side, Y - Ry * Side);
		const double Mid = SeaHeight(X, Y);
		const double TargetZ = (Bow + Stern + Stbd + Port + Mid) / 5.0;
		const double TargetPitch = std::atan2(Stern - Bow, 2.0 * Half);  // bow down where the sea ahead is lower
		const double TargetRoll = std::atan2(Stbd - Port, 2.0 * Side);   // starboard up where the sea there is higher
		if (!bHave || Dt <= 0.0)
		{
			if (!bHave) { Z = TargetZ; Pitch = TargetPitch; Roll = TargetRoll; bHave = true; }
			return;
		}
		const double Tau = TimeConstant(L);
		const double A = 1.0 - std::exp(-std::min(Dt, 0.25) / Tau);
		// Roll follows faster than pitch (her beam is short against her length): half the time constant.
		const double ARoll = 1.0 - std::exp(-std::min(Dt, 0.25) / std::max(0.5 * Tau, 0.05));
		Z += (TargetZ - Z) * A;
		Pitch += (TargetPitch - Pitch) * A;
		Roll += (TargetRoll - Roll) * ARoll;
	}
}

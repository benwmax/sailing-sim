#pragma once

#include "SailingPhysicsApi.h"
#include "BoatModel.h"
#include "AutoTrim.h"

namespace Sailing
{
	/**
	 * docs/lagoon-irons/: a crew's way out of irons and on to a course, for a boat whose FBoatConfig::IronsGuard is enabled
	 * (the Lagoon 42 only). It sits after whoever steers and trims (the demo's autopilot and trim, or Easy mode's) and works
	 * on a copy of their controls:
	 *
	 *  - Watch: stuck (slow inside StuckTwaDeg of the wind, or going astern) for StuckSeconds, it takes over.
	 *  - Recover: the jib backed, the main let run, the helm hard over (reversed while she goes astern), until the wind is
	 *    RecoveredTwaDeg off the bow on the tack the jib pushes her onto.
	 *  - Build: its own helm holds a close reach (BuildTwaDeg) with the main held off at least BuildMainSheet, until she has
	 *    made BuildKnots for BuildSeconds.
	 *  - Head up: the course it was given, approached at HeadUpDegPerSecond; at the course it hands back.
	 *
	 * Off (disabled, or no course on the stuck side) it returns the controls untouched. Plain logic: the tests drive it with
	 * FAutopilot and FAutoTrim (SailingSim.Physics.LagoonIronsGuard), the game from its helm.
	 */
	class SAILINGPHYSICS_API FIronsGuard
	{
	public:
		enum class EPhase : unsigned char { Watch, Recover, Build, HeadUp };

		/**
		 * CourseTwaDeg: the signed true wind angle the helm is steering for (+ wind from starboard), or 0 for none (a
		 * player steering: it hands back once she has way on, without heading up). bYieldToHelm: a player's helm; their
		 * tiller off centre (past HelmDeadband) after the recovery takes the boat back. Dt in seconds.
		 */
		FBoatControls Update(const FBoatModel& Boat, const FBoatControls& Controls, double CourseTwaDeg, double Dt, bool bYieldToHelm = false);
		static constexpr double HelmDeadband = 0.15;
		EPhase Phase() const { return CurrentPhase; }
		bool IsActive() const { return CurrentPhase != EPhase::Watch; }
		int Takeovers() const { return TakeoverCount; }
		void Reset();

	private:
		void Enter(EPhase P);
		EPhase CurrentPhase = EPhase::Watch;
		double StuckTime = 0.0, PhaseTime = 0.0, BuiltTime = 0.0;
		double HeadUpTwa = 0.0;  // the angle being steered while heading up (unsigned)
		int Side = 0;            // the tack she is recovering onto: +1 wind from starboard
		int TakeoverCount = 0;
		FAutopilot Helm;
	};
}

#include "IronsGuard.h"

#include <algorithm>
#include <cmath>

namespace Sailing
{
	void FIronsGuard::Reset()
	{
		CurrentPhase = EPhase::Watch;
		StuckTime = PhaseTime = BuiltTime = HeadUpTwa = 0.0;
		Side = 0;
	}

	void FIronsGuard::Enter(EPhase P)
	{
		CurrentPhase = P;
		PhaseTime = 0.0;
		BuiltTime = 0.0;
		if (P == EPhase::Watch) { StuckTime = 0.0; Side = 0; }
	}

	FBoatControls FIronsGuard::Update(const FBoatModel& Boat, const FBoatControls& Controls, double CourseTwaDeg, double Dt, bool bYieldToHelm)
	{
		const FIronsGuardConfig& G = Boat.GetConfig().IronsGuard;
		// Under power (motoring off the dock, a docking drill) the helm and the engine have her, not the sails.
		const bool bMotoring = std::fabs(Controls.Throttle) > 0.05 || std::fabs(Controls.ThrottleSplit) > 0.05;
		if (!G.bEnabled || bMotoring)
		{
			if (CurrentPhase != EPhase::Watch) Reset();
			return Controls;
		}
		const FBoatTelemetry& T = Boat.GetTelemetry();
		const double Twa = T.TrueWindAngle * kRadToDeg;
		const double Ahead = T.ForwardSpeed / kKnot;
		// Slow is against the breeze: a quarter of the true wind (3 kn in 12) and never under StuckKnots.
		const double Slow = std::max(G.StuckKnots, G.StuckWindShare * T.TrueWindSpeed / kKnot);
		PhaseTime += Dt;
		if (CurrentPhase != EPhase::Watch && PhaseTime > G.GiveUpSeconds) Enter(EPhase::Watch);

		if (CurrentPhase == EPhase::Watch)
		{
			// Slow but still off the wind (from rest, or after a slow tack): straight to building way on a close reach, before
			// the sails can turn her head to wind.
			const bool bSlow = Ahead < Slow && Ahead >= -G.AsternKnots;
			if (bSlow && std::fabs(Twa) >= G.StuckTwaDeg)
			{
				Side = Twa >= 0.0 ? 1 : -1;
				++TakeoverCount;
				Enter(EPhase::Build);
				return Update(Boat, Controls, CourseTwaDeg, 0.0, bYieldToHelm);
			}
			const bool bStuck = (std::fabs(Twa) < G.StuckTwaDeg && Ahead < Slow) || Ahead < -G.AsternKnots;
			StuckTime = bStuck ? StuckTime + Dt : 0.0;
			if (StuckTime < G.StuckSeconds) return Controls;
			// Fall off onto the tack she is nearer, as the jib feels it (FEasyHelm's rule: the apparent wind picks the side
			// FBoatModel backs it on); a course on that side keeps it.
			Side = T.ApparentWindAngle >= 0.0 ? 1 : -1;
			++TakeoverCount;
			Enter(EPhase::Recover);
		}

		FBoatControls Out = Controls;
		if (CurrentPhase == EPhase::Recover)
		{
			if (Boat.GetState().BackedJibSide != 0) Side = Boat.GetState().BackedJibSide;
			if (Twa * Side > G.RecoveredTwaDeg) Enter(EPhase::Build);
			else
			{
				// Bearing away on the Side tack turns the bow away from the wind (to port on starboard tack); a rudder going
				// astern turns her the other way.
				const double Sense = T.ForwardSpeed >= 0.0 ? 1.0 : -1.0;
				Out.Tiller = -Side * Sense * 1.0;
				Out.bBackJib = true;
				Out.JibSheet = 0.5;
				Out.MainSheet = 1.0;
				return Out;
			}
		}

		// A player who takes the tiller once she is off the wind has her back.
		if (bYieldToHelm && std::fabs(Controls.Tiller) > HelmDeadband)
		{
			Enter(EPhase::Watch);
			return Controls;
		}

		// A course on the other tack (a tack called meanwhile) is taken as its mirror: she builds way on the tack she is on
		// and the helm tacks her once the guard hands back.
		const double Course = std::max(std::fabs(CourseTwaDeg), 1.0);
		if (CurrentPhase == EPhase::Build)
		{
			BuiltTime = Ahead > G.BuildKnots ? BuiltTime + Dt : 0.0;
			if (BuiltTime >= G.BuildSeconds && CourseTwaDeg == 0.0)
			{
				Enter(EPhase::Watch); // no course to come up to: she is sailing, the player has her
				return Controls;
			}
			if (BuiltTime >= G.BuildSeconds)
			{
				HeadUpTwa = std::max(G.BuildTwaDeg, Course);
				Enter(EPhase::HeadUp);
			}
			else
			{
				Helm.TargetTWADeg = Side * std::max(G.BuildTwaDeg, Course);
				Out.Tiller = Helm.Update(Boat);
				Out.MainSheet = std::max(Controls.MainSheet, G.BuildMainSheet);
				return Out;
			}
		}

		// Head up: the steered angle comes down to the course at HeadUpDegPerSecond; slowing back under StuckKnots on the way
		// up, she bears off again to build.
		if (Ahead < Slow)
		{
			Enter(EPhase::Build);
			Helm.TargetTWADeg = Side * std::max(G.BuildTwaDeg, Course);
			Out.Tiller = Helm.Update(Boat);
			Out.MainSheet = std::max(Controls.MainSheet, G.BuildMainSheet);
			return Out;
		}
		HeadUpTwa = std::max(Course, HeadUpTwa - G.HeadUpDegPerSecond * Dt);
		if (HeadUpTwa <= Course + 0.5)
		{
			Enter(EPhase::Watch);
			return Controls;
		}
		Helm.TargetTWADeg = Side * HeadUpTwa;
		Out.Tiller = Helm.Update(Boat);
		return Out;
	}
}

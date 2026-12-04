#pragma once

#include "SailingPhysicsApi.h"
#include "BoatModel.h"

namespace Sailing
{
	struct FAutoTrimSettings
	{
		double AlphaMarginDeg = 2.0;   // aim this far below each sail's stall angle
		double HeelLimitDeg = 22.0;    // start depowering above this heel
		double FlattenFromKnots = 9.0; // start flattening sails above this true wind
		double FlattenRangeKnots = 6.0;
		bool bTrimMain = true;
		bool bTrimJib = true;
		bool bHike = true;
		bool bShape = true;            // vang, outhaul, cunningham, backstay
		double RateScale = 1.0;        // sheet speed against a good crew's (Easy mode: faster)
		bool bEasePuffs = false;       // a keelboat crew eases in a puff the way a dinghy sailor does (Easy mode)
		/**
		 * docs/trimmer-hands/: the crew's hands. A trimmer sees the sail and the heel over a couple of seconds, not each roll
		 * (ReactionSeconds; in light air they play the sheets, LightReactionSeconds; HeelTrendSeconds, while a sheet in the
		 * hand on a dinghy or a beach cat answers the heel at once), makes an
		 * adjustment when what they see is off by more than a dead band (degrees of the sail's angle at the boom or clew),
		 * moving at the sheet's own rate until it is close, and otherwise only creeps it in or out.
		 */
		bool bHands = true;            // false: ideal trim, every step at the target (the reference polars, as a VPP trims)
		double ReactionSeconds = 1.5;
		double LightReactionSeconds = 0.2; // in light air, LightAirKnots and under, blended to ReactionSeconds by BreezeKnots
		double LightAirKnots = 8.0;
		double BreezeKnots = 14.0;
		double HeelTrendSeconds = 0.5; // at a 6 m waterline; longer boats as the square root of their waterline
		double HandHeelTrendSeconds = 0.0;  // a sheet in the hand (under HandSheetMassKg, or a dinghy sailor): felt at once
		double HandSheetMassKg = 500.0;
		double LightDeadBandDeg = 0.75; // the dead band in light air, blended to DeadBandDeg by BreezeKnots
		double DeadBandDeg = 2.0;
		double RestSeconds = 1.5;      // in a breeze, after an adjustment the hand rests this long before the next (it creeps
		                               // meanwhile); in light air none
		double CreepDegPerSecond = 1.0; // below the dead band
		double HeelDeadBandDeg = 1.0;  // a keelboat crew eases past the heel limit plus this, trims back below it minus this
		/**
		 * docs/j22-crew-tack/: a keelboat crew hold the main through a tack the helm calls (monohull keelboats; off by default,
		 * the pawn turns it on for the player's boat). The call is the tiller held over to windward (past 0.5) for
		 * CrewTackCallSeconds while she comes up CrewTackCallDeg from where it went over (a luff in a puff is let go sooner);
		 * the main is then held as bHoldMain holds it until she is CrewTackThroughDeg past head to wind, or the helm lets go
		 * before she is through. No backed jib and no carried-over trim: on the J/22 both cost her speed at every wind.
		 */
		bool bCrewTacks = false;
		double CrewTackCallSeconds = 0.6;
		double CrewTackCallDeg = 8.0;
		double CrewTackThroughDeg = 15.0;
	};

	/**
	 * Trims the sails to the apparent wind the way a good crew would: each sail at a target angle of attack,
	 * flattened as the breeze builds, eased and feathered when heel passes a limit, crew hiking.
	 * Used by the polar tests and by the easy difficulty's trim assist.
	 */
	class SAILINGPHYSICS_API FAutoTrim
	{
	public:
		FAutoTrimSettings Settings;
		/**
		 * The helm has called a tack (FStationControls holds it from the call until she settles on the new tack): the main
		 * trimmer holds the main in, no easing for heel, the traveller no further to leeward than the centre, so she heads up
		 * on her weather helm. Eased instead, the main gives her lee helm the rudder cannot beat at the speed she has left.
		 */
		bool bHoldMain = false;

		/** Returns new controls; Tiller and anything not enabled in the settings pass through unchanged. */
		FBoatControls Update(const FBoatModel& Boat, const FBoatControls& Current, double Dt);

		/** Deliberate adjustments the hands have started (moves past the dead band, not the creep), for the tests. */
		int GetAdjustments() const { return Adjustments; }

		/** The crew's tack (Settings.bCrewTacks): true while they hold the main through a called tack (for the tests). */
		bool IsHoldingForTack() const { return CrewTack == 2; }

		/**
		 * Feedback #23: the player eased the mainsheet by hand to Sheet. When the assist takes over again it keeps the main at
		 * least that far out (it still eases further for heel or a wind that goes aft), so a sail eased on purpose is left to
		 * luff instead of being hauled back in. The hold ends when the player trims the main by hand (PlayerTrimmedMain), the
		 * main changes sides (a tack or a gybe), or the apparent wind comes forward EaseHoldReleaseDeg from where it was
		 * (heading up toward a beat). A dinghy rolling to windward is still sheeted in.
		 */
		void PlayerEasedMain(const FBoatModel& Boat, double Sheet);
		void PlayerTrimmedMain() { bEaseHeld = false; }
		/** Ends the held ease if the main has changed sides or the apparent wind has come forward. Update runs it; the step
		 *  job also runs it on the steps where the assist is waiting, so a tack made meanwhile is not forgotten. */
		void CheckHeldEase(const FBoatModel& Boat);
		/** The sheet the player's ease holds the main at, or a negative number when none is held (for the HUD and tests). */
		double GetHeldEase() const { return bEaseHeld ? HeldEase : -1.0; }
		static constexpr double EaseHoldReleaseDeg = 15.0;

		void Reset() { bEaseHeld = false; CrewTack = 0; MainEase = 0.0; SpinEase = 0.0; FeltWind = 0.0; SetUpWind = 0.0; bSensed = false; MainHand = TravelerHand = JibHand = FHand(); bMainSeen = bJibSeen = false; bFoilHikeSet = false; FoilHike = 0.0; }

	private:
		double MainEase = 0.0; // rad, extra ease from heel feedback
		double SpinEase = 0.0;   // spinnaker sheet blown (0..1) when she heels past the limit: how a crew stops a broach
		// A dinghy sailor's feel for a puff (0 until the first update):
		double FeltWind = 0.0;   // m/s, the true wind as the sailor feels it, a reaction time behind
		double SetUpWind = 0.0;  // m/s, the wind the boat is set up for (the last half minute's mean)
		// The trimmers' senses and hands (docs/trimmer-hands/).
		bool bSensed = false;
		double HeelSeen = 0.0, HeelRateSeen = 0.0; // deg, deg/s: the heel's trend
		struct FHand { bool bMoving = false; double Rest = 0.0; };
		FHand MainHand, TravelerHand, JibHand;
		// Each sail's foot angle as the trimmer sees it (rad): its angle of attack over ReactionSeconds, not each roll.
		double MainFootSeen = 0.0, JibFootSeen = 0.0;
		// The crew's tack (Settings.bCrewTacks): 0 none, 1 the helm over (not yet a call), 2 called (the main held); the side
		// she tacks from, the time since the helm went over, and her true wind angle then.
		int CrewTack = 0;
		double CrewTackSide = 0.0, CrewTackTime = 0.0, CrewTackFromDeg = 0.0;
		double ReactionNow = 1.5, DeadBandNow = 2.0, RestNow = 1.5; // this step's (light air to a breeze)
		bool bHandsNow = true;
		mutable int Adjustments = 0;
		bool bMainSeen = false, bJibSeen = false;
		// Feedback #23: the player's own ease, kept (PlayerEasedMain).
		bool bEaseHeld = false;
		double HeldEase = 0.0, HeldEaseAwaDeg = 0.0;
		// docs/moth-physics/: a foiler's sailor balances her with their body (no hull to lean on once she flies).
		bool bFoilHikeSet = false;
		double FoilHike = 0.0;
		int HeldEaseSide = 0;
		/** One hand on a control: a move at the control's rate past the dead band, a creep below it. */
		double Work(FHand& Hand, double Now, double Target, double DegPerUnit, double RateOut, double RateIn, double Dt) const;
		double See(double& Seen, bool& bSeen, double Raw, double Dt) const;
	};

	/** Holds a true wind angle with the tiller. For tests and the AI later. */
	struct SAILINGPHYSICS_API FAutopilot
	{
		double TargetTWADeg = 45.0; // signed: + = wind from starboard
		double Gain = 2.5;          // tiller per radian of heading error
		double RateGain = 1.2;      // tiller per rad/s of yaw rate
		double MaxTiller = 0.6;     // a good helmsman keeps the rudder short of stalling (about 18 degrees)
		bool bKeepShortOfStall = true; // also limit the rudder to just past its stall angle (off for a deliberate hard tack)
		/** A helmsman leans on the tiller against the weather helm, which grows as she heels: rudder degrees per degree
		 *  of heel held in advance, so she does not settle a few degrees above her course. */
		double HelmPerHeel = 0.25;
		/**
		 * docs/gale-tack/: in a sea (Hs 0.5 m or more, not the calibration sea) a helmsman told to tack waits, up to one mean
		 * wave period, for her to be on a back (the waves' slope push along her bow against her: going uphill, SeaTrials'
		 * bins) with way on (forward speed at least TackSpeedShare of her upwind speed, the last 20 s's mean close-hauled),
		 * and holds the old tack's angle meanwhile. On flat water and in lake chop she tacks at once, as before.
		 * docs/maxi-tack-timing/: way on is her upwind speed or more (TackSpeedShare 1.1: over 48 gale tacks the speed at
		 * the call decided whether she kept 40% of it through the wind, the sea's height in the turn did not), and while
		 * she waits she foots TackFootDeg off the old tack's angle for it. Once started, the tack is held through a face
		 * that knocks her back across the wind.
		 */
		bool bTimeTacks = true;
		double TackSpeedShare = 1.1;
		double TackFootDeg = 10.0;
		/**
		 * docs/tack-timing/: the helm looks at the sea she is sailing into (the waves are exactly predictable: FWaveField::Sample
		 * at a later time). Ready to tack by the rule above, she still waits (within the same period) if her bow would come
		 * through the wind into a face: the slope she would climb along the wind's direction over the seconds she spends
		 * head to wind (from TackTurnSeconds after the start) over TackLookMaxFace. In the same seas as bTimeTacks (Hs 0.5 m+,
		 * not the calibration sea).
		 */
		bool bTackLookAhead = true;
		double TackLookMaxFace = 0.04;
		/** Seconds from the helm going over to her bow head to wind, at a true wind angle: her turn rate by her length. */
		static double TackTurnSeconds(const FBoatConfig& Config, double TwaDeg);
		/** The slope she would climb head to wind if she started the tack Delay s from now (for the tests). */
		double TackFaceAhead(const FBoatModel& Boat, double Delay) const;
		/**
		 * docs/hobie-run/: the run guard. With the wind field given, a target deeper than 180 - margin is held at it: the
		 * margin is ByTheLeeMarginDeg, plus ByTheLeePerGust per unit of the gustiness where she is (GustIntensity and the
		 * puffs, times the shelter's GustScaleAt), plus RunMarginPerSpeedShare per unit of her speed over the true wind's
		 * past 0.25 (a fast cat's weak apparent wind from astern swings across with any wobble), 40 at most. On a run she
		 * steers with RunGainShare of the gain and bears away by RunBearAwayMax of tiller at most (a hard bear-away rolls a
		 * cat to windward); past 175 deg, by the lee, or with the apparent wind deep (past 168) she heads up 10 deg more at
		 * twice the gain. A gybe she is told to make (the target moved to the other side) goes through untouched. Without
		 * the wind (the calibrated polars, scenarios, sea trials, the traffic AI for now) nothing changes.
		 */
		const FWindField* Wind = nullptr;
		double ByTheLeeMarginDeg = 5.0;
		double ByTheLeePerGust = 80.0;
		/** With the guard on a run: the share of Gain she steers with, and the most tiller she bears away with. */
		double RunGainShare = 0.5;
		/** Degrees more margin per unit of her speed over the true wind's past 0.25 (to 0.6). */
		double RunMarginPerSpeedShare = 60.0;
		double RunBearAwayMax = 0.08;

		/**
		 * docs/moth-physics/: a foiler's helm steers her under the rig, as a cyclist steers under a fall: heeling to leeward
		 * past the heel the sailor flies her at, bear away; to windward, head up. Tiller per radian of that heel error, and
		 * the roll rate's lead (s). Off the foils the hull carries her and this fades out.
		 */
		double FoilSteerGain = 1.5;
		double FoilSteerLead = 0.3;

		double Update(const FBoatModel& Boat) const;
		/** The margin from dead downwind (deg) the run guard keeps at a point, for the wind given (ByTheLeeMarginDeg without). */
		double RunMarginDeg(double X, double Y) const;
		/** In a gybe she was told to make, until she is round (with the wind given): the crew sheet the main in for it
		 *  (FAutoTrim::bHoldMain), and a multihull turns no faster than GybeTillerMax lets her (docs/ai-gybe/). */
		bool IsGybing() const { return bGybeOrdered; }
		double GybeTillerMax = 0.25;
		/**
		 * docs/wave-steering/: steering to the waves (off by default: the polars, scenarios and sea trials sail a course; the
		 * AI and Easy mode's helm turn it on). In a sea (Hs 0.3 m or more, not the calibration sea) the helm bears away while
		 * the slope pushes her downhill and heads up while she climbs: down a following sea's face to ride it and up on its
		 * back for speed (upwind the slope comes too late to meet a head sea's face). The swing is WaveSteerDeg x the slope she feels
		 * (FBoatTelemetry::WaveSlopeSurge over her weight, seen over WaveSteerSeconds) over WaveSteerSlope, at most
		 * WaveSteerDeg, on |TWA| (the run guard still caps it); off the wind only (from 70 deg), not in a tack.
		 * WaveSteerDegFor gives each class its swing: a dinghy's helm works every wave, a maxi hardly turns for them.
		 */
		bool bWaveSteering = false;
		double WaveSteerDeg = -1.0;     // -1: WaveSteerDegFor the boat
		double WaveSteerSlope = 0.03;
		double WaveSteerSeconds = 0.25;
		static double WaveSteerDegFor(const FBoatConfig& Config);
		/** The swing the helm steered last step (deg on |TWA|, + = bearing away), for the tests and the Easy helm. */
		double GetWaveSteer() const { return WaveSteerNow; }
		/** The swing it would steer now for Boat (updates the slope it has seen): what the Easy helm nudges the tiller by. */
		double WaveSteerFor(const FBoatModel& Boat, double TwaDeg, double Dt) const;
		/** docs/ilca-tiller/: the most the tiller moves a second (of its travel) while the rudder is clear of the water, on boats
		 *  under AirborneTillerMassKg. */
		double AirborneTillerRate = 0.3;
		double AirborneTillerMassKg = 500.0;

	private:
		// The helm's own sense of the boat (Update is called every step): her upwind speed, and a tack she is waiting to start.
		mutable double UpwindSpeed = -1.0, LastTime = -1.0, TackAskedAt = -1.0;
		mutable bool bTackGo = false;
		mutable double LastTiller = -10.0; // the last tiller given (-10: none yet)
		mutable double SlopeSeen = 0.0, SlopeMean = 0.0, WaveSteerNow = 0.0; // docs/wave-steering/
		mutable double TackOrderSide = 0.0; // the side the target was on when the wait (or the tack) began
		mutable double TackLookAt = -1.0; mutable bool bTackLookGo = false; // docs/tack-timing/: the look's last decision (10 Hz)
		// The run guard: the side the target was on last step, and a gybe she was told to make (until she is round).
		mutable double LastTargetSide = 0.0;
		mutable bool bGybeOrdered = false;
	};
}

#include "Wildlife.h"
#include "MiniJson.h"
#include <algorithm>
#include <cmath>

namespace Sailing
{
	namespace
	{
		constexpr double kPi = 3.14159265358979323846;
		constexpr double kTwoPi = 2.0 * kPi;
		constexpr double kG = 9.81;
		constexpr double kPathStep = 0.2;        // seconds between the leader's track points
		constexpr size_t kPathPoints = 220;      // 44 s of track: the longest line's tail
		constexpr int kMaxMembers = 40;          // a flock drawn bigger than this is drawn as 40 (rafts of 800 franklins)
		static_assert(kMaxMembers < 256, "FBirdDraw::Key keeps a member's place in 8 bits");
		constexpr double kCloseInSpeed = 1.5;   // a bird flies to its slot at most this many times as fast as its flock
		constexpr double kFadeSeconds = 3.0;
		constexpr double kRefreshSeconds = 5.0;  // how often the expected counts are worked out again
		constexpr double kCatchUpSeconds = 25.0; // a shortfall in a bird's flocks is made up over about this long
		// Fewer and more natural (Bean Dec 5: "flocks flying by the ship in galveston every few minutes ... randomize it
		// more, make it more natural"; docs/wildlife-1/README.md, "Busy spells and quiet stretches"). Every number here is a
		// tuning knob.
		constexpr double kPassShare = 0.3;       // share of travelling flocks whose first goal is beside the player's boat ...
		constexpr double kPassMinM = 50.0;       // ... how far off her side they pass ...
		constexpr double kPassMaxM = 180.0;
		constexpr double kPassGapMeanS = 360.0;  // ... and after one is sent her way the next waits this long on average
		constexpr double kPassGapMinS = 120.0;   //     (an exponential gap past this floor: some close together, some long)
		// Busy spells and lulls: each bird's expected flocks rise and fall with a slow tide, part shared by every bird (the
		// whole sky goes quiet, or a feeding frenzy brings several kinds), part its own (the mix changes). Three waves with
		// periods drawn from these ranges (s) and weights, on the sim's local clock; the tide is 1 + kTideDepth x the sum
		// (about -1..1), held within kTideMin..kTideMax, so a deep trough is minutes with next to nothing about.
		constexpr double kTidePeriodLo[3] = { 1500.0, 600.0, 240.0 };
		constexpr double kTidePeriodHi[3] = { 3000.0, 1200.0, 480.0 };
		constexpr double kTideWeight[3] = { 1.0, 0.7, 0.5 };
		constexpr double kTideShared = 0.65;
		constexpr double kTideDepth = 1.15;
		constexpr double kTideMin = 0.06, kTideMax = 1.9;
		// Away from the shore a bird that isn't a seabird is scarcer: its habitat 2 km and more off counts this much, 5 km
		// and more this much (gannets, shearwaters and the like, whose tables name offshore water, count in full).
		constexpr double kOffshoreAreaWeight = 0.5, kFarOffshoreAreaWeight = 0.25;
		// When the tide falls the flocks over the count drift off sooner: a bird kDrainOver times over its expected count
		// (and a flock over) sends one flying flock on its way about every kDrainSeconds.
		constexpr double kDrainOver = 1.35;
		constexpr double kDrainSeconds = 40.0;
		constexpr double kRefPixel = 1.0 / 960.0;   // BirdSeenScale's reference pixel: 2 tan(45 deg) / 1920 (rad)
		constexpr double kRestLife = 600.0, kCircleLife = 240.0, kTravelLife = 180.0;   // mean stays (s), by what they start doing
		// A raft a boat is sailing at waits for her: one whose stay runs out while a boat inside kWaitAheadM is headed to pass
		// within its flush distance plus kWaitLaneM stays on (looked at again every kWaitSeconds), so it lifts when she gets
		// there. Without it, at 2.5 kn a raft 400 m off left first about 4 times in 10 (Nov 26 reel rehearsal).
		constexpr double kWaitAheadM = 500.0;
		constexpr double kWaitLaneM = 60.0;
		constexpr double kWaitSeconds = 15.0;
		constexpr double kPlacedLife = 1e9;      // a placed raft (-SailingBirdRaft) stays until a boat flushes it
		// docs/wildlife-perch/: the share of a perching bird's new flocks that take a free perch in their band, when there is one
		// (cormorants drying their wings on a channel marker, pelicans and terns on the piles, an osprey on a light)
		constexpr double kPerchShare = 0.35;

		double WrapPi(double A)
		{
			while (A > kPi) A -= kTwoPi;
			while (A < -kPi) A += kTwoPi;
			return A;
		}
		double Clamp01(double X) { return X < 0.0 ? 0.0 : (X > 1.0 ? 1.0 : X); }
		double Smooth(double Edge0, double Edge1, double X)
		{
			const double T = Clamp01((X - Edge0) / (Edge1 - Edge0));
			return T * T * (3.0 - 2.0 * T);
		}
		/** A standard normal from two uniforms (Box-Muller). */
		double Normal(FPortableRandom& R)
		{
			const double U1 = std::max(1e-12, R.Uniform01());
			const double U2 = R.Uniform01();
			return std::sqrt(-2.0 * std::log(U1)) * std::cos(kTwoPi * U2);
		}
		double Exponential(FPortableRandom& R, double Mean) { return -Mean * std::log(std::max(1e-12, 1.0 - R.Uniform01())); }

		// Wingbeats (StepWings; start values, to check against video as the flight styles were). The downstroke takes a
		// little more of each beat than the upstroke cruising, about even at take-off. A bird's own rate is within 6% of its
		// species', each beat within 4% of that and its depth within 8% (radar tracks of cruising migrants show the rate
		// wandering by about 1 Hz in 10). Bouts ease in and out over about a third of a beat.
		constexpr double kDownShareCruise = 0.58, kDownShareEffort = 0.52;
		constexpr double kAmpEasePerBeat = 2.5;      // the beat's depth changes by at most this much a beat
		constexpr double kTakeOffRate = 1.15;        // take-off beats are this much faster than cruising and full depth
		constexpr double kLiftGlide = 5.0;           // in rising air (circling high) glides are this many times longer
		constexpr double kLineGlide = 1.5;           // a bird in a line glides this much longer, waiting for the wave from ahead
		constexpr double kLiftCircleUpM = 40.0;      // flocks circling at least this high ride rising air (thermals) ...
		constexpr double kLiftFromM = 15.0;          // ... once a bird is this high
		constexpr double kMaxDescentMs = 2.0;        // a flock leaves a height no faster than this (a glide down, not a drop)

		// Phase 2c: roost flights, shelter from storms, migrant passes. Their random numbers are hashes of the flock's seed (or
		// the run's and the frame's), apart from the flocks' streams, so a flock that makes no trip is laid as before.
		constexpr double kRoostShare = 0.8;          // share of a roosting bird's new flocks on the commute at its height
		constexpr double kRoostLandShare = 0.5;      // share of gulls' evening flights that come down on the water ahead
		constexpr double kMigrantFillSeconds = 400.0; // a pass crosses the band in about this long (the first fill's share)
		double TripRand(uint64_t Seed, uint64_t Salt)
		{
			return double(HashCombine(HashCombine(Seed, 0x7219ull), Salt) >> 11) * (1.0 / 9007199254740992.0);
		}
		/** The height a trip flies at over the water (m): roost flights well up, migrants high (pelicans highest). */
		void TripHeight(EBirdStyle S, bool bMigrant, double& Lo, double& Hi)
		{
			switch (S)
			{
			case EBirdStyle::HeavyGlider: Lo = bMigrant ? 150.0 : 15.0; Hi = bMigrant ? 450.0 : 60.0; return;
			case EBirdStyle::FlapHang:    Lo = bMigrant ? 60.0 : 25.0;  Hi = bMigrant ? 250.0 : 90.0; return;
			case EBirdStyle::FastLow:     Lo = bMigrant ? 40.0 : 8.0;   Hi = bMigrant ? 150.0 : 35.0; return;
			case EBirdStyle::Wading:      Lo = bMigrant ? 80.0 : 15.0;  Hi = bMigrant ? 250.0 : 50.0; return;
			case EBirdStyle::HoverPlunge: Lo = bMigrant ? 40.0 : 10.0;  Hi = bMigrant ? 150.0 : 40.0; return;
			case EBirdStyle::Raft:        Lo = bMigrant ? 80.0 : 10.0;  Hi = bMigrant ? 300.0 : 40.0; return;
			default:                      Lo = bMigrant ? 60.0 : 10.0;  Hi = bMigrant ? 200.0 : 40.0; return;
			}
		}
		/** A trip's formation: cormorants and pelicans in lines and vees, gulls in loose vees, ducks in vees, herons in lines. */
		EBirdFormation TripFormation(EBirdStyle S, int Count, double U, EBirdFormation Usual)
		{
			switch (S)
			{
			case EBirdStyle::FastLow:
			case EBirdStyle::HeavyGlider: return Count >= 6 && U < 0.5 ? EBirdFormation::Vee : EBirdFormation::Line;
			case EBirdStyle::FlapHang:    return Count >= 6 && U < 0.6 ? EBirdFormation::Vee : EBirdFormation::Loose;
			case EBirdStyle::Wading:      return Count >= 3 ? EBirdFormation::Line : EBirdFormation::Loose;
			case EBirdStyle::Raft:        return EBirdFormation::Vee;
			default:                      return Usual == EBirdFormation::Circle ? EBirdFormation::Loose : Usual;
			}
		}

		// Boats (BoatKeepOutRadius; Bean Dec 2: birds flew right through the sails). A flock flying lower than kAvoidOverM over
		// a boat's top turns away from her when it would come within its passing distance of her room in the next
		// kAvoidLookS seconds (or is within kAvoidReactM of that already), by the least turn that clears her, at up to
		// kAvoidTurnScale times its usual turn rate; a low circling flock she comes into breaks off and flies away from her.
		// The passing distance is a share of the kind's flush distance (swallows sweep by close), plus the flock's own spread.
		// A bird still in her room (the tail of a long line she sails into) is set back out of it, the last resort.
		constexpr double kAvoidLookS = 8.0;
		constexpr double kAvoidReactM = 12.0;
		constexpr double kAvoidTurnScale = 2.0;
		constexpr double kAvoidOverM = 3.0;
		constexpr double kAvoidMarginRad = 0.06;     // past the edge of what would hit her
		constexpr double kAvoidKeepSideS = 1.5;      // a flock keeps to the side it chose while it turned this recently
		constexpr double kAvoidBowCostRad = 0.6;     // under way, crossing ahead of her bow counts as this much more turning

		/** The directions (radians, north 0, clockwise) that run a point P (from a boat's centre, metres north and east) into
		 *  the capsule of radius R round her centreline (half length Half along the unit H): the arc [Lo, Hi] (Lo the port
		 *  edge, Hi the starboard edge, Hi - Lo under pi), and whether each edge goes round her bow (else her stern). False
		 *  when P is inside it. */
		bool BlockedArc(double PN, double PE, double HN, double HE, double Half, double R, double& Lo, double& Hi, bool& bLoBow, bool& bHiBow)
		{
			double Ref = 0.0;
			for (int I = 0; I < 2; ++I)
			{
				const double S = I == 0 ? 1.0 : -1.0;
				const double EN = S * Half * HN - PN, EE = S * Half * HE - PE;
				const double D = std::sqrt(EN * EN + EE * EE);
				if (D <= R) return false;
				const double Theta = std::atan2(EE, EN);
				const double Alpha = std::asin(std::min(1.0, R / D));
				if (I == 0) { Ref = Theta; Lo = Theta - Alpha; Hi = Theta + Alpha; bLoBow = bHiBow = true; }
				else
				{
					const double T = Ref + WrapPi(Theta - Ref);
					if (T - Alpha < Lo) { Lo = T - Alpha; bLoBow = false; }
					if (T + Alpha > Hi) { Hi = T + Alpha; bHiBow = false; }
				}
			}
			// inside the straight part between the ends
			const double Along = std::max(-Half, std::min(Half, PN * HN + PE * HE));
			const double XN = PN - Along * HN, XE = PE - Along * HE;
			return XN * XN + XE * XE > R * R;
		}

		/** The heading at air speed S, drifting (DN, DE) with the wind, that takes a bird along the unit (UN, UE) relative to a
		 *  boat moving at (VN, VE); when it is too slow for that, straight along it. */
		double HeadingRelativeTo(double UN, double UE, double S, double DN, double DE, double VN, double VE)
		{
			// S h = L u + c, with c = the boat's velocity less the drift and |h| = 1: the larger root L of L^2 + 2 L u.c + c.c = S^2
			const double CN = VN - DN, CE = VE - DE;
			const double UC = UN * CN + UE * CE;
			const double Disc = UC * UC - (CN * CN + CE * CE) + S * S;
			if (Disc < 0.0) return std::atan2(UE, UN);
			const double L = -UC + std::sqrt(Disc);
			if (L <= 0.0) return std::atan2(UE, UN);
			return std::atan2(L * UE + CE, L * UN + CN);
		}

		/** A bird's own random numbers (wingbeats and glides), apart from its flock's stream, so adding them moved no flock. */
		double WingRand(uint64_t FlockSeed, size_t K, uint32_t& Draws)
		{
			return double(HashCombine(HashCombine(FlockSeed, uint64_t(K) + 0x5157ull), uint64_t(++Draws)) >> 11) * (1.0 / 9007199254740992.0);
		}

		FBirdStyleParams MakeStyle(EBirdStyle S)
		{
			FBirdStyleParams P;
			switch (S)
			{
			case EBirdStyle::HeavyGlider:   // pelicans: about 45 km/h, a few slow beats then a glide (as far as their height allows)
				P.CruiseMs = 12.5; P.BeatHz = 1.5; P.RefSpanM = 2.4; P.BeatsMin = 3; P.BeatsMax = 8; P.GlideMinS = 1.5; P.GlideMaxS = 5.0;
				P.GlideRatio = 12.0; P.StrokeAmp = 0.7; P.CircleMinS = 60.0; P.CircleMaxS = 240.0; P.AltMinM = 1.0; P.AltMaxM = 4.0;
				P.SpacingSpans = 1.2; P.Formation = EBirdFormation::Line; P.CircleShare = 0.25; P.CircleRadiusM = 60.0; P.CircleAltM = 120.0;
				P.TurnRateDeg = 20.0; P.Wander = 0.05; P.FlocksPerKm2 = 0.12; P.FlushM = 80.0; P.VeeShare = 0.3;
				break;
			case EBirdStyle::FlapHang:      // gulls: about 35 km/h, about 3 beats a second, hang in the wind
				P.CruiseMs = 9.7; P.BeatHz = 3.0; P.RefSpanM = 1.1; P.BeatsMin = 6; P.BeatsMax = 16; P.GlideMinS = 0.5; P.GlideMaxS = 2.5;
				P.GlideRatio = 10.0; P.StrokeAmp = 0.75; P.CircleMinS = 30.0; P.CircleMaxS = 150.0; P.AltMinM = 3.0; P.AltMaxM = 15.0;
				P.SpacingSpans = 3.0; P.Formation = EBirdFormation::Loose; P.CircleShare = 0.2; P.CircleRadiusM = 30.0; P.CircleAltM = 20.0;
				P.TurnRateDeg = 45.0; P.Wander = 0.25; P.FlocksPerKm2 = 0.5; P.RestShare = 0.35; P.FlushM = 30.0;
				P.FlightAfterFlushM = 200.0;
				break;
			case EBirdStyle::HoverPlunge:   // terns, osprey, gannets: circle a feeding spot, dive from 5 to 20 m
				P.CruiseMs = 9.0; P.BeatHz = 3.5; P.RefSpanM = 1.0; P.BeatsMin = 8; P.BeatsMax = 20; P.GlideMinS = 0.4; P.GlideMaxS = 1.5;
				P.GlideRatio = 9.0; P.StrokeAmp = 0.85; P.CircleMinS = 30.0; P.CircleMaxS = 120.0; P.AltMinM = 5.0; P.AltMaxM = 20.0;
				P.SpacingSpans = 4.0; P.Formation = EBirdFormation::Loose; P.CircleShare = 0.6; P.CircleRadiusM = 25.0; P.CircleAltM = 12.0;
				P.TurnRateDeg = 60.0; P.Wander = 0.2; P.FlocksPerKm2 = 0.25; P.FlushM = 30.0;
				break;
			case EBirdStyle::FastLow:       // cormorants, shags: about 55 km/h, rapid beats, a metre off the water
				P.CruiseMs = 15.0; P.BeatHz = 5.0; P.RefSpanM = 1.15; P.StrokeAmp = 0.8; P.AltMinM = 0.7; P.AltMaxM = 2.5;
				P.SpacingSpans = 1.5; P.Formation = EBirdFormation::Line; P.TurnRateDeg = 25.0; P.Wander = 0.03;
				P.FlocksPerKm2 = 0.2; P.RestShare = 0.3; P.FlushM = 50.0; P.VeeShare = 0.5;
				break;
			case EBirdStyle::Shearing:      // shearwaters: banked arcs over the wave tops, stiff wings
				P.CruiseMs = 11.0; P.BeatHz = 4.0; P.RefSpanM = 1.0; P.BeatsMin = 2; P.BeatsMax = 5; P.GlideMinS = 1.0; P.GlideMaxS = 4.0;
				P.GlideRatio = 14.0; P.StrokeAmp = 0.6; P.AltMinM = 0.5; P.AltMaxM = 6.0;
				P.SpacingSpans = 6.0; P.Formation = EBirdFormation::Loose; P.TurnRateDeg = 50.0; P.Wander = 0.15;
				P.FlocksPerKm2 = 0.18; P.RestShare = 0.2; P.FlushM = 40.0;
				break;
			case EBirdStyle::Soaring:       // vultures, frigatebirds, raptors: circling high, almost no wingbeats
				P.CruiseMs = 11.0; P.BeatHz = 1.5; P.RefSpanM = 1.7; P.BeatsMin = 2; P.BeatsMax = 4; P.GlideMinS = 10.0; P.GlideMaxS = 40.0;
				P.GlideRatio = 0.0; P.StrokeAmp = 0.6; P.CircleMinS = 120.0; P.CircleMaxS = 480.0; P.AltMinM = 80.0; P.AltMaxM = 400.0;
				P.SpacingSpans = 20.0; P.Formation = EBirdFormation::Circle; P.CircleShare = 0.85; P.CircleRadiusM = 60.0; P.CircleAltM = 200.0;
				P.TurnRateDeg = 25.0; P.Wander = 0.05; P.FlocksPerKm2 = 0.06;
				break;
			case EBirdStyle::Wading:        // herons, egrets: stand in the shallows; slow deep beats when flushed, about 35 km/h
				P.CruiseMs = 9.7; P.BeatHz = 2.2; P.RefSpanM = 1.5; P.StrokeAmp = 0.9; P.AltMinM = 3.0; P.AltMaxM = 12.0;
				P.SpacingSpans = 3.0; P.Formation = EBirdFormation::Loose; P.TurnRateDeg = 30.0; P.Wander = 0.05;
				P.FlocksPerKm2 = 0.6; P.RestShare = 0.9; P.FlushM = 80.0; P.FlightAfterFlushM = 200.0;
				break;
			case EBirdStyle::Insect:        // swallows, martins, swifts: fast and jerky, low over the water
				P.CruiseMs = 9.0; P.BeatHz = 7.0; P.RefSpanM = 0.4; P.BeatsMin = 3; P.BeatsMax = 8; P.GlideMinS = 0.2; P.GlideMaxS = 0.8;
				P.GlideRatio = 6.0; P.StrokeAmp = 0.9; P.CircleMinS = 20.0; P.CircleMaxS = 90.0; P.AltMinM = 1.0; P.AltMaxM = 6.0;
				P.SpacingSpans = 4.0; P.Formation = EBirdFormation::Loose; P.CircleShare = 0.7; P.CircleRadiusM = 30.0; P.CircleAltM = 5.0;
				P.TurnRateDeg = 180.0; P.Wander = 0.8; P.FlocksPerKm2 = 0.4;
				break;
			case EBirdStyle::Raft:          // ducks, coots: sit in rafts, flush ahead of the bow, fly low and fast
				P.CruiseMs = 16.0; P.BeatHz = 6.0; P.RefSpanM = 0.7; P.StrokeAmp = 0.85; P.AltMinM = 1.0; P.AltMaxM = 6.0;
				P.SpacingSpans = 1.5; P.Formation = EBirdFormation::Vee; P.TurnRateDeg = 30.0; P.Wander = 0.05;
				P.FlocksPerKm2 = 0.3; P.RestShare = 0.85; P.FlushM = 60.0; P.FlightAfterFlushM = 350.0;
				break;
			default: break;
			}
			return P;
		}
	}

	namespace
	{
		/** A flock's mean stay in the band, from the mix of what its flocks start doing. */
		double MeanStaySeconds(EBirdStyle S)
		{
			const FBirdStyleParams& P = BirdStyleParams(S);
			return P.RestShare * kRestLife + (1.0 - P.RestShare) * (P.CircleShare * kCircleLife + (1.0 - P.CircleShare) * kTravelLife);
		}
	}

	const char* BirdStyleName(EBirdStyle S)
	{
		static const char* Names[] = { "heavy_glider", "flap_hang", "hover_plunge", "fast_low", "shearing", "soaring", "wading", "insect", "raft" };
		return int(S) < int(EBirdStyle::Count) ? Names[int(S)] : "?";
	}

	bool BirdStyleFromKey(const std::string& Key, EBirdStyle& Out)
	{
		for (int I = 0; I < int(EBirdStyle::Count); ++I)
		{
			if (Key == BirdStyleName(EBirdStyle(I))) { Out = EBirdStyle(I); return true; }
		}
		return false;
	}

	const FBirdStyleParams& BirdStyleParams(EBirdStyle S)
	{
		static const FBirdStyleParams Styles[] = {
			MakeStyle(EBirdStyle::HeavyGlider), MakeStyle(EBirdStyle::FlapHang), MakeStyle(EBirdStyle::HoverPlunge),
			MakeStyle(EBirdStyle::FastLow), MakeStyle(EBirdStyle::Shearing), MakeStyle(EBirdStyle::Soaring),
			MakeStyle(EBirdStyle::Wading), MakeStyle(EBirdStyle::Insect), MakeStyle(EBirdStyle::Raft) };
		return Styles[int(S) < int(EBirdStyle::Count) ? int(S) : 0];
	}

	double BirdBeatHz(EBirdStyle S, double SpanM)
	{
		const FBirdStyleParams& P = BirdStyleParams(S);
		const double Scale = std::sqrt(P.RefSpanM / std::max(0.05, SpanM));
		return P.BeatHz * std::max(0.7, std::min(1.4, Scale));
	}

	double StrokePhase(double Beat, double DownShare)
	{
		// the materials' wing is up at phase 0.25 and down at 0.75: the downstroke runs 0.25 -> 0.75 over DownShare of the
		// beat, the upstroke 0.75 -> 1.25 over the rest (at the top and bottom the wing stands still, so the change of pace
		// there shows no kink)
		const double D = std::max(0.2, std::min(0.8, DownShare));
		const double U = Beat - std::floor(Beat);
		const double Ph = U < D ? 0.25 + 0.5 * U / D : 0.75 + 0.5 * (U - D) / (1.0 - D);
		return Ph - std::floor(Ph);
	}

	uint32_t HabitatBits(const std::vector<std::string>& Words)
	{
		struct FWord { const char* W; uint32_t B; };
		static const FWord Map[] = {
			{"open_water", HabOpenWater}, {"bay", HabOpenWater}, {"calm_water", HabOpenWater}, {"low_over_water", HabOpenWater},
			{"passage", HabChannel}, {"channel", HabChannel},
			{"offshore", HabOffshore}, {"far_offshore", HabFarOffshore},
			{"shallows", HabShallows}, {"flats", HabShallows}, {"marsh", HabShallows},
			{"beach", HabShore}, {"surf", HabShore}, {"shore", HabShore}, {"over_shore", HabShore}, {"points", HabShore},
			{"coves", HabShore}, {"islands", HabShore}, {"jetty", HabShore}, {"logs", HabShore},
			{"marina", HabHarbour}, {"harbour", HabHarbour}, {"docks", HabHarbour}, {"boats", HabHarbour}, {"perch", HabHarbour},
			{"roost", HabHarbour},
			{"cliffs", HabCliffs}, {"sky", HabSky} };
		uint32_t Out = 0;
		for (const std::string& W : Words)
		{
			for (const FWord& M : Map) if (W == M.W) Out |= M.B;
		}
		return Out ? Out : uint32_t(HabOpenWater);
	}

	// ---- the table -------------------------------------------------------------------------------------------------

	bool FWildlifeTable::LoadText(const std::string& Json, std::string* OutError)
	{
		using MiniJson::FValue;
		*this = FWildlifeTable();
		FValue Root;
		std::string Err;
		if (!MiniJson::FReader(Json).Read(Root, Err) || Root.Type != FValue::EType::Object)
		{
			if (OutError) *OutError = Err.empty() ? std::string("not a JSON object") : Err;
			return false;
		}
		World = MiniJson::String(Root.Get("world"));
		if (const FValue* B = Root.Get("box"))
		{
			if (B->Type == FValue::EType::Array && B->Items.size() == 4)
			{
				for (int I = 0; I < 4; ++I) Box[I] = MiniJson::Number(&B->Items[size_t(I)], 0.0);
			}
		}
		const FValue* Rows = Root.Get("species");
		if (!Rows || Rows->Type != FValue::EType::Array)
		{
			if (OutError) *OutError = "no species list";
			return false;
		}
		for (const FValue& R : Rows->Items)
		{
			if (R.Type != FValue::EType::Object) continue;
			if (MiniJson::String(R.Get("kind")) != "bird")
			{
				++OtherAnimals;
				// water life (Phase 2): fish, turtles, sharks and rays; pods and whales wait for Phases 3 and 4
				FWaterAnimal Row;
				if (!WaterStyleFromKey(MiniJson::String(R.Get("style")), Row.Style)) continue;
				Row.Id = MiniJson::String(R.Get("id"));
				Row.Name = MiniJson::String(R.Get("name"));
				Row.Kind = MiniJson::String(R.Get("kind"));
				Row.SizeM = MiniJson::Number(R.Get("size_m"), 0.5);
				const FValue* M = R.Get("months");
				if (!M || M->Type != FValue::EType::Array || M->Items.size() != 12)
				{
					if (OutError) *OutError = Row.Id + ": months must hold 12 weights";
					return false;
				}
				for (int I = 0; I < 12; ++I) Row.Months[I] = MiniJson::Number(&M->Items[size_t(I)], 0.0);
				std::vector<std::string> Words;
				if (const FValue* H = R.Get("habitats"))
				{
					for (const FValue& W : H->Items) Words.push_back(MiniJson::String(&W));
				}
				Row.Habitats = HabitatBits(Words);
				const std::string Act = MiniJson::String(R.Get("activity"));
				if (!Act.empty()) Row.Activity = Act;
				if (const FValue* G = R.Get("group"))
				{
					Row.GroupTypical = std::max(1, int(MiniJson::Number(G->Get("typical"), 1.0)));
					Row.GroupP90 = std::max(Row.GroupTypical, int(MiniJson::Number(G->Get("p90"), double(Row.GroupTypical))));
				}
				Row.bRare = MiniJson::Bool(R.Get("rare"), false);
				Row.Water = MiniJson::String(R.Get("water"));
				WaterLife.push_back(Row);
				continue;
			}
			FWildBird Row;
			Row.Id = MiniJson::String(R.Get("id"));
			Row.Name = MiniJson::String(R.Get("name"));
			if (!BirdStyleFromKey(MiniJson::String(R.Get("style")), Row.Style))
			{
				if (OutError) *OutError = Row.Id + ": unknown bird style " + MiniJson::String(R.Get("style"));
				return false;
			}
			Row.SizeM = MiniJson::Number(R.Get("size_m"), 1.0);
			Row.FlushM = MiniJson::Number(R.Get("flush_m"), 0.0);
			const FValue* M = R.Get("months");
			if (!M || M->Type != FValue::EType::Array || M->Items.size() != 12)
			{
				if (OutError) *OutError = Row.Id + ": months must hold 12 weights";
				return false;
			}
			for (int I = 0; I < 12; ++I) Row.Months[I] = MiniJson::Number(&M->Items[size_t(I)], 0.0);
			std::vector<std::string> Words;
			if (const FValue* H = R.Get("habitats"))
			{
				for (const FValue& W : H->Items) Words.push_back(MiniJson::String(&W));
			}
			Row.Habitats = HabitatBits(Words);
			for (const std::string& W : Words) Row.bPerches |= W == "perch";
			const std::string Act = MiniJson::String(R.Get("activity"));
			if (!Act.empty()) Row.Activity = Act;
			if (const FValue* G = R.Get("group"))
			{
				Row.GroupTypical = std::max(1, int(MiniJson::Number(G->Get("typical"), 1.0)));
				Row.GroupP90 = std::max(Row.GroupTypical, int(MiniJson::Number(G->Get("p90"), double(Row.GroupTypical))));
			}
			Row.bRare = MiniJson::Bool(R.Get("rare"), false);
			Row.Water = MiniJson::String(R.Get("water"));
			Birds.push_back(Row);
		}
		return true;
	}

	const FWildBird* FWildlifeTable::Find(const std::string& Id) const
	{
		for (const FWildBird& B : Birds) if (B.Id == Id) return &B;
		return nullptr;
	}

	const FWaterAnimal* FWildlifeTable::FindWater(const std::string& Id) const
	{
		for (const FWaterAnimal& A : WaterLife) if (A.Id == Id) return &A;
		return nullptr;
	}

	const char* WaterStyleName(EWaterStyle S)
	{
		static const char* Names[] = { "school", "jumper", "fin", "head" };
		return int(S) < int(EWaterStyle::Count) ? Names[int(S)] : "?";
	}

	bool WaterStyleFromKey(const std::string& Key, EWaterStyle& Out)
	{
		for (int I = 0; I < int(EWaterStyle::Count); ++I)
		{
			if (Key == WaterStyleName(EWaterStyle(I))) { Out = EWaterStyle(I); return true; }
		}
		return false;
	}

	// ---- the day ---------------------------------------------------------------------------------------------------

	double ActivityAt(const std::string& Activity, double LocalHour, double Elev)
	{
		const bool bEvening = LocalHour >= 14.0;
		const double Day = Smooth(-6.0, -1.0, Elev);                  // 0 at night, 1 by sunrise
		const double LowSun = Day * (1.0 - Smooth(10.0, 20.0, Elev));  // dawn and dusk light
		if (Activity == "dawn_dusk") return 0.05 + 0.45 * Day + 0.8 * LowSun;
		if (Activity == "day_dusk") return 0.05 + 0.95 * Day + (bEvening ? 0.5 * LowSun : 0.0);
		if (Activity == "day_roost_dusk") return 0.1 + 0.9 * Day + (bEvening ? 0.5 * LowSun : 0.0);
		if (Activity == "midday_soaring")
		{
			// thermals: from about 10 am to 5 pm with the sun up past about 25 degrees
			const double Hours = Smooth(9.5, 10.5, LocalHour) * (1.0 - Smooth(16.5, 17.5, LocalHour));
			return 0.02 + 0.13 * Day + 0.85 * Hours * Smooth(20.0, 30.0, Elev);
		}
		if (Activity == "warm_day") return Day * (0.5 + 0.5 * Smooth(15.0, 25.0, Elev));
		if (Activity == "day_rafts_dusk_calls_night") return 0.3 + 0.5 * Day + 0.4 * LowSun;
		return 0.02 + 0.98 * Day;   // "day"
	}

	double WeatherFactor(EBirdStyle Style, const FWildlifeConditions& C)
	{
		double F = 1.0;
		if (C.RainMmH > 0.2) F *= C.RainMmH > 4.0 ? 0.25 : 0.5;
		if (C.WindKn > 20.0) F *= std::max(0.25, 1.0 - (C.WindKn - 20.0) / 15.0);
		switch (Style)
		{
		case EBirdStyle::Soaring:   // thermals need sun and light wind
			F *= Smooth(10.0, 25.0, C.SunElevationDeg) * (1.0 - 0.9 * Smooth(12.0, 18.0, C.WindKn));
			if (C.RainMmH > 0.2) F *= 0.2;
			break;
		case EBirdStyle::Insect:    // insects stay down in rain and wind
			if (C.RainMmH > 0.2) F *= 0.4;
			F *= 1.0 - 0.5 * Smooth(12.0, 20.0, C.WindKn);
			break;
		case EBirdStyle::Shearing:  // shearwaters like a breeze
			F *= 0.8 + 0.3 * Smooth(6.0, 15.0, C.WindKn);
			break;
		default: break;
		}
		// Phase 2c: a storm on its way. Its anvil shades out the thermals half an hour ahead (the soaring birds go first); the
		// swallows come out low just ahead of it, after the insects the outflow brings down; most birds go to shelter, and
		// those that sit it out on the water or the bank (ducks, herons) stay put but fewer arrive.
		if (C.FrontAheadM < 1e8)
		{
			const double Warn = StormWarning(C);
			const double Eta = C.FrontAheadM / std::max(1.0, C.FrontSpeedMs);
			switch (Style)
			{
			case EBirdStyle::Soaring:
				F *= C.FrontAheadM >= 0.0 ? Smooth(600.0, 2400.0, Eta) : Smooth(3000.0, 9000.0, -C.FrontAheadM);
				break;
			case EBirdStyle::Insect:
				F *= C.FrontAheadM >= 0.0 ? 1.0 + 0.8 * Warn : 1.0 - 0.7 * Warn;
				break;
			case EBirdStyle::Raft:
			case EBirdStyle::Wading:
				F *= 1.0 - 0.4 * Warn;
				break;
			default:
				F *= 1.0 - 0.8 * Warn;
				break;
			}
		}
		return F;
	}

	double RoostCommuteAt(double LocalHour, double Elev)
	{
		// Cormorants, gulls, pelicans and egrets stream to their roosts from about an hour before sunset (the sun 4 to 12 deg up
		// at these latitudes) into civil dusk, and out again from first light to an hour or so after sunrise.
		if (LocalHour >= 12.0) return (1.0 - Smooth(4.0, 12.0, Elev)) * Smooth(-8.0, -3.0, Elev);
		return -(Smooth(-6.0, -2.0, Elev) * (1.0 - Smooth(6.0, 14.0, Elev)));
	}

	bool CommutesToRoost(const FWildBird& B)
	{
		if (B.Activity == "dawn_dusk") return false;   // skimmers feed at dusk
		if (B.GroupP90 < 2) return false;              // lone hunters (ospreys) roost where they are
		switch (B.Style)
		{
		case EBirdStyle::FastLow: case EBirdStyle::HeavyGlider: case EBirdStyle::FlapHang: case EBirdStyle::Wading:
		case EBirdStyle::HoverPlunge:
			return true;
		default:
			return false;
		}
	}

	double StormWarning(const FWildlifeConditions& C)
	{
		if (!(C.FrontAheadM < 1e8)) return 0.0;
		if (C.FrontAheadM >= 0.0) return 1.0 - Smooth(300.0, 1200.0, C.FrontAheadM / std::max(1.0, C.FrontSpeedMs));
		return 1.0 - Smooth(1500.0, 6000.0, -C.FrontAheadM);
	}

	int MigrationPassage(const FWildBird& B, int Month)
	{
		const int M = std::max(1, std::min(12, Month)) - 1;
		const double W = B.Months[M];
		if (W <= 0.0) return 0;
		const int Dir = M >= 1 && M <= 5 ? 1 : -1;   // February to June north, July to January south
		if ((B.Habitats & ~uint32_t(HabSky)) == 0) return Dir;
		if (W < 0.5) return 0;
		return B.Months[(M + 11) % 12] <= 0.2 || B.Months[(M + 1) % 12] <= 0.2 ? Dir : 0;
	}

	FBirdLook BirdLookFor(const std::string& Id, EBirdStyle Style, bool* bListed)
	{
		if (bListed) *bListed = false;
		// sRGB field-guide tones taken to linear by eye (a white bird about 0.8, a gull's mantle 0.3-0.5, black 0.02-0.04).
		struct FRow { const char* Id; float U[3]; float D[3]; float Tips; };
		static const FRow Rows[] = {
			{ "american_white_pelican", { 0.80f, 0.80f, 0.78f }, { 0.78f, 0.78f, 0.76f }, 1.0f },   // black primaries
			{ "brown_pelican", { 0.17f, 0.15f, 0.13f }, { 0.11f, 0.10f, 0.09f }, 0.3f },
			{ "double_crested_cormorant", { 0.03f, 0.03f, 0.03f }, { 0.03f, 0.03f, 0.03f }, 0.0f },
			{ "coast_cormorants", { 0.03f, 0.03f, 0.03f }, { 0.03f, 0.03f, 0.03f }, 0.0f },
			{ "shag_cormorant", { 0.025f, 0.03f, 0.028f }, { 0.03f, 0.032f, 0.03f }, 0.0f },
			{ "ring_billed_gull", { 0.45f, 0.47f, 0.50f }, { 0.80f, 0.80f, 0.80f }, 1.0f },
			{ "franklins_gull", { 0.24f, 0.26f, 0.29f }, { 0.75f, 0.75f, 0.75f }, 0.6f },
			{ "laughing_gull", { 0.17f, 0.18f, 0.20f }, { 0.78f, 0.78f, 0.78f }, 1.0f },
			{ "yellow_legged_gull", { 0.30f, 0.32f, 0.35f }, { 0.80f, 0.80f, 0.80f }, 1.0f },
			{ "marseille_winter_gulls_terns", { 0.50f, 0.52f, 0.55f }, { 0.82f, 0.82f, 0.82f }, 0.8f },   // black-headed gulls mostly
			{ "forsters_tern", { 0.60f, 0.62f, 0.65f }, { 0.85f, 0.85f, 0.85f }, 0.3f },
			{ "coast_terns", { 0.58f, 0.60f, 0.63f }, { 0.85f, 0.85f, 0.85f }, 0.4f },
			{ "black_skimmer", { 0.02f, 0.02f, 0.02f }, { 0.80f, 0.80f, 0.80f }, 0.0f },
			{ "great_blue_heron", { 0.17f, 0.20f, 0.25f }, { 0.20f, 0.21f, 0.23f }, 0.8f },
			{ "egrets_green_heron", { 0.80f, 0.80f, 0.78f }, { 0.78f, 0.78f, 0.76f }, 0.0f },
			{ "coast_waders", { 0.20f, 0.18f, 0.15f }, { 0.50f, 0.48f, 0.45f }, 0.5f },
			{ "swallows_martin", { 0.02f, 0.03f, 0.07f }, { 0.40f, 0.30f, 0.20f }, 0.0f },
			{ "swifts", { 0.02f, 0.02f, 0.02f }, { 0.03f, 0.03f, 0.03f }, 0.0f },
			{ "vultures", { 0.03f, 0.03f, 0.03f }, { 0.05f, 0.05f, 0.05f }, 0.0f },
			{ "frigatebird", { 0.02f, 0.02f, 0.02f }, { 0.03f, 0.03f, 0.03f }, 0.0f },
			{ "cliff_raptors", { 0.08f, 0.06f, 0.04f }, { 0.35f, 0.30f, 0.25f }, 0.5f },
			{ "osprey", { 0.05f, 0.04f, 0.03f }, { 0.70f, 0.70f, 0.68f }, 0.5f },
			{ "northern_gannet", { 0.85f, 0.85f, 0.83f }, { 0.85f, 0.85f, 0.83f }, 1.0f },   // black wingtips
			{ "scopolis_shearwater", { 0.15f, 0.14f, 0.13f }, { 0.75f, 0.75f, 0.75f }, 0.0f },
			{ "yelkouan_shearwater", { 0.05f, 0.045f, 0.04f }, { 0.60f, 0.60f, 0.60f }, 0.0f },
			{ "lake_waterfowl", { 0.04f, 0.04f, 0.04f }, { 0.06f, 0.06f, 0.06f }, 0.0f },   // coots, scaup, ruddy ducks
		};
		FBirdLook L;
		for (const FRow& R : Rows)
		{
			if (Id != R.Id) continue;
			for (int K = 0; K < 3; ++K) { L.Upper[K] = R.U[K]; L.Under[K] = R.D[K]; }
			L.Tips = R.Tips;
			if (bListed) *bListed = true;
			return L;
		}
		auto Set = [&L](float U, float D, float Tips) { for (int K = 0; K < 3; ++K) { L.Upper[K] = U; L.Under[K] = D; } L.Tips = Tips; };
		switch (Style)
		{
		case EBirdStyle::HeavyGlider: Set(0.6f, 0.6f, 0.8f); break;
		case EBirdStyle::FlapHang: Set(0.4f, 0.8f, 1.0f); break;
		case EBirdStyle::HoverPlunge: Set(0.6f, 0.85f, 0.4f); break;
		case EBirdStyle::FastLow: Set(0.03f, 0.03f, 0.0f); break;
		case EBirdStyle::Shearing: Set(0.1f, 0.7f, 0.0f); break;
		case EBirdStyle::Soaring: Set(0.04f, 0.06f, 0.0f); break;
		case EBirdStyle::Wading: Set(0.3f, 0.35f, 0.5f); break;
		case EBirdStyle::Insect: Set(0.02f, 0.1f, 0.0f); break;
		case EBirdStyle::Raft: Set(0.05f, 0.07f, 0.0f); break;
		default: break;
		}
		return L;
	}

	double WaterRide(EBirdState State, double Up)
	{
		switch (State)
		{
		case EBirdState::OnWater: return 1.0;
		case EBirdState::Landing:
		case EBirdState::TakingOff:
		case EBirdState::Diving: return Clamp01(1.0 - std::fabs(Up) / 1.5);
		default: return 0.0;
		}
	}

	void FloatOnWater(FBirdDraw& D, double WaveH, double SlopeN, double SlopeE, double TimeS)
	{
		const double W = WaterRide(D.State, D.Up);
		if (W <= 0.0) return;
		// each bird its own periods and phases, from its key (the same bird keeps them while it lives)
		const uint64_t Seed = HashCombine(D.Key, 0xB0B1ull);
		auto U = [Seed](uint64_t K) { return double(HashCombine(Seed, K) >> 11) * (1.0 / 9007199254740992.0); };
		const double Size = std::max(0.3, double(D.SizeM));
		if (D.State == EBirdState::OnWater)
		{
			// paddling: a slow drift round its place (a quarter of its span, half a minute or so round) and a turn either
			// way of up to 14 deg (a raft faces the wind, each bird a little off it), and a small bob from its strokes
			const double Drift = kTwoPi * (TimeS / (25.0 + 20.0 * U(1)) + U(2));
			const double R = 0.25 * Size;
			D.North += R * std::cos(Drift);
			D.East += R * 0.6 * std::sin(Drift);
			D.HeadingRad = float(D.HeadingRad + 0.25 * std::sin(kTwoPi * (TimeS / (10.0 + 8.0 * U(3)) + U(4))));
			D.Up += 0.012 * Size * std::sin(kTwoPi * (TimeS / (1.4 + 0.8 * U(5)) + U(6)));
		}
		// on the waves: heave with the surface, pitch and roll with its slope along and across the bird (most of it: a
		// bird rides a little flatter than the face it sits on)
		D.Up += W * WaveH;
		const double CH = std::cos(D.HeadingRad), SH = std::sin(D.HeadingRad);
		const double Along = SlopeN * CH + SlopeE * SH;        // rising ahead: nose up
		const double Across = -SlopeN * SH + SlopeE * CH;      // rising to its right: right wing up (bank is right wing down)
		D.PitchRad = float(D.PitchRad + W * 0.8 * std::atan(Along));
		D.BankRad = float(D.BankRad - W * 0.8 * std::atan(Across));
	}

	double BoatKeepOutRadius(const FBirdObservers::FBoat& Boat)
	{
		return std::max(0.5, Boat.SideM);
	}

	double BoatSideClearance(const FBirdObservers::FBoat& Boat, double North, double East, double& OutN, double& OutE)
	{
		const double CH = std::cos(Boat.HeadingRad), SH = std::sin(Boat.HeadingRad);
		const double DN = North - Boat.North, DE = East - Boat.East;
		const double Half = 0.5 * std::max(1.0, Boat.LengthM);
		const double Along = std::max(-Half, std::min(Half, DN * CH + DE * SH));
		const double XN = DN - Along * CH, XE = DE - Along * SH;   // from the nearest point of her centreline
		const double D = std::sqrt(XN * XN + XE * XE);
		if (D > 1e-6) { OutN = XN / D; OutE = XE / D; }
		else
		{
			// on the centreline: out to whichever side of it the point is (starboard on it)
			const double Across = -DN * SH + DE * CH;
			const double S = Across < 0.0 ? -1.0 : 1.0;
			OutN = -SH * S; OutE = CH * S;
		}
		return D - BoatKeepOutRadius(Boat);
	}

	double BirdSeenScale(double DistanceM, double PixelAngleRad)
	{
		// (Drawn size goes as the scale over the distance: the ramp below is gentle enough that it still grows as a bird nears.)
		const double D = std::max(0.0, DistanceM) * std::max(PixelAngleRad, 1e-6) / kRefPixel;
		return 1.0 + Smooth(100.0, 600.0, D);
	}

	FBirdBudget BirdBudgetForTier(int Tier)
	{
		FBirdBudget B;
		switch (Tier)
		{
		case 0: B.Far = 100; B.Mid = 20; B.Near = 4; break;   // (AWildlifeActor draws Low's as quads: no bodies)
		case 1: B.Far = 200; B.Mid = 40; B.Near = 6; break;
		case 2: B.Far = 300; B.Mid = 60; B.Near = 12; break;
		default: B.Far = 500; B.Mid = 100; B.Near = 20; break;
		}
		return B;
	}

	// ---- the habitat map -------------------------------------------------------------------------------------------

	void FWildlifeHabitatMap::Build(const FWildlifeWorld& W, double CenterN, double CenterE, double HalfSizeM, double CellM)
	{
		CN = CenterN; CE = CenterE; Half = HalfSizeM; Cell = CellM;
		Cells = std::max(2, int(std::ceil(2.0 * Half / Cell)));
		const size_t Count = size_t(Cells) * size_t(Cells);
		CellBits.assign(Count, 0u);
		CellHeight.assign(Count, 0.0f);
		CellTop.assign(Count, 0.0f);
		std::vector<float> Dist(Count, 1e9f);   // cells to the nearest cell of the other kind (water to land, land to water)
		auto Top = [&](double North, double East)
		{
			const double G = W.HeightAt ? W.HeightAt(North, East) : -10.0;
			return std::max(0.0, G + (W.CanopyAt && G > 0.0 ? W.CanopyAt(North, East) : 0.0));
		};
		for (int J = 0; J < Cells; ++J)
		{
			for (int I = 0; I < Cells; ++I)
			{
				const double North = CN - Half + (J + 0.5) * Cell, East = CE - Half + (I + 0.5) * Cell;
				const size_t K = size_t(J) * size_t(Cells) + size_t(I);
				CellHeight[K] = float(W.HeightAt ? W.HeightAt(North, East) : -10.0);
				// The highest ground or canopy on a 5 x 5 grid over the cell (12.5 m apart in 50 m cells): the coast grids
				// are 10 to 25 m, and Marseille's cliffs climb 30 m between a cell's corners. A crest between two samples
				// can stand above both by up to half the steepest step between neighbours: that margin goes on top.
				double S[5][5];
				double T = 0.0, Step = 0.0;
				for (int A = 0; A <= 4; ++A)
				{
					for (int B = 0; B <= 4; ++B)
					{
						S[A][B] = Top(North + (A / 4.0 - 0.5) * Cell, East + (B / 4.0 - 0.5) * Cell);
						T = std::max(T, S[A][B]);
						if (A > 0) Step = std::max(Step, std::fabs(S[A][B] - S[A - 1][B]));
						if (B > 0) Step = std::max(Step, std::fabs(S[A][B] - S[A][B - 1]));
					}
				}
				CellTop[K] = float(T + 0.5 * Step);
			}
		}
		// Seeds: cells with a neighbour of the other kind are on the waterline.
		auto Wet = [&](int I, int J) { return CellHeight[size_t(J) * size_t(Cells) + size_t(I)] < 0.0f; };
		for (int J = 0; J < Cells; ++J)
		{
			for (int I = 0; I < Cells; ++I)
			{
				const bool bW = Wet(I, J);
				const bool bEdge = (I > 0 && Wet(I - 1, J) != bW) || (I + 1 < Cells && Wet(I + 1, J) != bW) ||
					(J > 0 && Wet(I, J - 1) != bW) || (J + 1 < Cells && Wet(I, J + 1) != bW);
				if (bEdge) Dist[size_t(J) * size_t(Cells) + size_t(I)] = 0.5f;
			}
		}
		// Two-pass chamfer distance (3-4 weights over 3) from the waterline.
		const float A = 1.0f, D = 1.41421356f;
		for (int J = 0; J < Cells; ++J)
		{
			for (int I = 0; I < Cells; ++I)
			{
				float& V = Dist[size_t(J) * size_t(Cells) + size_t(I)];
				if (I > 0) V = std::min(V, Dist[size_t(J) * size_t(Cells) + size_t(I - 1)] + A);
				if (J > 0) V = std::min(V, Dist[size_t(J - 1) * size_t(Cells) + size_t(I)] + A);
				if (I > 0 && J > 0) V = std::min(V, Dist[size_t(J - 1) * size_t(Cells) + size_t(I - 1)] + D);
				if (I + 1 < Cells && J > 0) V = std::min(V, Dist[size_t(J - 1) * size_t(Cells) + size_t(I + 1)] + D);
			}
		}
		for (int J = Cells - 1; J >= 0; --J)
		{
			for (int I = Cells - 1; I >= 0; --I)
			{
				float& V = Dist[size_t(J) * size_t(Cells) + size_t(I)];
				if (I + 1 < Cells) V = std::min(V, Dist[size_t(J) * size_t(Cells) + size_t(I + 1)] + A);
				if (J + 1 < Cells) V = std::min(V, Dist[size_t(J + 1) * size_t(Cells) + size_t(I)] + A);
				if (I + 1 < Cells && J + 1 < Cells) V = std::min(V, Dist[size_t(J + 1) * size_t(Cells) + size_t(I + 1)] + D);
				if (I > 0 && J + 1 < Cells) V = std::min(V, Dist[size_t(J + 1) * size_t(Cells) + size_t(I - 1)] + D);
			}
		}
		for (int J = 0; J < Cells; ++J)
		{
			for (int I = 0; I < Cells; ++I)
			{
				const size_t K = size_t(J) * size_t(Cells) + size_t(I);
				const double H = CellHeight[K];
				const double ShoreM = Dist[K] >= 1e8f ? 1e9 : double(Dist[K]) * Cell;
				uint32_t B = HabSky;
				if (H < 0.0)
				{
					const double Depth = -H;
					if (Depth > 1.5) B |= HabOpenWater; else B |= HabShallows;
					if (Depth > 6.0) B |= HabChannel;
					if (ShoreM >= 2000.0) B |= HabOffshore;
					if (ShoreM >= 3500.0 || Depth > 80.0) B |= HabFarOffshore | HabOffshore;
					if (ShoreM <= 150.0) B |= HabShore;
				}
				else
				{
					if (ShoreM <= 150.0) B |= HabShore;
					if (H >= 20.0 && ShoreM <= 300.0) B |= HabCliffs;
				}
				if (W.IsHarbour)
				{
					const double North = CN - Half + (J + 0.5) * Cell, East = CE - Half + (I + 0.5) * Cell;
					if (W.IsHarbour(North, East)) B |= HabHarbour;
				}
				CellBits[K] = B;
			}
		}
	}

	int FWildlifeHabitatMap::Index(double North, double East) const
	{
		if (Cells <= 0) return -1;
		const int I = int(std::floor((East - (CE - Half)) / Cell));
		const int J = int(std::floor((North - (CN - Half)) / Cell));
		if (I < 0 || J < 0 || I >= Cells || J >= Cells) return -1;
		return J * Cells + I;
	}

	uint32_t FWildlifeHabitatMap::BitsAt(double North, double East) const
	{
		const int K = Index(North, East);
		return K < 0 ? 0u : CellBits[size_t(K)];
	}

	double FWildlifeHabitatMap::HeightAt(double North, double East) const
	{
		const int K = Index(North, East);
		return K < 0 ? 0.0 : double(CellHeight[size_t(K)]);
	}

	double FWildlifeHabitatMap::TopAt(double North, double East) const
	{
		const int K = Index(North, East);
		return K < 0 ? 0.0 : double(CellTop[size_t(K)]);
	}

	double FWildlifeHabitatMap::AreaKm2(uint32_t Bits, double North, double East, double RadiusM) const
	{
		if (Cells <= 0) return 0.0;
		const int R = int(std::ceil(RadiusM / Cell));
		const int K0 = Index(North, East);
		if (K0 < 0) return 0.0;
		const int I0 = K0 % Cells, J0 = K0 / Cells;
		int Hits = 0;
		for (int J = std::max(0, J0 - R); J <= std::min(Cells - 1, J0 + R); ++J)
		{
			for (int I = std::max(0, I0 - R); I <= std::min(Cells - 1, I0 + R); ++I)
			{
				const double DN = (J - J0) * Cell, DE = (I - I0) * Cell;
				if (DN * DN + DE * DE > RadiusM * RadiusM) continue;
				if (CellBits[size_t(J) * size_t(Cells) + size_t(I)] & Bits) ++Hits;
			}
		}
		return Hits * Cell * Cell * 1e-6;
	}

	void FWildlifeHabitatMap::Histogram(double North, double East, double RadiusM, std::vector<std::pair<uint32_t, double>>& Out) const
	{
		Out.clear();
		if (Cells <= 0) return;
		const int R = int(std::ceil(RadiusM / Cell));
		const int K0 = Index(North, East);
		if (K0 < 0) return;
		const int I0 = K0 % Cells, J0 = K0 / Cells;
		const double CellKm2 = Cell * Cell * 1e-6;
		for (int J = std::max(0, J0 - R); J <= std::min(Cells - 1, J0 + R); ++J)
		{
			for (int I = std::max(0, I0 - R); I <= std::min(Cells - 1, I0 + R); ++I)
			{
				const double DN = (J - J0) * Cell, DE = (I - I0) * Cell;
				if (DN * DN + DE * DE > RadiusM * RadiusM) continue;
				const uint32_t B = CellBits[size_t(J) * size_t(Cells) + size_t(I)];
				bool bFound = false;
				for (auto& P : Out) if (P.first == B) { P.second += CellKm2; bFound = true; break; }
				if (!bFound) Out.push_back({B, CellKm2});
			}
		}
	}

	double FWildlifeHabitatMap::AreaOf(uint32_t Bits, const std::vector<std::pair<uint32_t, double>>& H)
	{
		double A = 0.0;
		for (const auto& P : H) if (P.first & Bits) A += P.second;
		return A;
	}

	bool FWildlifeHabitatMap::Pick(uint32_t Bits, double North, double East, double MinM, double MaxM, FPortableRandom& Rng,
		double& OutN, double& OutE) const
	{
		for (int Try = 0; Try < 48; ++Try)
		{
			// uniform over the annulus' area
			const double R = std::sqrt(Rng.Uniform(MinM * MinM, MaxM * MaxM));
			const double A = Rng.Uniform(0.0, kTwoPi);
			const double PN = North + R * std::cos(A), PE = East + R * std::sin(A);
			if (BitsAt(PN, PE) & Bits) { OutN = PN; OutE = PE; return true; }
		}
		return false;
	}

	bool FWildlifeHabitatMap::PickToward(uint32_t Bits, double North, double East, double HeadingRad, double DistM,
		FPortableRandom& Rng, double& OutN, double& OutE) const
	{
		for (int Try = 0; Try < 24; ++Try)
		{
			const double A = HeadingRad + Rng.Uniform(-0.6, 0.6) * (1.0 + Try / 8.0);
			const double R = DistM * Rng.Uniform(0.6, 1.3);
			const double PN = North + R * std::cos(A), PE = East + R * std::sin(A);
			if (BitsAt(PN, PE) & Bits) { OutN = PN; OutE = PE; return true; }
		}
		return Pick(Bits, North, East, 0.3 * DistM, 1.5 * DistM, Rng, OutN, OutE);
	}

	// ---- the flocks ------------------------------------------------------------------------------------------------

	void FBirdFlocks::Reset(const FWildlifeTable& InTable, uint64_t Seed)
	{
		Table = InTable;
		BaseSeed = Seed;
		Rng.Reseed(Seed);
		NextFlockId = 1;
		NextMigrantId = 1;
		Flocks.clear();
		Drawn.clear();
		NewSplashes.clear();
		Expected.assign(Table.Birds.size(), 0.0);
		Stay.resize(Table.Birds.size());
		for (size_t I = 0; I < Table.Birds.size(); ++I) Stay[I] = MeanStaySeconds(Table.Birds[I].Style);
		ExpectedT = 1e9;
		bFilled = false;
		St = FStats();
		Rafts.clear();
		Feeds.clear();
		Clock = 0.0;
		NextPassAt = 0.0;
	}

	bool FBirdFlocks::PlaceRaft(const std::string& BirdId, double North, double East, int Count)
	{
		for (size_t I = 0; I < Table.Birds.size(); ++I)
		{
			if (Table.Birds[I].Id != BirdId) continue;
			FRaftPlace R;
			R.Bird = int(I);
			R.North = North;
			R.East = East;
			R.Count = Count;
			Rafts.push_back(R);
			return true;
		}
		return false;
	}

	int FBirdFlocks::GroupSize(const FWildBird& B, FPortableRandom& R) const
	{
		// Log-normal through the table's usual count (the median) and its 9-in-10 count.
		const double Sigma = std::log(std::max(1.0, double(B.GroupP90) / std::max(1, B.GroupTypical))) / 1.2816;
		const double Z = std::max(-2.0, std::min(2.5, Normal(R)));
		const double N = B.GroupTypical * std::exp(Sigma * Z);
		return std::max(1, std::min(kMaxMembers, int(std::lround(N))));
	}

	double FBirdFlocks::ExpectedFlocksFor(int I, const FWildlifeConditions& C, double Area) const
	{
		if (I < 0 || I >= int(Table.Birds.size())) return 0.0;
		const FWildBird& B = Table.Birds[size_t(I)];
		const FBirdStyleParams& P = BirdStyleParams(B.Style);
		const double Month = B.Months[std::max(1, std::min(12, C.Month)) - 1];
		if (Month <= 0.0) return 0.0;
		return P.FlocksPerKm2 * DensityScale * Area * Month * ActivityAt(B.Activity, C.LocalHour, C.SunElevationDeg) *
			WeatherFactor(B.Style, C) * (B.bRare ? 0.15 : 1.0);
	}

	double FBirdFlocks::ExpectedFlocks(int I, const FWildlifeConditions& C, const FWildlifeHabitatMap& Map, double North, double East) const
	{
		if (I < 0 || I >= int(Table.Birds.size())) return 0.0;
		return ExpectedFlocksFor(I, C, Map.AreaKm2(Table.Birds[size_t(I)].Habitats, North, East, FarM));
	}

	double FBirdFlocks::Tide(int I, const FWildlifeConditions& C) const
	{
		// the local clock (it runs with the sim) plus a month's offset, so two sessions started at different times meet
		// different spells, and a run with the same seed and start meets the same ones
		if (!bBusySpells) return 1.0;
		const double T = C.LocalHour * 3600.0 + 7919.0 * std::max(1, std::min(12, C.Month));
		auto Waves = [&](uint64_t Seed)
		{
			double X = 0.0, Norm = 0.0;
			for (int K = 0; K < 3; ++K)
			{
				const double U = double(HashCombine(Seed, uint64_t(2 * K + 1)) >> 11) * (1.0 / 9007199254740992.0);
				const double V = double(HashCombine(Seed, uint64_t(2 * K + 2)) >> 11) * (1.0 / 9007199254740992.0);
				const double Period = kTidePeriodLo[K] + (kTidePeriodHi[K] - kTidePeriodLo[K]) * U;
				X += kTideWeight[K] * std::sin(kTwoPi * (T / Period + V));
				Norm += kTideWeight[K];
			}
			return X / (0.6 * Norm);   // about -1..1 most of the time (the sum's spread is about 0.6 of its peak)
		};
		const uint64_t Base = HashCombine(BaseSeed, 0x71DE5ull);
		const double X = kTideShared * Waves(Base) + (1.0 - kTideShared) * Waves(HashCombine(Base, uint64_t(I) + 1));
		return std::max(kTideMin, std::min(kTideMax, 1.0 + kTideDepth * X));
	}

	void FBirdFlocks::RefreshExpected(const FWildlifeConditions& C, const FWildlifeHabitatMap& Map, const FBirdObservers& Obs)
	{
		std::vector<std::pair<uint32_t, double>> H;
		Map.Histogram(Obs.CamNorth, Obs.CamEast, FarM, H);
		Expected.resize(Table.Birds.size());
		for (size_t I = 0; I < Table.Birds.size(); ++I)
		{
			// a bird that isn't a seabird thins out away from the shore
			const uint32_t Bits = Table.Birds[I].Habitats;
			double Area = 0.0;
			for (const auto& P : H)
			{
				if (!(P.first & Bits)) continue;
				double W = 1.0;
				if (!(Bits & (HabOffshore | HabFarOffshore)))
					W = (P.first & HabFarOffshore) ? kFarOffshoreAreaWeight : ((P.first & HabOffshore) ? kOffshoreAreaWeight : 1.0);
				Area += W * P.second;
			}
			Expected[I] = ExpectedFlocksFor(int(I), C, Area) * Tide(int(I), C);
		}
		ExpectedT = 0.0;
		LastCamN = Obs.CamNorth;
		LastCamE = Obs.CamEast;
	}

	int FBirdFlocks::FlockCountOf(int I) const
	{
		int N = 0;
		for (const FFlock& F : Flocks) N += F.Bird == I && !F.bLeaving && !F.bExtra;
		return N;
	}

	int FBirdFlocks::BirdCountOf(int I) const
	{
		int N = 0;
		for (const FFlock& F : Flocks) if (F.Bird == I) N += int(F.Members.size());
		return N;
	}

	double FBirdFlocks::RoostBearingOf(int I) const
	{
		if (I < 0 || I >= int(Table.Birds.size())) return 0.0;
		return kTwoPi * TripRand(HashString(Table.World.c_str()), HashString(Table.Birds[size_t(I)].Id.c_str()));
	}

	double FBirdFlocks::MigrationBearing(int Passage, int Month) const
	{
		// north or south, drifting up to 35 deg off it with the run (the day's weather sets the way they go)
		return (Passage > 0 ? 0.0 : kPi) + 1.2 * (TripRand(BaseSeed, 0x316Bull + uint64_t(std::max(1, std::min(12, Month)))) - 0.5);
	}

	void FBirdFlocks::NewGoal(FFlock& F, const FWildlifeHabitatMap& Map, double DistM)
	{
		const FWildBird& B = Table.Birds[size_t(F.Bird)];
		double GN = F.N + DistM * std::cos(F.Heading), GE = F.E + DistM * std::sin(F.Heading);
		// keep travelling flocks over their habitat and inside the map (the camera's 2 km and the goals past it)
		const double Turn = F.Rng.Uniform(-1.2, 1.2);
		if (!Map.PickToward(B.Habitats, F.N, F.E, F.Heading + Turn, DistM, F.Rng, GN, GE))
		{
			GN = Map.CenterNorth() + F.Rng.Uniform(-1.0, 1.0) * 0.5 * Map.HalfSize();
			GE = Map.CenterEast() + F.Rng.Uniform(-1.0, 1.0) * 0.5 * Map.HalfSize();
		}
		F.GoalN = GN;
		F.GoalE = GE;
	}

	void FBirdFlocks::StartTrip(FFlock& F, ETrip Trip, double Bearing, const FWildlifeConditions& C, const FBirdObservers& Obs,
		const FWildlifeHabitatMap& Map)
	{
		const FWildBird& B = Table.Birds[size_t(F.Bird)];
		const double CH = std::cos(Bearing), SH = std::sin(Bearing);
		// a chord across the band, off the camera's line by up to 70% of its radius: in at its edge (1.9 km out, past
		// SpawnMinM), or anywhere along it at the first fill (already on its way when the camera arrived)
		const double Lat = (2.0 * TripRand(F.Seed, 6) - 1.0) * 0.7 * FarM;
		const double Half = 0.95 * std::sqrt(std::max(0.0, FarM * FarM - Lat * Lat));
		const double Along = bFilled ? -Half : (2.0 * TripRand(F.Seed, 7) - 1.0) * Half;
		auto At = [&](double A, double& OutN, double& OutE)
		{
			OutN = Obs.CamNorth + A * CH - Lat * SH;
			OutE = Obs.CamEast + A * SH + Lat * CH;
		};
		At(Along, F.N, F.E);
		At(FarM + 800.0, F.GoalN, F.GoalE);   // out past the far side (retired at FarM + 300)
		F.Heading = Bearing;
		F.Trip = Trip;
		F.bCircling = F.bResting = F.bPassing = F.bLanding = false;
		F.Life = 1e9;                          // a trip lasts until it is out of the band
		double Lo = 0.0, Hi = 0.0;
		TripHeight(B.Style, Trip == ETrip::Migrant, Lo, Hi);
		F.TargetUp = Lo + (Hi - Lo) * TripRand(F.Seed, 8);
		F.Up = F.TargetUp + Map.TopAt(F.N, F.E);
		if (Trip == ETrip::Roost) ++St.RoostFlights;
		if (Trip == ETrip::Migrant) ++St.MigrantPasses;
		// white pelicans on passage kettle up in a thermal by day in light wind, then glide off in a line (StepLeader's
		// circling: the spell ends in BreakOff, which keeps a trip's goal and height)
		if (Trip == ETrip::Migrant && B.Style == EBirdStyle::HeavyGlider && C.SunElevationDeg > 25.0 && C.WindKn < 15.0 &&
			TripRand(F.Seed, 9) < 0.5)
		{
			F.bCircling = true;
			F.Up = 0.5 * F.TargetUp + Map.TopAt(F.N, F.E);
		}
		// half the gulls' evening flights come down on the water on their way, 300 m to 1.2 km on (gulls roost on lakes and
		// bays; the rest fly on to the roost)
		if (Trip == ETrip::Roost && B.Style == EBirdStyle::FlapHang && RoostCommuteAt(C.LocalHour, C.SunElevationDeg) > 0.0 &&
			TripRand(F.Seed, 10) < kRoostLandShare)
		{
			for (uint64_t Try = 0; Try < 3 && !F.bTripLand; ++Try)
			{
				const double LandAlong = Along + 300.0 + 900.0 * TripRand(F.Seed, 11 + Try);
				if (LandAlong > Half) continue;
				double LN = 0.0, LE = 0.0;
				At(LandAlong, LN, LE);
				if (!CanRestAt(B, Map, LN, LE)) continue;
				F.GoalN = LN;
				F.GoalE = LE;
				F.bTripLand = true;
			}
		}
	}

	void FBirdFlocks::SeekShelter(FFlock& F, const FWildlifeConditions& C, const FWildlifeHabitatMap& Map)
	{
		const FWildBird& B = Table.Birds[size_t(F.Bird)];
		const FBirdStyleParams& P = BirdStyleParams(B.Style);
		F.ShelterAt = 2.0;   // once
		++St.ShelterTurns;
		if (B.Style == EBirdStyle::Soaring)
		{
			// the thermals are gone under the anvil: they drift off within a minute or so (StepFlock sends them out of the band)
			F.Life = std::min(F.Life, 20.0 + 60.0 * TripRand(F.Seed, 20));
			return;
		}
		EndStay(F);
		F.FeedId = 0;
		F.bFollowBoat = false;
		F.bPassing = false;
		F.Trip = ETrip::Shelter;
		F.bLeaving = true;
		// low and fast, the way the front travels (away from it): the nearest shore or harbour that way, else out of the band
		const double Way = C.FrontMoveDeg * kPi / 180.0;
		double GN = 0.0, GE = 0.0;
		if (!Map.PickToward(uint32_t(HabShore | HabHarbour), F.N, F.E, Way, 700.0, F.Rng, GN, GE))
		{
			GN = F.N + (FarM + 800.0) * std::cos(Way);
			GE = F.E + (FarM + 800.0) * std::sin(Way);
		}
		F.GoalN = GN;
		F.GoalE = GE;
		F.TargetUp = P.AltMinM + std::min(4.0, P.AltMaxM - P.AltMinM) * TripRand(F.Seed, 21);
		// circlers break off together, falling in behind the bird out in front
		if (F.bCircling) BreakOff(F, Map, true);
		for (FMember& M : F.Members) if (M.State == EBirdState::Circling) M.State = EBirdState::Flying;
	}

	bool FBirdFlocks::Spawn(int I, const FWildlifeConditions& C, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map, double MinM, double MaxM,
		const FRaftPlace* Place, bool bMigrantPass)
	{
		const FWildBird& B = Table.Birds[size_t(I)];
		const FBirdStyleParams& P = BirdStyleParams(B.Style);
		// a placed raft sits where it was asked to, or nowhere (on land, or a wader out of its depth)
		if (Place && !CanRestAt(B, Map, Place->North, Place->East)) return false;
		FFlock F;
		F.Bird = I;
		F.Id = bMigrantPass ? MigrantFlockIds + NextMigrantId++ : NextFlockId++;
		F.Seed = HashCombine(BaseSeed, F.Id);
		F.Rng.Reseed(F.Seed);
		// Phase 2c: at dawn and dusk most of a roosting bird's new flocks are on their way to or from the roost
		const double Commute = RoostCommuteAt(C.LocalHour, C.SunElevationDeg);
		ETrip Trip = bMigrantPass ? ETrip::Migrant : ETrip::None;
		if (!Place && Trip == ETrip::None && CommutesToRoost(B) && TripRand(F.Seed, 1) < kRoostShare * std::fabs(Commute)) Trip = ETrip::Roost;
		bool bRest = Trip == ETrip::None && (Place || (P.RestShare > 0.0 && F.Rng.Uniform01() < P.RestShare));
		// docs/wildlife-perch/: now and then a perching bird's new flock stands on a free marker or tower in its band instead
		// (its own draws: the flock's stream is as before, and without perches nothing changes)
		int PerchAt = -1;
		if (!Place && Trip == ETrip::None && B.bPerches && !Perches.empty() && TripRand(F.Seed, 31) < kPerchShare)
			PerchAt = PickPerch(Obs, MinM, MaxM, TripRand(F.Seed, 32));
		// a placed flock of a perching bird within 3 m of a perch stands on it (stills of birds on a marker)
		if (Place && B.bPerches)
			for (size_t K = 0; K < Perches.size() && PerchAt < 0; ++K)
				if (std::hypot(Perches[K].North - Place->North, Perches[K].East - Place->East) < 3.0) PerchAt = int(K);
		if (PerchAt >= 0) bRest = true;
		double SN = 0.0, SE = 0.0;
		if (Place && PerchAt < 0)
		{
			SN = Place->North;
			SE = Place->East;
		}
		else if (PerchAt >= 0)
		{
			SN = Perches[size_t(PerchAt)].North;
			SE = Perches[size_t(PerchAt)].East;
		}
		else if (bRest)
		{
			// on the water (or standing in the shallows and at the water's edge for waders), inside the bird's habitats
			uint32_t Where = B.Habitats & (B.Style == EBirdStyle::Wading ? uint32_t(HabShallows | HabShore | HabHarbour)
				: uint32_t(HabOpenWater | HabChannel | HabOffshore | HabFarOffshore | HabShallows | HabShore | HabHarbour));
			if (!Where) Where = B.Habitats;
			bool bFound = false;
			for (int Try = 0; Try < 4 && !bFound; ++Try)
				bFound = Map.Pick(Where, Obs.CamNorth, Obs.CamEast, MinM, MaxM, F.Rng, SN, SE) && CanRestAt(B, Map, SN, SE);
			bRest = bFound;   // nowhere to sit here: this one is flying
		}
		// a sky-only bird (Franklin's gulls) in the air in its passage months is a migrant pass
		const int Passage = MigrationPassage(B, C.Month);
		if (Trip == ETrip::None && !bRest && Passage != 0 && (B.Habitats & ~uint32_t(HabSky)) == 0) Trip = ETrip::Migrant;
		if (Trip == ETrip::None && !bRest && !Map.Pick(B.Habitats, Obs.CamNorth, Obs.CamEast, MinM, MaxM, F.Rng, SN, SE)) return false;
		if (Trip != ETrip::None) { SN = Obs.CamNorth; SE = Obs.CamEast; }   // StartTrip lays it
		F.N = SN; F.E = SE;
		F.Heading = F.Rng.Uniform(0.0, kTwoPi);
		F.Side = F.Rng.Uniform01() < 0.5 ? -1 : 1;
		F.bResting = bRest;
		F.bCircling = !bRest && F.Rng.Uniform01() < P.CircleShare;
		F.Life = Place ? kPlacedLife : Exponential(F.Rng, bRest ? kRestLife : (F.bCircling ? kCircleLife : kTravelLife));
		F.Speed = P.CruiseMs;
		F.TargetUp = F.bCircling ? P.CircleAltM * F.Rng.Uniform(0.7, 1.3) : F.Rng.Uniform(P.AltMinM, P.AltMaxM);
		F.Up = PerchAt >= 0 ? Perches[size_t(PerchAt)].Top - WaterLevel : (bRest ? 0.0 : F.TargetUp + Map.TopAt(SN, SE));
		F.Perch = PerchAt;
		F.Fade = bFilled && !Place ? 0.0 : 1.0;
		F.bFirstFill = !bFilled;
		F.bPlaced = Place != nullptr;
		NewGoal(F, Map, F.Rng.Uniform(800.0, 2500.0));
		// some travellers come by the boat: their first goal is beside her, 40 to 120 m off (met, not only seen far off)
		const FBirdObservers::FBoat* Player = PlayerBoat(Obs);
		if (Trip == ETrip::None && !bRest && !F.bCircling && Player && F.Rng.Uniform01() < kPassShare && Clock >= NextPassAt)
		{
			const double ToBoat = std::atan2(Player->East - F.E, Player->North - F.N);
			const double Side = (F.Rng.Uniform01() < 0.5 ? -1.0 : 1.0) * F.Rng.Uniform(kPassMinM, kPassMaxM);
			const double PN = Player->North + Side * -std::sin(ToBoat), PE = Player->East + Side * std::cos(ToBoat);
			if (Map.BitsAt(PN, PE) & B.Habitats)
			{
				F.GoalN = PN; F.GoalE = PE; F.bPassing = true;
				// and the next one comes by after a gap of its own (its own draw: the flock's stream is as before)
				uint32_t Draws = 0;
				const double U = WingRand(F.Seed, 0xBA55ull, Draws);
				NextPassAt = Clock + kPassGapMinS - (kPassGapMeanS - kPassGapMinS) * std::log(std::max(1e-12, 1.0 - U));
				++St.PassesSent;
			}
			// Placed as the camera arrived: already partway in, 80 m to 1 km short of her (a flock from the band's edge
			// takes 2 to 3 minutes to come by, and the first minutes on the water would have no bird near).
			const double Len = std::hypot(F.GoalN - F.N, F.GoalE - F.E);
			if (F.bPassing && F.bFirstFill && Len > 80.0)
			{
				const double Back = std::min(Len, F.Rng.Uniform(80.0, 1000.0));
				const double NN = F.GoalN - (F.GoalN - F.N) / Len * Back, NE = F.GoalE - (F.GoalE - F.E) / Len * Back;
				if (Map.BitsAt(NN, NE) & B.Habitats)
				{
					F.N = NN; F.E = NE;
					F.Up = F.TargetUp + Map.TopAt(NN, NE);
				}
			}
		}
		if (Trip == ETrip::Roost)
			StartTrip(F, Trip, RoostBearingOf(I) + (Commute < 0.0 ? kPi : 0.0) + 0.5 * (TripRand(F.Seed, 2) - 0.5), C, Obs, Map);
		else if (Trip == ETrip::Migrant)
		{
			F.bExtra = bMigrantPass;
			StartTrip(F, Trip, MigrationBearing(Passage, C.Month) + 0.24 * (TripRand(F.Seed, 2) - 0.5), C, Obs, Map);
		}
		// ahead of a storm front each flying flock turns for shelter at its own moment (soaring birds first, swallows never)
		F.ShelterAt = B.Style == EBirdStyle::Insect || Trip == ETrip::Migrant ? 2.0
			: (B.Style == EBirdStyle::Soaring ? 0.3 : 0.15 + 0.75 * TripRand(F.Seed, 3));
		F.Heading = std::atan2(F.GoalE - F.E, F.GoalN - F.N);
		int Count = Place && Place->Count > 0 ? std::min(kMaxMembers, Place->Count) : GroupSize(B, F.Rng);
		// roost flights are the day's big gatherings; migrants pass in their biggest flocks
		if (Trip == ETrip::Roost) Count = std::min(kMaxMembers, int(std::lround(Count * (1.0 + std::fabs(Commute)))));
		if (Trip == ETrip::Migrant) Count = std::min(kMaxMembers, std::max(Count, int(std::lround(B.GroupP90 * (0.5 + TripRand(F.Seed, 4))))));
		if (PerchAt >= 0) Count = std::max(1, std::min(Count, Perches[size_t(PerchAt)].Capacity));
		const double Span = B.SizeM;
		const double Spacing = (P.SpacingSpans + 1.0) * Span;
		const double R = Spacing * std::sqrt(double(Count));
		const EBirdFormation Form = Trip != ETrip::None ? TripFormation(B.Style, Count, TripRand(F.Seed, 5), P.Formation)
			: (Count >= 6 && F.Rng.Uniform01() < P.VeeShare) ? EBirdFormation::Vee : P.Formation;
		F.Form = Form;
		if (F.bCircling) StartCircleSpell(F);
		F.Members.resize(size_t(Count));
		for (int K = 0; K < Count; ++K)
		{
			FMember& M = F.Members[size_t(K)];
			if (F.bCircling || Form == EBirdFormation::Circle)
			{
				M.OffA = P.CircleRadiusM * F.Rng.Uniform(0.5, 1.5);    // radius
				M.OffB = F.Rng.Uniform(0.0, kTwoPi);                  // phase
				M.OffC = F.Rng.Uniform(-0.2, 0.2) * F.TargetUp;       // height
			}
			else if (PerchAt >= 0)
			{
				// round the top (a pile's one bird on its middle)
				const double AA = kTwoPi * K / Count + 0.4;
				const double Ring = Count > 1 ? std::max(Perches[size_t(PerchAt)].Ring, 0.3) : Perches[size_t(PerchAt)].Ring;
				M.OffA = Ring * std::cos(AA);
				M.OffB = Ring * std::sin(AA);
				M.OffC = 0.0;
			}
			else if (bRest)
			{
				const double RR = R * std::sqrt(F.Rng.Uniform01()), AA = F.Rng.Uniform(0.0, kTwoPi);
				M.OffA = RR * std::cos(AA);
				M.OffB = RR * std::sin(AA);
				M.OffC = 0.0;
			}
			else if (Form == EBirdFormation::Line)
			{
				M.OffA = K * Spacing * F.Rng.Uniform(0.9, 1.1);                      // back along the path
				M.OffB = F.Side * K * 0.15 * Spacing + F.Rng.Uniform(-0.2, 0.2) * Span; // a slight echelon
				M.OffC = F.Rng.Uniform(-0.1, 0.1) * Span;
			}
			else if (Form == EBirdFormation::Vee)
			{
				const int Rank = (K + 1) / 2, Arm = K % 2 ? 1 : -1;
				M.OffA = Rank * Spacing * 0.8;
				M.OffB = Arm * Rank * Spacing * 0.6;
				M.OffC = F.Rng.Uniform(-0.1, 0.1) * Span;
			}
			else
			{
				M.OffA = K == 0 ? 0.0 : F.Rng.Uniform(0.0, 2.0 * R);
				M.OffB = K == 0 ? 0.0 : F.Rng.Uniform(-R, R);
				M.OffC = K == 0 ? 0.0 : F.Rng.Uniform(-0.3, 0.3) * R;
			}
			M.Rank = K;
			// each bird somewhere in its own flapping and gliding (lines fall into their wave from the first bout ahead)
			const double InBout = F.Rng.Uniform01();
			M.Beat = F.Rng.Uniform01();
			M.HzMul = 0.94 + 0.12 * WingRand(F.Seed, size_t(K), M.Draws);
			if (P.GlideMaxS > 0.0 && InBout < 0.4)
				M.GlideLeft = (P.GlideMinS + (P.GlideMaxS - P.GlideMinS) * WingRand(F.Seed, size_t(K), M.Draws)) * InBout / 0.4;
			else
				M.BeatsLeft = M.BoutBeats = 1 + int(P.BeatsMax * WingRand(F.Seed, size_t(K), M.Draws));
			M.Amp = bRest || M.BeatsLeft == 0 ? 0.0 : P.StrokeAmp;
			M.Phase = StrokePhase(M.Beat, kDownShareCruise);
			M.Scale = F.Rng.Uniform(0.92, 1.08);
			M.State = bRest ? ((B.Style == EBirdStyle::Wading || PerchAt >= 0) ? EBirdState::Standing : EBirdState::OnWater)
				: (F.bCircling ? EBirdState::Circling : EBirdState::Flying);
			M.Heading = F.Heading;
		}
		// a straight track behind the leader, so the line is in shape from the first frame
		F.Path.clear();
		for (int K = int(kPathPoints) - 1; K >= 0; --K)
		{
			const double Back = K * kPathStep * F.Speed;
			F.Path.push_back({F.N - Back * std::cos(F.Heading), F.E - Back * std::sin(F.Heading), F.Up, F.Heading});
		}
		// Members' places from the first frame.
		Flocks.push_back(std::move(F));
		StepMembers(Flocks.back(), 0.0, Obs, Map);
		++St.Spawned;
		return true;
	}

	void FBirdFlocks::Update(double Dt, const FWildlifeConditions& C, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map)
	{
		NewSplashes.clear();
		if (Table.Birds.empty() || !Map.IsBuilt()) { Drawn.clear(); return; }
		Dt = std::max(0.0, std::min(Dt, 0.5));
		WindKn = C.WindKn;
		Clock += Dt;
		const double Moved = std::hypot(Obs.CamNorth - LastCamN, Obs.CamEast - LastCamE);
		ExpectedT += Dt;
		if (ExpectedT >= kRefreshSeconds || Moved > 200.0 || Expected.size() != Table.Birds.size()) RefreshExpected(C, Map, Obs);
		if (bFilled && Moved > 3000.0)
		{
			// a jump (a new launch spot, a teleport): start again round the camera
			Flocks.clear();
			bFilled = false;
		}

		// Phase 2c: migrants passing in their season, over and above the expected flocks (their own random numbers: the run's
		// seed and the frame, so the rest come and go as before)
		auto MigrantRate = [&](int I)
		{
			const FWildBird& B = Table.Birds[size_t(I)];
			if (Expected[size_t(I)] <= 0.0) return 0.0;                     // not round here now
			if ((B.Habitats & ~uint32_t(HabSky)) == 0) return 0.0;          // sky-only birds pass as their expected flocks (Spawn)
			if (B.Style == EBirdStyle::Insect || B.Style == EBirdStyle::Soaring || B.Style == EBirdStyle::Shearing) return 0.0;
			if (MigrationPassage(B, C.Month) == 0) return 0.0;
			const double W = B.Months[std::max(1, std::min(12, C.Month)) - 1];
			return MigrantPassesPerHour / 3600.0 * DensityScale * W * Smooth(-2.0, 10.0, C.SunElevationDeg) * WeatherFactor(B.Style, C) *
				(B.bRare ? 0.15 : 1.0);
		};
		auto FrameRand = [&](int I)
		{
			return double(HashCombine(HashCombine(BaseSeed ^ 0x316A7ull, Frame), uint64_t(I)) >> 11) * (1.0 / 9007199254740992.0);
		};

		if (!bFilled)
		{
			// The first fill: every bird at its expected count, anywhere in the bands.
			for (int I = 0; I < int(Table.Birds.size()); ++I)
			{
				const double E = Expected[size_t(I)];
				int Want = int(std::floor(E));
				if (Rng.Uniform01() < E - Want) ++Want;
				for (int K = 0; K < Want; ++K) Spawn(I, C, Obs, Map, NearM, FarM);
			}
			// and a migrant pass already on its way across, as likely as one being in the band at a time
			for (int I = 0; I < int(Table.Birds.size()); ++I)
				if (FrameRand(I) < MigrantRate(I) * kMigrantFillSeconds) Spawn(I, C, Obs, Map, NearM, FarM, nullptr, true);
			bFilled = true;
			// then the placed rafts (after the fill, so the rest are laid as they would be without them)
			for (FRaftPlace& R : Rafts) R.State = Spawn(R.Bird, C, Obs, Map, 0.0, 0.0, &R) ? 1 : -1;
		}
		else
		{
			// Births keep each bird near its expected count: arrivals making up the shortfall over kCatchUpSeconds, plus a
			// slow turnover (new flocks coming in from beyond the band) while the count is about right.
			for (int I = 0; I < int(Table.Birds.size()); ++I)
			{
				const double E = Expected[size_t(I)];
				if (E <= 0.0) continue;
				const double Have = FlockCountOf(I);
				// arrivals at the expected count over a flock's stay (as these flocks have stayed so far: travellers cross the
				// band); held to the count by a proportional term (stays measured early on run short), a shortfall of more
				// than one made up sooner
				const double Hold = std::max(0.0, std::min(4.0, 1.0 + 4.0 * (E - Have) / std::max(1.0, E)));
				const double Rate = E / std::max(30.0, Stay[size_t(I)]) * Hold + std::max(0.0, E - Have - 1.0) / kCatchUpSeconds;
				if (Rng.Uniform01() < Rate * Dt) Spawn(I, C, Obs, Map, SpawnMinM, FarM);
				if (FrameRand(I) < MigrantRate(I) * Dt) Spawn(I, C, Obs, Map, SpawnMinM, FarM, nullptr, true);
				// a lull: past the count, a flying flock (not one coming by her, following her, placed, or on a trip) moves on sooner
				// (its own draw from the frame, so the births above draw as before)
				if (Have > kDrainOver * E + 1.0 &&
					double(HashCombine(HashCombine(BaseSeed ^ 0xD3A1ull, Frame), uint64_t(I)) >> 11) * (1.0 / 9007199254740992.0) < Dt / kDrainSeconds)
				{
					// the farthest out goes (it drifts off out there; one close by would turn away in plain view)
					FFlock* Pick = nullptr;
					double PickD = -1.0;
					for (FFlock& F : Flocks)
					{
						if (F.Bird != I || F.bLeaving || F.bResting || F.bPassing || F.bFollowBoat || F.bPlaced || F.Trip != ETrip::None || F.bExtra || F.Life <= 20.0) continue;
						const double D = std::hypot(F.N - Obs.CamNorth, F.E - Obs.CamEast);
						if (D > PickD) { Pick = &F; PickD = D; }
					}
					if (Pick) { Pick->Life = Pick->Rng.Uniform(5.0, 20.0); ++St.Drained; }
				}
			}
		}

		// (Held time steps nothing: a zero step would put every bird back in its slot.)
		++Frame;
		if (Dt > 0.0) for (FFlock& F : Flocks) StepFlock(F, Dt, C, Obs, Map);

		// Retire flocks that left, faded out, or that the camera left behind.
		const size_t Before = Flocks.size();
		Flocks.erase(std::remove_if(Flocks.begin(), Flocks.end(), [&](const FFlock& F)
		{
			const double D = std::hypot(F.N - Obs.CamNorth, F.E - Obs.CamEast);
			const bool bGone = D > FarM + 300.0 || (F.bLeaving && F.Fade <= 0.0);
			if (bGone && !F.bLeaving) EndStay(F);
			return bGone;
		}), Flocks.end());
		St.Retired += int(Before - Flocks.size());
		BuildDraw(Obs);
	}

	const FBirdObservers::FBoat* FBirdFlocks::PlayerBoat(const FBirdObservers& Obs) const
	{
		for (const FBirdObservers::FBoat& Boat : Obs.Boats) if (Boat.bPlayer) return &Boat;
		return nullptr;
	}

	bool FBirdFlocks::CanRestAt(const FWildBird& B, const FWildlifeHabitatMap& Map, double North, double East) const
	{
		const double H = Map.HeightAt(North, East);
		// herons and egrets stand knee deep or on the bank (the game stands them on the ground); the rest sit on water
		if (B.Style == EBirdStyle::Wading) return H > -1.0 && H < 2.0 && (Map.BitsAt(North, East) & (HabShallows | HabShore));
		return H < 0.0;
	}

	void FBirdFlocks::EndStay(const FFlock& F)
	{
		// flocks from the first fill were met partway through their stay: their ages say less; trips cross the band and
		// leave on their own (a roost flight that came down on the water counts from nowhere)
		if (F.bFirstFill || F.bPlaced || F.Trip != ETrip::None || F.bTripLand || F.Bird < 0 || F.Bird >= int(Stay.size())) return;
		Stay[size_t(F.Bird)] += 0.15 * (F.Age - Stay[size_t(F.Bird)]);
	}

	bool FBirdFlocks::BoatClosingOn(const FFlock& F, const FBirdObservers& Obs) const
	{
		const FWildBird& B = Table.Birds[size_t(F.Bird)];
		const double Flush = B.FlushM > 0.0 ? B.FlushM : BirdStyleParams(B.Style).FlushM;
		for (const FBirdObservers::FBoat& Boat : Obs.Boats)
		{
			if (Boat.SpeedMs < 0.3) continue;
			// the raft in her frame: how far ahead, and how far off the line she is sailing
			const double DN = F.N - Boat.North, DE = F.E - Boat.East;
			const double Along = DN * std::cos(Boat.HeadingRad) + DE * std::sin(Boat.HeadingRad);
			const double Across = -DN * std::sin(Boat.HeadingRad) + DE * std::cos(Boat.HeadingRad);
			if (Along > 0.0 && Along < kWaitAheadM && std::fabs(Across) < Flush + kWaitLaneM) return true;
		}
		return false;
	}

	int FBirdFlocks::PickPerch(const FBirdObservers& Obs, double MinM, double MaxM, double U) const
	{
		std::vector<int> Free;
		for (size_t K = 0; K < Perches.size(); ++K)
		{
			const double D = std::hypot(Perches[K].North - Obs.CamNorth, Perches[K].East - Obs.CamEast);
			if (D < MinM || D > MaxM) continue;
			bool bTaken = false;
			for (const FFlock& F : Flocks) bTaken |= F.Perch == int(K) && F.bResting;
			if (!bTaken) Free.push_back(int(K));
		}
		if (Free.empty()) return -1;
		return Free[std::min(Free.size() - 1, size_t(U * double(Free.size())))];
	}

	bool FBirdFlocks::CheckFlush(FFlock& F, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map, bool bForce)
	{
		if (!F.bResting || F.bFlushed) return false;
		const FWildBird& B = Table.Birds[size_t(F.Bird)];
		const FBirdStyleParams& P = BirdStyleParams(B.Style);
		const double Flush = B.FlushM > 0.0 ? B.FlushM : P.FlushM;
		const FBirdObservers::FBoat* Near = nullptr;
		double Best = 1e36;   // squared
		// (every resting flock, every frame, against every boat: squares, and a boat clear of the flock's reach skipped)
		double Reach = 0.0;
		for (const FMember& M : F.Members) Reach = std::max(Reach, (M.N - F.N) * (M.N - F.N) + (M.E - F.E) * (M.E - F.E));
		Reach = std::sqrt(Reach);
		// (from her nearest part along her centreline, bow to stern: a ship's bow is 100 m from her middle)
		auto FromHer = [](const FBirdObservers::FBoat& Boat, double N, double E)
		{
			double ON = 0.0, OE = 0.0;
			return BoatSideClearance(Boat, N, E, ON, OE) + BoatKeepOutRadius(Boat);
		};
		for (const FBirdObservers::FBoat& Boat : Obs.Boats)
		{
			const double CN = F.N - Boat.North, CE = F.E - Boat.East;
			if (!bForce && std::sqrt(CN * CN + CE * CE) > Reach + Flush + 0.5 * Boat.LengthM) continue;
			for (const FMember& M : F.Members)
			{
				const double D = FromHer(Boat, M.N, M.E);
				if (D * D < Best) { Best = D * D; Near = &Boat; }
			}
		}
		if (!Near || (!bForce && Best > Flush * Flush)) return false;
		// They lift a few at a time, nearest first, and fly away from the bow.
		F.bFlushed = true;
		F.bResting = false;
		F.Perch = -1;
		F.bCircling = false;
		++St.Flushes;
		double AwayN = 0.0, AwayE = 0.0;
		BoatSideClearance(*Near, F.N, F.E, AwayN, AwayE);
		const double Away = std::atan2(AwayE, AwayN);   // out from her side (or round her bow or stern)
		const double Ahead = Near->HeadingRad;
		// mostly away from the boat, swung toward where it is heading (it flies off ahead, not back across the bow)
		const double Dir = Away + 0.5 * WrapPi(Ahead - Away) * (Near->SpeedMs > 0.5 ? 0.5 : 0.0);
		F.Heading = Dir;
		F.Speed = P.CruiseMs;
		F.TargetUp = std::max(1.0, std::min(P.AltMaxM, P.AltMinM + 2.0));
		const double FlyM = P.FlightAfterFlushM * F.Rng.Uniform(0.7, 1.35);
		F.GoalN = F.N + FlyM * std::cos(Dir);
		F.GoalE = F.E + FlyM * std::sin(Dir);
		// settle again where they can sit: the nearest such cell about that far along that way
		for (int Try = 0; Try < 12 && !CanRestAt(B, Map, F.GoalN, F.GoalE); ++Try)
		{
			const double A = Dir + F.Rng.Uniform(-1.0, 1.0) * (0.4 + 0.15 * Try);
			const double R = FlyM * F.Rng.Uniform(0.6, 1.6);
			F.GoalN = F.N + R * std::cos(A);
			F.GoalE = F.E + R * std::sin(A);
		}
		std::vector<std::pair<double, size_t>> Order;
		for (size_t K = 0; K < F.Members.size(); ++K)
			Order.push_back({FromHer(*Near, F.Members[K].N, F.Members[K].E), K});
		std::sort(Order.begin(), Order.end());
		for (size_t R = 0; R < Order.size(); ++R)
		{
			FMember& M = F.Members[Order[R].second];
			M.TakeOffDelay = 0.35 * double(R) / std::max(1.0, std::sqrt(double(Order.size()) / 4.0)) + F.Rng.Uniform(0.0, 0.6);
			M.State = EBirdState::TakingOff;
			M.StateT = 0.0;
			M.Heading = Dir + F.Rng.Uniform(-0.4, 0.4);
		}
		// the flock's track starts where the birds sat
		F.Path.assign(1, {F.N, F.E, 0.0, Dir});
		F.Up = 0.0;
		return true;
	}

	void FBirdFlocks::StartCircleSpell(FFlock& F)
	{
		const FBirdStyleParams& P = BirdStyleParams(Table.Birds[size_t(F.Bird)].Style);
		const double U = double(HashCombine(HashCombine(F.Seed, 0xC12C1Eull), uint64_t(++F.CircleSpells)) >> 11) * (1.0 / 9007199254740992.0);
		F.CircleLeft = P.CircleMinS + (P.CircleMaxS - P.CircleMinS) * U;
	}

	void FBirdFlocks::BreakOff(FFlock& F, const FWildlifeHabitatMap& Map, bool bLeaving)
	{
		const FWildBird& B = Table.Birds[size_t(F.Bird)];
		const FBirdStyleParams& P = BirdStyleParams(B.Style);
		F.bCircling = false;
		F.CircleLeft = 0.0;
		if (!bLeaving)
		{
			++St.BreakOffs;
			// (a trip keeps its way and height: pelicans kettled up glide off on their passage)
			if (F.Trip == ETrip::None)
			{
				NewGoal(F, Map, F.Rng.Uniform(800.0, 2500.0));
				// down to their travelling height as a long glide (StepLeader: at most kMaxDescentMs)
				F.TargetUp = F.Rng.Uniform(P.AltMinM, P.AltMaxM);
			}
		}
		F.Heading = std::atan2(F.GoalE - F.E, F.GoalN - F.N);
		const double CH = std::cos(F.Heading), SH = std::sin(F.Heading);
		// the bird out in front leads off (none turns back to a slot ahead of it) ...
		size_t Front = 0;
		double Most = -1e18;
		for (size_t K = 0; K < F.Members.size(); ++K)
		{
			const double Ahead = (F.Members[K].N - F.N) * CH + (F.Members[K].E - F.E) * SH;
			if (Ahead > Most) { Most = Ahead; Front = K; }
		}
		if (!F.Members.empty())
		{
			F.N = F.Members[Front].N;
			F.E = F.Members[Front].E;
			F.Up = F.Members[Front].Up;
		}
		F.Speed = P.CruiseMs;
		F.Path.clear();
		for (int K = int(kPathPoints) - 1; K >= 0; --K)
		{
			const double Back = K * kPathStep * F.Speed;
			F.Path.push_back({F.N - Back * CH, F.E - Back * SH, F.Up, F.Heading});
		}
		F.PathT = 0.0;
		// ... and the rest fall in behind from where they are, easing into the flock's formation (StepMembers)
		const double Span = B.SizeM;
		const double Spacing = (P.SpacingSpans + 1.0) * Span;
		const double Spread = Spacing * std::sqrt(double(F.Members.size()));
		uint32_t Draws = 0;
		auto Rand = [&](double Lo, double Hi)
		{
			return Lo + (Hi - Lo) * double(HashCombine(HashCombine(F.Seed, 0xB2EA4ull + F.CircleSpells), uint64_t(++Draws)) >> 11) *
				(1.0 / 9007199254740992.0);
		};
		// places in the formation in the order they are strung out behind the front bird (no two cross to their slots)
		std::vector<std::pair<double, size_t>> Order;
		for (size_t I = 0; I < F.Members.size(); ++I)
		{
			const double DN = F.Members[I].N - F.N, DE = F.Members[I].E - F.E;
			Order.push_back({I == Front ? -1.0 : -(DN * CH + DE * SH), I});
		}
		std::sort(Order.begin(), Order.end());
		for (size_t R0 = 0; R0 < Order.size(); ++R0) F.Members[Order[R0].second].Rank = int(R0);
		for (size_t I = 0; I < F.Members.size(); ++I)
		{
			FMember& M = F.Members[I];
			const int K = M.Rank;
			if (F.Form == EBirdFormation::Line)
			{
				M.SlotA = K * Spacing * Rand(0.9, 1.1);
				M.SlotB = F.Side * K * 0.15 * Spacing + Rand(-0.2, 0.2) * Span;
				M.SlotC = Rand(-0.1, 0.1) * Span;
			}
			else if (F.Form == EBirdFormation::Vee)
			{
				const int Rank = (K + 1) / 2, Arm = K % 2 ? 1 : -1;
				M.SlotA = Rank * Spacing * 0.8;
				M.SlotB = Arm * Rank * Spacing * 0.6;
				M.SlotC = Rand(-0.1, 0.1) * Span;
			}
			else
			{
				M.SlotA = K == 0 ? 0.0 : Rand(0.0, 2.0 * Spread);
				M.SlotB = K == 0 ? 0.0 : Rand(-Spread, Spread);
				M.SlotC = K == 0 ? 0.0 : Rand(-0.3, 0.3) * Spread;
			}
			const double DN = M.N - F.N, DE = M.E - F.E;
			M.OffA = std::max(0.0, -(DN * CH + DE * SH));
			M.OffB = -DN * SH + DE * CH;
			M.OffC = M.Up - F.Up;
			M.bSettling = true;
			if (M.State == EBirdState::Circling) M.State = EBirdState::Flying;
		}
	}

	double FBirdFlocks::PassDistance(const FFlock& F) const
	{
		const FWildBird& B = Table.Birds[size_t(F.Bird)];
		const double Flush = B.FlushM > 0.0 ? B.FlushM : BirdStyleParams(B.Style).FlushM;
		// about a third of the room it would flush at, 5 to 25 m; swallows hawk insects right round a boat
		const double Pass = B.Style == EBirdStyle::Insect ? 3.0 : std::max(5.0, std::min(25.0, 0.3 * Flush));
		return Pass * (0.7 + 0.6 * double(HashCombine(F.Seed, 0xB0A7ull) >> 11) * (1.0 / 9007199254740992.0));
	}

	bool FBirdFlocks::AvoidBoats(FFlock& F, double Speed, double DriftN, double DriftE, const FBirdObservers& Obs, double& Want)
	{
		if (Obs.Boats.empty()) return false;
		const bool bKeepSide = F.AvoidSide != 0 && F.Age - F.AvoidAge < kAvoidKeepSideS;
		double Pass = -1.0, Tail = 0.0;   // worked out once a boat is near
		double Best = 1e18, Desired = Want;
		int BestSide = 0;
		const double WantN = Speed * std::cos(Want) + DriftN, WantE = Speed * std::sin(Want) + DriftE;
		for (const FBirdObservers::FBoat& Boat : Obs.Boats)
		{
			if (F.Up - 2.0 > Boat.TopM + kAvoidOverM) continue;   // well over her
			const double PN = F.N - Boat.North, PE = F.E - Boat.East;
			const double Half = 0.5 * std::max(1.0, Boat.LengthM);
			const double Room = BoatKeepOutRadius(Boat);
			const double Reach = Half + Room + kAvoidLookS * (Speed + Boat.SpeedMs) + kAvoidReactM + 80.0;
			if (PN * PN + PE * PE > Reach * Reach) continue;
			if (Pass < 0.0)
			{
				// the flock's own spread across its track, and how far its tail trails (its birds fly the leader's track)
				double Spread = 0.0;
				for (const FMember& M : F.Members) { Spread = std::max(Spread, std::fabs(M.OffB)); Tail = std::max(Tail, M.OffA); }
				Pass = PassDistance(F) + Spread + 0.5 * Table.Birds[size_t(F.Bird)].SizeM;
			}
			const double R = Room + Pass;
			const double HN = std::cos(Boat.HeadingRad), HE = std::sin(Boat.HeadingRad);
			// her room stretched ahead by the water she covers before the tail reaches where the leader is now: a line that
			// crosses ahead of her crosses far enough ahead that its last bird is over before she gets there
			const double Ext = 0.5 * Boat.SpeedMs * Tail / std::max(2.0, Speed);
			const double QN = PN - Ext * HN, QE = PE - Ext * HE;   // from the stretched room's centre
			const double HalfLong = Half + Ext;
			const double VN = Boat.SpeedMs * HN, VE = Boat.SpeedMs * HE;
			const double RN = WantN - VN, RE = WantE - VE;   // the way it wants to go, as she sees it
			const double RV = std::sqrt(RN * RN + RE * RE);
			const double Phi = std::atan2(RE, RN);
			const double Along = std::max(-HalfLong, std::min(HalfLong, QN * HN + QE * HE));
			const double XN = QN - Along * HN, XE = QE - Along * HE;   // from the nearest point of her (stretched) centreline
			const double Dist = std::sqrt(XN * XN + XE * XE);
			double Lo = 0.0, Hi = 0.0, Psi = 0.0, Urgency = 0.0;
			bool bLoBow = false, bHiBow = false;
			int Side = 0;
			if (BlockedArc(QN, QE, HN, HE, HalfLong, R, Lo, Hi, bLoBow, bHiBow))
			{
				// that way runs into her room (and its margin): turn the least way that clears it, if it is soon, rather astern
				// of her than across her bow under way (a line's tail flies the leader's track later, when she has come on)
				if (RV < 1e-3) continue;
				const double Rel = Lo + WrapPi(Phi - Lo);
				if (Rel < Lo || Rel > Hi) continue;
				const double TimeIn = (Dist - R) / RV;
				if (TimeIn > kAvoidLookS && Dist - R > kAvoidReactM) continue;
				const double Bow = Boat.SpeedMs > 0.5 ? kAvoidBowCostRad : 0.0;
				const double PortCost = Rel - Lo + (bLoBow ? Bow : 0.0), StarboardCost = Hi - Rel + (bHiBow ? Bow : 0.0);
				Side = bKeepSide ? F.AvoidSide : (PortCost < StarboardCost ? -1 : 1);
				Psi = Side < 0 ? Lo - kAvoidMarginRad : Hi + kAvoidMarginRad;
				Urgency = TimeIn;
			}
			else
			{
				// inside the margin already: out of it, along its rim from the rim, straight out from deep inside
				const double Out = Dist > 1e-6 ? std::atan2(XE, XN) : Boat.HeadingRad + 0.5 * kPi;
				const double Q = std::min(1.0, Dist / std::max(1e-6, R));
				const double Dev = 0.5 * kPi * Q;
				if (RV > 1e-3 && std::cos(Phi - Out) >= std::cos(Dev)) continue;   // on its way out that steeply already
				Side = bKeepSide ? F.AvoidSide : (WrapPi(Phi - Out) < 0.0 ? -1 : 1);
				Psi = Out + double(Side) * Dev;
				Urgency = Q - 1.0;   // before any boat still ahead
			}
			if (Urgency < Best)
			{
				Best = Urgency;
				BestSide = Side;
				Desired = HeadingRelativeTo(std::cos(Psi), std::sin(Psi), Speed, DriftN, DriftE, VN, VE);
			}
		}
		if (BestSide == 0) return false;
		if (F.Age - F.AvoidAge > kAvoidKeepSideS) ++St.BoatTurns;
		F.AvoidSide = BestSide;
		F.AvoidAge = F.Age;
		Want = Desired;
		return true;
	}

	bool FBirdFlocks::CircleAwayFromBoats(FFlock& F, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map)
	{
		if (F.bLeaving || Obs.Boats.empty()) return false;
		double Radius = -1.0, Low = 0.0;
		for (const FBirdObservers::FBoat& Boat : Obs.Boats)
		{
			const double PN = F.N - Boat.North, PE = F.E - Boat.East;
			const double Half = 0.5 * std::max(1.0, Boat.LengthM);
			const double Ahead = Boat.SpeedMs * kAvoidLookS;   // her room now and over the next few seconds
			const double Room = BoatKeepOutRadius(Boat);
			const double Reach = Half + Ahead + Room + 200.0;
			if (PN * PN + PE * PE > Reach * Reach) continue;
			if (Radius < 0.0)
			{
				Radius = 0.0;
				for (const FMember& M : F.Members) { Radius = std::max(Radius, M.OffA); Low = std::min(Low, M.OffC); }
			}
			if (F.Up + Low - 1.0 > Boat.TopM + kAvoidOverM) continue;   // circling over her
			const double HN = std::cos(Boat.HeadingRad), HE = std::sin(Boat.HeadingRad);
			const double Along = std::max(-Half, std::min(Half + Ahead, PN * HN + PE * HE));
			const double XN = PN - Along * HN, XE = PE - Along * HE;
			const double Dist = std::sqrt(XN * XN + XE * XE);
			if (Dist > Room + Radius + PassDistance(F)) continue;
			// she is coming into the circle: off together, away from her course (a trip keeps its way and height; feeding
			// birds leave those fish to her)
			if (F.FeedId != 0) { F.FeedSkipped = F.FeedId; F.FeedId = 0; }
			if (F.Trip != ETrip::None)
			{
				BreakOff(F, Map, true);
				++St.BoatTurns;
				F.AvoidSide = 0;
				F.AvoidAge = F.Age;
				return true;
			}
			const FWildBird& B = Table.Birds[size_t(F.Bird)];
			const FBirdStyleParams& P = BirdStyleParams(B.Style);
			const double Out = Dist > 1e-6 ? std::atan2(XE, XN) : Boat.HeadingRad + 0.5 * kPi;
			double GN = F.N + 800.0 * std::cos(Out), GE = F.E + 800.0 * std::sin(Out);
			for (int Try = 0; Try < 7; ++Try)
			{
				const double A = Out + (Try & 1 ? 1.0 : -1.0) * 0.35 * double((Try + 1) / 2);
				const double D = F.Rng.Uniform(600.0, 1200.0);
				const double TN = F.N + D * std::cos(A), TE = F.E + D * std::sin(A);
				if (Map.BitsAt(TN, TE) & B.Habitats) { GN = TN; GE = TE; break; }
			}
			F.GoalN = GN;
			F.GoalE = GE;
			F.TargetUp = F.Rng.Uniform(P.AltMinM, P.AltMaxM);
			BreakOff(F, Map, true);   // (keeping that goal and height)
			++St.BoatTurns;
			F.AvoidSide = 0;
			F.AvoidAge = F.Age;
			return true;
		}
		return false;
	}

	void FBirdFlocks::KeepOutOfBoats(FMember& M, double SpanM, const FBirdObservers& Obs)
	{
		for (const FBirdObservers::FBoat& Boat : Obs.Boats)
		{
			if (M.Up >= Boat.TopM + 0.5) continue;
			const double DN = M.N - Boat.North, DE = M.E - Boat.East;
			const double Far = 0.5 * std::max(1.0, Boat.LengthM) + BoatKeepOutRadius(Boat) + SpanM + 1.0;
			if (DN * DN + DE * DE > Far * Far) continue;
			double ON = 0.0, OE = 0.0;
			const double Side = BoatSideClearance(Boat, M.N, M.E, ON, OE) - (0.5 * SpanM + 0.3);
			if (Side >= 0.0) continue;
			M.N -= Side * ON;
			M.E -= Side * OE;
			++St.BoatNudges;
		}
	}

	void FBirdFlocks::StepLeader(FFlock& F, double Dt, const FWildlifeConditions& C, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map)
	{
		const FWildBird& B = Table.Birds[size_t(F.Bird)];
		const FBirdStyleParams& P = BirdStyleParams(B.Style);
		const double WindMs = C.WindKn * 0.514444;
		const double WindTo = (C.WindFromDeg + 180.0) * kPi / 180.0;
		const double WN = WindMs * std::cos(WindTo), WE = WindMs * std::sin(WindTo);

		if (F.bResting)
		{
			// rafts drift slowly downwind and turn into the wind; waders and birds on a perch stand
			if (B.Style != EBirdStyle::Wading && F.Perch < 0)
			{
				F.N += 0.02 * WN * Dt;
				F.E += 0.02 * WE * Dt;
			}
			F.Heading = WindTo + kPi;
			return;
		}
		// heights are over the water: over land they keep the same height over the ground (the cell here and 100 m on)
		auto GroundUnder = [&](double N, double E, double H)
		{
			return std::max(Map.TopAt(N, E), std::max(Map.TopAt(N + 50.0 * std::cos(H), E + 50.0 * std::sin(H)),
				Map.TopAt(N + 100.0 * std::cos(H), E + 100.0 * std::sin(H))));
		};
		if (F.bCircling)
		{
			const double ToGoal = std::atan2(F.GoalE - F.E, F.GoalN - F.N);
			if (F.FeedId != 0)
			{
				// over feeding fish the circle keeps over them (StepFeeding keeps the goal on the spot), not drifting downwind
				const double D = std::hypot(F.GoalN - F.N, F.GoalE - F.E);
				const double Step = std::min(D, 2.0 * Dt);
				F.N += Step * std::cos(ToGoal);
				F.E += Step * std::sin(ToGoal);
			}
			else
			{
				// the centre drifts with the wind (a thermal) and wanders toward its goal
				F.N += (0.4 * WN + 0.5 * std::cos(ToGoal)) * Dt;
				F.E += (0.4 * WE + 0.5 * std::sin(ToGoal)) * Dt;
			}
			const double Ground = Map.TopAt(F.N, F.E);
			// (spiralling up no faster than a thermal lifts them, 1 to 3 m/s; down as a glide)
			const double Climb = (F.TargetUp + Ground - F.Up) * std::min(1.0, 0.2 * Dt);
			F.Up += std::max(-kMaxDescentMs * Dt, std::min(kMaxDescentMs * Dt, Climb));
			// a boat coming into a low circle breaks it up: they fly off together away from her
			if (CircleAwayFromBoats(F, Obs, Map)) return;
			// after a spell they break off together and fly on (not circling forever, Bean Dec 2), maybe to circle again;
			// over feeding fish they stay while the fish do (StepFeeding sends them on when the boil goes down)
			// (a flock wheeling over fish never set CircleLeft: it broke off the frame it began, and flew in and out at the
			// circle's edge, SailingSim.Wildlife.WaterFeeds on the Mac Dec 8)
			if (F.FeedId == 0)
			{
				F.CircleLeft -= Dt;
				if (F.CircleLeft <= 0.0 && !F.bLeaving) BreakOff(F, Map, false);
			}
			return;
		}
		const FBirdObservers::FBoat* Player = PlayerBoat(Obs);
		if (F.bFollowBoat && Player)
		{
			// astern of her, 35 m back or clear of her by its passing distance
			const FBirdObservers::FBoat& Boat = *Player;
			const double Back = std::max(35.0, 0.5 * Boat.LengthM + BoatKeepOutRadius(Boat) + PassDistance(F) + 10.0);
			F.GoalN = Boat.North - Back * std::cos(Boat.HeadingRad);
			F.GoalE = Boat.East - Back * std::sin(Boat.HeadingRad);
		}
		const double ToN = F.GoalN - F.N, ToE = F.GoalE - F.E;
		const double ToGoalM = std::hypot(ToN, ToE);
		double Speed = P.CruiseMs;
		if (F.bFollowBoat && Player) Speed = std::max(2.0, std::min(P.CruiseMs * 1.3, Player->SpeedMs + 0.05 * ToGoalM));
		if (F.bLanding) Speed *= 0.6;
		if (F.Trip == ETrip::Shelter) Speed *= 1.2;   // hurrying ahead of the storm
		// steer to the goal at the style's turn rate, with a little wander (insect hunters zigzag; a trip flies straighter),
		// or turn away from a boat
		const double Wander = F.Trip != ETrip::None ? 0.25 * P.Wander : P.Wander;
		double Want = std::atan2(ToE, ToN) + Wander * 1.2 * std::sin(F.Age * (0.7 + 0.13 * double(F.Seed % 7)));
		const bool bAvoid = AvoidBoats(F, Speed, 0.6 * WN, 0.6 * WE, Obs, Want);
		const double MaxTurn = P.TurnRateDeg * kPi / 180.0 * Dt * (bAvoid ? kAvoidTurnScale : 1.0);
		F.Heading = WrapPi(F.Heading + std::max(-MaxTurn, std::min(MaxTurn, WrapPi(Want - F.Heading))));
		// ground track: the air speed along the heading plus most of the wind (gulls into the wind hang)
		const double VN = Speed * std::cos(F.Heading) + 0.6 * WN, VE = Speed * std::sin(F.Heading) + 0.6 * WE;
		F.N += VN * Dt;
		F.E += VE * Dt;
		F.Speed = std::max(0.5, std::hypot(VN, VE));
		double Up = F.TargetUp;
		if (B.Style == EBirdStyle::Shearing) Up = P.AltMinM + (P.AltMaxM - P.AltMinM) * std::fabs(std::sin(0.25 * F.Age + double(F.Seed % 11)));
		if (F.bLanding) Up = 0.0;
		else Up += GroundUnder(F.N, F.E, F.Heading);
		// climb fast enough to clear a bank ahead, ease down slowly (a glide down, at most kMaxDescentMs)
		const double Rate = Up > F.Up ? (F.bFlushed ? 0.6 : 0.8) : 0.3;
		const double WasUp = F.Up;
		F.Up += (Up - F.Up) * std::min(1.0, Rate * Dt);
		if (!F.bLanding) F.Up = std::max(F.Up, WasUp - kMaxDescentMs * Dt);
		if (!F.bLanding) F.Up = std::max(F.Up, Map.TopAt(F.N, F.E) + 0.5);
		if (F.Trip != ETrip::None && ToGoalM < 60.0 && !F.bLanding)
		{
			if (F.bTripLand && CanRestAt(B, Map, F.N, F.E))
			{
				// evening gulls down on the water for the night: a raft from here on (bTripLand stays: EndStay)
				F.Trip = ETrip::None;
				F.Life = Exponential(F.Rng, 3.0 * kRestLife);
				F.bLanding = true;
				for (FMember& M : F.Members)
				{
					M.State = EBirdState::Landing;
					M.StateT = -F.Rng.Uniform(0.0, 3.0);
				}
				F.GoalN = F.N + 60.0 * std::cos(F.Heading);
				F.GoalE = F.E + 60.0 * std::sin(F.Heading);
			}
			else
			{
				// at its shore a shelter flight drops into cover (StepFlock fades it); the rest fly on out of the band
				if (F.Trip == ETrip::Shelter) F.bSettled = true;
				F.bTripLand = false;
				F.GoalN = F.N + 3000.0 * std::cos(F.Heading);
				F.GoalE = F.E + 3000.0 * std::sin(F.Heading);
			}
		}
		else if (ToGoalM < 60.0 && !F.bLanding)
		{
			const bool bCanLand = P.RestShare > 0.0 && !F.bLeaving && !F.bFollowBoat && !F.bPassing && CanRestAt(B, Map, F.N, F.E);
			if (F.bPassing)
			{
				// past her: on along the same line
				F.bPassing = false;
				F.GoalN = F.N + 600.0 * std::cos(F.Heading);
				F.GoalE = F.E + 600.0 * std::sin(F.Heading);
				if (!(Map.BitsAt(F.GoalN, F.GoalE) & B.Habitats)) NewGoal(F, Map, F.Rng.Uniform(800.0, 2500.0));
			}
			else if ((F.bFlushed && CanRestAt(B, Map, F.N, F.E)) || (bCanLand && F.Rng.Uniform01() < 0.3))
			{
				F.bLanding = true;
				for (FMember& M : F.Members)
				{
					M.State = EBirdState::Landing;
					M.StateT = -F.Rng.Uniform(0.0, 3.0);
				}
				F.GoalN = F.N + 60.0 * std::cos(F.Heading);
				F.GoalE = F.E + 60.0 * std::sin(F.Heading);
			}
			else if (!F.bFollowBoat)
			{
				const FBirdStyleParams& PS = P;
				if (!F.bLeaving && PS.CircleShare > 0.0 && F.Rng.Uniform01() < PS.CircleShare)
				{
					F.bCircling = true;
					StartCircleSpell(F);
					F.TargetUp = PS.CircleAltM * F.Rng.Uniform(0.7, 1.3);
					for (FMember& M : F.Members)
					{
						M.OffA = PS.CircleRadiusM * F.Rng.Uniform(0.5, 1.5);
						M.OffB = F.Rng.Uniform(0.0, kTwoPi);
						M.OffC = F.Rng.Uniform(-0.2, 0.2) * F.TargetUp;
						M.State = EBirdState::Circling;
						M.bSettling = false;
					}
				}
				NewGoal(F, Map, F.Rng.Uniform(800.0, 2500.0));
			}
		}
		// the track the followers fly
		F.PathT += Dt;
		while (F.PathT >= kPathStep)
		{
			F.PathT -= kPathStep;
			F.Path.push_back({F.N, F.E, F.Up, F.Heading});
			if (F.Path.size() > kPathPoints) F.Path.erase(F.Path.begin());
		}
	}

	void FBirdFlocks::StepWings(FFlock& F, size_t K, double Dt, double SurfaceUp, double Effort, bool bLift)
	{
		const FWildBird& B = Table.Birds[size_t(F.Bird)];
		const FBirdStyleParams& P = BirdStyleParams(B.Style);
		FMember& M = F.Members[K];
		const double Span = B.SizeM * M.Scale;
		const double Hz = BirdBeatHz(B.Style, Span) * M.HzMul * (1.0 + (kTakeOffRate - 1.0) * Effort);
		const bool bGlider = P.GlideMaxS > 0.0 && Effort < 0.5;
		auto Rand = [&]() { return WingRand(F.Seed, K, M.Draws); };
		auto NewBeats = [&]() { return std::max(1, std::min(int(P.BeatsMax), int(P.BeatsMin + (P.BeatsMax - P.BeatsMin + 1.0) * Rand()))); };
		// A glide sinks at the bird's speed over its glide ratio, less in ground effect (McCormick's factor on the induced
		// drag, half the drag at the best glide: brown pelicans skimming the water saved about half their induced drag,
		// Hainsworth 1988), less for shearwaters riding a breeze over the waves, not at all in rising air. It ends before
		// the bird is down to Floor over the water, so a bird a metre or two up glides a second or so (Bean Dec 2: birds
		// just over the water glided too far).
		const double H = M.Up - SurfaceUp;
		const double Floor = 0.2 + 0.25 * Span;
		double Sink = 0.0;
		if (!bLift && P.GlideRatio > 0.0)
		{
			const double X = 16.0 * std::max(0.0, H) / std::max(0.1, Span);
			const double Ground = X * X / (1.0 + X * X);
			Sink = P.CruiseMs / P.GlideRatio * (0.5 + 0.5 * Ground);
			if (B.Style == EBirdStyle::Shearing) Sink *= 1.0 - 0.8 * Smooth(8.0, 22.0, WindKn);
		}
		auto StartBout = [&](int Beats)
		{
			M.BeatsLeft = M.BoutBeats = std::max(1, Beats);
			M.BoutAge = F.Age;
			M.GlideLeft = 0.0;
			if (M.Amp < 0.05) M.Beat = 0.0;   // from the glide, the first beat starts at the top
		};
		// The bird ahead in a line or vee (lines and vees pass the flapping back: each bird takes up the bout of the one
		// ahead about where it began, a little late or early, with about as many beats).
		int Ahead = -1;
		if (bGlider && !F.bCircling && M.Rank > 0 && (F.Form == EBirdFormation::Line || F.Form == EBirdFormation::Vee))
		{
			const int Want = F.Form == EBirdFormation::Line ? M.Rank - 1 : (M.Rank <= 2 ? 0 : M.Rank - 2);
			for (size_t I = 0; I < F.Members.size(); ++I) if (F.Members[I].Rank == Want) { Ahead = int(I); break; }
		}
		if (!bGlider)
		{
			// steady flappers (and every bird taking off) beat on; any sag is made up
			if (M.BeatsLeft <= 0) StartBout(P.GlideMaxS > 0.0 ? NewBeats() : 1);
			M.GlideLeft = 0.0;
		}
		else if (M.BeatsLeft <= 0)
		{
			M.GlideLeft -= Dt;
			M.Sag -= Sink * Dt;
			bool bTookUp = false;
			if (Ahead >= 0)
			{
				const FMember& A = F.Members[size_t(Ahead)];
				const double Delay = std::max(0.0, (M.OffA - A.OffA) / std::max(1.0, F.Speed)) + M.FollowJit;
				if (A.BoutAge > M.FollowedAge && F.Age >= A.BoutAge + Delay)
				{
					M.FollowedAge = A.BoutAge;
					StartBout(A.BoutBeats + int(Rand() * 3.0) - 1);
					M.FollowJit = 0.05 + 0.3 * Rand();
					bTookUp = true;
				}
			}
			if (!bTookUp && (M.GlideLeft <= 0.0 || (Sink > 0.0 && H <= Floor))) StartBout(NewBeats());
		}
		const bool bFlapping = M.BeatsLeft > 0;
		if (bFlapping && M.Sag < 0.0) M.Sag = std::min(0.0, M.Sag + std::max(0.5, 1.5 * Sink) * Dt);   // flapping climbs back
		if (bLift) M.Sag = std::min(0.0, M.Sag + 0.5 * Dt);
		// the beat: its depth eases to the target (no snap into or out of a glide), the clock runs while the wings move
		const double Target = bFlapping ? std::min(1.0, (P.StrokeAmp + (1.0 - P.StrokeAmp) * Effort) * M.AmpJit) : 0.0;
		const double Ease = kAmpEasePerBeat * Hz * Dt;
		M.Amp += std::max(-Ease, std::min(Ease, Target - M.Amp));
		if (bFlapping || M.Amp > 1e-3)
		{
			M.Beat += Hz * M.BeatJit * Dt;
			while (M.Beat >= 1.0)
			{
				M.Beat -= 1.0;
				M.BeatJit = 0.96 + 0.08 * Rand();
				M.AmpJit = 0.92 + 0.16 * Rand();
				if (!bGlider || M.BeatsLeft <= 0 || --M.BeatsLeft > 0) continue;
				// the bout is done: a glide, as long as the height allows (else another bout)
				double G = P.GlideMinS + (P.GlideMaxS - P.GlideMinS) * Rand();
				if (bLift) G *= kLiftGlide;
				if (Ahead >= 0) G *= kLineGlide;
				if (Sink > 0.0) G = std::min(G, (H - Floor - 0.2) / Sink);
				if (G < 0.4) M.BeatsLeft = NewBeats();
				else M.GlideLeft = G;
			}
		}
		M.Phase = StrokePhase(M.Beat, kDownShareCruise + (kDownShareEffort - kDownShareCruise) * Effort);
	}

	void FBirdFlocks::StepMembers(FFlock& F, double Dt, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map)
	{
		const FWildBird& B = Table.Birds[size_t(F.Bird)];
		const FBirdStyleParams& P = BirdStyleParams(B.Style);
		const double Span = B.SizeM;
		// circling high, they ride rising air (thermals): long glides, no sag
		const bool bLift = (F.bCircling && F.TargetUp >= kLiftCircleUpM) || P.GlideRatio <= 0.0;
		// Where the track was a given distance behind the leader (the newest point is the leader's last). The arc length to
		// each point back is measured once a flock (PathCum[J]: to the J-th point back, 0 the leader), then each bird finds
		// its segment by bisection: walking the track per bird was most of the update in big flocks.
		const size_t NP = F.Path.size();
		bool bTrack = false;
		for (const FMember& M : F.Members) bTrack |= !F.bResting && !F.bCircling && M.State != EBirdState::OnWater;
		if (bTrack)
		{
			PathCum.resize(NP + 1);
			PathCum[0] = 0.0;
			double PN = F.N, PE = F.E;
			for (size_t J = 0; J < NP; ++J)
			{
				const FPathPoint& Pt = F.Path[NP - 1 - J];
				const double SN = PN - Pt.N, SE = PE - Pt.E;
				PathCum[J + 1] = PathCum[J] + std::sqrt(SN * SN + SE * SE);
				PN = Pt.N; PE = Pt.E;
			}
		}
		auto Back = [&](double Dist, double& N, double& E, double& Up, double& H)
		{
			// the first segment (from the point J-1 back to J) reaching Dist, skipping zero-length ones
			size_t J = size_t(std::lower_bound(PathCum.begin() + 1, PathCum.begin() + std::ptrdiff_t(NP + 1), Dist) - PathCum.begin());
			while (J <= NP && PathCum[J] - PathCum[J - 1] <= 1e-6) ++J;
			if (J <= NP)
			{
				const FPathPoint& Pt = F.Path[NP - J];
				const double PN = J == 1 ? F.N : F.Path[NP - J + 1].N, PE = J == 1 ? F.E : F.Path[NP - J + 1].E;
				const double PU = J == 1 ? F.Up : F.Path[NP - J + 1].Up;
				const double T = (Dist - PathCum[J - 1]) / (PathCum[J] - PathCum[J - 1]);
				N = PN + (Pt.N - PN) * T; E = PE + (Pt.E - PE) * T; Up = PU + (Pt.Up - PU) * T; H = Pt.Heading;
				return;
			}
			// past the track's end: straight on back from its oldest point
			const double Left = Dist - PathCum[NP];
			const double PN = NP ? F.Path[0].N : F.N, PE = NP ? F.Path[0].E : F.E, PU = NP ? F.Path[0].Up : F.Up;
			H = NP ? F.Path[0].Heading : F.Heading;
			N = PN - Left * std::cos(H); E = PE - Left * std::sin(H); Up = PU;
		};
		bool bAllLanded = F.bLanding;
		for (size_t K = 0; K < F.Members.size(); ++K)
		{
			FMember& M = F.Members[K];
			const double OldN = M.N, OldE = M.E, OldH = M.Heading;
			M.StateT += Dt;
			double TN = F.N, TE = F.E, TU = F.Up, TH = F.Heading;   // the member's slot
			if (F.bResting)
			{
				TN = F.N + M.OffA; TE = F.E + M.OffB; TU = F.Perch >= 0 ? F.Up : 0.0; TH = F.Heading + 0.3 * std::sin(M.OffA);
			}
			else if (F.bCircling)
			{
				const double Dir = F.Side;
				const double W = Dir * P.CruiseMs / std::max(5.0, M.OffA);
				const double A = M.OffB + W * F.Age;
				TN = F.N + M.OffA * std::cos(A);
				TE = F.E + M.OffA * std::sin(A);
				TU = std::max(2.0, F.Up + M.OffC);
				TH = A + Dir * 0.5 * kPi;
			}
			else
			{
				if (M.bSettling && Dt > 0.0)
				{
					// from where it was circling into its slot in the formation, over about 15 s
					const double Rate = std::min(1.0, Dt / 15.0), MaxStep = 0.25 * P.CruiseMs * Dt;
					auto Ease = [&](double& X, double To) { X += std::max(-MaxStep, std::min(MaxStep, (To - X) * Rate + (To > X ? 0.02 : -0.02) * Dt)); };
					Ease(M.OffA, M.SlotA);
					Ease(M.OffB, M.SlotB);
					Ease(M.OffC, M.SlotC);
					if (std::fabs(M.OffA - M.SlotA) + std::fabs(M.OffB - M.SlotB) + std::fabs(M.OffC - M.SlotC) < 0.3)
					{
						M.OffA = M.SlotA; M.OffB = M.SlotB; M.OffC = M.SlotC;
						M.bSettling = false;
					}
				}
				Back(std::max(0.0, M.OffA), TN, TE, TU, TH);
				TN += -M.OffB * std::sin(TH);   // to the right of the track for positive OffB (east of north)
				TE += M.OffB * std::cos(TH);
				TU = std::max(F.bLanding ? 0.0 : 0.6, TU + M.OffC);
			}
			// a glide costs height (StepWings), made up flapping
			if (!F.bResting && !F.bLanding) TU += M.Sag;
			// flying, a slot never takes a bird into the ground or the trees
			if (!F.bResting && !F.bLanding) TU = std::max(TU, Map.TopAt(TN, TE) + 0.6);
			if (Dt <= 0.0)
			{
				// a new flock: every bird starts in its slot
				M.N = TN; M.E = TE; M.Up = F.bResting ? (F.Perch >= 0 ? F.Up : 0.0) : TU; M.Heading = TH;
			}

			if (M.State == EBirdState::TakingOff)
			{
				// sat still until its turn (paddling out of a boat's way), then a running take-off: away, low, wings hard
				if (M.StateT < M.TakeOffDelay) { KeepOutOfBoats(M, Span * M.Scale, Obs); bAllLanded = false; continue; }
				const double T = M.StateT - M.TakeOffDelay;
				const double V = P.CruiseMs * Smooth(0.0, 2.5, T);
				const double Join = Smooth(1.5, 4.0, T);
				double SN = V * std::cos(M.Heading) * Dt + (TN - M.N) * std::min(1.0, Join * 1.5 * Dt);
				double SE = V * std::sin(M.Heading) * Dt + (TE - M.E) * std::min(1.0, Join * 1.5 * Dt);
				// (joining the flock's line no faster than a bird closes in on its slot in the air)
				const double StepM = std::sqrt(SN * SN + SE * SE), MaxStep = kCloseInSpeed * std::max(F.Speed, P.CruiseMs) * Dt;
				if (StepM > MaxStep) { SN *= MaxStep / StepM; SE *= MaxStep / StepM; }
				M.N += SN;
				M.E += SE;
				M.Up += std::min(2.0, 0.8 * T) * Dt;
				M.Up += (TU - M.Up) * std::min(1.0, Join * 1.0 * Dt);
				KeepOutOfBoats(M, Span * M.Scale, Obs);
				M.Heading = WrapPi(M.Heading + WrapPi(std::atan2(M.E - OldE, M.N - OldN) - M.Heading) * std::min(1.0, 3.0 * Dt));
				M.Sag = 0.0;
				StepWings(F, K, Dt, Map.TopAt(M.N, M.E), 1.0 - Smooth(2.5, 4.0, T), false);
				if (T > 4.0)
				{
					// up and away: from here each bird flaps and glides on its own (no two in step from the same take-off)
					M.State = EBirdState::Flying;
					M.BeatsLeft = M.BoutBeats = std::max(1, int(P.BeatsMin + (P.BeatsMax - P.BeatsMin + 1.0) * WingRand(F.Seed, K, M.Draws)));
					M.BoutAge = F.Age;
				}
				bAllLanded = false;
				continue;
			}
			if (M.State == EBirdState::Landing)
			{
				// in turn, glide down, a few beats to stop, wings folded on the water
				const double T = M.StateT;
				const double Close = Smooth(0.0, 3.0, T);
				M.N += (TN - M.N) * std::min(1.0, 2.0 * Dt) * (1.0 - Close) + std::cos(M.Heading) * P.CruiseMs * (1.0 - Close) * 0.4 * Dt;
				M.E += (TE - M.E) * std::min(1.0, 2.0 * Dt) * (1.0 - Close) + std::sin(M.Heading) * P.CruiseMs * (1.0 - Close) * 0.4 * Dt;
				M.Up = std::max(0.0, M.Up - std::max(0.5, M.Up) * Smooth(0.0, 1.0, T) * Dt);
				KeepOutOfBoats(M, Span * M.Scale, Obs);
				M.Sag = 0.0;
				if (M.BeatsLeft <= 0) M.BeatsLeft = M.BoutBeats = 1;
				StepWings(F, K, Dt, Map.TopAt(M.N, M.E), 0.6, false);   // a few deep beats to stop
				if (T > 3.0 && M.Up <= 0.05)
				{
					M.Up = 0.0;
					M.State = B.Style == EBirdStyle::Wading ? EBirdState::Standing : EBirdState::OnWater;
					NewSplashes.push_back({M.N, M.E, float(Span), false});
				}
				else bAllLanded = false;
				continue;
			}
			if (M.State == EBirdState::OnWater || M.State == EBirdState::Standing)
			{
				M.Amp = 0.0;
				M.BeatsLeft = 0;
				M.Sag = 0.0;
				if (F.bResting)
				{
					M.N += (TN - M.N) * std::min(1.0, 0.2 * Dt);
					M.E += (TE - M.E) * std::min(1.0, 0.2 * Dt);
					M.Heading = WrapPi(M.Heading + WrapPi(TH - M.Heading) * std::min(1.0, 0.3 * Dt));
					M.Up = F.Perch >= 0 ? F.Up : 0.0;
				}
				continue;
			}
			bAllLanded = false;

			if (M.State == EBirdState::Diving)
			{
				// fold and drop
				const double T = M.StateT;
				M.Up = std::max(0.0, M.DiveFromUp * (1.0 - T * T / 0.8));
				KeepOutOfBoats(M, Span * M.Scale, Obs);
				M.Pitch = -1.2;
				M.Amp = 0.0;
				M.BeatsLeft = 0;
				if (M.Up <= 0.0)
				{
					NewSplashes.push_back({M.N, M.E, float(Span), true});
					M.State = EBirdState::OnWater;
					M.StateT = 0.0;
					M.Pitch = 0.0;
				}
				continue;
			}
			if (M.State == EBirdState::OnWater && !F.bResting)
			{
				continue;
			}
			// a plunging bird surfaces and climbs back to its circle
			// over feeding fish (Phase 2) pelicans plunge, gulls and shearwaters dip, terns dive three times as often
			const bool bOverFish = F.FeedId != 0;
			// (only over water: before Phase 2 drew the splashes, terns circling a shore dove into the ground, wildlife-check;
			// and only where the whole cell is water, its top 0 on the 12.5 m samples: by the dam a cell's centre can be
			// water with a bank inside it)
			if (F.bCircling && (B.Style == EBirdStyle::HoverPlunge || bOverFish) && M.State == EBirdState::Circling && M.Up > 4.0 &&
				F.Rng.Uniform01() < Dt / (bOverFish ? 8.0 : 25.0) && Map.HeightAt(M.N, M.E) < -0.5 && Map.TopAt(M.N, M.E) <= 0.0)
			{
				M.State = EBirdState::Diving;
				M.StateT = 0.0;
				M.DiveFromUp = M.Up;
				continue;
			}

			// fly to the slot: close in quickly, follow tightly once there, but never faster than half as fast again as the
			// flock flies: a slot that jumps (a circle opening into a line) is flown to, not zipped to (birds 60 m off
			// their slots crossed at 70 to 160 m/s, Nov 27)
			const double GN = TN - M.N, GE = TE - M.E;
			const double Gap = std::sqrt(GN * GN + GE * GE);
			const double Rate = Gap > 5.0 ? 1.2 : 6.0;
			const double Step = std::min(Gap * std::min(1.0, Rate * Dt), kCloseInSpeed * std::max(F.Speed, P.CruiseMs) * Dt);
			if (Gap > 1e-9)
			{
				M.N += GN / Gap * Step;
				M.E += GE / Gap * Step;
			}
			M.Up += (TU - M.Up) * std::min(1.0, 2.0 * Dt);
			if (Dt > 0.0)
			{
				// never through a boat (her hull, rig and sails: BoatKeepOutRadius)
				KeepOutOfBoats(M, Span * M.Scale, Obs);
				const double MN = M.N - OldN, ME = M.E - OldE;
				const double Moved = std::sqrt(MN * MN + ME * ME);
				M.Heading = Moved > 0.01 ? std::atan2(M.E - OldE, M.N - OldN) : TH;
			}
			else
			{
				M.N = TN; M.E = TE; M.Up = TU; M.Heading = TH;
				KeepOutOfBoats(M, Span * M.Scale, Obs);
			}
			// bank into the turn
			const double YawRate = Dt > 0.0 ? WrapPi(M.Heading - OldH) / Dt : 0.0;
			const double Bank = std::atan(F.Speed * YawRate / kG);
			M.Bank += (std::max(-0.9, std::min(0.9, Bank)) - M.Bank) * std::min(1.0, 4.0 * Dt);
			if (B.Style == EBirdStyle::Shearing) M.Bank = 0.8 * std::sin(0.25 * F.Age + double(F.Seed % 11) + 0.3 * double(K));
			M.Pitch = 0.0;
			// bouts of beats, then glides as far as the height allows
			{
				// (a thermal lifts them only once they are up in it: lower down they flap and glide their way up)
				const double Surface = Map.TopAt(M.N, M.E);
				if (Dt > 0.0) StepWings(F, K, Dt, Surface, 0.0, bLift && (P.GlideRatio <= 0.0 || M.Up - Surface >= kLiftFromM));
			}
			M.State = F.bCircling ? EBirdState::Circling : (M.BeatsLeft > 0 ? EBirdState::Flying : EBirdState::Gliding);
			// and never through a bank it is climbing over
			if (!F.bLanding) M.Up = std::max(M.Up, Map.TopAt(M.N, M.E) + 0.4);
		}
		// Plunged birds rest a moment, then climb back.
		for (FMember& M : F.Members)
		{
			if (M.State == EBirdState::OnWater && !F.bResting && !F.bLanding && M.StateT > 1.5)
			{
				M.State = EBirdState::TakingOff;
				M.StateT = 0.0;
				M.TakeOffDelay = 0.0;
			}
		}
		if (F.bLanding && bAllLanded && !F.Members.empty())
		{
			F.bLanding = false;
			F.bFlushed = false;
			F.bResting = true;
			F.Up = 0.0;
			double SN = 0.0, SE = 0.0;
			for (const FMember& M : F.Members) { SN += M.N; SE += M.E; }
			F.N = SN / double(F.Members.size());
			F.E = SE / double(F.Members.size());
			for (FMember& M : F.Members) { M.OffA = M.N - F.N; M.OffB = M.E - F.E; }
		}
	}

	const FFeedingSpot* FBirdFlocks::FeedById(uint64_t Id) const
	{
		for (const FFeedingSpot& S : Feeds) if (S.Id == Id) return &S;
		return nullptr;
	}

	bool FBirdFlocks::StepFeeding(FFlock& F, double Dt, const FWildlifeHabitatMap& Map)
	{
		if (F.Trip != ETrip::None) return false;   // on their way somewhere (SeekShelter let go of the fish)
		const FWildBird& B = Table.Birds[size_t(F.Bird)];
		// who comes to feeding fish, and how likely a passing flock is to turn to them (start values; tune against video)
		double Join = 0.0, LowM = 8.0;
		switch (B.Style)
		{
		case EBirdStyle::HoverPlunge: Join = 0.9; LowM = 12.0; break;   // terns hover and dive from 5 to 20 m
		case EBirdStyle::FlapHang:    Join = 0.8; LowM = 7.0; break;    // gulls wheel low and dip
		case EBirdStyle::HeavyGlider: Join = 0.6; LowM = 10.0; break;   // brown pelicans plunge from 6 to 15 m
		case EBirdStyle::Shearing:    Join = 0.7; LowM = 5.0; break;    // shearwaters join tuna frenzies
		default: return false;
		}
		auto StopCircling = [&]()
		{
			F.bCircling = false;
			for (FMember& M : F.Members) if (M.State == EBirdState::Circling) M.State = EBirdState::Flying;
		};
		if (F.FeedId != 0)
		{
			const FFeedingSpot* S = FeedById(F.FeedId);
			if (!S || F.bLeaving || F.bResting || F.bLanding || F.bFollowBoat)
			{
				// the fish went down (or the birds were flushed or left): on their way again
				F.FeedId = 0;
				if (!F.bLeaving && !F.bResting && !F.bLanding)
				{
					StopCircling();
					const FBirdStyleParams& P = BirdStyleParams(B.Style);
					F.TargetUp = F.Rng.Uniform(P.AltMinM, P.AltMaxM);
					NewGoal(F, Map, F.Rng.Uniform(800.0, 2500.0));
				}
				return false;
			}
			F.GoalN = S->North;
			F.GoalE = S->East;
			F.bPassing = false;
			if (!F.bCircling && std::hypot(F.N - S->North, F.E - S->East) < S->RadiusM + 60.0)
			{
				// over the fish: wheel low round them (the circle's centre follows the spot, StepLeader)
				F.bCircling = true;
				F.TargetUp = LowM * F.Rng.Uniform(0.8, 1.3);
				for (FMember& M : F.Members)
				{
					M.OffA = std::max(5.0, S->RadiusM * F.Rng.Uniform(0.4, 1.3));
					M.OffB = F.Rng.Uniform(0.0, kTwoPi);
					M.OffC = F.Rng.Uniform(-0.25, 0.25) * F.TargetUp;
					if (M.State == EBirdState::Flying || M.State == EBirdState::Gliding) M.State = EBirdState::Circling;
				}
			}
			F.Life = std::max(F.Life, 30.0);   // they stay while the fish do
			return true;
		}
		if (Feeds.empty() || F.bLeaving || F.bResting || F.bLanding || F.bFollowBoat || F.bPlaced) return false;
		F.FeedLookT -= Dt;
		if (F.FeedLookT > 0.0) return false;
		F.FeedLookT = 3.0;
		const FFeedingSpot* Best = nullptr;
		double BestD = FeedReachM;
		for (const FFeedingSpot& S : Feeds)
		{
			if (S.Intensity < 0.3 || S.Id == F.FeedSkipped) continue;
			const double D = std::hypot(F.N - S.North, F.E - S.East);
			if (D < BestD) { BestD = D; Best = &S; }
		}
		if (!Best) return false;
		if (F.Rng.Uniform01() >= Join)
		{
			F.FeedSkipped = Best->Id;   // decided once a spot
			return false;
		}
		F.FeedId = Best->Id;
		StopCircling();
		F.bPassing = false;
		F.GoalN = Best->North;
		F.GoalE = Best->East;
		const FBirdStyleParams& P = BirdStyleParams(B.Style);
		F.TargetUp = std::min(F.TargetUp, std::max(LowM, P.AltMaxM));
		F.Life = std::max(F.Life, 120.0);
		++St.FeedJoins;
		return true;
	}

	void FBirdFlocks::StepFlock(FFlock& F, double Dt, const FWildlifeConditions& C, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map)
	{
		const FWildBird& B = Table.Birds[size_t(F.Bird)];
		F.Age += Dt;
		F.Life -= Dt;
		const double CamD = std::hypot(F.N - Obs.CamNorth, F.E - Obs.CamEast);
		if (F.bLeaving)
		{
			F.Fade = std::max(0.0, F.Fade - Dt / kFadeSeconds * (CamD > 0.9 * FarM ? 1.0 : (F.bSettled ? 0.4 : 0.0)));
		}
		else
		{
			F.Fade = std::min(1.0, F.Fade + Dt / kFadeSeconds);
		}
		CheckFlush(F, Obs, Map);
		// a raft a boat is sailing at waits for her (it lifts as she arrives, a flush, not just before)
		if (F.Life <= 0.0 && !F.bLeaving && F.bResting && !F.bFlushed && BoatClosingOn(F, Obs)) F.Life = kWaitSeconds;
		if (F.Life <= 0.0 && !F.bLeaving)
		{
			// time to go: rafts take off, circlers break off, everyone heads out of the camera's 2 km
			EndStay(F);
			F.bLeaving = true;
			F.bFollowBoat = false;
			if (F.bResting && !F.bFlushed)
			{
				// they take off on their own, into the wind they face
				FBirdObservers Self;
				FBirdObservers::FBoat From;
				From.North = F.N - 10.0 * std::cos(F.Heading);
				From.East = F.E - 10.0 * std::sin(F.Heading);
				From.HeadingRad = F.Heading;
				Self.Boats.push_back(From);
				if (CheckFlush(F, Self, Map, true)) --St.Flushes;   // not a boat's doing
			}
			const double Out = std::atan2(F.E - Obs.CamEast, F.N - Obs.CamNorth);
			F.GoalN = Obs.CamNorth + (FarM + 800.0) * std::cos(Out);
			F.GoalE = Obs.CamEast + (FarM + 800.0) * std::sin(Out);
			F.bLanding = false;
			// circlers leave together, falling in behind the bird out in front
			if (F.bCircling) BreakOff(F, Map, true);
			for (FMember& M : F.Members) if (M.State == EBirdState::Circling) M.State = EBirdState::Flying;
		}
		// Phase 2c: a storm front on its way: each flying flock turns for shelter at its own moment (ShelterAt), soaring
		// birds first; rafts and birds on the bank sit it out, swallows and migrants carry on
		if (!F.bLeaving && !F.bResting && !F.bLanding && F.Trip == ETrip::None && StormWarning(C) > F.ShelterAt) SeekShelter(F, C, Map);
		// Phase 2: fish feeding at the surface pull passing gulls, terns, pelicans and shearwaters in
		const bool bFeeding = StepFeeding(F, Dt, Map);
		// Gulls and terns now and then follow the player's boat for a while.
		const FBirdObservers::FBoat* Player = PlayerBoat(Obs);
		if (!bFeeding && !F.bLeaving && !F.bResting && !F.bCircling && !F.bFollowBoat && !F.bLanding && F.Trip == ETrip::None &&
			B.Style == EBirdStyle::FlapHang && Player &&
			std::hypot(F.N - Player->North, F.E - Player->East) < 300.0 && F.Rng.Uniform01() < Dt / 600.0)
		{
			F.bFollowBoat = true;
			F.Life = std::max(F.Life, 120.0);
		}
		if (F.bFollowBoat && (F.Life < 30.0 || !Player)) F.bFollowBoat = false;
		StepLeader(F, Dt, C, Obs, Map);
		// Most birds in the 2 km band are past the drawing budget: a flock with none drawn last frame steps its birds every
		// fourth frame (on the time gone since), a drawn one every frame.
		F.MemberDt += Dt;
		if (F.bDrawn || F.bLanding || ((Frame + F.Seed) & 3u) == 0)
		{
			StepMembers(F, F.MemberDt, Obs, Map);
			F.MemberDt = 0.0;
		}
	}

	void FBirdFlocks::BuildDraw(const FBirdObservers& Obs)
	{
		Drawn.clear();
		St.Flocks = int(Flocks.size());
		St.Birds = St.Airborne = St.Resting = St.Feeding = 0;
		for (const FFlock& F : Flocks) if (F.FeedId != 0 && F.bCircling) ++St.Feeding;
		std::vector<FBirdDraw>& All = Candidates;
		All.clear();
		CandidateFlock.clear();
		for (size_t FI = 0; FI < Flocks.size(); ++FI)
		{
			FFlock& F = Flocks[FI];
			F.bDrawn = false;
			const FWildBird& B = Table.Birds[size_t(F.Bird)];
			for (size_t MI = 0; MI < F.Members.size(); ++MI)
			{
				const FMember& M = F.Members[MI];
				++St.Birds;
				const bool bDown = M.State == EBirdState::OnWater || M.State == EBirdState::Standing ||
					(M.State == EBirdState::TakingOff && M.StateT < M.TakeOffDelay);
				bDown ? ++St.Resting : ++St.Airborne;
				const double DN = M.N - Obs.CamNorth, DE = M.E - Obs.CamEast, DU = M.Up - Obs.CamUp;
				const double Dist = std::sqrt(DN * DN + DE * DE + DU * DU);
				if (Dist > FarM || F.Fade <= 0.0) continue;
				FBirdDraw D;
				D.North = M.N; D.East = M.E; D.Up = M.Up;
				D.HeadingRad = float(M.Heading);
				D.PitchRad = float(M.Pitch);
				D.BankRad = float(M.Bank);
				D.WingPhase = float(M.Phase);
				D.WingAmp = bDown ? 0.0f : float(M.Amp);
				D.Fold = (bDown || M.State == EBirdState::Diving) ? 1.0f : 0.0f;
				D.Fade = float(F.Fade);
				D.SizeM = float(B.SizeM * M.Scale);
				D.Bird = uint16_t(F.Bird);
				D.Style = B.Style;
				// (a bird down half a metre over the water is on a perch, or still waiting there to take off: it stands, never floats)
				D.State = bDown ? ((B.Style == EBirdStyle::Wading || M.Up > 0.5) ? EBirdState::Standing : EBirdState::OnWater) : M.State;
				D.DistanceM = float(Dist);
				D.Key = (F.Id << 8) | uint64_t(MI);   // (kMaxMembers is under 256)
				D.bInView = !Obs.bHasView || Dist < 1e-3 ||
					(DN * Obs.ViewNorth + DE * Obs.ViewEast + DU * Obs.ViewUp) >= Obs.ViewCosHalf * Dist;
				All.push_back(D);
				CandidateFlock.push_back(uint32_t(FI));
			}
		}
		// In view first, then nearest first: out of view a bird ranks as if ViewOutsideWeight times farther (it still gets
		// drawn when there is budget to spare, so turning the camera finds birds already there).
		DrawRank.clear();
		DrawRank.reserve(All.size());
		for (size_t K = 0; K < All.size(); ++K)
			DrawRank.push_back({All[K].DistanceM * (All[K].bInView ? 1.0f : float(ViewOutsideWeight)), uint32_t(K)});
		std::sort(DrawRank.begin(), DrawRank.end());
		// Bodies to the nearest within the near and mid budgets (a near bird past Near takes a mid body); every other bird a
		// quad within Far, so a big flock close by is drawn whole rather than cut at the bodies' budget.
		int NNear = 0, NMid = 0, NFar = 0, NView = 0;
		for (const std::pair<float, uint32_t>& R : DrawRank)
		{
			FBirdDraw& D = All[R.second];
			if (D.DistanceM < NearM && NNear < Budget.Near) { D.bBody = true; ++NNear; }
			else if (D.DistanceM < MidM && NMid < Budget.Mid) { D.bBody = true; ++NMid; }
			else if (NFar < Budget.Far) { D.bBody = false; ++NFar; }
			else continue;
			NView += D.bInView ? 1 : 0;
			Flocks[CandidateFlock[R.second]].bDrawn = true;
			Drawn.push_back(D);
		}
		St.Near = NNear; St.Mid = NMid; St.Far = NFar; St.InView = NView;
	}
}

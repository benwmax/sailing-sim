#pragma once

#include "SailingPhysicsApi.h"
#include "SailingMath.h"
#include "Foil.h"
#include "Sail.h"
#include "SquareRig.h"
#include "Wind.h"
#include "Waves.h"
#include "LakeTerrain.h"
#include <vector>
#include <utility>
#include <algorithm>

namespace Sailing
{
	/** What the crew does. All values are normalized; the boat model turns them into angles and loads. */
	struct FBoatControls
	{
		double Tiller = 0.0;     // -1..1, positive turns the bow to starboard (tiller pushed to port)
		double MainSheet = 0.3;  // 0 = trimmed hard in, 1 = fully eased
		double JibSheet = 0.3;   // 0 = trimmed hard in, 1 = fully eased
		double Traveler = 0.0;   // -1 = car to windward, 0 = centered, 1 = car to leeward
		double Vang = 0.3;       // 0..1 boom vang tension
		double Cunningham = 0.0; // 0..1
		double Outhaul = 0.3;    // 0..1, 1 = foot flat
		double Backstay = 0.0;   // 0..1, bends the mast and tightens the forestay
		bool bWingOnWing = false; // running: hold the jib out on the windward side, opposite the main
		bool bBackJib = false;    // hold the jib aback (sheeted on the windward side): heaving to, getting out of irons
		double Hike = 0.0;       // -1 = crew on the leeward side, 0 = sitting on the windward rail, 1 = fully hiked (or out on the wire)
		double CrewAft = 0.0;    // 0 = the crew's usual place, 1 = as far aft as they go (a dinghy sailor sits back planing)
		bool bSpinnaker = false; // spinnaker (or gennaker / screacher) hoisted, if the boat has one
		bool bSailsDown = false; // furled and covered (tied up in her slip): no sail force; the rig's and hull's windage stay
		double SpinSheet = 0.5;  // 0 = trimmed in, 1 = eased
		int Reef = 0;            // mainsail reefs taken in (0 = full main)
		double Board = 1.0;      // centerboard / daggerboard / swing keel: 1 = fully down, 0 = up
		double Throttle = 0.0;   // engine(s): -1 full astern .. 1 full ahead (0 = neutral)
		// A square rig (SquareRig.h; the frigate): each mast's yards braced together, -1..1 of its lowest yard's limit
		// (+ = braced up for a wind from starboard), and what the crew have done with each square sail and reef.
		double Brace[kMaxMasts] = { 0.0, 0.0, 0.0 };
		ESailSet SquareSet[kMaxSquareSails] = { ESailSet::Set, ESailSet::Set, ESailSet::Set, ESailSet::Set, ESailSet::Set, ESailSet::Set,
			ESailSet::Set, ESailSet::Set, ESailSet::Set, ESailSet::Set, ESailSet::Set, ESailSet::Set };
		unsigned char SquareReef[kMaxSquareSails] = {};
		// Fore-and-aft sails handed (the frigate's spanker brailed in, her headsails or staysails hauled down).
		bool bMainDown = false;
		bool bJibDown = false;
		bool bStaysailDown = false;
		double ThrottleSplit = 0.0; // twin engines: + = more thrust on the port engine (turns the bow to starboard)
		bool bRighting = false;  // capsized: crew on the centerboard (dinghy) or on the righting line (beach cat)
		// A foiling moth (docs/moth-physics/): the twist grip on the tiller extension tilts the rudder's elevator (-1..1 of
		// FBoatConfig::ElevatorTrimRangeDeg, + = leading edge up: more lift aft, bow down), and the wand's ride-height setting (-1..1 of
		// FWandDef::RideHeightRangeDeg on its set point, + = flies higher). Every other boat ignores both.
		double ElevatorTrim = 0.0;
		double RideHeight = 0.0;
	};

	enum class EBoatType : unsigned char
	{
		J22, Sunfish, ILCA7, Catalina22, Catalina30, Hobie16, Corsair880, Lagoon42,
		Maxi, // the prologue's made-up 100 ft maxi (Tools/boats/maxi): in the catalogue only for the prologue for now
		Bluebonnet, // the invented 1937 J-Class yacht (Tools/shipkit/jclass, docs/jclass-13): deep water only (4.5 m draft)
		Commonwealth, // the invented 1797 frigate (Tools/shipkit/frigate, docs/frigate-physics): a square rig, deep water only (6.5 m draft)
		Moth, // "Lacewing 11", the invented foiling moth (Tools/shipkit/moth, docs/moth-1, docs/moth-physics): flies on two lifting foils
		Count
	};

	/** The boat's code name ("J/22", "Hobie 16"): logs, dev arguments (-SailingBoat=), file lookups and reference checks. */
	SAILINGPHYSICS_API const char* BoatTypeName(EBoatType Type);
	/** The name a player sees ("Club Keelboat 22"): invented, plain names, never a real class or maker (docs/boat-names/).
	 *  Menus, the HUD, race entries, the logbook and status lines use this; code, saves and dev args keep BoatTypeName. */
	SAILINGPHYSICS_API const char* BoatDisplayName(EBoatType Type);

	/** A square-rigged ship (the frigate): her sails are yards and braces, not sheets (ShipSailPlans.h, ShipHandling.h).
	 *  Per-type crew and visual code that assumes a fore-and-aft rig skips her until it learns hers. */
	inline bool IsSquareRigged(EBoatType Type) { return Type == EBoatType::Commonwealth; }

	/**
	 * docs/main-foot/: whether the main's foot is held along the boom (a bolt rope in the boom's groove, or laced to it), so
	 * it lies straight along the boom and can't belly away from it; otherwise the main is loose-footed (held only at the
	 * tack and clew). From the boats' own rigs: the J/22 (class rules allow either; club boats like Bean's at the lake run
	 * the bolt rope in the groove), the Catalina 22 and the Hobie 16 (bolt rope in the boom), the Sunfish (laced to its
	 * lower spar) and Bluebonnet (a 1930s foot on the boom). Loose: the ILCA 7, the Catalina 30 (most of her sails today),
	 * the Corsair 880, the Lagoon 42, the maxi and the moth. Drawing only (FSailCloth::SetFootOnBoom): the physics is unchanged.
	 */
	inline bool MainFootOnBoom(EBoatType Type)
	{
		switch (Type)
		{
		case EBoatType::J22:
		case EBoatType::Catalina22:
		case EBoatType::Hobie16:
		case EBoatType::Sunfish:
		case EBoatType::Bluebonnet:
			return true;
		default:
			return false;
		}
	}

	/**
	 * One hull's shape in the boat frame (origin at the design waterline, midships of the waterline; X fwd, Y stbd,
	 * Z up). Plan view: a half-ellipse forward of the widest station, a gentle taper aft to the transom. Sections: a
	 * flat run with a turn of the bilge set by BilgePower (4 = firm bilge, 2 = round, closer to 1 = V).
	 */
	struct SAILINGPHYSICS_API FHullShape
	{
		double CenterY = 0.0;          // lateral position of this hull's centerline (multihulls)
		double BowX = 3.45, SternX = -3.41;
		double WaterlineMidX = -0.15, WaterlineHalfLength = 2.895;
		double MaxHalfBeam = 1.22, MaxBeamX = -0.4;
		double AftLength = 3.0, TransomBeamLoss = 0.27; // half-beam lost from the widest station to AftLength aft of it
		double SheerZ = 0.62, SheerRise = 0.10, SheerRiseFromX = 1.0;
		double BowOverhangSlope = 1.1, SternOverhangSlope = 0.5;
		double BilgePower = 4.0;
		double DepthScale = 1.0;       // canoe depth relative to the main hull's
		double DepthOffset = 0.0;      // m the keel line sits above the main hull's (amas clear of the water at rest)
		double PlaningLift = 0.0;      // dynamic lift coefficient of the bottom (planing dinghies)

		/**
		 * A hull drawn by its sections instead of the formula above (the prologue maxi: the PC's exported hull). Each
		 * station is a half section from the keel (Y 0) to the sheer, half breadths never decreasing, every station with
		 * the same number of points; stations run stern to bow. With stations, DeckHalfBeam, SheerHeight, KeelLineDepth
		 * and BottomZ follow them (between stations point by point) and the parameters above are only a stand-in fit
		 * for the water's hull clip and BoatExport. The canoe depth the boat floats at moves the sections down by its
		 * difference from StationDepth (their own keel depth), so a heavier boat sinks the drawn hull.
		 */
		struct FStation
		{
			double X = 0.0, Sheer = 0.0;
			std::vector<double> Y, Z;
		};
		std::vector<FStation> Stations;
		double StationDepth = 0.0;     // the sections' deepest keel point below the DWL (m)
		bool HasStations() const { return Stations.size() >= 2; }

		double DeckHalfBeam(double X) const;
		double SheerHeight(double X) const;
		double KeelLineDepth(double X, double MainDepth) const;
		double BottomZ(double X, double Y, double MainDepth) const; // Y relative to CenterY
		double WaterlineLength() const { return 2.0 * WaterlineHalfLength; }
		/** The station pair around X (I and I + 1, T from I to I + 1), clamped to the ends. */
		void StationAt(double X, int& OutI, double& OutT) const;
		/** The bottom's height at |Y| on the section between stations I and I + 1 (the sheer past the deck edge). */
		double StationBottomZ(int I, double T, double AbsY) const;
	};

	enum class EFoilRole : unsigned char { Keel, Board, Rudder, HullLateral };

	/** A keel, centerboard, daggerboard, rudder, or a slender hull's own lift (no-board beach cats). */
	struct FFoilDef
	{
		FFoilParams Params;
		EFoilRole Role = EFoilRole::Keel;
		int Hull = 0;
		bool bRetractable = false;     // follows the Board control
		// Ventilation by heel, as a fraction of lift kept: 1 below Start, 1 - Depth past End (degrees).
		double VentStartDeg = 60.0, VentEndDeg = 85.0, VentDepth = 0.9;
		// Where the foil's foot touches bottom (body frame x of its bottom chord's leading and trailing edges), when
		// that is not under Params.Center: the J/22's keel Center is a balance knob, 45 cm ahead of the drawn fin.
		// Both zero means the foot sits under Params.Center, 0.8 chord wide.
		double ContactLeadingX = 0.0, ContactTrailingX = 0.0;
		bool HasContactFootprint() const { return ContactLeadingX != ContactTrailingX; }
		double Span() const { return Params.Area / std::max(Params.Chord, 1e-3); }

		/**
		 * A swing keel (docs/c22-11): with bRetractable and this table, Board turns the plate about its pin instead of
		 * sliding a board up. Each point, Board 0 (up) to 1 (down, Params' place), holds the plate's area the water sees
		 * (below the stub and hull), its centre (x at the quarter chord), its lowest point (grounding follows it) and the
		 * whole plate's centroid: SwingMass kg of it (part of BallastMass, whose CG is the keel down) moves with it.
		 */
		struct FSwingPoint { double Board = 1.0, Area = 0.0, X = 0.0, Z = 0.0, TipX = 0.0, TipZ = 0.0, MassX = 0.0, MassZ = 0.0; };
		std::vector<FSwingPoint> Swing;
		double SwingMass = 0.0;
		/**
		 * A kick-up rudder (docs/c22-11): the blade from down (Kick 0, Params' place) to kicked up (1), turned about its
		 * bolt: its area under the water, its centre and its lowest point. Where the bottom comes up under it the blade
		 * kicks up as far as it must instead of grounding the boat, and drops back over KickDownSeconds once clear.
		 */
		struct FKickPoint { double Kick = 0.0, Area = 0.0, X = 0.0, Z = 0.0, TipX = 0.0, TipZ = 0.0; };
		std::vector<FKickPoint> KickUp;
		double KickDownSeconds = 2.0;
		double KickUpAngle = 0.0;      // rad the blade turns about its bolt from Kick 0 to 1 (the table is even in it): for the model's blade

		/** The swing keel's point at this Board and the rudder's at this Kick, interpolated (the end points past them). */
		FSwingPoint SwingAt(double Board) const
		{
			if (Swing.empty()) return FSwingPoint();
			if (Board <= Swing.front().Board) return Swing.front();
			for (size_t I = 1; I < Swing.size(); ++I)
			{
				const FSwingPoint& A = Swing[I - 1];
				const FSwingPoint& B = Swing[I];
				if (Board > B.Board) continue;
				const double U = (Board - A.Board) / std::max(B.Board - A.Board, 1e-9);
				auto L = [U](double P, double Q) { return P + (Q - P) * U; };
				FSwingPoint R;
				R.Board = Board; R.Area = L(A.Area, B.Area); R.X = L(A.X, B.X); R.Z = L(A.Z, B.Z);
				R.TipX = L(A.TipX, B.TipX); R.TipZ = L(A.TipZ, B.TipZ); R.MassX = L(A.MassX, B.MassX); R.MassZ = L(A.MassZ, B.MassZ);
				return R;
			}
			return Swing.back();
		}
		FKickPoint KickAt(double Kick) const
		{
			if (KickUp.empty()) return FKickPoint();
			if (Kick <= KickUp.front().Kick) return KickUp.front();
			for (size_t I = 1; I < KickUp.size(); ++I)
			{
				const FKickPoint& A = KickUp[I - 1];
				const FKickPoint& B = KickUp[I];
				if (Kick > B.Kick) continue;
				const double U = (Kick - A.Kick) / std::max(B.Kick - A.Kick, 1e-9);
				auto L = [U](double P, double Q) { return P + (Q - P) * U; };
				FKickPoint R;
				R.Kick = Kick; R.Area = L(A.Area, B.Area); R.X = L(A.X, B.X); R.Z = L(A.Z, B.Z); R.TipX = L(A.TipX, B.TipX); R.TipZ = L(A.TipZ, B.TipZ);
				return R;
			}
			return KickUp.back();
		}
	};

	/**
	 * docs/moth-physics/: a lifting foil at the foot of a strut (the struts are ordinary FFoilDefs, Board and Rudder). The
	 * main foil's flap follows the wand (bWandFlap); the elevator's angle is the twist grip's (bElevator: Incidence plus
	 * FBoatControls::ElevatorTrim), and it turns with the rudder about the vertical (it sits on the rudder's foot).
	 */
	struct FLiftingFoilDef
	{
		FLiftingFoilParams Params;
		bool bWandFlap = false;
		bool bElevator = false;
		// Ventilation (Breslin and Skalak's surface-piercing tests; the moth sailors' "the foil let go"): once a tip comes
		// within BreachDepth of the surface, air runs down the suction side and the lift falls to VentedLift of itself in
		// VentSeconds; it comes back only once the whole span is ReattachChords chords deep again, over ReattachSeconds.
		double BreachDepth = 0.02, VentedLift = 0.15, VentSeconds = 0.03, ReattachChords = 1.0, ReattachSeconds = 0.25;
	};

	/**
	 * The moth's wand (docs/moth-physics/): a stick hinged at the bow whose tip trails on the water, its angle from the
	 * vertical a = acos(h / Length) for a pivot h above the water under the tip. Through a pushrod and bellcrank down the
	 * strut it sets the main foil's flap: Flap = FlapAtSetDeg + GearingFlapPerWand x (a - SetAngleDeg), so flying high
	 * (the wand upright) lifts the flap and sinking (the wand swept forward) drops it. Gearing and set point are ashore
	 * settings; the ride-height control moves the set point. The wand and linkage follow with a first-order lag.
	 */
	struct FWandDef
	{
		Vec3 Pivot = Vec3(1.84, 0.0, 0.24);
		double Length = 0.93;
		double SetAngleDeg = 19.0;
		double FlapAtSetDeg = 3.0;
		double GearingFlapPerWand = 0.30;
		double RideHeightRangeDeg = 10.0;
		double LagSeconds = 0.04;
		bool Has() const { return Length > 0.0; }
	};

	/** An engine: propeller position (body frame), thrust and the hull it hangs on. */
	struct FEngineDef
	{
		Vec3 Position = Vec3(-3.0, 0.0, -0.5);
		double MaxThrustN = 600.0;     // static bollard thrust ahead
		double ReverseFraction = 0.55; // astern thrust as a fraction
		double PropSpeedKnots = 7.0;   // speed at which the thrust ahead falls to zero (pitch speed)
		double PropDiameter = 0.25;    // m
		double PropWalk = 0.06;        // side force in reverse as a fraction of thrust (right-handed: stern to port)
		// Drag area (Cd x A, m^2) of a propeller and its leg that stay in the water under sail: a fixed propeller locked
		// in gear and its saildrive. 0 for a raised outboard or a folding propeller (every boat but the Lagoon so far).
		double SailingDragCdA = 0.0;
		int Hull = 0;
	};

	/**
	 * docs/lagoon-irons/: a crew's way out of irons for a boat whose sails turn her head to wind faster than her rudders can
	 * answer below a couple of knots (the Lagoon 42: her rig's centre of effort well aft of her keels, 0.47 m^2 rudders on
	 * 15.5 t). FIronsGuard (IronsGuard.h) reads it; off (bEnabled false) for every other boat, which then never changes.
	 */
	struct FIronsGuardConfig
	{
		bool bEnabled = false;
		double StuckKnots = 1.5;      // slower than this ahead (or StuckWindShare of the true wind, if more)...
		double StuckWindShare = 0.25;
		double StuckTwaDeg = 40.0;    // ...inside this of the true wind (or any sternway past AsternKnots) counts as stuck
		double AsternKnots = 0.3;
		double StuckSeconds = 2.0;    // for this long, then the crew act
		double RecoveredTwaDeg = 70.0; // jib backed, main let run, helm over until the wind is this far aft
		double BuildTwaDeg = 80.0;    // then a close reach with the main eased off...
		double BuildMainSheet = 0.6;  // ...at least this far (0 hard in, 1 let run)
		double BuildKnots = 4.0;      // until she makes this for BuildSeconds
		double BuildSeconds = 3.0;
		double HeadUpDegPerSecond = 1.5; // then she comes up to the course this fast, the main trimmed as she goes
		double GiveUpSeconds = 90.0;  // a phase that runs this long starts again from the stuck check
	};

	/** Physical particulars and model tuning for one boat. FBoatConfig::Make builds each boat in the fleet. */
	struct SAILINGPHYSICS_API FBoatConfig
	{
		EBoatType Type = EBoatType::J22;
		const char* Name = "J/22";
		bool bMultihull = false;

		// Mass budget (body frame: origin at the design waterline, midships of the waterline; X fwd, Y stbd, Z up).
		double HullRigMass = 494.0;  Vec3 HullRigCG = Vec3(-0.15, 0.0, 0.35);
		double BallastMass = 318.0;  Vec3 BallastCG = Vec3(0.10, 0.0, -0.65); // centroid of a cast-lead fin
		// The fixed appendages' own buoyancy (a big fin and bulb, fixed rudders), m^3 and their centroid: always under
		// water upright, so the canoe body floats the rest. 0 = folded into the ballast's weight (the small boats: the
		// J/22's fin displaces 40 litres).
		double AppendageVolume = 0.0; Vec3 AppendageCentre;
		double CrewMass = 240.0;     Vec3 CrewCG = Vec3(-1.20, 0.0, 0.55); // three crew, sitting on centerline
		int CrewCount = 3;
		double CrewSitOut = 0.30;    // m from centerline sitting on the windward side
		double CrewHikeOut = 0.65;   // extra m at full hike (torso over the lifelines) or out on the trapeze
		double CrewMoveSpeed = 1.6;  // m/s moving across the boat
		double CrewAftRange = 0.0;   // m the crew can slide aft of CrewCG (dinghies: to the back of the cockpit, keeping the bow up planing)
		bool bTrapeze = false;
		double RightingLever = 0.0;  // m below the hull the righting crew stands (board tip, or leaning on the righting line); 0 = cannot be righted

		Vec3 RadiiOfGyration = Vec3(0.95, 1.75, 1.65); // roll, pitch, yaw (m)
		Vec3 AddedMassRatio = Vec3(0.05, 0.75, 1.0);    // surge, sway, heave as a fraction of mass
		Vec3 AddedInertiaRatio = Vec3(0.35, 0.8, 0.6);  // roll, pitch, yaw

		// Hulls (one for a monohull, two for a catamaran, three for a trimaran: main hull first).
		std::vector<FHullShape> Hulls;
		double LengthOverall = 6.86, WaterlineLength = 5.79, Beam = 2.44, WaterlineBeam = 2.0;
		double Bowsprit = 0.0; // of LengthOverall, ahead of the hulls (a fixed sprit)
		double Draft = 1.16;              // m, deepest point with the board down (grounding probes stop here)
		double WettedAreaCoef = 2.75;     // wetted area = coef x sqrt(volume x LWL), per hull (6.8 m^2 for the J/22 at rest)
		double FormFactor = 1.10;         // (1 + k) on ITTC-57 friction
		// Residuary (wave-making) resistance per unit displacement weight against each hull's Froude number.
		std::vector<std::pair<double, double>> Residuary;
		// Heeled, friction grows by (1 + HeelFrictionCoef sin heel) and wave-making by (1 + HeelResiduaryCoef sin^2 heel): the
		// fleet's 0.4 and 2.0 (calibrated with the J/22's polar). A boat whose own lines say otherwise sets its own (Bluebonnet).
		double HeelFrictionCoef = 0.4, HeelResiduaryCoef = 2.0;
		double HeaveDamping = 900.0;      // N s/m^3 per m^2 of submerged column (radiation damping stand-in)
		// docs/speed-damping/: with way on, water streams under her bottom, and a column moving up or down at w through
		// it meets it at an angle w / speed: the bottom works like a wide, short wing and its lift pushes back. So her heave
		// and pitch damping grow with her speed through the water: HeaveDampingSpeedCoef x rho x speed (N s/m^3 per m^2)
		// on top of HeaveDamping, against the water's heave and pitch along her (BoatModel.cpp says why). 1.0 means a lift
		// slope of 2 per radian, more than the bottom's lift alone (slender-wing theory gives the J/22's about 0.6): it also
		// stands in for the growth of her wave-making damping with speed. Without it she overshot the tilt of every short
		// wave sailing upwind (the J/22 1.65 times in the Gulf, Bluebonnet 2.1 times). It grows to her hull speed (Froude
		// 0.4) and fades out by Froude 0.55, where surfing takes over. The planing dinghies (their PlaningLift is the
		// bottom's lift), the foiler (her hull flies) and the Hobie 16 (slim hulls) set 0.
		double HeaveDampingSpeedCoef = 1.0;
		double YawDampingLinear = 400.0;  // N m s, low-speed yaw damping
		double HullLateralCd = 1.0;
		double HullLateralArea = 0.55;    // m^2 at each of two stations (shared among the hulls by displacement)
		double MunkAddedMass = 250.0;     // A22 - A11 of the canoe body (kg)
		// Heeled, the immersed hull is lopsided (the lee bow digs in, the windward quarter lifts) and the boat wants to turn
		// to windward: the yaw moment is HeelYawCoef x 1/2 rho V^2 x LWL^2 x canoe depth x sin(heel). With the drive pulled
		// out to leeward by the heeled rig, it is why a keelboat's weather helm grows as she heels (Keuning & Sonnenberg).
		double HeelYawCoef = 0.0;
		FIronsGuardConfig IronsGuard; // docs/lagoon-irons/: the Lagoon 42 only
		double ExtraRollDamping = 0.0;    // N m s; the easy difficulty adds some
		// Easy mode's righting assist (EasyAssists.h; 0 = none): from HeelCapSoftDeg short of HeelCapDeg it adds a righting
		// moment growing with the square of the heel, HeelCapLeverM times the boat's weight at the cap.
		double HeelCapDeg = 0.0;
		double HeelCapSoftDeg = 6.0;
		double HeelCapLeverM = 0.0;
		// Added resistance in waves (docs/wave-physics/): AddedResistanceCoef x R(lambda/LWL) x rho g 2 m0 B^2 / LWL summed
		// over the sea's bands (ORC VPP 2023 eq. 6.61's 2 x the spectral integral), largest heading into the waves
		// ((1 + cos)^2 / 4 of the angle off the wave direction), growing with the Froude number up to 0.265 x the speed cap.
		// R = r^4 / (0.25 + r^4) with r = wavelength / LWL up to her peak (short chop barely pitches her), then Jinkine &
		// Ferdinande's long-wave fall (she rides waves much longer than her). The J/22's 2.6 is calibrated so she matches
		// ORC's polar in the lake's chop; boats the lake's chop does not load (the maxi) or that ORC scales differently
		// (the Catalina 30) take ORC's length scaling against her (Fleet.cpp). Heave and pitch come from the hydrostatics.
		double AddedResistanceCoef = 2.6;
		// Froude number (in units of 0.265, the J/22's 4 kn) at which the added resistance stops growing: a keelboat's
		// pitching saturates there; a light catamaran keeps slamming harder into the chop the faster it goes.
		double AddedResistanceSpeedCap = 1.0;
		// The waves' slope push on the hull (Froude-Krylov surge and sway, the surf down a face): 1 is the physics, 0
		// leaves the buoyancy vertical as it was before docs/wave-physics/ (for comparisons only).
		double WaveSlopeForceScale = 1.0;
		// docs/surfing/: the waves' orbital velocity as a flow past the hull, keels and rudders (1 is the physics, 0 the
		// still water they met before, for comparisons). Never in the calibration sea (FWaveParams::bCalibrationSea).
		double WaveOrbitalFlowScale = 1.0;
		// docs/foil-inertia/: the waves' inertia on the keels and rudders (Morison's inertia term on the water's own
		// acceleration; 1 is the physics, 0 leaves it out for comparisons). Never in the calibration sea, as the flow.
		double WaveFoilInertiaScale = 1.0;
		// docs/foil-lag/: the foils' lift lags a change in their angle of attack (Wagner's indicial lift, R. T. Jones's
		// fit): 1 is the physics, 0 the quasi-steady foil (for comparisons). In waves only, as the orbital flow.
		double FoilLiftLagScale = 1.0;

		// Foils: keels, boards and rudders. Rudders are linked to one tiller (or wheel).
		std::vector<FFoilDef> Foils;
		double KeelDownwashFactor = 1.0;  // fraction of the keel's downwash angle that reaches the rudder
		double MaxRudderAngleDeg = 30.0;
		double RudderStockToCP = 0.09;    // m, center of pressure behind the stock (unbalanced transom rudder)
		double TillerLength = 1.0;        // m
		double HelmStiffness = 600.0;     // N m/rad, how firmly the helm holds the tiller; lower = more helm feel
		double RudderResponseTime = 0.10; // s
		// Wheel steering: the helm turns the rudder from amidships to hard over in this long, wheel turned flat out (the
		// crew-station wheel reads it: CrewStation.h). 0 = a tiller (the station's own default stands in).
		double WheelHardOverSeconds = 0.0;

		// Sails. A sail with NumStrips = 0 is absent (una and lateen rigs have no jib).
		FSailGeometry Main;
		FSailGeometry Jib;
		FSailGeometry Spinnaker;
		bool bAsymmetricSpinnaker = false; // gennaker or screacher tacked to the bow or a sprit (no pole)
		// A ship's staysails between her masts (the frigate): fore-and-aft sails trimmed with the jib sheet between these
		// angles, on their own side (NumStrips 0 = none).
		FSailGeometry Staysail;
		double StaysailMinAngleDeg = 10.0, StaysailMaxAngleDeg = 60.0;
		// A square rig (SquareRig.h): yards, square sails and how the crew handle them. Empty for every fore-and-aft boat.
		FSquareRig Square;
		double MastX = 1.0;
		double MastheadZ = 9.25;
		double MastDiameter = 0.10;       // m; a sealed mast floats a little when the boat is on its side
		double SparFloatLiters = 0.0; // sealed spars (yard, boom, mast plugs, mast float) that float a capsized rig: holds a dinghy on her side
		double BoomZ = 1.45;              // m, gooseneck height
		// How far the boom can go out: on a stayed rig, until its side meets the aftmost shroud leg at boom height (from
		// the gooseneck, MainLuffX at BoomZ; docs/boom-stop/). The J/22's: her upper shroud from its chainplate (0.48 m
		// forward, 1.086 m out, J22H_sockets.json) to the spreader tip passes 1.02 m from the gooseneck at boom height, at
		// 80 deg from aft less the boom's 4 cm half-width. (85 had the boom, and the eased main with it, through it.)
		double MainMaxEaseDeg = 80.0;
		double TravelerRangeDeg = 8.0;    // boom angle the traveler moves either side of the centerline
		double JibMinAngleDeg = 8.0, JibMaxAngleDeg = 80.0;
		double RigWindageCdA = 0.8;       // m^2 (mast, rigging)
		double HullWindageCdA = 0.8;      // m^2 (topsides, crew)
		// Reefing: luff length left at each reef, as a fraction of the full main.
		std::vector<double> ReefLuffFraction;
		// Main build recipe, kept so reefs can rebuild it: foot and head heights, chords, roach, luff X.
		double MainFootZ = 1.45, MainHeadZ = 9.05, MainFootChord = 2.97, MainHeadChord = 0.45, MainRoach = 0.12, MainLuffX = 0.95, MainLuffXHead = 0.95, MainArea = 11.5;
		// The headsail change that goes with each reef (a big boat's J1 -> J3 -> J4), as a fraction of the full jib's area
		// (BuildMain rebuilds the jib too: luff and foot each by the square root). Empty = the jib stays (the small boats
		// reef the main only). The full jib's recipe is kept here by the boats that use it.
		std::vector<double> ReefJibFraction;
		double JibFootZ = 0.0, JibHeadZ = 0.0, JibFootChord = 0.0, JibHeadChord = 0.0, JibLuffX = 0.0, JibLuffXHead = 0.0, JibArea = 0.0;

		std::vector<FEngineDef> Engines;

		// Hydrofoils (docs/moth-physics/): empty for every boat but the moth.
		std::vector<FLiftingFoilDef> LiftingFoils;
		FWandDef Wand = FWandDef{ Vec3(), 0.0 };
		double ElevatorTrimRangeDeg = 3.0;
		bool HasLiftingFoils() const { return !LiftingFoils.empty(); }
		// A foiler's sailor flies her heeled to windward (the rig's lift partly holds her up, the foil's lift leans to
		// windward against the sail's side force): the heel the hiking crew aim for once she flies, degrees to windward.
		double FoilingWindwardHeelDeg = 0.0;

		// How a good crew sails this boat: the heel they depower at, and how far they will ease the main to do it.
		double TrimHeelLimitDeg = 22.0;
		double TrimReachHeelLimitDeg = 0.0; // the heel limit reaching (TWA 80 to 110 deg and on); 0 = TrimHeelLimitDeg
		double TrimMaxEaseDeg = 25.0;
		// A big yacht's slow roll swings the apparent wind high on her rig as much as the wind itself, and a trimmer who chased
		// each swing (or eased on the heel's rate a moment ahead) fed the roll: Bluebonnet rolled 1 to 30 deg every 10 s in
		// 16 kn upwind. Her crew trim to the wind, not her roll: they see the sails over half her roll period and read the
		// heel a quarter of one ahead. Her free roll period in seconds (sails down, calm water); 0 = as every other boat.
		double TrimRollSeconds = 0.0;
		// A dinghy sailor holds the sheet in the hand and sails the boat flat (0 = a keelboat crew on winches and cleats):
		// boom degrees dumped at once per degree of heel past the limit (and of the roll toward it), and the sheet's travel
		// per second when dumping.
		double DinghyEasePerHeelDeg = 0.0;
		double DinghySheetRate = 0.0;

		FBoatConfig();
		static FBoatConfig J22() { return FBoatConfig(); }
		static FBoatConfig Make(EBoatType Type);

		/** Rebuilds the main for a number of reefs (0 = full). */
		void BuildMain(int Reefs);
		bool HasJib() const { return Jib.NumStrips > 0; }
		bool HasSpinnaker() const { return Spinnaker.NumStrips > 0; }
		bool HasStaysail() const { return Staysail.NumStrips > 0; }
		bool HasSquareRig() const { return Square.Has(); }
		bool HasBoard() const;
	};

	/** Builds a sail as strips between two heights, with chords tapering foot to head and a roach, to an exact area. */
	SAILINGPHYSICS_API void BuildSail(FSailGeometry& Sail, int NumStrips, double ZFoot, double ZHead, double FootChord, double HeadChord,
		double RoachFraction, double LuffXFoot, double LuffXHead, double TargetArea);

	/**
	 * Something the boat can hit: a dock edge, piling or bridge deck, as a capsule around a horizontal segment
	 * between Bottom and Top heights (m). Docks reach down into the water; a bridge deck spans from its clearance
	 * upward, so the hull passes under but a tall mast does not.
	 */
	struct FObstacleSegment
	{
		double AX = 0, AY = 0, BX = 0, BY = 0;
		double Radius = 0.3;
		double Bottom = -1.0, Top = 0.5;
		double VX = 0.0, VY = 0.0;   // velocity of a moving obstacle (another vessel's hull), m/s
	};

	/** A dock line from a cleat on the boat (body frame) to a point ashore (world), slack below its length. */
	struct FMooringLine
	{
		Vec3 BodyPoint;
		Vec3 Anchor;
		double Length = 1.0;
	};

	struct FBoatState
	{
		Vec3 Position;          // world position of the center of gravity (m)
		Vec3 Velocity;          // world velocity of the center of gravity (m/s)
		Quat Orientation;       // body to world
		Vec3 AngularVelocity;   // body frame (rad/s): roll, pitch, yaw rates
		double RudderAngle = 0.0;   // rad, positive turns the bow to starboard
		double BoomAngle = 0.0;     // rad, positive = boom on the starboard side
		double JibAngle = 0.0;      // rad, positive = jib clew on the starboard side
		int MainSide = 1, JibSide = 1;
		int BackedJibSide = 0;      // side the jib is held aback on (fixed by its sheet), 0 = not backed
		double CrewOffset = 0.0;    // m, crew position from centerline (+ = starboard)
		double CrewOffsetZ = 0.0;   // m, crew height change (standing on the board to right a capsized boat)
		double CrewOffsetX = 0.0;   // m, crew moved fore (+) or aft (-) of their usual place
		double SpinAngle = 0.0;     // rad, spinnaker chord angle, positive = starboard
		int SpinSide = 1;
		int Reef = 0;               // reefs in the main as currently built
		// The square rig (SquareRig.h): each yard's angle (rad, + = starboard yardarm forward) and how much of each sail is
		// out (0 furled or clewed up, 1 drawing), moving at the crew's pace toward the controls.
		double YardAngle[kMaxSquareSails] = {};
		double SquareOut[kMaxSquareSails] = {};
		double StaysailAngle = 0.0; // rad, + = clew to starboard
		int StaysailSide = 1;
		double MainOut = 1.0, JibOut = 1.0, StaysailOut = 1.0; // fore-and-aft sails: share set (they come down when handed)
		double EngineThrust[4] = { 0, 0, 0, 0 }; // N, each engine, lagging the throttle
		double CapsizedTime = 0.0;  // s spent past the capsize tilt (FBoatModel::CapsizeTilt)
		int WindwardSide = 1;       // +1 = wind from starboard (starboard tack), -1 = from port
		double Time = 0.0;
	};

	/** Derived quantities for the HUD, the tests and the visuals. Angles in radians unless noted. */
	struct FBoatTelemetry
	{
		double BoatSpeed = 0.0;       // m/s over ground (flat water, no current: same as through water)
		double ForwardSpeed = 0.0;    // m/s along the bow
		double Heading = 0.0;
		double Heel = 0.0;            // positive = heeled to port
		double Pitch = 0.0;
		double Leeway = 0.0;          // angle between heading and track
		double TrueWindSpeed = 0.0;   // m/s at 10 m
		double TrueWindAngle = 0.0;   // + = wind from starboard
		double ApparentWindSpeed = 0.0; // m/s at the masthead
		double ApparentWindAngle = 0.0; // + = wind from starboard
		double VMG = 0.0;             // m/s toward the true wind (negative running)
		double HelmForce = 0.0;       // N at the tiller end; positive = weather helm
		double RudderAngle = 0.0;
		double DriveForce = 0.0;      // N, sail force along the bow
		double HeelingForce = 0.0;    // N, sail force across the boat
		bool bInIrons = false;
		bool bAground = false;        // keel, rudder or hull touching the bottom
		bool bCollision = false;      // touching a dock, bridge or another vessel this step
		bool bVesselContact = false;  // touching another vessel this step
		double DepthUnderKeel = 100.0; // m of water below the keel tip
		double RudderKick = 0.0;      // a kick-up rudder's blade: 0 down, 1 kicked up (FFoilDef::KickUp)
		double SpeedThroughWater = 0.0; // m/s, forward speed relative to the water (the log); BoatSpeed is over ground
		double CourseOverGround = 0.0;  // rad, direction of travel over the ground
		bool bCapsized = false;       // lying on its side (or worse) for more than two seconds
		bool bPlaning = false;        // dinghies and beach cats: up on the plane
		bool bFlyingHull = false;     // multihulls: the windward hull (or ama) is clear of the water
		// A foiler (docs/moth-physics/): flying (hull clear of the water), the hull bottom's height over the water under the
		// main foil (m, - = immersed), the flap and the elevator's angle (deg), the wand's angle from vertical (deg), the
		// lifting foils' lift (N, along body Z) and whether either foil has ventilated.
		bool bFoiling = false;
		double RideHeight = 0.0;
		double FlapDeg = 0.0, ElevatorDeg = 0.0, WandDeg = 0.0;
		double MainFoilLift = 0.0, ElevatorLift = 0.0;
		double MainFoilDepth = 0.0;   // m of water over the main foil's centre
		bool bVentilated = false;
		double Froude = 0.0;          // boat speed / sqrt(g LWL)
		// Wave physics (docs/wave-physics/): the hulls' calm-water resistance (friction and residuary), their added
		// resistance in the waves, both N against her motion, and the waves' slope push along the bow (N, positive
		// forward: the surf down a face; it averages out over a wave she does not ride).
		double CalmResistance = 0.0;
		double WaveResistance = 0.0;
		double WaveSlopeSurge = 0.0;
		double WaveFoilSurge = 0.0;  // N along the bow: the waves' inertia on the foils and bulb (docs/foil-inertia/)
		double RudderImmersion = 1.0; // the most immersed rudder's wet share of its span, 0 (clear) to 1 (docs/ilca-tiller/: a
		                              // cat flying a hull steers on the rudder still in)
		bool IsStarboardTack() const { return TrueWindAngle > 0.0; }

		FSailStripState MainStrips[kMaxSailStrips];
		FSailStripState JibStrips[kMaxSailStrips];
		FSailStripState SpinStrips[kMaxSailStrips];
		int NumMainStrips = 0, NumJibStrips = 0, NumSpinStrips = 0;
		// A square rig: one state per square sail (its centre; Force zero when furled) and the staysails' strips.
		FSailStripState SquareStrips[kMaxSquareSails];
		int NumSquareSails = 0;
		FSailStripState StaysailStrips[kMaxSailStrips];
		int NumStaysailStrips = 0;
		Vec3 MastheadWindBody;        // apparent wind at the masthead, body frame (air velocity)
		// Crew C1: what the crew feel. The centre of gravity's acceleration (at rest afloat it reads zero) and the
		// angular acceleration, both body frame, each a 25 ms mean so one contact step does not spike them; the turn
		// rate is FBoatState::AngularVelocity.
		Vec3 AccelBody;               // m/s^2
		Vec3 AngularAccelBody;        // rad/s^2
	};

	/**
	 * Force-based 6-DOF sailboat: hydrostatics from hull columns against the water surface (one or more hulls),
	 * ITTC-57 friction and Froude-number wave resistance per hull, keels, boards and rudders as finite wings, main,
	 * jib and spinnaker as strips with lift/drag against angle of attack, engines, and crew weight that hikes,
	 * trapezes or rights a capsized boat. Leeway, weather helm, heel, stall, luffing, flying a hull and capsize
	 * come out of the forces. Deterministic: the same controls and wind give the same result.
	 */
	class SAILINGPHYSICS_API FBoatModel
	{
	public:
		explicit FBoatModel(const FBoatConfig& InConfig = FBoatConfig::J22());

		/** Puts the boat on the water at a world XY with a heading (rad) and forward speed (m/s), floating level. */
		void Reset(double X, double Y, double Heading, double Speed = 0.0);

		/** A foiler (docs/moth-physics/) put on the water already flying: reset, then raised to the height her wand holds at
		 *  its set point (as a VPP starts her). Any other boat is reset as Reset does. */
		void ResetFlying(double X, double Y, double Heading, double Speed);

		/** One fixed physics step. Waves are optional (flat water when null). */
		void Step(double Dt, const FBoatControls& Controls, const FWindField& Wind, const FWaveField* Waves = nullptr);

		const FBoatState& GetState() const { return State; }
		FBoatState& GetMutableState() { return State; }
		const FBoatTelemetry& GetTelemetry() const { return Telemetry; }
		/** Replays draw a recorded boat by setting her telemetry (sail shapes) directly. */
		FBoatTelemetry& GetMutableTelemetry() { return Telemetry; }
		const FBoatConfig& GetConfig() const { return Config; }
		FBoatConfig& GetMutableConfig() { return Config; }

		/** World position of the body origin (design waterline, midships). */
		Vec3 OriginPosition() const { return State.Position - State.Orientation.Rotate(CenterOfGravity); }
		Vec3 BodyToWorld(const Vec3& BodyPoint) const { return OriginPosition() + State.Orientation.Rotate(BodyPoint); }

		double TotalMass() const { return Mass; }
		const Vec3& GetCenterOfGravity() const { return CenterOfGravity; }
		double HullDepth() const { return CanoeDepth; }
		/** Grounding probes (body frame): foil feet and the hulls' keel lines. */
		const std::vector<Vec3>& GetBottomPoints() const { return BottomPoints; }
		/** The design (upright, at rest) displaced volume of the canoe bodies (m^3) and its centroid, the centre of
		 *  buoyancy, in the body frame. The visual models are checked against these (SailingSim.Visual.J22Mesh). */
		double DesignDisplacedVolume() const { return DesignVolume; }
		Vec3 DesignBuoyancyCentre() const;

		/** Lake bed for grounding (optional), docks and bridges for collisions (optional). */
		void SetTerrain(const FLakeTerrain* InTerrain) { Terrain = InTerrain; }
		/** Obstacles are indexed on a grid when set, so a bay full of piers and jetties costs no more than a lake. */
		void SetObstacles(const std::vector<FObstacleSegment>* InObstacles);
		/** Other vessels' hulls near this one (a few segments each, replaced every frame; checked without the grid). */
		void SetMovingObstacles(const std::vector<FObstacleSegment>& InMoving) { MovingObstacles = InMoving; }
		/** The water's own motion (tidal current, m/s, world XY) around the boat: the hull and foils feel water relative to it. */
		void SetWaterCurrent(const Vec3& Current) { WaterCurrent = Vec3(Current.X, Current.Y, 0.0); }
		const Vec3& GetWaterCurrent() const { return WaterCurrent; }
		std::vector<FMooringLine>& GetMooringLines() { return Mooring; }
		const std::vector<FMooringLine>& GetMooringLines() const { return Mooring; }

		/** Water surface height at a world XY at the boat's current time (the wave field of the last Step). */
		double WaterHeightAt(double X, double Y) const { return CurrentWaves ? CurrentWaves->Height(X, Y, State.Time) : 0.0; }
		/** The wave field of the last Step (null on flat water). */
		const FWaveField* GetWaves() const { return CurrentWaves; }

		/** Hydrostatic righting moment (N m) at a fixed heel, boat level in pitch and floating at its waterline. For tests. */
		double RightingMomentAt(double HeelRad) const;
		/** Tilt past which she counts as capsized once held there two seconds (rad): 70 deg for dinghies and multihulls; a
		 *  ballasted monohull only past her own angle of vanishing stability (a knockdown is not a capsize). */
		double CapsizeTilt() const { return CapsizeTiltRad; }

		/** Cleats for dock lines (body frame): bow, both quarters and both midship springs. */
		std::vector<Vec3> CleatPoints() const;

	private:
		struct FColumn { double X, Y, ZBottom, ZTop, Area; int Hull; };
		/** W3: the sea's bands where she is (FWaveField::BandsAt), refilled each step when the field has a sea map. */
		std::vector<FWaveBand> LocalSeaBands;

		void BuildHull();
		double SubmergedVolumeUpright(double Depth) const;
		void ComputeSails(double Dt, const FBoatControls& Controls, const FWindField& Wind, Vec3& InOutForceBody, Vec3& InOutTorqueBody);
		/** The square rig's yards and sails (SquareRig.h), Apparent(body point) giving the air's velocity there (body frame). */
		template <typename FApparent>
		void ComputeSquareSails(double Dt, const FBoatControls& Controls, const FApparent& Apparent, Vec3& InOutForceBody, Vec3& InOutTorqueBody);
		Vec3 PointVelocityWorld(const Vec3& BodyPoint) const;
		/** Velocity of a body point relative to the water (over ground minus the current and the waves' orbital flow). */
		Vec3 PointVelocityThroughWater(const Vec3& BodyPoint) const { return PointVelocityWorld(BodyPoint) - WaterCurrent - OrbitalFlowAt(BodyPoint); }
		/**
		 * docs/surfing/: the waves' orbital velocity (world XY) at a body point, from this step's samples at her bow and stern
		 * ends at two depths (her canoe body's middle and her deepest foil's), linear along her length and in depth.
		 */
		void SampleOrbitalFlow(const FWaveField* Waves);
		Vec3 OrbitalFlowAt(const Vec3& BodyPoint) const;
		/** The flow's acceleration (world XY, m/s^2) at a body point, from the same samples. */
		Vec3 OrbitalAccelerationAt(const Vec3& BodyPoint) const;
		double ResistanceCoefficient(double Froude) const;
		void BuildContactPoints();

		FBoatConfig Config;
		FBoatState State;
		FBoatTelemetry Telemetry;
		std::vector<FColumn> Columns;
		double Mass = 0.0;
		Vec3 CenterOfGravity;
		Vec3 Inertia, EffectiveInertia, EffectiveMass;
		double CanoeDepth = 0.25;
		double CapsizeTiltRad = 70.0 * kDegToRad;
		std::vector<double> DesignHullVolume; // m^3 each hull displaces floating upright at rest
		double DesignVolume = 0.0;
		std::vector<Vec3> BottomPoints, OutlinePoints; // grounding and collision probes (body frame)
		std::vector<int> BottomPointFoil; // per bottom point: 2 x its foil's index (+1 its trailing point), -1 a hull's
		double RudderKick = 0.0;          // a kick-up rudder's blade, 0 down to 1 up (FFoilDef::KickUp)
		/** The deck edge between neighbouring outline points, with its outward normal (body frame, horizontal): a pier end
		 *  or a pile that comes in between two points meets the side here (OutlinePoints alone are up to 2 m apart). */
		struct FOutlineEdge { int A = 0, B = 0; Vec3 Out; double HalfA = 0.0, HalfB = 0.0; }; // Half: each end's distance off the hull's centreline
		std::vector<FOutlineEdge> OutlineEdges;
		std::vector<Vec3> MastPoints;                  // along the spar, 2 m to the masthead: bridge decks (body frame)
		std::vector<int> MastSegments;                 // scratch: the decks near the spar this step
		double MainMeanLift = 0.0;
		std::vector<double> ColumnMeanVolume; // each column's immersion below her mean waterplane, averaged (the slope push, m^3)
		struct FColumnWater { Vec3 Low; double Water, VZ, SlopeX, SlopeY; bool bNear; };
		std::vector<FColumnWater> ColumnWater; // this step's water at each column (scratch)
		bool bColumnMeanFresh = true;         // after a reset: start the averages at the immersion she has
		const FWaveField* CurrentWaves = nullptr;
		const FLakeTerrain* Terrain = nullptr;
		const std::vector<FObstacleSegment>* Obstacles = nullptr;
		std::vector<FObstacleSegment> MovingObstacles;
		// Obstacle grid: cells of ObstacleCell meters, each listing the segments (with their radius) that reach into it.
		double ObstacleCell = 32.0, ObstacleX0 = 0.0, ObstacleY0 = 0.0;
		int ObstacleRows = 0, ObstacleCols = 0;
		std::vector<std::vector<int>> ObstacleBuckets;
		Vec3 WaterCurrent;
		bool bOrbitalFlow = false;
		double OrbitalX[2] = {}, OrbitalDepth[2] = {}; // body x of the stations (aft, fore) and the sample depths (m)
		Vec3 OrbitalFlow[2][2];                        // [station][depth], world XY
		Vec3 OrbitalAccel[2][2];                       // the same samples' acceleration
		std::vector<double> FoilLag;                   // docs/foil-lag/: each foil's two lag states (rad), NaN until set
		// docs/moth-physics/: the lifting foils' lift kept by ventilation (1 attached) and the flap the linkage has reached.
		std::vector<double> LiftingVent;
		double FlapAngle = 0.0;
		void ComputeLiftingFoils(double Dt, const FBoatControls& Controls, const FWaveField* Waves, Vec3& InOutForceBody, Vec3& InOutTorqueBody);
		std::vector<FMooringLine> Mooring;
	};
}

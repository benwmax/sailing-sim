#pragma once

#include "SailingPhysicsApi.h"
#include "BoatModel.h"

#include <functional>
#include <vector>

namespace Sailing
{
	/**
	 * The bow crash kit (docs/bow-crash/): where a hull sailing into the waves meets them. A contact strip on every hull
	 * (8 stations along the forward part, 4 along each side aft of them), each followed from frame to frame against the sea:
	 *  - an Entry when a forward station that was dry (its bottom on the centreline above the sea, now or within the last
	 *    MinDrySeconds) goes under faster than EntrySpeed: the forefoot falling onto a wave. As she buries, the stations
	 *    enter one after another from the stem aft, so the splash runs aft along the bow by itself;
	 *  - an Entry too when the sea climbs a forward station's side faster than PlungeSpeed while she is making way: her bow
 *    plunging into a crest (a keelboat's forefoot may never leave the water in a long swell);
 *  - a Slap where the sea climbs a side faster than SlapSpeed while she is making way: a crest hitting her beam.
	 * Each contact is reported at both skin points of a station (where her side meets the sea), with the side's outward
	 * direction, so the spray is thrown as wings along the flare. Strength = closing speed x the half-beam at the sea (the
	 * water pushed aside per second, per metre of depth). SlamPulse per hull is what the bow's curl jumps with.
	 * Visual only: the physics never reads it. Plain C++ (no Unreal), for the tests and the standalone checks.
	 */
	enum class EBowCrashKind : unsigned char { Entry, Slap };

	struct FBowCrashStation
	{
		int Hull = 0;
		double X = 0.0;          // body frame (m)
		bool bFore = true;       // one of the forward stations (Entry and Slap); else a side station (Slap only)
		int Index = 0;           // 0 = the stem's, counting aft along the hull's forward stations or along her side
	};

	struct FBowCrashEvent
	{
		EBowCrashKind Kind = EBowCrashKind::Entry;
		int Hull = 0;
		int Station = 0;         // in Stations() order
		bool bFore = true;
		int Index = 0;           // the station's FBowCrashStation::Index (0 = the stem's)
		double Side = 1.0;       // +1 starboard, -1 port
		Vec3 At;                 // world (map frame): the skin point where her side meets the sea (m)
		Vec3 Outward;            // world, horizontal unit: away from her side
		Vec3 Forward;            // world, horizontal unit: her heading
		Vec3 Velocity;           // the station's world velocity (m/s)
		double Closing = 0.0;    // the sea's vertical speed against the station's (m/s, + = burying)
		double HalfBeam = 0.0;   // m, the half-beam at the sea there
		double Strength = 0.0;   // Closing x HalfBeam (m^2/s)
		Vec3 Body;               // the skin point in her body frame (m): a delayed plunge leaves from it as she moves on
		double DrySeconds = 0.0; // an Entry at the stem's forward stations: how long the station had been out of the water (s)
	};

	/** A blow on the wake grid for one event: radius (m), push down (m/s), foam (0..1). */
	struct FBowCrashKick
	{
		double Radius = 0.4, Down = 0.0, Foam = 0.0;
	};

	/** At most this many blows a boat a frame (the capsize work's lesson: more piled the grid to its clamp as a white wall). */
	constexpr int kBowCrashKicksPerBoat = 16;
	/** A blow pushes down 0.35 m/s at most (capsize water's cap). */
	constexpr double kBowCrashMaxDown = 0.35;
	/** The drops a boat may throw in one frame (80 a frame at the High pool's size, as the one-point slam's). */
	constexpr double kBowCrashDropsPerFrame = 80.0;
	/** The share of the spray pool the bow crash may hold at once (the gale's crests and a capsize keep the rest). */
	constexpr double kBowCrashPoolShare = 0.45;

	/** The blow an event leaves on the water. Scale is the hull's size (the curl's: max half-beam / 1.2 m, 0.5..1.5). */
	SAILINGPHYSICS_API FBowCrashKick BowCrashKickFor(const FBowCrashEvent& E, double Scale);
	/** How many drops an event throws: in proportion to its strength and her speed, Dense = pool / 1200 (Ultra 2.5). */
	SAILINGPHYSICS_API int BowCrashDropCount(const FBowCrashEvent& E, double Dense, double BoatSpeed);

	class SAILINGPHYSICS_API FBowCrash
	{
	public:
		struct FParams
		{
			double EntrySpeed = 0.45;     // m/s: a forward station going under slower makes no Entry
			double SlapSpeed = 0.8;       // m/s: the sea climbing a side slower makes no Slap
			// m/s: a crest climbing a forward station's side this fast is an Entry (a plunge into a crest), dry or not. Without
			// it a keelboat in a long swell, whose forefoot never leaves the water, threw only side slaps (PC stills, Dec 4).
			double PlungeSpeed = 0.6;
			double SlapBoatSpeed = 1.0;   // m/s: slaps only while she makes way (a boat lying moored rocks, it doesn't slam)
			double MinDrySeconds = 0.25;  // s: a station counts as dry this long after its bottom went under
			double RestSeconds = 0.25;    // s: a station's side makes one contact at most this often
			double PulseSpeed = 1.2;      // m/s of closing that jumps the curl fully (SlamPulse 1)
			double PulseSeconds = 0.35;   // s: the pulse's decay
			double ActiveTiltDeg = 50.0;  // past this she is capsizing: the strip stops (capsize water takes over)
		};

		/** The stations for a boat: 8 along each hull's forward part (0.92 to 0.45 of BowX), 4 along her sides aft of it. */
		static std::vector<FBowCrashStation> StationsFor(const FBoatConfig& Config);

		/**
		 * Where a station's side meets the sea (the same solve as the bow's curl, UpdateBowWave): the side is first taken as
		 * a wall at the deck's half-beam (along it the world height is linear in body z, so one step solves for the sea),
		 * then in to the skin at that height by bisection on FHullShape::BottomZ. Returns false where the sea is below her
		 * bottom there (dry) or over her sheer (green water). OutBody is the skin point in the body frame, OutHalfBeam its
		 * distance from the hull's centreline.
		 */
		static bool SkinAtSea(const FHullShape& Hull, double X, double Side, double CanoeDepth, const Vec3& Origin, const Quat& Orientation,
			const std::function<double(double, double)>& SeaHeight, Vec3& OutBody, double& OutHalfBeam);

		void Configure(const FBoatConfig& Config, double CanoeDepth);
		bool IsConfigured() const { return !StationList.empty(); }
		/** The boat type and hull count it was configured for (a boat swap configures again). */
		bool IsConfiguredFor(const FBoatConfig& Config) const { return IsConfigured() && Type == Config.Type && Hulls.size() == Config.Hulls.size(); }

		/**
		 * One frame. Origin and Orientation place the body frame in the map frame (FBoatModel::OriginPosition and the state's
		 * orientation); Sea(x, y, height, vertical speed) samples the waves at a map point. Events() then holds this frame's
		 * contacts. Dt <= 0 (the world held) clears them and changes nothing.
		 */
		void Update(double Dt, const Vec3& Origin, const Quat& Orientation, const std::function<void(double, double, double&, double&)>& Sea);
		/** Forgets the last frame (moved, reset, swapped, out of reach): the next update starts afresh, with no contact. */
		void Reset();

		const std::vector<FBowCrashEvent>& Events() const { return FrameEvents; }
		const std::vector<FBowCrashStation>& Stations() const { return StationList; }
		/** 0..1: how hard this hull's bow hit lately (the largest closing among its contacts over PulseSpeed, decaying). */
		double SlamPulse(int Hull) const { return Hull >= 0 && Hull < int(Pulse.size()) ? Pulse[Hull] : 0.0; }
		double MaxSlamPulse() const;
		/** The largest closing speed (m/s) at a forward station in the water or within 15 cm of it, this frame (the camera's
		 *  buffet and the slap's sound read it); 0 when none is near the water. */
		double MaxBowClosing() const { return BowClosing; }
		/** Whether any forward station of this hull has its bottom under the sea this frame (a flying hull has none). */
		bool BowInWater(int Hull) const { return Hull >= 0 && Hull < int(InWater.size()) && InWater[Hull]; }

		FParams Params;

	private:
		std::vector<FBowCrashStation> StationList;
		double Depth = 0.0;
		EBoatType Type = EBoatType::J22;
		// Per station: the centreline bottom's depth under the sea (+ under) and world height last frame, time since dry,
		// armed for an Entry; per station side (2 a station: port, starboard): the anchor's world position, its rest.
		std::vector<double> PrevCentreZ, SinceDry;
		std::vector<double> DrySpell;   // per station: seconds its bottom has been out of the water, unbroken (bow impact timing)
		std::vector<unsigned char> Armed;
		std::vector<Vec3> PrevAnchor;
		std::vector<double> Rest;
		std::vector<double> Pulse;
		std::vector<unsigned char> InWater;
		std::vector<FBowCrashEvent> FrameEvents;
		Vec3 PrevOrigin;
		double BowClosing = 0.0;
		bool bHave = false;
		// Kept by value: the config the pawn hands over may be rebuilt (a boat swap reconfigures).
		std::vector<FHullShape> Hulls;
	};
}

#pragma once

#include "SailingPhysicsApi.h"
#include "BoatModel.h"

#include <functional>
#include <vector>

namespace Sailing
{
	/**
	 * Capsize water, step 1 (docs/capsize-water/): where a boat going over, lying on her side or coming back up meets the
	 * water. A fixed set of points on her (the sheer both sides, the keel line, the mast, the boom and the sails' leech, the
	 * boards' tips), each followed from frame to frame against the water's height, so the splash, the rings and the foam all
	 * come from the same contacts:
	 *  - an Entry when a point goes under (how hard: its area times its speed into the water, squared): the sail or mast
	 *    slapping down, the lee rail burying, a cat's hull landing;
	 *  - a Drag while a point under water moves through it fast (a boom end or spreader dragged in a knockdown);
	 *  - a Churn where a point near the surface moves up and down against the waves (the band of foam along a boat lying
	 *    in a sea);
	 *  - a Drain while a part that was under is back out and still carries water (the sail, boom and board streaming as
	 *    she comes up).
	 * Visual only: the physics never reads it. Plain C++ (no Unreal), for the tests and the standalone checks.
	 */
	enum class EWaterPart : unsigned char { Hull, Mast, Boom, Sail, Board };
	enum class EWaterContact : unsigned char { Entry, Drag, Churn, Drain };

	struct FWaterContactPoint
	{
		Vec3 Body;              // body frame (m); for a point on the boom or a sail, the luff (or gooseneck) it swings about
		double Swing = 0.0;     // m aft of Body along the boom or the sail's chord at its angle (0: a fixed point)
		bool bJib = false;      // swings with the jib's angle instead of the boom's
		double Area = 0.1;      // m^2 of the part this point stands for
		EWaterPart Part = EWaterPart::Hull;
		double HoldSeconds = 1.5; // how long water streams off it once out (the sail drains slowest)
	};

	struct FWaterContactEvent
	{
		EWaterContact Kind = EWaterContact::Entry;
		EWaterPart Part = EWaterPart::Hull;
		Vec3 At;                // world (map frame) position of the point (m)
		Vec3 Velocity;          // its world velocity (m/s)
		double Strength = 0.0;  // Entry: area x speed^2 (m^4/s^2); Drag: area x speed; Churn: up-and-down speed (m/s); Drain: water carried (0..1)
		double Area = 0.0;
	};

	/** Per-boat-type look of the capsize water: how big her splashes are next to a dinghy's (Sunfish 1). */
	SAILINGPHYSICS_API double CapsizeSplashScale(EBoatType Type);

	class SAILINGPHYSICS_API FCapsizeWater
	{
	public:
		/** The thresholds: a point entering slower than EntrySpeed (m/s) makes no Entry, nor one that was out of the water
		 *  for less than MinDrySeconds (a point lying awash, dipping in and out with the waves, slaps only once), a point
		 *  moving through the water slower than DragSpeed no Drag, one moving up and down slower than ChurnSpeed no Churn.
		 *  The contacts only run while she is tilted past ActiveTiltDeg or was within the last LingerSeconds (righting,
		 *  and the drain after). PC stills of f84b6e9: at 0.6 m/s and 0.8 m/s a Sunfish lying in a 12 kn chop slapped and
		 *  dragged all the time, and the spray piled up into a white wall downwind of her. */
		struct FParams
		{
			double EntrySpeed = 1.0;
			double MinDrySeconds = 1.0;
			double DragSpeed = 1.5;
			double ChurnSpeed = 0.15;
			double ChurnBand = 0.25;      // m either side of the surface a point counts for Churn
			double ActiveTiltDeg = 50.0;
			double LingerSeconds = 12.0;
		};

		/** The contact points for a boat (built once per boat; the sails' points are moved with their angle each update). */
		static std::vector<FWaterContactPoint> PointsFor(const FBoatConfig& Config, double CanoeDepth);

		/** Builds the points for this boat (again when the type or canoe depth changes). */
		void Configure(const FBoatConfig& Config, double CanoeDepth);
		bool IsConfigured() const { return !ContactPoints.empty(); }

		/**
		 * One frame. Origin and Orientation place the body frame in the map frame (FBoatModel::OriginPosition and the
		 * state's orientation), BoomAngle and JibAngle lay the sails (FBoatState), WaterHeight(x, y) is the sea's height
		 * at a map point (the waves). Events() then holds this frame's contacts.
		 */
		void Update(double Dt, const Vec3& Origin, const Quat& Orientation, double BoomAngle, double JibAngle,
			const std::function<double(double, double)>& WaterHeight);

		/** Forgets the last frame (the boat was moved, reset or swapped): the next update starts afresh, with no Entry. */
		void Reset();

		const std::vector<FWaterContactEvent>& Events() const { return FrameEvents; }
		const std::vector<FWaterContactPoint>& Points() const { return ContactPoints; }
		/** Whether she is in a capsize or just out of one (the contacts are running). */
		bool IsActive() const { return Linger > 0.0; }
		/** How deep each point is this frame (m; negative = out of the water), in Points() order. For the tests. */
		const std::vector<double>& Depths() const { return Depth; }
		/** Where each point is this frame (map frame, m), in Points() order (valid while IsActive()). */
		const std::vector<Vec3>& Positions() const { return PrevWorld; }

		FParams Params;

		/** A point's place in the body frame with the boom and jib at these angles (FBoatState: + = to starboard). */
		static Vec3 BodyPointAt(const FWaterContactPoint& P, double BoomAngle, double JibAngle);

	private:
		std::vector<FWaterContactPoint> ContactPoints;
		std::vector<Vec3> PrevWorld;
		std::vector<double> Depth, PrevDepth, Carry, Dry;
		std::vector<FWaterContactEvent> FrameEvents;
		double Linger = 0.0;
		bool bHave = false;
	};
}

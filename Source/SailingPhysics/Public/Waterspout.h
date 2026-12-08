#pragma once

#include "SailingPhysicsApi.h"
#include "SailingMath.h"

#include <cstdint>

namespace Sailing
{
	/**
	 * Waterspouts (docs/waterspouts/; storm visuals plan item O9, batch 7 of the Dec 18 2026 release). Bean, Dec 4 2026:
	 * "also water spouts".
	 *
	 * A waterspout is a small, intense vortex hanging from a growing cloud down to the sea. Most are the fair-weather kind
	 * (lines of growing cumulus in light wind; the Florida Keys see more than anywhere), and squall lines and the outer rain
	 * bands of tropical storms spin them up too. They are 10 to 20 m across at the water, last 2 to 20 minutes, drift with
	 * their cloud at 10 to 15 kn, and blow at least 45 kn at the foot. Golden (1974) gives five stages, used here as shares of
	 * the life: a dark spot on the water (0 to 8%), spiral bands round it (8 to 16%), a spray ring (16 to 26%, while the
	 * condensation funnel lowers from the cloud), the mature spout (26 to 80%), and decay (80 to 100%: the funnel tilts as
	 * the cloud runs ahead of its foot, thins and unravels).
	 *
	 * The air: a Burgers-Rott vortex, v(r) = G / (2 pi r) (1 - exp(-r^2 / rc^2)), its peak PeakWindMs at r = 1.121 rc, scaled
	 * by the stage's strength, with a little inflow at the surface, faded out between 10 and 20 core radii (its 1/r far field
	 * would otherwise reach kilometres), full to 200 m and fading to the cloud base. Its axis runs from the foot to the top,
	 * which leads the foot downwind as the spout tilts. The boat feels it: FWindField adds it to the air everywhere
	 * (VelocityAt), so the sails, the water's wind map (the dark spot and the spiral) and the AI boats all agree. Close
	 * aboard a mature spout blows 50 to 65 kn round its core, enough to knock a keelboat flat; 300 m off it is felt as a
	 * few knots of shift. Plain C++ (no Unreal), deterministic in time, so the physics can read it from any thread.
	 */
	enum class EWaterspoutStage : unsigned char { None, DarkSpot, Spiral, SprayRing, Mature, Decay };

	struct SAILINGPHYSICS_API FWaterspout
	{
		double X0 = 0.0, Y0 = 0.0;       // map m where it forms
		double StartTime = 0.0;          // s, the sim clock
		double LifeSeconds = 600.0;      // 120..1200
		double DriftX = 0.0, DriftY = 0.0; // m/s: carried with its cloud
		double CoreRadius = 8.0;         // m (rc)
		double PeakWindMs = 28.0;        // m/s round the core when mature
		double Spin = 1.0;               // +1 counterclockwise seen from above (most spouts), -1 clockwise
		double WanderM = 40.0;           // m: how far its foot wanders off its drift
		double Seed = 0.0;               // 0..1
		double CloudBaseM = 600.0;       // m: where its funnel meets the cloud

		// Stage shares of the life (Golden 1974's five stages).
		static constexpr double kSpiralAt = 0.08;
		static constexpr double kSprayAt = 0.16;
		static constexpr double kMatureAt = 0.26;
		static constexpr double kDecayAt = 0.8;
		/** The air past this many core radii is faded out (to nothing at twice it). */
		static constexpr double kReachCores = 10.0;

		bool Alive(double T) const { return T >= StartTime && T < StartTime + LifeSeconds; }
		/** 0..1 through its life (clamped). */
		double LifeFrac(double T) const;
		EWaterspoutStage StageAt(double T) const;
		/** 0..1: the vortex's strength (0.2 under the dark spot, 0.45 in the spiral, 1 from mature, falling to 0 in decay). */
		double Strength(double T) const;
		/** 0..1: how far down from the cloud the funnel reaches (1 = the water): it lowers through the spray ring stage. */
		double FunnelReach(double T) const;
		/** 0..1: the spray ring at its foot. */
		double SprayRing(double T) const;
		/** 0..1: decay's tilt and unravelling. */
		double Unravel(double T) const;
		/** Its foot on the water (map m, Z = 0): the start, its drift, and a slow wander off it. */
		Vec3 FootAt(double T) const;
		/** Where it meets the cloud (map m, Z = CloudBaseM): ahead of the foot downwind, more as it decays. */
		Vec3 TopAt(double T) const;
		/** The axis at a height (map m): from the foot to the top, bending (the lower part stands, the upper leans). */
		Vec3 AxisAt(double Z, double T) const;
		/** The air it adds at a point (m/s, map frame; Z the updraft in its core, which FWindField leaves out). */
		Vec3 AirAt(double X, double Y, double Z, double T) const;
		// The look (ASailingEnvironment::UpdateWaterspouts builds the funnel and its spray skirt from these; S is the height
		// as a share of the cloud base, 0 the water, 1 the cloud).
		/** The funnel's lowest drawn point (share of the cloud base): 1 before it forms, about 0.02 once it touches down. */
		double FunnelTipS(double T) const;
		/** The condensation funnel's radius (m) at a height share: a rope at the foot, a cone widening up to a flared collar
		 * under the cloud; thinner as it unravels. */
		double FunnelRadiusAt(double S, double T) const;
		/** 0..1: how solid the funnel is at a height share (fades in at its tip and into the cloud at its top, breaks up as it
		 * unravels; no hard edge anywhere). */
		double FunnelOpacityAt(double S, double T) const;
		/** The spray ring's radius and height (m): 20 to 40 m across at the water when full (Golden's "spray vortex"), rising
		 * to a skirt of 8 to 20 m. */
		double SprayRingRadius(double T) const;
		double SprayRingHeight(double T) const;
		/** The circulation (m^2/s) that puts PeakWindMs at the core's edge. */
		double Circulation() const;
		/** The tangential wind (m/s) of a full-strength spout r metres from its axis (no fade, no strength). */
		static double TangentialAt(double R, double CoreRadius, double Circulation);
	};

	/** The spouts alive in the weather: a fixed handful, copied by value into the wind field each frame. */
	struct SAILINGPHYSICS_API FWaterspoutField
	{
		static constexpr int kMax = 4;
		FWaterspout Spouts[kMax];
		int Num = 0;

		/** The air all of them add at a point (m/s, Z left at 0: the wind field is horizontal). */
		Vec3 AirAt(double X, double Y, double Z, double T) const;
		/** Adds one (false when full). */
		bool Add(const FWaterspout& S);
		/** Drops the ones whose life is over (and any that would start after T: the clock went back). */
		void RemoveDead(double T);
		void Clear() { Num = 0; }
	};

	/**
	 * Where and when spouts form: a Poisson process at PerHour on a seeded generator, each 1.5 to 3.5 km upwind of the boat
	 * and up to 1.5 km either side of her (so many cross her waters as their cloud carries them downwind), drifting with the
	 * wind aloft held to 4 to 8 m/s (8 to 16 kn), living 4 to 18 minutes, 6 to 11 m in the core, 24 to 34 m/s round it (47 to
	 * 66 kn), seven in ten counterclockwise. PerHour 0 makes none.
	 */
	class SAILINGPHYSICS_API FWaterspoutSpawner
	{
	public:
		explicit FWaterspoutSpawner(uint64_t InSeed = 0x5eed5b0a7ull) : State(InSeed) {}
		/** One frame: maybe one new spout into Field (DownwindX/Y: the unit vector the air travels along). Never more than
		 * kMaxAlive at once; the first comes within FirstWithinS of the first frame, so a Waterspout day shows one early. */
		static constexpr int kMaxAlive = 3;
		static constexpr double FirstWithinS = 60.0;
		void Update(double T, double PerHour, double BoatX, double BoatY, double DownwindX, double DownwindY, double CloudBaseM, FWaterspoutField& Field);
		/** A spout from six uniform draws (0..1) at a place and time (the spawner's, and the launch arg's for stills). */
		static FWaterspout Make(double X, double Y, double T, double DownwindX, double DownwindY, double CloudBaseM, const double U[6]);
		void Reset() { NextAt = -1.0; bStarted = false; }

	private:
		double Uniform();
		uint64_t State;
		double NextAt = -1.0;
		double LastT = 0.0;
		bool bStarted = false;
	};
}

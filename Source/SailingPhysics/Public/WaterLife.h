#pragma once

#include "SailingPhysicsApi.h"
#include "PortableRandom.h"
#include "Wildlife.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace Sailing
{
	/**
	 * Wildlife Phase 2 (docs/wildlife-2/README.md): water life. Fish jumping and rolling, schools flickering and boiling with
	 * predators bursting through them, shark fins and the ocean sunfish's flopping fin, turtles' heads up to breathe, and the
	 * splashes and spreading rings all of them (and the birds' plunges) leave. Pure logic on the sim clock in the map frame
	 * (+X north, +Y east, metres, Z up from the water), like FBirdFlocks, so the tests and Tools/WildlifeCheck run it headless.
	 *
	 * Each animal of a world's table (FWildlifeTable::WaterLife) makes events at a rate per km^2 of its habitat inside its
	 * seeing range, scaled by the month, its hours (ActivityAt) and the weather (rain and a breeze over about 16 kn hide them).
	 * An event is one fish's run of jumps, one school's flickers or boil, one fin's cruise or one turtle's surfacings. The
	 * renderer draws what Draw() returns (bodies within a budget, nearest in view first), spawns the spray system's presets
	 * for Splashes() and draws Rings() on the water; FBirdFlocks takes Feeds() (SetFeedingSpots) so gulls, terns, pelicans
	 * and shearwaters gather over a boil and dive into it.
	 */

	/** What a drawn piece of water life is, for the renderer's meshes. */
	enum class EWaterShape : unsigned char
	{
		Fish,     // a fish in the air (jumping, flipping, a ray's leap): body along the heading, pitched and rolled
		Back,     // a fish's back rolling at the surface (gar gulping air, a carp's swirl): Up is its highest point
		Fin,      // a dorsal fin cut through the surface (sharks), or the sunfish's tall fin flopping side to side (Roll)
		Head,     // a turtle's head and neck, Up its top over the water
		Shell,    // a sea turtle's shell just awash behind its head
		Count
	};

	/** What made a splash, for the spray presets (drops, sheets, mist sized by SizeM). */
	enum class ESplashKind : unsigned char
	{
		Exit,      // a fish leaving the water: a thin crown of drops
		Entry,     // a fish going back in head first: a small sheet and drops
		Flop,      // a fish or a ray landing on its side or belly: a wide sheet, the loudest
		Flicker,   // bait flicking at the surface: a few tiny drops
		Swirl,     // a back rolling or a fin going down: no drops, a boil of water
		Plunge,    // a bird diving in
		Landing,   // a bird settling on the water
		Count
	};

	struct FWaterLifeDraw
	{
		double North = 0.0, East = 0.0, Up = 0.0;   // the body's middle (Fish), the top of a Back, Fin or Head
		float HeadingRad = 0.0f;   // where it is going (north = 0, clockwise)
		float PitchRad = 0.0f;     // nose up positive
		float RollRad = 0.0f;      // right side down positive (a mullet landing on its side, a spinner's spin, a flopping fin)
		float Flex = 0.0f;         // -1..1 body bend (a tail kick in the air), for the vertex shader
		float SizeM = 0.5f;        // length (a ray's width); Fin and Head draw their part of an animal this long
		float DistanceM = 0.0f;
		uint16_t Animal = 0;       // index into the table's WaterLife (predators bursting through a bait school: the school's)
		EWaterShape Shape = EWaterShape::Fish;
		bool bInView = true;
		uint64_t Key = 0;          // the same number while this body lives (one jump, one fin, one head), for the renderer's pools
	};

	struct FWaterSplash
	{
		double North = 0.0, East = 0.0;
		float SizeM = 0.5f;        // the splasher's size
		float Strength = 1.0f;     // 0..1 how much water goes up for its size
		float HeadingRad = 0.0f;   // the way the drops fly
		float SpeedMs = 0.0f;      // how fast it was moving
		ESplashKind Kind = ESplashKind::Entry;
	};

	/** A ring spreading from a splash, a surfacing or a dive (a small capillary-gravity wave packet; drawn like rain rings). */
	struct FWaterRing
	{
		double North = 0.0, East = 0.0;
		float RadiusM = 0.2f;
		float Alpha = 1.0f;        // 0..1: fades as it spreads and with the chop (gone by about 16 kn)
		float WidthM = 0.1f;       // the crest's width: grows as the ring spreads
		uint64_t Key = 0;
	};

	/** Per tier: how many bodies and rings are drawn (splashes go through the spray budget). */
	struct FWaterLifeBudget
	{
		int Bodies = 16;
		int Rings = 96;
	};
	SAILINGPHYSICS_API FWaterLifeBudget WaterLifeBudgetForTier(int Tier);   // 0 Low .. 3 Ultra

	/** How an animal of the table behaves (start values from the plan and field descriptions; tune against video). */
	struct FWaterProfile
	{
		double EventsPerKm2Hour = 10.0; // at month weight 1 and full activity, per km^2 of its habitat inside SeeM
		double SeeM = 800.0;            // events farther from the camera than this aren't made (too small to see)
		// Jumper
		int JumpsMin = 1, JumpsMax = 1;  // jumps in a row
		double JumpUpMin = 0.3, JumpUpMax = 1.0; // how high the body's middle rises (m)
		double JumpSpeedMs = 2.0;        // along the surface in the air
		double GapMin = 0.8, GapMax = 3.0; // seconds under water between jumps
		double RollShare = 0.0;          // share of events that are a back rolling (gar), not a jump
		double FlopShare = 0.0;          // share of jumps that land on the side or belly
		double SpinTurns = 0.0;          // turns of spin in a jump (spinner sharks)
		// School
		double BaitM = 0.12;             // the fish that flicker
		double PredatorM = 0.0;          // the fish that burst through them (0: none)
		double PredatorShare = 0.0;      // share of schools with predators under them: a boil, the rest nervous water
		double SchoolRadiusMin = 4.0, SchoolRadiusMax = 15.0;
		double LifeMin = 30.0, LifeMax = 180.0; // seconds (school, fin, head events)
		double FlickersPerSecond = 3.0;  // at full intensity over a 10 m radius
		// Fin
		double FinUpM = 0.25;            // fin height over the water
		double CruiseMs = 1.0;
		double FlopHz = 0.0;             // the sunfish's fin swings side to side
		// Head
		double HeadUpM = 0.08;
		double HeadSecondsMin = 3.0, HeadSecondsMax = 12.0;
		int SurfacingsMin = 1, SurfacingsMax = 3;
		bool bShell = false;             // a sea turtle's shell shows behind the head
		// Reactions
		double LeapShare = 0.0;          // fins: share of events that are a leap out of a bait school instead (spinner sharks)
		double FleeM = 0.0;              // a moving boat this close ends it (a fin or head goes down, a school scatters)
		double MinDepthM = 0.3;          // water at least this deep
	};
	SAILINGPHYSICS_API FWaterProfile WaterProfileFor(const FWaterAnimal& A);

	class SAILINGPHYSICS_API FWaterLife
	{
	public:
		static constexpr double FarM = 1500.0;        // nothing is made or drawn farther from the camera
		static constexpr double BodyMaxM = 400.0;     // bodies past this aren't drawn (a 0.4 m mullet is about a pixel)
		static constexpr double ViewOutsideWeight = 4.0;
		static constexpr double BowScatterKn = 3.0;   // bait in the shallows scatters ahead of a boat faster than this

		void Reset(const FWildlifeTable& Table, uint64_t Seed);
		void SetBudget(const FWaterLifeBudget& B) { Budget = B; }
		void SetDensityScale(double S) { DensityScale = S; }
		/** Optional: the ground's height over the water at a point (negative = depth), finer than the habitat map's 50 m
		 *  cells, so a jump by a quay or a bank lands in the water (the Vieux-Port's quays put 5 to 10% of its mullets'
		 *  splashes ashore without it). */
		void SetHeightAt(std::function<double(double North, double East)> F) { FineHeight = std::move(F); }

		/** Steps by Dt of sim time. Obs carries the camera (and its view) and the boats that scare fish and turtles. */
		void Update(double Dt, const FWildlifeConditions& C, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map);
		/** The birds' plunges and landings since their last Update, made into splashes and rings (call before Update). */
		void AddBirdSplashes(const std::vector<FBirdSplash>& Splashes);

		const std::vector<FWaterLifeDraw>& Draw() const { return Drawn; }
		/** Splashes since the last Update (the birds' included). */
		const std::vector<FWaterSplash>& Splashes() const { return NewSplashes; }
		/** Rings on the water now, nearest in view first, within the budget. */
		const std::vector<FWaterRing>& Rings() const { return DrawnRings; }
		/** Fish feeding hard enough to draw birds, for FBirdFlocks::SetFeedingSpots. */
		const std::vector<FFeedingSpot>& Feeds() const { return FeedSpots; }

		/** Events the table's animal would make an hour round the camera now (tools and tests). */
		double ExpectedPerHour(int Animal, const FWildlifeConditions& C, const FWildlifeHabitatMap& Map, double North, double East) const;
		/** The share of an animal's rate the weather leaves (rain and wind hide them; a sunfish basks in calm). */
		static double WeatherFactor(const FWaterAnimal& A, const FWildlifeConditions& C);

		struct FStats
		{
			int Events = 0;           // live now
			int Started = 0;          // since Reset
			int Jumps = 0, Rolls = 0, Flickers = 0, Bursts = 0, Fins = 0, Heads = 0;
			int Scattered = 0;        // schools a boat ran through, and bait scattered off the bow
			int Dived = 0;            // fins and heads gone down for a boat
			int FinsDived = 0, HeadsDived = 0;   // of those, by shape
			int Bodies = 0, Rings = 0, RingsLive = 0;
		};
		const FStats& Stats() const { return St; }
		int StartedOf(int Animal) const { return Animal >= 0 && Animal < int(StartedBy.size()) ? StartedBy[size_t(Animal)] : 0; }
		int Animals() const { return int(Table.WaterLife.size()); }
		const FWaterAnimal& Animal(int I) const { return Table.WaterLife[size_t(I)]; }

	private:
		/** One fish's jump in the air (a jumper's, a flicker, a predator's burst). */
		struct FJump
		{
			double N = 0.0, E = 0.0;     // where it left the water
			double Heading = 0.0, Speed = 2.0, UpM = 0.5, Air = 0.6, T = 0.0;
			double SizeM = 0.4, Roll = 0.0, Spin = 0.0;
			bool bFlop = false;
			bool bBack = false;          // a back rolling at the surface, not a jump
			uint64_t Key = 0;
			uint16_t Animal = 0;
		};
		struct FEvent
		{
			int Animal = 0;
			EWaterStyle Style = EWaterStyle::Jumper;   // the row's, or Jumper for a fin's leap
			uint64_t Id = 0;
			FPortableRandom Rng;
			double N = 0.0, E = 0.0, Heading = 0.0;
			double T = 0.0, Life = 10.0;
			int Steps = 1, Step = 0;     // jumps or surfacings in all, and done
			double NextT = 0.0;          // the next jump or surfacing (jumper, head)
			bool bRoll = false;          // a jumper rolling its back instead of jumping
			bool bUp = false;            // a head or fin above the water now
			double UpT = 0.0, UpFor = 0.0;
			double Radius = 10.0, Intensity = 0.0;   // schools
			bool bPredators = false;
			double FlickerAcc = 0.0, BurstAcc = 0.0;
			bool bScatter = false;       // a boat came through: a last flurry, then gone
			double ScatterFrom = 0.0;    // the heading away from the boat
			double ScatterT = 0.0;
			bool bDone = false;
			uint32_t SubKey = 0;
		};
		struct FRingLive
		{
			double N = 0.0, E = 0.0;
			double R0 = 0.2, Speed = 0.3, Age = 0.0, Life = 4.0, Strength = 1.0;
			uint64_t Key = 0;
		};

		FWildlifeTable Table;
		FWaterLifeBudget Budget;
		double DensityScale = 1.0;
		uint64_t BaseSeed = 1;
		uint64_t NextId = 1;
		FPortableRandom Rng;
		std::vector<FEvent> Events;
		std::vector<FJump> Jumps;
		std::vector<FRingLive> LiveRings;
		std::vector<double> Waiting;     // per animal: exponential time left (in expected events) to its next event
		std::vector<double> RatePerS;    // per animal, refreshed every few seconds
		std::vector<int> StartedBy;
		std::vector<FWaterProfile> Profiles;
		std::vector<std::pair<uint32_t, double>> Hist;
		std::vector<FWaterLifeDraw> Drawn;
		std::vector<FWaterSplash> NewSplashes;
		std::vector<FWaterSplash> BirdSplashes;
		std::vector<FWaterRing> DrawnRings;
		std::vector<FFeedingSpot> FeedSpots;
		std::vector<std::pair<float, uint32_t>> Rank;
		double RefreshT = 1e9;
		double LastCamN = 0.0, LastCamE = 0.0;
		double WindKn = 8.0;
		double BowT = 0.0;               // seconds until the next bow scatter may happen
		FStats St;
		const FWildlifeHabitatMap* CurMap = nullptr;
		std::function<double(double, double)> FineHeight;   // Update's, for the jumps' landing checks

		/** Turns a jump that would land on the bank round (false: no water either way, no jump). */
		bool LandsInWater(double N, double E, double& Heading, double Reach) const;
		void Refresh(const FWildlifeConditions& C, const FWildlifeHabitatMap& Map, const FBirdObservers& Obs);
		bool Start(int Animal, const FWildlifeConditions& C, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map);
		void StepEvent(FEvent& Ev, double Dt, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map);
		void StepJumps(double Dt);
		void StepBowScatter(double Dt, const FWildlifeConditions& C, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map);
		void LaunchJump(FEvent& Ev, double N, double E, double Heading, double SizeM, double UpM, double Speed, bool bFlop,
			double Spin, FPortableRandom& R);
		void Flicker(FEvent& Ev, double N, double E, double Heading, double SizeM, double UpM);
		void Splash(double N, double E, double SizeM, double Strength, ESplashKind Kind, double Heading, double Speed);
		void Ring(double N, double E, double SizeM, double Strength);
		const FBirdObservers::FBoat* BoatNear(const FBirdObservers& Obs, double N, double E, double WithinM, double MinSpeedMs) const;
		void BuildDraw(const FBirdObservers& Obs);
		bool WaterAt(const FWildlifeHabitatMap& Map, double N, double E, double MinDepthM) const;
	};
}

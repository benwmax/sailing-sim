#pragma once

#include "SailingPhysicsApi.h"
#include "PortableRandom.h"
#include <cstdint>
#include <functional>
#include <utility>
#include <string>
#include <vector>

namespace Sailing
{
	/**
	 * Wildlife Phase 1 (docs/wildlife-1/README.md): the distant birds. Pure logic on the sim clock, map frame (+X north,
	 * +Y east, metres, Z up from the water), so the tests and Tools/WildlifeCheck run it headless and the game draws it
	 * (AWildlifeActor).
	 *
	 * FWildlifeTable reads a world's Content/TerrainData/<World>.wildlife.json (Tools/wildlife/build_tables.py: seasons
	 * from GBIF sightings, group sizes, habitats, when in the day each animal is about). FWildlifeHabitatMap classes a
	 * window around the camera into the habitats the tables name (open water, offshore, shallows, shore, harbour, cliffs)
	 * from the world's depths and heights. FBirdFlocks keeps the flocks a sailor would see within 2 km: how many of each
	 * bird for the month, the hour and the weather, their flight style (the plan's eight, plus rafts on the water), their
	 * shapes (lines, vees, loose groups, circles) from following the bird ahead, and the birds on the water or the shore
	 * taking off when a boat comes inside their flush distance.
	 */

	/** The plan's flight styles (species.json "styles"), birds only. */
	enum class EBirdStyle : unsigned char
	{
		HeavyGlider,  // pelicans: a few slow beats then a long glide; lines just over the waves, or circling together
		FlapHang,     // gulls: hang in the wind, follow boats, rest on the water
		HoverPlunge,  // terns, osprey, gannets: circle a feeding spot, stall, fold and plunge
		FastLow,      // cormorants, shags: straight lines a metre off the water, rapid beats
		Shearing,     // shearwaters: banked arcs that tip the wave tops on stiff wings
		Soaring,      // vultures, frigatebirds, raptors: circling high with almost no wingbeats
		Wading,       // herons, egrets: stand in the shallows; slow deep beats when flushed
		Insect,       // swallows, martins, swifts: fast jerky zigzags low over the water
		Raft,         // ducks, coots: sit on the water in rafts, flush ahead of the bow
		Count
	};

	SAILINGPHYSICS_API const char* BirdStyleName(EBirdStyle S);
	/** species.json's style key ("heavy_glider", ...) to the style; false for water life (school, jumper, fin, ...). */
	SAILINGPHYSICS_API bool BirdStyleFromKey(const std::string& Key, EBirdStyle& Out);

	enum class EBirdFormation : unsigned char
	{
		Loose,   // each bird on its own slowly wandering offset round the flock's centre
		Line,    // single file, each bird on the path of the one ahead (pelicans, cormorants)
		Vee,     // two arms behind the leader, each bird on the path of the one ahead
		Circle   // each bird on its own circle round the flock's centre (thermals, feeding spots)
	};

	/** Start values from the plan's flight-style table (tune against video; docs/wildlife-1). */
	struct FBirdStyleParams
	{
		double CruiseMs = 10.0;      // level flight through the air
		// Wingbeats (Bean Dec 2: no long glides just over the water, no robotic or unison flapping). A bird flaps in bouts of
		// BeatsMin to BeatsMax beats, then glides GlideMinS to GlideMaxS seconds, each bout and glide its own length; a glide
		// sinks (GlideRatio) and ends before the bird is down to the water, so a bird a metre or two up glides a second or
		// two at most. Each bird beats at its own rate round its species' (BeatHz at RefSpanM, as span^-1/2), a little
		// differently each beat, with a slower downstroke than upstroke, and eases into and out of a bout.
		double BeatHz = 3.0;         // wingbeats a second in cruising flight for a bird of RefSpanM wingspan
		double RefSpanM = 1.0;
		double BeatsMin = 4.0;       // a bout of flapping, in whole beats ...
		double BeatsMax = 8.0;
		double GlideMinS = 0.0;      // ... then a glide this long, as far as the height allows (both 0: flaps steadily)
		double GlideMaxS = 0.0;
		double GlideRatio = 10.0;    // metres on per metre down in a glide (0: rides rising air, never sinks)
		double StrokeAmp = 0.75;     // cruising wingbeat, a share of the drawn full beat (taking off: 1)
		double CircleMinS = 60.0;    // a spell circling (not over fish) before the flock breaks off together and flies on
		double CircleMaxS = 240.0;
		double AltMinM = 2.0;        // height over the water while travelling
		double AltMaxM = 10.0;
		double SpacingSpans = 1.5;   // gap to the bird ahead, in wingspans
		EBirdFormation Formation = EBirdFormation::Loose;
		double CircleShare = 0.0;    // share of airborne flocks circling a spot (thermal, feeding) instead of travelling
		double CircleRadiusM = 40.0; // members' circle radius round the centre (spread +-50%)
		double CircleAltM = 60.0;    // circling height
		double TurnRateDeg = 30.0;   // most heading change a second
		double Wander = 0.1;         // 0..1 heading noise (insect hunters zigzag)
		double FlocksPerKm2 = 0.5;   // flocks over 1 km^2 of matching habitat at month weight 1 (start value, tune)
		double RestShare = 0.0;      // share of flocks that start resting (on the water, or standing on the shore)
		double VeeShare = 0.0;       // share of travelling flocks of 6 or more that fly a vee instead of the formation
		double FlushM = 40.0;        // flush distance when the table has none
		double FlightAfterFlushM = 300.0; // flies about this far before it lands again (200 to 400 m)
	};
	SAILINGPHYSICS_API const FBirdStyleParams& BirdStyleParams(EBirdStyle S);
	/** A bird's cruising wingbeat rate: its style's BeatHz scaled to its wingspan as span^-1/2 (Pennycuick 1996's fit for
	 *  birds of one shape: mass ~ span^3, wing area ~ span^2), within 0.7 to 1.4 times. */
	SAILINGPHYSICS_API double BirdBeatHz(EBirdStyle S, double SpanM);
	/** The drawn wingbeat phase (FBirdDraw::WingPhase: the materials beat sin(2 pi phase), wing up at 0.25, down at 0.75)
	 *  from an even beat clock Beat (0 at the top of the stroke) with the downstroke taking DownShare of the beat. */
	SAILINGPHYSICS_API double StrokePhase(double Beat, double DownShare);

	/** Habitat bits: the tables' habitat words, grouped into what the world's data can tell apart. */
	enum EWildHabitat : uint32_t
	{
		HabOpenWater   = 1u << 0,  // open_water, bay, calm_water, low_over_water: water deeper than 1.5 m
		HabChannel     = 1u << 1,  // passage, channel: water deeper than 6 m (or a world's ship channel)
		HabOffshore    = 1u << 2,  // offshore: water 2 km and more from the shore
		HabFarOffshore = 1u << 3,  // far_offshore: water 5 km and more from the shore, or deeper than 80 m
		HabShallows    = 1u << 4,  // shallows, flats, marsh: water under 1.5 m
		HabShore       = 1u << 5,  // beach, surf, shore, points, coves, islands, jetty, logs, over_shore: within 150 m of the waterline
		HabHarbour     = 1u << 6,  // marina, harbour, docks, boats, perch, roost: inside the world's harbours
		HabCliffs      = 1u << 7,  // cliffs: land 20 m and more above the water within 300 m of it
		HabSky         = 1u << 8,  // sky: anywhere
		HabAll         = 0x1FFu
	};
	/** The tables' habitat words to bits (unknown words are ignored; none known = open water). */
	SAILINGPHYSICS_API uint32_t HabitatBits(const std::vector<std::string>& Words);

	/** One bird row of a world's wildlife table. */
	struct FWildBird
	{
		std::string Id, Name;
		EBirdStyle Style = EBirdStyle::FlapHang;
		double SizeM = 1.0;          // wingspan
		double FlushM = 0.0;         // 0: the style's
		double Months[12] = {};      // the table's monthly weights (0 outside the season)
		uint32_t Habitats = HabOpenWater;
		std::string Activity = "day";
		int GroupTypical = 1, GroupP90 = 1;
		bool bRare = false;
		std::string Water;           // fresh, salt, any
		bool bPerches = false;       // "perch" among its habitats: it sits on markers and towers too (FBirdFlocks::SetPerches)
	};

	/** Water life's styles (species.json "styles"; Phase 2, docs/wildlife-2/): what shows above the water. Dolphins ("pod")
	 *  and whales ("whale") are Phases 3 and 4 and stay out of this list. */
	enum class EWaterStyle : unsigned char
	{
		School,   // fish schools: flickers and flips, nervous water, feeding boils (predators bursting through bait)
		Jumper,   // one fish (or a devil ray) that jumps, rolls or splashes, often a few times in a row
		Fin,      // a fin or back cruising at the surface (sharks, the ocean sunfish's flopping fin)
		Head,     // a turtle's head (and a sea turtle's shell) up to breathe
		Count
	};
	SAILINGPHYSICS_API const char* WaterStyleName(EWaterStyle S);
	/** species.json's style key ("school", "jumper", "fin", "head") to the style; false for birds, pods and whales. */
	SAILINGPHYSICS_API bool WaterStyleFromKey(const std::string& Key, EWaterStyle& Out);

	/** One water-life row of a world's wildlife table (fish, turtles, sharks, rays). */
	struct FWaterAnimal
	{
		std::string Id, Name;
		std::string Kind;            // fish, turtle, shark, ray
		EWaterStyle Style = EWaterStyle::Jumper;
		double SizeM = 0.5;          // length (disc width for rays)
		double Months[12] = {};
		uint32_t Habitats = HabOpenWater;
		std::string Activity = "day";
		int GroupTypical = 1, GroupP90 = 1;
		bool bRare = false;
		std::string Water;           // fresh, salt
	};

	struct SAILINGPHYSICS_API FWildlifeTable
	{
		std::string World;
		double Box[4] = {};          // lon/lat box the records came from (west, south, east, north)
		std::vector<FWildBird> Birds;
		std::vector<FWaterAnimal> WaterLife;   // Phase 2 (WaterLife.h)
		int OtherAnimals = 0;        // every row that isn't a bird: water life, dolphins, whales

		/** Reads build_tables.py's JSON; false (with a reason) when it isn't one. */
		bool LoadText(const std::string& Json, std::string* Error = nullptr);
		const FWildBird* Find(const std::string& Id) const;
		const FWaterAnimal* FindWater(const std::string& Id) const;
	};

	/** How active a bird is at this local hour (0..1) for its table activity word, with the sun's elevation. */
	SAILINGPHYSICS_API double ActivityAt(const std::string& Activity, double LocalHour, double SunElevationDeg);

	/** The day's state the birds respond to. */
	struct FWildlifeConditions
	{
		int Month = 6;               // 1..12
		double LocalHour = 12.0;
		double SunElevationDeg = 45.0;
		double RainMmH = 0.0;        // at the camera
		double WindKn = 8.0;         // mean wind at the camera
		double WindFromDeg = 180.0;  // true direction the wind comes from (north = 0, clockwise)
		// A storm's gust front (W5b, FGustFront) seen from the camera: how far it still has to come (m; negative once it has
		// passed, 1e9 none), how fast it comes and the way it travels (north = 0, clockwise)
		double FrontAheadM = 1e9;
		double FrontSpeedMs = 12.0;
		double FrontMoveDeg = 90.0;
	};
	/** Rain, or wind over about 20 kn, thins the birds out; soaring needs sun and light wind; a storm on its way sends most
	 *  birds to shelter, ends the thermals well ahead of it and brings the swallows out low just ahead of it. 0..2. */
	SAILINGPHYSICS_API double WeatherFactor(EBirdStyle Style, const FWildlifeConditions& C);

	// Phase 2c (docs/wildlife-2/, Bean Dec 2: "do animal behaviors change seasonally and with storms? and time of day"):
	// the day's flights to and from the roosts, shelter ahead of a storm, and migrants passing high.
	/** The commute between roost and feeding grounds: positive toward the roost in the evening (from about an hour before
	 *  sunset into dusk), negative out from it in the morning (from dawn to about an hour after sunrise), 0 otherwise; -1..1. */
	SAILINGPHYSICS_API double RoostCommuteAt(double LocalHour, double SunElevationDeg);
	/** Whether a bird flies to a roost at dusk and out at dawn in lines and skeins: cormorants and shags, pelicans, gulls,
	 *  herons and egrets, terns (not birds that feed at dusk, lone hunters like ospreys, soaring birds, swallows, shearwaters
	 *  or rafting ducks). */
	SAILINGPHYSICS_API bool CommutesToRoost(const FWildBird& B);
	/** How near a storm's gust front is for the birds, 0..1: rising from 20 minutes off to 1 at 5 minutes off, and easing
	 *  back as its rain core moves on (gone 6 km behind the front). 0 without a front. */
	SAILINGPHYSICS_API double StormWarning(const FWildlifeConditions& C);
	/** A bird's passage this month: 1 northbound (spring, February to June), -1 southbound (fall, July to January), 0 not
	 *  passing. A bird passes in the first and last months of its season (weight 0.5 and up next to a month of 0.2 or less),
	 *  and a sky-only bird (Franklin's gulls) in every month it is here. */
	SAILINGPHYSICS_API int MigrationPassage(const FWildBird& B, int Month);

	/** What the habitat map asks the world: callbacks so the game passes its terrain and the tools a stand-in. */
	struct FWildlifeWorld
	{
		std::function<double(double North, double East)> HeightAt;   // ground height over the water level (negative = depth)
		std::function<bool(double North, double East)> IsHarbour;    // optional: inside a marina, harbour or dock area
		std::function<double(double North, double East)> CanopyAt;   // optional: tree tops over the ground (m)
	};

	/** A window of habitat cells round a centre, rebuilt as the camera moves (cheap enough for a worker every few km). */
	class SAILINGPHYSICS_API FWildlifeHabitatMap
	{
	public:
		void Build(const FWildlifeWorld& World, double CenterNorth, double CenterEast, double HalfSizeM = 4000.0, double CellM = 50.0);
		bool IsBuilt() const { return Cells > 0; }
		uint32_t BitsAt(double North, double East) const;
		double HeightAt(double North, double East) const;   // the cell's sampled height (negative = depth)
		/** The highest ground or tree top in the cell (a 5 x 5 grid over it, plus half its steepest step), never under the water: what flight clears. */
		double TopAt(double North, double East) const;
		double CenterNorth() const { return CN; }
		double CenterEast() const { return CE; }
		double HalfSize() const { return Half; }
		/** Matching area (km^2) inside a disc round a point. */
		double AreaKm2(uint32_t Bits, double North, double East, double RadiusM) const;
		/** The disc's area (km^2) by habitat pattern: one pass for every bird's area (AreaOf). */
		void Histogram(double North, double East, double RadiusM, std::vector<std::pair<uint32_t, double>>& Out) const;
		static double AreaOf(uint32_t Bits, const std::vector<std::pair<uint32_t, double>>& Histogram);
		/** A random matching cell inside the annulus [MinM, MaxM] round a point; false when none (a few tries). */
		bool Pick(uint32_t Bits, double North, double East, double MinM, double MaxM, FPortableRandom& Rng, double& OutN, double& OutE) const;
		/** A matching cell near a heading from a point (for a flock's next goal), else any matching cell in range. */
		bool PickToward(uint32_t Bits, double North, double East, double HeadingRad, double DistM, FPortableRandom& Rng, double& OutN, double& OutE) const;

	private:
		int Cells = 0;                // cells a side
		double CN = 0.0, CE = 0.0, Half = 0.0, Cell = 50.0;
		std::vector<uint32_t> CellBits;
		std::vector<float> CellHeight;
		std::vector<float> CellTop;
		int Index(double North, double East) const;   // -1 outside
	};

	/** Per tier: how many birds are drawn in each band (the plan's performance table). */
	struct FBirdBudget
	{
		int Far = 300;               // camera-facing quads: 400 m to 2 km, and the nearer birds past the bodies' budget
		int Mid = 60;                // bodies 60 to 400 m: low meshes with wing flaps in the material (and near birds past Near)
		int Near = 12;               // bodies under 60 m: drawn as mid birds until Phase 2's animated near birds
	};
	SAILINGPHYSICS_API FBirdBudget BirdBudgetForTier(int Tier);   // 0 Low .. 3 Ultra

	/** How much bigger than life a bird is drawn, at DistanceM from the camera with PixelAngleRad the angle one screen pixel
	 *  spans (2 tan(fov / 2) / width). A pixel on a 1920-wide screen at 90 degrees spans about 3.6 arcmin of the view where
	 *  the eye resolves about 1, so a gull 500 m off that the eye sees plainly draws under 2 pixels: far birds are drawn up
	 *  to twice their size (as flight sims draw far aircraft), from 1 close by (no change under about 100 m) to 2 past about
	 *  600 m at that screen; a finer screen (more pixels across, a narrower view) needs less, so the distances scale with the
	 *  pixel. A bird's size on screen never shrinks as it comes closer. */
	SAILINGPHYSICS_API double BirdSeenScale(double DistanceM, double PixelAngleRad);

	/** How a bird is coloured when drawn: its back and upper wing, its underside, and how dark its wingtips are (0 none,
	 *  1 black). Linear colour (the renderer's). From field-guide plumage, by species id, else the style's usual look. */
	struct FBirdLook
	{
		float Upper[3] = { 0.4f, 0.42f, 0.45f };
		float Under[3] = { 0.75f, 0.75f, 0.75f };
		float Tips = 0.0f;
	};
	SAILINGPHYSICS_API FBirdLook BirdLookFor(const std::string& Id, EBirdStyle Style, bool* bListed = nullptr);

	enum class EBirdState : unsigned char { Flying, Gliding, Circling, Diving, OnWater, Standing, TakingOff, Landing };

	/** A bird as the renderer draws it. */
	struct FBirdDraw
	{
		double North = 0.0, East = 0.0, Up = 0.0;
		float HeadingRad = 0.0f;     // direction of flight (north = 0, clockwise)
		float PitchRad = 0.0f;       // nose up positive
		float BankRad = 0.0f;        // right wing down positive
		float WingPhase = 0.0f;      // 0..1 through a wingbeat
		float WingAmp = 0.0f;        // 0 wings held (glide), 1 a full beat
		float Fold = 0.0f;           // 0 open, 1 folded (diving, standing, on the water)
		float Fade = 1.0f;           // 0..1 fading in or out at the band's edge
		float SizeM = 1.0f;          // wingspan
		uint16_t Bird = 0;           // index into the table's Birds
		EBirdStyle Style = EBirdStyle::FlapHang;
		EBirdState State = EBirdState::Flying;
		float DistanceM = 0.0f;      // from the camera
		bool bBody = false;          // within the near or mid budget (a body); else a camera-facing quad
		bool bInView = true;         // inside the camera's view cone (always, without a view)
		uint64_t Key = 0;            // this bird's own number while it lives (its flock's id and its place in it): the
		                             // renderer keeps a bird on one instance by it, so the instance's motion is the bird's
	};

	/** A bird on the water as drawn (Bean Dec 2: "birds on the water do not bob but they should a bit"): up and down with the
	 *  waves and tilted with them (a bird is small against them), paddling a little round its place and turning a little either
	 *  way, each bird on its own time. WaveH is the surface over the still level at the bird, SlopeN and SlopeE its rise per
	 *  metre north and east, TimeS the clock. Birds landing, diving or taking off ride the surface over their last 1.5 m;
	 *  birds in the air and standing on the bank are left as they are. */
	SAILINGPHYSICS_API void FloatOnWater(FBirdDraw& D, double WaveH, double SlopeN, double SlopeE, double TimeS);
	/** How much of the water's motion FloatOnWater gives a bird in this state at this height, 0..1. */
	SAILINGPHYSICS_API double WaterRide(EBirdState State, double Up);

	/** A plunge or a landing on the water, for splashes (Phase 2 draws them: FWaterLife::AddBirdSplashes). */
	struct FBirdSplash { double North = 0.0, East = 0.0; float SizeM = 1.0f; bool bPlunge = false; };

	/** Fish feeding at the surface that draws birds (Phase 2: FWaterLife::Feeds). Gulls, terns, pelicans and shearwaters
	 *  passing within FeedReachM fly to it, circle low over it and plunge or dip into it while it lasts. */
	struct FFeedingSpot
	{
		double North = 0.0, East = 0.0;
		double RadiusM = 10.0;
		double Intensity = 1.0;      // 0..1: how hard the fish are feeding (spots under 0.3 draw nothing new)
		uint64_t Id = 0;             // its boil's own number while it lasts
	};

	/** The camera and the boats that flush the birds. */
	struct FBirdObservers
	{
		double CamNorth = 0.0, CamEast = 0.0, CamUp = 2.0;
		/** The camera's view, optional: birds inside it take the budget first (the rest only rank as if ViewOutsideWeight
		 *  times farther), so the drawn birds are the ones on screen. View is a unit vector (north, east, up); ViewCosHalf the
		 *  cosine of a cone round the screen's corners. */
		bool bHasView = false;
		double ViewNorth = 1.0, ViewEast = 0.0, ViewUp = 0.0, ViewCosHalf = 0.0;
		/** A boat at her centre: bow and stern LengthM / 2 either way along HeadingRad, reaching SideM out from her centreline
		 *  (half her beam, or a sail eased out over the side), up to TopM over the water (her masthead, a ship's mast or
		 *  wheelhouse). The birds keep clear of her (BoatKeepOutRadius). */
		struct FBoat
		{
			double North = 0.0, East = 0.0, HeadingRad = 0.0, SpeedMs = 0.0;
			bool bPlayer = false;
			double LengthM = 7.0, SideM = 3.0, TopM = 10.0;
		};
		std::vector<FBoat> Boats;
	};

	/** The room a boat takes that no bird flies through (Bean Dec 2: "i've seen them fly right through the sails"): a capsule
	 *  of this radius (her SideM) round her centreline from bow to stern, from the water up to her top. */
	SAILINGPHYSICS_API double BoatKeepOutRadius(const FBirdObservers::FBoat& Boat);
	/** How far a point is outside a boat's keep-out across the water (m; negative inside), and the way straight out from her
	 *  centreline there (OutN, OutE: a unit vector; along her beam on the centreline itself). */
	SAILINGPHYSICS_API double BoatSideClearance(const FBirdObservers::FBoat& Boat, double North, double East, double& OutN, double& OutE);

	class SAILINGPHYSICS_API FBirdFlocks
	{
	public:
		static constexpr double FarM = 2000.0;   // the far band's outer edge: flocks live inside it
		static constexpr double MidM = 400.0;    // far band from here out
		static constexpr double NearM = 60.0;    // mid band from here out
		static constexpr double SpawnMinM = 1200.0; // after the first fill new flocks appear only this far out (tiny on screen)
		static constexpr double ViewOutsideWeight = 4.0; // out of view a bird ranks as if this many times farther

		/** Takes the table's birds; Seed makes a run repeatable. */
		void Reset(const FWildlifeTable& Table, uint64_t Seed);
		void SetBudget(const FBirdBudget& B) { Budget = B; }
		/** Density multiplier over every bird (1 = the start values; tuning knob, -SailingWildlifeScale). */
		void SetDensityScale(double S) { DensityScale = S; }
		/** Where fish are feeding now (FWaterLife::Feeds), for the next Update: diving and scavenging birds passing within
		 *  FeedReachM go to them (Phase 2). An empty list leaves the birds as in Phase 1. */
		void SetFeedingSpots(const std::vector<FFeedingSpot>& Spots) { Feeds = Spots; }
		static constexpr double FeedReachM = 1000.0;
		/** Busy spells and quiet stretches (Tide) on or off (off: the tide is 1; for tests of other behaviour). */
		void SetBusySpells(bool bOn) { bBusySpells = bOn; }
		/** Something a bird of a "perch" habitat stands on (docs/wildlife-perch/): a beacon's piles, a light's tower. Top is its
		 *  height over the chart's datum (m; the water level is SetWaterLevel's), Capacity the birds it holds. */
		/** Ring: how far from the perch's middle its birds stand (0 for a pile's single bird; a tower's birds stand round its
		 *  lantern). */
		struct FBirdPerch { double North = 0.0, East = 0.0, Top = 0.0, Ring = 0.35; int Capacity = 3; };
		/** The perches round the world: a share of the new flocks of a perching bird (kPerchShare) takes a free one inside the
		 *  band they are laid in instead of the water, Capacity birds at most, and stands there until a boat flushes them or
		 *  they leave. An empty list (the default) leaves every bird as before. */
		void SetPerches(const std::vector<FBirdPerch>& In) { Perches = In; }
		const std::vector<FBirdPerch>& GetPerches() const { return Perches; }
		/** The water's level over the chart's datum now (the tide; 0 on a lake): a perch's top stands Top - it over the water. */
		void SetWaterLevel(double Level) { WaterLevel = Level; }

		/** A film and test aid (-SailingBirdRaft): one resting flock of the table's bird BirdId at a map spot (north, east m),
		 *  Count birds (0: a usual flock for the bird), laid right after each first fill (so the others are laid as without it)
		 *  and kept until a boat flushes it; flushed, it settles on as usual and stays there. False when the table has no such
		 *  bird. Call after Reset. */
		/** A spot within 3 m of a perch, for a bird of the "perch" habitat, puts the flock on that perch (up to its capacity). */
		bool PlaceRaft(const std::string& BirdId, double North, double East, int Count = 0);
		struct FRaftPlace
		{
			int Bird = -1;
			double North = 0.0, East = 0.0;
			int Count = 0;
			int State = 0;   // 0 waiting for the first fill, 1 placed, -1 refused (no water there for it to sit on)
		};
		const std::vector<FRaftPlace>& PlacedRafts() const { return Rafts; }

		/** Steps the flocks by Dt seconds of sim time; Map must cover the camera (rebuild it when the camera nears its edge). */
		void Update(double Dt, const FWildlifeConditions& C, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map);

		/** The birds to draw this frame within the budget: in view first, then nearest first. Each near or mid bird within its
		 *  band's budget is a body (bBody); the rest, nearer birds past those budgets included, are quads within Far. */
		const std::vector<FBirdDraw>& Draw() const { return Drawn; }
		/** Splashes since the last Update. */
		const std::vector<FBirdSplash>& Splashes() const { return NewSplashes; }

		/** The flocks a table's bird would have in view now (for the tools and tests). */
		double ExpectedFlocks(int BirdIndex, const FWildlifeConditions& C, const FWildlifeHabitatMap& Map, double North, double East) const;
		/** The same from the area of its habitat inside the far band (km^2). */
		double ExpectedFlocksFor(int BirdIndex, const FWildlifeConditions& C, double AreaKm2) const;
		/** The expected counts the flocks are steered to now (refreshed every few seconds). */
		double ExpectedNow(int BirdIndex) const { return BirdIndex >= 0 && BirdIndex < int(Expected.size()) ? Expected[size_t(BirdIndex)] : 0.0; }
		/** Busy spells and quiet stretches: what a bird's expected flocks are multiplied by now (kTideMin..kTideMax, about 1 on
		 *  average), a slow tide on the local clock that every bird partly shares (ExpectedNow includes it; ExpectedFlocks not). */
		double Tide(int BirdIndex, const FWildlifeConditions& C) const;

		struct FStats
		{
			int Flocks = 0, Birds = 0, Airborne = 0, Resting = 0, Flushes = 0, Spawned = 0, Retired = 0;
			int Feeding = 0;                  // flocks circling a feeding spot now
			int FeedJoins = 0;                // flocks that went to one
			int BreakOffs = 0;                // circling flocks that broke off together and flew on (not counting leaving)
			int RoostFlights = 0;             // flocks that came by on their way to or from the roost (Phase 2c)
			int ShelterTurns = 0;             // flocks that turned for shelter ahead of a storm front
			int MigrantPasses = 0;            // migrant flocks that passed high over
			int BoatTurns = 0;                // flocks that turned away from a boat ahead, or broke off a circle she came into
			int BoatNudges = 0;               // bird steps set back out of a boat's room (the last resort: should stay rare)
			int Far = 0, Mid = 0, Near = 0;   // drawn: quads, and bodies by the budget they used
			int InView = 0;                   // drawn birds inside the view (all of them without one)
			int PassesSent = 0;               // travelling flocks sent to pass beside the player's boat
			int Drained = 0;                  // flocks sent on early because their bird was over its count (a lull)
		};
		const FStats& Stats() const { return St; }
		int FlockCountOf(int BirdIndex) const;
		int BirdCountOf(int BirdIndex) const;
		/** Phase 2c: the way a table bird's roost lies from here (rad, north = 0, clockwise): evening flights head this way,
		 *  morning ones the other. The same every day in a world (a roost is a place). */
		double RoostBearingOf(int BirdIndex) const;
		/** Phase 2c: the heading this month's migrants take (rad): north in spring, south in fall, the day's own drift. */
		double MigrationBearing(int Passage, int Month) const;
		/** Extra migrant passes an hour (a bird of month weight 1 by day, in its passage months), past the expected flocks. */
		static constexpr double MigrantPassesPerHour = 1.5;
		/** Migrant passes' flock ids start here (a draw's Key >> 8), numbered apart so a pass moves no other flock. */
		static constexpr uint64_t MigrantFlockIds = 1ull << 40;
		int TableBirds() const { return int(Table.Birds.size()); }
		const FWildBird& TableBird(int I) const { return Table.Birds[size_t(I)]; }

	private:
		struct FMember
		{
			double N = 0.0, E = 0.0, Up = 0.0;
			double Heading = 0.0, Pitch = 0.0, Bank = 0.0;
			double Beat = 0.0;           // through a wingbeat 0..1 at an even pace, from the top of the stroke
			double Phase = 0.0;          // as drawn (StrokePhase of Beat: a slower downstroke)
			double Amp = 0.0;            // the wingbeat's amplitude now (eases to its target: no snap into or out of a glide)
			double HzMul = 1.0;          // this bird's own wingbeat rate against its species'
			double BeatJit = 1.0;        // this beat's rate and depth (each beat a little different)
			double AmpJit = 1.0;
			int BeatsLeft = 0;           // beats left in this bout of flapping; 0 gliding
			int BoutBeats = 0;           // the bout's beats (a bird in line behind takes about as many)
			double GlideLeft = 0.0;      // seconds of glide left
			double Sag = 0.0;            // metres under its slot from gliding (made up again flapping)
			double BoutAge = -1e9;       // the flock's Age when its last bout began
			double FollowedAge = -1e9;   // the bout of the bird ahead it last took up (lines and vees)
			double FollowJit = 0.15;     // how late (s) it takes up the next one, past the time to fly up to where it began
			uint32_t Draws = 0;          // its own random draws (WingRand), apart from the flock's stream
			double OffA = 0.0, OffB = 0.0, OffC = 0.0; // slot: loose offsets, circle radius / phase / height
			double SlotA = 0.0, SlotB = 0.0, SlotC = 0.0; // the formation's slot it settles into after circling
			bool bSettling = false;      // easing from where it was circling into its formation slot
			int Rank = 0;                // its place in a line or vee (0 leads; the bird ahead of it has Rank - 1, or - 2 in a vee)
			double TakeOffDelay = 0.0;
			EBirdState State = EBirdState::Flying;
			double StateT = 0.0;
			double DiveFromUp = 0.0;
			double Scale = 1.0;          // this bird's size against the table's wingspan
		};
		struct FPathPoint { double N, E, Up, Heading; };
		/** Phase 2c: a flock flying straight with a purpose, across the band and out of it. */
		enum class ETrip : unsigned char
		{
			None,
			Roost,     // to the roost in the evening, out from it in the morning
			Shelter,   // ahead of a storm front, low and fast to the nearest shore or harbour away from it
			Migrant,   // passing high on the season's heading, pelicans after kettling up
		};
		struct FFlock
		{
			int Bird = 0;
			uint64_t Id = 0;                     // from NextFlockId, never reused
			uint64_t Seed = 0;
			FPortableRandom Rng;
			double N = 0.0, E = 0.0, Up = 10.0;   // the leader, or the centre of a circling or resting flock
			double Heading = 0.0, Speed = 10.0, TargetUp = 10.0;
			double GoalN = 0.0, GoalE = 0.0;
			double Life = 120.0;                 // seconds until it leaves
			double Age = 0.0;
			double Fade = 0.0;
			bool bCircling = false;
			double CircleLeft = 0.0;             // seconds of this spell of circling left (then it breaks off together)
			uint32_t CircleSpells = 0;
			EBirdFormation Form = EBirdFormation::Loose;
			bool bResting = false;               // on the water or standing on the shore
			bool bFlushed = false;
			bool bLanding = false;
			bool bLeaving = false;
			bool bFollowBoat = false;
			bool bFirstFill = false;             // placed when the camera arrived (not flown in)
			bool bPassing = false;               // on its way past the player's boat (its goal is beside her)
			bool bPlaced = false;                // a placed raft (PlaceRaft): stays until flushed
			uint64_t FeedId = 0;                 // the feeding spot it is going to or circling (0: none)
			int Perch = -1;                      // the perch it stands on (Perches' index; -1: on the water or flying)
			ETrip Trip = ETrip::None;
			bool bExtra = false;                 // a migrant pass over the bird's expected count (not counted against it)
			bool bTripLand = false;              // a roost flight that ends on the water (gulls roost on lakes and bays)
			bool bSettled = false;               // a shelter flight at its shore: fading out into cover
			double ShelterAt = 2.0;              // the storm warning at which it turns for shelter (over 1: never)
			uint64_t FeedSkipped = 0;            // the last spot it decided not to join
			double FeedLookT = 0.0;              // seconds until it looks for feeding fish again
			int Side = 1;                        // echelon side for lines
			std::vector<FMember> Members;
			std::vector<FPathPoint> Path;        // the leader's track, newest last, every PathStep seconds
			double PathT = 0.0;
			double MemberDt = 0.0;               // seconds its birds have not been stepped (an undrawn flock's are every 4th frame)
			bool bDrawn = true;                  // any of its birds drawn last frame
			int AvoidSide = 0;                   // turning to pass a boat: -1 to port of its way, +1 to starboard
			double AvoidAge = -1e9;              // its Age when it last turned for a boat
		};

		FWildlifeTable Table;
		FBirdBudget Budget;
		double DensityScale = 1.0;
		bool bBusySpells = true;
		uint64_t BaseSeed = 1;
		uint64_t NextFlockId = 1;
		uint64_t NextMigrantId = 1;        // past MigrantFlockIds
		FPortableRandom Rng;
		std::vector<FFlock> Flocks;
		std::vector<FBirdDraw> Drawn;
		std::vector<FBirdSplash> NewSplashes;
		std::vector<FRaftPlace> Rafts;    // PlaceRaft's, laid after each first fill
		std::vector<FFeedingSpot> Feeds;  // SetFeedingSpots
		std::vector<FBirdPerch> Perches;  // SetPerches
		double WaterLevel = 0.0;          // SetWaterLevel
		std::vector<double> Expected;     // per table bird, refreshed every few seconds
		std::vector<double> Stay;         // per table bird, the mean seconds a flock of it has counted (births = expected / stay)
		std::vector<double> PathCum;      // StepMembers' scratch: arc length back along a leader's track to each point
		std::vector<std::pair<float, uint32_t>> DrawRank; // BuildDraw's scratch: rank key and index
		std::vector<FBirdDraw> Candidates;            // BuildDraw's scratch: every bird inside the far band
		std::vector<uint32_t> CandidateFlock;         // and its flock
		double ExpectedT = 1e9;
		bool bFilled = false;
		double LastCamN = 0.0, LastCamE = 0.0;
		uint64_t Frame = 0;
		double Clock = 0.0;               // sim seconds since Reset
		double NextPassAt = 0.0;          // no flock is sent past the player's boat before this (Clock)
		double WindKn = 0.0;              // the wind now (shearwaters ride it)
		FStats St;

		void RefreshExpected(const FWildlifeConditions& C, const FWildlifeHabitatMap& Map, const FBirdObservers& Obs);
		bool Spawn(int BirdIndex, const FWildlifeConditions& C, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map, double MinM, double MaxM,
			const FRaftPlace* Place = nullptr, bool bMigrantPass = false);
		/** Phase 2c: lays a new flock on a straight crossing of the band on Bearing (a roost flight or a migrant pass): in
		 *  from its edge (anywhere along the way at the first fill), out past the far side, at the trip's height. */
		void StartTrip(FFlock& F, ETrip Trip, double Bearing, const FWildlifeConditions& C, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map);
		/** Phase 2c: a flock ahead of a storm front heads low and fast for the nearest shore or harbour away from it. */
		void SeekShelter(FFlock& F, const FWildlifeConditions& C, const FWildlifeHabitatMap& Map);
		void StepFlock(FFlock& F, double Dt, const FWildlifeConditions& C, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map);
		void StepLeader(FFlock& F, double Dt, const FWildlifeConditions& C, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map);
		void StepMembers(FFlock& F, double Dt, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map);
		/** How far off a boat's room this flock's leader passes her: its kind's passing distance (the flock's own share of it). */
		double PassDistance(const FFlock& F) const;
		/** Turns Want (the heading a flying flock wants at air speed Speed, drifting DriftN, DriftE with the wind) away from
		 *  the most pressing boat it would pass too close to; true when it turned. */
		bool AvoidBoats(FFlock& F, double Speed, double DriftN, double DriftE, const FBirdObservers& Obs, double& Want);
		/** A low circling flock a boat comes into breaks off and flies away from her; true when it did. */
		bool CircleAwayFromBoats(FFlock& F, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map);
		/** Sets a bird back out of any boat's room it is in under her top (SpanM its wingspan). */
		void KeepOutOfBoats(FMember& M, double SpanM, const FBirdObservers& Obs);
		/** Flushes a resting flock when a boat is inside its flush distance (or always with bForce); true when it lifted. */
		void EndStay(const FFlock& F);
		bool CheckFlush(FFlock& F, const FBirdObservers& Obs, const FWildlifeHabitatMap& Map, bool bForce = false);
		/** A free perch (no flock standing on it) between MinM and MaxM of the camera, U (0..1) choosing among them; -1: none. */
		int PickPerch(const FBirdObservers& Obs, double MinM, double MaxM, double U) const;
		/** A boat inside kWaitAheadM headed to pass within the flock's flush distance (plus a lane): the raft waits for her. */
		bool BoatClosingOn(const FFlock& F, const FBirdObservers& Obs) const;
		const FBirdObservers::FBoat* PlayerBoat(const FBirdObservers& Obs) const;
		/** Where a flock of this bird may sit (the cells it rests in: water, or shallow water for waders). */
		bool CanRestAt(const FWildBird& B, const FWildlifeHabitatMap& Map, double North, double East) const;
		void NewGoal(FFlock& F, const FWildlifeHabitatMap& Map, double DistM);
		/** Phase 2: a passing flock of a feeding bird goes to fish feeding nearby; a feeding flock follows its spot and
		 *  leaves when the fish go down. True while it is going to or circling one. */
		bool StepFeeding(FFlock& F, double Dt, const FWildlifeHabitatMap& Map);
		const FFeedingSpot* FeedById(uint64_t Id) const;
		/** Starts a spell of circling: how long until the flock breaks off. */
		void StartCircleSpell(FFlock& F);
		/** A circling flock flies on together: the front bird leads, the rest fall in behind it into their formation. */
		void BreakOff(FFlock& F, const FWildlifeHabitatMap& Map, bool bLeaving);
		/** A bird's wingbeat for a step: bouts, glides, the sag a glide costs, the rate and depth of each beat. Effort 0 is
		 *  cruising, 1 taking off (full, faster beats, no gliding); bLift: in rising air (glides long, no sag). */
		void StepWings(FFlock& F, size_t K, double Dt, double SurfaceUp, double Effort, bool bLift);
		void BuildDraw(const FBirdObservers& Obs);
		int GroupSize(const FWildBird& B, FPortableRandom& R) const;
	};
}

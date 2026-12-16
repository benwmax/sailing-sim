#pragma once

#include "CoreMinimal.h"
#include <limits>
#include "Marina.h"
#include "BoatModel.h"
#include "LakeTerrain.h"
#include "Lights.h"
#include "GeoAnchor.h"
#include "Tides.h"
#include "TreePlacement.h"

/** A named place to put the boat on the water. */
struct FLaunchSpot
{
	FString Name;
	double X = 0.0, Y = 0.0;    // world meters (X north, Y east)
	double HeadingDeg = 0.0;    // compass heading of the bow
	double DepthM = -1.0;       // the bake's depth_m (at the pool or MLLW); -1 when the bake gives none
	double ClearM = -1.0;       // metres to the bake's nearest dock or pier (LaunchSpotClearance); -1 when it has none
};

/** Is a launch spot deep enough for a boat that draws DraftM: a fifth of her draft under the keel (Bluebonnet's 4.5 m wants
 *  5.4 m: Bolivar Roads, the lake's deep south end). A spot without a depth fits every boat. docs/jclass-14/.
 *  And is there room for her: two of her lengths of open water to the nearest dock or pier (SpotClearM, LaunchSpotClearance;
 *  the frigate's 65 m keeps her out of the marinas, docs/frigate-physics/), for a ship of 50 m or more only. A spot without a
 *  clearance has room. */
constexpr double kLaunchShipLengthM = 50.0;   // the room rule is for ships; yachts up to Bluebonnet's 40 m use the marinas
inline bool LaunchSpotFits(double SpotDepthM, double DraftM, double SpotClearM = -1.0, double LengthM = 0.0)
{
	return (SpotDepthM < 0.0 || SpotDepthM >= 1.2 * DraftM)
		&& (SpotClearM < 0.0 || LengthM < kLaunchShipLengthM || SpotClearM >= 2.0 * LengthM);
}

struct FLakeDock;

/** Metres from a spot (map X north, Y east) to the nearest dock, pier or breakwater line; -1 when there are none. */
SAILINGSIM_API double LaunchSpotClearance(const TArray<FLakeDock>& Docks, double X, double Y);

/** A building near the shore, as a box. */
struct FLakeBuilding
{
	double X, Y, Ground, Length, Width, Height, YawDeg;
};

/** Graphics G6: a house from the G2 footprints (Tools/terrain/build_houses.py, <Name>.houses): its lidar eave and roof,
 *  NAIP roof colour and one rectangle per wing. Heights in metres above Ground; rectangles in the map frame. */
struct FLakeHouse
{
	enum ERoof : uint8 { Flat, Gable, Hip, Shed };
	struct FWing { double X, Y, HalfLength, HalfWidth, YawDeg; };
	double X = 0.0, Y = 0.0, Ground = 0.0;  // Ground below -900: not measured (take the terrain's)
	float Eave = 3.f, Ridge = 0.f, PitchDeg = 24.f;
	ERoof Roof = Hip;
	bool bFullDetail = false, bLidar = false, bCommercial = false;
	int32 Storeys = 1;
	FColor RoofColor = FColor(96, 96, 96);
	TArray<FWing, TInlineAllocator<4>> Wings;
};

/** A dock, pier or breakwater from OpenStreetMap: a closed outline or an open line, world meters. */
struct FLakeDock
{
	TArray<FVector2D> Points;
	bool bClosed = false;
	FString Kind;              // "pier", "breakwater"; Graphics G7 adds "dike", "seawall" and "floating" (inferred walkways)
	float Width = 0.f;         // Graphics G7: metres across at the waterline (0: the kit's default for the kind)
	float Crest = 0.f;         // Graphics G7: crest or deck height above the datum (0: the kit's default)
	FString GuestPort;
	bool bAccess = false;
};

/** Graphics G7: an over-water structure on piles from the G2 lidar (Inputs/g2/piers): its deck outline and height. */
struct FLakeDeck
{
	TArray<FVector2D> Outline;  // closed, map frame
	float Deck = 1.5f;          // m above the datum (MLLW on the coast)
	bool bCovered = false;      // a covered slip or a building on piles
	FString Kind;               // pier, dock_complex, platform_or_wharf, covered_slip_or_building, deck
};

/** Graphics G7: a boat moored in the 2018 lidar, where the map has water under her. */
struct FMooredBoat
{
	FVector2D Center = FVector2D::ZeroVector;
	float HeadingDeg = 0.f;     // the bow
	float Length = 7.f, Beam = 2.5f;
	bool bMast = false;
	int32 Marina = INDEX_NONE;
};

/** A bridge over the water: the deck follows the line at DeckHeight above the pool. */
struct FLakeBridge
{
	FString Name;
	FString Kind;              // OSM highway/railway kind: motorway, primary, rail, path, ...
	TArray<FVector2D> Points;
	double DeckHeight = 7.0;
};

/** A buoy, beacon or light from the NOAA chart, with its light's character. S-57 codes are kept as charted. */
struct FNavaid
{
	double X = 0.0, Y = 0.0;
	FString Kind;              // "buoy", "beacon" or "light" (a light on its own structure)
	FString Layer;             // S-57 object class: BOYLAT, BCNLAT, BOYSPP, ...
	FString Name;
	int32 Shape = 0;           // BOYSHP (1 conical/nun, 2 can, 3 spherical, 4 pillar, 5 spar) or BCNSHP
	TArray<int32> Colours;     // S-57 colours: 1 white, 2 black, 3 red, 4 green, 6 yellow
	int32 CatLam = 0;          // lateral category: 1 port (green, can, odd), 2 starboard (red, nun, even)
	bool bLit = false;
	Sailing::FLightCharacter Light;
	int32 DaymarkShape = 0;
	TArray<int32> DaymarkColours;
	FLinearColor DisplayColour() const;
};

/** A charted landmark (tank, tower, stack): something to take a bearing on. */
struct FLandmark
{
	double X = 0.0, Y = 0.0, Height = 0.0;
	FString Name;
	bool bConspicuous = false;
};

/** Wide World Rendering PR 3: what the world shows at night beyond its near lights (<Name>.farlights.json,
 *  Tools/terrain/build_far_lights.py). */
struct SAILINGSIM_API FFarLightsData
{
	struct FLight
	{
		FVector2D XY = FVector2D::ZeroVector;  // map frame, m
		double Z = 6.0;                         // the lantern, m above the datum
		Sailing::FLightCharacter Light;
		FString Name;
		int32 Navaid = INDEX_NONE;              // this world's navaid (ANavaidsActor draws it within the near pool)
	};
	struct FShore { FVector2D XY; double Z = 6.0; int32 Houses = 0; };
	struct FCity { FString Name; FVector2D XY; double Light = 0.0; };
	struct FLane { FString Name; double Knots = 12.0; int32 Ships = 3; TArray<FVector2D> Points; };
	TArray<FLight> Lights;
	TArray<FShore> Shore;
	TArray<FCity> Cities;
	TArray<FLane> Lanes;
	bool Load(const FString& Path);
};

/**
 * A sailing area as baked by Tools/terrain/build_rayhubbard.py (Lake Ray Hubbard) or Tools/coast/build_galveston.py
 * (Galveston Bay): terrain and tree heights for the physics, docks, bridges, buildings, launch spots, shoreline
 * checkpoints, and on the coast the chart's navaids and landmarks, the tide and current model and the variation.
 */
struct SAILINGSIM_API FLakeData
{
	// Guest faces run with the navigable side to starboard.
	struct FGuestFace { FVector2D A, B; FString Name; };
	TArray<FGuestFace> GuestQuay;
	const FGuestFace* NearestGuestFace(FVector2D Here, double Range) const;
	enum class EBerth { Away, Bank, Approach, Align, Slow, Unsafe, Ready };
	EBerth GuestBerth(const Sailing::FBoatModel& Boat, std::vector<Sailing::FMooringLine>* Out = nullptr) const;
	static FString BerthHint(EBerth State);
	static int PierBays(double Length) { return FMath::Max(1, FMath::RoundToInt(Length / 4.5)); }
	FVector2D NorthBiminiBend() const;
	bool Load(const FString& Directory, const FString& Name);
	bool IsLoaded() const { return Terrain.IsValid(); }

	/** Obstacles for the boat: dock edges and bridge decks (clearance below the deck, a mast cannot pass). */
	void BuildObstacles();
	/** Graphics G6: reads <Name>.houses (Tools/terrain/build_houses.py) into Houses. */
	void LoadHouses(const FString& Path);
	/** Graphics G6: reads <Name>.crowns (Tools/terrain/build_crowns.py) into Crowns. */
	void LoadCrowns(const FString& Path);
	/** Graphics G7: reads <Name>.piers (Tools/coast/build_piers.py): decks, riprap, inferred walkways, moored boats. OSM piers
	 *  that a lidar deck covers are dropped (the deck has the measured height). */
	void LoadPiers(const FString& Path);

	FString LakeName;
	Sailing::FLakeTerrain Terrain;
	std::vector<Sailing::FObstacleSegment> Obstacles;
	/** #498: Obstacles' indices on a ObstacleBucketM grid by each segment's footprint (its radius plus ObstacleBucketReachM:
	 *  the chase camera's widest look, a bridge deck's drawn margin), built with them. */
	TMap<FIntPoint, TArray<int32>> ObstacleBuckets;
	static constexpr double ObstacleBucketM = 50.0;
	static constexpr double ObstacleBucketReachM = 10.0;
	/** The obstacles whose footprint reaches the cell of (X, Y); null when none do. */
	const TArray<int32>* ObstaclesNear(double X, double Y) const
	{
		return ObstacleBuckets.Find(FIntPoint(FMath::FloorToInt32(X / ObstacleBucketM), FMath::FloorToInt32(Y / ObstacleBucketM)));
	}
	TArray<FLaunchSpot> LaunchSpots;
	TArray<FLakeDock> Docks;
	/** Graphics G7: the lidar decks and the moored boats (<Name>.piers). */
	TArray<FLakeDeck> Decks;
	TArray<FMooredBoat> MooredBoats;
	/** Visual V6: the club's marina (rows, slips, piers, breakwater, buildings), when <Name>.marina.json exists. */
	FMarina Marina;
	TArray<FLakeBridge> Bridges;
	TArray<FLakeBuilding> Buildings;
	/** Graphics G6: the G2 houses, when <Name>.houses exists (the shore's buildings drawn from them instead of Buildings). */
	TArray<FLakeHouse> Houses;
	/** Graphics G6: the G2 lidar tree crowns, when <Name>.crowns exists (PlaceCrownTrees). */
	TArray<FLakeCrown> Crowns;
	TArray<TPair<FString, FVector2D>> Checkpoints;
	double PoolFeet = 0.0;
	/** The most recent gauge reading baked in (feet, same datum as the pool) and its date (YYYY-MM-DD). */
	double LevelFeet = 0.0;
	FString LevelDate;
	TArray<uint8> TreeBytes;
	TArray<uint8> CurrentBytes;

	// Coast.
	TArray<FNavaid> Navaids;
	TArray<FLandmark> Landmarks;
	Sailing::FTideModel Tides;
	bool IsTidal() const { return Tides.IsValid(); }
	/** world-marseille: a sea coast with a chart, navaids and the coast's look, tidal or not (Marseille has no tide
	 *  model: under 0.3 m). Chart, navigation HUD, coastal wear and sounds follow this; tides and currents IsTidal(). */
	bool IsCoast() const { return bCoast || IsTidal(); }
	bool bCoast = false;
	/** IALA buoyage region: 'A' (Europe: port red) or 'B' (the Americas: port green). */
	TCHAR Iala = TEXT('B');
	/** The local clock's rule: empty for the machine's own zone (Texas), "Europe/Paris" for central European time. */
	FString TimeZone;
	/** marseille-look: the land's dress (the bake's "land"): empty or "prairie" for Texas (grass, red clay at the water,
	 *  oak woods), "garrigue" for the Mediterranean (scrub over bare limestone, pines, white limestone cliffs). */
	FString Land;
	bool IsGarrigue() const { return Land == TEXT("garrigue"); }
	/** The open sea's usual swell and the strong wind's direction (degrees from), NaN when the world gives none. */
	double SwellFromDeg = std::numeric_limits<double>::quiet_NaN();
	double MistralFromDeg = std::numeric_limits<double>::quiet_NaN();
	/** Named launch spots by role ("home_slip", "anchorage", "gale"): indices into LaunchSpots. */
	TMap<FString, int32> SpotRoles;
	/** Wide World Rendering PR 3: far lights, lit shores, city domes and shipping lanes (<Name>.farlights.json). */
	FFarLightsData FarLights;
	/** Wide World Rendering PR 4: the haze's scale height (m; <= 0: the fog's own 50 m) and the water's far plane (km
	 *  across: 40 on the Texas coast, 60 at Marseille), from the bake's "haze". */
	double FogScaleHeightM = -1.0;
	/** Optional regional atmosphere. Default values preserve existing skies. */
	struct FAtmosphereProfile
	{
		float FairCloudMix = 0.f;
		float DeckVariation = 0.f;
		float AerosolShare = 0.3f;
		float HorizonGlow = 0.f;
	} AtmosphereProfile;
	/** Bank wash, bed clarity, dock shelter and rock turbulence (0..1). */
	FLinearColor ShoreResponse = FLinearColor::Transparent;
	double FarPlaneKm = 40.0;
	/** The sources line for the chart's credit (the bake's "sources.chart"). */
	FString ChartSource;
	double VariationDeg = 0.0;   // magnetic variation, + = east
	double MeanHighWater = 0.0;  // m above the datum
	double Latitude = 32.82, Longitude = -96.50;
	/** Where the map frame sits on the earth (the bake's "projection", else the build script's centre): lat/lon <->
	 *  map metres for anything that persists (docs/geo-anchor). */
	Sailing::FGeoAnchor Anchor;
	FString FileName;            // "RayHubbard", "GalvestonBay", "GulfPassage", "TexasCoast"
	/** World streaming (docs/world-streaming): the heights stream from <FileName>.tiles (FWorldStreamer) instead of one grid. */
	bool bStreamed = false;
	/** A composed world's files read from a member in the same map frame, by kind ("houses", "crowns", "piers", "current"). */
	TMap<FString, FString> Members;
	/** The world whose file of this kind to read (the member's, or this world's own). Baked kit tiles go by it too. */
	FString SourceFor(const TCHAR* Kind) const { const FString* M = Members.Find(Kind); return M ? *M : FileName; }
	bool bOcean = false;         // open sea: the FFT ocean with swell (the Gulf passage)
	// A nonzero radius opts a world into a close approach and anchoring at the final mark.
	double ArrivalRadiusM = 0;
	bool InArrivalArea(FVector2D Position) const;
	bool TrySetBowAnchor(Sailing::FBoatModel& Boat) const;
	TArray<TPair<FString, FVector2D>> Passage; // the passage plan's waypoints, in order

	/** The coast's extras: navaids, landmarks, tides and currents, variation. */
	void LoadCoast(const class FJsonObject& Root, const FString& Directory, const FString& Name);

	/** Default content location of the baked lake. */
	static FString DefaultDirectory();
};

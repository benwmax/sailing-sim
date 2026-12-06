#pragma once

#include "CoreMinimal.h"
#include "GeoAnchor.h"

struct FSailConditions;

/**
 * Graphics G4: what the front end offers (ui-spec.md 2.5), read from the game's own data rather than typed: launch spots
 * from each world's bake (Content/TerrainData/<World>.json), boat figures from the physics configs and reference polars.
 * Only the words (descriptions, taglines, handling ratings) are written here.
 */
namespace SailCatalog
{
	/** A loading still's light and sky, and a session's (LoadingLook): a still shows only for a session of its own look, so
	 *  a fair day never loads under a storm, a grey day or a night session under a sunny noon (Nov 10 audit, findings 1-2). */
	enum class ELoadingLook : uint8
	{
		Day,       // sun 12 deg or more, clear or fair
		LowSun,    // sun under 12 deg (golden hour, the haze warming: docs/graphics-5), clear or fair
		Grey,      // overcast, rain or fog (fog runs as overcast: USailSessionSubsystem::WeatherPresetFor)
		Storm,     // the shelf cloud: the session's sky is Storms
		Night,     // the sun is down (its upper limb under the horizon)
	};

	struct FSpot
	{
		FString Id;                // stable: the bake's "id", or the name made lower-case with dashes (SpotId)
		FString Name, Detail, Tag, StartType;
		double North = 0.0, East = 0.0, Heading = 0.0;
		/** The spot on the earth, from the world's anchor (docs/geo-anchor; rounded to 1e-8 degrees, about a millimetre):
		 *  the save's fallback when a spot id is gone. Shown nowhere yet. */
		double Lat = 0.0, Lon = 0.0;
		double DepthM = -1.0;      // the bake's depth_m (LaunchSpotFits); -1 when it gives none
		double ClearM = -1.0;      // metres of open water to the nearest dock or pier (LaunchSpotClearance); -1 when none
	};

	struct FWorld
	{
		int32 Index = 0;           // the game's world index (0 lake, 1 Galveston Bay)
		FString Id;                // the save's world id (FSailSave::WorldId)
		FString File, Name, Tagline, Description;
		TArray<TPair<FString, FString>> Facts;   // value, label
		TArray<FSpot> Spots;
		double GridNorth = 0.0, GridEast = 0.0, GridHeightM = 1.0, GridWidthM = 1.0;   // the map image's extent
		bool bTidal = false;
		/** The open sea (the bake's "ocean": the FFT ocean and its swell): the ocean-only weather cards (docs/ocean-gale/). */
		bool bOcean = false;
		Sailing::FGeoAnchor Anchor;   // the bake's projection (FLakeData::Anchor without loading the terrain)
		FString MapTexture, CardTexture, TitleTexture;
		TArray<FString> LoadingTextures;
		/** #490: the boat each loading still shows (EBoatType), NoBoat for a sky or water still; parallel to LoadingTextures. */
		TArray<int32> LoadingBoats;
		/** The light and sky each loading still shows (ELoadingLook); parallel to LoadingTextures. A still without one is never
		 *  shown (it could be any weather). */
		TArray<ELoadingLook> LoadingLooks;
		static constexpr int32 NoBoat = -1;
	};

	struct FBoat
	{
		int32 Type = 0;
		FString Name, TypeLine, Description;
		TArray<FString> Flags;
		FString Length, Beam, Draft, Weight, CloseHauled;
		float LengthM = 0.f, BeamM = 0.f, WeightKg = 0.f, CloseHauledKn = 0.f;   // the same as numbers (the showroom's bars)
		float DraftM = 0.f;        // keel or board down (LaunchSpotFits)
		int32 Handling = 3;        // 1 easy .. 5 demanding (a designer rating)
		bool bDinghy = false, bMultihull = false;
		float ReefKn = 18.f, ComfortKn = 12.f;   // the "what to expect" bands
	};

	SAILINGSIM_API const TArray<FWorld>& Worlds();
	SAILINGSIM_API const FWorld& World(int32 Index);
	/** #490: the world's loading stills that suit a session's boat: those showing that boat, else those showing none; empty
	 *  when there is neither (the loading screen goes plain rather than show another boat). Only stills of the session's
	 *  look: the plain screen rather than another weather's still. */
	SAILINGSIM_API TArray<FString> LoadingStills(const FWorld& World, int32 BoatType, ELoadingLook Look = ELoadingLook::Day);
	/** A session's look from its sky and the sun at its start (the date and hour, at the world's latitude). */
	SAILINGSIM_API ELoadingLook LoadingLook(const FSailConditions& Conditions, int32 World);
	SAILINGSIM_API const TCHAR* LoadingLookName(ELoadingLook Look);
	/** The slice build's menus (USailingSettings::SliceOnly): true for what they show; always true outside a slice build. */
	SAILINGSIM_API bool InSliceWorld(int32 Index);
	/** docs/ocean-gale/: whether a world (0 lake, 1 Galveston Bay, 2 the Gulf passage, 3 Marseille, 4 the Texas coast) is
	 *  open sea, where the ocean-only weather (the Ocean gale card) can be chosen. */
	SAILINGSIM_API bool IsOceanWorld(int32 Index);
	SAILINGSIM_API bool InSliceBoat(int32 Type);
	SAILINGSIM_API bool InSliceTier(const FString& TierId);
	/**
	 * docs/lagoon42-remodel-note.md: a boat pulled from the game until she is rebuilt (the Lagoon 42, Bean Dec 4 2026: "does
	 * not look very good"). No menu offers her in any build (the Boat screen's strip, the in-game boat row) and a saved or
	 * carried-over session falls back to the J/22; her physics, models and generators stay, and the dev args
	 * (-SailingBoat=Lagoon, -SailingShowroom) still sail her for the remodel and the tests.
	 */
	SAILINGSIM_API bool IsWithdrawnBoat(int32 Type);
	/** docs/jclass-14/: why a boat can't start from a world's launch spot (too shallow for her keel, LaunchSpotFits), naming the
	 *  spots she can start from; empty when she can. */
	SAILINGSIM_API FString DepthLockReason(int32 WorldIndex, int32 Spot, int32 BoatType);
	/** The Boat screen card's short line for the same case ("Too shallow here", "No room here"); empty when she can start. */
	SAILINGSIM_API FString DepthLockLabel(int32 WorldIndex, int32 Spot, int32 BoatType);
	/** The HUD minimap for a settings world (0 lake, 1 Galveston Bay, 2 the Gulf passage): its texture and grid extent. */
	struct FMiniMap
	{
		FString Texture;
		double GridNorth = 0.0, GridEast = 0.0, GridHeightM = 1.0, GridWidthM = 1.0, SpanM = 3000.0;
	};
	SAILINGSIM_API const FMiniMap& MiniMap(int32 SettingsWorld);
	/** A settings world's launch spot ids (0 lake, 1 Galveston Bay, 2 the Gulf passage), in the bake's order. */
	SAILINGSIM_API const TArray<FString>& SpotIds(int32 SettingsWorld);
	/** A settings world's launch spots (ids, map position, lat/lon) and its anchor, read from the bake header alone. */
	SAILINGSIM_API const TArray<FSpot>& Spots(int32 SettingsWorld);
	SAILINGSIM_API const Sailing::FGeoAnchor& Anchor(int32 SettingsWorld);
	/** "Rush Creek Yacht Club" -> "rush-creek-yacht-club". */
	SAILINGSIM_API FString SpotId(const FString& Name);
	SAILINGSIM_API const TArray<FBoat>& Boats();
	SAILINGSIM_API const FBoat& Boat(int32 Type);
	SAILINGSIM_API FString FeetInches(double Meters);
	/** "What to expect" for the conditions panel (ui-spec.md 5.5). */
	SAILINGSIM_API FString Expect(float WindKn, float GustKn, int32 Sky, float Hour, int32 Month, int32 Day, int32 BoatType, int32 World, bool bRealDay = false);
	/** Sunset (local clock hour) for a date at a world's latitude. */
	SAILINGSIM_API float SunsetHour(int32 Month, int32 Day, int32 World);
	/** The sun's elevation (degrees) at a local clock hour on a date in a world (the place and clock SunsetHour uses). */
	SAILINGSIM_API double SunElevationDeg(float Hour, int32 Month, int32 Day, int32 World);
	SAILINGSIM_API FString ClockText(float Hour);
	SAILINGSIM_API FString MonthName(int32 Month);

	/** W5b: a baked real day (Content/TerrainData/Weather/<date>.wxday, Tools/weather): Lake Ray Hubbard only. */
	struct FRealDay
	{
		FString Date, Title, Summary;
		float StartHour = 15.f;
		int32 Month = 6, Day = 1;
		bool bStorm = false;
	};
	SAILINGSIM_API const TArray<FRealDay>& RealDays();

	/**
	 * Release readiness (docs/licences): the credits screen's text, from CREDITS.md (the single source; staged into the
	 * package by SailingSim.Build.cs). The Unreal Engine notice comes first, then every heading and paragraph in order,
	 * with the Markdown reduced to plain text.
	 */
	enum class ECreditKind : uint8 { Notice, Heading1, Heading2, Heading3, Paragraph, Bullet };
	struct FCreditLine
	{
		ECreditKind Kind = ECreditKind::Paragraph;
		FString Text;
	};
	/** The two notices Epic's EULA (section 7a) wants in a product's credits, with this year in the copyright line. */
	SAILINGSIM_API FString UnrealNotice();
	SAILINGSIM_API FString CreditsPath();
	SAILINGSIM_API TArray<FCreditLine> ParseCredits(const FString& Markdown);
	/** CREDITS.md read now (a few kB), or the notice and a missing-file line. */
	SAILINGSIM_API TArray<FCreditLine> Credits();
	/** The tester build's version line, "<commit> · <date>" (Content/BuildStamp/version.txt, written by
	 *  scripts/windows/friday.ps1 and staged with the build); empty in builds without one (editor and dev runs). */
	SAILINGSIM_API FString BuildStamp();
}

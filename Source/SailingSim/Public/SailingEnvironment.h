#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Async/Future.h"
#include "CloudSky.h"
#include "LensDrops.h"
#include "WetWorld.h"
#include "StormLumen.h"
#include "StormSunShadows.h"
#include "RainV2.h"
#include "SailingEnvironment.generated.h"

class ADirectionalLight;
class ASkyLight;
class ASkyAtmosphere;
class AExponentialHeightFog;
class AVolumetricCloud;
class UStaticMeshComponent;
class UProceduralMeshComponent;
class UMaterialInstanceDynamic;
class UDirectionalLightComponent;
class UMaterialInterface;
class UTexture2D;
struct FPostProcessSettings;
class UPointLightComponent;

/**
 * Turns the weather state into the sky: sun position for the time of day at Lake Ray Roberts (33.4 N),
 * volumetric clouds (coverage, towering storm cells, darkness), haze from visibility, rain around the camera,
 * lightning bolts and flashes. Thunder is scheduled at the speed of sound for the audio.
 */
namespace Sailing { class FSkyline; }

UCLASS()
class SAILINGSIM_API ASailingEnvironment : public AActor
{
	GENERATED_BODY()

public:
	/** Graphics G4: the first cloud weather map has been painted (the loading screen waits for it). */
	bool HasWeatherMap() const { return bHasWeatherMap; }
	/** The far clouds are drawn as they will stay: the sky cache's first panorama is in (or there is no cache, or a storm or
	 *  deck keeps the live clouds on the whole sky). The loading screen waits for it (docs/cloud-popin/). */
	bool IsSkyReady() const { return !bSkyCache || bCacheReady || bCacheSuspended; }
	ASailingEnvironment();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	/** The cloud component's view and shadow sample scales for the current quality tier (CloudTierSampleScales;
	 *  -SailingCloudScale overrides): at BeginPlay and on every quality change, so a tier switch leaves no other tier's
	 *  scales behind (docs/slip-clouds/). */
	void ApplyTierCloudScales();

	/** Sun elevation and azimuth (degrees, azimuth clockwise from +X / north) for a local solar hour. */
	/**
	 * Sun elevation and azimuth (degrees) for a local clock time: the clock hour is turned into apparent solar time
	 * with the longitude, the time zone and the equation of time (solar noon in Galveston on CDT is about 13:07).
	 */
	static void SunPosition(double ClockHour, double DayOfYear, double LatitudeDeg, double LongitudeDeg, double UtcOffsetHours, double& OutElevation, double& OutAzimuth);

	/** The moon's age in days since new moon (0 to 29.53) at a UTC time, from the mean synodic month and a known new moon
	 *  (2000-01-06 18:14 UTC): within about half a day of the almanac. */
	static double MoonAgeDays(double UnixUtc);
	/** Fraction of the moon's disc that is lit (0 new, 1 full). */
	static double MoonIllumination(double AgeDays);
	/** Where the moon is: it trails the sun across the sky by its elongation (rising about 50 minutes later each day), at
	 *  roughly the sun's declination for where the sun will be that far round the ecliptic. Degrees, like SunPosition. */
	static void MoonPosition(double ClockHour, double DayOfYear, double AgeDays, double LatitudeDeg, double LongitudeDeg, double UtcOffsetHours, double& OutElevation, double& OutAzimuth);

	/** A thunderclap reaching the listener: loudness 0..1 (distance) and how long ago it started. */
	// X, Y: the strike (map m). Rise: seconds to full rumble (a distant, unseen roll swells in slowly: feedback #19).
	struct FThunder { float Loudness; float Age; float Duration; float X = 0.f; float Y = 0.f; float Rise = 0.15f; };
	const TArray<FThunder>& GetActiveThunder() const { return Thunder; }
	/** The direct sun reaching the camera through the clouds (0..1) and the physical camera's EV100, for the capture metadata. */
	float GetCloudShade() const { return LastCloudShade; }
	double GetCameraEV() const { return LastCameraEV; }

	/** The scene's post-process settings as this frame left them (photo mode adds its exposure to the metered bias and
	 *  starts its vignette and grain from the look's). */
	const struct FPostProcessSettings* GetSceneLook() const;

	/** 0..1 brightness of the current lightning flash, for the HUD and audio. */
	float GetFlash() const { return Flash; }
	/** No motion blur while rain falls (RainBlur.h, docs/rain-blur/): 1 with no rain, 0 once streaks are drawn round the
	 *  camera, eased over a second. ApplyCameraLook scales the view's blur by it; the capture camera reads it too. */
	float GetRainBlurTerm() const { return RainBlurTerm; }

private:
	void FindSceneActors();
	void UpdateSun(double Hour);
	void DumpExposureSettings(float EV, float Band, float IntoSun);
	void ApplyCameraLook(bool bPhysicalCamera, double CloudDarkness);
	/** Graphics G8: the cinematic look on top of the V1 look (grade LUT, tone curve, bloom, flare, vignette, grain). */
	void ApplyCinematicLook(FPostProcessSettings& PP, double CloudDarkness);
	void UpdateClouds(float DeltaSeconds);
	void UpdateRain(const FVector& CameraPos);
	/** W5b: the storm's rain curtains and rain foot from afar, where the rain field (FStormRain or the radar) says it rains. */
	void UpdateRainCurtains(const FVector& CameraPos, float DeltaSeconds);
	/** docs/rain-sheets: the gust sheets' wind, travel (one clock for the near layers and the far curtains) and depth. */
	void AdvanceRainSheets();
	void UpdateRainWall(const FVector& CameraPos);
	/** docs/waterspouts/: each spout's funnel and spray skirt (WaterspoutVisuals.cpp), rebuilt each frame from the game
	 * mode's spouts (Waterspout.h's shape: FunnelRadiusAt, FunnelOpacityAt, SprayRingRadius). */
	void UpdateWaterspouts(const FVector& CameraPos);
	/** docs/sky-churn/: the storm cloud's churn (M_CloudLayers' Churn) and the scud cards under its deck (StormSky.h). */
	void UpdateStormSky(const FVector& CameraPos, float DeltaSeconds);
	void UpdateSkyVariant();
	void UpdateLightning(float DeltaSeconds, const FVector& CameraPos);
	/** M_Rain's RainColor from the scene's ambient and the limited flash (LightningComfort.h RainGlow). */
	void UpdateRainLight();
	void BuildBolt(const FVector& Ground, float CloudBaseCm);
	/** Visual V5 (Medium and High): paints the weather map on a worker every couple of seconds and drives M_CloudLayers. */
	void UpdateCloudLayers(const FVector& CameraPos);
	/** C2 (the sky cache): the far clouds marched into a panorama a strip per frame (M_CloudCache), shown by the sky dome;
	 *  the live clouds keep only the near ones (CacheSplit, TracingMaxDistance). -SailingNoSkyCache compares. */
	void UpdateSkyCache(const FVector& CameraPos, float DeltaSeconds);
	/** Visual V5: the sky dome's sun disc, night sky, moon and cirrus. Directions are map-frame unit vectors. */
	void UpdateSkyDome(const FVector& SunTrue, const FVector& MoonTrue, float MoonLuminance, float MoonLit, float Night, double UnixUtc);
	/** Visual V5: height fog and volumetric fog from the visibility, the humidity haze and the water body. */
	void UpdateHaze();
	/** Wide World Rendering PR 4, band D: the mountains past the far ring (<World>.skyline) marched from the camera on a
	 *  worker every 500 m into a 2048 x 1 elevation-angle texture the sky dome draws under. -SailingNoSkyline compares. */
	void UpdateSkyline(const FVector& CameraPos);
	UPROPERTY(Transient) TObjectPtr<class UTexture2D> SkylineTex;
	TSharedPtr<class Sailing::FSkyline, ESPMode::ThreadSafe> Skyline;
	TFuture<TArray<float>> PendingSkyline;
	FVector SkylineAt = FVector(1e12);
	bool bSkylinePending = false;

	/** docs/sky-lower-hemisphere: the sky light's lower hemisphere is what the water sends up (its Fresnel reflection of the
	 *  sky plus the body's upwelling, times the sky's mean radiance read back from M_SkyEnvProbe every two seconds), not
	 *  black. Lumen's rays below the horizon miss the water (procedural rings: no distance field or cards) and returned it.
	 *  -SailingNoWaterBounce compares (black, as before). */
	void UpdateLowerHemisphere(double Now);
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SkyProbeMaterial;
	UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> SkyProbeTarget;
	TSharedPtr<struct FSkyProbeReadback, ESPMode::ThreadSafe> SkyProbe;
	double NextSkyProbe = 0.0;
	FLinearColor AppliedLowerHemisphere = FLinearColor(-1.f, -1.f, -1.f);

	UPROPERTY(Transient) TObjectPtr<ADirectionalLight> Sun;
	UPROPERTY(Transient) TObjectPtr<ASkyLight> SkyLightActor;
	UPROPERTY(Transient) TObjectPtr<ASkyAtmosphere> Atmosphere;
	float FogShare = 1.f;   // the visibility's aerosol left to the fog (docs/horizon-sky-colour/)
	UPROPERTY(Transient) TObjectPtr<AExponentialHeightFog> Fog;
	UPROPERTY(Transient) TObjectPtr<AVolumetricCloud> Clouds;
	UPROPERTY(Transient) TObjectPtr<class APostProcessVolume> PostProcess;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CloudMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> CloudLayersMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> CloudCacheMaterial;   // C2: M_CloudCache (a hard reference: cooked)
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> CloudCacheVariant;    // docs/sky-churn/: the cache's compiled variant in use
	bool bSkyUnderside = false;   // docs/sky-churn/: the cloud material in use has the textured underside's code (Ultra; Medium and High under a storm)
	bool bSkyStormSwap = false;   // Medium and High: the sky swaps to the full variant while a storm deck is in play (UpdateSkyVariant)
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SkyLayersFull;    // the two variants it swaps between, loaded at BeginPlay
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SkyLayersChurn;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SkyCacheFull;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SkyCachePlain;
	UPROPERTY(VisibleAnywhere, Category = "Weather") TObjectPtr<UStaticMeshComponent> SkyDome;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SkyMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> CacheMaterial;
	UPROPERTY(Transient) TObjectPtr<class UTextureRenderTarget2D> CacheTargets[2];
	bool bSkyCache = false;
	bool bCacheReady = false;      // a whole panorama has been drawn: the live clouds may hand the far ones over
	bool bCacheSuspended = false;  // a storm or deck: the live clouds draw the whole sky
	bool bCacheNarrowLens = false; // docs/cloud-blocks/: a lens narrow enough that the panorama's knots show (SkyCacheTooCoarse)
	int32 CacheBack = 0;           // the target being drawn
	int32 CacheColumn = 0;         // the next column of the panorama to draw
	double CacheSwapTime = -1e9;   // when the last panorama finished (the dome cross-fades for half a second)
	float CacheColumnCarry = 0.f;
	float CacheTraceKm = 50.f;     // the live clouds' tracing distance before the cache took the far ones
	uint8 CacheTraceMode = 0;      // and how it was measured (EVolumetricCloudTracingMaxDistanceMode)
	float NightDeckFullAtKm = 0.f; // r.VolumetricCloud.DistanceToSampleMaxCount before a night deck shortened it (0: untouched)
	float CacheFullAtKm = 0.f;     // r.VolumetricCloud.DistanceToSampleMaxCount before the cache shortened it (0: untouched)
	double CacheRefreshSeconds = 0.0;  // the last full refresh's time, for the log
	double CacheRefreshStart = 0.0;
	int32 CacheRefreshes = 0;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> LensWaterMaterial;
	UPROPERTY(Transient) TObjectPtr<class UMaterialParameterCollection> WorldCollection; // MPC_World (Visual V6: the wind)
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> LensMaterial;
	FVector LastCameraPos = FVector::ZeroVector;
	/** Feedback #28: the air over the lens, low-passed (a drop's life is not rewritten frame to frame). */
	SailingLens::FLensAir LensAir;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> WeatherMapTexture;
	/** Realism audit 1: each texel's cumulus cell size (FWeatherMap::CumulusTop), R16F like the map. */
	UPROPERTY(Transient) TObjectPtr<UTexture2D> CumulusTopTexture;
	UPROPERTY(VisibleAnywhere, Category = "Weather") TObjectPtr<UPointLightComponent> BoltLight;
	bool bLayeredClouds = false;
	float NightAmount = 0.f; // 0 day .. 1 night (from the sun's elevation, UpdateSun)
	/** Graphics G5: the haze's light relative to a clear midday (the metered exposure's light), and the sun's elevation. */
	float HazeLight = 1.f;
	float LastCloudShade = 1.f;
	double LastCameraEV = 0.0;
	bool bCinematic = false; // Graphics G8: the cinematic look is on (UsesCinematicLook, re-read each sun update)
	bool bTriedLookLoad = false; // the cinematic LUT and bloom kernel were looked up (CinematicLUT, BloomKernel)
	bool bFogDirectionalSaved = false;
	FVector4f SavedFogDirectional = FVector4f(0.f, 0.f, 0.f, 0.f); // the fog's own directional inscattering (exponent, start)
	FLinearColor SavedFogDirectionalColor = FLinearColor::Black;
	UPROPERTY(Transient) TObjectPtr<class UTexture> CinematicLUT;   // /Game/Look/T_CinematicLUT (Tools/look/make_grade_lut.py)
	UPROPERTY(Transient) TObjectPtr<class UTexture2D> BloomKernel;  // /Game/Look/T_BloomKernel (Ultra convolution bloom)
	float SunElevationDeg = 45.f;
	FVector SunDirection = FVector(0.0, 0.0, 1.0); // toward the sun (map frame), for the storm's own shade (rain curtains)
public:
	float GetNightAmount() const { return NightAmount; }
	/** Wet world (docs/wet-world/): how wet the land is now (MPC_World.Wetness), and how many leaves are in the air. */
	const Sailing::FGroundWetness& GetGroundWetness() const { return GroundWet; }
	int32 GetBlownLeafCount() const;
private:
	struct FWeatherMapFrame { Sailing::FWeatherMap Map; TArray<FFloat16> Half; TArray<FFloat16> TopHalf; };
	Sailing::FWeatherMap LastWeatherMap;
	float SunVisibility = 1.f; // smoothed transmittance toward the sun through the clouds (layered clouds)
	/** docs/storm-sun-shadows/: the smoothing starts from the cloud map's first sample (and again after a weather-time jump);
	 *  Fresh tells the sun-shadow rule this frame's value was seeded, not smoothed. */
	bool bSunVisibilitySeeded = false;
	bool bSunVisibilityFresh = false;
	double SunVisibilityWeatherTime = 0.0;
	bool bHasWeatherMap = false;
	TFuture<FWeatherMapFrame> PendingWeatherMap;
	bool bWeatherMapPending = false;
	TWeakObjectPtr<class AWaterSurface> WaterActor;
	double WeatherMapAge = 1e9;
	FVector4f FlashParams = FVector4f(0.f, 0.f, 0.f, 0.f);
	/** Rain v2 (RainV2.h, docs/rain-v2/): up to four rain cylinders round the camera, near to far, each with its own M_Rain
	 *  instance; the quality tier draws the first SailingRain::LayerCount of them (-SailingClassicRain: the old two). */
	UPROPERTY(VisibleAnywhere, Category = "Weather") TArray<TObjectPtr<UStaticMeshComponent>> RainLayers;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> RainMids;
	bool bClassicRain = false;
	// Opt-in continuous rain. Map-space history survives world origin rebasing.
	bool bContinuousRain = false;
	double DropLastTime = -1.0;
	FVector DropLastCamera = FVector::ZeroVector;
	FVector2D DropTravel = FVector2D::ZeroVector;
	FVector2D DropLastWind = FVector2D::ZeroVector;
	double DropGustPhase = 0.0;
	/** -SailingRainLayers=<n> read once in BeginPlay (0: none given; parsing the command line each frame is wasted work). */
	int32 RainLayersOverride = 0;
	/** -SailingRainGain=<f> (diagnostic stills only): multiplies every rain layer's and the drop box's strength. */
	float RainDebugGain = 1.f;
	/** Rain v2 light (RainV2.h StreakLift/StreakVeil; -SailingRainLift=, -SailingRainVeil=, -SailingRainOldBlend), read once. */
	float RainAddLight = 1.f;
	float RainLift = 2.f;
	float RainVeil = 0.3f;
	/** -SailingRainBoldNear: the near layer's first, bolder look (RainV2.h LayerAt). */
	bool bRainBoldNear = false;
	/** RainBlur.h: the rain term (1 dry, 0 in rain) and whether it has taken its first value (a new actor starts at it). */
	bool bRainAfterBlur = false;
	float RainBlurTerm = 1.f;
	bool bRainBlurSeeded = false;
	/** -SailingDebugRain: the sim second last logged (once a second: rain at the camera, layers drawn, their strength). */
	int64 RainDebugSecond = -1;
	/** docs/rain-sheets (RainV2.h FSheetClock): the sheets' travel on the sim clock, the direction they go (map frame, unit,
	 *  downwind), the wind the rain is in (m/s) and the curtains' band depth (CurtainSheetDepth, -1: the old veil). */
	SailingRain::FSheetClock SheetClock;
	double SheetDirX = 1.0;
	double SheetDirY = 0.0;
	double SheetFromRad = 0.0;
	double SheetSpeedMs = 0.0;
	float SheetGustMs = 0.f;
	float CurtainDepth = -1.f;
	float SheetCellA = SailingRain::CurtainCellAM;
	float SheetCellB = SailingRain::CurtainCellBM;
	float SheetBend = SailingRain::CurtainBendM;
	int64 SheetDebugSecond = -1;
	/** Rain v2's drop box (High and Ultra, RainV2.h DropCount): one quad per drop, placed by M_RainDrops. */
	UPROPERTY(VisibleAnywhere, Category = "Weather") TObjectPtr<class UInstancedStaticMeshComponent> RainDrops;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RainDropsMid;
	/** How many layers the tier draws (classic: 2). */
	int32 RainLayersDrawn() const;
	UPROPERTY(VisibleAnywhere, Category = "Weather") TObjectPtr<class UInstancedStaticMeshComponent> RainCurtains;
	/** docs/storm-gloom/: the grey air under the storm's deck seen from ahead, one card on the front (UpdateRainWall). */
	UPROPERTY(VisibleAnywhere, Category = "Weather") TObjectPtr<class UInstancedStaticMeshComponent> RainWall;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RainCurtainMaterial;
	// Cell: its 2 km world cell (I, J packed); Show: 0..1, fading in after it is picked and out after it is dropped (docs/rain-sheets).
	struct FRainCurtain { double X = 0.0, Y = 0.0, Rate = 0.0, Seed = 0.0, Shade = 1.0; uint64 Cell = 0; double Show = 1.0; bool bLeaving = false; };
	/** docs/sky-churn/: the scud cards (M_Scud, loaded at BeginPlay; hidden until the Mac's material rebuild exists). */
	UPROPERTY(VisibleAnywhere, Category = "Weather") TObjectPtr<class UInstancedStaticMeshComponent> ScudCards;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ScudMaterial;
	double ChurnRise = 0.0, ChurnUnderX = 0.0, ChurnUnderY = 0.0;   // SailingStormSky::FChurnClock's state
	double ScudOffsetX = 0.0, ScudOffsetY = 0.0;                    // how far the scud's grid has drifted (m, map frame)
	double ScudPhase = 0.0;                                         // the cards' own slow boil (s, capped)
	float ScudShadeClock = 0.f;
	TMap<uint64, double> ScudShade;                                 // each card's sun through the deck, by its cell (every 0.5 s)
	TArray<FRainCurtain> Curtains;
	float CurtainClock = 0.f;
	bool bCurtainsPicked = false;   // the first pick shows at once (no fade at the start)
	UPROPERTY(VisibleAnywhere, Category = "Weather") TObjectPtr<UProceduralMeshComponent> Bolt;
	/** docs/waterspouts/: one procedural mesh per spout slot (section 0 the funnel, 1 the spray skirt), M_Waterspout. */
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> SpoutMeshes;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> SpoutMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BoltMaterial;
	UPROPERTY(VisibleAnywhere, Category = "Weather") TObjectPtr<UDirectionalLightComponent> FlashLight;
	/** Night: a dim, cool light from high in the sky (moonlight and the glow of the coast's towns). */
	UPROPERTY(VisibleAnywhere, Category = "Weather") TObjectPtr<UDirectionalLightComponent> MoonLight;

	int32 NextStrike = 0;
	float Flash = 0.f;
	/** Lightning comfort (LightningComfort.h): the current flash's peak, when it began on LightningClock (-1: none yet),
	 *  and the clock itself (the sim seconds UpdateLightning has stepped; it only goes forward). */
	float FlashPeak = 0.f;
	double FlashStart = -1.0;
	double LightningClock = 0.0;
	/** The sky light's share of a clear day's (deck, storm darkness, night), set with the sky light; the rain's glow
	 *  follows it (UpdateRainLight). */
	float SceneAmbient = 1.f;
	/** docs/rain-dusk/: the rain's share of its day light at a low sun (LightningComfort.h RainDuskLight), set in UpdateSun;
	 *  1 from 10 degrees up. Only the rain reads it. */
	float RainDuskLight = 1.f;
	float BoltTime = -1.f;
	TArray<FThunder> Thunder;
	struct FPendingThunder { float Delay; float Loudness; float X = 0.f; float Y = 0.f; float Distance = 0.f; };
	TArray<FPendingThunder> PendingThunder;
	double NextRumble = -1.0;   // feedback #19: weather time of the next distant, unseen rumble (-1: not scheduled)
	double LastRumbleCaption = -1e9;   // weather time of the last "Thunder, distant" caption for a rumble
	FRandomStream RumbleRng = FRandomStream(0x5EED7A);   // the rumbles' own draws (the global stream stays reproducible)
	float SunIntensity = 10.f;
	float SkyIntensity = 1.f;
	float FogBaseDensity = 0.02f;
	int32 AppliedCloudShadowSamples = -1;
	/** docs/storm-sun-shadows/: whether the sun casts shadows under a storm deck (UpdateSun). */
	SailingSunShadows::FRule SunShadowRule;
	/** Storm Lumen (docs/storm-lumen/, StormLumen.h): Lumen's diffuse GI is off under the storm deck on High, switched per
	 *  view (the LumenGlobalIllumination show flag); put back in EndPlay. StormLumenRoute is the route that switched it
	 *  off, so the same one switches it back even if -SailingClassicStormLumen changes in between (a bench list). */
	bool bStormLumenOff = false;
	SailingStormLumen::ERoute StormLumenRoute = SailingStormLumen::ERoute::PerView;
	bool bStormLumenOnViewport = false;   // the show flag's console variable was missing: set on the game viewport instead
	void SetStormLumenOff(bool bOff, double CloudDarkness);
	/** Wet world (docs/wet-world/, storm plan item 4): the land wets in the rain where the camera is and dries after it
	 *  (Sailing::FGroundWetness -> MPC_World.Wetness); the plants' motion switch (MPC_World.PlantWind). */
	Sailing::FGroundWetness GroundWet;
	/** The gust waves' run downwind for the plant and tree materials (MPC_World.GustTravel). */
	Sailing::FGustTravel GustRun;
	void UpdateWetWorld(float SimDt, double WindMs);
	/** Blown leaves (BlownLeaves.cpp, docs/wet-world/blown-leaves.md): a gust's burst of leaves off the trees upwind, in a
	 *  box that travels with the camera. Off unless -SailingLeafLook gives a count (or -SailingDebugLeaves). */
	UPROPERTY(Transient) TObjectPtr<class UInstancedStaticMeshComponent> BlownLeafMesh;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BlownLeafMid;
	TArray<Sailing::FLeafPiece> LeafPieces;
	Sailing::FLeafLook LeafLook;
	FRandomStream LeafRng = FRandomStream(0x1EAF5);
	double LeafSpawnDebt = 0.0;
	double LeafTreeDistM = 1e9;     // nearest crowns upwind of the camera (m), refreshed every half second
	double LeafTreeAge = 1e9;
	double LeafBurstNow = 0.0;      // the burst at the box's upwind face (logged)
	double LeafLogAge = 0.0;
	FVector LeafLastCam = FVector::ZeroVector;
	bool bLeavesTried = false;
	bool bLeavesShown = false;
	void UpdateBlownLeaves(const FVector& CamPos, float SimDt, const FVector2D& AirMs);
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	friend struct FStormLumenTestAccess;   // SailingSim.Visual.StormLumen.Actor drives the switch and EndPlay
};

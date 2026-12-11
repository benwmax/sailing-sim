#pragma once

#include "CoreMinimal.h"
#include "SailingSettings.h"

/**
 * Visual V1: the rendering pipeline per quality tier and the physical camera (see docs/visual-1/README.md).
 *
 * Tiers. Low keeps the Phase 8 look and cost (engine scalability Medium: no Lumen, shadow maps, TSR). Medium turns on
 * Lumen with software ray tracing, virtual shadow maps and a temporal upscale; High adds hardware ray tracing for
 * Lumen and renders at native resolution. Ray tracing is compiled in (r.RayTracing, on demand) but only enabled at
 * runtime on High, so the lower tiers pay nothing for it.
 *
 * Camera. On Medium and High exposure follows the light the way a hand-held incident meter does, not the frame: the
 * illuminance at the boat comes from the sun's elevation (clear-sky direct and diffuse), the cloud state, twilight
 * and the moon; EV100 = log2(E / 2.5) (C = 250, ISO 100: 15.5 in full sun, 12-13 under overcast). The eye and the
 * camera adapt only part of the way to gloom, so a storm or the night still reads dark. The scene's lights are not in
 * real lux (the sun is 10), so the metered EV is shifted by a fixed calibration (SceneEVOffset) measured against the
 * Phase 8 auto exposure on a clear noon. The histogram may still move +-0.7 EV around the metered value for framing
 * (into the sun, under the sail).
 */
struct FQualityCVar
{
	const TCHAR* Name;
	float Value;
};

/** The engine scalability level each tier uses (Low = 1, Medium = 2, High = 3). */
SAILINGSIM_API int32 QualityScalabilityLevel(ESailingQuality Quality);

/** The global illumination (Lumen) scalability level per tier: High uses Lumen's High gather with hardware ray
 *  tracing rather than Epic's (Epic's final gather costs 5.5 ms at native on the M5 Pro; see docs/visual-1). */
SAILINGSIM_API int32 QualityGIScalabilityLevel(ESailingQuality Quality);

/** Every console variable a tier sets (ApplyQualitySettings applies them after the scalability level). */
SAILINGSIM_API TArray<FQualityCVar> QualityCVars(ESailingQuality Quality);

/** Measuring (docs/far-grain-tests/): -SailingCVars="<name>=<value>;<name>=<value>" sets any console variables after the
 *  tier's, for A/B stills of tier settings that have no switch of their own (the water's reflection resolution, the
 *  clouds' reflection samples). Pairs split on ';', name and value trimmed; a pair without '=' or with an empty side is
 *  dropped. The first -SailingCVars on the line wins. Some cvars are rewritten later and won't hold: the cloud view and
 *  shadow sample caps and DistanceToSampleMaxCount (ASailingEnvironment, per weather), ShowFlag.LumenGlobalIllumination
 *  on High under a storm deck (r.Lumen.DiffuseIndirect.Allow with -SailingClassicStormLumen: StormLumen.h),
 *  r.ScreenPercentage (High's governor outside the capture mode: use -SailingScreenPct). Never for players. */
SAILINGSIM_API TArray<TPair<FString, FString>> ParseMeasureCVars(const FString& Arg);

/** The volumetric clouds' view-ray sample scale per tier (UVolumetricCloudComponent::ViewSampleCountScale): Ultra 3,
 *  High 0.65 in fair weather (docs/slip-clouds/; 1 under a storm deck), Medium and Low 1. It only takes effect up to
 *  r.VolumetricCloud.ViewRaySampleMaxCount (QualityCVars), so on Ultra the two rise together (docs/cloud-shimmer). */
SAILINGSIM_API float CloudViewSampleScale(ESailingQuality Quality);

/** The volumetric clouds' shadow-ray sample scale per tier (ShadowViewSampleCountScale): Ultra 4, High 0.5
 *  (docs/slip-clouds/), Medium and Low 1. */
SAILINGSIM_API float CloudShadowSampleScale(ESailingQuality Quality);

/** The cloud component's two sample scales a tier starts from (view, shadow): the two above, or 1 and 1 on High with
 *  -SailingFullStormSamples (the comparison run's full samples, as before docs/slip-clouds/). Applied at BeginPlay and on
 *  every quality change (ASailingEnvironment::ApplyTierCloudScales); -SailingCloudScale overrides it there. */
SAILINGSIM_API void CloudTierSampleScales(ESailingQuality Quality, bool bFullStormSamples, float& OutView, float& OutShadow);

/** The cumulus step-depth cap's minimum step (m, M_CloudLayers' CloudCapStepFloor; docs/near-cloud-grain): each near
 *  step's opacity is capped as if the step were at least this long, so a cloud base closes over several steps and its
 *  grain averages out. Ultra 150 m (docs/cloud-shimmer); 0 (the material's default, off) elsewhere. */
SAILINGSIM_API float CloudCapStepFloorM(ESailingQuality Quality);

/** docs/cloud-blocks/: how many screen pixels one knot of the sky cache's panorama spans across, for a view HFovDeg wide
 *  on ViewWidthPx pixels. The dome reads the panorama (CacheWidth texels round the horizon) through a cubic B-spline whose
 *  knots are coarsened to 4096 round from 3 deg up on panoramas wider than that (M_SkyDome, docs/cache-march/), so a
 *  knot is 360 / 4096 deg on both High's 4096 and Ultra's 8192: 2.5 px at 90 deg on 2560 px, 13 px through a 26 deg lens
 *  on 3840. Each knot is one jittered march, so magnified it shows as a grid of soft squares. */
SAILINGSIM_API float SkyCacheKnotPixels(int32 CacheWidth, float HFovDeg, int32 ViewWidthPx);

/** docs/cloud-blocks/: the knot size past which the far clouds are drawn by the live march instead of the panorama
 *  (kSkyCacheMaxKnotPx, 8 px), and back under 7 (a band, so a zoom held at the edge doesn't toggle it). bNow is whether
 *  the cache is set aside now; MaxKnotPx <= 0 never sets it aside (measuring: -SailingSkyCacheMaxKnotPx=0). */
SAILINGSIM_API bool SkyCacheTooCoarse(float KnotPx, bool bNow, float MaxKnotPx);

/** Medium and High use the physical camera and the V1 look; Low keeps the Phase 8 exposure and post. */
SAILINGSIM_API bool UsesPhysicalCamera(ESailingQuality Quality);

/** Graphics G8: whether the cinematic look applies (Medium and above): -SailingCinematic=0|1 decides when given,
 *  otherwise the Settings toggle or photo mode. Capture mode stays neutral unless asked: its stills are compared with
 *  real photographs. */
SAILINGSIM_API bool UsesCinematicLook(ESailingQuality Quality, bool bSettingOn, bool bPhotoMode, bool bCaptureMode);

/** Horizontal illuminance at the water (real lux) from the sun (elevation deg, cloud shade of its direct light 0..1,
 *  cloud darkness 0..1) and the moon (elevation deg, lit fraction 0..1). Twilight follows the civil and nautical
 *  curve below the horizon; a starlit floor of 0.001 lux. */
SAILINGSIM_API double SceneIlluminanceLux(double SunElevationDeg, double CloudShade, double CloudDarkness, double MoonElevationDeg = -90.0, double MoonLit = 0.0);

/** Incident-meter exposure for an illuminance: EV100 = log2(E * 100 / 250). */
SAILINGSIM_API double MeteredEV100(double Lux);

/** The exposure the game sets (EV100 in scene units): the metered EV, moved part of the way back toward the clear-sky
 *  EV for the same sun (no full adaptation to gloom), shifted into scene units and held above the night floor. */
SAILINGSIM_API double CameraEV100(double SunElevationDeg, double CloudShade, double CloudDarkness, double MoonElevationDeg, double MoonLit, double NightFloorEV);

/** The scene-units offset: real EV100 minus the EV100 the scene needs for the same picture (calibrated, see .cpp). */
SAILINGSIM_API double SceneEVOffset();

/**
 * Feedback #24: the grade under a storm deck. The light under the deck is grey (the sky's blue never reaches the lake:
 * Phase 8's blind test), but not colourless and flat: storm photographs keep a cold slate cast in the shadows, deep
 * blacks under the shelf and whites (sails, foam, the hull) that stand out against them. Storm is how far into the gloom
 * (SmoothStep 0.3..0.8 of the cloud darkness, nothing at night); bClassic (-SailingClassicStormGrade) gives the old grade
 * (saturation 1 - 0.7 Storm, the cinematic LUT faded to 0.4, nothing else) for compared stills.
 */
struct FStormGrade
{
	float Saturation = 1.f;          // ColorSaturation's W
	float Contrast = 1.f;            // ColorContrast's W
	FVector4 ShadowGain = FVector4(1.0, 1.0, 1.0, 1.0); // ColorGainShadows: a cold slate cast, shadows only
	FVector4 MidtoneGain = FVector4(1.0, 1.0, 1.0, 1.0); // ColorGainMidtones: the slate cast, gentler, in the middle
	float LutIntensity = 1.f;        // the cinematic LUT's intensity (warm highlights, cool shadows)
	float Vignette = 0.45f;          // the cinematic vignette
	float WhiteTempOffset = 0.f;     // K added to the V1 look's white balance (lower is cooler)
};
SAILINGSIM_API float StormGradeAmount(double CloudDarkness, double Night);
SAILINGSIM_API FStormGrade StormGradeFor(float Storm, bool bClassic);
/**
 * docs/ocean-grade/ (storm plan O5): at sea the storm grade takes the water's colour with it (the turquoise of broken
 * water, the green in a wave's face; real gale footage keeps them). Three looks for Bean to pick from stills, sea worlds
 * only (the lake's grade never changes): 0 (A) today's grade; 1 (B) the sea keeps more colour (saturation 1 - 0.45 Storm,
 * not 0.6); 2 (C) as B, and whites stay white (the deck's cooler white balance cut to a third: the slate cast stays in the
 * shadows, where ShadowGain puts it). Off (0) until Bean picks: sailing.OceanGrade or -SailingOceanGrade=0|1|2.
 */
SAILINGSIM_API FStormGrade StormGradeFor(float Storm, bool bClassic, int32 OceanLook);
/** The ocean look in force: 0 off the open sea (bOcean false) whatever the setting, else sailing.OceanGrade (0..2). */
SAILINGSIM_API int32 OceanGradeLook(bool bOcean);

#include "VisualPipeline.h"
#include "BenchRunner.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HAL/IConsoleManager.h"

namespace
{
	// Calibrated on a clear noon at Ray Hubbard (Visual V1): the Phase 8 histogram exposure of the beam8 view, matched
	// by mean screen luminance with -SailingEV. See docs/visual-1/README.md.
	constexpr double kSceneEVOffset = 14.1;
	// How far the exposure follows the light into gloom: 1 = a camera's meter (a storm comes out mid-grey), 0 = fixed.
	constexpr double kGloomAdaptation = 0.1;
	// Ultra audit 2 (docs/shade-exposure/): how far it follows a passing cloud's shadow under a fair sky. A camera's auto
	// exposure (and the eye, within seconds) opens nearly all the way for a cumulus's shadow, which takes two stops of the
	// direct sun; at the gloom's tenth the whole frame went 1.8 stops dark and shaded faces to black. Most of the way, so
	// the shadow still reads as one.
	constexpr double kShadeAdaptation = 0.8;
}

int32 QualityScalabilityLevel(ESailingQuality Quality)
{
	return Quality == ESailingQuality::Low ? 1 : (Quality == ESailingQuality::Medium ? 2 : (Quality == ESailingQuality::High ? 3 : 4));
}

int32 QualityGIScalabilityLevel(ESailingQuality Quality)
{
	return Quality == ESailingQuality::Low ? 1 : (Quality == ESailingQuality::Ultra ? 3 : 2);
}

float CloudViewSampleScale(ESailingQuality Quality)
{
	// High 0.65 (docs/slip-clouds/): the fair-weather march's view samples, which put the marina slip view back over its 45
	// fps floor with the shadow cut below; the storm-adaptive code eases it back to 1 under a storm deck.
	return Quality == ESailingQuality::Ultra ? 3.f : (Quality == ESailingQuality::High ? 0.65f : 1.f);
}

float CloudShadowSampleScale(ESailingQuality Quality)
{
	// High 0.5 (docs/slip-clouds/), the storm's own cut (docs/storm-high/) now in fair weather too; Ultra 4.
	return Quality == ESailingQuality::Ultra ? 4.f : (Quality == ESailingQuality::High ? 0.5f : 1.f);
}

void CloudTierSampleScales(ESailingQuality Quality, bool bFullStormSamples, float& OutView, float& OutShadow)
{
	const bool bFull = bFullStormSamples && Quality == ESailingQuality::High;
	OutView = bFull ? 1.f : CloudViewSampleScale(Quality);
	OutShadow = bFull ? 1.f : CloudShadowSampleScale(Quality);
}

float CloudCapStepFloorM(ESailingQuality Quality)
{
	return Quality == ESailingQuality::Ultra ? 150.f : 0.f;
}

float SkyCacheKnotPixels(int32 CacheWidth, float HFovDeg, int32 ViewWidthPx)
{
	if (CacheWidth <= 0 || HFovDeg <= 0.f || ViewWidthPx <= 0) return 0.f;
	// M_SkyDome's knots: tsz /= 1 + saturate(tsz.x / 4096 - 1) above 3 deg (where a cumulus base 1.2 km up is nearer than
	// about 23 km, the distances a narrow lens frames).
	const float Knots = float(CacheWidth) / (1.f + FMath::Clamp(float(CacheWidth) / 4096.f - 1.f, 0.f, 1.f));
	const float KnotDeg = 360.f / Knots;
	const float PixelDeg = FMath::Min(HFovDeg, 170.f) / float(ViewWidthPx);
	return KnotDeg / PixelDeg;
}

bool SkyCacheTooCoarse(float KnotPx, bool bNow, float MaxKnotPx)
{
	if (MaxKnotPx <= 0.f) return false;
	return bNow ? KnotPx > MaxKnotPx - 1.f : KnotPx > MaxKnotPx;
}

TArray<FQualityCVar> QualityCVars(ESailingQuality Quality)
{
	TArray<FQualityCVar> V;
	const bool bLow = Quality == ESailingQuality::Low, bUltra = Quality == ESailingQuality::Ultra;
	const bool bHigh = Quality == ESailingQuality::High || bUltra;   // Ultra has everything High has, and more
	// Volumetric clouds are the most expensive part of the sky: cap their ray-march samples per tier.
	// Feedback #22 (docs/cloud-shimmer): Ultra's cap is 320 with a view scale of 3 (CloudViewSampleScale: 96 x 3 = 288
	// asked). At 160 the cap clipped the old scale of 2 (192 asked). On the Mac sweep this alone cut the cumulus's
	// frame-to-frame shimmer by about a quarter.
	V.Add({ TEXT("r.VolumetricCloud.ViewRaySampleMaxCount"), bLow ? 48.f : (bUltra ? 320.f : (bHigh ? 80.f : 72.f)) });
	V.Add({ TEXT("r.VolumetricCloud.ReflectionRaySampleMaxCount"), bUltra ? 48.f : (bHigh ? 24.f : 16.f) });
	// W5a: the march fitted to the cloud. Rays shorter than this (km) get proportionally fewer samples, so with the engine's
	// 15 km every near ray stepped about 94 m whatever the slab, and the material had to cap each step's opacity (cotton
	// edges) or grain. On Ultra (a GPU frame half the CPU's) near rays keep all their samples: 3 km over 160 samples is
	// 19 m steps under a cumulus deck, and the per-step cap (step-relative) stops binding there.
	if (bUltra) V.Add({ TEXT("r.VolumetricCloud.DistanceToSampleMaxCount"), 3.f });
	// Graphics G1: Ultra traces the clouds at half resolution (mode 1) instead of a quarter rebuilt over frames (mode 0):
	// the cleanest edges, about four times the tracing (a desktop GPU's budget, not the Mac's).
	V.Add({ TEXT("r.VolumetricRenderTarget.Mode"), bUltra ? 1.f : 0.f });
	// Graphics G1: the reconstruction that kept the grain: bilinear upsampling with jitter keeping the closest sample (3)
	// and the reprojected history clamped to the new samples' neighbourhood measured 60% less high-frequency noise in a
	// storm sky than the defaults (bilateral, unclamped), with no halo on the rig against the sky.
	if (!bLow)
	{
		V.Add({ TEXT("r.VolumetricRenderTarget.UpsamplingMode"), 3.f });
		V.Add({ TEXT("r.VolumetricRenderTarget.ReprojectionBoxConstraint"), 1.f });
	}
	// Visual V5: the volumetric fog that carries the sun's shafts is coarse on Medium, finer on High. (Longer strides
	// through empty sky, r.VolumetricCloud.StepSizeOnZeroConservativeDensity, sparkled: left at 1.)
	V.Add({ TEXT("r.VolumetricFog.GridPixelSize"), bUltra ? 4.f : (bHigh ? 8.f : 16.f) });
	V.Add({ TEXT("r.VolumetricFog.GridSizeZ"), bUltra ? 128.f : (bHigh ? 96.f : 64.f) });
	// docs/storm-cost/: the fog's conservative depth pass only culls froxels behind the scene, and on the Mac it cost more
	// than it saved: 1.2 ms of the storm view's GPU on High, +0.8 fps off with the fog unchanged. Medium and High go
	// without it; Ultra (a desktop GPU) and Low keep the engine's default.
	const bool bMidTier = Quality == ESailingQuality::Medium || Quality == ESailingQuality::High;
	V.Add({ TEXT("r.VolumetricFog.ConservativeDepth"), bMidTier ? 0.f : 1.f });
		// Shadows: virtual shadow maps from Medium up (crisp rig and sail shadows on the deck); Low keeps cascades.
	V.Add({ TEXT("r.Shadow.Virtual.Enable"), bLow ? 0.f : 1.f });
	// Ray tracing is compiled in on demand; only High turns it on, for Lumen's hardware ray tracing.
	V.Add({ TEXT("r.RayTracing.Enable"), bHigh ? 1.f : 0.f });
	V.Add({ TEXT("r.Lumen.HardwareRayTracing"), bHigh ? 1.f : 0.f });
	// Feedback #32: the engine keeps every loaded mesh's last LOD built for ray tracing whether or not the ray-tracing scene
	// uses it ("always resident"). On Galveston that was 88.8 MiB, 86 of it unreferenced: 508 baked shore tiles, 1,202 house
	// tiles, the bridges, the groom cards (Inputs/bench/rt-resident-32, the engine's DumpUnreferencedAlwaysResidentGeometries).
	// With none always resident a mesh is built when the ray-tracing scene first references it and kept in the 400 MB pool.
	V.Add({ TEXT("r.RayTracing.NumAlwaysResidentLODs"), 0.f });
	// Visual V6: MegaLights on High shadows the night's street, dock and waterfront lights (ANightLightsActor) at a fixed
	// cost; Medium lights them unshadowed.
	V.Add({ TEXT("r.MegaLights.EnableForProject"), bHigh ? 1.f : 0.f });
	// Graphics G3: the crew's hair. On the Mac (cards: no strand geometry on its shader platform) the hair voxelization,
	// which lights and shadows strands through each other, costs about 1 ms with the crew in view and adds nothing to
	// cards: off (the helm's-eye view went from 44 to 45 fps on High). Windows keeps it for the strands.
#if PLATFORM_MAC
	V.Add({ TEXT("r.HairStrands.Voxelization"), 0.f });
#endif
	// Single Layer Water (Visual V4, Medium and High): its reflections traced at full resolution (docs/far-grain-tests/, Dec
	// 2026). At half resolution the denoiser's leftovers crawled on the far sea, which is almost all reflection: full
	// resolution cut that frame-to-frame crawl by 30% in the Gulf 28 kn view from 80 m (and 12% at 35 kn on Medium) for
	// 0.9 fps on Medium's storm view (64.3 -> 63.4) and none on High's (46.6).
	V.Add({ TEXT("r.Water.SingleLayer.Reflection.DownsampleFactor"), 1.f });
	// Anti-aliasing and resolution: Medium renders at 67% and upscales temporally; High renders at native.
	// (0 = none, 2 = TAA, 4 = TSR, 5 = SMAA.) MetalFX is not in this engine build; see docs/visual-1/README.md.
	if (!bLow)
	{
		// Ultra (a desktop GPU) takes TSR at native resolution: the cleanest image, too costly on the Mac.
		V.Add({ TEXT("r.AntiAliasingMethod"), bUltra ? 4.f : 2.f });
		V.Add({ TEXT("r.TemporalAA.Upsampling"), 1.f });
		V.Add({ TEXT("r.ScreenPercentage"), bHigh ? 100.f : 67.f });
	}
	return V;
}

TArray<TPair<FString, FString>> ParseMeasureCVars(const FString& Arg)
{
	TArray<TPair<FString, FString>> Out;
	TArray<FString> Pairs;
	Arg.TrimQuotes().ParseIntoArray(Pairs, TEXT(";"), true);
	for (const FString& Pair : Pairs)
	{
		FString Name, Value;
		if (!Pair.Split(TEXT("="), &Name, &Value)) continue;
		Name.TrimStartAndEndInline();
		Value.TrimStartAndEndInline();
		if (Name.IsEmpty() || Value.IsEmpty()) continue;
		Out.Emplace(Name, Value);
	}
	return Out;
}

bool UsesPhysicalCamera(ESailingQuality Quality)
{
	return Quality != ESailingQuality::Low;
}

bool UsesCinematicLook(ESailingQuality Quality, bool bSettingOn, bool bPhotoMode, bool bCaptureMode)
{
	if (Quality == ESailingQuality::Low)
	{
		return false;
	}
	int32 Arg = -1;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingCinematic="), Arg))
	{
		return Arg != 0;
	}
	return !bCaptureMode && (bSettingOn || bPhotoMode);
}

double SceneIlluminanceLux(double SunElevationDeg, double CloudShade, double CloudDarkness, double MoonElevationDeg, double MoonLit)
{
	double Sun = 0.0;
	if (SunElevationDeg > 0.0)
	{
		const double S = FMath::Sin(FMath::DegreesToRadians(SunElevationDeg));
		// Direct beam through the air mass (Kasten's 1/sin with a floor near the horizon) and the clear-sky diffuse.
		const double Direct = 127500.0 * S * FMath::Exp(-0.21 / FMath::Max(S, 0.03));
		const double Diffuse = 16000.0 * FMath::Pow(S, 0.6);
		Sun = Direct * FMath::Clamp(CloudShade, 0.0, 1.0) + Diffuse * FMath::Lerp(1.0, 0.25, FMath::Clamp(CloudDarkness, 0.0, 1.0));
	}
	// Twilight: about 400 lux at sunset falling a decade per 2.5 deg (civil twilight ends near 3 lux, nautical near 0.01).
	const double Twilight = SunElevationDeg > -18.0 ? FMath::Pow(10.0, 2.6 + 0.4 * FMath::Min(SunElevationDeg, 0.0)) * (SunElevationDeg > 0.0 ? FMath::Exp(-SunElevationDeg / 2.0) : 1.0) : 0.0;
	const double Moon = MoonElevationDeg > 0.0 ? 0.25 * FMath::Clamp(MoonLit, 0.0, 1.0) * FMath::Sin(FMath::DegreesToRadians(MoonElevationDeg)) : 0.0;
	return Sun + Twilight * FMath::Lerp(1.0, 0.3, FMath::Clamp(CloudDarkness, 0.0, 1.0)) + Moon + 0.001;
}

double MeteredEV100(double Lux)
{
	return FMath::Log2(FMath::Max(Lux, 1e-6) * 100.0 / 250.0);
}

double SceneEVOffset()
{
	return kSceneEVOffset;
}

double CameraEV100(double SunElevationDeg, double CloudShade, double CloudDarkness, double MoonElevationDeg, double MoonLit, double NightFloorEV)
{
	const double Metered = MeteredEV100(SceneIlluminanceLux(SunElevationDeg, CloudShade, CloudDarkness, MoonElevationDeg, MoonLit));
	const double Clear = MeteredEV100(SceneIlluminanceLux(SunElevationDeg, 1.0, 0.0, MoonElevationDeg, MoonLit));
	// Under cloud the exposure opens only part of the way: the gloom stays visible. A storm's or an overcast's sky is dark
	// (CloudDarkness 0.35 and up: the gloom's tenth); under a fair sky the light lost is a cloud's shadow (most of the way).
	// -SailingClassicShadeExposure compares: the gloom's tenth under every sky, as before.
	static SailingArgs::FCachedFlag ClassicArg(TEXT("SailingClassicShadeExposure"));
	const double Adaptation = ClassicArg.Get() ? kGloomAdaptation : FMath::Lerp(kShadeAdaptation, kGloomAdaptation, FMath::SmoothStep(0.1, 0.35, FMath::Clamp(CloudDarkness, 0.0, 1.0)));
	const double Real = Metered + (1.0 - Adaptation) * FMath::Max(Clear - Metered, 0.0);
	return FMath::Max(Real - kSceneEVOffset, NightFloorEV);
}

float StormGradeAmount(double CloudDarkness, double Night)
{
	return FMath::SmoothStep(0.3f, 0.8f, float(CloudDarkness)) * (1.f - FMath::Clamp(float(Night), 0.f, 1.f));
}

FStormGrade StormGradeFor(float Storm, bool bClassic)
{
	const float S = FMath::Clamp(Storm, 0.f, 1.f);
	FStormGrade G;
	if (bClassic)
	{
		G.Saturation = 1.f - 0.7f * S;
		G.LutIntensity = FMath::Lerp(1.f, 0.4f, S);
		return G;
	}
	// Grey, but some colour stays (the boat's livery, the shore's greens read through the gloom); the middle steeper so the
	// shelf's base goes deep and the sails and caps stand out; a slate cast (blue-green over red) in the shadows and,
	// gentler, the middle, so whites stay white; the frame's edges darker. Bean's first stills (Nov 13 2026): kept warm,
	// the lake's brown water went sepia, so the LUT's warm highlights fade as far as before (0.4) and the white balance
	// is 450 K cooler under the deck.
	G.Saturation = 1.f - 0.6f * S;
	G.Contrast = 1.f + 0.18f * S;
	G.ShadowGain = FVector4(1.0 - 0.09 * S, 1.0, 1.0 + 0.07 * S, 1.0);
	G.MidtoneGain = FVector4(1.0 - 0.05 * S, 1.0 - 0.01 * S, 1.0 + 0.04 * S, 1.0);
	G.LutIntensity = FMath::Lerp(1.f, 0.4f, S);
	G.Vignette = FMath::Lerp(0.45f, 0.6f, S);
	G.WhiteTempOffset = -450.f * S;
	return G;
}

FStormGrade StormGradeFor(float Storm, bool bClassic, int32 OceanLook)
{
	FStormGrade G = StormGradeFor(Storm, bClassic);
	if (bClassic || OceanLook <= 0) return G;
	const float S = FMath::Clamp(Storm, 0.f, 1.f);
	G.Saturation = 1.f - 0.45f * S;                    // B and C: the sea keeps more of its colour
	if (OceanLook >= 2) G.WhiteTempOffset = -150.f * S;  // C: whites stay white (the cold cast left to the shadows)
	return G;
}

namespace
{
	int32 GOceanGrade = 0;
	FAutoConsoleVariableRef CVarOceanGrade(TEXT("sailing.OceanGrade"), GOceanGrade,
		TEXT("Storm grade at sea (docs/ocean-grade/): 0 today's (A), 1 keeps more colour (B), 2 also keeps whites white (C). Lake unchanged."));
}

int32 OceanGradeLook(bool bOcean)
{
	static SailingArgs::FOnce ArgOnce;
	if (ArgOnce.Take())
	{
		int32 V = 0;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingOceanGrade="), V)) GOceanGrade = V;
	}
	return bOcean ? FMath::Clamp(GOceanGrade, 0, 2) : 0;
}

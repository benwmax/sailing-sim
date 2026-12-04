#include "Misc/AutomationTest.h"
#include "SailingAudio.h"
#include "GpuSlices.h"
#include "VisualPipeline.h"
#include "Components/VolumetricCloudComponent.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "BoatModel.h"
#include "AutoTrim.h"
#include "SailCloth.h"
#include "CrewPose.h"
#include "CrewMotion.h"
#include "SailingSim.h"
#include "BoatLivery.h"
#include "BoatPacks.h"
#include "SailboatPawn.h"
#include "Engine/SkeletalMesh.h"
#include "Wind.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags VisualFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	float CVarOf(const TArray<FQualityCVar>& Vars, const TCHAR* Name, float Missing = -1.f)
	{
		const FQualityCVar* V = Vars.FindByPredicate([Name](const FQualityCVar& C) { return FCString::Strcmp(C.Name, Name) == 0; });
		return V ? V->Value : Missing;
	}

	// One ProfileGPU row: exclusive and inclusive columns, then the name indented 3 spaces a level.
	FString Row(double InclusiveMs, int32 Depth, const TCHAR* Name)
	{
		return FString::Printf(TEXT("    ┃     0 │ 0.0%% │ 0.000 ms ┃     0 │ 50.0%% │ %.3f ms ┃ %s%s ┃"),
			InclusiveMs, *FString::ChrN(Depth * 3, TEXT(' ')), Name);
	}
}

// Visual V1: each tier sets the pipeline the plan asks for, and Low keeps the Phase 8 renderer.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualTierSettingsTest, "SailingSim.Visual.TierSettings", VisualFlags)
bool FVisualTierSettingsTest::RunTest(const FString& Parameters)
{
	const TArray<FQualityCVar> Low = QualityCVars(ESailingQuality::Low), Med = QualityCVars(ESailingQuality::Medium), High = QualityCVars(ESailingQuality::High);
	TestEqual(TEXT("Scalability levels 1/2/3"), QualityScalabilityLevel(ESailingQuality::Low) * 100 + QualityScalabilityLevel(ESailingQuality::Medium) * 10 + QualityScalabilityLevel(ESailingQuality::High), 123);
	TestEqual(TEXT("Low: shadow maps, no virtual shadow maps"), CVarOf(Low, TEXT("r.Shadow.Virtual.Enable")), 0.f);
	TestEqual(TEXT("Medium: virtual shadow maps"), CVarOf(Med, TEXT("r.Shadow.Virtual.Enable")), 1.f);
	TestEqual(TEXT("High: virtual shadow maps"), CVarOf(High, TEXT("r.Shadow.Virtual.Enable")), 1.f);
	TestEqual(TEXT("Low: no ray tracing"), CVarOf(Low, TEXT("r.RayTracing.Enable")), 0.f);
	TestEqual(TEXT("Medium: Lumen in software"), CVarOf(Med, TEXT("r.Lumen.HardwareRayTracing")), 0.f);
	TestEqual(TEXT("High: Lumen with hardware ray tracing"), CVarOf(High, TEXT("r.Lumen.HardwareRayTracing")) + CVarOf(High, TEXT("r.RayTracing.Enable")), 2.f);
	TestEqual(TEXT("No ray-tracing geometry kept built unreferenced (feedback #32)"), CVarOf(High, TEXT("r.RayTracing.NumAlwaysResidentLODs")), 0.f);
	TestEqual(TEXT("Low keeps the Phase 8 anti-aliasing (no override)"), CVarOf(Low, TEXT("r.AntiAliasingMethod")), -1.f);
	TestEqual(TEXT("Low keeps the Phase 8 resolution (no override)"), CVarOf(Low, TEXT("r.ScreenPercentage")), -1.f);
	TestTrue(TEXT("Medium renders below native and upscales"), CVarOf(Med, TEXT("r.ScreenPercentage")) >= 50.f && CVarOf(Med, TEXT("r.ScreenPercentage")) < 100.f);
	TestEqual(TEXT("High renders at native"), CVarOf(High, TEXT("r.ScreenPercentage")), 100.f);
	TestNotEqual(TEXT("TSR is off on Medium"), CVarOf(Med, TEXT("r.AntiAliasingMethod")), 4.f);
	TestNotEqual(TEXT("TSR is off on High"), CVarOf(High, TEXT("r.AntiAliasingMethod")), 4.f);
	TestTrue(TEXT("Cloud samples rise with the tier"), CVarOf(Low, TEXT("r.VolumetricCloud.ViewRaySampleMaxCount")) <= CVarOf(Med, TEXT("r.VolumetricCloud.ViewRaySampleMaxCount"))
		&& CVarOf(Med, TEXT("r.VolumetricCloud.ViewRaySampleMaxCount")) <= CVarOf(High, TEXT("r.VolumetricCloud.ViewRaySampleMaxCount")));
	TestTrue(TEXT("Physical camera on Medium and High only"), !UsesPhysicalCamera(ESailingQuality::Low) && UsesPhysicalCamera(ESailingQuality::Medium) && UsesPhysicalCamera(ESailingQuality::High));
	// Graphics G1: Ultra (a desktop GPU) is High and more: Epic scalability, TSR at native, clouds traced at half
	// resolution with the most samples; the Mac tiers keep the quarter-resolution clouds.
	const TArray<FQualityCVar> Ultra = QualityCVars(ESailingQuality::Ultra);
	TestEqual(TEXT("Ultra: Epic scalability (4)"), QualityScalabilityLevel(ESailingQuality::Ultra), 4);
	TestEqual(TEXT("Ultra: hardware Lumen"), CVarOf(Ultra, TEXT("r.Lumen.HardwareRayTracing")), 1.f);
	TestEqual(TEXT("Ultra: TSR"), CVarOf(Ultra, TEXT("r.AntiAliasingMethod")), 4.f);
	TestEqual(TEXT("Ultra: native resolution"), CVarOf(Ultra, TEXT("r.ScreenPercentage")), 100.f);
	TestEqual(TEXT("Ultra: clouds traced at half resolution"), CVarOf(Ultra, TEXT("r.VolumetricRenderTarget.Mode")), 1.f);
	TestEqual(TEXT("High: clouds at quarter resolution"), CVarOf(High, TEXT("r.VolumetricRenderTarget.Mode")), 0.f);
	TestTrue(TEXT("Ultra has the most cloud samples"), CVarOf(Ultra, TEXT("r.VolumetricCloud.ViewRaySampleMaxCount")) > CVarOf(High, TEXT("r.VolumetricCloud.ViewRaySampleMaxCount")));
	// Feedback #22 (docs/cloud-shimmer): Ultra's view-ray scale must not be clipped by the cap. 160 samples at a scale of 2
	// already met the cap, so the scale and the cap rise together (320 at 3); the near step cap's floor goes to 150 m.
	// Every other tier keeps the engine's scale and the material's default (no floor).
	TestEqual(TEXT("Ultra: 320 cloud samples"), CVarOf(Ultra, TEXT("r.VolumetricCloud.ViewRaySampleMaxCount")), 320.f);
	TestEqual(TEXT("Ultra: cloud view sample scale 3"), CloudViewSampleScale(ESailingQuality::Ultra), 3.f);
	TestTrue(TEXT("Ultra: the sample cap doesn't clip the view scale (base x scale <= cap)"),
		UVolumetricCloudComponent::BaseViewRaySampleCount * CloudViewSampleScale(ESailingQuality::Ultra) <= CVarOf(Ultra, TEXT("r.VolumetricCloud.ViewRaySampleMaxCount")));
	TestEqual(TEXT("Ultra: cumulus step cap floor 150 m"), CloudCapStepFloorM(ESailingQuality::Ultra), 150.f);
	TestEqual(TEXT("High: 80 cloud samples (unchanged)"), CVarOf(High, TEXT("r.VolumetricCloud.ViewRaySampleMaxCount")), 80.f);
	TestEqual(TEXT("Medium: 72 cloud samples (unchanged)"), CVarOf(Med, TEXT("r.VolumetricCloud.ViewRaySampleMaxCount")), 72.f);
	// docs/slip-clouds/: High's fair-weather clouds march at view 0.65 and shadow 0.5 (the slip view's 45 fps floor); Ultra
	// keeps 3 and 4, Medium and Low 1 and 1.
	TestEqual(TEXT("High: cloud view sample scale 0.65"), CloudViewSampleScale(ESailingQuality::High), 0.65f);
	TestEqual(TEXT("High: cloud shadow sample scale 0.5"), CloudShadowSampleScale(ESailingQuality::High), 0.5f);
	TestEqual(TEXT("Ultra: cloud shadow sample scale 4"), CloudShadowSampleScale(ESailingQuality::Ultra), 4.f);
	// A tier switch applies the new tier's pair (ApplyTierCloudScales on every quality change): High -> Medium -> Ultra.
	{
		float V = 0.f, Sh = 0.f;
		CloudTierSampleScales(ESailingQuality::High, false, V, Sh);
		TestTrue(TEXT("Switch: High 0.65 / 0.5"), FMath::IsNearlyEqual(V, 0.65f) && FMath::IsNearlyEqual(Sh, 0.5f));
		CloudTierSampleScales(ESailingQuality::Medium, false, V, Sh);
		TestTrue(TEXT("Switch: then Medium 1 / 1"), FMath::IsNearlyEqual(V, 1.f) && FMath::IsNearlyEqual(Sh, 1.f));
		CloudTierSampleScales(ESailingQuality::Ultra, false, V, Sh);
		TestTrue(TEXT("Switch: then Ultra 3 / 4"), FMath::IsNearlyEqual(V, 3.f) && FMath::IsNearlyEqual(Sh, 4.f));
		CloudTierSampleScales(ESailingQuality::High, true, V, Sh);
		TestTrue(TEXT("-SailingFullStormSamples on High: 1 / 1"), FMath::IsNearlyEqual(V, 1.f) && FMath::IsNearlyEqual(Sh, 1.f));
		CloudTierSampleScales(ESailingQuality::Ultra, true, V, Sh);
		TestTrue(TEXT("-SailingFullStormSamples leaves Ultra 3 / 4"), FMath::IsNearlyEqual(V, 3.f) && FMath::IsNearlyEqual(Sh, 4.f));
	}
	for (ESailingQuality Q : { ESailingQuality::Low, ESailingQuality::Medium })
	{
		TestEqual(TEXT("Medium and Low: cloud shadow sample scale 1"), CloudShadowSampleScale(Q), 1.f);
	}
	for (ESailingQuality Q : { ESailingQuality::Low, ESailingQuality::Medium, ESailingQuality::High })
	{
		if (Q != ESailingQuality::High) TestEqual(TEXT("Medium and Low: cloud view sample scale 1"), CloudViewSampleScale(Q), 1.f);
		TestEqual(TEXT("Below Ultra: no cumulus step cap floor"), CloudCapStepFloorM(Q), 0.f);
	}
	for (const TArray<FQualityCVar>* Tier : { &High, &Ultra })
	{
		for (const FQualityCVar& C : *Tier)
		{
			TestNotNull(FString::Printf(TEXT("%s exists in this engine"), C.Name), IConsoleManager::Get().FindConsoleVariable(C.Name));
		}
	}
	return true;
}

/**
 * docs/cloud-blocks/: the sky cache's panorama knots on screen. At playing views a knot is a few pixels and the dome's
 * spline hides it; through the film tripod's 26 deg lens on 3840 px it is 13 px and the far clouds showed it as a grid of
 * soft squares, so past 8 px the live clouds draw the whole sky (back under 7). The band sits above every Settings FOV on
 * screens up to 3840 px (the Mac's Retina 3456 too), so a player who zooms in and back out always gets the cache back.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualSkyCacheLensTest, "SailingSim.Visual.SkyCacheLens", VisualFlags)
bool FVisualSkyCacheLensTest::RunTest(const FString&)
{
	const float High90 = SkyCacheKnotPixels(4096, 90.f, 2560), Ultra90 = SkyCacheKnotPixels(8192, 90.f, 3840);
	const float Tripod = SkyCacheKnotPixels(8192, 26.f, 3840), Fov60 = SkyCacheKnotPixels(8192, 60.f, 3840);
	AddInfo(FString::Printf(TEXT("Knot px: High 90 deg 2560 %.2f, Ultra 90 deg 3840 %.2f, 60 deg 3840 %.2f, tripod 26 deg 3840 %.2f"),
		High90, Ultra90, Fov60, Tripod));
	const float Max = 8.f;
	TestTrue(TEXT("High's 4096 and Ultra's 8192 have the same knots (0.088 deg)"), FMath::IsNearlyEqual(SkyCacheKnotPixels(4096, 26.f, 3840), Tripod, 0.01f));
	TestTrue(TEXT("Tripod 26 deg on 3840 px: a knot is 13 px (the crops' grid)"), FMath::IsNearlyEqual(Tripod, 13.0f, 0.1f));
	TestFalse(TEXT("90 deg on 2560: the cache draws"), SkyCacheTooCoarse(High90, false, Max));
	TestFalse(TEXT("90 deg on 3840: the cache draws"), SkyCacheTooCoarse(Ultra90, false, Max));
	TestFalse(TEXT("The narrowest Settings FOV (60) on 3840: the cache draws"), SkyCacheTooCoarse(Fov60, false, Max));
	TestFalse(TEXT("...and comes back there after a zoom (under the band)"), SkyCacheTooCoarse(Fov60, true, Max));
	TestFalse(TEXT("60 deg on the Mac's Retina 3456: comes back after a zoom too"), SkyCacheTooCoarse(SkyCacheKnotPixels(4096, 60.f, 3456), true, Max));
	TestTrue(TEXT("Tripod: the live clouds draw the whole sky"), SkyCacheTooCoarse(Tripod, false, Max));
	TestTrue(TEXT("Inside the band it stays set aside"), SkyCacheTooCoarse(7.5f, true, Max));
	TestFalse(TEXT("...and stays drawn"), SkyCacheTooCoarse(7.5f, false, Max));
	TestFalse(TEXT("Under 7 px it comes back"), SkyCacheTooCoarse(6.9f, true, Max));
	TestFalse(TEXT("0 turns the switch off"), SkyCacheTooCoarse(Tripod, false, 0.f));
	TestEqual(TEXT("No view (nullrhi): 0 px"), SkyCacheKnotPixels(8192, 90.f, 0), 0.f);
	return true;
}

// Visual V1: the incident meter gives the photographers' exposures (sunny 16 = EV 15, overcast 12-13, sunset 7-9,
// full moon about -3), and the camera keeps part of the gloom.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualMeteredExposureTest, "SailingSim.Visual.MeteredExposure", VisualFlags)
bool FVisualMeteredExposureTest::RunTest(const FString& Parameters)
{
	auto Ev = [](double El, double Shade, double Dark, double MoonEl = -90.0, double Lit = 0.0) { return MeteredEV100(SceneIlluminanceLux(El, Shade, Dark, MoonEl, Lit)); };
	const double Noon = Ev(75.0, 1.0, 0.0), Overcast = Ev(75.0, 0.18, 0.5), Afternoon = Ev(30.0, 1.0, 0.0), Sunset = Ev(0.0, 1.0, 0.0), Dusk = Ev(-6.0, 1.0, 0.0), Moon = Ev(-30.0, 1.0, 0.0, 60.0, 1.0);
	TestTrue(FString::Printf(TEXT("Clear noon EV %.1f (sunny 16: 15)"), Noon), Noon > 14.5 && Noon < 16.0);
	TestTrue(FString::Printf(TEXT("Mid-afternoon EV %.1f"), Afternoon), Afternoon > 13.5 && Afternoon < Noon);
	TestTrue(FString::Printf(TEXT("Overcast noon EV %.1f (12 to 13.5)"), Overcast), Overcast > 11.5 && Overcast < 13.5);
	TestTrue(FString::Printf(TEXT("Sunset EV %.1f (7 to 9)"), Sunset), Sunset > 6.5 && Sunset < 9.5);
	TestTrue(FString::Printf(TEXT("End of civil twilight EV %.1f (about 0)"), Dusk), Dusk > -1.5 && Dusk < 1.5);
	TestTrue(FString::Printf(TEXT("Full moon high EV %.1f (about -3)"), Moon), Moon > -4.5 && Moon < -2.0);
	const double Floor = -5.0;
	const double StormCam = CameraEV100(60.0, 0.05, 0.9, -90.0, 0.0, Floor), ClearCam = CameraEV100(60.0, 1.0, 0.0, -90.0, 0.0, Floor);
	const double StormMeter = Ev(60.0, 0.05, 0.9) - SceneEVOffset();
	TestTrue(TEXT("A storm is exposed brighter than the clear day (the camera adapts)"), StormCam < ClearCam);
	TestTrue(TEXT("...but not all the way (the gloom stays)"), StormCam > StormMeter + 0.3);
	TestEqual(TEXT("Night holds the floor"), CameraEV100(-40.0, 1.0, 0.0, -10.0, 0.0, Floor), Floor);
	// Ultra audit 2 (docs/shade-exposure/): under a fair sky, a cumulus's shadow (12% of the beam left) is exposed most of the
	// way up (as a camera's auto exposure would), not left 1.8 stops dark; an overcast (darkness 0.35) keeps the gloom rule.
	const double ShadeMeter = Ev(60.0, 0.12, 0.0) - SceneEVOffset(), ShadeCam = CameraEV100(60.0, 0.12, 0.0, -90.0, 0.0, Floor);
	AddInfo(FString::Printf(TEXT("Cumulus shadow: %.2f stops under the clear day metered; the camera opens %.2f of them"), ClearCam - ShadeMeter, ClearCam - ShadeCam));
	TestTrue(TEXT("A cloud's shadow under a fair sky is exposed most of the way up (the camera opens over 70% of the stops it loses)"),
		ClearCam - ShadeCam > 0.7 * (ClearCam - ShadeMeter) && ShadeCam > ShadeMeter);
	const double OvercastCam = CameraEV100(60.0, 0.18, 0.35, -90.0, 0.0, Floor), OvercastMeter = Ev(60.0, 0.18, 0.35) - SceneEVOffset();
	TestTrue(TEXT("An overcast keeps its gloom (a tenth of the way)"), FMath::IsNearlyEqual(OvercastCam, OvercastMeter + 0.9 * (ClearCam - OvercastMeter), 1e-6));
	return true;
}

// Visual V1: a ProfileGPU dump is summed into the budget slices.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualGpuSlicesTest, "SailingSim.Visual.GpuSlices", VisualFlags)
bool FVisualGpuSlicesTest::RunTest(const FString& Parameters)
{
	const TArray<FString> Dump = {
		TEXT("GPU Profile for Frame 426 - Graphics pipeline 0 - GPU 0"),
		Row(14.0, 0, TEXT("<root>")),
		Row(14.0, 1, TEXT("Frame 426")),
		Row(0.3, 4, TEXT("\"DistanceFields\"")),
		Row(13.6, 4, TEXT("Scene")),
		Row(0.5, 5, TEXT("PrePass DDM_AllOpaqueNoVelocity (Forced by Nanite)")),
		Row(0.4, 6, TEXT("DepthPassParallel")),
		Row(1.1, 5, TEXT("BasePass")),
		Row(0.3, 5, TEXT("LumenSceneLighting")),
		Row(3.0, 5, TEXT("RenderDeferredLighting")),
		Row(2.5, 6, TEXT("DiffuseIndirectAndAO")),
		Row(1.5, 7, TEXT("LumenScreenProbeGather")),
		Row(0.4, 6, TEXT("Lights")),
		Row(4.4, 5, TEXT("VolumetricCloud")),
		Row(0.1, 5, TEXT("ExponentialHeightFog")),
		Row(2.5, 5, TEXT("PostProcessing")),
		Row(1.7, 5, TEXT("ShadowDepths")),
	};
	FGpuSlices S;
	TestTrue(TEXT("Parsed"), ParseProfileGpu(Dump, S));
	TestEqual(TEXT("Total is the root"), S.TotalMs, 14.0, 1e-6);
	TestEqual(TEXT("Lumen = scene lighting + diffuse indirect"), S.LumenMs, 0.3 + 2.5, 1e-6);
	TestEqual(TEXT("Base = prepass + base pass + direct lights + shadows"), S.BaseMs, 0.5 + 1.1 + 0.5 + 1.7, 1e-6);
	TestEqual(TEXT("Clouds and fog"), S.CloudsFogMs, 4.5, 1e-6);
	TestEqual(TEXT("Post"), S.PostMs, 2.5, 1e-6);
	TestEqual(TEXT("Other = outside Scene"), S.OtherMs, 14.0 - 13.6 + (13.6 - (0.5 + 1.1 + 0.3 + 3.0 + 4.4 + 0.1 + 2.5 + 1.7)), 1e-6);
	TestEqual(TEXT("Water draws in the base pass until V4"), S.WaterMs, 0.0, 1e-9);
	TestEqual(TEXT("Lumen passes named: scene lighting"), S.LumenPasses.FindRef(TEXT("LumenSceneLighting")), 0.3, 1e-6);
	TestEqual(TEXT("Lumen passes named: diffuse indirect"), S.LumenPasses.FindRef(TEXT("DiffuseIndirectAndAO")), 2.5, 1e-6);
	TestEqual(TEXT("Lumen passes named: the gather under it"), S.LumenPasses.FindRef(TEXT("LumenScreenProbeGather")), 1.5, 1e-6);
	TestEqual(TEXT("Lumen passes: only Lumen's"), S.LumenPasses.Num(), 3);
	TestTrue(TEXT("Lumen passes in the JSON"), S.ToJsonField().Contains(TEXT("\"lumen_passes\":{\"DiffuseIndirectAndAO\":2.50,\"LumenSceneLighting\":0.30,\"LumenScreenProbeGather\":1.50}")));
	TestTrue(TEXT("Lumen passes text, largest first"), S.LumenPassesText().StartsWith(TEXT("DiffuseIndirectAndAO 2.50, LumenScreenProbeGather 1.50")));
	TestFalse(TEXT("No Scene, no slices"), ParseProfileGpu({ Row(1.0, 0, TEXT("<root>")) }, S));
	FGpuSlices Sum;
	FGpuSlices A; A.TotalMs = 10.0; A.Frames = 1;
	FGpuSlices B; B.TotalMs = 14.0; B.Frames = 1;
	Sum.Accumulate(A); Sum.Accumulate(B);
	TestEqual(TEXT("Averaged over frames"), Sum.Average().TotalMs, 12.0, 1e-9);
	TestTrue(TEXT("JSON field"), Sum.Average().ToJsonField().StartsWith(TEXT("\"gpu\":{\"frames\":2,\"total_ms\":12.00")));
	return true;
}

// Visual V1: the project renders with Substrate, virtual shadow maps and ray tracing compiled in. Needs a renderer.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualPipelineSmokeTest, "SailingSim.Visual.PipelineSmoke", VisualFlags)
bool FVisualPipelineSmokeTest::RunTest(const FString& Parameters)
{
	if (!FApp::CanEverRender())
	{
		AddInfo(TEXT("Skipped: no renderer (-nullrhi)."));
		return true;
	}
	auto Int = [](const TCHAR* Name) { IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name); return V ? V->GetInt() : -1; };
	TestEqual(TEXT("Substrate"), Int(TEXT("r.Substrate")), 1);
	TestEqual(TEXT("Ray tracing compiled in"), Int(TEXT("r.RayTracing")), 1);
	TestEqual(TEXT("Ray tracing on demand"), Int(TEXT("r.RayTracing.EnableOnDemand")), 1);
	TestEqual(TEXT("Lumen GI"), Int(TEXT("r.DynamicGlobalIlluminationMethod")), 1);
	return true;
}

#if WITH_EDITORONLY_DATA
namespace
{
	/** The canoe body of a hull mesh (the slots IsCanoe accepts) cut at the design waterline Z = 0: its extent, the whole
	 *  mesh's lowest point, and the displaced volume and its centre (m). */
	struct FCanoeMeasure { FBox Canoe = FBox(ForceInit); double MinZ = 1e9, Volume = 0.0; FVector3d CB = FVector3d(0.0); bool bValid = false; };
	FCanoeMeasure MeasureCanoe(UStaticMesh* Mesh, TFunctionRef<bool(FName)> IsCanoe)
	{
		FCanoeMeasure R;
		const FMeshDescription* MD = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
		if (!MD) return R;
		FStaticMeshConstAttributes Attr(*MD);
		const TVertexAttributesConstRef<FVector3f> Pos = Attr.GetVertexPositions();
		const TPolygonGroupAttributesConstRef<FName> Slots = Attr.GetPolygonGroupMaterialSlotNames();
		FVector3d Moment(0.0);
		for (const FTriangleID T : MD->Triangles().GetElementIDs())
		{
			const TArrayView<const FVertexID> V = MD->GetTriangleVertices(T);
			FVector3d P[3];
			for (int32 K = 0; K < 3; ++K)
			{
				P[K] = FVector3d(Pos[V[K]]) / 100.0; // m
				R.MinZ = FMath::Min(R.MinZ, P[K].Z);
			}
			if (!IsCanoe(Slots[MD->GetTrianglePolygonGroup(T)])) continue;
			for (const FVector3d& Q : P) R.Canoe += FVector(Q);
			// Cut at Z = 0 and sum the tetrahedra to the origin (on the cut plane, so the cap adds nothing).
			TArray<FVector3d, TInlineAllocator<4>> Poly;
			for (int32 K = 0; K < 3; ++K)
			{
				const FVector3d& A = P[K], & B = P[(K + 1) % 3];
				if (A.Z <= 0.0) Poly.Add(A);
				if ((A.Z <= 0.0) != (B.Z <= 0.0)) Poly.Add(A + (B - A) * (-A.Z / (B.Z - A.Z)));
			}
			for (int32 K = 1; K + 1 < Poly.Num(); ++K)
			{
				const double Vol = FVector3d::DotProduct(Poly[0], FVector3d::CrossProduct(Poly[K], Poly[K + 1])) / 6.0;
				R.Volume += Vol;
				Moment += Vol * (Poly[0] + Poly[K] + Poly[K + 1]) / 4.0;
			}
		}
		R.CB = FMath::Abs(R.Volume) > 1e-9 ? Moment / R.Volume : FVector3d(0.0);
		R.Volume = FMath::Abs(R.Volume);
		R.bValid = true;
		return R;
	}
}
#endif

// Visual V2: the J/22 model is held to the physics: length, beam and draft within 2 cm of FBoatConfig, and the canoe
// body's centre of buoyancy (its triangles cut at the design waterline) within 2 cm of the hydrostatics'.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualJ22MeshTest, "SailingSim.Visual.J22Mesh", VisualFlags)
bool FVisualJ22MeshTest::RunTest(const FString& Parameters)
{
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Boats/J22/SM_J22_Hull.SM_J22_Hull"));
	if (!TestNotNull(TEXT("SM_J22_Hull is in the project (scripts/make-boat-models.sh)"), Mesh)) return false;
#if WITH_EDITORONLY_DATA
	const FCanoeMeasure M = MeasureCanoe(Mesh, [](FName Slot) { return SailingBoatPacks::IsCanoeSlot(Slot); });
	if (!TestTrue(TEXT("Source mesh"), M.bValid)) return false;
	const Sailing::FBoatConfig C = Sailing::FBoatConfig::J22();
	const Sailing::FBoatModel Physics(C);
	const Sailing::Vec3 PhysCB = Physics.DesignBuoyancyCentre();
	const double Tol = 0.02;
	TestTrue(FString::Printf(TEXT("Length overall %.3f m (physics %.3f)"), M.Canoe.GetSize().X, C.LengthOverall), FMath::Abs(M.Canoe.GetSize().X - C.LengthOverall) < Tol);
	TestTrue(FString::Printf(TEXT("Beam %.3f m (physics %.3f)"), M.Canoe.GetSize().Y, C.Beam), FMath::Abs(M.Canoe.GetSize().Y - C.Beam) < Tol);
	TestTrue(FString::Printf(TEXT("Draft %.3f m (physics %.3f)"), -M.MinZ, C.Draft), FMath::Abs(-M.MinZ - C.Draft) < Tol);
	TestTrue(FString::Printf(TEXT("Canoe body volume %.3f m^3 within 2%% of the physics %.3f"), M.Volume, Physics.DesignDisplacedVolume()),
		FMath::Abs(M.Volume - Physics.DesignDisplacedVolume()) < 0.02 * Physics.DesignDisplacedVolume());
	TestTrue(FString::Printf(TEXT("Centre of buoyancy (%.3f, %.3f, %.3f) within 2 cm of the physics (%.3f, %.3f, %.3f)"), M.CB.X, M.CB.Y, M.CB.Z, PhysCB.X, PhysCB.Y, PhysCB.Z),
		FVector3d::Dist(M.CB, FVector3d(PhysCB.X, PhysCB.Y, PhysCB.Z)) < Tol);
#endif
	// Starboard is +Y (the FBX import keeps Blender's port-is-+Y space as Unreal's), the mesh is Nanite, every slot has its material.
	const UStaticMeshSocket* Stbd = Mesh->FindSocket(TEXT("ChainplateUpper_S"));
	const UStaticMeshSocket* Port = Mesh->FindSocket(TEXT("ChainplateUpper_P"));
	if (TestNotNull(TEXT("Rig sockets"), Stbd) && TestNotNull(TEXT("Rig sockets (port)"), Port))
	{
		TestTrue(TEXT("Starboard chainplate on +Y"), Stbd->RelativeLocation.Y > 50.f && Port->RelativeLocation.Y < -50.f);
	}
	for (const TCHAR* Name : { TEXT("MastStep"), TEXT("ForestayTack"), TEXT("BackstayPlate"), TEXT("JibLead_S"), TEXT("JibWinch_P"), TEXT("Traveler_C"), TEXT("RudderPivot"), TEXT("LazySheetVia") })
	{
		TestNotNull(FString::Printf(TEXT("Socket %s"), Name), Mesh->FindSocket(Name));
	}
	TestTrue(TEXT("Hull is Nanite"), Mesh->IsNaniteEnabled());
	for (const FStaticMaterial& Mat : Mesh->GetStaticMaterials())
	{
		TestTrue(FString::Printf(TEXT("Slot %s has a boat material"), *Mat.MaterialSlotName.ToString()), Mat.MaterialInterface && Mat.MaterialInterface->GetName().StartsWith(TEXT("MI_Boat_")));
	}
	return true;
}

// Boats 10: the hero J/22 (Inputs/j22-hero, imported to /Game/Boats/J22Hero by scripts/import_j22_hero.py) measured as
// J22Mesh measures the game's J/22. The hero is a candidate, not the game's boat yet: misses against J22Mesh's
// tolerances are warnings with the numbers (docs/boats-10), and only what would break it in the game fails: the rig
// sockets the pawn reads, Nanite, and a material on every slot. Skipped (with a warning) where it isn't imported.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualJ22HeroMeshTest, "SailingSim.Visual.J22HeroMesh", VisualFlags)
bool FVisualJ22HeroMeshTest::RunTest(const FString& Parameters)
{
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Boats/J22Hero/SM_J22H_Hull.SM_J22H_Hull"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mesh)
	{
		AddWarning(TEXT("The hero J/22 isn't imported (scripts/import_j22_hero.py); skipped"));
		return true;
	}
#if WITH_EDITORONLY_DATA
	const FCanoeMeasure M = MeasureCanoe(Mesh, [](FName Slot) { return Slot == TEXT("J22H_Hull"); });
	if (!TestTrue(TEXT("Source mesh"), M.bValid)) return false;
	const Sailing::FBoatConfig C = Sailing::FBoatConfig::J22();
	const Sailing::FBoatModel Physics(C);
	const Sailing::Vec3 PhysCB = Physics.DesignBuoyancyCentre();
	const double Tol = 0.02;
	auto Check = [this](bool bOk, const FString& What) { if (bOk) AddInfo(What); else AddWarning(What + TEXT(" (outside J22Mesh's tolerance)")); };
	Check(FMath::Abs(M.Canoe.GetSize().X - C.LengthOverall) < Tol, FString::Printf(TEXT("Length overall %.3f m (physics %.3f)"), M.Canoe.GetSize().X, C.LengthOverall));
	Check(FMath::Abs(M.Canoe.GetSize().Y - C.Beam) < Tol, FString::Printf(TEXT("Beam %.3f m (physics %.3f)"), M.Canoe.GetSize().Y, C.Beam));
	Check(FMath::Abs(-M.MinZ - C.Draft) < Tol, FString::Printf(TEXT("Draft %.3f m (physics %.3f)"), -M.MinZ, C.Draft));
	Check(FMath::Abs(M.Volume - Physics.DesignDisplacedVolume()) < 0.02 * Physics.DesignDisplacedVolume(),
		FString::Printf(TEXT("Canoe body volume %.3f m^3 (physics %.3f)"), M.Volume, Physics.DesignDisplacedVolume()));
	Check(FVector3d::Dist(M.CB, FVector3d(PhysCB.X, PhysCB.Y, PhysCB.Z)) < Tol,
		FString::Printf(TEXT("Centre of buoyancy (%.3f, %.3f, %.3f) (physics %.3f, %.3f, %.3f)"), M.CB.X, M.CB.Y, M.CB.Z, PhysCB.X, PhysCB.Y, PhysCB.Z));
#endif
	const UStaticMeshSocket* Stbd = Mesh->FindSocket(TEXT("ChainplateUpper_S"));
	const UStaticMeshSocket* Port = Mesh->FindSocket(TEXT("ChainplateUpper_P"));
	if (TestNotNull(TEXT("Rig sockets"), Stbd) && TestNotNull(TEXT("Rig sockets (port)"), Port))
	{
		TestTrue(TEXT("Starboard chainplate on +Y"), Stbd->RelativeLocation.Y > 50.f && Port->RelativeLocation.Y < -50.f);
	}
	for (const TCHAR* Name : { TEXT("MastStep"), TEXT("ForestayTack"), TEXT("BackstayPlate"), TEXT("JibLead_S"), TEXT("JibWinch_P"), TEXT("Traveler_C"), TEXT("RudderPivot"), TEXT("LazySheetVia") })
	{
		TestNotNull(FString::Printf(TEXT("Socket %s"), Name), Mesh->FindSocket(Name));
	}
	TestTrue(TEXT("Hull is Nanite"), Mesh->IsNaniteEnabled());
	for (const FStaticMaterial& Mat : Mesh->GetStaticMaterials())
	{
		TestTrue(FString::Printf(TEXT("Slot %s has a material"), *Mat.MaterialSlotName.ToString()), Mat.MaterialInterface && Mat.MaterialInterface->GetName().StartsWith(TEXT("MI_")));
	}
	return true;
}

// Catalina 22 rebuild (docs/c22-12): the rebuilt Catalina 22 (/Game/Boats/C22Hero: Tools/shipkit/catalina22, cut by
// export_game_c22.py, imported by scripts/make-c22-hero.sh) is the player's Catalina 22 once imported, so it is held to her
// physics as J22Mesh holds the J/22: the canoe body (the hull part's paint slots, cut at the design waterline) to the
// physics hull's length and beam and its volume (2%) and centre of buoyancy (2 cm), the draft (her swing keel down) to
// FBoatConfig::Draft, and the rig to the physics' points the game hangs it on: MastStep on MastX, the build's gooseneck on
// (MainLuffX, BoomZ). The sockets the pawn reads must be there, the hull Nanite, the mast not (M_BoatMast bends it), every
// slot a boat material. Not imported, the fleet model stands in (FleetMesh holds it) and this is skipped with a warning.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualC22HeroMeshTest, "SailingSim.Visual.C22HeroMesh", VisualFlags)
bool FVisualC22HeroMeshTest::RunTest(const FString& Parameters)
{
	using namespace Sailing;
	auto Load = [](const TCHAR* Part) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Boats/C22Hero/SM_C22Hero_%s.SM_C22Hero_%s"), Part, Part), nullptr, LOAD_NoWarn | LOAD_Quiet); };
	{
		// The turns the pawn draws her keel and blade by (docs/c22-13), against the rebuild's own: the keel up 59.86 deg about its
		// pin (keel_c22.json keel.pivot, 0.8, -0.37), evenly in the Board, and the blade kicked up 86 deg (blade.kick_up_deg).
		const FBoatConfig C0 = FBoatConfig::Make(EBoatType::Catalina22);
		const FFoilDef* SwingKeel = nullptr;
		const FFoilDef* KickBlade = nullptr;
		for (const FFoilDef& F : C0.Foils)
		{
			if (F.Swing.size() >= 2) SwingKeel = &F;
			if (F.KickUpAngle > 0.0) KickBlade = &F;
		}
		if (TestNotNull(TEXT("Swing keel table"), SwingKeel))
		{
			const double Up = FMath::RadiansToDegrees(ASailboatPawn::KeelSwingTurn(*SwingKeel, 0.0, 0.8, -0.37));
			const double Half = FMath::RadiansToDegrees(ASailboatPawn::KeelSwingTurn(*SwingKeel, 0.5, 0.8, -0.37));
			TestTrue(FString::Printf(TEXT("Keel drawn up %.2f deg (the rebuild's 59.86)"), Up), FMath::Abs(Up - 59.86) < 0.5);
			TestTrue(FString::Printf(TEXT("Keel drawn half up %.2f deg at Board 0.5"), Half), FMath::Abs(Half - 0.5 * Up) < 0.5);
			TestTrue(TEXT("Keel drawn down at Board 1"), FMath::Abs(ASailboatPawn::KeelSwingTurn(*SwingKeel, 1.0, 0.8, -0.37)) < 1e-6);
		}
		if (TestNotNull(TEXT("Kick-up rudder"), KickBlade))
		{
			TestTrue(TEXT("Blade drawn up 86 deg at Kick 1"), FMath::Abs(FMath::RadiansToDegrees(ASailboatPawn::BladeKickTurn(*KickBlade, 1.0)) - 86.0) < 0.01);
		}
	}
	UStaticMesh* Hull = Load(TEXT("Hull"));
	if (!Hull)
	{
		AddWarning(TEXT("The rebuilt Catalina 22 isn't imported (scripts/make-c22-hero.sh); the fleet model stands in. Skipped"));
		return true;
	}
	UStaticMesh* Mast = Load(TEXT("Mast"));
	UStaticMesh* Boom = Load(TEXT("Boom"));
	UStaticMesh* Rudder = Load(TEXT("Rudder"));
	if (!TestNotNull(TEXT("SM_C22Hero_Mast"), Mast) || !TestNotNull(TEXT("SM_C22Hero_Boom"), Boom) || !TestNotNull(TEXT("SM_C22Hero_Rudder"), Rudder)) return false;
	// The swing keel and the blade as parts of their own (docs/c22-13; an older import has them in the hull and rudder).
	UStaticMesh* KeelPart = Load(TEXT("Keel"));
	UStaticMesh* BladePart = Load(TEXT("RudderBlade"));
	const UStaticMeshSocket* PinSocket = Hull->FindSocket(TEXT("KeelPin"));
	const UStaticMeshSocket* BoltSocket = Rudder->FindSocket(TEXT("RudderBolt"));
	const FBoatConfig C = FBoatConfig::Make(EBoatType::Catalina22);
	const FBoatModel Physics(C);
	const double Tol = 0.02;
#if WITH_EDITORONLY_DATA
	const FCanoeMeasure M = MeasureCanoe(Hull, [](FName Slot) { return SailingBoatPacks::IsCanoeSlot(Slot); });
	if (!TestTrue(TEXT("Source mesh"), M.bValid)) return false;
	const FHullShape& H = C.Hulls[0];
	const Vec3 PhysCB = Physics.DesignBuoyancyCentre();
	TestTrue(FString::Printf(TEXT("Length %.3f m (physics hull %.3f)"), M.Canoe.GetSize().X, H.BowX - H.SternX), FMath::Abs(M.Canoe.GetSize().X - (H.BowX - H.SternX)) < Tol);
	TestTrue(FString::Printf(TEXT("Beam %.3f m (physics hull %.3f)"), M.Canoe.GetSize().Y, 2.0 * H.MaxHalfBeam), FMath::Abs(M.Canoe.GetSize().Y - 2.0 * H.MaxHalfBeam) < Tol);
	double Lowest = M.MinZ;
	if (KeelPart && PinSocket) Lowest = FMath::Min(Lowest, PinSocket->RelativeLocation.Z / 100.0 + MeasureCanoe(KeelPart, [](FName) { return false; }).MinZ);
	TestTrue(FString::Printf(TEXT("Draft %.3f m, keel down (physics %.3f)"), -Lowest, C.Draft), FMath::Abs(-Lowest - C.Draft) < Tol);
	// The keel on the physics' pin: its iron's centroid as far from the KeelPin socket keel up as keel down (the pawn turns it
	// about the socket), and the blade's foot down where the physics has it under its bolt.
	if (KeelPart && TestNotNull(TEXT("Hull socket KeelPin"), PinSocket))
	{
		for (const FFoilDef& F : C.Foils)
		{
			if (F.Swing.size() < 2) continue;
			const FVector2d Pin(PinSocket->RelativeLocation.X / 100.0, PinSocket->RelativeLocation.Z / 100.0);
			const FFoilDef::FSwingPoint Up = F.SwingAt(0.0), Down = F.SwingAt(1.0);
			const double RUp = FVector2d::Distance(Pin, FVector2d(Up.MassX, Up.MassZ)), RDown = FVector2d::Distance(Pin, FVector2d(Down.MassX, Down.MassZ));
			TestTrue(FString::Printf(TEXT("KeelPin (%.3f, %.3f) is the physics' pin: the iron %.3f m from it up, %.3f down"), Pin.X, Pin.Y, RUp, RDown), FMath::Abs(RUp - RDown) < 0.01);
		}
	}
	if (BladePart && TestNotNull(TEXT("Rudder socket RudderBolt"), BoltSocket))
	{
		const UStaticMeshSocket* PivotSocket = Hull->FindSocket(TEXT("RudderPivot"));
		for (const FFoilDef& F : C.Foils)
		{
			if (F.KickUp.empty() || !PivotSocket) continue;
			const double FootZ = (PivotSocket->RelativeLocation.Z + BoltSocket->RelativeLocation.Z) / 100.0 + MeasureCanoe(BladePart, [](FName) { return false; }).MinZ;
			TestTrue(FString::Printf(TEXT("Blade's foot %.3f m (physics %.3f)"), FootZ, F.KickAt(0.0).TipZ), FMath::Abs(FootZ - F.KickAt(0.0).TipZ) < Tol);
		}
	}
	TestTrue(FString::Printf(TEXT("Canoe body volume %.3f m^3 within 2%% of the physics %.3f"), M.Volume, Physics.DesignDisplacedVolume()),
		FMath::Abs(M.Volume - Physics.DesignDisplacedVolume()) < 0.02 * Physics.DesignDisplacedVolume());
	TestTrue(FString::Printf(TEXT("Centre of buoyancy (%.3f, %.3f, %.3f) within 2 cm of the physics (%.3f, %.3f, %.3f)"), M.CB.X, M.CB.Y, M.CB.Z, PhysCB.X, PhysCB.Y, PhysCB.Z),
		FVector3d::Dist(M.CB, FVector3d(PhysCB.X, PhysCB.Y, PhysCB.Z)) < Tol);
#endif
	// The rig where the game hangs it: the mast part on MastStep (at the physics' MastX), the boom about the physics' gooseneck.
	if (const UStaticMeshSocket* Step = Hull->FindSocket(TEXT("MastStep")))
	{
		TestTrue(FString::Printf(TEXT("MastStep x %.3f m (physics MastX %.3f)"), Step->RelativeLocation.X / 100.0, C.MastX), FMath::Abs(Step->RelativeLocation.X / 100.0 - C.MastX) < 0.01);
	}
	if (const UStaticMeshSocket* Goose = Hull->FindSocket(TEXT("Gooseneck")))
	{
		const FVector3d G = FVector3d(Goose->RelativeLocation) / 100.0;
		TestTrue(FString::Printf(TEXT("Gooseneck (%.3f, %.3f) m within 2 cm of the physics' (MainLuffX %.3f, BoomZ %.3f)"), G.X, G.Z, C.MainLuffX, C.BoomZ),
			FVector2d::Distance(FVector2d(G.X, G.Z), FVector2d(C.MainLuffX, C.BoomZ)) < Tol);
	}
	// Starboard is +Y, and the sockets the pawn reads (game_c22.json's required_sockets).
	const UStaticMeshSocket* Stbd = Hull->FindSocket(TEXT("ChainplateUpper_S"));
	const UStaticMeshSocket* Port = Hull->FindSocket(TEXT("ChainplateUpper_P"));
	if (TestNotNull(TEXT("Rig sockets"), Stbd) && TestNotNull(TEXT("Rig sockets (port)"), Port))
	{
		TestTrue(TEXT("Starboard chainplate on +Y"), Stbd->RelativeLocation.Y > 50.f && Port->RelativeLocation.Y < -50.f);
	}
	struct FNeed { UStaticMesh* Part; TArray<const TCHAR*> Names; };
	const FNeed Needs[] = {
		{ Hull, { TEXT("MastStep"), TEXT("RudderPivot"), TEXT("ForestayTack"), TEXT("BackstayPlate"), TEXT("ChainplateLower_S"), TEXT("ChainplateLower_P"),
			TEXT("JibLead_S"), TEXT("JibLead_P"), TEXT("JibWinch_S"), TEXT("JibWinch_P"), TEXT("LazySheetVia"), TEXT("Traveler_C"), TEXT("Traveler_S"), TEXT("Gooseneck") } },
		{ Mast, { TEXT("Hounds"), TEXT("MastheadAft"), TEXT("LowerTang"), TEXT("SpreaderTip_S"), TEXT("SpreaderTip_P"), TEXT("MastBase") } },
		{ Boom, { TEXT("Boom_Mainsheet") } },
		{ Rudder, { TEXT("TillerEnd"), TEXT("RudderStock") } } };
	for (const FNeed& Need : Needs)
	{
		for (const TCHAR* Name : Need.Names) TestNotNull(FString::Printf(TEXT("%s: socket %s"), *Need.Part->GetName(), Name), Need.Part->FindSocket(Name));
	}
	// The hounds over the genoa's head, or the game would lower the head to them (SetSail's head height).
	if (const UStaticMeshSocket* Hounds = Mast->FindSocket(TEXT("Hounds")))
	{
		const UStaticMeshSocket* Step = Hull->FindSocket(TEXT("MastStep"));
		const double HoundsZ = ((Step ? double(Step->RelativeLocation.Z) : 0.0) + double(Hounds->RelativeLocation.Z)) / 100.0;
		TestTrue(FString::Printf(TEXT("Hounds %.2f m over the genoa's head %.2f"), HoundsZ, C.JibHeadZ), HoundsZ > C.JibHeadZ - 0.05);
	}
	TestTrue(TEXT("Hull is Nanite"), Hull->IsNaniteEnabled());
	TestFalse(TEXT("Mast is not Nanite (M_BoatMast bends it)"), Mast->IsNaniteEnabled());
	for (UStaticMesh* Part : { Hull, Mast, Boom, Rudder, KeelPart, BladePart })
	{
		if (!Part) continue;
		for (const FStaticMaterial& Mat : Part->GetStaticMaterials())
		{
			TestTrue(FString::Printf(TEXT("%s: slot %s has a boat material"), *Part->GetName(), *Mat.MaterialSlotName.ToString()), Mat.MaterialInterface && Mat.MaterialInterface->GetName().StartsWith(TEXT("MI_Boat_")));
		}
	}
	return true;
}

// Hobie 16 rebuild (docs/hobie16-11): the rebuilt Hobie 16 (/Game/Boats/Hobie16Hero: Tools/shipkit/hobie16, cut by
// export_game_hobie16.py, imported by scripts/make-hobie16-hero.sh) is every Hobie 16 once imported, so it is held to her
// physics as C22HeroMesh holds the Catalina 22: both canoe bodies (the hull part's canoe slots, cut at the design waterline)
// to the physics hulls' length, the published beam, their volume (2%) and centre of buoyancy (2 cm); the kick-up blade's
// foot, down under its pin, to the physics' rudder tip (her draft); MastStep on MastX, the gooseneck on (MainLuffX, BoomZ).
// The sockets the pawn reads must be there (game_hobie16.json's required_sockets), the hull Nanite, the mast not, every slot
// a boat material. The blade kicks up 85 deg, and the tiller crossbar the pawn moves stays on both arms' ends (TillerBarPose)
// over the rudders' travel. Not imported, the fleet model stands in (FleetMesh holds it) and the model's checks are skipped.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualHobie16HeroMeshTest, "SailingSim.Visual.Hobie16HeroMesh", VisualFlags)
bool FVisualHobie16HeroMeshTest::RunTest(const FString& Parameters)
{
	using namespace Sailing;
	auto Load = [](const TCHAR* Part) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Boats/Hobie16Hero/SM_Hobie16Hero_%s.SM_Hobie16Hero_%s"), Part, Part), nullptr, LOAD_NoWarn | LOAD_Quiet); };
	const FBoatConfig C = FBoatConfig::Make(EBoatType::Hobie16);
	int32 KickRudders = 0;
	for (const FFoilDef& F : C.Foils)
	{
		if (F.Role != EFoilRole::Rudder || F.KickUpAngle <= 0.0) continue;
		++KickRudders;
		TestTrue(TEXT("Blade drawn up 85 deg at Kick 1"), FMath::Abs(FMath::RadiansToDegrees(ASailboatPawn::BladeKickTurn(F, 1.0)) - 85.0) < 0.01);
	}
	TestEqual(TEXT("Both rudders kick up"), KickRudders, 2);
	// The crossbar on both arms' ends: the pose against each end turned with its rudder (rudder_hobie16's layout: the stocks
	// 0.935 m out, the arms' ends 0.49 m forward and 5.5 cm inboard of them, the bar's origin 2 cm forward of their line).
	auto CheckBar = [this](const FVector& PortPivot, const FVector& StbdPivot, const FVector& Arm, const FVector& Rest, double MaxDeg, const TCHAR* What)
	{
		const FVector MirrorArm(Arm.X, -Arm.Y, Arm.Z);
		double Worst = 0.0;
		for (int32 Step = -8; Step <= 8; ++Step)
		{
			const double Deg = MaxDeg * Step / 8.0;
			const double A = FMath::DegreesToRadians(Deg);
			FVector Bar;
			double Yaw = 0.0;
			ASailboatPawn::TillerBarPose(PortPivot, StbdPivot, Arm, Rest, A, Bar, Yaw);
			const FRotator Turn(0.0, -Deg, 0.0), BarTurn(0.0, Yaw, 0.0);
			const FVector PortEnd = PortPivot + Turn.RotateVector(Arm), StbdEnd = StbdPivot + Turn.RotateVector(MirrorArm);
			const FVector PortOnBar = Bar + BarTurn.RotateVector(PortPivot + Arm - Rest), StbdOnBar = Bar + BarTurn.RotateVector(StbdPivot + MirrorArm - Rest);
			Worst = FMath::Max(Worst, FMath::Max(FVector::Dist(PortEnd, PortOnBar), FVector::Dist(StbdEnd, StbdOnBar)));
			if (Step == 0)
			{
				TestTrue(FString::Printf(TEXT("%s: the bar at rest where it was built"), What), FVector::Dist(Bar, Rest) < 0.01 && FMath::Abs(Yaw) < 1e-6);
			}
		}
		TestTrue(FString::Printf(TEXT("%s: the crossbar within %.2f cm of both arms' ends over +/-%.0f deg"), What, Worst, MaxDeg), Worst < 1.0);
	};
	CheckBar(FVector(-257.0, -93.5, 0.0), FVector(-257.0, 93.5, 0.0), FVector(49.0, 5.5, 36.65), FVector(-206.0, 0.0, 36.65), C.MaxRudderAngleDeg, TEXT("Layout"));
	UStaticMesh* Hull = Load(TEXT("Hull"));
	if (!Hull)
	{
		AddWarning(TEXT("The rebuilt Hobie 16 isn't imported (scripts/make-hobie16-hero.sh); the fleet model stands in. Model checks skipped"));
		return true;
	}
	UStaticMesh* Mast = Load(TEXT("Mast"));
	UStaticMesh* Boom = Load(TEXT("Boom"));
	UStaticMesh* Rudder = Load(TEXT("Rudder"));
	if (!TestNotNull(TEXT("SM_Hobie16Hero_Mast"), Mast) || !TestNotNull(TEXT("SM_Hobie16Hero_Boom"), Boom) || !TestNotNull(TEXT("SM_Hobie16Hero_Rudder"), Rudder)) return false;
	UStaticMesh* BladePart = Load(TEXT("RudderBlade"));
	UStaticMesh* BarPart = Load(TEXT("TillerBar"));
	UStaticMesh* CarPart = Load(TEXT("Car"));
	TestNotNull(TEXT("SM_Hobie16Hero_RudderBlade"), BladePart);
	TestNotNull(TEXT("SM_Hobie16Hero_TillerBar"), BarPart);
	TestNotNull(TEXT("SM_Hobie16Hero_Car"), CarPart);
	const FBoatModel Physics(C);
	const double Tol = 0.02;
	const UStaticMeshSocket* PivotSocket = Hull->FindSocket(TEXT("RudderPivot"));
	const UStaticMeshSocket* BoltSocket = Rudder->FindSocket(TEXT("RudderBolt"));
#if WITH_EDITORONLY_DATA
	const FCanoeMeasure M = MeasureCanoe(Hull, [](FName Slot) { return SailingBoatPacks::IsCanoeSlot(Slot); });
	if (!TestTrue(TEXT("Source mesh"), M.bValid)) return false;
	double Bow = -1e9, Stern = 1e9;
	for (const FHullShape& H : C.Hulls) { Bow = FMath::Max(Bow, H.BowX); Stern = FMath::Min(Stern, H.SternX); }
	const Vec3 PhysCB = Physics.DesignBuoyancyCentre();
	TestTrue(FString::Printf(TEXT("Length %.3f m (physics hulls %.3f)"), M.Canoe.GetSize().X, Bow - Stern), FMath::Abs(M.Canoe.GetSize().X - (Bow - Stern)) < Tol);
	// (The drawn hulls are the card's: the physics floats each on its two faces averaged, 2.5 cm inside her outboard side:
	// FleetMesh, docs/hobie16-10.)
	TestTrue(FString::Printf(TEXT("Beam %.3f m (published %.2f)"), M.Canoe.GetSize().Y, C.Beam), FMath::Abs(M.Canoe.GetSize().Y - C.Beam) < 0.04);
	TestTrue(FString::Printf(TEXT("Canoe bodies' volume %.4f m^3 within 2%% of the physics %.4f"), M.Volume, Physics.DesignDisplacedVolume()),
		FMath::Abs(M.Volume - Physics.DesignDisplacedVolume()) < 0.02 * Physics.DesignDisplacedVolume());
	TestTrue(FString::Printf(TEXT("Centre of buoyancy (%.3f, %.3f, %.3f) within 2 cm of the physics (%.3f, %.3f, %.3f)"), M.CB.X, M.CB.Y, M.CB.Z, PhysCB.X, PhysCB.Y, PhysCB.Z),
		FVector3d::Dist(M.CB, FVector3d(PhysCB.X, PhysCB.Y, PhysCB.Z)) < Tol);
	if (BladePart && TestNotNull(TEXT("Rudder socket RudderBolt"), BoltSocket) && TestNotNull(TEXT("Hull socket RudderPivot"), PivotSocket))
	{
		const double FootZ = (PivotSocket->RelativeLocation.Z + BoltSocket->RelativeLocation.Z) / 100.0 + MeasureCanoe(BladePart, [](FName) { return false; }).MinZ;
		for (const FFoilDef& F : C.Foils)
		{
			if (F.Role != EFoilRole::Rudder || F.KickUp.empty()) continue;
			TestTrue(FString::Printf(TEXT("Blade's foot %.3f m (physics %.3f)"), FootZ, F.KickAt(0.0).TipZ), FMath::Abs(FootZ - F.KickAt(0.0).TipZ) < Tol);
		}
		TestTrue(FString::Printf(TEXT("Draft %.3f m, blades down (physics %.3f)"), -FootZ, C.Draft), FMath::Abs(-FootZ - C.Draft) < Tol);
	}
#endif
	if (const UStaticMeshSocket* Step = Hull->FindSocket(TEXT("MastStep")))
	{
		TestTrue(FString::Printf(TEXT("MastStep x %.3f m (physics MastX %.3f)"), Step->RelativeLocation.X / 100.0, C.MastX), FMath::Abs(Step->RelativeLocation.X / 100.0 - C.MastX) < 0.01);
	}
	if (const UStaticMeshSocket* Goose = Hull->FindSocket(TEXT("Gooseneck")))
	{
		const FVector3d G = FVector3d(Goose->RelativeLocation) / 100.0;
		TestTrue(FString::Printf(TEXT("Gooseneck (%.3f, %.3f) m within 2 cm of the physics' (MainLuffX %.3f, BoomZ %.3f)"), G.X, G.Z, C.MainLuffX, C.BoomZ),
			FVector2d::Distance(FVector2d(G.X, G.Z), FVector2d(C.MainLuffX, C.BoomZ)) < Tol);
	}
	const UStaticMeshSocket* Stbd = Hull->FindSocket(TEXT("ChainplateUpper_S"));
	const UStaticMeshSocket* Port = Hull->FindSocket(TEXT("ChainplateUpper_P"));
	if (TestNotNull(TEXT("Rig sockets"), Stbd) && TestNotNull(TEXT("Rig sockets (port)"), Port))
	{
		TestTrue(TEXT("Starboard chainplate on +Y"), Stbd->RelativeLocation.Y > 50.f && Port->RelativeLocation.Y < -50.f);
	}
	struct FNeed { UStaticMesh* Part; TArray<const TCHAR*> Names; };
	const FNeed Needs[] = {
		{ Hull, { TEXT("MastStep"), TEXT("RudderPivot"), TEXT("RudderPivot_1"), TEXT("ForestayTack"), TEXT("ChainplateUpper_S"), TEXT("ChainplateUpper_P"), TEXT("JibLead_S"),
			TEXT("JibLead_P"), TEXT("JibWinch_S"), TEXT("JibWinch_P"), TEXT("LazySheetVia"), TEXT("Traveler_C"), TEXT("Traveler_S"), TEXT("Gooseneck"), TEXT("TillerBarMid") } },
		{ Mast, { TEXT("Hounds"), TEXT("MastheadAft") } },
		{ Boom, { TEXT("Boom_Mainsheet"), TEXT("Boom_Clew") } },
		{ Rudder, { TEXT("RudderBolt"), TEXT("TillerBarJoint") } } };
	for (const FNeed& Need : Needs)
	{
		for (const TCHAR* Name : Need.Names) TestNotNull(FString::Printf(TEXT("%s: socket %s"), *Need.Part->GetName(), Name), Need.Part->FindSocket(Name));
	}
	// The crossbar as imported: the pivots, the arm's end and the bar's origin from the sockets the pawn reads.
	const UStaticMeshSocket* Pivot1 = Hull->FindSocket(TEXT("RudderPivot_1"));
	const UStaticMeshSocket* Joint = Rudder->FindSocket(TEXT("TillerBarJoint"));
	const UStaticMeshSocket* Mid = Hull->FindSocket(TEXT("TillerBarMid"));
	if (PivotSocket && Pivot1 && Joint && Mid)
	{
		CheckBar(PivotSocket->RelativeLocation, Pivot1->RelativeLocation, Joint->RelativeLocation, Mid->RelativeLocation, C.MaxRudderAngleDeg, TEXT("Imported"));
	}
	TestTrue(TEXT("Hull is Nanite"), Hull->IsNaniteEnabled());
	TestFalse(TEXT("Mast is not Nanite (M_BoatMast bends it)"), Mast->IsNaniteEnabled());
	TestTrue(TEXT("Mast has its bending spar slot (Aluminium)"), Mast->GetMaterialIndex(TEXT("Aluminium")) >= 0);
	for (UStaticMesh* Part : { Hull, Mast, Boom, Rudder, BladePart, BarPart, CarPart })
	{
		if (!Part) continue;
		for (const FStaticMaterial& Mat : Part->GetStaticMaterials())
		{
			TestTrue(FString::Printf(TEXT("%s: slot %s has a boat material"), *Part->GetName(), *Mat.MaterialSlotName.ToString()), Mat.MaterialInterface && Mat.MaterialInterface->GetName().StartsWith(TEXT("MI_Boat_")));
		}
	}
	return true;
}

// Lagoon 42 rebuild (docs/lagoon42-14): the rebuilt Lagoon 42 (/Game/Boats/Lagoon42Hero: Tools/shipkit/lagoon42, cut by
// export_game_lagoon42.py, imported by scripts/make-lagoon42-hero.sh) is every Lagoon 42 once imported, so it is held to her
// physics (docs/lagoon42-13: the physics hulls are the rebuild's) as Hobie16HeroMesh holds the Hobie: both canoe bodies (the
// hull part's canoe slots, the keels and saildrives aside, cut at the design waterline) to the physics hulls' length, her
// beam, their volume (2%) and centre of buoyancy (2 cm); the keels' foot to her draft and the rudder's foot to the physics
// rudder's; MastStep on MastX, the mast's Gooseneck on (MainLuffX, BoomZ); the wheel's hub at the physics' helm and its rim's
// radius. The sockets the pawn reads must be there (game_lagoon42.json's required_sockets), every part Nanite (her mast
// stands straight), every slot a boat material. Not imported, the fleet model stands in (FleetMesh holds it) and the
// model's checks are skipped.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualLagoon42HeroMeshTest, "SailingSim.Visual.Lagoon42HeroMesh", VisualFlags)
bool FVisualLagoon42HeroMeshTest::RunTest(const FString& Parameters)
{
	using namespace Sailing;
	auto Load = [](const TCHAR* Part) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Boats/Lagoon42Hero/SM_Lagoon42Hero_%s.SM_Lagoon42Hero_%s"), Part, Part), nullptr, LOAD_NoWarn | LOAD_Quiet); };
	UStaticMesh* Hull = Load(TEXT("Hull"));
	if (!Hull)
	{
		AddWarning(TEXT("The rebuilt Lagoon 42 isn't imported (scripts/make-lagoon42-hero.sh); the fleet model stands in. Model checks skipped"));
		return true;
	}
	UStaticMesh* Mast = Load(TEXT("Mast"));
	UStaticMesh* Boom = Load(TEXT("Boom"));
	UStaticMesh* Rudder = Load(TEXT("Rudder"));
	if (!TestNotNull(TEXT("SM_Lagoon42Hero_Mast"), Mast) || !TestNotNull(TEXT("SM_Lagoon42Hero_Boom"), Boom) || !TestNotNull(TEXT("SM_Lagoon42Hero_Rudder"), Rudder)) return false;
	UStaticMesh* WheelPart = Load(TEXT("Wheel"));
	UStaticMesh* InteriorPart = Load(TEXT("Interior"));
	TestNotNull(TEXT("SM_Lagoon42Hero_Wheel"), WheelPart);
	TestNotNull(TEXT("SM_Lagoon42Hero_Interior"), InteriorPart);
	const FBoatConfig C = FBoatConfig::Make(EBoatType::Lagoon42);
	const FBoatModel Physics(C);
	const double Tol = 0.02;
	const UStaticMeshSocket* PivotSocket = Hull->FindSocket(TEXT("RudderPivot"));
#if WITH_EDITORONLY_DATA
	const FCanoeMeasure M = MeasureCanoe(Hull, [](FName Slot) { return SailingBoatPacks::IsCanoeSlot(Slot); });
	if (!TestTrue(TEXT("Source mesh"), M.bValid)) return false;
	double Bow = -1e9, Stern = 1e9;
	for (const FHullShape& H : C.Hulls) { Bow = FMath::Max(Bow, H.BowX); Stern = FMath::Min(Stern, H.SternX); }
	const Vec3 PhysCB = Physics.DesignBuoyancyCentre();
	TestTrue(FString::Printf(TEXT("Length %.3f m (physics hulls %.3f)"), M.Canoe.GetSize().X, Bow - Stern), FMath::Abs(M.Canoe.GetSize().X - (Bow - Stern)) < Tol);
	TestTrue(FString::Printf(TEXT("Beam %.3f m (physics %.2f)"), M.Canoe.GetSize().Y, C.Beam), FMath::Abs(M.Canoe.GetSize().Y - C.Beam) < Tol);
	TestTrue(FString::Printf(TEXT("Canoe bodies' volume %.4f m^3 within 2%% of the physics %.4f"), M.Volume, Physics.DesignDisplacedVolume()),
		FMath::Abs(M.Volume - Physics.DesignDisplacedVolume()) < 0.02 * Physics.DesignDisplacedVolume());
	TestTrue(FString::Printf(TEXT("Centre of buoyancy (%.3f, %.3f, %.3f) within 2 cm of the physics (%.3f, %.3f, %.3f)"), M.CB.X, M.CB.Y, M.CB.Z, PhysCB.X, PhysCB.Y, PhysCB.Z),
		FVector3d::Dist(M.CB, FVector3d(PhysCB.X, PhysCB.Y, PhysCB.Z)) < Tol);
	TestTrue(FString::Printf(TEXT("Draft %.3f m to the keels' foot (physics %.3f)"), -M.MinZ, C.Draft), FMath::Abs(-M.MinZ - C.Draft) < Tol);
	if (TestNotNull(TEXT("Hull socket RudderPivot"), PivotSocket))
	{
		const double FootZ = PivotSocket->RelativeLocation.Z / 100.0 + MeasureCanoe(Rudder, [](FName) { return false; }).MinZ;
		for (const FFoilDef& F : C.Foils)
		{
			if (F.Role != EFoilRole::Rudder) continue;
			const double PhysFoot = F.Params.Center.Z - 0.5 * F.Span();
			TestTrue(FString::Printf(TEXT("Rudder's foot %.3f m (physics %.3f)"), FootZ, PhysFoot), FMath::Abs(FootZ - PhysFoot) < Tol);
			break;
		}
	}
#endif
	if (const UStaticMeshSocket* Step = Hull->FindSocket(TEXT("MastStep")))
	{
		TestTrue(FString::Printf(TEXT("MastStep x %.3f m (physics MastX %.3f)"), Step->RelativeLocation.X / 100.0, C.MastX), FMath::Abs(Step->RelativeLocation.X / 100.0 - C.MastX) < 0.01);
		if (const UStaticMeshSocket* Goose = Mast->FindSocket(TEXT("Gooseneck")))
		{
			const FVector3d G = FVector3d(Step->RelativeLocation + Goose->RelativeLocation) / 100.0;
			TestTrue(FString::Printf(TEXT("Gooseneck (%.3f, %.3f) m within 2 cm of the physics' (MainLuffX %.3f, BoomZ %.3f)"), G.X, G.Z, C.MainLuffX, C.BoomZ),
				FVector2d::Distance(FVector2d(G.X, G.Z), FVector2d(C.MainLuffX, C.BoomZ)) < Tol);
		}
	}
	const UStaticMeshSocket* Stbd = Hull->FindSocket(TEXT("ChainplateUpper_S"));
	const UStaticMeshSocket* Port = Hull->FindSocket(TEXT("ChainplateUpper_P"));
	if (TestNotNull(TEXT("Rig sockets"), Stbd) && TestNotNull(TEXT("Rig sockets (port)"), Port))
	{
		TestTrue(TEXT("Starboard chainplate on +Y"), Stbd->RelativeLocation.Y > 100.f && Port->RelativeLocation.Y < -100.f);
	}
	// The wheel at the port helm (cockpit_lagoon42.json helm.wheel, the physics' kL42Wheel: x -2.03, y -2.4, z 2.5, 0.7 m across).
	if (const UStaticMeshSocket* Hub = Hull->FindSocket(TEXT("WheelHub")))
	{
		TestTrue(FString::Printf(TEXT("Wheel's hub (%.2f, %.2f, %.2f) m at the port helm"), Hub->RelativeLocation.X / 100.0, Hub->RelativeLocation.Y / 100.0, Hub->RelativeLocation.Z / 100.0),
			FVector::Dist(Hub->RelativeLocation, FVector(-203.0, -240.0, 250.0)) < 2.0);
		if (WheelPart)
		{
			if (const UStaticMeshSocket* Rim = WheelPart->FindSocket(TEXT("WheelRim")))
			{
				TestTrue(FString::Printf(TEXT("Wheel's rim %.1f cm from the hub (0.7 m wheel)"), Rim->RelativeLocation.Size()), FMath::Abs(Rim->RelativeLocation.Size() - 33.2) < 1.0);
			}
		}
	}
	struct FNeed { UStaticMesh* Part; TArray<const TCHAR*> Names; };
	const FNeed Needs[] = {
		{ Hull, { TEXT("MastStep"), TEXT("RudderPivot"), TEXT("RudderPivot_1"), TEXT("ForestayTack"), TEXT("ChainplateUpper_S"), TEXT("ChainplateUpper_P"), TEXT("ChainplateLower_S"),
			TEXT("ChainplateLower_P"), TEXT("JibLead_S"), TEXT("JibLead_P"), TEXT("JibWinch_S"), TEXT("JibWinch_P"), TEXT("LazySheetVia"), TEXT("MainsheetBlock"), TEXT("Traveler_C"),
			TEXT("Traveler_S"), TEXT("WheelHub"), TEXT("WheelAxis") } },
		{ Mast, { TEXT("MastBase"), TEXT("Hounds"), TEXT("MastheadAft"), TEXT("LowerTang"), TEXT("SpreaderTip_S"), TEXT("SpreaderTip_P"), TEXT("Gooseneck") } },
		{ Boom, { TEXT("Boom_Mainsheet"), TEXT("Boom_Clew") } } };
	for (const FNeed& Need : Needs)
	{
		for (const TCHAR* Name : Need.Names) TestNotNull(FString::Printf(TEXT("%s: socket %s"), *Need.Part->GetName(), Name), Need.Part->FindSocket(Name));
	}
	for (UStaticMesh* Part : { Hull, Mast, Boom, Rudder, WheelPart, InteriorPart })
	{
		if (!Part) continue;
		TestTrue(FString::Printf(TEXT("%s is Nanite"), *Part->GetName()), Part->IsNaniteEnabled());
		for (const FStaticMaterial& Mat : Part->GetStaticMaterials())
		{
			TestTrue(FString::Printf(TEXT("%s: slot %s has a boat material"), *Part->GetName(), *Mat.MaterialSlotName.ToString()), Mat.MaterialInterface && Mat.MaterialInterface->GetName().StartsWith(TEXT("MI_Boat_")));
		}
	}
	return true;
}

// Visual V7: the other seven boats (Tools/blender/build_fleet.py) are held to their physics like the J/22: the canoe
// bodies' length and beam to the extent of the physics hulls, the draft (hull, keel or board, and the rudders where a
// beach cat has no board) to FBoatConfig::Draft, and the displaced volume (2%) and centre of buoyancy (2 cm) to the
// hydrostatics. Where the config's published LOA or beam differs from its own hull shapes, that is reported, not failed.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualFleetMeshTest, "SailingSim.Visual.FleetMesh", VisualFlags)
bool FVisualFleetMeshTest::RunTest(const FString& Parameters)
{
	using namespace Sailing;
	// The prologue's maxi too (the PC's hero, Tools/boats/maxi): her hull is the exported sections, LOA 30.48, beam 7.2.
	static const TCHAR* Tags[] = { TEXT("J22"), TEXT("Sunfish"), TEXT("ILCA7"), TEXT("Catalina22"), TEXT("Catalina30"), TEXT("Hobie16"), TEXT("Corsair880"), TEXT("Lagoon42"), TEXT("Maxi") };
	for (int32 Type = 1; Type < int32(UE_ARRAY_COUNT(Tags)); ++Type)
	{
		const TCHAR* Tag = Tags[Type];
		auto Load = [Tag](const TCHAR* Part) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Boats/%s/SM_%s_%s.SM_%s_%s"), Tag, Tag, Part, Tag, Part)); };
		UStaticMesh* Hull = Load(TEXT("Hull"));
		UStaticMesh* Rudder = Load(TEXT("Rudder"));
		if (!TestNotNull(FString::Printf(TEXT("SM_%s_Hull (scripts/make-boat-models.sh)"), Tag), Hull) || !Rudder) continue;
		const FBoatConfig C = FBoatConfig::Make(EBoatType(Type));
		const FBoatModel Physics(C);
#if WITH_EDITORONLY_DATA
		const FMeshDescription* MD = Hull->GetMeshDescription(0);
		if (!TestNotNull(TEXT("Source mesh"), MD)) continue;
		FStaticMeshConstAttributes Attr(*MD);
		const TVertexAttributesConstRef<FVector3f> Pos = Attr.GetVertexPositions();
		const TPolygonGroupAttributesConstRef<FName> Slots = Attr.GetPolygonGroupMaterialSlotNames();
		auto IsCanoe = [](FName Slot) { return SailingBoatPacks::IsCanoeSlot(Slot); };
		FBox Canoe(ForceInit);
		double MinZ = 1e9, Volume = 0.0;
		FVector3d Moment(0.0);
		for (const FTriangleID T : MD->Triangles().GetElementIDs())
		{
			const TArrayView<const FVertexID> V = MD->GetTriangleVertices(T);
			FVector3d P[3];
			for (int32 K = 0; K < 3; ++K) { P[K] = FVector3d(Pos[V[K]]) / 100.0; MinZ = FMath::Min(MinZ, P[K].Z); }
			if (!IsCanoe(Slots[MD->GetTrianglePolygonGroup(T)])) continue;
			for (const FVector3d& Q : P) Canoe += FVector(Q);
			TArray<FVector3d, TInlineAllocator<4>> Poly;
			for (int32 K = 0; K < 3; ++K)
			{
				const FVector3d& A = P[K], & B = P[(K + 1) % 3];
				if (A.Z <= 0.0) Poly.Add(A);
				if ((A.Z <= 0.0) != (B.Z <= 0.0)) Poly.Add(A + (B - A) * (-A.Z / (B.Z - A.Z)));
			}
			for (int32 K = 1; K + 1 < Poly.Num(); ++K)
			{
				const double Vol = FVector3d::DotProduct(Poly[0], FVector3d::CrossProduct(Poly[K], Poly[K + 1])) / 6.0;
				Volume += Vol;
				Moment += Vol * (Poly[0] + Poly[K] + Poly[K + 1]) / 4.0;
			}
		}
		// The rudders reach down too (a beach cat's draft is its rudders').
		if (const UStaticMeshSocket* Pivot = Hull->FindSocket(TEXT("RudderPivot")))
		{
			MinZ = FMath::Min(MinZ, (Pivot->RelativeLocation.Z + Rudder->GetBoundingBox().Min.Z) / 100.0);
		}
		double Bow = -1e9, Stern = 1e9, Side = 0.0;
		for (const FHullShape& H : C.Hulls)
		{
			Bow = FMath::Max(Bow, H.BowX);
			Stern = FMath::Min(Stern, H.SternX);
			Side = FMath::Max(Side, FMath::Abs(H.CenterY) + H.MaxHalfBeam);
		}
		const FVector3d CB = FMath::Abs(Volume) > 1e-9 ? Moment / Volume : FVector3d(0.0);
		const Vec3 PhysCB = Physics.DesignBuoyancyCentre();
		const double Tol = 0.02;
		const FString Name(C.Name);
		TestTrue(FString::Printf(TEXT("%s: length %.3f m (physics hulls %.3f)"), *Name, Canoe.GetSize().X, Bow - Stern), FMath::Abs(Canoe.GetSize().X - (Bow - Stern)) < Tol);
		TestTrue(FString::Printf(TEXT("%s: beam %.3f m (physics hulls %.3f)"), *Name, Canoe.GetSize().Y, 2.0 * Side), FMath::Abs(Canoe.GetSize().Y - 2.0 * Side) < Tol);
		// Graphics G3: the configs' published LOA (less a fixed bowsprit) and beam match their own hull shapes.
		TestTrue(FString::Printf(TEXT("%s: published LOA %.2f m (less bowsprit %.2f) matches the hulls' %.2f"), *Name, C.LengthOverall, C.Bowsprit, Bow - Stern),
			FMath::Abs((Bow - Stern) - (C.LengthOverall - C.Bowsprit)) < 0.03);
		// The Hobie 16's hulls are asymmetric (flatter inboard), and the physics floats each on the two faces averaged
		// (Hobie16HullData.inl), so its outboard side stands 2.5 cm inside the drawing's: 2.36 m over the hulls against the
		// card's 2.41 (the drawn hero model's 2.44). docs/hobie16-10.
		const double BeamTol = C.Type == EBoatType::Hobie16 ? 0.06 : 0.03;
		TestTrue(FString::Printf(TEXT("%s: published beam %.2f m matches the hulls' %.2f"), *Name, C.Beam, 2.0 * Side), FMath::Abs(2.0 * Side - C.Beam) < BeamTol);
		TestTrue(FString::Printf(TEXT("%s: draft %.3f m (physics %.3f)"), *Name, -MinZ, C.Draft), FMath::Abs(-MinZ - C.Draft) < Tol);
		TestTrue(FString::Printf(TEXT("%s: canoe volume %.3f m^3 within 2%% of the physics %.3f"), *Name, FMath::Abs(Volume), Physics.DesignDisplacedVolume()),
			FMath::Abs(FMath::Abs(Volume) - Physics.DesignDisplacedVolume()) < 0.02 * Physics.DesignDisplacedVolume());
		TestTrue(FString::Printf(TEXT("%s: centre of buoyancy (%.3f, %.3f, %.3f) within 2 cm of (%.3f, %.3f, %.3f)"), *Name, CB.X, CB.Y, CB.Z, PhysCB.X, PhysCB.Y, PhysCB.Z),
			FVector3d::Dist(CB, FVector3d(PhysCB.X, PhysCB.Y, PhysCB.Z)) < Tol);
#endif
		TestNotNull(FString::Printf(TEXT("%s: MastStep socket"), Tag), Hull->FindSocket(TEXT("MastStep")));
		TestTrue(FString::Printf(TEXT("%s: hull is Nanite"), Tag), Hull->IsNaniteEnabled());
		for (const FStaticMaterial& M : Hull->GetStaticMaterials())
		{
			TestTrue(FString::Printf(TEXT("%s: slot %s has a boat material"), Tag, *M.MaterialSlotName.ToString()), M.MaterialInterface && M.MaterialInterface->GetName().StartsWith(TEXT("MI_Boat_")));
		}
		int32 Rudders = 0;
		for (const FFoilDef& F : C.Foils) Rudders += F.Role == EFoilRole::Rudder;
		TestEqual(FString::Printf(TEXT("%s: a rudder pivot per rudder"), Tag), int32(Hull->FindSocket(TEXT("RudderPivot")) != nullptr) + int32(Hull->FindSocket(TEXT("RudderPivot_1")) != nullptr), Rudders);
	}
	return true;
}

// Visual V7: the sound layers. Each new voice sounds when its condition holds (a gust's rumble, the halyard and the
// lapping at rest, rain on the water, a squall coming), a cue a recorded sample replaces goes quiet in the synth, the
// shelter hushes the wind in the ears, and every spatialised world source makes sound.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSmokeSoundLayersTest, "SailingSim.Smoke.SoundLayers", VisualFlags)
bool FSmokeSoundLayersTest::RunTest(const FString& Parameters)
{
	auto Rms = [](USoundWaveProcedural* W, int32 N)
	{
		TArray<uint8> Buf;
		double Sum = 0.0;
		for (int32 Block = 0; Block < 8; ++Block)
		{
			W->OnGeneratePCMAudio(Buf, N);
			const int16* S = reinterpret_cast<const int16*>(Buf.GetData());
			for (int32 I = 0; I < N; ++I) Sum += double(S[I]) * S[I];
		}
		return FMath::Sqrt(Sum / (8.0 * N)) / 32768.0;
	};
	auto Fresh = []() { USailingSynthWave* W = NewObject<USailingSynthWave>(); W->Params.Volume = 1.f; return W; };
	{
		USailingSynthWave* Quiet = Fresh();
		const double Base = Rms(Quiet, 24000);
		USailingSynthWave* Gust = Fresh();
		Gust->Params.ApparentWind = 7.f; Gust->Params.GustRatio = 1.6f;
		USailingSynthWave* Calm = Fresh();
		Calm->Params.ApparentWind = 7.f; Calm->Params.GustRatio = 1.0f;
		const double G = Rms(Gust, 24000), C = Rms(Calm, 24000);
		AddInfo(FString::Printf(TEXT("Silence %.4f, wind %.4f, wind in a gust %.4f"), Base, C, G));
		TestTrue(TEXT("A gust adds its rumble"), G > C * 1.05);
		USailingSynthWave* Lee = Fresh();
		Lee->Params.ApparentWind = 7.f; Lee->Params.WindShadow = 1.f;
		TestTrue(TEXT("The wind hushes in a shadow"), Rms(Lee, 24000) < C * 0.8);
		USailingSynthWave* Muted = Fresh();
		Muted->Params.ApparentWind = 7.f; Muted->Params.SampledMask = (1u << uint32(ESailingCue::Wind)) | (1u << uint32(ESailingCue::GustRumble));
		TestTrue(TEXT("A sampled cue is silent in the synth"), Rms(Muted, 24000) < C * 0.2);
	}
	{
		USailingSynthWave* Rain = Fresh();
		Rain->Params.RainWater = 1.f;
		USailingSynthWave* Squall = Fresh();
		Squall->Params.Squall = 1.f;
		USailingSynthWave* Moored = Fresh();
		Moored->Params.Moored = 1.f; Moored->Params.ApparentWind = 8.f;
		USailingSynthWave* Sailing = Fresh();
		Sailing->Params.Moored = 0.f; Sailing->Params.ApparentWind = 8.f;
		TestTrue(TEXT("Rain hisses on the water"), Rms(Rain, 24000) > 0.005);
		TestTrue(TEXT("A squall is heard coming"), Rms(Squall, 24000) > 0.005);
		TestTrue(TEXT("At rest the hull laps and the halyard slaps"), Rms(Moored, 48000) > Rms(Sailing, 48000));
	}
	for (int32 K = 0; K < int32(EWorldSound::Count); ++K)
	{
		USailingWorldSynth* W = NewObject<USailingWorldSynth>();
		W->Kind = EWorldSound(K);
		W->Level = 1.f;
		W->Rate = 1.f;
		const double R = Rms(W, 48000 * 2);
		AddInfo(FString::Printf(TEXT("%s: %.4f"), WorldSoundName(EWorldSound(K)), R));
		TestTrue(FString::Printf(TEXT("%s makes sound"), WorldSoundName(EWorldSound(K))), R > 0.001);
	}
	return true;
}

// Visual V3: the rendered sail is the one the forces came from: depth/chord at each strip's height matches its camber,
// the chord angle its twist, the draft sits forward of mid-chord, and the planform has the sail's area.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualSailShapeTest, "SailingSim.Visual.SailShape", VisualFlags)
bool FVisualSailShapeTest::RunTest(const FString& Parameters)
{
	using namespace Sailing;
	const FBoatConfig C = FBoatConfig::J22();
	for (const ESailKind Kind : { ESailKind::Main, ESailKind::Jib })
	{
		const FSailGeometry& Geo = Kind == ESailKind::Main ? C.Main : C.Jib;
		FSailCloth Cloth;
		Cloth.Init(Geo, Kind);
		FSailStripState Strips[kMaxSailStrips];
		for (int32 I = 0; I < Geo.NumStrips; ++I)
		{
			Strips[I].Camber = 0.10 + 0.02 * I;                       // fuller aloft
			Strips[I].AngleFromCenterline = (12.0 + 4.0 * I) * kDegToRad; // twist
			Strips[I].Flow = ESailFlow::Attached;
		}
		TArray<FVector> P;
		Cloth.ComputeTarget(Strips, 1, P);
		const TCHAR* Name = Kind == ESailKind::Main ? TEXT("Main") : TEXT("Jib");
		for (int32 I = 0; I < Geo.NumStrips; ++I)
		{
			// The row nearest the strip's mid-height.
			const double Zc = 0.5 * (Geo.Strips[I].ZBottom + Geo.Strips[I].ZTop);
			const int32 R = FMath::RoundToInt((Zc - Geo.Strips[0].ZBottom) / (Geo.Strips[Geo.NumStrips - 1].ZTop - Geo.Strips[0].ZBottom) * (FSailCloth::Rows - 1));
			const FVector Luff = P[R * FSailCloth::Cols], Leech = P[R * FSailCloth::Cols + FSailCloth::Cols - 1];
			const FVector ChordV = Leech - Luff;
			double MaxDepth = 0.0, DraftU = 0.0;
			for (int32 Col = 0; Col < FSailCloth::Cols; ++Col)
			{
				const FVector Q = P[R * FSailCloth::Cols + Col] - Luff;
				const double D = FVector::CrossProduct(ChordV.GetSafeNormal2D(), Q).Z;
				if (FMath::Abs(D) > MaxDepth) { MaxDepth = FMath::Abs(D); DraftU = double(Col) / (FSailCloth::Cols - 1); }
			}
			const double Camber = MaxDepth / ChordV.Size2D();
			const double Angle = FMath::Atan2(ChordV.Y, -ChordV.X);
			TestTrue(FString::Printf(TEXT("%s strip %d: depth/chord %.3f vs camber %.3f"), Name, I, Camber, Strips[I].Camber), FMath::Abs(Camber - Strips[I].Camber) < 0.12 * Strips[I].Camber);
			TestTrue(FString::Printf(TEXT("%s strip %d: chord angle %.1f vs %.1f deg"), Name, I, FMath::RadiansToDegrees(Angle), FMath::RadiansToDegrees(Strips[I].AngleFromCenterline)),
				FMath::Abs(Angle - Strips[I].AngleFromCenterline) < 2.0 * kDegToRad);
			TestTrue(FString::Printf(TEXT("%s strip %d: draft at %.0f%% of the chord"), Name, I, DraftU * 100.0), DraftU > 0.3 && DraftU < 0.5);
		}
		// Planform area (flat): within 8% of the sail's area (the foot and head are extrapolated from the strips).
		FSailStripState Flat[kMaxSailStrips];
		for (int32 I = 0; I < Geo.NumStrips; ++I) Flat[I].Camber = 0.0;
		Cloth.ComputeTarget(Flat, 1, P);
		double Area = 0.0;
		for (int32 R = 0; R + 1 < FSailCloth::Rows; ++R)
		{
			for (int32 Col = 0; Col + 1 < FSailCloth::Cols; ++Col)
			{
				const FVector A = P[R * FSailCloth::Cols + Col], B = P[R * FSailCloth::Cols + Col + 1], D = P[(R + 1) * FSailCloth::Cols + Col], E = P[(R + 1) * FSailCloth::Cols + Col + 1];
				Area += 0.5 * (FVector::CrossProduct(B - A, D - A).Size() + FVector::CrossProduct(E - B, D - B).Size()) / 10000.0;
			}
		}
		TestTrue(FString::Printf(TEXT("%s planform %.2f m^2 vs %.2f"), Name, Area, Geo.TotalArea), FMath::Abs(Area - Geo.TotalArea) < 0.08 * Geo.TotalArea);
	}
	return true;
}

namespace
{
	/** Sails the physics J/22 at a true wind angle with the auto-trimmer for a while, then (optionally) holds the sheets
	 *  and turns to a new angle: the jib's mid strip state at the end. */
	Sailing::FSailStripState JibMidStrip(double TwsKnots, double TrimTwa, double SailTwa)
	{
		using namespace Sailing;
		FWindParams WP;
		WP.SpeedKnots = TwsKnots;
		const FWindField Wind(WP);
		FBoatModel Boat(FBoatConfig::J22());
		Boat.Reset(0.0, 0.0, -TrimTwa * kDegToRad, 2.5);
		FAutoTrim Trim;
		FAutopilot Pilot;
		Pilot.TargetTWADeg = TrimTwa;
		FBoatControls Ctl;
		const double Dt = 1.0 / 120.0;
		for (int32 I = 0; I < 40 * 120; ++I)
		{
			Ctl = Trim.Update(Boat, Ctl, Dt);
			Ctl.Tiller = Pilot.Update(Boat);
			Boat.Step(Dt, Ctl, Wind, nullptr);
		}
		Pilot.TargetTWADeg = SailTwa; // sheets stay where they were
		for (int32 I = 0; I < 12 * 120; ++I)
		{
			Ctl.Tiller = Pilot.Update(Boat);
			Boat.Step(Dt, Ctl, Wind, nullptr);
		}
		const FBoatTelemetry& T = Boat.GetTelemetry();
		return T.JibStrips[T.NumJibStrips / 2];
	}
}

// Visual V3: the jib telltales tell the truth: both streaming when trimmed close-hauled, the windward one lifting when
// pinched, the leeward one stalled when the boat bears away with the sheet still hard in.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualTelltalesTest, "SailingSim.Visual.Telltales", VisualFlags)
bool FVisualTelltalesTest::RunTest(const FString& Parameters)
{
	const Sailing::FSailStripState Trimmed = JibMidStrip(10.0, 42.0, 42.0);
	TestEqual(TEXT("Trimmed close-hauled: windward telltale streams"), JibTelltaleState(Trimmed, true), ETelltaleState::Streaming);
	TestEqual(TEXT("Trimmed close-hauled: leeward telltale streams"), JibTelltaleState(Trimmed, false), ETelltaleState::Streaming);
	const Sailing::FSailStripState Pinched = JibMidStrip(10.0, 42.0, 30.0);
	TestEqual(TEXT("Pinched: windward telltale lifts"), JibTelltaleState(Pinched, true), ETelltaleState::Lifting);
	const Sailing::FSailStripState Oversheeted = JibMidStrip(10.0, 42.0, 62.0);
	TestEqual(TEXT("Sheet hard in on a close reach: leeward telltale stalls"), JibTelltaleState(Oversheeted, false), ETelltaleState::Stalled);
	// The leech telltale streams on a drawing main and curls behind a stalled one.
	Sailing::FSailStripState Leech;
	Leech.Flow = Sailing::ESailFlow::Attached;
	TestEqual(TEXT("Leech telltale streams"), LeechTelltaleState(Leech), ETelltaleState::Streaming);
	Leech.Flow = Sailing::ESailFlow::Stalled;
	TestEqual(TEXT("Leech telltale stalls"), LeechTelltaleState(Leech), ETelltaleState::Stalled);
	return true;
}

// Visual V3: the crew's stances put the body where a sailor's is: leaning out over the rail (keelboat, facing out),
// leaning back from the straps (dinghy, facing in), thighs level and knees forward when seated, low when crossing.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualCrewPoseTest, "SailingSim.Visual.CrewPose", VisualFlags)
bool FVisualCrewPoseTest::RunTest(const FString& Parameters)
{
	const USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Crew/SK_Sailor.SK_Sailor"));
	if (!TestNotNull(TEXT("SK_Sailor is in the project (scripts/make-boat-models.sh)"), Mesh)) return false;
	for (const TCHAR* Bone : { TEXT("pelvis"), TEXT("spine"), TEXT("chest"), TEXT("head"), TEXT("thigh_l"), TEXT("calf_r"), TEXT("upperarm_l"), TEXT("hand_r"), TEXT("foot_l") })
	{
		TestTrue(FString::Printf(TEXT("Bone %s"), Bone), Mesh->GetRefSkeleton().FindBoneIndex(Bone) != INDEX_NONE);
	}
	auto Pose = [&](ECrewStance Stance, float Hike, TMap<FName, FVector>& Out)
	{
		FCrewPoseParams P;
		P.Stance = Stance;
		P.Hike = Hike;
		TMap<FName, FQuat> Joints;
		CrewJointRotations(P, Joints);
		CrewPosedJoints(Mesh, Joints, Out);
	};
	TMap<FName, FVector> Rest, J;
	CrewPosedJoints(Mesh, {}, Rest);
	TestTrue(TEXT("Standing: head about 1.6 m up"), Rest[TEXT("head")].Z > 150.f && Rest[TEXT("head")].Z < 165.f);
	// Character frame: X is the way the sailor faces.
	Pose(ECrewStance::RailHike, 1.f, J);
	// Round 11: facing inboard, the knees forward of the hips (over the cockpit), the lower legs down into it, the trunk
	// leaning back out over the water.
	TestTrue(FString::Printf(TEXT("Hiking on the rail: leaning back (%.0f cm behind the pelvis)"), J[TEXT("pelvis")].X - J[TEXT("neck")].X),
		J[TEXT("pelvis")].X - J[TEXT("neck")].X > 15.f);
	TestTrue(TEXT("Hiking on the rail: knees inboard of the hips"), J[TEXT("calf_l")].X - J[TEXT("thigh_l")].X > 30.f);
	TestTrue(TEXT("Hiking on the rail: lower legs down into the cockpit"), J[TEXT("foot_l")].Z < J[TEXT("calf_l")].Z - 25.f);
	Pose(ECrewStance::DinghyHike, 1.f, J);
	TestTrue(FString::Printf(TEXT("Dinghy hiking: leaning back (%.0f cm behind the pelvis)"), J[TEXT("pelvis")].X - J[TEXT("neck")].X), J[TEXT("pelvis")].X - J[TEXT("neck")].X > 30.f);
	// docs/crew-light-air/: sitting in from the edge (a light-air run) the dinghy sailor sits up, a little forward; leaning
	// back 20 deg there with the face to the sky read as a full hike in 4 kn (the PC's Ultra audit).
	{
		FCrewPoseParams In;
		In.Stance = ECrewStance::DinghyHike;
		In.Inboard = 1.f;
		TMap<FName, FQuat> InJoints;
		CrewJointRotations(In, InJoints);
		CrewPosedJoints(Mesh, InJoints, J);
		const float Back = J[TEXT("pelvis")].X - J[TEXT("neck")].X;
		TestTrue(FString::Printf(TEXT("Dinghy sailor sitting inboard: upright or forward (neck %.0f cm behind the pelvis)"), Back), Back < 3.f);
	}
	Pose(ECrewStance::Cockpit, 0.f, J);
	TestTrue(TEXT("Seated: knees forward of the hips"), J[TEXT("calf_l")].X - J[TEXT("thigh_l")].X > 30.f);
	TestTrue(TEXT("Seated: thighs about level"), FMath::Abs(J[TEXT("calf_l")].Z - J[TEXT("thigh_l")].Z) < 12.f);
	TestTrue(TEXT("Seated: feet below the knees"), J[TEXT("foot_l")].Z < J[TEXT("calf_l")].Z - 30.f);
	Pose(ECrewStance::Crossing, 0.f, J);
	TestTrue(FString::Printf(TEXT("Crossing: crouched, head %.0f cm above the feet (standing %.0f)"), J[TEXT("head")].Z - J[TEXT("foot_l")].Z, Rest[TEXT("head")].Z - Rest[TEXT("foot_l")].Z),
		(J[TEXT("head")].Z - J[TEXT("foot_l")].Z) < (Rest[TEXT("head")].Z - Rest[TEXT("foot_l")].Z) - 35.f);
	FCrewPoseParams Out;
	Out.Stance = ECrewStance::RailHike;
	Out.Side = 1.f;
	TestEqual(TEXT("On the starboard rail the crew face port (inboard, turned a little forward)"), CrewFacingYaw(Out), -80.f);
	Out.Stance = ECrewStance::DinghyHike;
	TestEqual(TEXT("A dinghy sailor on the starboard side faces port (inboard, turned a little forward)"), CrewFacingYaw(Out), -75.f);

	// Graphics G8: the hands. Reach brings the wrist to a point within the arm's reach (the tiller extension, a sheet);
	// Knee rests it on top of that side's knee; the elbow keeps the stance's side.
	FCrewPoseParams Seat;
	Seat.Stance = ECrewStance::Cockpit;
	TMap<FName, FQuat> Joints;
	CrewJointRotations(Seat, Joints);
	TMap<FName, FVector> Free, Held;
	CrewPosedJoints(Mesh, Joints, Free);
	FCrewHands Hands;
	Hands.Mode[0] = FCrewHands::EMode::Reach;
	Hands.Target[0] = Free[TEXT("upperarm_l")] + FVector(35.f, -10.f, -25.f);
	Hands.Mode[1] = FCrewHands::EMode::Knee;
	CrewPosedJoints(Mesh, Joints, Held, nullptr, &Hands);
	TestTrue(FString::Printf(TEXT("Reach: the left wrist %.1f cm from its target"), FVector::Dist(Held[TEXT("hand_l")], Hands.Target[0])),
		FVector::Dist(Held[TEXT("hand_l")], Hands.Target[0]) < 3.f);
	TestTrue(TEXT("Reach: the shoulder stays put"), FVector::Dist(Held[TEXT("upperarm_l")], Free[TEXT("upperarm_l")]) < 0.5f);
	TestTrue(TEXT("Reach: the arm keeps its bones' lengths"),
		FMath::Abs(FVector::Dist(Held[TEXT("upperarm_l")], Held[TEXT("forearm_l")]) - FVector::Dist(Free[TEXT("upperarm_l")], Free[TEXT("forearm_l")])) < 0.5f);
	const FVector Knee = Held[TEXT("calf_r")];
	TestTrue(FString::Printf(TEXT("Knee: the right wrist %.0f cm from the knee, above it"), FVector::Dist(Held[TEXT("hand_r")], Knee)),
		FVector::Dist(Held[TEXT("hand_r")], Knee) < 20.f && Held[TEXT("hand_r")].Z > Knee.Z);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualMetaHumanCrewTest, "SailingSim.Visual.MetaHumanCrew", VisualFlags)
bool FVisualMetaHumanCrewTest::RunTest(const FString& Parameters)
{
	// Visual V7: the MetaHuman crew load (scripts/make-metahumans.sh) and take every stance the way SK_Sailor does: each
	// limb and the trunk point the same way in the character's frame.
	const USkeletalMesh* Sailor = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Crew/SK_Sailor.SK_Sailor"));
	if (!TestNotNull(TEXT("SK_Sailor"), Sailor)) return false;
	struct FSeg { const TCHAR* A; const TCHAR* B; const TCHAR* MA; const TCHAR* MB; float Tol; };
	const FSeg Segs[] = {
		{ TEXT("thigh_l"), TEXT("calf_l"), TEXT("thigh_l"), TEXT("calf_l"), 15.f }, { TEXT("thigh_r"), TEXT("calf_r"), TEXT("thigh_r"), TEXT("calf_r"), 15.f },
		{ TEXT("calf_l"), TEXT("foot_l"), TEXT("calf_l"), TEXT("foot_l"), 15.f }, { TEXT("calf_r"), TEXT("foot_r"), TEXT("calf_r"), TEXT("foot_r"), 15.f },
		{ TEXT("upperarm_l"), TEXT("forearm_l"), TEXT("upperarm_l"), TEXT("lowerarm_l"), 15.f }, { TEXT("upperarm_r"), TEXT("forearm_r"), TEXT("upperarm_r"), TEXT("lowerarm_r"), 15.f },
		{ TEXT("forearm_l"), TEXT("hand_l"), TEXT("lowerarm_l"), TEXT("hand_l"), 15.f }, { TEXT("forearm_r"), TEXT("hand_r"), TEXT("lowerarm_r"), TEXT("hand_r"), 15.f },
		{ TEXT("pelvis"), TEXT("neck"), TEXT("pelvis"), TEXT("neck_01"), 20.f },
	};
	const ECrewStance Stances[] = { ECrewStance::RailHike, ECrewStance::Helm, ECrewStance::Cockpit, ECrewStance::Crossing, ECrewStance::DinghyHike, ECrewStance::Trapeze, ECrewStance::Righting, ECrewStance::Stand };
	// The crew is git-ignored and optional on a fresh checkout (the PC without the Mac's zip): the game falls back to
	// SK_Sailor, so only check it where it is installed.
	if (!IFileManager::Get().DirectoryExists(*FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Crew/MetaHumans"))))
	{
		AddWarning(TEXT("Content/Crew/MetaHumans is not installed (scripts/make-metahumans.sh, or the zip on Windows); skipped"));
		return true;
	}
	for (int32 Role = 0; Role < NumMetaHumanRoles; ++Role)
	{
		USkeletalMesh *Body = nullptr, *Face = nullptr, *Outfit = nullptr;
		if (!TestTrue(FString::Printf(TEXT("The %s MetaHuman is built (scripts/make-metahumans.sh)"), MetaHumanRoleName(Role)), LoadMetaHumanCrew(Role, Body, Face, Outfit))) continue;
		TestNotNull(FString::Printf(TEXT("%s: outfit"), MetaHumanRoleName(Role)), Outfit);
		FCrewRig Rig;
		BuildCrewRig(Body, Rig);
		if (!TestTrue(TEXT("Rig built"), Rig.bValid)) continue;
		TestTrue(TEXT("The rig's frame is a turn about the vertical"), Rig.Frame.RotateVector(FVector::UpVector).Z > 0.999);
		TestTrue(FString::Printf(TEXT("%s: pelvis %.0f cm up (SK_Sailor 93)"), MetaHumanRoleName(Role), Rig.Pelvis.Z), Rig.Pelvis.Z > 80.f && Rig.Pelvis.Z < 110.f);
		const FQuat ToChar = Rig.Frame.Inverse();
		for (const ECrewStance Stance : Stances)
		{
			for (const float Hike : { 0.f, 1.f })
			{
				FCrewPoseParams P;
				P.Stance = Stance;
				P.Hike = Hike;
				TMap<FName, FQuat> Joints;
				CrewJointRotations(P, Joints);
				TMap<FName, FVector> S, M;
				CrewPosedJoints(Sailor, Joints, S);
				CrewPosedJoints(Body, Joints, M, &Rig);
				for (const FSeg& G : Segs)
				{
					const FVector Ds = (S[G.B] - S[G.A]).GetSafeNormal();
					const FVector Dm = ToChar.RotateVector(M[G.MB] - M[G.MA]).GetSafeNormal();
					const float Deg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Ds, Dm), -1.0, 1.0)));
					if (Deg > G.Tol)
					{
						AddError(FString::Printf(TEXT("%s, stance %d hike %.0f: %s-%s points %.0f deg off SK_Sailor's"), MetaHumanRoleName(Role), int32(Stance), Hike, G.MA, G.MB, Deg));
					}
				}
			}
		}
		// Graphics G8: the grip closes the fingers toward the palm (each fingertip nearer the wrist), and Reach still lands.
		TestTrue(FString::Printf(TEXT("%s: curl axes for the fingers"), MetaHumanRoleName(Role)), Rig.CurlAxis.Num() >= 24);
		FCrewPoseParams P;
		P.Stance = ECrewStance::Helm;
		TMap<FName, FQuat> Joints;
		CrewJointRotations(P, Joints);
		TMap<FName, FVector> Open, Closed;
		FCrewHands OpenHands, Fist;
		OpenHands.Grip[0] = OpenHands.Grip[1] = 0.f;
		Fist.Grip[0] = Fist.Grip[1] = 1.f;
		CrewPosedJoints(Body, Joints, Open, &Rig, &OpenHands);
		CrewPosedJoints(Body, Joints, Closed, &Rig, &Fist);
		// Round 12: the thumb lies over the fingers in a fist (it had stood straight up off the tiller extension).
		for (const TCHAR* Sx : { TEXT("l"), TEXT("r") })
		{
			const FName Thumb(*FString::Printf(TEXT("thumb_03_%s"), Sx)), Index(*FString::Printf(TEXT("index_02_%s"), Sx));
			if (!Open.Contains(Thumb) || !Open.Contains(Index)) continue;
			const float DOpen = FVector::Dist(Open[Thumb], Open[Index]), DClosed = FVector::Dist(Closed[Thumb], Closed[Index]);
			const FQuat* Turns = Rig.ThumbTurn[Sx[0] == TEXT('l') ? 0 : 1];
			AddInfo(FString::Printf(TEXT("%s %s thumb: turns %.0f/%.0f/%.0f deg, thumb_03 to index_02 %.1f -> %.1f cm"), MetaHumanRoleName(Role), Sx,
				FMath::RadiansToDegrees(Turns[0].GetAngle()), FMath::RadiansToDegrees(Turns[1].GetAngle()), FMath::RadiansToDegrees(Turns[2].GetAngle()), DOpen, DClosed));
			TestTrue(FString::Printf(TEXT("%s: the %s thumb closes over the index finger (%.1f -> %.1f cm)"), MetaHumanRoleName(Role), Sx, DOpen, DClosed), DClosed < DOpen - 1.f);
		}
		for (const TCHAR* Tip : { TEXT("index_03_l"), TEXT("middle_03_r"), TEXT("pinky_03_l") })
		{
			const FString Wrist = FString(Tip).EndsWith(TEXT("_l")) ? TEXT("hand_l") : TEXT("hand_r");
			const float DOpen = FVector::Dist(Open[Tip], Open[*Wrist]), DClosed = FVector::Dist(Closed[Tip], Closed[*Wrist]);
			TestTrue(FString::Printf(TEXT("%s: %s closes in a fist (%.1f -> %.1f cm from the wrist)"), MetaHumanRoleName(Role), Tip, DOpen, DClosed), DClosed < DOpen - 2.f);
		}
		FCrewHands Reach;
		Reach.Mode[1] = FCrewHands::EMode::Reach;
		Reach.Target[1] = Open[TEXT("upperarm_r")] + Rig.Frame.RotateVector(FVector(35.f, 5.f, -25.f));
		TMap<FName, FVector> Held;
		CrewPosedJoints(Body, Joints, Held, &Rig, &Reach);
		const FVector Palm = Held[TEXT("hand_r")] + (Held[TEXT("middle_01_r")] - Held[TEXT("hand_r")]) * 0.75;
		TestTrue(FString::Printf(TEXT("%s: the palm closes %.1f cm from the reach target"), MetaHumanRoleName(Role), FVector::Dist(Palm, Reach.Target[1])),
			FVector::Dist(Palm, Reach.Target[1]) < 4.f);
		// Round 12: holding a line (the tiller extension here, rising aft and inboard to the hand), it runs across the
		// palm, knuckle to knuckle, and the palm still closes on the target.
		FCrewHands Line = Reach;
		Line.Along[1] = Rig.Frame.RotateVector(FVector(0.6f, -0.7f, 0.4f).GetSafeNormal());
		TMap<FName, FVector> Gripped;
		CrewPosedJoints(Body, Joints, Gripped, &Rig, &Line);
		const FVector Across = (Gripped[TEXT("index_01_r")] - Gripped[TEXT("pinky_01_r")]).GetSafeNormal();
		const float Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FMath::Abs(FVector::DotProduct(Across, Line.Along[1])), 0.0, 1.0)));
		const float Before = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FMath::Abs(FVector::DotProduct(
			(Held[TEXT("index_01_r")] - Held[TEXT("pinky_01_r")]).GetSafeNormal(), Line.Along[1])), 0.0, 1.0)));
		TestTrue(FString::Printf(TEXT("%s: the extension runs across the palm (%.0f deg off the knuckles, %.0f before)"), MetaHumanRoleName(Role), Off, Before),
			Off < 20.f || Off < Before - 40.f);
		const FVector GripPalm = Gripped[TEXT("hand_r")] + (Gripped[TEXT("middle_01_r")] - Gripped[TEXT("hand_r")]) * 0.75;
		TestTrue(FString::Printf(TEXT("%s: gripping, the palm closes %.1f cm from the target"), MetaHumanRoleName(Role), FVector::Dist(GripPalm, Line.Target[1])),
			FVector::Dist(GripPalm, Line.Target[1]) < 5.f);
	}
	return true;
}

// Crew pose fix (round 8/9): the helm's foot went through the J/22's topsides. Every stance each boat's crew takes, placed
// the way ASailboatPawn::UpdateCrewFigures places it (keep the two in step), on both tacks, sitting up and hiked: no heel
// or toe inside the solid boat (under the deck or through the topsides, outside the cockpit well), and the seated
// stances' feet inside the hull plan, once the feet are planted (FCrewGround). On SK_Sailor and on the MetaHumans where they are installed.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualCrewFeetTest, "SailingSim.Visual.CrewFeet", VisualFlags)
bool FVisualCrewFeetTest::RunTest(const FString& Parameters)
{
	using namespace Sailing;
	const USkeletalMesh* Sailor = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Crew/SK_Sailor.SK_Sailor"));
	if (!TestNotNull(TEXT("SK_Sailor"), Sailor)) return false;
	// pc/j22-feedback: the J/22's traveler is a 32 mm track from seat to seat in both models (round 12's bridge is gone):
	// solid, never a floor; the floor under it is the sole.
	{
		const FBoatConfig J22;
		const double Depth = FBoatModel(J22).HullDepth();
		TestEqual(TEXT("J/22: the floor under the traveler track is the sole"), CrewFloorZ(J22, -2.06, 0.0), 0.30, 1e-6);
		TestTrue(TEXT("J/22: the traveler track is solid"), CrewInsideBoat(J22, Depth, FVector(-2.06, 0.0, 0.466)));
		TestFalse(TEXT("J/22: under the track is open"), CrewInsideBoat(J22, Depth, FVector(-2.06, 0.0, 0.40)));
		TestFalse(TEXT("J/22: beside the track is open"), CrewInsideBoat(J22, Depth, FVector(-2.03, 0.0, 0.466)));
		TestEqual(TEXT("J/22: forward of the track the floor is the sole"), CrewFloorZ(J22, -1.75, 0.0), 0.30, 1e-6);
		// The hero (the player's boat since round 12) has its own cockpit (build_j22_hero.py, J22H_sockets.json): a sole at
		// 0.136 m, seats at 0.40 m inboard to 0.31 m (0.40 before shape wave 2), the track across the well at x -2.06
		// (top 0.404 m).
		TestEqual(TEXT("Hero J/22: the floor under the track is the sole"), CrewFloorZ(J22, -2.06, 0.0, false), 0.136, 1e-6);
		TestEqual(TEXT("Hero J/22: the seat outboard of 0.40 m"), CrewFloorZ(J22, -1.73, 0.44, false), 0.40, 1e-6);
		TestEqual(TEXT("Hero J/22: the seat from 0.31 m out (shape wave 2)"), CrewFloorZ(J22, -1.73, 0.35, false), 0.40, 1e-6);
		TestEqual(TEXT("Hero J/22: the sole inboard of 0.31 m"), CrewFloorZ(J22, -1.73, 0.28, false), 0.136, 1e-6);
		// Its walls are straight, 0.64-0.73 m out (shape wave 2): 0.8 m out abreast the cam is side deck, not seat.
		TestTrue(TEXT("Hero J/22: side deck outboard of the straight walls"), CrewFloorZ(J22, -1.05, 0.80, false) > 0.5);
		// Its cabin trunk follows the class plan (shape waves 3/3b, CABIN_PLAN): 0.84 m out aft, 0.696 at x 0.83, so 0.75 m out
		// is trunk top beside the companionway and side deck forward of the mast.
		{
			FCrewCabinTrunk Trunk;
			TestTrue(TEXT("Hero J/22: has a trunk"), CrewCabinTrunk(J22, Trunk, false));
			const double SheerAft = J22.Hulls[0].SheerHeight(-0.30), SheerFwd = J22.Hulls[0].SheerHeight(0.83);
			TestEqual(TEXT("Hero J/22: trunk top 0.75 m out beside the companionway"), CrewFloorZ(J22, -0.30, 0.75, false), SheerAft + Trunk.HeightAt(-0.30), 1e-6);
			TestTrue(TEXT("Hero J/22: side deck 0.75 m out at x 0.83"), CrewFloorZ(J22, 0.83, 0.75, false) < SheerFwd + 0.5 * Trunk.HeightAt(0.83));
			// shape wave 3b: the top falls forward (the trailer broadside: 0.29-0.30 m over the sheer aft, 0.17-0.19 at the raked face)
			TestTrue(TEXT("Hero J/22: the trunk top falls forward"), Trunk.HeightAt(-0.30) > 0.28 && Trunk.HeightAt(1.20) < 0.20);
			TestEqual(TEXT("Hero J/22: trunk half width at x 0.83"), Trunk.HalfAt(0.83, 1.2), 0.696, 1e-9);
			// pinned to the built crown over the sheer (build_j22_hero.py cabin_hgt + camber): 0.30 aft, 0.21 at x 0.83, 0.072 at the front
			TestEqual(TEXT("Hero J/22: trunk crown aft"), Trunk.HeightAt(-0.55), 0.30, 1e-9);
			TestEqual(TEXT("Hero J/22: trunk crown at x 0.83"), Trunk.HeightAt(0.83), 0.21, 1e-9);
			TestEqual(TEXT("Hero J/22: trunk crown at the front"), Trunk.HeightAt(1.57), 0.072, 1e-9);
			TestTrue(TEXT("Hero J/22: forward of the trunk is foredeck"), CrewFloorZ(J22, 1.65, 0.0, false) < J22.Hulls[0].SheerHeight(1.65) + 0.08);
		}
		TestTrue(TEXT("Hero J/22: the traveler track is solid"), CrewInsideBoat(J22, Depth, FVector(-2.06, 0.0, 0.396), false));
		TestFalse(TEXT("Hero J/22: over the sole beside the track is open"), CrewInsideBoat(J22, Depth, FVector(-1.75, 0.0, 0.40), false));
	}
	struct FBody { const USkeletalMesh* Mesh; FCrewRig Rig; FString Name; };
	TArray<FBody> Bodies;
	Bodies.Add({ Sailor, FCrewRig(), TEXT("SK_Sailor") });
	if (IFileManager::Get().DirectoryExists(*FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Crew/MetaHumans"))))
	{
		for (int32 Role = 0; Role < NumMetaHumanRoles; ++Role)
		{
			USkeletalMesh *Body = nullptr, *Face = nullptr, *Outfit = nullptr;
			if (!LoadMetaHumanCrew(Role, Body, Face, Outfit)) continue;
			FBody& B = Bodies.AddDefaulted_GetRef();
			B.Mesh = Body;
			BuildCrewRig(Body, B.Rig);
			B.Name = MetaHumanRoleName(Role);
		}
	}
	else
	{
		AddWarning(TEXT("Content/Crew/MetaHumans is not installed: SK_Sailor only"));
	}
	int32 Checked = 0;
	for (int32 T = 0; T < int32(EBoatType::Count); ++T)
	{
		const FBoatConfig Cfg = FBoatConfig::Make(EBoatType(T));
		const FBoatModel Model(Cfg);
		const int32 N = CrewFigureCount(Cfg);   // (the frigate: her deck watch, not her 450)
		for (int32 I = 0; I < N; ++I)
		{
			const bool bHelm = I == N - 1;
			for (const float Side : { 1.f, -1.f })
			{
				for (const float HikeIn : { 0.f, 0.5f, 1.f })
				{
					const double Out = Cfg.CrewSitOut * 0.8 + HikeIn * FMath::Max(Cfg.CrewHikeOut, 0.1);
					// Crew C1: placed by the pawn's own CrewPlacement (it was copied here before).
					FCrewPlaceInput Place;
					Place.Config = &Cfg;
					Place.Index = I;
					Place.CrewOffset = Side * Out;
					Place.WindwardSide = Side > 0.f ? 1 : -1;
					FCrewPlacement Pl;
					CrewPlacement(Place, Pl);
					const FCrewPoseParams& P = Pl.Params;
					const FVector Pelvis = Pl.Pelvis;
					TMap<FName, FQuat> Joints;
					CrewJointRotations(P, Joints);
					const FQuat Facing(FRotator(0.f, Pl.Yaw, Pl.Roll));
					// (Round 11: the rail sitters' feet are in the boat too, never over the side.)
					const bool bInPlan = P.Stance == ECrewStance::Helm || P.Stance == ECrewStance::Cockpit || P.Stance == ECrewStance::DinghyHike
						|| P.Stance == ECrewStance::RailHike;
					for (const FBody& B : Bodies)
					{
						const bool bRig = B.Rig.bValid;
						// MetaHumans crew the player's boat, which on the J/22 is the hero (no traveler bridge); SK_Sailor the light model.
						const bool bBridge = !(bRig && Cfg.Type == EBoatType::J22);
						// A MetaHuman crews the player's boat by role: the helm is the last figure, the trimmer the one before.
						if (bRig && B.Name != MetaHumanRoleName(CrewMetaHumanRole(N, I))) continue;
						const FQuat CompRot = bRig ? Facing * B.Rig.Frame.Inverse() : Facing;
						const FVector Location = bRig ? Pelvis * CmPerMeter - CompRot.RotateVector(B.Rig.Pelvis) : Pelvis * CmPerMeter - FVector(0.f, 0.f, 93.f);
						FCrewGround Ground;
						Ground.Config = &Cfg;
						Ground.HullDepth = Model.HullDepth();
						Ground.ToBoat = FTransform(CompRot, Location);
						Ground.bSeated = P.Stance == ECrewStance::Helm || P.Stance == ECrewStance::Cockpit || P.Stance == ECrewStance::RailHike; // as CrewMotionPose sets it
						Ground.bTravelerBridge = bBridge;
						Ground.bFeetDown = P.Stance == ECrewStance::Helm || P.Stance == ECrewStance::Cockpit;
						Ground.bStanding = P.Stance == ECrewStance::Stand;
						Ground.bFlatDeck = P.bFlatDeck;
						FCrewHands Hands;
						Hands.Ground = &Ground;
						FVector Feet[2][2];
						CrewFootPoints(B.Mesh, Joints, Feet, bRig ? &B.Rig : nullptr, &Hands);
						for (int32 S = 0; S < 2; ++S)
						{
							// Round 12: on the J/22 (the round 12 close-ups), a seated foot standing on one floor level lies flat
							// on it, not heel down and toe in the air. (Across a seat's edge or the bridge deck it stays as planted.)
							if (!Ground.bSeated) continue;
							const FVector Heel = (Location + CompRot.RotateVector(Feet[S][0])) / CmPerMeter;
							const FVector Toe = (Location + CompRot.RotateVector(Feet[S][1])) / CmPerMeter;
							const double FloorZ = CrewFloorZ(Cfg, Heel.X, Heel.Y, bBridge);
							if (FloorZ < -1e8 || FMath::Abs(CrewFloorZ(Cfg, Toe.X, Toe.Y, bBridge) - FloorZ) > 0.01 || FMath::Min(Heel.Z, Toe.Z) - FloorZ > 0.02) continue;
							if (FMath::Abs(Heel.Z - Toe.Z) > 0.04)
							{
								AddError(FString::Printf(TEXT("%s, %s crew %d (stance %d, %s tack, hike %.1f): %s foot stands on the floor tilted: heel %.2f m, toe %.2f m"),
									ANSI_TO_TCHAR(BoatTypeName(Cfg.Type)), *B.Name, I, int32(P.Stance), Side > 0.f ? TEXT("starboard") : TEXT("port"), HikeIn, S == 0 ? TEXT("left") : TEXT("right"), Heel.Z, Toe.Z));
							}
						}
						// Round 12, the hero J/22: sitting in the cockpit, no foot hangs in the air over the well's sole or a seat
						// (the helm's forward shoe did, toe up, over the hero's seat). MetaHumans on the J/22 against the hero's plan.
						FCrewCockpitWell Well;
						if (Ground.bFeetDown && CrewCockpitWell(Cfg, Well, bBridge))
						{
							for (int32 S = 0; S < 2; ++S)
							{
								const FVector Heel = (Location + CompRot.RotateVector(Feet[S][0])) / CmPerMeter;
								const FVector Toe = (Location + CompRot.RotateVector(Feet[S][1])) / CmPerMeter;
								const double FootLevel = CrewFloorZ(Cfg, Heel.X, Heel.Y, bBridge);
								const bool bOverSole = (FMath::Abs(FootLevel - Well.SoleZ) <= 0.01 || (Well.SeatZ > 0.0 && FMath::Abs(FootLevel - Well.SeatZ) <= 0.01))
									&& FMath::Abs(CrewFloorZ(Cfg, Toe.X, Toe.Y, bBridge) - FootLevel) <= 0.01;
								const double Hang = FMath::Min(Heel.Z, Toe.Z) - FootLevel;
								// (A foot hanging pointed down, past 35 deg, is left as it is: on the sole it would stand on its toe.)
								const bool bNearLevel = FMath::Abs(Toe.Z - Heel.Z) <= FMath::Sin(FMath::DegreesToRadians(35.0)) * FVector::Dist(Heel, Toe);
								if (bOverSole && bNearLevel && Hang > 0.03 && Hang < 0.25)
								{
									AddError(FString::Printf(TEXT("%s, %s crew %d (stance %d, %s tack, hike %.1f): %s foot hangs %.0f cm over the cockpit floor"),
										ANSI_TO_TCHAR(BoatTypeName(Cfg.Type)), *B.Name, I, int32(P.Stance), Side > 0.f ? TEXT("starboard") : TEXT("port"), HikeIn,
										S == 0 ? TEXT("left") : TEXT("right"), Hang * 100.0));
								}
							}
						}
						for (int32 S = 0; S < 2; ++S)
						{
							for (int32 K = 0; K < 2; ++K)
							{
								const FVector At = (Location + CompRot.RotateVector(Feet[S][K])) / CmPerMeter;
								++Checked;
								const FString What = FString::Printf(TEXT("%s, %s crew %d (stance %d, %s tack, hike %.1f): %s %s at (%.2f, %.2f, %.2f) m"),
									ANSI_TO_TCHAR(BoatTypeName(Cfg.Type)), *B.Name, I, int32(P.Stance), Side > 0.f ? TEXT("starboard") : TEXT("port"), HikeIn,
									S == 0 ? TEXT("left") : TEXT("right"), K == 0 ? TEXT("heel") : TEXT("toe"), At.X, At.Y, At.Z);
								// 1.5 cm of shoe sole may touch the surface it stands on.
								if (CrewInsideBoat(Cfg, Model.HullDepth(), At + FVector(0.0, 0.0, 0.015), bBridge))
								{
									AddError(What + TEXT(" is inside the boat"));
								}
								const FHullShape& Near = Cfg.Hulls[0];
								// (The moth's plan is her hull and her hiking wings: docs/moth-physics/.)
								if (bInPlan && !Cfg.bMultihull && (FMath::Abs(At.Y) > Near.DeckHalfBeam(At.X) || At.X < Near.SternX)
									&& CrewWingZ(Cfg, At.X, At.Y) < -1e8)
								{
									AddError(What + TEXT(" is outside the hull plan"));
								}
							}
						}
					}
				}
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d heel and toe points checked"), Checked));
	return true;
}

#endif

// Graphics G3: liveries follow the catalogue's weights, seed 0 is the class's commonest scheme, wear stays in 0..1 and a
// class that requires sail numbers always has one.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualLiveryTest, "SailingSim.Visual.Livery", VisualFlags)
bool FVisualLiveryTest::RunTest(const FString&)
{
	for (int32 T = 0; T < 8; ++T)
	{
		const int32 N = NumLiverySchemes(T);
		TestTrue(FString::Printf(TEXT("class %d has schemes"), T), N > 0);
		TestEqual(FString::Printf(TEXT("class %d seed 0 scheme"), T), SampleBoatLivery(T, 0).Scheme, 0);
		TArray<int32> Count; Count.SetNumZeroed(N);
		const int32 Draws = 4000;
		TArray<uint32> FirstSeed; FirstSeed.Init(0, N);
		for (int32 S = 1; S <= Draws; ++S)
		{
			const FBoatLivery L = SampleBoatLivery(T, uint32(S));
			++Count[L.Scheme];
			if (!FirstSeed[L.Scheme]) FirstSeed[L.Scheme] = uint32(S);
			for (int32 K = 0; K < 4; ++K)
				if (L.Wear[K] < 0.f || L.Wear[K] > 1.f) { AddError(FString::Printf(TEXT("class %d seed %d wear %d = %f"), T, S, K, L.Wear[K])); return false; }
		}
		FString Seeds;
		for (int32 I = 0; I < N; ++I) Seeds += FString::Printf(TEXT(" %u"), FirstSeed[I]);
		AddInfo(FString::Printf(TEXT("class %d: first seed per scheme%s"), T, *Seeds));
	}
	// The J/22 weights from the catalogue: 60 % white factory, 6 % navy.
	int32 White = 0, Navy = 0;
	for (int32 S = 1; S <= 4000; ++S) { const int32 K = SampleBoatLivery(0, uint32(S)).Scheme; White += K == 0; Navy += K == 3; }
	TestTrue(FString::Printf(TEXT("J/22 white share %.3f near 0.60"), White / 4000.f), FMath::Abs(White / 4000.f - 0.60f) < 0.03f);
	TestTrue(FString::Printf(TEXT("J/22 navy share %.3f near 0.06"), Navy / 4000.f), FMath::Abs(Navy / 4000.f - 0.06f) < 0.02f);
	TestFalse(TEXT("J/22 has a sail number"), SampleBoatLivery(0, 77).SailNumber.IsEmpty());
	// The player's boat (seed 0) is 1288, or keeps its last digits inside the class's range (the ILCA read "100000").
	TestEqual(TEXT("player's J/22 number"), SampleBoatLivery(0, 0).SailNumber, FString(TEXT("USA 1288")));
	TestEqual(TEXT("player's ILCA number"), SampleBoatLivery(2, 0).SailNumber, FString(TEXT("161288")));
	// pc/j22-detail: the player's J/22 has white painted spars (Bean's club boats); the fleet mixes painted and anodised
	// evenly; a class without spar finishes keeps its anodised mast.
	TestTrue(TEXT("player's J/22 spars painted"), SampleBoatLivery(0, 0).bSparPainted);
	TestTrue(TEXT("player's J/22 spars white"), SampleBoatLivery(0, 0).Spar.GetLuminance() > 0.75f);
	int32 Painted = 0;
	for (int32 S = 1; S <= 4000; ++S) Painted += SampleBoatLivery(0, uint32(S)).bSparPainted;
	TestTrue(FString::Printf(TEXT("J/22 painted spar share %.3f near 0.5"), Painted / 4000.f), FMath::Abs(Painted / 4000.f - 0.5f) < 0.03f);
	TestFalse(TEXT("Sunfish spars not painted"), SampleBoatLivery(1, 0).bSparPainted);
	return true;
}

// Boat fidelity 1 (docs/boat-fidelity-1): the shared boat library. Each MI_Boat_* slot carries its kind (M_BoatSurface's
// Surface, make_materials.py BOAT_SURFACE), MPC_Boat has the Detail switch the pawn sets per tier, and the hero J/22's
// textured groups take the same wear (Age, Care, Wear) as M_BoatSurface. Skipped (with a warning) before the content is built.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualBoatLibraryTest, "SailingSim.Visual.BoatLibrary", VisualFlags)
bool FVisualBoatLibraryTest::RunTest(const FString& Parameters)
{
	UMaterialParameterCollection* Mpc = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Boats/MPC_Boat.MPC_Boat"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Mpc)
	{
		AddWarning(TEXT("No /Game/Boats/MPC_Boat: run make_materials.py"));
		return true;
	}
	TestNotNull(TEXT("MPC_Boat has Detail"), Mpc->GetScalarParameterByName(TEXT("Detail")));
	const TPair<const TCHAR*, int32> Kinds[] = { { TEXT("Topsides"), 1 }, { TEXT("NonSkid"), 2 }, { TEXT("Stainless"), 3 }, { TEXT("Aluminium"), 4 },
		{ TEXT("PaintedAluminium"), 5 }, { TEXT("Wood"), 6 }, { TEXT("Teak"), 7 }, { TEXT("Rubrail"), 8 }, { TEXT("Rope"), 9 },
		{ TEXT("Sailcloth"), 10 }, { TEXT("SailCover"), 11 }, { TEXT("MastAluminium"), 4 }, { TEXT("BlackPlastic"), 13 }, { TEXT("Webbing"), 14 }, { TEXT("CabinWindow"), 15 }, { TEXT("CrewSkin"), 0 } };
	for (const TPair<const TCHAR*, int32>& K : Kinds)
	{
		const FString Path = FString::Printf(TEXT("/Game/Boats/Materials/MI_Boat_%s.MI_Boat_%s"), K.Key, K.Key);
		const UMaterialInterface* Mi = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		float Surface = -1.f;
		if (TestNotNull(FString::Printf(TEXT("MI_Boat_%s"), K.Key), Mi))
		{
			TestTrue(FString::Printf(TEXT("MI_Boat_%s has Surface"), K.Key), Mi->GetScalarParameterValue(TEXT("Surface"), Surface));
			TestEqual(FString::Printf(TEXT("MI_Boat_%s kind"), K.Key), FMath::RoundToInt(Surface), K.Value);
		}
	}
	const UMaterialInterface* Deck = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Boats/J22Hero/MI_J22H_DeckMould.MI_J22H_DeckMould"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Deck)
	{
		AddWarning(TEXT("No hero J/22 materials: run import_j22_hero.py"));
		return true;
	}
	float Age = 0.f, Care = 0.f;
	FLinearColor Wear;
	TestTrue(TEXT("Hero deck takes Age (unset by default)"), Deck->GetScalarParameterValue(TEXT("Age"), Age) && Age < 0.f);
	TestTrue(TEXT("Hero deck takes Care"), Deck->GetScalarParameterValue(TEXT("Care"), Care));
	TestTrue(TEXT("Hero deck takes Wear"), Deck->GetVectorParameterValue(TEXT("Wear"), Wear));
	return true;
}

// J-Class 15 (docs/jclass-15): Bluebonnet's own surfaces in the boat library. MI_Boat_CastBronze (kind 16) and MI_Boat_Manila
// (kind 17) carry her maps as their own detail pair (make_materials.py BOAT_OWN_MAPS), MI_Boat_VarnishedTeak is varnished
// wood (kind 6, the shared varnish map); the shared parent and every other slot keep the stand-ins, so no other boat loads
// her maps; M_SailCloth takes the cotton switch and weave the pawn sets on her sails; MI_Boat_LaidTeak (kind 18) draws her
// laid deck from the deck's own UV maps. Skipped (with a warning) before the content is rebuilt.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualJClassMaterialsTest, "SailingSim.Visual.JClassMaterials", VisualFlags)
bool FVisualJClassMaterialsTest::RunTest(const FString& Parameters)
{
	auto LoadMi = [](const TCHAR* Slot)
	{
		return LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Boats/Materials/MI_Boat_%s.MI_Boat_%s"), Slot, Slot), nullptr, LOAD_NoWarn | LOAD_Quiet);
	};
	if (!LoadMi(TEXT("CastBronze")))
	{
		AddWarning(TEXT("No MI_Boat_CastBronze: run import_boat_detail.py, then make_materials.py (build_boat_library, build_sail_cloth)"));
		return true;
	}
	const struct { const TCHAR* Slot; int32 Kind; const TCHAR* Own; } Slots[] = {
		{ TEXT("CastBronze"), 16, TEXT("T_JClass_CastBronze") }, { TEXT("Manila"), 17, TEXT("T_JClass_Manila") }, { TEXT("VarnishedTeak"), 6, nullptr } };
	for (const auto& S : Slots)
	{
		const UMaterialInterface* Mi = LoadMi(S.Slot);
		if (!TestNotNull(FString::Printf(TEXT("MI_Boat_%s"), S.Slot), Mi)) continue;
		float Surface = -1.f;
		TestTrue(FString::Printf(TEXT("MI_Boat_%s has Surface"), S.Slot), Mi->GetScalarParameterValue(TEXT("Surface"), Surface));
		TestEqual(FString::Printf(TEXT("MI_Boat_%s kind"), S.Slot), FMath::RoundToInt(Surface), S.Kind);
		const TPair<const TCHAR*, const TCHAR*> Params[] = { { TEXT("OwnDetailN"), TEXT("N") }, { TEXT("OwnDetailM"), TEXT("M") } };
		for (const TPair<const TCHAR*, const TCHAR*>& P : Params)
		{
			const TCHAR* Suffix = P.Value;
			UTexture* Tex = nullptr;
			TestTrue(FString::Printf(TEXT("MI_Boat_%s has OwnDetail%s"), S.Slot, Suffix), Mi->GetTextureParameterValue(P.Key, Tex));
			const bool bHers = Tex && Tex->GetName().StartsWith(TEXT("T_JClass_"));
			if (S.Own) TestEqual(FString::Printf(TEXT("MI_Boat_%s's own %s map"), S.Slot, Suffix), Tex ? Tex->GetName() : FString(), FString::Printf(TEXT("%s_%s"), S.Own, Suffix));
			else TestFalse(FString::Printf(TEXT("MI_Boat_%s has no J-Class map"), S.Slot), bHers);
		}
	}
	// No other slot (the J/22's, the fleet's) carries her maps.
	if (const UMaterialInterface* Topsides = LoadMi(TEXT("Topsides")))
	{
		UTexture* Tex = nullptr;
		Topsides->GetTextureParameterValue(TEXT("OwnDetailN"), Tex);
		TestFalse(TEXT("MI_Boat_Topsides keeps the stand-in"), Tex && Tex->GetName().StartsWith(TEXT("T_JClass_")));
	}
	const UMaterialInterface* Sail = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/MI_Sail_Main.MI_Sail_Main"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (TestNotNull(TEXT("MI_Sail_Main"), Sail))
	{
		float Cloth = -1.f;
		UTexture* Weave = nullptr;
		TestTrue(TEXT("M_SailCloth has Cloth (0 by default)"), Sail->GetScalarParameterValue(TEXT("Cloth"), Cloth) && Cloth == 0.f);
		TestTrue(TEXT("M_SailCloth has ClothN"), Sail->GetTextureParameterValue(TEXT("ClothN"), Weave));
		TestFalse(TEXT("MI_Sail_Main keeps the stand-in weave"), Weave && Weave->GetName().StartsWith(TEXT("T_JClass_")));
	}
	for (const TCHAR* Name : { TEXT("T_JClass_Cotton_N"), TEXT("T_JClass_Cotton_M") })
	{
		TestNotNull(Name, LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/Boats/Detail/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	// Her laid deck (kind 18): MI_Boat_LaidTeak carries deck_bluebonnet.json's planking (LaidA: pitch, seam, plank length,
	// half the king plank), and her hull draws it with the deck's maps (UV2, UV3: four UV sets, export_game.py).
	const UMaterialInterface* Laid = LoadMi(TEXT("LaidTeak"));
	if (!Laid)
	{
		AddWarning(TEXT("No MI_Boat_LaidTeak: run make_materials.py (build_boat_library)"));
		return true;
	}
	float LaidKind = -1.f;
	TestTrue(TEXT("MI_Boat_LaidTeak has Surface"), Laid->GetScalarParameterValue(TEXT("Surface"), LaidKind));
	TestEqual(TEXT("MI_Boat_LaidTeak kind"), FMath::RoundToInt(LaidKind), 18);
	FString DeckText;
	TSharedPtr<FJsonObject> DeckJson;
	if (TestTrue(TEXT("deck_bluebonnet.json reads"), FFileHelper::LoadFileToString(DeckText, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Tools/shipkit/jclass/deck_bluebonnet.json")))
		&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(DeckText), DeckJson) && DeckJson.IsValid()))
	{
		const TSharedPtr<FJsonObject> Planking = DeckJson->GetObjectField(TEXT("deck"))->GetObjectField(TEXT("planking"));
		FLinearColor LaidA = FLinearColor::Black;
		TestTrue(TEXT("MI_Boat_LaidTeak has LaidA"), Laid->GetVectorParameterValue(TEXT("LaidA"), LaidA));
		TestTrue(TEXT("LaidA's plank pitch"), FMath::IsNearlyEqual(LaidA.R, float(Planking->GetNumberField(TEXT("pitch"))), 1e-5f));
		TestTrue(TEXT("LaidA's seam"), FMath::IsNearlyEqual(LaidA.G, float(Planking->GetNumberField(TEXT("seam"))), 1e-5f));
		TestTrue(TEXT("LaidA's plank length"), FMath::IsNearlyEqual(LaidA.B, float(Planking->GetNumberField(TEXT("plank_length"))), 1e-4f));
		TestTrue(TEXT("LaidA's half king plank"), FMath::IsNearlyEqual(LaidA.A, float(Planking->GetNumberField(TEXT("king_plank")) / 2.0), 1e-5f));
	}
	const UStaticMesh* Hull = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Boats/Bluebonnet/SM_Bluebonnet_Hull.SM_Bluebonnet_Hull"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	const int32 LaidSlot = Hull ? Hull->GetMaterialIndex(TEXT("LaidTeak")) : INDEX_NONE;
	if (LaidSlot == INDEX_NONE)
	{
		AddWarning(TEXT("SM_Bluebonnet_Hull has no LaidTeak slot yet: re-export her (export_game.py) and reimport (import_boats.py bluebonnet)"));
		return true;
	}
	TestEqual(TEXT("SM_Bluebonnet_Hull's deck wears MI_Boat_LaidTeak"), Hull->GetMaterial(LaidSlot) ? Hull->GetMaterial(LaidSlot)->GetName() : FString(), FString(TEXT("MI_Boat_LaidTeak")));
	TestTrue(TEXT("SM_Bluebonnet_Hull carries the deck's maps (4 UV sets)"), Hull->GetNumUVChannels(0) >= 4);
#if WITH_EDITORONLY_DATA
	// The maps' numbers as the material reads them: the FBX import flips V, so export_game.py writes 1 - v. YM (UV3.y, |y| of
	// the covering board's inner edge, or 99 where there is none) dips a little below zero only at the stem, where the half
	// breadth runs out under the board's width; read flipped (1 - YM) every 99 was -98, and the whole deck drew as one
	// covering board (the PC stills at 63c2b4cc; deck.py's min is about -0.35).
	if (const FMeshDescription* MD = const_cast<UStaticMesh*>(Hull)->GetMeshDescription(0); MD && Hull->GetNumUVChannels(0) >= 4)
	{
		FStaticMeshConstAttributes Attr(*MD);
		const TPolygonGroupAttributesConstRef<FName> SlotNames = Attr.GetPolygonGroupMaterialSlotNames();
		const TVertexInstanceAttributesConstRef<FVector2f> UVs = Attr.GetVertexInstanceUVs();
		float MinYM = 1e9f, MaxYs = -1e9f, MinYs = 1e9f;
		int32 Count = 0;
		for (const FTriangleID T : MD->Triangles().GetElementIDs())
		{
			if (SlotNames[MD->GetTrianglePolygonGroup(T)] != FName(TEXT("LaidTeak"))) continue;
			for (const FVertexInstanceID V : MD->GetTriangleVertexInstances(T))
			{
				MinYM = FMath::Min(MinYM, UVs.Get(V, 3).Y);
				MinYs = FMath::Min(MinYs, UVs.Get(V, 2).Y);
				MaxYs = FMath::Max(MaxYs, UVs.Get(V, 2).Y);
				++Count;
			}
		}
		TestTrue(TEXT("SM_Bluebonnet_Hull has laid deck faces"), Count > 0);
		TestTrue(FString::Printf(TEXT("the laid deck's YM is over -2 m (min %.3f: -98 is the import's V flip)"), MinYM), MinYM > -2.f);
		TestTrue(FString::Printf(TEXT("the laid deck's Ys spans both sides of the king plank (%.2f .. %.2f m)"), MinYs, MaxYs), MinYs < -1.f && MaxYs > 1.f);
	}
#endif
	return true;
}

// pc/boat-slots: BoatPacks.h matches Tools/blender/boat_packs.json (the builders' packs), and each MI_Boat_<Pack> carries
// its entries' library values (MI_Boat_<entry>): colour, roughness, metallic, clear coat, non-skid, porosity, surface.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualBoatPacksTest, "SailingSim.Visual.BoatPacks", VisualFlags)
bool FVisualBoatPacksTest::RunTest(const FString& Parameters)
{
	FString Text;
	TSharedPtr<FJsonObject> Json;
	if (!TestTrue(TEXT("boat_packs.json reads"), FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Tools/blender/boat_packs.json")))
		&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) && Json.IsValid())) return true;
	int32 JsonPacks = 0;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& P : Json->Values) JsonPacks += P.Key.StartsWith(TEXT("_")) ? 0 : 1;
	TestEqual(TEXT("BoatPacks.h has every pack"), int32(UE_ARRAY_COUNT(SailingBoatPacks::PackNames)), JsonPacks);
	for (const TCHAR* Pack : SailingBoatPacks::PackNames)
	{
		const TArray<TSharedPtr<FJsonValue>>* Listed = nullptr;
		const TConstArrayView<const TCHAR*> Entries = SailingBoatPacks::Entries(Pack);
		if (!TestTrue(FString::Printf(TEXT("%s is in boat_packs.json"), Pack), Json->TryGetArrayField(Pack, Listed))) continue;
		TestEqual(FString::Printf(TEXT("%s entries"), Pack), Entries.Num(), Listed->Num());
		const FString PackPath = FString::Printf(TEXT("/Game/Boats/Materials/MI_Boat_%s.MI_Boat_%s"), Pack, Pack);
		const UMaterialInterface* PackMi = LoadObject<UMaterialInterface>(nullptr, *PackPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!PackMi) AddWarning(FString::Printf(TEXT("No MI_Boat_%s: run make_materials.py"), Pack));
		for (int32 K = 0; K < FMath::Min(Entries.Num(), Listed->Num()); ++K)
		{
			TestEqual(FString::Printf(TEXT("%s entry %d"), Pack, K), FString(Entries[K]), (*Listed)[K]->AsString());
			const FString Path = FString::Printf(TEXT("/Game/Boats/Materials/MI_Boat_%s.MI_Boat_%s"), Entries[K], Entries[K]);
			const UMaterialInterface* Mi = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!PackMi || !TestNotNull(FString::Printf(TEXT("MI_Boat_%s"), Entries[K]), Mi)) continue;
			FLinearColor C = FLinearColor::Black, PC = C, PA = C, PB = C;
			float Rough = 0.f, Metal = 0.f, Coat = 0.f, NonSkid = 0.f, Porosity = 0.f, Surface = 0.f;
			Mi->GetVectorParameterValue(TEXT("Color"), C);
			Mi->GetScalarParameterValue(TEXT("Roughness"), Rough);
			Mi->GetScalarParameterValue(TEXT("Metallic"), Metal);
			Mi->GetScalarParameterValue(TEXT("ClearCoat"), Coat);
			Mi->GetScalarParameterValue(TEXT("NonSkid"), NonSkid);
			Mi->GetScalarParameterValue(TEXT("Porosity"), Porosity);
			Mi->GetScalarParameterValue(TEXT("Surface"), Surface);
			const bool bHas = PackMi->GetVectorParameterValue(FName(*FString::Printf(TEXT("P%dC"), K)), PC)
				&& PackMi->GetVectorParameterValue(FName(*FString::Printf(TEXT("P%dA"), K)), PA) && PackMi->GetVectorParameterValue(FName(*FString::Printf(TEXT("P%dB"), K)), PB);
			TestTrue(FString::Printf(TEXT("MI_Boat_%s entry %d (%s) matches its library slot"), Pack, K, Entries[K]), bHas
				&& PC.Equals(FLinearColor(C.R, C.G, C.B, PC.A), 1e-4f) && FMath::IsNearlyEqual(PA.R, Rough, 1e-4f) && FMath::IsNearlyEqual(PA.G, Metal, 1e-4f)
				&& FMath::IsNearlyEqual(PA.B, Coat, 1e-4f) && FMath::IsNearlyEqual(PA.A, NonSkid, 1e-4f) && FMath::IsNearlyEqual(PB.R, Porosity, 1e-4f)
				&& FMath::IsNearlyEqual(PB.G, Surface, 1e-4f));
		}
	}
	return true;
}

/**
 * Ultra audit item 5: the sails' fine wrinkles (FSailWrinkles). A corner's fan takes a wavelength from Cerda and
 * Mahadevan and an amplitude whose sine takes up exactly the cloth's squeeze; both grow as they should with the load and
 * the distance from the corner; nothing wrinkles with no load and a tight halyard; and a wave too short for the render
 * grid fades out instead of aliasing.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualSailWrinklesTest, "SailingSim.Visual.SailWrinkles", VisualFlags)
bool FVisualSailWrinklesTest::RunTest(const FString& Parameters)
{
	// A J/22 main's clew in 12 kn: about 200 N over a 75 degree corner, 30 cm in.
	double Lambda = 0.0, Amp = 0.0;
	SailCornerWrinkle(200.0, FMath::DegreesToRadians(75.0), 0.3, Lambda, Amp);
	AddInfo(FString::Printf(TEXT("Clew fan at 30 cm, 200 N: wavelength %.0f mm, amplitude %.1f mm"), Lambda * 1000.0, Amp * 1000.0));
	TestTrue(TEXT("The fan's wavelength is a sail's: 10-40 cm"), Lambda > 0.10 && Lambda < 0.40);
	TestTrue(TEXT("Its amplitude is a few millimetres (1-10 mm)"), Amp > 0.001 && Amp < 0.010);
	// The sine takes up the squeeze: (pi A / lambda)^2 = nu T_r / (E_bias t).
	const double Tr = 200.0 / (FMath::DegreesToRadians(75.0) * 0.3);
	const double Squeeze = FSailWrinkles::Poisson * Tr / FSailWrinkles::BiasStiffness;
	TestTrue(TEXT("The wrinkle's extra length is the cloth's squeeze"), FMath::IsNearlyEqual(FMath::Square(UE_DOUBLE_PI * Amp / Lambda), Squeeze, 1e-9));
	double Lambda2, Amp2;
	SailCornerWrinkle(400.0, FMath::DegreesToRadians(75.0), 0.3, Lambda2, Amp2);
	TestTrue(TEXT("Twice the sheet load: shorter, no smaller wrinkles"), Lambda2 < Lambda && Amp2 >= 0.95 * Amp);
	SailCornerWrinkle(200.0, FMath::DegreesToRadians(75.0), 0.6, Lambda2, Amp2);
	TestTrue(TEXT("Further from the corner: longer waves (they coarsen outward)"), Lambda2 > Lambda);

	FSailWrinkles W;
	W.Tack = FVector2D(0.0, 0.0);
	W.Clew = FVector2D(2.9, 0.0);
	W.Head = FVector2D(0.0, 8.0);
	TestEqual(TEXT("No load, tight halyard: no wrinkles"), SailWrinkleCm(W, FVector2D(2.6, 0.2), 0.05f, 0.05f), 0.f);
	W.bOn = true;
	W.SheetN = 200.0;
	float Peak = 0.f, PeakCoarse = 0.f;
	for (int32 K = 0; K < 200; ++K)
	{
		const double A = FMath::DegreesToRadians(100.0 + 70.0 * K / 199.0);
		const FVector2D P = W.Clew + FVector2D(FMath::Cos(A), FMath::Sin(A)) * 0.3;
		Peak = FMath::Max(Peak, FMath::Abs(SailWrinkleCm(W, P, 0.02f, 0.02f)));
		PeakCoarse = FMath::Max(PeakCoarse, FMath::Abs(SailWrinkleCm(W, P, 0.2f, 0.2f)));
	}
	AddInfo(FString::Printf(TEXT("Clew fan on a 2 cm grid: %.2f cm peak; on a 20 cm grid: %.2f cm"), Peak, PeakCoarse));
	TestTrue(TEXT("The fan shows on a fine grid"), Peak > 0.1f && Peak < 1.f);
	TestEqual(TEXT("A grid too coarse for it draws it smooth"), PeakCoarse, 0.f);
	// A soft halyard in a breeze wrinkles the luff, within its first 60 cm only.
	W.SheetN = 0.0;
	W.LuffStrain = 0.004;
	W.LuffTension = 100.0;
	float Luff = 0.f;
	for (int32 K = 0; K < 100; ++K) Luff = FMath::Max(Luff, FMath::Abs(SailWrinkleCm(W, FVector2D(0.1, 2.0 + K * 0.01), 0.03f, 0.03f)));
	TestTrue(TEXT("Luff wrinkles from a soft halyard"), Luff > 0.1f);
	TestEqual(TEXT("None a metre back from the luff"), SailWrinkleCm(W, FVector2D(1.0, 2.0), 0.03f, 0.03f), 0.f);
	return true;
}

/**
 * docs/sail-wrinkles-cost/: FSailWrinkleCache, the per-frame wrinkles on a whole render grid with their fixed part kept,
 * gives SailWrinkleCm's numbers at every vertex (a J/22 main's 73 x 46 grid; light and heavy loads, a soft and a tight
 * halyard, no load), and visits only the vertices a wrinkle can reach.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualSailWrinkleCacheTest, "SailingSim.Visual.SailWrinkleCache", VisualFlags)
bool FVisualSailWrinkleCacheTest::RunTest(const FString& Parameters)
{
	constexpr int32 Rows = 73, Cols = 46;
	auto UVAt = [](int32 R, int32 C)
	{
		const double Y = 8.5 * R / (Rows - 1);
		const double Chord = 2.9 * (1.0 - Y / 8.5) + 0.1;
		return FVector2D(Chord * C / (Cols - 1), Y);
	};
	TArray<FVector4f> Grid;
	Grid.SetNumUninitialized(Rows * Cols);
	for (int32 R = 0; R < Rows; ++R)
	{
		for (int32 C = 0; C < Cols; ++C)
		{
			const FVector2D U = UVAt(R, C);
			const double Du = 0.5 * (FVector2D::Distance(U, UVAt(R, FMath::Min(C + 1, Cols - 1))) + FVector2D::Distance(U, UVAt(R, FMath::Max(C - 1, 0))));
			const double Dv = 0.5 * (FVector2D::Distance(U, UVAt(FMath::Min(R + 1, Rows - 1), C)) + FVector2D::Distance(U, UVAt(FMath::Max(R - 1, 0), C)));
			Grid[R * Cols + C] = FVector4f(float(U.X), float(U.Y), float(Du), float(Dv));
		}
	}
	FSailWrinkles W;
	W.Tack = FVector2D(Grid[0].X, Grid[0].Y);
	W.Clew = FVector2D(Grid[Cols - 1].X, Grid[Cols - 1].Y);
	W.Head = FVector2D(Grid[(Rows - 1) * Cols].X, Grid[(Rows - 1) * Cols].Y);
	FSailWrinkleCache Cache;
	Cache.Build(W, Grid, Rows, Cols);
	const int32 Reached = Cache.Fans[0].Num() + Cache.Fans[1].Num() + Cache.Luff.Num();
	AddInfo(FString::Printf(TEXT("Of %d vertices: clew fan %d, head fan %d, luff %d, normals retaken at %d"), Grid.Num(), Cache.Fans[0].Num(), Cache.Fans[1].Num(), Cache.Luff.Num(), Cache.Near.Num()));
	TestTrue(TEXT("Each kind reaches some vertices"), Cache.Fans[0].Num() > 0 && Cache.Fans[1].Num() > 0 && Cache.Luff.Num() > 0);
	TestTrue(TEXT("Not the whole sail"), Reached < Grid.Num() && Cache.Near.Num() < Grid.Num());
	const double Loads[][3] = { { 200.0, 200.0, 0.004 }, { 600.0, 300.0, 0.002 }, { 50.0, 50.0, 0.0 }, { 0.0, 0.0, 0.004 }, { 2000.0, 2000.0, 0.004 }, { 0.4, 0.4, 0.0 } };
	for (const auto& L : Loads)
	{
		W.SheetN = L[0];
		W.HalyardN = L[1];
		W.LuffStrain = L[2];
		W.LuffTension = 100.0;
		W.bOn = W.SheetN + W.HalyardN > 1.0 || W.LuffStrain > 0.0;
		const uint8 WrinkleKinds = Cache.Offsets(W);
		double MaxDiff = 0.0, Peak = 0.0;
		for (int32 I = 0; I < Grid.Num(); ++I)
		{
			const FVector4f& G = Grid[I];
			const float Ref = SailWrinkleCm(W, FVector2D(G.X, G.Y), G.Z, G.W);
			const float Got = WrinkleKinds ? float(Cache.Offset[I] * Sailing::CmPerMeter) : 0.f;
			MaxDiff = FMath::Max(MaxDiff, double(FMath::Abs(Ref - Got)));
			Peak = FMath::Max(Peak, double(FMath::Abs(Ref)));
		}
		AddInfo(FString::Printf(TEXT("Sheet %.0f N, halyard %.0f N, luff %.3f: peak %.3f cm, largest difference %.2g cm"), L[0], L[1], L[2], Peak, MaxDiff));
		TestTrue(TEXT("The kept wrinkles are SailWrinkleCm's (within a micron)"), MaxDiff < 1e-4);
	}
	TestTrue(TEXT("Nothing on with no load and a tight halyard"), Cache.Offsets(FSailWrinkles()) == 0);
	return true;
}

/**
 * Ultra audit item 7: the polos' looseness (Tools/blender/crew_looseness.py, imported as vertex colour red) is where a
 * shirt hangs free: the hem below the life jacket and the cuffs. A few tenths of the polo is loose, its lowest band is
 * loose and its collar isn't, so M_CrewFabric's wind flutter and lag move only those (a white colour set would flap the
 * whole shirt). A polo with no looseness at all (built before crew_looseness.py: no colours, the outfit's white ones, or
 * none loose) warns and is skipped; M_CrewFabric leaves it still.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualCrewClothLoosenessTest, "SailingSim.Visual.CrewClothLooseness", VisualFlags)
bool FVisualCrewClothLoosenessTest::RunTest(const FString& Parameters)
{
	if (!IFileManager::Get().DirectoryExists(*FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Crew/MetaHumans"))))
	{
		AddWarning(TEXT("Content/Crew/MetaHumans is not installed: nothing to check"));
		return true;
	}
	for (int32 Role = 0; Role < NumMetaHumanRoles; ++Role)
	{
		const FString R = MetaHumanRoleName(Role);
		const USkeletalMesh* Polo = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/Crew/MetaHumans/%s/Clothing/SKM_%s_Polo.SKM_%s_Polo"), *R, *R, *R));
		if (!TestNotNull(*FString::Printf(TEXT("%s's polo loads"), *R), Polo)) continue;
#if WITH_EDITOR
		// (The mesh description: the render buffers' CPU copies may be gone.)
		const FMeshDescription* MD = const_cast<USkeletalMesh*>(Polo)->GetMeshDescription(0);
		if (!TestNotNull(TEXT("It has a mesh description"), MD)) continue;
		const TVertexAttributesConstRef<FVector3f> Pos = MD->GetVertexPositions();
		const TVertexInstanceAttributesConstRef<FVector4f> Col = MD->VertexInstanceAttributes().GetAttributesRef<FVector4f>(MeshAttribute::VertexInstance::Color);
		// A polo built before crew_looseness.py (the PC's crew until the next pack) has no looseness: say so and skip it.
		// A colour set that is all white (the outfit's own, imported first) is a real bug and fails below.
		if (!Col.IsValid() || !Polo->GetHasVertexColors())
		{
			AddWarning(FString::Printf(TEXT("%s: the polo has no vertex colours: polos predate crew_looseness: re-pack the crew"), *R));
			continue;
		}
		float ZMin = 1e9f, ZMax = -1e9f;
		for (const FVertexID V : MD->Vertices().GetElementIDs())
		{
			ZMin = FMath::Min(ZMin, Pos[V].Z);
			ZMax = FMath::Max(ZMax, Pos[V].Z);
		}
		// A polo built before crew_looseness.py carries the outfit's white colours (blue 1: M_CrewFabric reads red only where
		// blue is 0, so it stays still): say so and skip it.
		bool bWhite = true;
		for (const FVertexInstanceID I : MD->VertexInstances().GetElementIDs()) bWhite &= Col[I].Z > 0.5f;
		if (bWhite)
		{
			AddWarning(FString::Printf(TEXT("%s: the polo has no looseness (white colours): polos predate crew_looseness: re-pack the crew"), *R));
			continue;
		}
		int32 N = 0, Loose = 0, Hem = 0, HemLoose = 0, Collar = 0, CollarLoose = 0;
		for (const FVertexInstanceID I : MD->VertexInstances().GetElementIDs())
		{
			const float Z = Pos[MD->GetVertexInstanceVertex(I)].Z;
			const bool bLoose = Col[I].X * (1.f - Col[I].Z) > 0.05f;   // as M_CrewFabric reads it
			++N;
			Loose += bLoose ? 1 : 0;
			if (Z < ZMin + 0.03f * (ZMax - ZMin)) { ++Hem; HemLoose += bLoose ? 1 : 0; }
			if (Z > ZMax - 0.05f * (ZMax - ZMin)) { ++Collar; CollarLoose += bLoose ? 1 : 0; }
		}
		AddInfo(FString::Printf(TEXT("%s: %d of %d vertices loose; the hem band %d of %d, the collar %d of %d"), *R, Loose, N, HemLoose, Hem, CollarLoose, Collar));
		if (Loose == 0)
		{
			AddWarning(FString::Printf(TEXT("%s: no vertex of the polo is loose: polos predate crew_looseness: re-pack the crew"), *R));
			continue;
		}
		TestTrue(FString::Printf(TEXT("%s: a few tenths of the polo is loose, not all of it"), *R), Loose > N / 20 && Loose < N / 2);
		TestTrue(FString::Printf(TEXT("%s: the hem is loose"), *R), Hem > 0 && HemLoose > Hem / 2);
		TestTrue(FString::Printf(TEXT("%s: the collar is not"), *R), CollarLoose == 0);

#endif
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualStormGradeTest, "SailingSim.Visual.StormGrade", VisualFlags)
bool FVisualStormGradeTest::RunTest(const FString& Parameters)
{
	// Feedback #24: under the deck the grade is grey with a storm's contrast and a cold cast in the shadows, not dead grey.
	TestEqual(TEXT("No gloom, no storm grade"), StormGradeAmount(0.2, 0.0), 0.f);
	TestEqual(TEXT("Full gloom, full storm grade"), StormGradeAmount(0.9, 0.0), 1.f);
	TestEqual(TEXT("Not at night (the towns' warm light under the deck)"), StormGradeAmount(0.9, 1.0), 0.f);
	const FStormGrade Fair = StormGradeFor(0.f, false), Storm = StormGradeFor(1.f, false), Old = StormGradeFor(1.f, true);
	TestTrue(TEXT("A fair day is untouched"), Fair.Saturation == 1.f && Fair.Contrast == 1.f && Fair.ShadowGain == FVector4(1.0, 1.0, 1.0, 1.0)
		&& Fair.MidtoneGain == FVector4(1.0, 1.0, 1.0, 1.0) && Fair.LutIntensity == 1.f && Fair.Vignette == 0.45f && Fair.WhiteTempOffset == 0.f);
	TestEqual(TEXT("Classic: the old saturation"), Old.Saturation, 0.3f, 1e-6f);
	TestEqual(TEXT("Classic: the old LUT fade"), Old.LutIntensity, 0.4f, 1e-6f);
	TestTrue(TEXT("Classic: nothing else"), Old.Contrast == 1.f && Old.ShadowGain == FVector4(1.0, 1.0, 1.0, 1.0)
		&& Old.MidtoneGain == FVector4(1.0, 1.0, 1.0, 1.0) && Old.Vignette == 0.45f && Old.WhiteTempOffset == 0.f);
	TestTrue(TEXT("Still grey (Phase 8: storm frames must not read as a clear dusk)"), Storm.Saturation <= 0.5f && Storm.Saturation > Old.Saturation);
	// Bean's first stills: kept warm, the brown lake went sepia.
	TestTrue(TEXT("Not warm: the LUT's warm highlights fade, the white balance cools"), Storm.LutIntensity <= Old.LutIntensity && Storm.WhiteTempOffset < -200.f);
	TestTrue(TEXT("A gentler slate cast in the middle"), Storm.MidtoneGain.Z > 1.0 && Storm.MidtoneGain.X < 1.0
		&& Storm.MidtoneGain.Z - Storm.MidtoneGain.X < Storm.ShadowGain.Z - Storm.ShadowGain.X);
	TestTrue(TEXT("Steeper: deep shelf, bright sails and caps"), Storm.Contrast > 1.1f && Storm.Contrast < 1.3f);
	TestTrue(TEXT("A cold cast in the shadows, blue over red, small"), Storm.ShadowGain.Z > 1.0 && Storm.ShadowGain.X < 1.0
		&& Storm.ShadowGain.Z - Storm.ShadowGain.X < 0.2);
	TestTrue(TEXT("Darker edges"), Storm.Vignette > Fair.Vignette);
	return true;
}

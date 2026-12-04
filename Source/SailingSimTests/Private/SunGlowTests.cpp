#include "Misc/AutomationTest.h"
#include "WaterSurface.h"
#include "Materials/MaterialInterface.h"

#if WITH_DEV_AUTOMATION_TESTS

// Sun glow (docs/sun-glow/): low sun through the thin tops of the waves, M_WaterV4's SunGlow. The shading itself lives in
// make_materials.py (SUN_GLOW_CODE); this holds the switch and that the built material takes the parameter.

namespace
{
	constexpr EAutomationTestFlags SunGlowFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingSunGlowTest, "SailingSim.Visual.SunGlow", SunGlowFlags)
bool FSailingSunGlowTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("On by default"), AWaterSurface::SunGlowStrength(false, 1.f), 1.f, 1e-6f);
	TestEqual(TEXT("-SailingClassicSunGlow: off"), AWaterSurface::SunGlowStrength(true, 1.f), 0.f, 1e-6f);
	TestEqual(TEXT("-SailingClassicSunGlow beats -SailingSunGlow"), AWaterSurface::SunGlowStrength(true, 3.f), 0.f, 1e-6f);
	TestEqual(TEXT("-SailingSunGlow=2"), AWaterSurface::SunGlowStrength(false, 2.f), 2.f, 1e-6f);
	TestEqual(TEXT("Never negative"), AWaterSurface::SunGlowStrength(false, -1.f), 0.f, 1e-6f);
	TestEqual(TEXT("Held to 10"), AWaterSurface::SunGlowStrength(false, 50.f), 10.f, 1e-6f);

	const UMaterialInterface* Water = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_WaterV4.M_WaterV4"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Water)
	{
		AddWarning(TEXT("No M_WaterV4: run scripts/make-content.sh"));
		return true;
	}
	FLinearColor SunGlow;
	TestTrue(TEXT("M_WaterV4 takes SunGlow (rebuild it: MATERIALS_ONLY=build_water_v4)"), Water->GetVectorParameterValue(TEXT("SunGlow"), SunGlow));
	TestEqual(TEXT("SunGlow is on by default"), SunGlow.R, 1.f, 1e-6f);
	return true;
}

#endif

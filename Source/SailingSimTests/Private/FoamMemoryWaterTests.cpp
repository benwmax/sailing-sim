#include "Misc/AutomationTest.h"
#include "WaterSurface.h"
#include "Materials/MaterialInterface.h"

#if WITH_DEV_AUTOMATION_TESTS

// Foam memory (docs/foam-memory/): the layer's size by tier and its switch, and that the built M_WaterV4 takes the layer's
// parameters. The layer itself is held by SailingSim.Visual.FoamMemory.* (FoamMemoryTests.cpp).

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingFoamMemoryWaterTest, "SailingSim.Visual.FoamMemory.Water",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FSailingFoamMemoryWaterTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Low: off"), AWaterSurface::FoamMemoryCells(false, 0, false), 0);
	TestEqual(TEXT("Medium: 256 m at 1 m"), AWaterSurface::FoamMemoryCells(false, 1, false), 256);
	TestEqual(TEXT("High: 256 m (the storm view's budget)"), AWaterSurface::FoamMemoryCells(false, 2, false), 256);
	TestEqual(TEXT("Ultra: 512 m"), AWaterSurface::FoamMemoryCells(false, 2, true), 512);
	TestEqual(TEXT("-SailingNoFoamMemory: off"), AWaterSurface::FoamMemoryCells(true, 2, true), 0);

	const UMaterialInterface* Water = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_WaterV4.M_WaterV4"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Water)
	{
		AddWarning(TEXT("No M_WaterV4: run scripts/make-content.sh"));
		return true;
	}
	FLinearColor Rect, P;
	TestTrue(TEXT("M_WaterV4 takes FoamMemoryRect (rebuild it: MATERIALS_ONLY=build_water_v4)"), Water->GetVectorParameterValue(TEXT("FoamMemoryRect"), Rect));
	TestTrue(TEXT("M_WaterV4 takes FoamMemoryP"), Water->GetVectorParameterValue(TEXT("FoamMemoryP"), P));
	TestEqual(TEXT("The layer is off until the water binds it"), Rect.A, 0.f, 1e-6f);
	TestEqual(TEXT("Bubble glow on by default"), P.R, 1.f, 1e-6f);
	TestEqual(TEXT("O2 gale rows on by default"), P.G, 1.f, 1e-6f);
	UTexture* Memory = nullptr;
	TestTrue(TEXT("M_WaterV4 takes the FoamMemory texture"), Water->GetTextureParameterValue(TEXT("FoamMemory"), Memory));
	return true;
}

#endif

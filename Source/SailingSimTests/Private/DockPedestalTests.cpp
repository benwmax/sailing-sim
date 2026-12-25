#include "Misc/AutomationTest.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace DockPedestalTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
}

// The club docks' shore power pedestal (Tools/blender/build_docks.py pedestal(), docs/dock-hardware/pedestal.md): one
// Nanite mesh with no classic LOD chain, 1.12 m from the deck to the cap with its origin on the deck, the footprint the
// placements were laid out for, and its nine slots in order, each on its kit look (import_world.py WORLD_SLOTS).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualDockPedestalTest, "SailingSim.Visual.DockPedestal", DockPedestalTestsLocal::Flags)
bool FVisualDockPedestalTest::RunTest(const FString& Parameters)
{
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/World/Docks/SM_Dock_Pedestal.SM_Dock_Pedestal"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!TestNotNull(TEXT("SM_Dock_Pedestal"), Mesh))
	{
		return false;
	}
	TestTrue(TEXT("Nanite"), Mesh->IsNaniteEnabled());
	TestEqual(TEXT("One LOD (Nanite does the distance reduction)"), Mesh->GetNumLODs(), 1);

	const FBox B = Mesh->GetBoundingBox();
	TestTrue(FString::Printf(TEXT("Stands on the deck (bottom %.2f cm)"), B.Min.Z), FMath::Abs(B.Min.Z) < 0.5);
	TestTrue(FString::Printf(TEXT("1.12 m to the cap (%.2f cm)"), B.Max.Z), FMath::Abs(B.Max.Z - 112.0) < 0.5);
	TestTrue(FString::Printf(TEXT("Footprint about 35 cm (%.2f x %.2f cm)"), B.GetSize().X, B.GetSize().Y),
		FMath::Abs(B.GetSize().X - 34.7) < 1.0 && FMath::Abs(B.GetSize().Y - 34.7) < 1.0);
	TestTrue(FString::Printf(TEXT("Centred on its origin (%.2f, %.2f cm)"), B.GetCenter().X, B.GetCenter().Y),
		FMath::Abs(B.GetCenter().X) < 1.0 && FMath::Abs(B.GetCenter().Y) < 1.0);

	// The old pedestal's six slots in its order, then the hose's rubber, the red handle and tabs, and the worn foot.
	static const TCHAR* const Slots[][2] = {
		{ TEXT("Dark"), TEXT("MI_World_Tyre") }, { TEXT("Steel"), TEXT("MI_World_Steel") }, { TEXT("White"), TEXT("MI_World_White") },
		{ TEXT("Trim"), TEXT("MI_World_Trim") }, { TEXT("Glass"), TEXT("MI_World_Glass") }, { TEXT("LampGlow"), TEXT("MI_World_LampGlow") },
		{ TEXT("Floats"), TEXT("MI_World_Floats") }, { TEXT("SafetyRed"), TEXT("MI_World_SafetyRed") }, { TEXT("Roof"), TEXT("MI_World_Roof") } };
	const TArray<FStaticMaterial>& Have = Mesh->GetStaticMaterials();
	if (!TestEqual(TEXT("Nine slots"), Have.Num(), int32(UE_ARRAY_COUNT(Slots))))
	{
		return false;
	}
	for (int32 I = 0; I < Have.Num(); ++I)
	{
		TestEqual(FString::Printf(TEXT("Slot %d"), I), Have[I].MaterialSlotName.ToString(), FString(Slots[I][0]));
		TestTrue(FString::Printf(TEXT("Slot %s on %s"), Slots[I][0], Slots[I][1]),
			Have[I].MaterialInterface && Have[I].MaterialInterface->GetName() == Slots[I][1]);
	}
	return true;
}

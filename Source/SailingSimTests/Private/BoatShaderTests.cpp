#include "Misc/AutomationTest.h"
#include "Engine/Texture2D.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Internationalization/Regex.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags BoatShaderFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
}

/**
 * docs/lee-topside-patch/: the boats' shared shader (make_materials.py BOAT_CODE, M_BoatSurface and M_BoatMast) has no
 * conditional between two bare literals. DXC makes one a double, Metal's ray-tracing hit shaders refuse FP64 ("Unhandled
 * FP64 usage"), and the material fell back to the default on High (every AI boat, the ghost and the marina's boats).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualBoatShaderLiteralsTest, "SailingSim.Visual.BoatShaderLiterals", BoatShaderFlags)
bool FVisualBoatShaderLiteralsTest::RunTest(const FString& Parameters)
{
	FString Script;
	if (!FFileHelper::LoadFileToString(Script, *FPaths::Combine(FPaths::ProjectDir(), TEXT("scripts/make_materials.py"))))
	{
		AddWarning(TEXT("scripts/make_materials.py not found"));
		return true;
	}
	const int32 Start = Script.Find(TEXT("BOAT_CODE = r\"\"\""));
	if (!TestTrue(TEXT("BOAT_CODE found"), Start != INDEX_NONE)) return false;
	const int32 End = Script.Find(TEXT("\"\"\""), ESearchCase::CaseSensitive, ESearchDir::FromStart, Start + 16);
	const int32 Finish = Script.Find(TEXT("FLEET_FINISH = r\"\"\""));
	if (!TestTrue(TEXT("FLEET_FINISH found"), Finish != INDEX_NONE)) return false;
	const int32 FinishEnd = Script.Find(TEXT("\"\"\""), ESearchCase::CaseSensitive, ESearchDir::FromStart, Finish + 19);
	const FString Code = Script.Mid(Start, End - Start) + Script.Mid(Finish, FinishEnd - Finish);
	FRegexMatcher Literal(FRegexPattern(TEXT("\\?\\s*-?[0-9]+(\\.[0-9]+)?\\s*:\\s*-?[0-9]+(\\.[0-9]+)?(?![0-9.f])")), Code);
	int32 Found = 0;
	while (Literal.FindNext())
	{
		++Found;
		AddError(FString::Printf(TEXT("BOAT_CODE: a conditional between bare literals (type them, 0.5f): %s"), *Literal.GetCaptureGroup(0)));
	}
	TestEqual(TEXT("bare-literal conditionals in BOAT_CODE"), Found, 0);
	return true;
}

// Check the two shared maps and the finish control on every boat parent.
// A disconnected clear coat can leave the base normal visible but lose the polish.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGelcoatTest, "SailingSim.Visual.Gelcoat", BoatShaderFlags)
bool FGelcoatTest::RunTest(const FString&)
{
	for (const TCHAR* Name : { TEXT("Surface"), TEXT("Mast"), TEXT("Packed") })
	{
		const FString Path = FString(TEXT("/Game/Boats/Materials/M_Boat")) + Name;
		const UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, *Path);
		if (!TestNotNull(Path, Mat)) continue;
		float Value = 0.f;
		TestTrue(Path + TEXT(" clear coat"), Mat->GetScalarParameterValue(TEXT("ClearCoatRoughness"), Value) && Value > 0.f);
	}
	for (const TCHAR* Kind : { TEXT("N"), TEXT("M") })
	{
		const FString Path = FString(TEXT("/Game/Boats/Detail/T_Detail_Gelcoat_")) + Kind;
		const UTexture2D* Map = LoadObject<UTexture2D>(nullptr, *Path);
		if (!TestNotNull(Path, Map)) continue;
		TestFalse(Path + TEXT(" linear"), Map->SRGB != 0);
		TestTrue(Path + TEXT(" compression"), Map->CompressionSettings == (Kind[0] == 'N' ? TC_Normalmap : TC_Masks));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPortlightGlassTest, "SailingSim.Visual.PortlightGlass", BoatShaderFlags)
bool FPortlightGlassTest::RunTest(const FString&)
{
	const UMaterial* Parent = LoadObject<UMaterial>(nullptr, TEXT("/Game/Boats/Materials/M_BoatGlazing"));
	if (!TestNotNull(TEXT("Shared glazing"), Parent)) return false;
	TestTrue(TEXT("Translucent from both sides"), Parent->IsTwoSided() && Parent->GetBlendMode() == BLEND_Translucent);
	for (const FString& Tag : { FString(TEXT("C22Hero")), FString(TEXT("Bluebonnet")) })
	{
		const bool bSmall = Tag == TEXT("C22Hero");
		const FString Base = TEXT("/Game/Boats/") + Tag + TEXT("/");
		const FString Prefix = TEXT("SM_") + Tag + TEXT("_");
		const UStaticMesh* Pane = LoadObject<UStaticMesh>(nullptr, *(Base + Prefix + TEXT("Glass")));
		const FString Label = bSmall ? TEXT("CabinPortlight") : TEXT("BronzePortlight");
		const UStaticMesh* Sample = LoadObject<UStaticMesh>(nullptr, *(Base + TEXT("Details/Deck/") + Prefix + Label));
		if (!TestNotNull(Tag, Pane) || !TestNotNull(Label, Sample)) continue;
		const UMaterialInterface* Glass = Pane->GetMaterial(0);
		if (!TestNotNull(Tag + TEXT(" pane finish"), Glass)) continue;
		TestTrue(Tag + TEXT(" shared glass"), Glass->GetMaterial() == Parent);
		TestTrue(Tag + TEXT(" Gallery match"), Sample->GetMaterial(Sample->GetMaterialIndex(TEXT("CabinWindow"))) == Glass);
		float Density = 0.f;
		TestTrue(Tag + TEXT(" tint"), Glass->GetScalarParameterValue(TEXT("CabinDensity"), Density)
			&& FMath::IsNearlyEqual(Density, bSmall ? .69f : .47f));
		TestTrue(Tag + TEXT(" pane coordinates and type"), Pane->GetNumUVChannels(0) >= 2);
	}
	return true;
}

#endif

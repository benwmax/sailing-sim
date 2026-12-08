// Ocean storm grade (docs/ocean-grade/, storm plan O5): three looks for the storm grade at sea, off until Bean picks one,
// and the lake's grade never changes whatever the setting.
#include "Misc/AutomationTest.h"
#include "HAL/IConsoleManager.h"
#include "VisualPipeline.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace OceanGradeTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	bool Same(const FStormGrade& A, const FStormGrade& B)
	{
		return A.Saturation == B.Saturation && A.Contrast == B.Contrast && A.ShadowGain == B.ShadowGain && A.MidtoneGain == B.MidtoneGain
			&& A.LutIntensity == B.LutIntensity && A.Vignette == B.Vignette && A.WhiteTempOffset == B.WhiteTempOffset;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingOceanGradeTest, "SailingSim.Visual.OceanGrade", OceanGradeTestsLocal::Flags)
bool FSailingOceanGradeTest::RunTest(const FString&)
{
	using namespace OceanGradeTestsLocal;
	IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(TEXT("sailing.OceanGrade"));
	TestNotNull(TEXT("sailing.OceanGrade exists"), Var);
	if (!Var) return false;
	OceanGradeLook(false);   // reads the launch arg once, before the setting is changed here
	const int32 Was = Var->GetInt();
	// The lake: look 0 whatever the setting, so its grade is today's, bit for bit.
	bool bLakeSame = true;
	for (int32 Setting = 0; Setting <= 2; ++Setting)
	{
		Var->Set(Setting, ECVF_SetByCode);
		bLakeSame &= OceanGradeLook(false) == 0;
		TestEqual(FString::Printf(TEXT("At sea the setting %d is the look"), Setting), OceanGradeLook(true), Setting);
	}
	Var->Set(Was, ECVF_SetByCode);
	TestTrue(TEXT("The lake's look is always today's"), bLakeSame);
	bool bOffSame = true, bClassicSame = true;
	for (float S = 0.f; S <= 1.0001f; S += 0.1f)
	{
		bOffSame &= Same(StormGradeFor(S, false, 0), StormGradeFor(S, false));
		for (int32 Look = 0; Look <= 2; ++Look) bClassicSame &= Same(StormGradeFor(S, true, Look), StormGradeFor(S, true));
	}
	TestTrue(TEXT("Look 0 (A) is today's grade"), bOffSame);
	TestTrue(TEXT("The classic grade ignores the look"), bClassicSame);
	const FStormGrade A = StormGradeFor(1.f, false, 0), B = StormGradeFor(1.f, false, 1), C = StormGradeFor(1.f, false, 2);
	TestTrue(TEXT("B keeps more colour (0.55, not 0.4)"), FMath::IsNearlyEqual(B.Saturation, 0.55f, 1e-4f) && FMath::IsNearlyEqual(A.Saturation, 0.4f, 1e-4f));
	TestTrue(TEXT("B keeps today's white balance"), B.WhiteTempOffset == A.WhiteTempOffset);
	TestTrue(TEXT("C keeps B's colour"), C.Saturation == B.Saturation);
	TestTrue(TEXT("C's whites stay white (a third of the cooler shift)"), FMath::IsNearlyEqual(C.WhiteTempOffset, -150.f, 1e-2f));
	TestTrue(TEXT("C keeps the slate cast in the shadows"), C.ShadowGain == A.ShadowGain);
	TestTrue(TEXT("In fair weather all three are the same"), Same(StormGradeFor(0.f, false, 2), StormGradeFor(0.f, false)));
	return true;
}

#endif

#include "Misc/AutomationTest.h"
#include "StormUnderside.h"
#include "Materials/MaterialInterface.h"
#include "UObject/SoftObjectPath.h"

// docs/storm-underside/ (Dec 11 rework): the underside's look numbers arrive (defaults, -SailingUnder= over them, the debug
// mode), and the cloud materials carry the parameters with the same defaults. The shader text itself is checked offline
// by Tools/clouds/check_sky_churn.py (view samples only, no density change, rolls never finer than the march).

namespace StormUndersideTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingStormUndersideArgsTest, "SailingSim.Visual.StormUnderside.Args", StormUndersideTestsLocal::Flags)
bool FSailingStormUndersideArgsTest::RunTest(const FString&)
{
	using namespace SailingStormUnderside;
	float N[kNumbers];
	TestEqual(TEXT("No list sets nothing"), Resolve(FString(), -1, N), 0);
	for (int32 i = 0; i < kNumbers; ++i) TestEqual(*FString::Printf(TEXT("Default %d"), i), N[i], kUnderDefaults[i]);
	TestEqual(TEXT("Debug off by default"), N[kDebugIndex], 0.f);

	// A short list overrides the first numbers only, in A.xyzw, B.xyzw, C.xyzw order; spaces, semicolons and quotes are fine.
	TestEqual(TEXT("Three numbers set"), Resolve(TEXT("\"0.5, 0.02;0.1\""), -1, N), 3);
	TestEqual(TEXT("Deck modulation"), N[0], 0.5f);
	TestEqual(TEXT("Pale gain"), N[1], 0.02f);
	TestEqual(TEXT("Lump share"), N[2], 0.1f);
	TestEqual(TEXT("Slope gain keeps its default"), N[3], kUnderDefaults[3]);
	TestEqual(TEXT("Wavelength keeps its default"), N[4], kUnderDefaults[4]);

	// The debug mode: from the list's eighth number or -SailingUnderDebug (which wins), rounded and clamped to 0..kDebugModes.
	Resolve(TEXT("0.35,0.012,0.35,1,700,2500,350,2"), -1, N);
	TestEqual(TEXT("Wavelength from the list"), N[4], 700.f);
	TestEqual(TEXT("Debug from the list"), N[kDebugIndex], 2.f);
	Resolve(TEXT("0.35,0.012,0.35,1,700,2500,350,2"), 1, N);
	TestEqual(TEXT("-SailingUnderDebug wins"), N[kDebugIndex], 1.f);
	Resolve(FString(), 9, N);
	TestEqual(TEXT("Debug clamped to the last mode"), N[kDebugIndex], float(kDebugModes));
	Resolve(TEXT("1,1,1,1,1,1,1,1,1,1,1,1,99,99"), -1, N);
	TestEqual(TEXT("Numbers past twelve are ignored"), N[11], 1.f);

	// Packing: three vectors, A B C.
	Resolve(FString(), -1, N);
	const FLinearColor B = Vector(N, 1);
	TestEqual(TEXT("B.x is the wavelength"), B.R, kUnderDefaults[4]);
	TestEqual(TEXT("B.w is the debug mode"), B.A, 0.f);
	TestEqual(TEXT("C.w is the reach over the base"), Vector(N, 2).A, kUnderDefaults[11]);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingStormUndersideMaterialsTest, "SailingSim.Visual.StormUnderside.Materials", StormUndersideTestsLocal::Flags)
bool FSailingStormUndersideMaterialsTest::RunTest(const FString&)
{
	using namespace SailingStormUnderside;
	// The live clouds and the sky cache carry the three vectors with the C++ defaults (a rebuild of build_cloud_layers and
	// build_cloud_cache puts them there; a material without them would ignore every look number silently).
	for (const TCHAR* Path : { TEXT("/Game/Materials/M_CloudLayers.M_CloudLayers"), TEXT("/Game/Materials/M_CloudCache.M_CloudCache") })
	{
		UMaterialInterface* M = Cast<UMaterialInterface>(FSoftObjectPath(Path).TryLoad());
		if (!TestNotNull(*FString::Printf(TEXT("%s loads"), Path), M)) continue;
		for (int32 V = 0; V < 3; ++V)
		{
			const FString Name = FString::Printf(TEXT("CloudUnder%c"), TCHAR('A' + V));
			FLinearColor Got;
			if (!TestTrue(*FString::Printf(TEXT("%s has %s"), Path, *Name), M->GetVectorParameterValue(FHashedMaterialParameterInfo(*Name), Got))) continue;
			const float Want[4] = { kUnderDefaults[4 * V], kUnderDefaults[4 * V + 1], kUnderDefaults[4 * V + 2], kUnderDefaults[4 * V + 3] };
			TestTrue(*FString::Printf(TEXT("%s %s defaults = kUnderDefaults"), Path, *Name),
				FMath::IsNearlyEqual(Got.R, Want[0], 1e-4f) && FMath::IsNearlyEqual(Got.G, Want[1], 1e-4f)
				&& FMath::IsNearlyEqual(Got.B, Want[2], 1e-4f) && FMath::IsNearlyEqual(Got.A, Want[3], 1e-4f));
		}
	}
	return true;
}

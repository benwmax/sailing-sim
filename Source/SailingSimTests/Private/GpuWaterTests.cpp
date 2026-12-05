// docs/gpu-water/: the GPU short waves' checks (GpuWaveChecks.h), the same scripts/gpu-water-check.sh runs: the compute
// shaders' own arithmetic (Shaders/Private/SailingWaveFFTCommon.ush, read as C++) against the CPU water. No GPU needed, so
// they run headless; -SailingGpuWaterCheck in a real run holds the GPU's own maps to the CPU (the log's "GPU water check").
#include "Misc/AutomationTest.h"
#include "GpuWaveChecks.h"
#include "WaterSurface.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

namespace
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	bool Report(FAutomationTestBase& Test, const FGpuWaveCheck& Check)
	{
		for (const std::string& Line : Check.Lines) Test.AddInfo(UTF8_TO_TCHAR(Line.c_str()));
		Test.TestTrue(UTF8_TO_TCHAR(Check.Name.c_str()), Check.bPass);
		return true;
	}
}

#define GPU_WATER_TEST(Name) \
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGpuWater##Name##Test, "SailingSim.Visual.GpuWater." #Name, Flags) \
	bool FGpuWater##Name##Test::RunTest(const FString& Parameters) { return Report(*this, GpuWaveChecks::Name()); }

GPU_WATER_TEST(MatchesCpu)
GPU_WATER_TEST(LongClock)
GPU_WATER_TEST(CapJacobian)
GPU_WATER_TEST(FoldTable)
GPU_WATER_TEST(Mips)
GPU_WATER_TEST(RoundTrip)

#undef GPU_WATER_TEST

// The modes are turned to the minute, so the shader's phase never runs past 90 s in float (LongClock's bound).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGpuWaterModesBaseTest, "SailingSim.Visual.GpuWater.ModesBase", Flags)
bool FGpuWaterModesBaseTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("base at 0"), AWaterSurface::GpuModesBase(0.0), 0.0);
	TestEqual(TEXT("base at 59.99 s"), AWaterSurface::GpuModesBase(59.99), 0.0);
	TestEqual(TEXT("base at 60 s"), AWaterSurface::GpuModesBase(60.0), 60.0);
	TestEqual(TEXT("base at a day and a bit"), AWaterSurface::GpuModesBase(86400.0 + 125.5), 86400.0 + 120.0);
	return true;
}

#endif

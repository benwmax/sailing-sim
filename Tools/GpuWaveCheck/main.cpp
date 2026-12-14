// docs/gpu-water/: the GPU short waves' checks standalone (no Unreal, no GPU): the compute shaders' own arithmetic
// (Shaders/Private/SailingWaveFFTCommon.ush) run on the CPU against FWaveDetail. The same checks as
// SailingSim.Visual.GpuWater.*. Usage: scripts/gpu-water-check.sh
#include "GpuWaveChecks.h"
#include <cstdio>

int main()
{
	int Failed = 0;
	for (const Sailing::FGpuWaveCheck& C : Sailing::GpuWaveChecks::RunAll())
	{
		std::printf("%s %s\n", C.bPass ? "PASS" : "FAIL", C.Name.c_str());
		for (const std::string& L : C.Lines) std::printf("    %s\n", L.c_str());
		if (!C.bPass) ++Failed;
	}
	std::printf("%d failed\n", Failed);
	return Failed == 0 ? 0 : 1;
}

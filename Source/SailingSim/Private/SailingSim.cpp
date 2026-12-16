#include "SailingSim.h"
#include "Modules/ModuleManager.h"

#if PLATFORM_MAC && !WITH_EDITOR && IS_MONOLITHIC
#include "BenchRunner.h"
#include "Misc/CommandLine.h"
#include "Misc/DelayedAutoRegister.h"

// Direct packaged benchmarks bypass the launcher. Unreal caches CanEverRenderAudio
// at IniSystemReady, before StartupModule. Editor runs get -nosound from the launcher.
static FDelayedAutoRegisterHelper GSailingMacBenchAudio(EDelayedRegisterRunPhase::FileSystemReady, []()
{
	float Seconds = 0.f;
	if (FParse::Value(SailingArgs::Dev(), TEXT("SailingBench="), Seconds) && Seconds > 0.f
		&& !FParse::Param(FCommandLine::Get(), TEXT("EnableSound"))
		&& !FParse::Param(FCommandLine::Get(), TEXT("NoSound")))
	{
		FCommandLine::Append(TEXT(" -nosound"));
	}
});
#endif

DEFINE_LOG_CATEGORY(LogSailing);

IMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl, SailingSim, "SailingSim");

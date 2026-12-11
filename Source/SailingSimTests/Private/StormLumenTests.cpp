#include "Misc/AutomationTest.h"
#include "HAL/IConsoleManager.h"
#include "StormLumen.h"
#include "SailingEnvironment.h"
#include "BareTestWorld.h"

#if WITH_DEV_AUTOMATION_TESTS

// Storm Lumen (docs/storm-lumen/, StormLumen.h): on High the GI is off under the storm deck (past 0.7 cloud darkness, back
// under 0.6), switched per view through ShowFlag.LumenGlobalIllumination. The scalability variable
// r.Lumen.DiffuseIndirect.Allow rebuilt every component's render state at each switch (frames of 92-167 ms on the Mac), so
// the default route must never write it; -SailingClassicStormLumen still does, to compare.

struct FStormLumenTestAccess
{
	static void Set(ASailingEnvironment& E, bool bOff, double Darkness) { E.SetStormLumenOff(bOff, Darkness); }
	static bool IsOff(const ASailingEnvironment& E) { return E.bStormLumenOff; }
	static void EndPlay(ASailingEnvironment& E) { E.EndPlay(EEndPlayReason::Quit); }
};

namespace StormLumenTestsLocal
{
	constexpr EAutomationTestFlags StormLumenFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	IConsoleVariable* Var(const TCHAR* Name) { return IConsoleManager::Get().FindConsoleVariable(Name); }

	/** Puts both variables back the way the test found them (a failing test mustn't leave the editor's GI off). */
	struct FRestoreVariables
	{
		FString Allow, ShowFlag;
		FRestoreVariables()
		{
			if (IConsoleVariable* A = Var(SailingStormLumen::ClassicVariable)) Allow = A->GetString();
			if (IConsoleVariable* S = Var(SailingStormLumen::ShowFlagVariable)) ShowFlag = S->GetString();
		}
		~FRestoreVariables()
		{
			if (IConsoleVariable* A = Var(SailingStormLumen::ClassicVariable); A && !Allow.IsEmpty()) A->Set(*Allow, ECVF_SetByCode);
			if (IConsoleVariable* S = Var(SailingStormLumen::ShowFlagVariable); S && !ShowFlag.IsEmpty()) S->Set(*ShowFlag, ECVF_SetByCode);
		}
	};

	/** The storm's darkness rising through the deck and falling back, in 0.01 steps, both edges crossed twice. */
	TArray<double> DarknessRamp()
	{
		TArray<double> Out;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			for (int32 I = 0; I <= 100; ++I) Out.Add(I * 0.01);
			for (int32 I = 100; I >= 0; --I) Out.Add(I * 0.01);
		}
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStormLumenRuleTest, "SailingSim.Visual.StormLumen.Rule", StormLumenTestsLocal::StormLumenFlags)
bool FStormLumenRuleTest::RunTest(const FString& Parameters)
{
	using namespace SailingStormLumen;
	// The 0.7 / 0.6 edges are unchanged: off past 0.7, held off down to 0.6, on below; never on another tier.
	TestFalse(TEXT("On at 0.70"), WantOff(true, 0.70, false));
	TestTrue(TEXT("Off past 0.70"), WantOff(true, 0.71, false));
	TestTrue(TEXT("Held off at 0.65"), WantOff(true, 0.65, true));
	TestFalse(TEXT("Not switched off at 0.65"), WantOff(true, 0.65, false));
	TestFalse(TEXT("Back on at 0.60"), WantOff(true, 0.60, true));
	TestFalse(TEXT("Never off outside High (or with -SailingFullStormLumen)"), WantOff(false, 1.0, false));
	// The values each route writes.
	TestEqual(TEXT("Show flag forced off"), RouteValue(ERoute::PerView, true), 0);
	TestEqual(TEXT("Show flag left to the view"), RouteValue(ERoute::PerView, false), 2);
	TestEqual(TEXT("Classic off"), RouteValue(ERoute::Classic, true), 0);
	TestEqual(TEXT("Classic on"), RouteValue(ERoute::Classic, false), 1);
	// Through a ramp up and down: one switch each way per pass, no flicker at either edge.
	bool bOff = false;
	int32 Switches = 0;
	for (double D : StormLumenTestsLocal::DarknessRamp())
	{
		const bool bNext = WantOff(true, D, bOff);
		Switches += bNext != bOff;
		bOff = bNext;
	}
	TestEqual(TEXT("Two passes switch four times"), Switches, 4);
	TestFalse(TEXT("On after the deck clears"), bOff);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStormLumenRouteTest, "SailingSim.Visual.StormLumen.Route", StormLumenTestsLocal::StormLumenFlags)
bool FStormLumenRouteTest::RunTest(const FString& Parameters)
{
	using namespace SailingStormLumen;
	using StormLumenTestsLocal::Var;
	StormLumenTestsLocal::FRestoreVariables Restore;
	IConsoleVariable* Allow = Var(ClassicVariable);
	IConsoleVariable* Flag = Var(ShowFlagVariable);
	if (!TestNotNull(TEXT("r.Lumen.DiffuseIndirect.Allow exists"), Allow) || !TestNotNull(TEXT("ShowFlag.LumenGlobalIllumination exists"), Flag)) return false;

	// The per-view route across the ramp: the scalability variable never changes, the show flag follows the deck.
	Allow->Set(TEXT("1"), ECVF_SetByCode);
	Flag->Set(TEXT("2"), ECVF_SetByCode);
	bool bOff = false;
	int32 AllowChanges = 0, Wrong = 0;
	for (double D : StormLumenTestsLocal::DarknessRamp())
	{
		const bool bNext = WantOff(true, D, bOff);
		if (bNext != bOff) TestTrue(TEXT("The show flag's variable is found"), Apply(ERoute::PerView, bNext));
		bOff = bNext;
		AllowChanges += Allow->GetInt() != 1;
		Wrong += Flag->GetInt() != (bOff ? 0 : 2);
	}
	TestEqual(TEXT("r.Lumen.DiffuseIndirect.Allow never changes"), AllowChanges, 0);
	TestEqual(TEXT("The show flag is off under the deck and left to the view outside it"), Wrong, 0);

	// The classic route (-SailingClassicStormLumen) still writes the scalability variable, and only it.
	TestTrue(TEXT("Classic off"), Apply(ERoute::Classic, true));
	TestEqual(TEXT("Classic off sets Allow 0"), Allow->GetInt(), 0);
	TestEqual(TEXT("Classic leaves the show flag alone"), Flag->GetInt(), 2);
	TestTrue(TEXT("Classic on"), Apply(ERoute::Classic, false));
	TestEqual(TEXT("Classic on sets Allow 1"), Allow->GetInt(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStormLumenActorTest, "SailingSim.Visual.StormLumen.Actor", StormLumenTestsLocal::StormLumenFlags)
bool FStormLumenActorTest::RunTest(const FString& Parameters)
{
	using namespace SailingStormLumen;
	using StormLumenTestsLocal::Var;
	StormLumenTestsLocal::FRestoreVariables Restore;
	IConsoleVariable* Allow = Var(ClassicVariable);
	IConsoleVariable* Flag = Var(ShowFlagVariable);
	if (!TestNotNull(TEXT("r.Lumen.DiffuseIndirect.Allow exists"), Allow) || !TestNotNull(TEXT("ShowFlag.LumenGlobalIllumination exists"), Flag)) return false;
	Allow->Set(TEXT("1"), ECVF_SetByCode);
	Flag->Set(TEXT("2"), ECVF_SetByCode);

	// The environment's own switch and EndPlay, on an actor that never began play (its BeginPlay builds the sky and wants
	// a map): the switch is the code the tick calls, EndPlay the restore a reload or quit runs.
	FBareTestWorld Bare(TEXT("StormLumenWorld"));
	ASailingEnvironment* Env = Bare.World->SpawnActorDeferred<ASailingEnvironment>(ASailingEnvironment::StaticClass(), FTransform::Identity);
	if (!TestNotNull(TEXT("Environment spawns"), Env)) return false;
	FStormLumenTestAccess::Set(*Env, true, 0.8);
	TestTrue(TEXT("Off under the deck"), FStormLumenTestAccess::IsOff(*Env));
	TestEqual(TEXT("Show flag forced off"), Flag->GetInt(), 0);
	TestEqual(TEXT("Allow untouched going off"), Allow->GetInt(), 1);
	FStormLumenTestAccess::Set(*Env, false, 0.5);
	TestFalse(TEXT("Back on as the deck breaks"), FStormLumenTestAccess::IsOff(*Env));
	TestEqual(TEXT("Show flag left to the view"), Flag->GetInt(), 2);
	TestEqual(TEXT("Allow untouched coming back"), Allow->GetInt(), 1);
	FStormLumenTestAccess::Set(*Env, true, 0.9);
	FStormLumenTestAccess::EndPlay(*Env);
	TestFalse(TEXT("EndPlay turns it back on"), FStormLumenTestAccess::IsOff(*Env));
	TestEqual(TEXT("EndPlay leaves the show flag to the view"), Flag->GetInt(), 2);
	TestEqual(TEXT("Allow untouched through EndPlay"), Allow->GetInt(), 1);
	Env->Destroy();
	return true;
}

#endif

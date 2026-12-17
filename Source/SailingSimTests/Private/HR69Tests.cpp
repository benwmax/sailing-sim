#include "Misc/AutomationTest.h"
#include "HR69Walk.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHR69WalkTest, "SailingSim.Fleet.HR69Walk",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FHR69WalkTest::RunTest(const FString&)
{
	using namespace HR69Walk;
	TestTrue(TEXT("Companionway landing clear"), Clear(Entrance()));
	TestFalse(TEXT("Inside the saloon table"), Clear(FVector2D(-0.5, 0.95)));
	TestTrue(TEXT("A hitch cannot take the camera through the engine room"),
		Move(FVector2D(-1.75, 0), FVector2D(-5, 0)).X > -2);
	// Flood the floor at 5 cm. All the open rooms need to connect to the bottom of the steps.
	auto Metres = [](FIntPoint P) { return FVector2D(P.X * .05, P.Y * .05); };
	TArray<FIntPoint> Stack = { FIntPoint(-35, -13) };
	TSet<FIntPoint> Visited;
	while (Stack.Num())
	{
		const FIntPoint P = Stack.Pop(EAllowShrinking::No);
		if (Visited.Contains(P) || !Clear(Metres(P))) continue;
		Visited.Add(P);
		for (const FIntPoint D : { FIntPoint(1,0), FIntPoint(0,1), FIntPoint(-1,0), FIntPoint(0,-1) })
			Stack.Add(P + D);
	}
	for (const FIntPoint P : { FIntPoint(-80, -7), FIntPoint(-124, 0), FIntPoint(-125, 25), FIntPoint(-60, 30),
		FIntPoint(-62, -33), FIntPoint(-20, -17), FIntPoint(40, -20), FIntPoint(40, 18),
		FIntPoint(68, -22), FIntPoint(68, 17), FIntPoint(90, 0) })
		TestTrue(FString::Printf(TEXT("Can walk to %s"), *Metres(P).ToString()), Visited.Contains(P));
	return true;
}
#endif

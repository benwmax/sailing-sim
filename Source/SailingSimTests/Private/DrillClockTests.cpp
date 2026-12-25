#include "Misc/AutomationTest.h"
#include "BoatModel.h"
#include "Drills.h"
#include "SailStartClock.h"

using namespace Sailing;

namespace
{
	constexpr EAutomationTestFlags DrillClockTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
}

/**
 * The lesson's time leaves out only what comes before the first frame the player can sail. The drill is started in the
 * pawn's BeginPlay, under the loading screen, and the briefing follows it; both hold the boat (bHeldByUI), and
 * FDrillRunner::ClockStep adds nothing until the first frame she is free. From then on it counts every frame as before,
 * menus or not (Bean Dec 17: post-start timing unchanged), and a restart (Start) waits for the first free frame again.
 * Before, the Windows probe of Dec 16 measured 35 s on the clock at the first steerable frame.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingDrillClockStartsWhenSailableTest, "SailingSim.Drills.ClockStartsWhenSailable", DrillClockTestFlags)
bool FSailingDrillClockStartsWhenSailableTest::RunTest(const FString& Parameters)
{
	const double FrameDt = 1.0 / 60.0;
	for (const ESailingDrill Drill : { ESailingDrill::LeaveTheDock, ESailingDrill::HeaveTo })
	{
		const FString Name = DrillName(Drill);
		FBoatModel Boat;
		Boat.Reset(0.0, 0.0, 0.0, 0.0);
		FDrillRunner Runner;
		FDrillContext Context;
		Context.bTiedUp = Drill == ESailingDrill::LeaveTheDock;
		double Last = 0.0;
		bool bMonotonic = true;
		auto Frame = [&](bool bHeld)
		{
			Runner.Update(Boat, Context, Runner.ClockStep(bHeld, FrameDt));
			bMonotonic &= Runner.GetElapsed() >= Last;
			Last = Runner.GetElapsed();
		};

		for (int32 Attempt = 0; Attempt < 2; ++Attempt)   // the second is a restart: Start clears the latch
		{
			Runner.Start(Drill, Boat, 0.0);
			Last = 0.0;
			const FString Tag = FString::Printf(TEXT("%s, %s"), *Name, Attempt ? TEXT("restarted") : TEXT("first start"));

			// #598's start clock (the no-go tip hold) runs beside it on the boat clock, held the same way (SetHeldByUI).
			FSailStartClock StartClock;
			double Now = 0.0;
			StartClock.Reset(Now);
			StartClock.Hold(true, Now);
			// Ten seconds of loading screen and briefing: the boat is held.
			for (int32 I = 0; I < 600; ++I) { Now += FrameDt; Frame(true); }
			TestEqual(Tag + TEXT(": no time before she can be sailed"), Runner.GetElapsed(), 0.0, 1e-12);
			TestFalse(Tag + TEXT(": the clock waits for the first free frame"), Runner.IsClockStarted());
			TestTrue(Tag + TEXT(": still running at the first sailable frame"), Runner.IsActive());

			// The first frame she can be sailed adds exactly that frame.
			StartClock.Hold(false, Now);
			Now += FrameDt;
			Frame(false);
			TestEqual(Tag + TEXT(": the first sailable frame adds one frame"), Runner.GetElapsed(), FrameDt, 1e-9);
			TestEqual(Tag + TEXT(": the drill clock agrees with the start clock"), Runner.GetElapsed(), StartClock.Seconds(Now), 1e-9);
			if (!Runner.IsActive()) continue;

			// After the start every frame counts as it always did: 60 free frames, then a menu holding her for 60 more.
			for (int32 I = 0; I < 60; ++I) Frame(false);
			const double BeforeMenu = Runner.GetElapsed();
			for (int32 I = 0; I < 60; ++I) Frame(true);
			if (Runner.IsActive())
				TestEqual(Tag + TEXT(": a menu after the start keeps the old timing"), Runner.GetElapsed() - BeforeMenu, 60.0 * FrameDt, 1e-9);
			TestTrue(Tag + TEXT(": the clock never runs back"), bMonotonic);
		}
	}
	// -SailingClassicDrillClock passes "not held": the old clock counts every frame from the first.
	FDrillRunner Classic;
	TestEqual(TEXT("Classic clock counts the first frame"), Classic.ClockStep(false, FrameDt), FrameDt, 1e-12);
	return true;
}

#include "Misc/AutomationTest.h"
#include "RainBlur.h"
#include "FilmMode.h"

#if WITH_DEV_AUTOMATION_TESTS

// No motion blur while rain falls (docs/rain-blur/, RainBlur.h): the rain term is 1 dry and 0 once streaks are drawn,
// eases over a second both ways, scales the view's and the film camera's blur, the player's Off still wins, an explicit
// -SailingMotionBlur still wins on the capture camera, and -SailingClassicRainBlur restores the blur in rain.

namespace
{
	constexpr EAutomationTestFlags RainBlurFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRainBlurTest, "SailingSim.Visual.RainBlur", RainBlurFlags)

bool FRainBlurTest::RunTest(const FString& Parameters)
{
	using namespace SailingRainBlur;

	// The target: 1 with no rain, 0 with rain (the Light rain card's 1.5 mm/h is rain amount ~0.17; Rain 0.6).
	TestEqual(TEXT("dry: the blur stays"), Target(0.f, false), 1.f);
	TestEqual(TEXT("rain under the streaks' threshold: the blur stays"), Target(0.005f, true), 1.f);
	TestEqual(TEXT("rain but no streaks drawn (no layers): the blur stays"), Target(0.6f, false), 1.f);
	TestEqual(TEXT("Light rain card: no blur"), Target(0.17f, true), 0.f);
	TestEqual(TEXT("Steady rain card (5 mm/h, ~0.32): no blur"), Target(0.32f, true), 0.f);
	TestEqual(TEXT("heavy rain: no blur"), Target(0.6f, true), 0.f);
	TestEqual(TEXT("full rain from FullRain"), Target(FullRain, true), 0.f);
	const float Mid = Target(0.5f * (VisibleRain + FullRain), true);
	TestTrue(TEXT("between: part of the blur"), Mid > 0.f && Mid < 1.f);

	// The ease: at most 1 per second, both ways; a new environment starts at its target.
	TestEqual(TEXT("a new environment in rain starts with no blur"), Step(1.f, 0.f, 0.016f, true), 0.f);
	TestEqual(TEXT("half a second into rain: half the blur"), Step(1.f, 0.f, 0.5f, false), 0.5f, 1e-5f);
	float T = 1.f;
	for (int32 I = 0; I < 60; ++I) T = Step(T, 0.f, 1.f / 60.f, false);
	TestEqual(TEXT("one second at 60 fps: gone"), T, 0.f, 1e-4f);
	for (int32 I = 0; I < 30; ++I) T = Step(T, 1.f, 1.f / 60.f, false);
	TestEqual(TEXT("rain stops: half back after half a second"), T, 0.5f, 1e-4f);
	TestEqual(TEXT("a hitch does not overshoot"), Step(0.5f, 1.f, 3.f, false), 1.f);
	TestEqual(TEXT("a zero step holds"), Step(0.3f, 1.f, 0.f, false), 0.3f);

	// The player's and chase view: the look's 0.25 scaled.
	TestEqual(TEXT("view, dry: 0.25"), ViewAmount(LookAmount, 1.f, false), 0.25f);
	TestEqual(TEXT("view, rain: 0"), ViewAmount(LookAmount, 0.f, false), 0.f);
	TestEqual(TEXT("view, rain, -SailingClassicRainBlur: 0.25"), ViewAmount(LookAmount, 0.f, true), 0.25f);
	TestEqual(TEXT("Low, dry: the engine's 0.5 unchanged"), ViewAmount(EngineAmount, 1.f, false), 0.5f);

	// The player's Motion blur row: Off wins in any weather; Auto and On keep the amount (so On = on, except in rain).
	TestEqual(TEXT("row Off, dry: none"), ShownAmount(0, ViewAmount(LookAmount, 1.f, false)), 0.f);
	TestEqual(TEXT("row Off, classic in rain: none"), ShownAmount(0, ViewAmount(LookAmount, 0.f, true)), 0.f);
	TestEqual(TEXT("row On, dry: 0.25"), ShownAmount(1, ViewAmount(LookAmount, 1.f, false)), 0.25f);
	TestEqual(TEXT("row On, rain: none"), ShownAmount(1, ViewAmount(LookAmount, 0.f, false)), 0.f);
	TestEqual(TEXT("row Auto, dry: 0.25"), ShownAmount(-1, ViewAmount(LookAmount, 1.f, false)), 0.25f);

	// The capture and film camera.
	const float Film = CaptureMotionBlurAmount(TEXT("-SailingCapture=Tripod -SailingFilm"));
	TestFalse(TEXT("film mode's 0.5 is not explicit"), CaptureMotionBlurExplicit(TEXT("-SailingCapture=Tripod -SailingFilm")));
	TestTrue(TEXT("-SailingMotionBlur=0.3 is explicit"), CaptureMotionBlurExplicit(TEXT("-SailingFilm -SailingMotionBlur=0.3")));
	TestEqual(TEXT("film, dry: 0.5"), CaptureAmount(Film, false, 1.f, false), 0.5f);
	TestEqual(TEXT("film, rain: 0"), CaptureAmount(Film, false, 0.f, false), 0.f);
	TestEqual(TEXT("film, rain, -SailingClassicRainBlur: 0.5"), CaptureAmount(Film, false, 0.f, true), 0.5f);
	TestEqual(TEXT("film, rain, -SailingMotionBlur=0.3: 0.3 (explicit wins)"), CaptureAmount(0.3f, true, 0.f, false), 0.3f);
	TestEqual(TEXT("reference stills stay at 0"), CaptureAmount(0.f, false, 1.f, false), 0.f);

	// The late route (docs/rain-late/): asked for by -SailingRainLate (or the default), never with -SailingRainEarly or
	// the classic rain; live only when every streak the tier draws is late; then the blur stays in rain.
	TestEqual(TEXT("default: the late route follows LateByDefault"), LateRouteWanted(false, false, false), LateByDefault);
	TestTrue(TEXT("-SailingRainLate asks for it"), LateRouteWanted(true, false, false));
	TestFalse(TEXT("-SailingRainEarly wins over -SailingRainLate"), LateRouteWanted(true, true, false));
	TestFalse(TEXT("classic rain: never late"), LateRouteWanted(true, false, true));
	TestTrue(TEXT("layers and drops late: live"), LateRouteLive(true, true, 2000, true));
	TestTrue(TEXT("layers late, no drops on the tier: live"), LateRouteLive(true, true, 0, false));
	TestFalse(TEXT("drops left in the normal pass: not live (they would bar)"), LateRouteLive(true, true, 1000, false));
	TestFalse(TEXT("no late layers: not live"), LateRouteLive(true, false, 0, false));
	TestFalse(TEXT("not asked: not live"), LateRouteLive(false, true, 0, true));
	TestEqual(TEXT("late route live, heavy rain: the blur stays"), Target(0.6f, true, true), 1.f);
	TestEqual(TEXT("late route live: the view keeps 0.25 in rain"), ViewAmount(LookAmount, Target(0.6f, true, true), false), LookAmount);
	TestEqual(TEXT("late route live: the film keeps 0.5 in rain"), CaptureAmount(Film, false, Target(0.6f, true, true), false), 0.5f);
	TestTrue(TEXT("the depth fade is wider than a centimetre"), LateFadeCm >= 50.f && LateFadeCm <= 100.f);
	float Gains[LateGainLayers];
	ParseLateGains(TEXT("1,1,0.25,0"), Gains);
	TestTrue(TEXT("late gains: far 0.25, mist 0"), Gains[0] == 1.f && Gains[1] == 1.f && Gains[2] == 0.25f && Gains[3] == 0.f);
	ParseLateGains(TEXT("0.5"), Gains);
	TestTrue(TEXT("late gains: missing entries stay 1"), Gains[0] == 0.5f && Gains[1] == 1.f && Gains[3] == 1.f);
	ParseLateGains(TEXT("9,x,-1"), Gains);
	TestTrue(TEXT("late gains: held to 0..2, junk ignored"), Gains[0] == 2.f && Gains[1] == 1.f && Gains[2] == 0.f);
	// Each tier's late look: Ultra at full, the TAA tiers lighter far out and in the near drops, the near layer kept whole.
	const FLateLook Ultra = LateLookFor(3);
	TestTrue(TEXT("late look: Ultra at full"), Ultra.Layers[0] == 1.f && Ultra.Layers[1] == 1.f && Ultra.Layers[2] == 1.f
		&& Ultra.Layers[3] == 1.f && Ultra.Drops == 1.f);
	for (int32 Tier = 0; Tier <= 2; ++Tier)
	{
		const FLateLook L = LateLookFor(Tier);
		TestEqual(FString::Printf(TEXT("late look tier %d: near layer whole"), Tier), L.Layers[0], 1.f);
		TestTrue(FString::Printf(TEXT("late look tier %d: body layer lighter"), Tier), L.Layers[1] > 0.f && L.Layers[1] < 1.f);
		TestTrue(FString::Printf(TEXT("late look tier %d: near drops lighter but drawn"), Tier), L.Drops > 0.f && L.Drops < 1.f);
	}
	TestTrue(TEXT("late look: Low is Medium's"), LateLookFor(0).Layers[1] == LateLookFor(1).Layers[1] && LateLookFor(0).Drops == LateLookFor(1).Drops);
	return true;
}

#endif

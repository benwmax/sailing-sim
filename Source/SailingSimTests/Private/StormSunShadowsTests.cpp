#include "Misc/AutomationTest.h"
#include "StormSunShadows.h"

#if WITH_DEV_AUTOMATION_TESTS

// docs/storm-sun-shadows/: under a closed storm deck the sun's applied diffuse scale reaches exactly 0 (it rested one
// 0.04 step above it), and the sun's shadows go off while it sits there, coming back before any sunlight shows. The rules
// live in StormSunShadows.h; this steps them the way ASailingEnvironment::UpdateSun does.

namespace StormSunShadowsTestsLocal
{
	constexpr EAutomationTestFlags StormSunShadowsFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	struct FSunRun
	{
		float Applied = 1.f;
		int32 Offs = 0;
		int32 Ons = 0;
		int32 LitWithoutShadows = 0;   // frames with sunlight on the scene and the shadows off
		double FirstOff = -1.0;
		double FirstOn = -1.0;
		bool bOnTurnFrameDark = true;  // on every TurnedOn frame the applied scale was still 0
	};

	/** Steps UpdateSun's light logic at Fps for Seconds, the wanted Direct from WantAt(t). */
	template <typename FWant>
	FSunRun Run(SailingSunShadows::EMode Mode, double Seconds, double Fps, FWant WantAt, float StartApplied = 1.f)
	{
		using namespace SailingSunShadows;
		FSunRun Out;
		Out.Applied = StartApplied;
		FRule Rule;
		for (int32 Frame = 0; Frame < int32(Seconds * Fps); ++Frame)
		{
			const double T = Frame / Fps;
			const float Want = WantAt(T);
			EChange Change = EChange::None;
			if (Mode == EMode::Full) Change = Rule.Update(T, Out.Applied, Want);
			float New = 0.f;
			if (Change != EChange::TurnedOn && NextDiffuse(Out.Applied, Want, Mode != EMode::Classic, New)) Out.Applied = New;
			if (Change == EChange::TurnedOn)
			{
				++Out.Ons;
				if (Out.FirstOn < 0.0) Out.FirstOn = T;
				if (Out.Applied != 0.f) Out.bOnTurnFrameDark = false;
			}
			if (Change == EChange::TurnedOff)
			{
				++Out.Offs;
				if (Out.FirstOff < 0.0) Out.FirstOff = T;
			}
			if (!Rule.bOn && Out.Applied > 0.f) ++Out.LitWithoutShadows;
		}
		return Out;
	}

	/** The shelf arriving: full sun to none over 20 s, then the deck. */
	float ShelfArriving(double T) { return float(FMath::Clamp(1.0 - T / 20.0, 0.0, 1.0)); }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingStormSunSnapTest, "SailingSim.Visual.StormSunShadows.Snap", StormSunShadowsTestsLocal::StormSunShadowsFlags)
bool FSailingStormSunSnapTest::RunTest(const FString&)
{
	using namespace SailingSunShadows;
	using namespace StormSunShadowsTestsLocal;
	// The old rule rests above 0 under the deck (the Mac read 0.04 on the gate's storm view); the snap reaches exactly 0.
	const FSunRun Classic = Run(EMode::Classic, 40.0, 60.0, ShelfArriving);
	TestTrue(TEXT("classic: the applied scale rests above 0 under the deck"), Classic.Applied > 0.f && Classic.Applied <= Step + 1e-4f);
	const FSunRun Snap = Run(EMode::SnapOnly, 40.0, 60.0, ShelfArriving);
	TestEqual(TEXT("snap: the applied scale is exactly 0 under the deck"), Snap.Applied, 0.f);
	TestEqual(TEXT("snap only: the shadows never go"), Snap.Offs, 0);
	// In sunshine nothing changes: still exactly 1, and from 1 a wanted 1 is no change.
	float Out = -1.f;
	TestFalse(TEXT("sunshine: no change at 1"), NextDiffuse(1.f, 1.f, true, Out));
	TestTrue(TEXT("sunshine: snaps up to exactly 1"), NextDiffuse(0.98f, 1.f, true, Out) && Out == 1.f);
	// Between the snap and a step the scale holds (no rebuild), as before.
	TestFalse(TEXT("small wanted value from 0: no change"), NextDiffuse(0.f, 0.03f, true, Out));
	TestTrue(TEXT("a step's worth: follows"), NextDiffuse(0.f, 0.05f, true, Out) && FMath::IsNearlyEqual(Out, 0.05f));
	// The snap only takes the scale to 0, never anywhere else.
	TestTrue(TEXT("0.04 with nothing wanted: to exactly 0"), NextDiffuse(0.04f, 0.005f, true, Out) && Out == 0.f);
	TestFalse(TEXT("classic keeps 0.04"), NextDiffuse(0.04f, 0.005f, false, Out));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingStormSunRuleTest, "SailingSim.Visual.StormSunShadows.Rule", StormSunShadowsTestsLocal::StormSunShadowsFlags)
bool FSailingStormSunRuleTest::RunTest(const FString&)
{
	using namespace SailingSunShadows;
	using namespace StormSunShadowsTestsLocal;
	// The shelf arriving: shadows go once the scale has sat at exactly 0 for OffAfterSeconds, and only then.
	const FSunRun Arrive = Run(EMode::Full, 60.0, 60.0, ShelfArriving);
	TestEqual(TEXT("arriving: shadows go once"), Arrive.Offs, 1);
	TestEqual(TEXT("arriving: and stay gone"), Arrive.Ons, 0);
	// Wanted under 0.01 from t = 19.8 s, the scale snaps there; off OffAfterSeconds later.
	TestTrue(TEXT("arriving: off about 3 s after the light went"), Arrive.FirstOff >= 19.8 + OffAfterSeconds - 0.05 && Arrive.FirstOff <= 19.8 + OffAfterSeconds + 0.1);
	TestEqual(TEXT("arriving: never lit without shadows"), Arrive.LitWithoutShadows, 0);

	// The deck breaking: dark 30 s, then the light comes back over 10 s. Shadows back before any light, the same frame
	// Direct passes OnAbove, with the scale still 0 on that frame.
	auto Breaking = [](double T) { return float(FMath::Clamp((T - 30.0) / 10.0, 0.0, 1.0)); };
	const FSunRun Break = Run(EMode::Full, 50.0, 60.0, Breaking, 0.f);
	TestEqual(TEXT("breaking: off once under the deck"), Break.Offs, 1);
	TestEqual(TEXT("breaking: on once when it breaks"), Break.Ons, 1);
	TestTrue(TEXT("breaking: back as Direct passes OnAbove"), Break.FirstOn >= 30.0 + 10.0 * OnAbove - 0.02 && Break.FirstOn <= 30.0 + 10.0 * OnAbove + 0.05);
	TestTrue(TEXT("breaking: the scale is 0 on the frame they come back"), Break.bOnTurnFrameDark);
	TestEqual(TEXT("breaking: never lit without shadows"), Break.LitWithoutShadows, 0);
	TestEqual(TEXT("breaking: full sun at the end"), Break.Applied, 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingStormSunFlickerTest, "SailingSim.Visual.StormSunShadows.NoFlicker", StormSunShadowsTestsLocal::StormSunShadowsFlags)
bool FSailingStormSunFlickerTest::RunTest(const FString&)
{
	using namespace SailingSunShadows;
	using namespace StormSunShadowsTestsLocal;
	// A ragged shelf edge crossing the sun: gaps of light every 2 s. The scale never sits at 0 for 3 s, so the shadows
	// never go.
	auto Ragged = [](double T) { return FMath::Fmod(T, 2.0) < 0.3 ? 0.08f : 0.f; };
	const FSunRun R = Run(EMode::Full, 120.0, 60.0, Ragged);
	TestEqual(TEXT("ragged edge: shadows stay"), R.Offs, 0);
	TestEqual(TEXT("ragged edge: never lit without shadows"), R.LitWithoutShadows, 0);
	// Longer dark stretches (3.6 s) between brief gaps: the shadows may go, but at most once per MinOnSeconds + OffAfter,
	// and never with light on the scene.
	auto Slow = [](double T) { return FMath::Fmod(T, 4.0) < 0.4 ? 0.08f : 0.f; };
	const FSunRun S = Run(EMode::Full, 120.0, 60.0, Slow);
	TestTrue(TEXT("slow ragged edge: changes held apart"), S.Offs <= int32(120.0 / MinOnSeconds) + 1);
	TestEqual(TEXT("slow ragged edge: never lit without shadows"), S.LitWithoutShadows, 0);
	// Any frame rate.
	for (const double Fps : { 20.0, 144.0 })
	{
		const FSunRun A = Run(EMode::Full, 60.0, Fps, ShelfArriving);
		TestEqual(*FString::Printf(TEXT("%.0f fps: off once"), Fps), A.Offs, 1);
		TestEqual(*FString::Printf(TEXT("%.0f fps: never lit without shadows"), Fps), A.LitWithoutShadows, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingStormSunClockTest, "SailingSim.Visual.StormSunShadows.ClockBack", StormSunShadowsTestsLocal::StormSunShadowsFlags)
bool FSailingStormSunClockTest::RunTest(const FString&)
{
	using namespace SailingSunShadows;
	// The sim clock going back (a restart) starts the timers again; the shadows keep their state until the light says.
	FRule Rule;
	for (double T = 0.0; T < 10.0; T += 0.1) Rule.Update(T, 0.f, 0.f);
	TestFalse(TEXT("off after 10 s dark"), Rule.bOn);
	TestTrue(TEXT("still off after the clock goes back, in the dark"), Rule.Update(0.0, 0.f, 0.f) == EChange::None && !Rule.bOn);
	TestTrue(TEXT("on when the light comes"), Rule.Update(0.5, 0.f, 0.5f) == EChange::TurnedOn && Rule.bOn);
	// Back on and the clock back again: a fresh minimum on-time, off only after OffAfterSeconds at 0.
	FRule R2;
	for (double T = 90.0; T < 99.95; T += 0.1) R2.Update(T, 0.f, 0.f);
	TestFalse(TEXT("off in the dark before the restart"), R2.bOn);
	TestTrue(TEXT("on at 100 s"), R2.Update(100.0, 0.f, 0.5f) == EChange::TurnedOn);
	EChange Last = EChange::None;
	double OffAt = -1.0;
	for (double T = 0.0; T < 10.0 && OffAt < 0.0; T += 0.1)
	{
		Last = R2.Update(T, 0.f, 0.f);
		if (Last == EChange::TurnedOff) OffAt = T;
	}
	TestTrue(TEXT("after a clock reset: off about OffAfterSeconds later"), OffAt >= OffAfterSeconds - 0.11 && OffAt <= OffAfterSeconds + 0.11);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingStormSunFreshTest, "SailingSim.Visual.StormSunShadows.FreshStart", StormSunShadowsTestsLocal::StormSunShadowsFlags)
bool FSailingStormSunFreshTest::RunTest(const FString&)
{
	using namespace SailingSunShadows;
	// A session that starts under the deck: the first seeded value has nothing wanted, so the shadows go that frame (the
	// caller snaps the scale from 1 to 0 the same frame), with no 3 s hold of a lit, shadowed boat.
	{
		FRule Rule;
		TestTrue(TEXT("fresh under the deck: off at once"), Rule.Update(0.5, 1.f, 0.f, true) == EChange::TurnedOff && !Rule.bOn);
		float Out = -1.f;
		TestTrue(TEXT("fresh under the deck: the scale snaps to 0 the same frame"), NextDiffuse(1.f, 0.f, true, Out) && Out == 0.f);
		TestTrue(TEXT("then back the moment light is wanted"), Rule.Update(1.0, 0.f, 0.3f) == EChange::TurnedOn);
	}
	// Fresh in sunshine, or a wanted value between the snap and OnAbove: no change (the normal rule decides).
	{
		FRule Rule;
		TestTrue(TEXT("fresh in sunshine: on"), Rule.Update(0.5, 1.f, 1.f, true) == EChange::None && Rule.bOn);
		FRule R2;
		TestTrue(TEXT("fresh at a trace of light: no change"), R2.Update(0.5, 1.f, 0.015f, true) == EChange::None && R2.bOn);
	}
	// A weather-time jump into the storm while the shadows are on: off at once, even within MinOnSeconds of coming on.
	{
		FRule Rule;
		Rule.Update(10.0, 1.f, 1.f);
		TestTrue(TEXT("jump into the deck: off at once"), Rule.Update(10.1, 1.f, 0.f, true) == EChange::TurnedOff);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingStormSunFadeTest, "SailingSim.Visual.StormSunShadows.Fade", StormSunShadowsTestsLocal::StormSunShadowsFlags)
bool FSailingStormSunFadeTest::RunTest(const FString&)
{
	using namespace SailingSunShadows;
	// The shadows' strength follows the light: full in sunshine and down to ShadowFullAt, nothing at none.
	TestEqual(TEXT("sunshine: full"), ShadowAmountFor(1.f), 1.f);
	TestEqual(TEXT("at ShadowFullAt: full"), ShadowAmountFor(ShadowFullAt), 1.f);
	TestEqual(TEXT("no light: none"), ShadowAmountFor(0.f), 0.f);
	TestTrue(TEXT("faint at the switch-on value"), ShadowAmountFor(OnAbove) > 0.f && ShadowAmountFor(OnAbove) < 0.1f);
	// Stepped like the diffuse scale, snapping to exactly 0 and 1.
	float Out = -1.f;
	TestTrue(TEXT("snaps to 0"), NextShadowAmount(0.03f, 0.f, Out) && Out == 0.f);
	TestTrue(TEXT("snaps to 1"), NextShadowAmount(0.98f, 1.f, Out) && Out == 1.f);
	TestFalse(TEXT("holds within a step"), NextShadowAmount(0.5f, 0.53f, Out));
	// The shelf arriving: by the time the shadows go (scale at exactly 0 for OffAfterSeconds) the strength is 0, so the
	// switch is not seen; after ON it is faint and grows with the light.
	float Diffuse = 1.f, Amount = 1.f;
	FRule Rule;
	bool bAmountZeroAtOff = false, bFaintAtOn = false;
	for (int32 Frame = 0; Frame < 60 * 80; ++Frame)
	{
		const double T = Frame / 60.0;
		const float Want = T < 40.0 ? float(FMath::Clamp(1.0 - T / 20.0, 0.0, 1.0)) : float(FMath::Clamp((T - 50.0) / 10.0, 0.0, 1.0));
		const EChange Change = Rule.Update(T, Diffuse, Want);
		float New = 0.f;
		if (Change != EChange::TurnedOn && NextDiffuse(Diffuse, Want, true, New)) Diffuse = New;
		if (NextShadowAmount(Amount, ShadowAmountFor(Want), New)) Amount = New;
		if (Change == EChange::TurnedOff) bAmountZeroAtOff = Amount == 0.f;
		if (Change == EChange::TurnedOn) bFaintAtOn = Amount < 0.1f;
	}
	TestTrue(TEXT("the strength is 0 when the shadows go"), bAmountZeroAtOff);
	TestTrue(TEXT("the strength is faint when they come back"), bFaintAtOn);
	TestEqual(TEXT("full again in sunshine"), Amount, 1.f);
	// The source angle: the light's own in sunshine, wide at none, never narrower than the light's own.
	TestEqual(TEXT("angle: own in sunshine"), SourceAngleFor(1.f, 0.5357f), 0.5357f);
	TestEqual(TEXT("angle: soft at none"), SourceAngleFor(0.f, 0.5357f), SoftSourceAngleDeg);
	TestTrue(TEXT("angle: between"), SourceAngleFor(0.5f, 0.5357f) > 0.5357f && SourceAngleFor(0.5f, 0.5357f) < SoftSourceAngleDeg);
	TestEqual(TEXT("angle: a wider own angle is kept"), SourceAngleFor(0.f, 30.f), 30.f);
	return true;
}

#endif

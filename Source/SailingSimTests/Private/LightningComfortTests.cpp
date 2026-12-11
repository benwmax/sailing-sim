#include "Misc/AutomationTest.h"
#include "LightningComfort.h"
#include "VisualPipeline.h"

#if WITH_DEV_AUTOMATION_TESTS

// Lightning comfort (docs/lightning-comfort/): at most three flashes a second (photosensitivity guidance: WCAG 2.3.1,
// ITU-R BT.1702), one at most with Reduce lightning flashes, and the reduced flash dimmer and gradual. The rules live in
// LightningComfort.h; this steps them the way ASailingEnvironment::UpdateLightning does, through a burst of strikes far
// denser than any storm makes, and counts the flashes on screen (each rise of the flash light's level).

namespace
{
	constexpr EAutomationTestFlags LightningComfortFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	struct FFlashRun
	{
		TArray<float> Onsets;     // seconds at which the level started rising
		float MaxLevel = 0.f;
		float MaxRisePerFrame = 0.f;
		TArray<float> RainOnsets;  // rises of the rain's glow (RainGlow at a dark storm's ambient)
		float MaxRainAdd = 0.f;    // the most the flash added to the rain's brightest channel
	};

	/** Strikes every Spacing seconds for Seconds, stepped at Fps, the way UpdateLightning lights them. */
	FFlashRun Run(bool bReduce, bool bClassic, float Spacing, float Seconds, float Fps)
	{
		FFlashRun Out;
		const float Dt = 1.f / Fps;
		double Clock = 0.0, FlashStart = -1.0, NextStrike = 0.0;
		float Peak = 0.f, Classic = 0.f, Prev = 0.f, PrevRain = 0.f;
		bool bRising = false, bRainRising = false;
		for (int32 Frame = 0; Frame < int32(Seconds * Fps); ++Frame)
		{
			Clock += Dt;
			while (NextStrike <= Clock)
			{
				// Strength alternates near and far, the hardest case for a "only if brighter" rule.
				const float Strength = (int32(NextStrike / Spacing) % 2) ? 1.f : 0.35f;
				if (bClassic) Classic = FMath::Max(Classic, Strength);
				else if (SailingLightning::MayFlash(Clock, FlashStart, bReduce))
				{
					Peak = SailingLightning::Peak(Strength, bReduce);
					FlashStart = Clock;
				}
				NextStrike += Spacing;
			}
			float Level;
			if (bClassic)
			{
				Level = Classic * SailingLightning::ClassicFlicker(float(Clock));
				Classic = FMath::Max(0.f, Classic - Dt * SailingLightning::FadePerSecond);
			}
			else
			{
				Level = SailingLightning::Level(Peak, float(Clock - FlashStart), bReduce);
			}
			// The rain at a dark storm's ambient (where its flash share shows most against its own glow).
			const float RainBase = SailingLightning::RainGlow(0.02f, 0.f).B;
			const float Rain = SailingLightning::RainGlow(0.02f, bClassic ? Classic : Level).B;
			if (Rain > PrevRain + 1e-4f && !bRainRising) Out.RainOnsets.Add(float(Clock));
			bRainRising = Rain > PrevRain + 1e-4f;
			PrevRain = Rain;
			Out.MaxRainAdd = FMath::Max(Out.MaxRainAdd, Rain - RainBase);
			const bool bUp = Level > Prev + 1e-4f;
			if (bUp && !bRising) Out.Onsets.Add(float(Clock));
			bRising = bUp;
			Out.MaxLevel = FMath::Max(Out.MaxLevel, Level);
			Out.MaxRisePerFrame = FMath::Max(Out.MaxRisePerFrame, Level - Prev);
			Prev = Level;
		}
		return Out;
	}

	/** The most flashes that begin within any one second. */
	int32 MostPerSecond(const TArray<float>& Onsets)
	{
		int32 Most = 0;
		for (int32 I = 0; I < Onsets.Num(); ++I)
		{
			int32 N = 0;
			for (int32 J = I; J < Onsets.Num() && Onsets[J] < Onsets[I] + 1.f - 1e-4f; ++J) ++N;
			Most = FMath::Max(Most, N);
		}
		return Most;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingLightningComfortTest, "SailingSim.Visual.LightningComfort", LightningComfortFlags)
bool FSailingLightningComfortTest::RunTest(const FString& Parameters)
{
	// A strike every 50 ms for 10 s, at 30, 60 and 144 fps.
	static const float FrameRates[] = { 30.f, 60.f, 144.f };
	for (const float Fps : FrameRates)
	{
		const FFlashRun Full = Run(false, false, 0.05f, 10.f, Fps);
		const FFlashRun Reduced = Run(true, false, 0.05f, 10.f, Fps);
		const FFlashRun Classic = Run(false, true, 0.05f, 10.f, Fps);
		TestTrue(FString::Printf(TEXT("%.0f fps: at most 3 flashes a second (%d)"), Fps, MostPerSecond(Full.Onsets)), MostPerSecond(Full.Onsets) <= 3);
		TestTrue(FString::Printf(TEXT("%.0f fps: reduced, at most 1 a second (%d)"), Fps, MostPerSecond(Reduced.Onsets)), MostPerSecond(Reduced.Onsets) <= 1);
		TestTrue(TEXT("Flashes still happen"), Full.Onsets.Num() >= 20 && Reduced.Onsets.Num() >= 9);
		// The classic flicker (about 15 Hz) is what this replaces: the count must catch it.
		if (Fps >= 60.f)
		{
			TestTrue(FString::Printf(TEXT("%.0f fps: the classic flicker is caught (%d a second)"), Fps, MostPerSecond(Classic.Onsets)), MostPerSecond(Classic.Onsets) > 3);
		}
		// Rain takes the light: its glow pulses with the flash, never on its own, and never past its gain cap.
		TestTrue(FString::Printf(TEXT("%.0f fps: rain glow, at most 3 rises a second (%d)"), Fps, MostPerSecond(Full.RainOnsets)), MostPerSecond(Full.RainOnsets) <= 3);
		TestTrue(FString::Printf(TEXT("%.0f fps: rain glow reduced, at most 1 a second (%d)"), Fps, MostPerSecond(Reduced.RainOnsets)), MostPerSecond(Reduced.RainOnsets) <= 1);
		TestTrue(TEXT("Rain glow rises only with the flash"), Full.RainOnsets.Num() <= Full.Onsets.Num() + 1 && Reduced.RainOnsets.Num() <= Reduced.Onsets.Num() + 1);
		const float RainCap = SailingLightning::RainFlashGain * SailingLightning::RainBaseColor.B * SailingLightning::RainFlashTint.B + 1e-4f;
		TestTrue(FString::Printf(TEXT("Rain flash add within its cap (%.3f)"), Full.MaxRainAdd), Full.MaxRainAdd <= RainCap);
		TestTrue(FString::Printf(TEXT("Reduced rain flash add a third of the cap (%.3f)"), Reduced.MaxRainAdd),
			Reduced.MaxRainAdd <= RainCap * SailingLightning::ReducedPeak + 1e-4f);
		TestTrue(TEXT("Reduced peak at most a third"), Reduced.MaxLevel <= SailingLightning::ReducedPeak + 1e-4f);
		// Reduced rises over 0.15 s: no frame jumps more than its share of the peak (plus one frame of slack at 30 fps).
		TestTrue(FString::Printf(TEXT("%.0f fps: reduced rise is gradual (%.3f per frame)"), Fps, Reduced.MaxRisePerFrame),
			Reduced.MaxRisePerFrame <= SailingLightning::ReducedPeak / (SailingLightning::ReducedRiseSeconds * Fps) * 1.01f + 1e-4f);
	}

	// One strike: a single pulse that has faded within 0.3 s (reduced: within 1.1 s), never negative.
	TestEqual(TEXT("Full flash at its start"), SailingLightning::Level(1.f, 0.f, false), 1.f, 1e-6f);
	TestEqual(TEXT("Gone by 0.3 s"), SailingLightning::Level(1.f, 0.3f, false), 0.f, 1e-6f);
	TestEqual(TEXT("Reduced starts dark"), SailingLightning::Level(SailingLightning::ReducedPeak, 0.f, true), 0.f, 1e-6f);
	TestEqual(TEXT("Reduced peak after the rise"), SailingLightning::Level(SailingLightning::ReducedPeak, SailingLightning::ReducedRiseSeconds, true), SailingLightning::ReducedPeak, 1e-5f);
	TestEqual(TEXT("Reduced gone by 1.1 s"), SailingLightning::Level(SailingLightning::ReducedPeak, 1.1f, true), 0.f, 1e-6f);
	TestTrue(TEXT("Reduced fades before the next may start"),
		SailingLightning::ReducedRiseSeconds + SailingLightning::ReducedPeak / SailingLightning::ReducedFadePerSecond <= SailingLightning::ReducedMinFlashGap + 1e-4f);
	TestTrue(TEXT("The first strike may flash"), SailingLightning::MayFlash(0.0, -1.0, false));
	TestFalse(TEXT("A strike 0.2 s after a flash may not"), SailingLightning::MayFlash(1.2, 1.0, false));
	TestTrue(TEXT("A strike 0.5 s after a flash may"), SailingLightning::MayFlash(1.5, 1.0, false));

	// The bolt: one showing, not three blinks.
	int32 Shows = 0;
	bool bWas = false;
	for (float A = 0.f; A < 0.5f; A += 1.f / 240.f)
	{
		const bool bIs = SailingLightning::BoltVisible(A, false);
		if (bIs && !bWas) ++Shows;
		bWas = bIs;
	}
	TestEqual(TEXT("The bolt shows once"), Shows, 1);
	TestEqual(TEXT("No fog glow from the flash"), SailingLightning::FlashFogScattering, 0.f);
	TestTrue(TEXT("The cloud's glow is held well under the white-out (PC sweep: 0.2 already washed out)"), SailingLightning::CloudGlowShare <= 0.1f);

	// Rain takes the light: today's grey from a storm deck's daylight up, dimmer below, a trace at night.
	const FLinearColor Day = SailingLightning::RainGlow(1.f, 0.f), Storm = SailingLightning::RainGlow(SailingLightning::RainRefAmbient, 0.f);
	const FLinearColor Dusk = SailingLightning::RainGlow(0.03f, 0.f), Night = SailingLightning::RainGlow(0.f, 0.f);
	TestEqual(TEXT("Rain: clear day = M_Rain's grey"), Day.G, SailingLightning::RainBaseColor.G, 1e-5f);
	TestEqual(TEXT("Rain: storm daylight = M_Rain's grey"), Storm.G, SailingLightning::RainBaseColor.G, 1e-5f);
	TestTrue(TEXT("Rain: dimmer at dusk"), Dusk.G < Storm.G * 0.5f);
	TestEqual(TEXT("Rain: a trace at night"), Night.G, SailingLightning::RainBaseColor.G * SailingLightning::RainAmbientFloor, 1e-5f);
	TestTrue(TEXT("Rain: a flash adds a cool glint"), SailingLightning::RainGlow(0.f, 1.f).B > SailingLightning::RainGlow(0.f, 1.f).R);
	TestEqual(TEXT("Reduced: the bolt has no light of its own (it can't fade)"), SailingLightning::ReducedBoltLight, 0.f);

	// Night flash: the flash light is unchanged by day, scaled down with the night (the first frame's clip on sails and
	// hull), and never brightened.
	TestEqual(TEXT("Night flash: day unchanged"), SailingLightning::FlashLightScale(0.f), 1.f, 1e-5f);
	TestEqual(TEXT("Night flash: full night takes the night scale"), SailingLightning::FlashLightScale(1.f), SailingLightning::NightFlashLightScale, 1e-5f);
	TestTrue(TEXT("Night flash: twilight in between"), SailingLightning::FlashLightScale(0.5f) > SailingLightning::NightFlashLightScale && SailingLightning::FlashLightScale(0.5f) < 1.f);
	TestTrue(TEXT("Night flash: the scale only dims"), SailingLightning::NightFlashLightScale > 0.f && SailingLightning::NightFlashLightScale <= 1.f);
	TestEqual(TEXT("Night flash: an override is held to 0..1"), SailingLightning::FlashLightScale(1.f, 2.f), 1.f, 1e-5f);
	return true;
}

// Rain at dusk (docs/rain-dusk/): the rain's glow follows the sky's light through sunset (RainDuskLight from the game's
// illuminance model, as ASailingEnvironment::UpdateSun feeds it), unchanged from 10 degrees up, falling with the sun under
// a closed storm deck, and the flash's share untouched.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingRainDuskTest, "SailingSim.Visual.RainDusk", LightningComfortFlags)

bool FSailingRainDuskTest::RunTest(const FString& Parameters)
{
	using namespace SailingLightning;
	auto Dusk = [](double Elevation, double Dark, float Power = 1.f)
	{
		return RainDuskLight(SceneIlluminanceLux(Elevation, 0.0, Dark), SceneIlluminanceLux(RainDuskRefElevationDeg, 0.0, Dark), Power);
	};
	const double StormDark = 0.85;   // the Thunderstorm's deck (SceneAmbient 0.12 by day)

	// Day unchanged: the gate's storm view (hour 16, about +13 degrees) and every higher sun, storm or fair.
	for (const double Elevation : {10.0, 13.0, 25.0, 60.0})
	{
		for (const double Dark : {0.0, 0.5, StormDark})
		{
			TestEqual(FString::Printf(TEXT("Day unchanged: dusk light 1 at %.0f deg, darkness %.2f"), Elevation, Dark), Dusk(Elevation, Dark), 1.f, 1e-6f);
		}
		const FLinearColor Now = RainGlowAtDusk(RainRefAmbient, Dusk(Elevation, StormDark), 0.f), Was = RainGlow(RainRefAmbient, 0.f);
		TestEqual(FString::Printf(TEXT("Day unchanged: storm rain colour at %.0f deg"), Elevation), Now.G, Was.G, 1e-6f);
	}

	// Under a closed storm deck the glow falls with the sun, never rising, from +13 to full night.
	float Prev = 2.f, PrevGlow = 2.f;
	bool bMonotone = true;
	for (double Elevation = 13.0; Elevation >= -20.0; Elevation -= 0.25)
	{
		const float D = Dusk(Elevation, StormDark);
		const float G = RainGlowAtDusk(RainRefAmbient, D, 0.f).G;
		bMonotone = bMonotone && D <= Prev + 1e-6f && G <= PrevGlow + 1e-6f;
		Prev = D;
		PrevGlow = G;
	}
	TestTrue(TEXT("Storm deck: the rain's light falls monotonically as the sun sets"), bMonotone);
	TestTrue(TEXT("Storm deck: dimmer by +5 degrees"), Dusk(5.0, StormDark) < 0.9f);
	// Hour 17.67 on the gate's storm view (Dec 10: sun 5.2 degrees down): main drew 0.78 of the day glow.
	TestTrue(TEXT("Storm deck, sun 3 degrees down: under a quarter of the day light"), Dusk(-3.0, StormDark) < 0.25f);
	TestEqual(TEXT("Storm deck, hour 17.67 (sun 5.2 degrees down): the rain at its floor"), RainGlowAtDusk(RainRefAmbient, Dusk(-5.2, StormDark), 0.f).G,
		RainBaseColor.G * RainAmbientFloor, 1e-5f);
	TestEqual(TEXT("Night: the floor as before"), RainGlowAtDusk(0.0096f, Dusk(-18.0, StormDark), 0.f).G, RainBaseColor.G * RainAmbientFloor, 1e-5f);
	TestEqual(TEXT("A floor override is used"), RainGlowAtDusk(RainRefAmbient, 0.f, 0.f, 0.02f).G, RainBaseColor.G * 0.02f, 1e-5f);

	// The flash: the same cool glint on top at dusk as by day (its share doesn't depend on the light).
	for (const float Level : {0.25f, 1.f})
	{
		const FLinearColor DayFlash = RainGlow(RainRefAmbient, Level), DayDark = RainGlow(RainRefAmbient, 0.f);
		const float D = Dusk(-3.0, StormDark);
		const FLinearColor DuskFlash = RainGlowAtDusk(RainRefAmbient, D, Level), DuskDark = RainGlowAtDusk(RainRefAmbient, D, 0.f);
		TestEqual(FString::Printf(TEXT("Flash %.2f: the same glint at dusk as by day"), Level), DuskFlash.B - DuskDark.B, DayFlash.B - DayDark.B, 1e-5f);
	}

	// Power: 0 is the old light (no dusk term), and the term stays in 0..1.
	TestEqual(TEXT("Power 0: no dusk term"), Dusk(-3.0, StormDark, 0.f), 1.f, 1e-6f);
	TestTrue(TEXT("Power 0.5: between"), Dusk(-1.0, StormDark, 0.5f) > Dusk(-1.0, StormDark) && Dusk(-1.0, StormDark, 0.5f) < 1.f);
	TestEqual(TEXT("Held to 0..1"), RainDuskLight(5.0, 1.0), 1.f, 1e-6f);
	return true;
}

#endif

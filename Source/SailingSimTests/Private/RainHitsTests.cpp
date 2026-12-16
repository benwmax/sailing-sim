#include "Misc/AutomationTest.h"
#include "RainHits.h"
#include "RainLine.h"
#include "Materials/Material.h"
#include "UObject/SoftObjectPath.h"
#include "SailSession.h"
#include "SailingSettings.h"
#include "Storm.h"
#include "Weather.h"

#if WITH_DEV_AUTOMATION_TESTS

// Rain hits on the water (docs/rain-hits/, RainHits.h): the counts follow the rain's rate (Marshall and Palmer), the rings
// drawn are the real count until the cells fill, they fade with the wind, each tier's plan, and the two gentler rain skies
// (Light rain, Steady rain: the Rain preset held at their rate, with a paler deck and a longer view).

namespace RainHitsTestsLocal
{
	constexpr EAutomationTestFlags RainHitsFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRainHitsTest, "SailingSim.Visual.RainHits", RainHitsTestsLocal::RainHitsFlags)

bool FRainHitsTest::RunTest(const FString& Parameters)
{
	using namespace SailingRainHits;

	// The counts (drops per m2 per s over 1 mm and over 2 mm) at the plan's four rates.
	TestEqual(TEXT("1 mm/h: 153 drops over 1 mm"), HitsPerM2S(1.0, 1.0), 152.6, 2.0);
	TestEqual(TEXT("1 mm/h: 4 over 2 mm"), HitsPerM2S(1.0, 2.0), 3.7, 0.5);
	TestEqual(TEXT("5 mm/h: 728 over 1 mm"), HitsPerM2S(5.0, 1.0), 728.0, 15.0);
	TestEqual(TEXT("5 mm/h: 56 over 2 mm"), HitsPerM2S(5.0, 2.0), 56.0, 3.0);
	TestEqual(TEXT("18 mm/h: 1,989 over 1 mm"), HitsPerM2S(18.0, 1.0), 1989.0, 40.0);
	TestEqual(TEXT("18 mm/h: 295 over 2 mm"), HitsPerM2S(18.0, 2.0), 295.0, 10.0);
	TestEqual(TEXT("50 mm/h: 3,953 over 1 mm"), HitsPerM2S(50.0, 1.0), 3953.0, 80.0);
	TestEqual(TEXT("50 mm/h: 882 over 2 mm"), HitsPerM2S(50.0, 2.0), 882.0, 25.0);
	TestEqual(TEXT("No rain: no hits"), HitsPerM2S(0.0, 1.0), 0.0);

	// The rate back from the amount the weather carries (FStormRain::Amount).
	for (double MmH : { 1.0, 1.5, 5.0, 18.0, 50.0 })
		TestEqual(FString::Printf(TEXT("%.1f mm/h survives the amount"), MmH), MmPerHour(Sailing::FStormRain::Amount(MmH)), MmH, 1e-6);

	// More rain, more of everything, never fewer; rings saturate (a ring a cell a life), specks keep rising to the downpour.
	double LastRings = 0.0, LastSpecks = 0.0, LastVeil = 0.0;
	for (double MmH = 0.25; MmH <= 50.0; MmH *= 1.25)
	{
		const double RingHits = HitsPerM2S(MmH, RingDropMm), StippleHits = HitsPerM2S(MmH, StippleDropMm);
		for (int32 Tier = 1; Tier <= 3; ++Tier)
		{
			const FTier T = TierFor(Tier);
			const double Drawn = RingsDrawnPerM2S(RingHits, T.RingSizes);
			TestTrue(FString::Printf(TEXT("%.2f mm/h tier %d: never more rings than drops"), MmH, Tier), Drawn <= RingHits + 1e-9);
			const double Specks = SpecksDrawnPerM2S(StippleHits, T.StippleLayers);
			TestTrue(FString::Printf(TEXT("%.2f mm/h tier %d: never more specks than drops"), MmH, Tier), Specks <= StippleHits + 1e-6);
		}
		const double Rings = RingsDrawnPerM2S(RingHits, 3), Specks = SpecksDrawnPerM2S(StippleHits, 2), Veil = FarVeil(StippleHits);
		TestTrue(FString::Printf(TEXT("%.2f mm/h: rings never fewer"), MmH), Rings >= LastRings - 1e-9);
		TestTrue(FString::Printf(TEXT("%.2f mm/h: specks more"), MmH), Specks > LastSpecks);
		TestTrue(FString::Printf(TEXT("%.2f mm/h: the far veil never less"), MmH), Veil >= LastVeil);
		LastRings = Rings; LastSpecks = Specks; LastVeil = Veil;
	}
	// A sprinkle draws every ring drop on High (the cells have room), and most of them on Medium.
	{
		const double H = HitsPerM2S(1.0, RingDropMm);
		TestEqual(TEXT("1 mm/h on High: nearly every ring drop drawn"), RingsDrawnPerM2S(H, 3), H, 0.2 * H);
		TestTrue(TEXT("1 mm/h on Medium: over half"), RingsDrawnPerM2S(H, 2) > 0.5 * H);
	}
	// The old rings drew about 3 a m2 a second in a sprinkle and 14 in the Rain preset; steady rain now fills the cells.
	TestTrue(TEXT("Steady rain (5 mm/h): the ring cells are full on High"), RingCellChance(HitsPerM2S(5.0, RingDropMm), 3, 0) >= 1.0);
	// Specks: all drawn through heavy rain on two layers; one layer holds the Rain preset's.
	TestEqual(TEXT("18 mm/h, two layers: every speck"), SpecksDrawnPerM2S(HitsPerM2S(18.0, 1.0), 2), HitsPerM2S(18.0, 1.0), 1.0);
	TestEqual(TEXT("18 mm/h, one layer: every speck"), SpecksDrawnPerM2S(HitsPerM2S(18.0, 1.0), 1), HitsPerM2S(18.0, 1.0), 1.0);
	TestTrue(TEXT("The far veil is faint in light rain"), FarVeil(HitsPerM2S(1.0, 1.0)) < 0.01);
	TestTrue(TEXT("... and held to 12%"), FarVeil(HitsPerM2S(50.0, 1.0)) <= 0.12);

	// The shares of each tier's ring sizes add to one; cells and lives grow with the size.
	for (int32 Sizes = 2; Sizes <= 3; ++Sizes)
	{
		double Sum = 0.0;
		for (int32 I = 0; I < Sizes; ++I)
		{
			Sum += RingShare(Sizes, I);
			if (I > 0)
			{
				TestTrue(TEXT("Bigger cells"), RingCellM(Sizes, I) > RingCellM(Sizes, I - 1));
				TestTrue(TEXT("Longer lives"), RingLifeS(Sizes, I) > RingLifeS(Sizes, I - 1));
			}
		}
		TestEqual(FString::Printf(TEXT("%d sizes: shares add to 1"), Sizes), Sum, 1.0, 1e-9);
	}

	// Wind: full on a calm, half at 7 kn, a fifth at 14, all but gone in a gale.
	TestEqual(TEXT("Calm: full"), Quiet(0.0), 1.0, 1e-9);
	TestEqual(TEXT("7 kn: half"), Quiet(7.0), 0.5, 1e-9);
	TestEqual(TEXT("14 kn: a fifth"), Quiet(14.0), 0.2, 1e-9);
	TestTrue(TEXT("35 kn: under 5%"), Quiet(35.0) < 0.05);

	// Tiers: High never shows less than Medium, Ultra never less than High.
	for (int32 Tier = 2; Tier <= 3; ++Tier)
	{
		const FTier A = TierFor(Tier - 1), B = TierFor(Tier);
		TestTrue(TEXT("Ring sizes"), B.RingSizes >= A.RingSizes);
		TestTrue(TEXT("Ring reach"), B.RingReachM >= A.RingReachM);
		TestTrue(TEXT("Stipple layers"), B.StippleLayers >= A.StippleLayers);
		TestTrue(TEXT("Stipple reach"), B.StippleReachM >= A.StippleReachM);
	}
	TestEqual(TEXT("Medium: two ring sizes"), TierFor(1).RingSizes, 2);
	TestEqual(TEXT("Medium: rings to 12 m"), TierFor(1).RingReachM, 12.f);
	TestEqual(TEXT("High: three ring sizes"), TierFor(2).RingSizes, 3);
	TestEqual(TEXT("High: stipple to 40 m"), TierFor(2).StippleReachM, 40.f);

	// The material's parameters: classic is gain 0 (the old rings), dry weather has no counts.
	TestEqual(TEXT("Classic: gain 0"), Params(0.6, true, 1.f, false).R, 0.f);
	TestEqual(TEXT("New: gain 1"), Params(0.6, false, 1.f, false).R, 1.f);
	TestEqual(TEXT("Dry: no ring drops"), Params(0.0, false, 1.f, false).G, 0.f);
	TestEqual(TEXT("The Rain preset: its ring drops"), double(Params(0.6, false, 1.f, false).G), HitsPerM2S(18.0, RingDropMm), 0.5);
	TestEqual(TEXT("Debug flag"), Params(0.6, false, 1.f, true).A, 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRainHitsSkiesTest, "SailingSim.UI.RainSkies", RainHitsTestsLocal::RainHitsFlags)

bool FRainHitsSkiesTest::RunTest(const FString& Parameters)
{
	using namespace Sailing;

	// The two gentler skies are after the old ones (saves name skies; ints keep their meaning) and run the Rain preset.
	TestEqual(TEXT("Waterspouts keeps its number"), int32(ESailSky::Waterspouts), 7);
	TestEqual(TEXT("Light rain is after it"), int32(ESailSky::LightRain), 8);
	TestEqual(TEXT("Steady rain is last"), int32(ESailSky::SteadyRain), 9);
	TestEqual(TEXT("Light rain's name"), USailSessionSubsystem::SkyName(ESailSky::LightRain), FString(TEXT("Light rain")));
	TestEqual(TEXT("Steady rain's name"), USailSessionSubsystem::SkyName(ESailSky::SteadyRain), FString(TEXT("Steady rain")));
	TestEqual(TEXT("Light rain runs the Rain preset"), USailSessionSubsystem::WeatherPresetFor(ESailSky::LightRain), int32(ESailingWeather::Rain));
	TestEqual(TEXT("Steady rain runs the Rain preset"), USailSessionSubsystem::WeatherPresetFor(ESailSky::SteadyRain), int32(ESailingWeather::Rain));
	TestEqual(TEXT("Light rain: 1.5 mm/h"), USailSessionSubsystem::RainRateFor(ESailSky::LightRain), 1.5);
	TestEqual(TEXT("Steady rain: 5 mm/h"), USailSessionSubsystem::RainRateFor(ESailSky::SteadyRain), 5.0);
	TestTrue(TEXT("Rain keeps the preset's own rate"), USailSessionSubsystem::RainRateFor(ESailSky::Rain) < 0.0);
	TestTrue(TEXT("Fair has none"), USailSessionSubsystem::RainRateFor(ESailSky::Fair) < 0.0);

	// Their cards: light air, on every world.
	for (const TCHAR* Id : { TEXT("LightRain"), TEXT("SteadyRain") })
	{
		const FSailPreset* Card = USailSessionSubsystem::Presets().FindByPredicate([Id](const FSailPreset& P) { return P.Id == FName(Id); });
		TestNotNull(FString::Printf(TEXT("The %s card"), Id), Card);
		if (!Card) continue;
		TestTrue(FString::Printf(TEXT("%s: a quiet day (under 10 kn)"), Id), Card->Values.WindKn < 10.f);
		TestTrue(FString::Printf(TEXT("%s: a rain sky"), Id), USailSessionSubsystem::RainRateFor(Card->Values.Sky) > 0.0);
		TestTrue(FString::Printf(TEXT("%s: on the lake"), Id), USailSessionSubsystem::PresetAvailable(*Card, 0));
		TestTrue(FString::Printf(TEXT("%s: on the coast"), Id), USailSessionSubsystem::PresetAvailable(*Card, 1));
	}

	// The weather: the Rain preset untouched without a rate; held at a rate, lighter rain under a paler deck with a longer view.
	FWeatherSystem Own;
	Own.Configure(EWeatherPreset::Rain, 7, 11.0, 0.0, 0.0);
	const FWeatherState Heavy = Own.Evaluate(60.0);
	TestEqual(TEXT("The Rain preset: amount 0.6"), Heavy.Rain, 0.6, 1e-9);

	FWeatherSystem Held;
	Held.SetRainRate(FWeatherSystem::kPresetRainMmH);
	Held.Configure(EWeatherPreset::Rain, 7, 11.0, 0.0, 0.0);
	const FWeatherState Same = Held.Evaluate(60.0);
	TestEqual(TEXT("Held at 18 mm/h: the preset's rain"), Same.Rain, Heavy.Rain, 1e-9);
	TestEqual(TEXT("... its view"), Same.VisibilityKm, Heavy.VisibilityKm, 1e-9);
	TestEqual(TEXT("... its deck"), Same.CloudDarkness, Heavy.CloudDarkness, 1e-9);
	TestEqual(TEXT("... its gusts"), Same.Wind.GustIntensity, Heavy.Wind.GustIntensity, 1e-9);

	double LastRain = 0.0, LastVis = 100.0, LastDark = 0.0;
	for (double MmH : { 1.5, 5.0, 18.0 })
	{
		FWeatherSystem W;
		W.SetRainRate(MmH);
		W.Configure(EWeatherPreset::Rain, 7, 11.0, 0.0, 0.0);
		const FWeatherState S = W.Evaluate(60.0);
		TestEqual(FString::Printf(TEXT("%.1f mm/h: the amount"), MmH), S.Rain, FStormRain::Amount(MmH), 1e-9);
		TestTrue(FString::Printf(TEXT("%.1f mm/h: more rain than the last"), MmH), S.Rain > LastRain);
		TestTrue(FString::Printf(TEXT("%.1f mm/h: a shorter view"), MmH), S.VisibilityKm < LastVis);
		TestTrue(FString::Printf(TEXT("%.1f mm/h: a darker deck"), MmH), S.CloudDarkness > LastDark);
		TestEqual(FString::Printf(TEXT("%.1f mm/h: still overcast"), MmH), S.CloudCover, 1.0, 1e-9);
		LastRain = S.Rain; LastVis = S.VisibilityKm; LastDark = S.CloudDarkness;
	}
	// Light rain leaves the far shore in sight (the lake is about 5 km across).
	{
		FWeatherSystem W;
		W.SetRainRate(1.5);
		W.Configure(EWeatherPreset::Rain, 7, 11.0, 0.0, 0.0);
		TestTrue(TEXT("Light rain: over 8 km"), W.Evaluate(60.0).VisibilityKm > 8.0);
	}
	// Other presets ignore a held rate.
	{
		FWeatherSystem W;
		W.SetRainRate(5.0);
		W.Configure(EWeatherPreset::Overcast, 7, 11.0, 0.0, 0.0);
		TestEqual(TEXT("Overcast stays dry"), W.Evaluate(60.0).Rain, 0.0, 1e-9);
	}
	return true;
}

// The rain line (docs/rain-hits/ step 2, RainLine.h): the fit finds a shower's edge along the storm's travel, its width and
// the rain on each side; the camera's side keeps the camera's rain; uniform rain has no line; Amount (what the shader
// computes) follows the profile it was fitted to.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRainLineTest, "SailingSim.Visual.RainLine", RainHitsTestsLocal::RainHitsFlags)

bool FRainLineTest::RunTest(const FString& Parameters)
{
	using namespace SailingRainLine;

	// A soft step: dry before 800 m, 0.6 past it, over +/-125 m (a storm's rain edge is 250 m wide).
	auto Step = [](double S) { return 0.6 * SmoothStep01((S - 800.0 + 125.0) / 250.0); };
	{
		const FLine L = FitRainLine(Step, 0.0, 3000.0);
		TestTrue(TEXT("A shower ahead: a line"), L.bOn);
		TestEqual(TEXT("The edge is where the rain is half way"), L.EdgeS, 800.0, 10.0);
		TestEqual(TEXT("Its half width is the step's"), L.HalfWidthM, 125.0, 30.0);
		TestEqual(TEXT("Dry on the camera's side"), L.RainA, 0.0, 1e-6);
		TestEqual(TEXT("The shower's rain past it"), L.RainB, 0.6, 1e-3);
		for (double S = -500.0; S <= 2000.0; S += 50.0)
			TestEqual(FString::Printf(TEXT("The shader's rain at %.0f m follows the weather's"), S), Amount(L, S, 0.3), Step(S), 0.04);
		TestEqual(TEXT("No line: the fallback"), Amount(FLine(), 123.0, 0.3), 0.3, 1e-12);
	}
	// The same shower leaving: the camera inside it, the edge behind (rain falls from 0.6 to nothing going on).
	{
		const FLine L = FitRainLine([&](double S) { return 0.6 - Step(S); }, 1500.0, 3000.0);
		TestTrue(TEXT("A shower leaving: a line"), L.bOn);
		TestEqual(TEXT("Rain before the edge"), L.RainA, 0.6, 1e-3);
		TestEqual(TEXT("Dry past it, the camera's side"), L.RainB, 0.0, 1e-6);
	}
	// A storm's rain peaks just inside its edge and eases behind: the camera, deep inside, keeps its own rain to the edge.
	{
		auto Storm = [&](double S) { return Step(S) * (1.0 - 0.5 * SmoothStep01((S - 1000.0) / 1500.0)); };
		const FLine L = FitRainLine(Storm, 2600.0, 3000.0);
		TestTrue(TEXT("Inside a storm: a line behind"), L.bOn);
		TestEqual(TEXT("The camera's side has the camera's rain"), L.RainB, Storm(2600.0), 1e-9);
		TestEqual(TEXT("At the camera the shader's rain is the boat's"), Amount(L, 2600.0, 0.0), Storm(2600.0), 1e-9);
		TestEqual(TEXT("Dry outside"), L.RainA, 0.0, 1e-6);
	}
	// Uniform rain (Light rain, Steady rain, Rain) and dry weather: no line, the water keeps its one rain.
	TestFalse(TEXT("Uniform rain: no line"), FitRainLine([](double) { return 0.6; }, 0.0, 3000.0).bOn);
	TestFalse(TEXT("Dry: no line"), FitRainLine([](double) { return 0.0; }, 0.0, 3000.0).bOn);
	TestFalse(TEXT("A change smaller than MinStep: no line"), FitRainLine([&](double S) { return 0.5 + 0.02 * Step(S) / 0.6; }, 0.0, 3000.0).bOn);
	// A sharp edge still gets a width the water mesh can show.
	{
		const FLine L = FitRainLine([](double S) { return S > 400.0 ? 0.6 : 0.0; }, 0.0, 3000.0);
		TestTrue(TEXT("A sharp edge: a line"), L.bOn);
		TestTrue(TEXT("Never narrower than MinHalfWidthM"), L.HalfWidthM >= MinHalfWidthM);
		TestEqual(TEXT("Placed within a sample of the edge"), L.EdgeS, 400.0, 50.0);
	}
	return true;
}

// Catch old material packages that would silently ignore the weather parameters.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRainWeatherMaterialsTest, "SailingSim.Visual.RainWeather.Materials", RainHitsTestsLocal::RainHitsFlags)
bool FRainWeatherMaterialsTest::RunTest(const FString&)
{
	for (const TCHAR* Name : { TEXT("M_WaterV4"), TEXT("MI_WaterV4_Ships"), TEXT("MI_WaterV4_FarWake"), TEXT("MI_WaterV4_ShipsFarWake") })
	{
		const FString Path = FString::Printf(TEXT("/Game/Materials/%s.%s"), Name, Name);
		UMaterialInterface* Water = Cast<UMaterialInterface>(FSoftObjectPath(Path).TryLoad());
		if (!TestNotNull(*Path, Water)) continue;
		for (const TCHAR* Pin : { TEXT("RainLine"), TEXT("RainLineA"), TEXT("RainLineB") })
		{
			FLinearColor Value;
			TestTrue(*FString::Printf(TEXT("%s has %s disabled by default"), Name, Pin),
				Water->GetVectorParameterValue(FHashedMaterialParameterInfo(Pin), Value) && Value.A == 0.f);
		}
	}
	for (const TCHAR* Name : { TEXT("M_RainLate"), TEXT("M_RainDropsLate") })
	{
		const FString Path = FString::Printf(TEXT("/Game/Materials/%s.%s"), Name, Name);
		UMaterial* Late = Cast<UMaterial>(FSoftObjectPath(Path).TryLoad());
		if (TestNotNull(*Path, Late))
			TestTrue(*FString::Printf(TEXT("%s renders after blur"), Name), Late->TranslucencyPass == MTP_AfterMotionBlur);
	}
	return true;
}

#endif

// Hurricane weather (docs/hurricane/, storm visuals plan O7, Jan 15 2027 update): the storm's wind field (Holland's profile,
// inflow, the track's asymmetry), its rain bands, eyewall and eye, its sea, where it is put for the start, the weather preset,
// the wind field it drives, the sky's deck, and the Conditions screen's Hurricane card. The offline twin is
// Tools/weather/hurricane_profile.py (--self-test, --golden): the golden numbers below are its output.
#include "Misc/AutomationTest.h"
#include "CloudSky.h"
#include "Hurricane.h"
#include "SailSave.h"
#include "SailSession.h"
#include "SailingSettings.h"
#include "Weather.h"
#include "Wind.h"
#include "WindClimate.h"
#include "UI/SailCatalog.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace HurricaneTestsLocal
{
	constexpr EAutomationTestFlags HurricaneFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** The difference of two bearings (deg), -180..180. */
	double AngleDiff(double A, double B) { return FMath::Fmod(A - B + 540.0, 360.0) - 180.0; }

	const FSailPreset* HurricaneCard()
	{
		return USailSessionSubsystem::Presets().FindByPredicate([](const FSailPreset& P) { return P.Id == FName(TEXT("Hurricane")); });
	}

	Sailing::FHurricane DefaultStorm()
	{
		Sailing::FHurricane H;
		H.bActive = true;
		return H;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHurricaneGoldenTest, "SailingSim.Physics.Hurricane.Golden", HurricaneTestsLocal::HurricaneFlags)
bool FSailingHurricaneGoldenTest::RunTest(const FString&)
{
	// python3 -I Tools/weather/hurricane_profile.py --golden: the default storm at the origin moving north, and the placement
	// for the card's start. The C++ and the script are the same formulas; they agree to the printed decimals.
	using namespace Sailing;
	const FHurricane H = HurricaneTestsLocal::DefaultStorm();
	struct FPoint { double N, E, Knots, From; };
	static const FPoint Golden[] = {
		{ 0, 30000, 80.27, 170.7 },
		{ 0, -30000, 69.74, 349.2 },
		{ 0, 113000, 48.20, 159.4 },
		{ 60000, 60000, 54.74, 116.7 },
		{ 0, 5000, 1.00, 170.7 },
	};
	for (const FPoint& P : Golden)
	{
		double Kn, From;
		H.WindKnotsFrom(P.N, P.E, 0.0, Kn, From);
		TestEqual(FString::Printf(TEXT("Speed at %.0f N %.0f E"), P.N, P.E), Kn, P.Knots, 0.01);
		TestEqual(FString::Printf(TEXT("Direction at %.0f N %.0f E"), P.N, P.E), From, P.From, 0.1);
	}
	FHurricane Placed;
	const double R = Placed.PlaceForWind(0.0, 0.0, 45.0, 115.0);
	double Kn, From;
	Placed.WindKnotsFrom(0.0, 0.0, 0.0, Kn, From);
	TestEqual(TEXT("Placement distance (km)"), R / 1000.0, 120.49, 0.01);
	TestEqual(TEXT("Placement wind"), Kn, 45.0, 0.01);
	TestEqual(TEXT("Placement direction"), From, 115.0, 0.1);
	TestEqual(TEXT("Placement track"), Placed.TrackDeg, 358.3, 0.1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHurricaneProfileTest, "SailingSim.Physics.Hurricane.Profile", HurricaneTestsLocal::HurricaneFlags)
bool FSailingHurricaneProfileTest::RunTest(const FString&)
{
	using namespace Sailing;
	const FHurricane H = HurricaneTestsLocal::DefaultStorm();
	// Holland's profile peaks at Rmax, at Vmax.
	double BestR = 0.0, BestV = 0.0;
	for (int32 I = 0; I < 400; ++I)
	{
		const double R = H.RmaxM * (0.2 + 0.01 * I);
		const double V = FHurricane::HollandSpeed(R, H.VmaxKnots, H.RmaxM, H.B);
		if (V > BestV) { BestV = V; BestR = R; }
	}
	TestEqual(TEXT("Peak at Rmax"), BestR / H.RmaxM, 1.0, 0.02);
	TestEqual(TEXT("Peak is Vmax"), BestV, H.VmaxKnots, 0.01);
	// A calm eye.
	double Kn, From;
	H.WindKnotsFrom(0.0, 0.2 * H.RmaxM, 0.0, Kn, From);
	TestTrue(TEXT("Calm eye (under a quarter of Vmax at 0.2 Rmax)"), Kn < 0.25 * H.VmaxKnots);
	// Cyclonic with inflow (northern hemisphere): east of the centre the wind is from the south-southeast, north of it from
	// the east-northeast.
	H.WindKnotsFrom(0.0, 3.0 * H.RmaxM, 0.0, Kn, From);
	TestTrue(FString::Printf(TEXT("East side: from SSE (%.0f)"), From), From > 150.0 && From < 175.0);
	H.WindKnotsFrom(3.0 * H.RmaxM, 0.0, 0.0, Kn, From);
	TestTrue(FString::Printf(TEXT("North side: from ENE (%.0f)"), From), From > 60.0 && From < 85.0);
	// The right of the track (moving north: the east side) is the stronger.
	double East, West;
	H.WindKnotsFrom(0.0, 2.0 * H.RmaxM, 0.0, East, From);
	H.WindKnotsFrom(0.0, -2.0 * H.RmaxM, 0.0, West, From);
	TestTrue(FString::Printf(TEXT("Right of track stronger (%.1f vs %.1f kn)"), East, West), East > West + 2.0);
	// Bean's outer bands: Force 9 to 10 (41 to 55 kn, a few knots either side) between 90 and 140 km.
	for (double Km : { 90.0, 113.0, 140.0 })
	{
		double A, B;
		H.WindKnotsFrom(0.0, Km * 1000.0, 0.0, A, From);
		H.WindKnotsFrom(0.0, -Km * 1000.0, 0.0, B, From);
		const double Top = FMath::Max(A, B);
		TestTrue(FString::Printf(TEXT("Force 9-10 at %.0f km (%.1f kn)"), Km, Top), Top >= 38.0 && Top <= 58.0);
	}
	// Holland's pressure drop for a category 1: about 33 hPa.
	TestEqual(TEXT("Central pressure drop"), H.CentralDropHpa(), 33.2, 0.2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHurricanePlacementTest, "SailingSim.Physics.Hurricane.Placement", HurricaneTestsLocal::HurricaneFlags)
bool FSailingHurricanePlacementTest::RunTest(const FString&)
{
	using namespace Sailing;
	using namespace HurricaneTestsLocal;
	const double Bx = 1000.0, By = -2000.0;
	FHurricane H;
	H.PlaceForWind(Bx, By, 45.0, 115.0);
	TestTrue(TEXT("Active once placed"), H.bActive);
	double Kn, From;
	H.WindKnotsFrom(Bx, By, 0.0, Kn, From);
	TestEqual(TEXT("The start has the chosen wind"), Kn, 45.0, 0.3);
	TestEqual(TEXT("... from the chosen way"), AngleDiff(From, 115.0), 0.0, 1.0);
	double R0, Bearing;
	H.Polar(Bx, By, 0.0, R0, Bearing);
	const double Rel = AngleDiff(FMath::RadiansToDegrees(Bearing), H.TrackDeg);
	TestTrue(FString::Printf(TEXT("In the right-front quadrant (%.0f deg right of the track)"), Rel), Rel > 0.0 && Rel < 90.0);
	TestTrue(TEXT("Outer bands: 90 to 160 km off"), R0 > 90000.0 && R0 < 160000.0);
	double R1;
	H.Polar(Bx, By, 3600.0, R1, Bearing);
	TestTrue(TEXT("The storm closes in over an hour"), R1 < R0);
	// A band arrives within ten minutes; the start is out of the band.
	double Soon = 0.0;
	for (int32 K = 0; K <= 20; ++K) Soon = FMath::Max(Soon, H.BandPresence(Bx, By, 30.0 * K));
	TestTrue(TEXT("Not in a band at the start"), H.BandPresence(Bx, By, 0.0) < 0.2);
	TestTrue(TEXT("A band within ten minutes"), Soon > 0.5);
	// Stronger and weaker starts move the storm closer and farther; the wind is clamped to what the storm has.
	FHurricane Near, Far;
	const double RNear = Near.PlaceForWind(Bx, By, 60.0, 115.0), RFar = Far.PlaceForWind(Bx, By, 35.0, 115.0);
	TestTrue(TEXT("60 kn is closer than 35 kn"), RNear < R0 && R0 < RFar);
	FHurricane Over;
	Over.PlaceForWind(Bx, By, 200.0, 115.0);
	Over.WindKnotsFrom(Bx, By, 0.0, Kn, From);
	TestTrue(TEXT("Asked for more than the storm has: its strongest outside the eyewall"), Kn <= Over.VmaxKnots + 3.0);
	// The eye set piece: on the track, the eye on her at the time asked.
	FHurricane Eye;
	Eye.PlaceForWind(0.0, 0.0, 45.0, 115.0, 30.0);
	double D;
	Eye.Polar(0.0, 0.0, 1800.0, D, Bearing);
	TestTrue(TEXT("Eye set piece: the centre reaches her on time"), D < 0.05 * Eye.RmaxM);
	TestTrue(TEXT("... time-compressed"), Eye.TimeScale > 1.0);
	double Before, After;
	Eye.WindKnotsFrom(0.0, 0.0, 1800.0 - 600.0, Kn, Before);
	Eye.WindKnotsFrom(0.0, 0.0, 1800.0 + 600.0, Kn, After);
	TestTrue(TEXT("... and the wind comes from the other way after it"), FMath::Abs(AngleDiff(Before, After)) > 150.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHurricaneRainSeaTest, "SailingSim.Physics.Hurricane.RainAndSea", HurricaneTestsLocal::HurricaneFlags)
bool FSailingHurricaneRainSeaTest::RunTest(const FString&)
{
	using namespace Sailing;
	using namespace HurricaneTestsLocal;
	const FHurricane H = DefaultStorm();
	TestTrue(TEXT("Eyewall rain is heavy"), H.RainRateAt(0.0, 1.05 * H.RmaxM, 0.0) > 40.0);
	TestTrue(TEXT("The eye is dry"), H.RainRateAt(0.0, 0.2 * H.RmaxM, 0.0) < 0.5);
	TestTrue(TEXT("The eye is clear overhead"), H.DeckPresence(0.0, 0.2 * H.RmaxM, 0.0) < 0.05);
	double BandMax = 0.0;
	for (int32 Km = 60; Km < 200; ++Km) BandMax = FMath::Max(BandMax, H.RainRateAt(0.0, Km * 1000.0, 0.0));
	TestTrue(FString::Printf(TEXT("Band rain 12 to 40 mm/h (%.0f)"), BandMax), BandMax > 12.0 && BandMax <= 40.0);
	TestEqual(TEXT("Zone: eye"), int32(H.ZoneAt(0.0, 0.1 * H.RmaxM, 0.0)), int32(EHurricaneZone::Eye));
	TestEqual(TEXT("Zone: eyewall"), int32(H.ZoneAt(0.0, 1.05 * H.RmaxM, 0.0)), int32(EHurricaneZone::Eyewall));
	TestEqual(TEXT("Zone: far outside"), int32(H.ZoneAt(0.0, 1000000.0, 0.0)), int32(EHurricaneZone::Outside));

	// The sea at the card's start: 4.5 to 8.5 m uncapped (wind sea 4 m at 8.5 s, swell 4.7 m at 12 s), capped at 5 m together,
	// the swell from the centre's way.
	FHurricane P;
	P.PlaceForWind(1000.0, -2000.0, 45.0, 115.0);
	double WHs, WTp, SHs, STp, SFrom;
	P.SeaAt(1000.0, -2000.0, 0.0, 0.0, WHs, WTp, SHs, STp, SFrom);
	const double Total = FMath::Sqrt(WHs * WHs + SHs * SHs);
	TestTrue(FString::Printf(TEXT("Uncapped sea %.1f m"), Total), Total > 4.5 && Total < 8.5);
	TestTrue(TEXT("Wind sea period 7 to 10 s"), WTp > 7.0 && WTp < 10.0);
	TestTrue(TEXT("Swell period 11 to 14 s"), STp >= 11.0 && STp <= 14.0);
	P.SeaAt(1000.0, -2000.0, 0.0, FHurricane::kSeaCapM, WHs, WTp, SHs, STp, SFrom);
	TestEqual(TEXT("Capped together"), FMath::Sqrt(WHs * WHs + SHs * SHs), FHurricane::kSeaCapM, 1e-6);
	double Cx, Cy;
	P.CentreAt(0.0, Cx, Cy);
	const double ToCentre = FMath::Fmod(FMath::RadiansToDegrees(FMath::Atan2(Cy + 2000.0, Cx - 1000.0)) + 360.0, 360.0);
	TestEqual(TEXT("Swell from the storm"), AngleDiff(SFrom, ToCentre), 0.0, 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHurricaneWeatherTest, "SailingSim.Physics.Hurricane.Weather", HurricaneTestsLocal::HurricaneFlags)
bool FSailingHurricaneWeatherTest::RunTest(const FString&)
{
	// The preset: the storm put for the start, the state the start's, the sea, sky and rain the storm's; other presets none.
	using namespace Sailing;
	using namespace HurricaneTestsLocal;
	TestEqual(TEXT("The game's weather enum matches the preset"), int32(ESailingWeather::Hurricane), int32(EWeatherPreset::Hurricane));
	TestEqual(TEXT("Its name"), FString(WeatherPresetName(EWeatherPreset::Hurricane)), FString(TEXT("Hurricane")));
	const double Bx = 500.0, By = -800.0;
	FWeatherSystem W;
	W.SetClimate(9, true);
	W.Configure(EWeatherPreset::Hurricane, 3, 13.0, Bx, By);
	FWeatherState S = W.Evaluate(0.0);
	TestTrue(TEXT("A hurricane"), S.Hurricane.bActive);
	TestEqual(TEXT("Force 9 at the start (the default)"), S.Wind.SpeedKnots, FWeatherSystem::kHurricaneStartKnots, 0.3);
	TestEqual(TEXT("From the east-southeast"), AngleDiff(S.Wind.FromDegrees, FWeatherSystem::kHurricaneFromDeg), 0.0, 1.0);
	TestTrue(TEXT("Its gusts: about 1.25 times"), S.Wind.GustIntensity > GustIntensityForFactor(1.2) && S.Wind.GustIntensity < GustIntensityForFactor(1.4));
	TestTrue(TEXT("Rains where the storm rains"), S.bStormRain);
	TestEqual(TEXT("Rain rate is the storm's"), S.RainRateAt(Bx + 30000.0, By, 0.0, 0.0), S.Hurricane.RainRateAt(Bx + 30000.0, By, 0.0), 1e-9);
	TestTrue(TEXT("Not the thunderstorm's phases"), S.Storm == EStormPhase::None && !S.Front.bActive);
	TestTrue(TEXT("Its own sea (wind sea and swell given)"), S.WindSeaHsM > 2.0 && S.SwellHsM > 2.0);
	TestTrue(TEXT("... under the cap"), FMath::Sqrt(S.WindSeaHsM * S.WindSeaHsM + S.SwellHsM * S.SwellHsM) <= FHurricane::kSeaCapM + 0.2);
	TestEqual(TEXT("... rounded to a quarter metre"), FMath::Fmod(S.WindSeaHsM, 0.25), 0.0, 1e-9);
	TestTrue(TEXT("A low heavy deck"), S.Sky[ECloudLayer::Stratus].Coverage > 0.8 && S.Sky[ECloudLayer::Stratus].BaseKm < 0.6);
	TestTrue(TEXT("Tropical air"), S.AirC > 25.0 && S.Wind.AirMinusWaterC < 0.0);
	TestTrue(TEXT("The storm about 120 km off"), S.StormDistanceKm > 100.0 && S.StormDistanceKm < 140.0);
	// A band reaches the start within ten minutes: darker, wetter, less to see.
	double MaxRain = 0.0, MinVis = 1e9;
	for (int32 K = 0; K <= 20; ++K)
	{
		const FWeatherState B = W.Evaluate(30.0 * K);
		MaxRain = FMath::Max(MaxRain, B.Rain);
		MinVis = FMath::Min(MinVis, B.VisibilityKm);
	}
	TestTrue(TEXT("A rain band within ten minutes"), MaxRain > 0.4 && MaxRain > S.Rain + 0.2);
	TestTrue(TEXT("... visibility down to a few km"), MinVis < 4.0);
	// The session's start: another wind and direction move the storm.
	W.SetHurricaneStart(55.0, 140.0);
	S = W.Evaluate(0.0);
	TestEqual(TEXT("Session wind"), S.Wind.SpeedKnots, 55.0, 0.3);
	TestEqual(TEXT("Session direction"), AngleDiff(S.Wind.FromDegrees, 140.0), 0.0, 1.0);
	// Other presets carry no hurricane, and setting a start on them changes nothing.
	FWeatherSystem M;
	M.Configure(EWeatherPreset::Mistral, 1, 13.0, 0.0, 0.0);
	M.SetHurricaneStart(50.0, 100.0);
	TestFalse(TEXT("The mistral has no hurricane"), M.Evaluate(0.0).Hurricane.bActive);
	TestFalse(TEXT("... nor its system"), M.GetHurricane().bActive);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHurricaneWindFieldTest, "SailingSim.Physics.Hurricane.WindField", HurricaneTestsLocal::HurricaneFlags)
bool FSailingHurricaneWindFieldTest::RunTest(const FString&)
{
	// The wind field the sails feel: at the boat the storm's wind at her (gusts about it), elsewhere the storm's wind there.
	using namespace Sailing;
	using namespace HurricaneTestsLocal;
	FWeatherSystem W;
	W.SetClimate(9, true);
	W.Configure(EWeatherPreset::Hurricane, 3, 13.0, 0.0, 0.0);
	const FWeatherState S = W.Evaluate(0.0);
	FWindField Field;
	FWeatherSystem::ApplyToWind(S, Field, 0.0, 0.0, 0.0);
	TestTrue(TEXT("ApplyToWind carries the storm"), Field.GetHurricane().bActive);
	// The mean over a minute at the boat (gusts averaged out) is near the storm's.
	double Sum = 0.0, SumX = 0.0, SumY = 0.0;
	constexpr int32 Samples = 240;
	for (int32 I = 0; I < Samples; ++I)
	{
		const Vec3 V = Field.VelocityAt(Vec3(0.0, 0.0, 10.0), 0.25 * I);
		Sum += V.LengthXY();
		SumX += V.X;
		SumY += V.Y;
	}
	const double MeanKn = Sum / Samples / kKnot;
	const double MeanFrom = FMath::Fmod(FMath::RadiansToDegrees(FMath::Atan2(SumY, SumX)) + 180.0 + 360.0, 360.0);
	TestTrue(FString::Printf(TEXT("Mean at the boat near the storm's (%.1f kn)"), MeanKn), FMath::Abs(MeanKn - S.Wind.SpeedKnots) < 0.2 * S.Wind.SpeedKnots);
	TestTrue(FString::Printf(TEXT("... from its way (%.0f)"), MeanFrom), FMath::Abs(AngleDiff(MeanFrom, S.Wind.FromDegrees)) < 15.0);
	// Thirty kilometres toward the storm the wind is stronger and turned (the storm's, not the boat's carried over).
	double Cx, Cy;
	S.Hurricane.CentreAt(0.0, Cx, Cy);
	const double D = FMath::Sqrt(Cx * Cx + Cy * Cy);
	const double Px = Cx / D * 30000.0, Py = Cy / D * 30000.0;
	double NearKn, NearFrom;
	S.Hurricane.WindKnotsFrom(Px, Py, 0.0, NearKn, NearFrom);
	TestTrue(TEXT("The storm is stronger nearer its centre"), NearKn > S.Wind.SpeedKnots + 3.0);
	TestTrue(TEXT("The field's mean there is the storm's"), FMath::Abs(Field.MeanSurfaceRoughnessAt(Px, Py, 0.0) * 8.0 / kKnot - NearKn) < 0.01);
	double ReadFrom, Factor;
	Field.ReadableAt(Px, Py, 0.0, ReadFrom, Factor);
	TestTrue(TEXT("What a sailor reads there is stronger than at the boat"), Factor > 1.0);
	// Without a storm the field is unchanged (the classic fields' own tests hold the rest).
	FWindField Plain;
	FWindParams P;
	P.SpeedKnots = 12.0;
	Plain.SetParams(P);
	TestEqual(TEXT("No storm: mean roughness from the params"), Plain.MeanSurfaceRoughnessAt(5000.0, 5000.0, 0.0), 12.0 * kKnot / 8.0, 1e-9);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHurricaneSkyTest, "SailingSim.Visual.HurricaneDeck", HurricaneTestsLocal::HurricaneFlags)
bool FSailingHurricaneSkyTest::RunTest(const FString&)
{
	// The weather map's stratus follows the storm's deck: the eye clear, the eyewall closed.
	using namespace Sailing;
	FWeatherSystem W;
	W.Configure(EWeatherPreset::Hurricane, 3, 13.0, 0.0, 0.0);
	FWeatherState S = W.Evaluate(0.0);
	const FHurricane H = S.Hurricane;
	double Cx, Cy;
	H.CentreAt(0.0, Cx, Cy);
	S.Sky.DriftX = S.Sky.DriftY = 0.0;   // texels where they lie
	FWeatherMap Map;
	Map.DeckPresence = [H](double X, double Y) { return H.DeckPresence(X, Y, 0.0); };
	Map.Paint(S.Sky, S.Front, Cx, Cy, 0.0);
	const double Cell = FWeatherMap::SizeMeters / FWeatherMap::N;
	auto Stratus = [&](double X, double Y)
	{
		const int32 R = FMath::Clamp(int32((X - Map.OriginX()) / Cell), 0, FWeatherMap::N - 1), C = FMath::Clamp(int32((Y - Map.OriginY()) / Cell), 0, FWeatherMap::N - 1);
		return double(Map.Pixels()[(size_t(R) * FWeatherMap::N + C) * 4 + 1]);
	};
	const double Eye = Stratus(Cx, Cy), Wall = Stratus(Cx, Cy + 1.05 * H.RmaxM);
	TestTrue(FString::Printf(TEXT("The eye is clear (%.2f) and the eyewall closed (%.2f)"), Eye, Wall), Eye < 0.2 && Wall > 0.8);
	// Out in the outer bands (a map round a point 120 km east): the bands closed, the gaps between them broken.
	const double Ox = Cx, Oy = Cy + 120000.0;
	FWeatherMap Outer;
	Outer.DeckPresence = Map.DeckPresence;
	Outer.Paint(S.Sky, S.Front, Ox, Oy, 0.0);
	auto OuterStratus = [&](double X, double Y)
	{
		const int32 R = FMath::Clamp(int32((X - Outer.OriginX()) / Cell), 0, FWeatherMap::N - 1), C = FMath::Clamp(int32((Y - Outer.OriginY()) / Cell), 0, FWeatherMap::N - 1);
		return double(Outer.Pixels()[(size_t(R) * FWeatherMap::N + C) * 4 + 1]);
	};
	int32 InBand = 0, InGap = 0, BandClosed = 0, GapBroken = 0;
	for (int32 I = -30; I <= 30; ++I)
	{
		for (int32 J = -30; J <= 30; ++J)
		{
			const double X = Ox + I * 1000.0, Y = Oy + J * 1000.0;
			const double Band = H.BandPresence(X, Y, 0.0), P = OuterStratus(X, Y);
			if (Band > 0.4) { ++InBand; BandClosed += P > 0.7; }
			else if (Band < 0.02) { ++InGap; GapBroken += P > 0.05 && P < 0.75; }
		}
	}
	TestTrue(TEXT("The outer map has bands and gaps"), InBand > 20 && InGap > 200);
	TestTrue(FString::Printf(TEXT("Bands closed (%d of %d)"), BandClosed, InBand), BandClosed > 0.9 * InBand);
	TestTrue(FString::Printf(TEXT("Gaps broken (%d of %d)"), GapBroken, InGap), GapBroken > 0.8 * InGap);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingHurricaneCardTest, "SailingSim.UI.Hurricane.Card", HurricaneTestsLocal::HurricaneFlags)
bool FSailingHurricaneCardTest::RunTest(const FString&)
{
	using namespace HurricaneTestsLocal;
	const FSailPreset* Card = HurricaneCard();
	TestNotNull(TEXT("The Hurricane card"), Card);
	if (!Card) return false;
	TestEqual(TEXT("Its name"), Card->Name, FString(TEXT("Hurricane")));
	TestTrue(TEXT("Open sea only"), Card->bOceanOnly);
	TestTrue(TEXT("Its sky"), Card->Values.Sky == ESailSky::Hurricane);
	TestEqual(TEXT("It runs the hurricane"), USailSessionSubsystem::WeatherPresetFor(ESailSky::Hurricane), int32(ESailingWeather::Hurricane));
	TestEqual(TEXT("The sky's name"), USailSessionSubsystem::SkyName(ESailSky::Hurricane), FString(TEXT("Hurricane")));
	TestTrue(TEXT("Bean's outer bands: Force 9-10 (41 to 55 kn)"), Card->Values.WindKn >= 41.f && Card->Values.WindKn <= 55.f);
	TestTrue(TEXT("Onshore on the Texas coast (from the south-east quarter)"), Card->Values.WindFromDeg >= 90.f && Card->Values.WindFromDeg <= 180.f);
	TestFalse(TEXT("Not on the lake"), USailSessionSubsystem::PresetAvailable(*Card, 0));
	for (int32 World : { 1, 2, 3, 4 }) TestTrue(FString::Printf(TEXT("On world %d"), World), USailSessionSubsystem::PresetAvailable(*Card, World));
	// The sea's sliders hold the card as it is; the lake's keep their tops.
	TestEqual(TEXT("Lake wind top"), USailSessionSubsystem::WindMaxKn(0), 30.f);
	for (int32 World : { 1, 3, 4 })
	{
		TestTrue(TEXT("Sea wind slider holds the card"), USailSessionSubsystem::WindMaxKn(World) >= Card->Values.WindKn);
		TestTrue(TEXT("Sea gust slider holds the card"), USailSessionSubsystem::GustMaxKn(World) >= Card->Values.GustKn);
		FSailConditions K;
		USailSessionSubsystem::ApplyPreset(K, *Card);
		TestFalse(TEXT("On the sea: left as it is"), USailSessionSubsystem::FitConditionsToWorld(K, World));
	}
	// Carried to the lake: the lesson day.
	FSailConditions K;
	USailSessionSubsystem::ApplyPreset(K, *Card);
	TestTrue(TEXT("Fitted to the lake"), USailSessionSubsystem::FitConditionsToWorld(K, 0));
	TestFalse(TEXT("... no hurricane"), K.Sky == ESailSky::Hurricane);
	TestTrue(TEXT("Hurricane, Gale and Waterspouts are the sea's skies"), USailSessionSubsystem::IsOceanOnlySky(ESailSky::Hurricane) && USailSessionSubsystem::IsOceanOnlySky(ESailSky::Gale)
		&& USailSessionSubsystem::IsOceanOnlySky(ESailSky::Waterspouts)
		&& !USailSessionSubsystem::IsOceanOnlySky(ESailSky::Storms));
	// What to expect, in plain words.
	const FString Expect = SailCatalog::Expect(Card->Values.WindKn, Card->Values.GustKn, int32(ESailSky::Hurricane), 13.f, 9, 10, 0, 4);
	TestTrue(TEXT("Expect: a hurricane"), Expect.Contains(TEXT("hurricane")));
	TestTrue(TEXT("Expect: rain bands"), Expect.Contains(TEXT("rain bands")));
	TestTrue(TEXT("Expect: reef, in plain words"), Expect.Contains(TEXT("reef right down (make the sail as small as it goes)")));
	TestFalse(TEXT("Expect: not the gale's squall line"), Expect.Contains(TEXT("squall line")));
	TestEqual(TEXT("Loading look: Grey"), FString(SailCatalog::LoadingLookName(SailCatalog::LoadingLook(Card->Values, 4))), FString(TEXT("Grey")));

	// Saved by name and read back; the older skies keep their numbers.
	USailingSettings* Old = NewObject<USailingSettings>();
	USailSessionSave* OldSession = NewObject<USailSessionSave>();
	OldSession->bHasLast = true;
	OldSession->Last.World = 4;
	USailSessionSubsystem::ApplyPreset(OldSession->Last.Conditions, *Card);
	FSailSave Save;
	Save.Capture(*Old, *OldSession);
	const FString Text = Save.ToJson();
	TestTrue(TEXT("The sky is written by name"), Text.Contains(TEXT("\"Hurricane\"")));
	FSailSave Read;
	TestEqual(TEXT("Reads back"), int32(FSailSave::FromJson(Text, Read)), int32(FSailSave::EResult::Ok));
	USailingSettings* New = NewObject<USailingSettings>();
	USailSessionSave* NewSession = NewObject<USailSessionSave>();
	Read.Apply(*New, *NewSession);
	TestTrue(TEXT("Last sky: the hurricane"), NewSession->Last.Conditions.Sky == ESailSky::Hurricane);
	TestEqual(TEXT("Last card"), NewSession->Last.Conditions.PresetId, FName(TEXT("Hurricane")));
	TestEqual(TEXT("The gale keeps its number"), int32(ESailSky::Gale), 6);
	TestEqual(TEXT("Waterspouts keep their number"), int32(ESailSky::Waterspouts), 7);
	TestEqual(TEXT("Steady rain keeps its number"), int32(ESailSky::SteadyRain), 9);
	TestEqual(TEXT("The hurricane is last"), int32(ESailSky::Hurricane), 10);
	return true;
}

#endif

// Vessel water Build 2 (docs/vessel-ride/): power vessels ride the waves drawn under them, a powerboat following the chop and
// a ship hardly moving.

#include "Misc/AutomationTest.h"
#include "VesselRide.h"
#include "SailingSim.h"

using namespace Sailing;

namespace
{
	constexpr EAutomationTestFlags VesselRideFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** A short-crested chop of about 1 m (five trains, 2.2 to 4 s, from around the compass), deep water. */
	double Chop(double X, double Y, double T)
	{
		struct FTrain { double A, Period, Dir, Phase; };
		static const FTrain Trains[] = { { 0.3, 3.0, 0.2, 0.1 }, { 0.25, 3.5, -0.4, 1.3 }, { 0.2, 2.6, 0.7, 2.2 }, { 0.15, 4.0, -0.1, 0.7 }, { 0.1, 2.2, 1.2, 4.0 } };
		double H = 0.0;
		for (const FTrain& Tr : Trains)
		{
			const double W = 2.0 * UE_DOUBLE_PI / Tr.Period, K = W * W / 9.81;
			H += Tr.A * FMath::Cos(K * (X * FMath::Cos(Tr.Dir) + Y * FMath::Sin(Tr.Dir)) - W * T + Tr.Phase);
		}
		return H;
	}

	struct FRideResult { double MeanGap = 0.0, WorstGap = 0.0, MaxPitchDeg = 0.0, MaxRollDeg = 0.0; };

	/** Two minutes at Speed (m/s) on heading 0.6 rad through the chop: the gap between her drawn bow and stern and the sea there. */
	FRideResult Ride(double Length, double Beam, double Speed)
	{
		FVesselRide R;
		FRideResult Out;
		double Sum = 0.0;
		int32 N = 0;
		const double Heading = 0.6, Dt = 1.0 / 60.0;
		for (int32 F = 0; F < 120 * 60; ++F)
		{
			const double T = F * Dt, X = Speed * FMath::Cos(Heading) * T, Y = Speed * FMath::Sin(Heading) * T;
			R.Update(Dt, X, Y, Heading, Length, Beam, [T](double PX, double PY) { return Chop(PX, PY, T); });
			if (F < 60) continue;
			const double Half = 0.4 * Length, Drop = FMath::Sin(R.PitchDown()) * Half;
			const double Bow = FMath::Abs(R.Heave() - Drop - Chop(X + FMath::Cos(Heading) * Half, Y + FMath::Sin(Heading) * Half, T));
			const double Stern = FMath::Abs(R.Heave() + Drop - Chop(X - FMath::Cos(Heading) * Half, Y - FMath::Sin(Heading) * Half, T));
			Sum += FMath::Max(Bow, Stern);
			++N;
			Out.WorstGap = FMath::Max(Out.WorstGap, FMath::Max(Bow, Stern));
			Out.MaxPitchDeg = FMath::Max(Out.MaxPitchDeg, FMath::Abs(FMath::RadiansToDegrees(R.PitchDown())));
			Out.MaxRollDeg = FMath::Max(Out.MaxRollDeg, FMath::Abs(FMath::RadiansToDegrees(R.RollUp())));
		}
		Out.MeanGap = Sum / FMath::Max(N, 1);
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVesselRideTest, "SailingSim.Visual.VesselRide", VesselRideFlags)
bool FVesselRideTest::RunTest(const FString&)
{
	const FRideResult Boat = Ride(6.0, 2.4, 10.0);
	const FRideResult Ship = Ride(230.0, 32.0, 5.0);
	AddInfo(FString::Printf(TEXT("Powerboat in a 1 m chop: bow/stern gap mean %.2f m, worst %.2f m, pitch up to %.1f deg; ship: pitch up to %.2f deg, roll %.2f deg"),
		Boat.MeanGap, Boat.WorstGap, Boat.MaxPitchDeg, Ship.MaxPitchDeg, Ship.MaxRollDeg));
	TestTrue(TEXT("The powerboat's waterline keeps within 0.3 m of the sea at bow and stern (mean)"), Boat.MeanGap < 0.3);
	TestTrue(TEXT("... and never more than 0.6 m off"), Boat.WorstGap < 0.6);
	TestTrue(TEXT("The powerboat pitches with the chop (past 3 deg)"), Boat.MaxPitchDeg > 3.0);
	TestTrue(TEXT("The ship's pitch stays under 0.5 deg"), Ship.MaxPitchDeg < 0.5);

	// Flat water: she sits level at the still water.
	FVesselRide Flat;
	for (int32 F = 0; F < 120; ++F) Flat.Update(1.0 / 60.0, F * 0.1, 0.0, 0.0, 14.0, 5.0, [](double, double) { return 0.0; });
	TestTrue(TEXT("Level on flat water"), FMath::Abs(Flat.Heave()) < 1e-9 && FMath::Abs(Flat.PitchDown()) < 1e-9 && FMath::Abs(Flat.RollUp()) < 1e-9);

	// The slopes' signs: the sea higher ahead puts her bow up (pitch negative), higher to starboard lifts her starboard side.
	FVesselRide Slope;
	Slope.Update(0.0, 0.0, 0.0, 0.0, 10.0, 4.0, [](double X, double Y) { return 0.05 * X + 0.02 * Y; });
	TestTrue(TEXT("Sea rising ahead: bow up"), Slope.PitchDown() < 0.0);
	TestTrue(TEXT("Sea rising to starboard (east, heading north): starboard up"), Slope.RollUp() > 0.0);
	return true;
}

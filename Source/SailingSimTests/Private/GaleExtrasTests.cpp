// Ocean gale extras (docs/gale-spray/): the smoking sea's onset and band, the slam plume's height against the spray's own
// flight, driving spray and the deck's rings, green water in a gale, and the sails' harder flog (GaleSpray.h, SailCloth).

#include "Misc/AutomationTest.h"
#include "BoatModel.h"
#include "GaleSpray.h"
#include "SailCloth.h"
#include "SailingSim.h"
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags GaleExtrasFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** A drop's top as UpdateSpray flies it: gravity, and drag toward still air at DropDrag, stepped at 60 Hz. */
	float FlownTop(float V0)
	{
		float Z = 0.f, V = V0, Top = 0.f;
		const float Dt = 1.f / 600.f;
		for (int32 I = 0; I < 20000 && (V > 0.f || I == 0); ++I)
		{
			V += (-9.81f - SailingGaleSpray::DropDrag * V) * Dt;
			Z += V * Dt;
			Top = FMath::Max(Top, Z);
		}
		return Top;
	}
}

/** Nothing on the lake or below 29 kn; the Ocean gale card's 35 kn smokes; it only grows with the wind. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaleExtrasSmokeTest, "SailingSim.Visual.GaleExtras.Smoke", GaleExtrasFlags)
bool FGaleExtrasSmokeTest::RunTest(const FString&)
{
	using namespace SailingGaleSpray;
	for (const double Kn : { 0.0, 10.0, 20.0, 28.0, 29.0 }) TestEqual(FString::Printf(TEXT("%.0f kn at sea: no smoke"), Kn), SmokeFor(Kn, true), 0.f);
	for (const double Kn : { 30.0, 35.0, 45.0, 70.0 }) TestEqual(FString::Printf(TEXT("%.0f kn on the lake: no smoke"), Kn), SmokeFor(Kn, false), 0.f);
	const float Card = SmokeFor(35.0, true);
	TestTrue(FString::Printf(TEXT("The Ocean gale card's 35 kn smokes well (%.2f)"), Card), Card > 0.6f && Card < 0.9f);
	TestEqual(TEXT("Force 9 smokes fully"), SmokeFor(42.0, true), 1.f);
	float Last = -1.f;
	bool bMonotone = true;
	for (double Kn = 20.0; Kn <= 60.0; Kn += 0.25) { const float S = SmokeFor(Kn, true); bMonotone &= S >= Last; Last = S; }
	TestTrue(TEXT("It only grows with the wind"), bMonotone);
	TestEqual(TEXT("NaN wind: none"), SmokeFor(std::numeric_limits<double>::quiet_NaN(), true), 0.f);

	// The band: area-uniform between its edges, far streamers bigger, never smaller.
	TestTrue(TEXT("Band starts at its near edge"), FMath::IsNearlyEqual(SmokeRadius(0.f), SmokeNearM, 1e-3f));
	TestTrue(TEXT("High's band starts at its own near edge"), FMath::IsNearlyEqual(SmokeRadius(0.f, SmokeNearMHigh), SmokeNearMHigh, 1e-3f)
		&& FMath::IsNearlyEqual(SmokeRadius(1.f, SmokeNearMHigh), SmokeFarM, 1e-2f));
	TestTrue(TEXT("Band ends at its far edge"), FMath::IsNearlyEqual(SmokeRadius(1.f), SmokeFarM, 1e-2f));
	const float Median = SmokeRadius(0.5f);
	TestTrue(FString::Printf(TEXT("Half the tries past %.0f m (area-uniform)"), Median), FMath::IsNearlyEqual(Median, FMath::Sqrt(0.5f * (SmokeNearM * SmokeNearM + SmokeFarM * SmokeFarM)), 0.5f));
	float LastSize = 0.f;
	bool bGrows = true;
	for (float R = SmokeNearM; R <= SmokeFarM; R += 10.f) { const float S = StreamerFor(R, 0.5f, 0.5f, 0.5f, 0.5f).Size; bGrows &= S >= LastSize; LastSize = S; }
	TestTrue(TEXT("Streamers grow with distance"), bGrows);
	const FStreamer Near = StreamerFor(SmokeNearM, 0.f, 0.f, 0.f, 0.f), Far = StreamerFor(SmokeFarM, 1.f, 1.f, 1.f, 1.f);
	TestTrue(TEXT("Streamers: carried slower than the wind, low lift, a few seconds"),
		Near.Carry > 0.5f && Far.Carry < 1.f && Far.Lift < 1.f && Near.Life >= 2.f && Far.Life <= 5.f);
	TestTrue(FString::Printf(TEXT("Far streamers at most about 10 m across (%.1f)"), Far.Size), Far.Size <= 10.5f);
	// Drawn as streaks along the wind, never round puffs, and seen: in fast, held, gone at the end of its life.
	bool bStreak = true;
	float PeakAlpha = 0.f;
	for (float L = 0.f; L <= 1.f; L += 0.05f)
	{
		const FSmokeQuad Q = SmokeQuadFor(2.f, L);
		bStreak &= Q.Length >= 4.f * Q.Width;
		PeakAlpha = FMath::Max(PeakAlpha, Q.Alpha);
	}
	TestTrue(TEXT("Streamer quads at least four times as long as wide"), bStreak);
	TestTrue(TEXT("Streamer peak opacity is kSmokeAlpha"), FMath::IsNearlyEqual(PeakAlpha, kSmokeAlpha, 1e-3f));
	TestTrue(TEXT("Streamer held at full opacity through mid-life"), FMath::IsNearlyEqual(SmokeQuadFor(2.f, 0.3f).Alpha, kSmokeAlpha, 1e-4f)
		&& FMath::IsNearlyEqual(SmokeQuadFor(2.f, 0.5f).Alpha, kSmokeAlpha, 1e-4f));
	TestTrue(TEXT("Streamers lighter where the smoke starts"), FMath::IsNearlyEqual(SmokeQuadFor(2.f, 0.3f, 0.f).Alpha, 0.5f * kSmokeAlpha, 1e-4f));
	TestTrue(TEXT("Streamer rides just over the sea, rising a little, never under it"),
		FMath::IsNearlyEqual(SmokeRootAbove(0.4f, 0.f), kSmokeHoverM, 1e-5f) && SmokeRootAbove(0.4f, 1.f) > kSmokeHoverM
		&& FMath::IsNearlyEqual(SmokeRootAbove(0.6f, 10.f), kSmokeHoverM + kSmokeRiseMaxM, 1e-5f) && SmokeRootAbove(-1.f, 3.f) >= kSmokeHoverM);
	TestTrue(TEXT("Streamers tried in the view and a margin"), FMath::IsNearlyEqual(SmokeConeHalfDeg(70.f), 60.f, 1e-4f)
		&& SmokeConeHalfDeg(400.f) <= 180.f && SmokeConeHalfDeg(0.f) > 30.f);
	TestTrue(TEXT("Streamers fade out near the lens"), SmokeNearFade(4.f) < 1e-4f && SmokeNearFade(10.f) > 0.f && SmokeNearFade(10.f) < 1.f
		&& FMath::IsNearlyEqual(SmokeNearFade(20.f), 1.f, 1e-5f));
	TestTrue(TEXT("Streamer starts and ends unseen"), SmokeQuadFor(2.f, 0.f).Alpha < 1e-4f && SmokeQuadFor(2.f, 1.f).Alpha < 1e-4f);
	// The near spindrift starts with the smoke.
	TestEqual(TEXT("Spindrift untouched without smoke"), NearSpindrift(0.3f, 0.f), 0.3f);
	TestTrue(TEXT("Spindrift from the smoke at 32 kn"), NearSpindrift(0.f, SmokeFor(32.0, true)) > 0.f);
	return true;
}

/** The plume clears the boat, as the spray actually flies, and only in a gale and a hard hit. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaleExtrasPlumeTest, "SailingSim.Visual.GaleExtras.Plume", GaleExtrasFlags)
bool FGaleExtrasPlumeTest::RunTest(const FString&)
{
	using namespace SailingGaleSpray;
	// DropTop is the closed form of the flight UpdateSpray integrates.
	for (const float V0 : { 2.f, 5.f, 8.f, 12.f })
	{
		const float A = DropTop(V0), B = FlownTop(V0);
		TestTrue(FString::Printf(TEXT("Top at %.0f m/s: %.2f m closed form, %.2f m flown"), V0, A, B), FMath::Abs(A - B) < 0.02f + 0.01f * B);
	}
	for (const float H : { 1.f, 2.f, 4.f, 5.f }) TestTrue(FString::Printf(TEXT("Launch for %.0f m reaches it"), H), FMath::Abs(DropTop(LaunchFor(H)) - H) < 0.01f);

	TestEqual(TEXT("No smoke: no plume"), PlumeFor(3.f, 0.f, 1.f).Strength, 0.f);
	TestEqual(TEXT("A light hit: no plume"), PlumeFor(1.3f, 1.f, 1.f).Strength, 0.f);
	const FSlamPlume Hard = PlumeFor(2.6f, 1.f, 1.f), Light = PlumeFor(1.6f, 1.f, 1.f);
	TestTrue(FString::Printf(TEXT("A hard hit in a full gale: 4 m (%.2f)"), Hard.TopM), FMath::IsNearlyEqual(Hard.TopM, 4.f, 1e-3f));
	TestTrue(FString::Printf(TEXT("A J/22's plume clears her cabin top (1.3 m): %.1f m"), Light.TopM), Light.TopM > 2.f);
	TestTrue(TEXT("Harder hits throw higher and more"), Hard.TopM > Light.TopM && Hard.Drops > Light.Drops && Hard.Mists >= Light.Mists);
	TestTrue(FString::Printf(TEXT("Launch speed reaches the plume's top (%.1f m/s)"), Hard.UpMs), FMath::Abs(DropTop(Hard.UpMs) - Hard.TopM) < 0.02f);
	const FSlamPlume Big = PlumeFor(5.f, 1.f, 1.5f), Small = PlumeFor(5.f, 1.f, 0.5f);
	TestTrue(FString::Printf(TEXT("Held under 5 m x sqrt(size) (%.2f)"), Big.TopM), Big.TopM <= 5.f * FMath::Sqrt(1.5f) + 1e-3f);
	TestTrue(TEXT("A dinghy's plume is lower"), Small.TopM < Hard.TopM);
	TestTrue(TEXT("The mist hangs 4 to 7 s"), Hard.MistLifeLo >= 4.f && Hard.MistLifeHi <= 7.f);
	TestTrue(TEXT("Counts stay within the bow crash's frame cap (80 drops)"), Big.Drops + Big.Sheets <= 80);
	return true;
}

/** Driving spray, the deck's rings, green water and the flog's numbers. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaleExtrasBoatTest, "SailingSim.Visual.GaleExtras.Boat", GaleExtrasFlags)
bool FGaleExtrasBoatTest::RunTest(const FString&)
{
	using namespace SailingGaleSpray;
	TestEqual(TEXT("No driving spray without smoke"), DrivingRate(0.f), 0.f);
	TestTrue(TEXT("Driving spray in a gale"), DrivingRate(1.f) > 100.f);
	TestEqual(TEXT("No hits: no rings"), DeckRainFor(0.f), 0.f);
	TestTrue(TEXT("Rings grow with the hits, never past rain's full value"), DeckRainFor(10.f) < DeckRainFor(40.f) && DeckRainFor(1e6f) <= 1.f);
	const FGreenStorm None = GreenFor(0.f), Full = GreenFor(1.f);
	TestTrue(TEXT("No gale: green water as it was"), None.Count == 1.f && None.Size == 1.f && None.Drain == 1.f);
	TestTrue(TEXT("Full gale: more, bigger, longer"), Full.Count > 2.f && Full.Size > 1.2f && Full.Drain > 1.5f);

	// The flog: as before up to 24 kn, and without the gale at any wind; harder and faster past it at sea, bounded.
	for (const float Kn : { 2.f, 10.f, 15.f, 24.f, 40.f })
	{
		const FFlog Old = FlogFor(Kn, false);
		TestTrue(FString::Printf(TEXT("%.0f kn off the sea: the old flog"), Kn), FMath::IsNearlyEqual(Old.Amp, FMath::Clamp(Kn / 15.f, 0.2f, 1.6f)) && Old.Hz == 4.f);
	}
	for (const float Kn : { 2.f, 10.f, 24.f })
	{
		const FFlog G = FlogFor(Kn, true), Old = FlogFor(Kn, false);
		TestTrue(FString::Printf(TEXT("%.0f kn at sea: the old flog"), Kn), G.Amp == Old.Amp && G.Hz == Old.Hz);
	}
	const FFlog G40 = FlogFor(40.f, true), G60 = FlogFor(60.f, true);
	// Harder, at the same 4 Hz beat: a faster beat moved the cloth less (the flog is a push per substep; GaleSpray.h).
	TestTrue(FString::Printf(TEXT("40 kn at sea: harder (%.2f), same beat (%.1f Hz)"), G40.Amp, G40.Hz), G40.Amp > 1.6f && G40.Hz == 4.f);
	TestTrue(TEXT("Bounded: 2.4 at 4 Hz"), G60.Amp <= 2.4f && G60.Hz == 4.f);
	return true;
}

/**
 * The flog in the cloth: a luffing jib at 18 kn flogs as before with the gale flog on (its phase carried, not taken from
 * the clock), and at 40 kn it snaps harder and faster but stays a sail: folds not much sharper than the old flog's and no
 * vertex running away from its target.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaleExtrasClothTest, "SailingSim.Visual.GaleExtras.Cloth", GaleExtrasFlags)
bool FGaleExtrasClothTest::RunTest(const FString&)
{
	using namespace Sailing;
	const FBoatConfig C = FBoatConfig::J22();
	auto Run = [&](float Knots, bool bGale, double& OutMotion, double& OutFold, double& OutFar, TArray<FVector>* OutPos)
	{
		FSailCloth Cloth;
		Cloth.Init(C.Jib, ESailKind::Jib);
		FSailStripState Strips[kMaxSailStrips];
		for (int32 I = 0; I < C.Jib.NumStrips; ++I)
		{
			Strips[I].Camber = 0.08;
			Strips[I].AngleFromCenterline = 20.0 * kDegToRad;
			Strips[I].Flow = ESailFlow::Luffing;
		}
		FSailClothDrive Drive;
		Drive.ApparentWindKnots = Knots;
		Drive.bGaleFlog = bGale;
		OutMotion = OutFold = OutFar = 0.0;
		TArray<FVector> Prev, N, Target;
		for (int32 K = 0; K < 300; ++K)
		{
			Drive.Time = K / 60.f;
			Cloth.Step(Strips, 1, Drive);
			const TArray<FVector>& P = Cloth.Positions();
			if (K >= 60)
			{
				for (int32 I = 0; I < P.Num(); ++I) OutMotion += (P[I] - Prev[I]).Size();
				Cloth.ComputeNormals(N);
				for (int32 R = 1; R + 1 < FSailCloth::Rows; ++R)
				{
					for (int32 Col = 1; Col + 1 < FSailCloth::Cols; ++Col)
					{
						const FVector& A = N[R * FSailCloth::Cols + Col];
						const FVector& B = N[R * FSailCloth::Cols + Col + 1];
						OutFold = FMath::Max(OutFold, double(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(A, B), -1.0, 1.0)))));
					}
				}
				Cloth.ComputeTarget(Strips, 1, Target);
				for (int32 I = 0; I < P.Num(); ++I) OutFar = FMath::Max(OutFar, (P[I] - Target[I]).Size());
			}
			Prev = P;
		}
		if (OutPos) *OutPos = Cloth.Positions();
	};
	double M0, F0, D0, M1, F1, D1;
	TArray<FVector> P0, P1;
	Run(18.f, false, M0, F0, D0, &P0);
	Run(18.f, true, M1, F1, D1, &P1);
	double Worst = 0.0;
	for (int32 I = 0; I < P0.Num(); ++I) Worst = FMath::Max(Worst, (P0[I] - P1[I]).Size());
	TestTrue(FString::Printf(TEXT("18 kn: the gale flog is the old flog (%.3f cm apart)"), Worst), Worst < 0.5);
	double MOld, FOld, DOld, MNew, FNew, DNew;
	Run(40.f, false, MOld, FOld, DOld, nullptr);
	Run(40.f, true, MNew, FNew, DNew, nullptr);
	AddInfo(FString::Printf(TEXT("40 kn: motion %.0f -> %.0f cm, sharpest fold %.1f -> %.1f deg, farthest from target %.1f -> %.1f cm"), MOld, MNew, FOld, FNew, DOld, DNew));
	TestTrue(TEXT("40 kn at sea: it moves more"), MNew > MOld * 1.1);
	TestTrue(FString::Printf(TEXT("40 kn at sea: folds no sharper than the old flog's by much (%.1f vs %.1f deg)"), FNew, FOld), FNew < FMath::Max(FOld * 1.5 + 5.0, 45.0) && FNew < 120.0);
	TestTrue(FString::Printf(TEXT("40 kn at sea: never more than a metre off its shape (%.1f cm)"), DNew), DNew < 100.0 && FMath::IsFinite(DNew));
	return true;
}

/** The spray quads' rotation bases (SquareTo, BasisQuat) are unit and square in every case UpdateSpray meets, so FQuat(FMatrix)'s
 *  unit-axis ensure never fires (Development) and no quad comes out skewed (Shipping). Dec 11: a streamer seen end-on with
 *  its normal set to straight up fired it in the PC's Gulf hurricane soak; that case is here, with the old basis shown short. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGaleExtrasSprayBasisTest, "SailingSim.Visual.GaleExtras.SprayBasis", GaleExtrasFlags)
bool FGaleExtrasSprayBasisTest::RunTest(const FString&)
{
	using namespace SailingGaleSpray;
	// What Quat.h checks (|axis|^2 within UE_KINDA_SMALL_NUMBER of 1), plus squareness, which it doesn't.
	auto Orthonormal = [](const FVector& X, const FVector& Y, const FVector& Z)
	{
		const double Tol = 1e-6;
		return FMath::Abs(1.0 - X.SizeSquared()) < Tol && FMath::Abs(1.0 - Y.SizeSquared()) < Tol && FMath::Abs(1.0 - Z.SizeSquared()) < Tol
			&& FMath::Abs(FVector::DotProduct(X, Y)) < Tol && FMath::Abs(FVector::DotProduct(Y, Z)) < Tol && FMath::Abs(FVector::DotProduct(Z, X)) < Tol
			&& FVector::DotProduct(FVector::CrossProduct(X, Y), Z) > 0.0;   // right-handed, as the old bases were
	};
	auto Check = [&](const FString& What, const FVector& X, const FVector& Z)
	{
		const FVector Y = FVector::CrossProduct(Z, X);
		TestTrue(What + TEXT(": basis unit and square"), Orthonormal(X, Y, Z));
		const FQuat Q = BasisQuat(X, Z);
		TestTrue(What + TEXT(": quat unit"), Q.IsNormalized());
		TestTrue(What + TEXT(": quat turns X onto the streak"), Q.RotateVector(FVector::ForwardVector).Equals(X, 1e-4));
		TestTrue(What + TEXT(": quat turns Z onto the facing"), Q.RotateVector(FVector::UpVector).Equals(Z, 1e-4));
	};

	// The Dec 11 case: a streak tilted 20 degrees up the wave, the camera straight along it (5000 cm back).
	const FVector Along = FVector(FMath::Cos(FMath::DegreesToRadians(20.0)), 0.0, FMath::Sin(FMath::DegreesToRadians(20.0)));
	const FVector ToCam = -5000.0 * Along;
	{
		// The old code: Facing under 1 cm^2, so SN = Up, SY = Up x Along, |SY|^2 = cos^2(20) = 0.88: Quat.h's ensure.
		const FVector OldSY = FVector::CrossProduct(FVector::UpVector, Along);
		TestTrue(TEXT("The old end-on basis was short (why the ensure fired)"), FMath::Abs(1.0 - OldSY.SizeSquared()) > UE_KINDA_SMALL_NUMBER);
		const FVector SN = SquareTo(Along, ToCam, FVector::UpVector, 1.0);
		Check(TEXT("End-on tilted streamer"), Along, SN);
		TestTrue(TEXT("End-on streamer lies as flat as its tilt lets it"), SN.Z > 0.9);
	}
	// Straight up its line (a vertical streak seen end-on): Up has nothing square left, any axis stands in.
	Check(TEXT("Vertical streamer end-on"), FVector::UpVector, SquareTo(FVector::UpVector, 3000.0 * FVector::UpVector, FVector::UpVector, 1.0));
	// Camera exactly on the root: ToCam zero.
	Check(TEXT("Camera on the root"), Along, SquareTo(Along, FVector::ZeroVector, FVector::UpVector, 1.0));
	// Drops seen straight down, still: Cross(N, Up) is zero, Forward stands in.
	{
		const FVector N = FVector::UpVector;
		Check(TEXT("Still drop seen from above"), SquareTo(N, FVector::CrossProduct(N, FVector::UpVector), FVector::ForwardVector), N);
		const FVector N2 = FVector(1e-5, 0.0, 1.0).GetSafeNormal();
		Check(TEXT("Still drop seen almost from above"), SquareTo(N2, FVector::CrossProduct(N2, FVector::UpVector), FVector::ForwardVector), N2);
	}
	// A NaN in: no rotation, no ensure.
	TestTrue(TEXT("NaN streak: no rotation"), BasisQuat(FVector(std::numeric_limits<double>::quiet_NaN(), 0.0, 0.0), FVector::UpVector).Equals(FQuat::Identity));

	// Many streaks and cameras, near-end-on ones among them (camera within a few cm of the streak's line, at hurricane ranges).
	FRandomStream R(1211);
	int32 Bad = 0;
	for (int32 I = 0; I < 20000; ++I)
	{
		const FVector A = R.GetUnitVector();
		const double Range = R.FRandRange(10.f, 25000.f);
		const FVector Off = R.GetUnitVector() * R.FRandRange(0.f, I % 2 ? 3.f : 2000.f);
		const FVector Cam = (R.FRand() < 0.5f ? -Range : Range) * A + Off;
		const FVector SN = SquareTo(A, Cam, FVector::UpVector, 1.0);
		const FVector SY = FVector::CrossProduct(SN, A);
		if (!Orthonormal(A, SY, SN) || !BasisQuat(A, SN).IsNormalized()) ++Bad;
		// Drops: N to the camera, X across the view from a random (sometimes still) velocity.
		const FVector N = Cam.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
		const FVector V = I % 3 ? R.GetUnitVector() * R.FRandRange(0.f, 30.f) : FVector::ZeroVector;
		const FVector Across = V - FVector::DotProduct(V, N) * N;
		const FVector X = SquareTo(N, Across.Size() < 1e-3 ? FVector::CrossProduct(N, FVector::UpVector) : Across, FVector::ForwardVector);
		if (!Orthonormal(X, FVector::CrossProduct(N, X), N)) ++Bad;
	}
	TestEqual(TEXT("Random streamers and drops: every basis unit and square"), Bad, 0);
	return true;
}

#endif

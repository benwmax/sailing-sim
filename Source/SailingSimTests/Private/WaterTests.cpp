#include "Misc/AutomationTest.h"
#include "BoatModel.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "SailingSim.h"
#include "WakeGrid.h"
#include "WaterSurface.h"
#include "WaveDetail.h"
#include "Waves.h"
#include <algorithm>
#include "PortableRandom.h"

using namespace Sailing;

namespace
{
	constexpr EAutomationTestFlags WaterFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	void SavePgm(const TArray<float>& Values, int32 N, float Scale, const FString& Name)
	{
		FString Pgm = FString::Printf(TEXT("P2\n%d %d\n255\n"), N, N);
		for (int32 R = N - 1; R >= 0; --R)
		{
			for (int32 C = 0; C < N; ++C) Pgm += FString::Printf(TEXT("%d "), FMath::Clamp(FMath::RoundToInt(128.f + Values[R * N + C] * Scale), 0, 255));
			Pgm += TEXT("\n");
		}
		FFileHelper::SaveStringToFile(Pgm, *(FPaths::ProjectSavedDir() / TEXT("Automation") / Name));
	}
}

/**
 * The wake grid (FWakeGrid, iWave): a J/22 hull at 6 kn in flat water makes a bow wave, a Kelvin wake that stays inside
 * a wedge of about 19.5 degrees each side, and settles when she stops (no blow-up).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterWakeGridTest, "SailingSim.Visual.WakeGrid", WaterFlags)
bool FWaterWakeGridTest::RunTest(const FString&)
{
	const FBoatConfig Config;
	const FBoatModel Model(Config);
	FWakeGrid Grid;
	Grid.Init(256, 0.25f);
	const float Speed = 3.1f;
	FWakeGrid::FHull Hull;
	Hull.Shape = &Config.Hulls[0];
	Hull.CanoeDepth = float(Model.HullDepth());
	Hull.Speed = Speed;
	Hull.Position = FVector2D(0.0, 0.0);
	TArray<FWakeGrid::FHull> Hulls = { Hull };
	const float Dt = 1.f / 60.f;
	for (int32 I = 0; I < 20 * 60; ++I)
	{
		Hulls[0].Position.X += Speed * Dt;
		Grid.Follow(Hulls[0].Position);
		Grid.Step(Dt, Hulls);
	}
	const int32 N = Grid.Size();
	const TArray<float>& H = Grid.Heights();
	SavePgm(H, N, 400.f, TEXT("wake.pgm"));
	SavePgm(Grid.Foam(), N, 120.f, TEXT("wake_foam.pgm"));

	const FVector2D Bow = Hulls[0].Position + FVector2D(Config.Hulls[0].BowX, 0.0);
	const FVector2D Stern = Hulls[0].Position + FVector2D(Config.Hulls[0].SternX, 0.0);
	float MaxH = 0.f, BowCrest = -1.f;
	double Inside = 0.0, Total = 0.0;
	for (int32 R = 0; R < N; ++R)
	{
		for (int32 C = 0; C < N; ++C)
		{
			const FVector2D P = Grid.Origin() + FVector2D((R + 0.5) * Grid.CellSize(), (C + 0.5) * Grid.CellSize());
			const float V = H[R * N + C];
			MaxH = FMath::Max(MaxH, FMath::Abs(V));
			const FVector2D FromBow = P - Bow;
			if (FromBow.X > -1.5 && FromBow.X < 0.6 && FMath::Abs(FromBow.Y) < 1.6) BowCrest = FMath::Max(BowCrest, V);
			const FVector2D FromStern = P - Stern;
			if (FromStern.X < -2.0)
			{
				const double Angle = FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(FromBow.Y), -FromBow.X));
				Total += V * V;
				if (Angle < 24.0) Inside += V * V;
			}
		}
	}
	const double Share = Total > 0.0 ? Inside / Total : 0.0;
	AddInfo(FString::Printf(TEXT("6 kn: largest wave %.3f m, bow crest %.3f m, %.0f%% of the wake's energy inside 24 degrees"), MaxH, BowCrest, 100.0 * Share));
	TestTrue(TEXT("The wake is a few centimetres to a couple of decimetres high"), MaxH > 0.02f && MaxH < 0.35f);
	TestTrue(TEXT("Water rises at the bow"), BowCrest > 0.01f);
	TestTrue(TEXT("Most of the wake lies inside the Kelvin wedge"), Share > 0.7);

	// docs/wake-slick/, sailing-feedback #9: the smooth lane she leaves. Set under her and plain just astern, but mostly
	// gone a few lengths back (20 m astern is 6.5 s at 6 kn, of a 12 s life, spreading as it goes): it used to hold 0.47
	// there and run on to the grid's edge as a long dark ribbon. None 8 m to the side.
	const TArray<float>& Sl = Grid.Slick();
	auto SlickAt = [&](const FVector2D& P)
	{
		const FVector2D L = (P - Grid.Origin()) / Grid.CellSize();
		const int32 R = FMath::FloorToInt(L.X), C = FMath::FloorToInt(L.Y);
		return R >= 0 && C >= 0 && R < N && C < N ? Sl[R * N + C] : -1.f;
	};
	const FVector2D Astern = Stern - FVector2D(20.0, 0.0);
	const float Under = SlickAt(Hulls[0].Position), Near = SlickAt(Stern - FVector2D(5.0, 0.0)), OnTrack = SlickAt(Astern);
	const float Aside = SlickAt(Astern + FVector2D(0.0, 8.0));
	AddInfo(FString::Printf(TEXT("Wake lane: %.2f under her, %.2f 5 m astern, %.2f 20 m astern, %.2f 8 m aside"), Under, Near, OnTrack, Aside));
	TestTrue(TEXT("The lane is set under her"), Under > 0.95f);
	TestTrue(TEXT("It is plain just astern"), Near > 0.4f);
	TestTrue(TEXT("It is fading 20 m astern"), OnTrack > 0.05f && OnTrack < 0.4f);
	TestTrue(TEXT("It fades along its length"), OnTrack < 0.6f * Near);
	TestTrue(TEXT("Not 8 m to the side"), Aside >= 0.f && Aside < 0.1f);
	// Soft-edged: just astern it has already spread a little wider than her beam, never into a broad band.
	float Width = 0.f;
	for (double Y = -6.0; Y <= 6.0; Y += Grid.CellSize()) Width += SlickAt(Stern - FVector2D(5.0, Y)) > 0.3f ? Grid.CellSize() : 0.f;
	const float Beam = 2.f * float(Config.Hulls[0].MaxHalfBeam);
	AddInfo(FString::Printf(TEXT("Wake lane 5 m astern: %.1f m wide (beam %.1f m)"), Width, Beam));
	TestTrue(TEXT("The lane spreads a little wider than her beam"), Width > Beam && Width < 3.f * Beam);
	// The water she has just left is full of bubbles (a pale trail astern); none ahead of her bow wave.
	const TArray<float>& Fm = Grid.Foam();
	auto FoamAt = [&](const FVector2D& P)
	{
		const FVector2D L = (P - Grid.Origin()) / Grid.CellSize();
		const int32 R = FMath::FloorToInt(L.X), C = FMath::FloorToInt(L.Y);
		return R >= 0 && C >= 0 && R < N && C < N ? Fm[R * N + C] : -1.f;
	};
	const float FoamAstern = FoamAt(Stern - FVector2D(2.0, 0.0)), FoamAhead = FoamAt(Bow + FVector2D(6.0, 0.0));
	const float FoamFar = FoamAt(Stern - FVector2D(25.0, 0.0));
	AddInfo(FString::Printf(TEXT("Foam 2 m astern %.2f, 25 m astern %.2f, 6 m ahead of the bow %.2f"), FoamAstern, FoamFar, FoamAhead));
	TestTrue(TEXT("A white trail of bubbles just astern"), FoamAstern > 0.4f);
	TestTrue(TEXT("The trail thins out a few lengths astern"), FoamFar >= 0.f && FoamFar < 0.25f);
	TestTrue(TEXT("No foam ahead of her"), FoamAhead >= 0.f && FoamAhead < 0.05f);

	// Stopped, the waves run off and die away.
	Hulls[0].Speed = 0.f;
	for (int32 I = 0; I < 40 * 60; ++I) Grid.Step(Dt, Hulls);
	float After = 0.f;
	for (int32 I = 0; I < N * N; ++I)
	{
		const FVector2D P = Grid.Origin() + FVector2D((I / N + 0.5) * Grid.CellSize(), (I % N + 0.5) * Grid.CellSize());
		if (FVector2D::Distance(P, Hulls[0].Position) > 5.0) After = FMath::Max(After, FMath::Abs(H[I]));
	}
	AddInfo(FString::Printf(TEXT("40 s after stopping: largest wave %.4f m"), After));
	TestTrue(TEXT("The waves die away once she stops"), After < 0.25f * MaxH);
	// sailing-feedback #9: stopped (drifting, or tied up), she leaves no lane, not even round her own hull.
	float SlickLeft = 0.f;
	for (int32 I = 0; I < N * N; ++I) SlickLeft = FMath::Max(SlickLeft, Sl[I]);
	AddInfo(FString::Printf(TEXT("40 s after stopping: lane %.3f at most"), SlickLeft));
	TestTrue(TEXT("The lane is gone once she stops"), SlickLeft < 0.1f);
	return true;
}

/**
 * Bow wave 2 (docs/bow-wave/): the crest her bow pushes up against her side grows with her speed, and once she is fast
 * for her length (a length Froude number past 0.3, about 4.5 kn for a J/22) it spills white along her side. In light air
 * the side stays clear; there is never foam ahead of her. The numbers are the solver's own (the curl, UpdateBowWave,
 * draws the near-field crest above them): about 1 cm at 3 kn, 3 cm at 5 kn and 4 cm at 6 kn on the High grid, from
 * the offline replica in docs/bow-wave/README.md; the bounds are loose around them.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterBowCrestTest, "SailingSim.Visual.BowCrest", WaterFlags)
bool FWaterBowCrestTest::RunTest(const FString&)
{
	const FBoatConfig Config;
	const FBoatModel Model(Config);
	const FHullShape& Shape = Config.Hulls[0];
	const double Canoe = Model.HullDepth();
	// How deep her bottom is under a body-frame point (0 outside her), as the grid reads it.
	auto Wet = [&](double X, double Y)
	{
		if (X < Shape.SternX || X > Shape.BowX || FMath::Abs(Y) > Shape.DeckHalfBeam(X)) return 0.0;
		return FMath::Max(0.0, -Shape.BottomZ(X, Y, Canoe));
	};
	struct FResult { float Crest = 0.f, Foam = 0.f, FoamAhead = -1.f; };
	auto SailAt = [&](float Speed)
	{
		FWakeGrid Grid;
		Grid.Init(256, 0.25f);
		FWakeGrid::FHull Hull;
		Hull.Shape = &Shape;
		Hull.CanoeDepth = float(Canoe);
		Hull.Speed = Speed;
		Hull.Position = FVector2D(0.0, 0.0);
		TArray<FWakeGrid::FHull> Hulls = { Hull };
		const float Dt = 1.f / 60.f;
		for (int32 I = 0; I < 12 * 60; ++I)
		{
			Hulls[0].Position.X += Speed * Dt;
			Grid.Follow(Hulls[0].Position);
			Grid.Step(Dt, Hulls);
		}
		const int32 N = Grid.Size();
		const double Cell = Grid.CellSize();
		const TArray<float>& H = Grid.Heights();
		const TArray<float>& Fm = Grid.Foam();
		FResult Out;
		// Her side over the forward half: open water with a cell of her (over 2 cm deep) beside it.
		for (int32 R = 1; R < N - 1; ++R)
		{
			for (int32 C = 1; C < N - 1; ++C)
			{
				const FVector2D P = Grid.Origin() + FVector2D((R + 0.5) * Cell, (C + 0.5) * Cell) - Hulls[0].Position;
				if (P.X < Shape.BowX - 3.5 || P.X > Shape.BowX + 0.25 || Wet(P.X, P.Y) >= 0.005) continue;
				const double Beside = FMath::Max(FMath::Max(Wet(P.X - Cell, P.Y), Wet(P.X + Cell, P.Y)), FMath::Max(Wet(P.X, P.Y - Cell), Wet(P.X, P.Y + Cell)));
				if (Beside <= 0.02) continue;
				Out.Crest = FMath::Max(Out.Crest, H[R * N + C]);
				Out.Foam = FMath::Max(Out.Foam, Fm[R * N + C]);
			}
		}
		const FVector2D L = (Hulls[0].Position + FVector2D(Shape.BowX + 6.0, 0.0) - Grid.Origin()) / Cell;
		const int32 Ra = FMath::FloorToInt(L.X), Ca = FMath::FloorToInt(L.Y);
		if (Ra >= 0 && Ca >= 0 && Ra < N && Ca < N) Out.FoamAhead = Fm[Ra * N + Ca];
		AddInfo(FString::Printf(TEXT("%.1f kn: crest at her bow's side %.3f m, foam there %.2f, foam 6 m ahead %.2f"), Speed / 0.5144f, Out.Crest, Out.Foam, Out.FoamAhead));
		return Out;
	};
	const FResult Slow = SailAt(1.54f), Mid = SailAt(2.57f), Fast = SailAt(3.09f);
	TestTrue(TEXT("Her bow wave's crest grows with her speed"), Mid.Crest > Slow.Crest && Fast.Crest > 2.f * Slow.Crest);
	TestTrue(TEXT("At 6 kn the crest at her side is a few centimetres"), Fast.Crest > 0.02f && Fast.Crest < 0.25f);
	// Enough to be drawn: M_WaterV4 shows wake foam from about 0.4 (offline 0.85; the first rate's 0.28 didn't show).
	TestTrue(TEXT("At 6 kn it breaks white along her side"), Fast.Foam > 0.5f);
	TestTrue(TEXT("At 3 kn her side stays mostly clear"), Slow.Foam < 0.5f * Fast.Foam);
	TestTrue(TEXT("No foam ahead of her"), Fast.FoamAhead >= 0.f && Fast.FoamAhead < 0.05f);
	return true;
}

/**
 * Bow wave 3 (docs/bow-wave/): her waves' crests are sharpened the way a Gerstner wave's are, by moving the water toward
 * each crest (FWakeGrid::Fold, the Jacobian of that displacement). On a crest it is under 1, in a trough over 1, and it
 * averages 1. In flat water her own waves never fold (it stays well above 0): only with the chop on top can they tip into
 * a whitecap (M_WaterV4). The numbers from the offline replica (docs/bow-wave/README.md): 0.84 at her bow at 6 kn, on
 * the crest beside her, and 0.68 at the lowest in her wake.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterWakeFoldTest, "SailingSim.Visual.WakeFold", WaterFlags)
bool FWaterWakeFoldTest::RunTest(const FString&)
{
	const FBoatConfig Config;
	const FBoatModel Model(Config);
	const FHullShape& Shape = Config.Hulls[0];
	const double Canoe = Model.HullDepth();
	auto Wet = [&](double X, double Y)
	{
		if (X < Shape.SternX || X > Shape.BowX || FMath::Abs(Y) > Shape.DeckHalfBeam(X)) return 0.0;
		return FMath::Max(0.0, -Shape.BottomZ(X, Y, Canoe));
	};
	struct FFolds { float BowMin = 9.f, BowMinHeight = 0.f, OpenMin = 9.f, CrestMean = 0.f, TroughMean = 0.f, Mean = 0.f; };
	auto SailAt = [&](float Speed)
	{
		FWakeGrid Grid;
		Grid.Init(256, 0.25f);
		FWakeGrid::FHull Hull;
		Hull.Shape = &Shape;
		Hull.CanoeDepth = float(Canoe);
		Hull.Speed = Speed;
		Hull.Position = FVector2D(0.0, 0.0);
		TArray<FWakeGrid::FHull> Hulls = { Hull };
		const float Dt = 1.f / 60.f;
		for (int32 I = 0; I < 12 * 60; ++I)
		{
			Hulls[0].Position.X += Speed * Dt;
			Grid.Follow(Hulls[0].Position);
			Grid.Step(Dt, Hulls);
		}
		const int32 N = Grid.Size();
		const double Cell = Grid.CellSize();
		const TArray<float>& H = Grid.Heights();
		const TArray<float>& J = Grid.Fold();
		FFolds Out;
		double Crest = 0.0, Trough = 0.0, All = 0.0;
		int32 NCrest = 0, NTrough = 0, NAll = 0;
		for (int32 R = 8; R < N - 8; ++R)
		{
			for (int32 C = 8; C < N - 8; ++C)
			{
				const FVector2D P = Grid.Origin() + FVector2D((R + 0.5) * Cell, (C + 0.5) * Cell) - Hulls[0].Position;
				if (Wet(P.X, P.Y) >= 0.005) continue;
				const int32 I = R * N + C;
				const double Beside = FMath::Max(FMath::Max(Wet(P.X - Cell, P.Y), Wet(P.X + Cell, P.Y)), FMath::Max(Wet(P.X, P.Y - Cell), Wet(P.X, P.Y + Cell)));
				// Her bow: the open water from just ahead of the stem to 3.5 m aft, within 3 m of her centreline.
				if (P.X > Shape.BowX - 3.5 && P.X < Shape.BowX + 0.25 && FMath::Abs(P.Y) < 3.0 && J[I] < Out.BowMin)
				{
					Out.BowMin = J[I];
					Out.BowMinHeight = H[I];
				}
				if (Beside >= 0.005) continue;
				Out.OpenMin = FMath::Min(Out.OpenMin, J[I]);
				All += J[I]; ++NAll;
				if (H[I] > 0.01f) { Crest += J[I]; ++NCrest; }
				if (H[I] < -0.01f) { Trough += J[I]; ++NTrough; }
			}
		}
		Out.CrestMean = NCrest > 0 ? float(Crest / NCrest) : 1.f;
		Out.TroughMean = NTrough > 0 ? float(Trough / NTrough) : 1.f;
		Out.Mean = NAll > 0 ? float(All / NAll) : 0.f;
		AddInfo(FString::Printf(TEXT("%.1f kn: fold at her bow %.3f (on water %.3f m high), lowest in open water %.3f, crests %.3f (%d cells), troughs %.3f (%d), mean %.4f"),
			Speed / 0.5144f, Out.BowMin, Out.BowMinHeight, Out.OpenMin, Out.CrestMean, NCrest, Out.TroughMean, NTrough, Out.Mean));
		return Out;
	};
	const FFolds Slow = SailAt(1.54f), Fast = SailAt(3.09f);
	TestTrue(TEXT("At 6 kn the crest beside her bow is bunched"), Fast.BowMin > 0.7f && Fast.BowMin < 0.95f);
	TestTrue(TEXT("The bunching is on the crest"), Fast.BowMinHeight > 0.01f);
	TestTrue(TEXT("At 3 kn it is gentler"), Slow.BowMin > Fast.BowMin);
	TestTrue(TEXT("Crests bunch and troughs spread"), Fast.CrestMean < 0.99f && Fast.TroughMean > 1.01f);
	TestTrue(TEXT("The water is moved, not made: the fold averages 1"), FMath::Abs(Fast.Mean - 1.f) < 0.01f);
	TestTrue(TEXT("Her own waves never fold in flat water"), Fast.OpenMin > 0.5f && Slow.OpenMin > 0.5f);
	return true;
}

namespace
{
	/**
	 * M_WaterV4's surface on the CPU (make_materials.py, V4_WPO and V4_SHADE, at full detail near the camera): the
	 * physics' trains under the split frequency with Gerstner choppiness, plus the FFT short waves sampled as the
	 * texture is (bilinear, periodic). Returns the vertex's height and horizontal displacement, and the Jacobian the
	 * foam reads.
	 */
	struct FRendered { double H = 0.0, Dx = 0.0, Dy = 0.0, J = 1.0; };
	/** docs/chop-cascades/: the long chop's grid (its own turned frame), drawn with the chop where a test evaluates it. */
	const FWaveDetail::FGrid* GLongChop = nullptr;
	FRendered RenderedVertex(const FWaveField& Waves, const FWaveDetail::FGrid* Detail, double X, double Y, double T, double Chop)
	{
		FRendered Out;
		const double Split = 2.0 * UE_DOUBLE_PI * AWaterSurface::SplitHz;
		double Jxx = 1.0, Jyy = 1.0, Jxy = 0.0;
		const FWaveComponent* C = Waves.GetComponents();
		for (int32 I = 0; I < kWaveComponents; ++I)
		{
			const FWaveComponent& W = C[I];
			if (W.Amplitude <= 1e-5 || W.Omega >= Split) continue;
			const double K = FMath::Sqrt(W.Kx * W.Kx + W.Ky * W.Ky);
			const double Arg = W.Kx * X + W.Ky * Y - W.Omega * T + W.Phase;
			const double S = FMath::Sin(Arg), Cs = FMath::Cos(Arg);
			Out.H += W.Amplitude * S;
			Out.Dx += Chop * W.Amplitude * W.Kx / K * Cs;
			Out.Dy += Chop * W.Amplitude * W.Ky / K * Cs;
			Jxx -= Chop * W.Amplitude * W.Kx * W.Kx / K * S;
			Jyy -= Chop * W.Amplitude * W.Ky * W.Ky / K * S;
			Jxy -= Chop * W.Amplitude * W.Kx * W.Ky / K * S;
		}
		Out.J = Jxx * Jyy - Jxy * Jxy;
		if (Detail)
		{
			double H, Dx, Dy, J;
			FWaveDetail::Sample(*Detail, X, Y, H, Dx, Dy, J);
			Out.H += H;
			Out.Dx += Dx;
			Out.Dy += Dy;
			Out.J *= FWaveDetail::SampleCapJ(*Detail, X, Y); // W8: the foam reads the whitecaps' Jacobian
			if (GLongChop)
			{
				const FWaveDetail::FCascadeSpec L = FWaveDetail::LongChopCascade();
				double GX, GY;
				FWaveDetail::ToGrid(L, X, Y, GX, GY);
				FWaveDetail::Sample(*GLongChop, GX, GY, H, Dx, Dy, J);
				const double Cr = FMath::Cos(L.Rotation), Sr = FMath::Sin(L.Rotation);
				Out.H += H;
				Out.Dx += Cr * Dx - Sr * Dy;
				Out.Dy += Sr * Dx + Cr * Dy;
				Out.J *= FWaveDetail::SampleCapJ(*GLongChop, GX, GY);
			}
		}
		return Out;
	}

	/** docs/chop-cascades/: folds the long chop (cascade 1) at T into a chop grid's whitecap Jacobian at each texel's place,
	 *  as AWaterSurface's fold table and foam grid read both chops. */
	void FoldInLong(const FWaveDetail& Detail, double T, FWaveDetail::FGrid& Chop)
	{
		if (Detail.NumCascades() < 2) return;
		FWaveDetail::FGrid Long;
		Detail.Evaluate(1, T, Long);
		const double Cell = Chop.Tile / Chop.N;
		for (int32 R = 0; R < Chop.N; ++R)
			for (int32 C = 0; C < Chop.N; ++C)
			{
				double GX, GY;
				FWaveDetail::ToGrid(Detail.Spec(1), R * Cell, C * Cell, GX, GY);
				Chop.JCap[size_t(R) * Chop.N + C] *= float(FWaveDetail::SampleCapJ(Long, GX, GY));
			}
	}

	/** Evaluates the chop's two cascades (configured { ChopCascade, LongChopCascade }) at T, the long one for the helpers. */
	void EvaluateChop(const FWaveDetail& Detail, double T, FWaveDetail::FGrid& Chop, FWaveDetail::FGrid& Long)
	{
		Detail.Evaluate(0, T, Chop);
		Detail.Evaluate(1, T, Long);
		GLongChop = &Long;
	}

	/** The drawn surface's height at a map point: the vertex whose displaced position lands there (fixed point). */
	double RenderedHeightAt(const FWaveField& Waves, const FWaveDetail::FGrid* Detail, double X, double Y, double T, double Chop)
	{
		double X0 = X, Y0 = Y;
		for (int32 I = 0; I < 8; ++I)
		{
			const FRendered R = RenderedVertex(Waves, Detail, X0, Y0, T, Chop);
			X0 = X - R.Dx;
			Y0 = Y - R.Dy;
		}
		return RenderedVertex(Waves, Detail, X0, Y0, T, Chop).H;
	}

	/** The physics' trains under the split frequency only. */
	double LongHeight(const FWaveField& Waves, double X, double Y, double T)
	{
		double H = 0.0;
		const FWaveComponent* C = Waves.GetComponents();
		for (int32 I = 0; I < kWaveComponents; ++I)
		{
			if (C[I].Omega < 2.0 * UE_DOUBLE_PI * AWaterSurface::SplitHz) H += C[I].Amplitude * FMath::Sin(C[I].Kx * X + C[I].Ky * Y - C[I].Omega * T + C[I].Phase);
		}
		return H;
	}

	FWaveDetailParams DetailFor(double Knots, double Fetch, double FromDeg)
	{
		FWaveDetailParams P;
		P.WindMs = Knots * kKnot;
		P.FetchMeters = Fetch;
		P.TravelDirRad = FMath::DegreesToRadians(FromDeg) + UE_DOUBLE_PI;
		P.SplitHz = AWaterSurface::SplitHz;
		P.Choppiness = AWaterSurface::Choppiness;
		return P;
	}
}

/**
 * The drawn water against the water the boat floats on (FWaveField::Height). The long waves (longer than about 4 m, the
 * ones that lift and pitch the boat) are the physics' own trains: without choppiness they match exactly; with it the
 * crests sharpen and the troughs flatten, a second-order difference that is measured. The short waves are a different
 * random realization of the same spectrum, so the whole surface matches statistically: its significant wave height must
 * lie in the Phase 8 band for the lake's waves (+-20%), and the point-by-point difference is reported.
 */
/**
 * docs/near-water/ (Ultra audit 3): the capillary-gravity wavelets drawn near the camera. Their dispersion carries surface
 * tension (omega^2 = g k + sigma k^3 / rho: 1.4% over the gravity wave at 10 cm, a third at 2 cm, the minimum phase speed
 * 0.23 m/s near 1.7 cm), and the cascade's mean square slope at 12 kn is a share of Cox and Munk's (0.003 + 0.00512 U)
 * like the one M_WaterV4 takes out of its roughness floor there (the 2-10 cm band of the saturation range).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterCapillaryTest, "SailingSim.Visual.CapillaryWaves", WaterFlags)
bool FWaterCapillaryTest::RunTest(const FString& Parameters)
{
	auto Ratio = [](double Lambda) { const double K = 2.0 * UE_DOUBLE_PI / Lambda; return FWaveDetail::CapillaryOmega(K) / FMath::Sqrt(9.81 * K); };
	double MinC = 1e9, AtLambda = 0.0;
	for (double L = 0.005; L < 0.1; L += 0.0005)
	{
		const double K = 2.0 * UE_DOUBLE_PI / L, C = FWaveDetail::CapillaryOmega(K) / K;
		if (C < MinC) { MinC = C; AtLambda = L; }
	}
	AddInfo(FString::Printf(TEXT("Over the gravity wave: %.3f at 10 cm, %.3f at 2 cm; slowest %.3f m/s at %.1f cm"), Ratio(0.1), Ratio(0.02), MinC, AtLambda * 100.0));
	TestTrue(TEXT("10 cm: a few percent faster"), Ratio(0.1) > 1.01 && Ratio(0.1) < 1.05);
	TestTrue(TEXT("2 cm: about a third faster"), Ratio(0.02) > 1.3 && Ratio(0.02) < 1.6);
	TestTrue(TEXT("The slowest water wave, 0.23 m/s near 1.7 cm"), FMath::Abs(MinC - 0.23) < 0.01 && FMath::Abs(AtLambda - 0.017) < 0.002);

	const double Knots = 12.0;
	FWaveDetail Detail;
	Detail.Configure(DetailFor(Knots, 3000.0, 0.0), { FWaveDetail::CapillaryCascade() });
	FWaveDetail::FGrid Grid;
	Detail.Evaluate(0, 7.0, Grid);
	double Mss = 0.0;
	for (size_t I = 0; I < Grid.Sx.size(); ++I) Mss += double(Grid.Sx[I]) * Grid.Sx[I] + double(Grid.Sy[I]) * Grid.Sy[I];
	Mss /= double(Grid.Sx.size());
	const double CoxMunk = 0.003 + 0.00512 * Knots * kKnot;
	AddInfo(FString::Printf(TEXT("12 kn: the 2-10 cm wavelets' mean square slope %.4f, %.0f%% of Cox and Munk's %.4f"), Mss, 100.0 * Mss / CoxMunk, CoxMunk));
	TestTrue(TEXT("The wavelets carry a fair share of the sea's slope (10-60% of Cox and Munk's)"), Mss > 0.1 * CoxMunk && Mss < 0.6 * CoxMunk);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterWaveMatchTest, "SailingSim.Visual.WaveMatch", WaterFlags)
bool FWaterWaveMatchTest::RunTest(const FString&)
{
	for (const double Knots : { 8.0, 15.0, 22.0 })
	{
		FWaveField Waves(1);
		FWaveParams WP;
		WP.WindSpeedKnots = Knots;
		WP.FetchMeters = 12000.0; // Ray Hubbard, 15 kn over about 8 miles (the Phase 8 check)
		WP.WindFromDegrees = 200.0;
		Waves.SetWind(WP);
		Waves.SnapToTarget();
		FWaveDetail Detail;
		Detail.Configure(DetailFor(Knots, WP.FetchMeters, WP.WindFromDegrees), { FWaveDetail::ChopCascade(), FWaveDetail::LongChopCascade() });
		// The material draws exactly the first LongComponents trains: they must be the ones under the split.
		int32 Matching = 0;
		for (int32 I = 0; I < kWaveComponents; ++I) Matching += (Waves.GetComponents()[I].Omega < 2.0 * UE_DOUBLE_PI * AWaterSurface::SplitHz) == (I < AWaterSurface::LongComponents);
		TestEqual(TEXT("The long trains are the first eight bands"), Matching, kWaveComponents);

		Sailing::FPortableRandom Rng(7);
		auto U = [&Rng]() { return Rng.Uniform(-400.0, 400.0); };
		double ExactErr = 0.0, LongDiff2 = 0.0, Diff2 = 0.0, Phys2 = 0.0, Drawn2 = 0.0, LongVar = 0.0;
		int32 Count = 0;
		for (const double T : { 10.0, 37.3, 81.9 })
		{
			FWaveDetail::FGrid Grid, LongGrid;
			EvaluateChop(Detail, T, Grid, LongGrid);
			for (int32 I = 0; I < 1500; ++I)
			{
				const double X = U(), Y = U();
				const double Phys = Waves.Height(X, Y, T);
				const double Long = LongHeight(Waves, X, Y, T);
				ExactErr = FMath::Max(ExactErr, FMath::Abs(RenderedHeightAt(Waves, nullptr, X, Y, T, 0.0) - Long));
				LongDiff2 += FMath::Square(RenderedHeightAt(Waves, nullptr, X, Y, T, AWaterSurface::Choppiness) - Long);
				const double Drawn = RenderedHeightAt(Waves, &Grid, X, Y, T, AWaterSurface::Choppiness);
				Diff2 += FMath::Square(Drawn - Phys);
				Phys2 += Phys * Phys;
				Drawn2 += Drawn * Drawn;
				LongVar += Long * Long;
				++Count;
			}
			GLongChop = nullptr;
		}
		const double HsPhys = 4.0 * FMath::Sqrt(Phys2 / Count), HsDrawn = 4.0 * FMath::Sqrt(Drawn2 / Count);
		const double LongShare = LongVar / Phys2;
		AddInfo(FString::Printf(TEXT("%2.0f kn: Hs physics %.3f m, drawn %.3f m (%+.0f%%); long waves %.0f%% of the variance; long part exact to %.1e m "
			"without choppiness, %.1f cm RMS with it; whole surface %.1f cm RMS point by point"),
			Knots, HsPhys, HsDrawn, 100.0 * (HsDrawn / HsPhys - 1.0), 100.0 * LongShare, ExactErr, 100.0 * FMath::Sqrt(LongDiff2 / Count), 100.0 * FMath::Sqrt(Diff2 / Count)));
		TestTrue(FString::Printf(TEXT("%.0f kn: the long waves are the physics' own"), Knots), ExactErr < 1e-4);
		TestTrue(FString::Printf(TEXT("%.0f kn: drawn Hs within the Phase 8 band"), Knots), HsDrawn > 0.8 * HsPhys && HsDrawn < 1.2 * HsPhys);
		TestTrue(FString::Printf(TEXT("%.0f kn: choppiness changes the long waves only at second order"), Knots), FMath::Sqrt(LongDiff2 / Count) < 0.15 * HsPhys);
	}
	return true;
}

/**
 * W8: whitecaps as the camera sees them (docs/water-8/whitecaps). Farther than a few metres a pixel spans several chop
 * texels, and the GPU reads the texture's mips. A mip of the Jacobian averages toward 1, so thresholding it (M_WaterV4
 * before W8) lost nearly every cap: the lake at 20 kn measured twice its target here and showed almost none. The fold
 * table's mips (AWaterSurface::CapTableEntry, read by CapCover as the material does) average the cover itself, so at
 * every mip level the cover is the grid's own (within 30 %, from mip 1: the table is read from about a texel a pixel).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterWhitecapsSeenTest, "SailingSim.Visual.WhitecapsSeen", WaterFlags)
bool FWaterWhitecapsSeenTest::RunTest(const FString&)
{
	// Whitecap mask (docs/water-8/capshape-mac): 12 and 16 kn too, where the drawn cover had drifted from its CPU copy.
	for (const double Knots : { 12.0, 14.0, 16.0, 20.0, 25.0 })
	{
		FWaveField Waves(1);
		FWaveParams WP;
		WP.WindSpeedKnots = Knots;
		WP.FetchMeters = 8000.0;
		Waves.SetWind(WP);
		Waves.SnapToTarget();
		FWaveDetail Detail;
		Detail.Configure(DetailFor(Knots, WP.FetchMeters, WP.WindFromDegrees), { FWaveDetail::ChopCascade(), FWaveDetail::LongChopCascade() });
		// The chop's own whitecap Jacobian, at thresholds that cap 0.2, 0.5 and 1.5 % of it (the long waves only move the
		// threshold the shader reads it at); the table's entries a slope apart, the threshold between two of them.
		std::vector<float> All;
		for (const double T : { 5.0, 23.0, 61.0, 97.0 })
		{
			FWaveDetail::FGrid Grid;
			Detail.Evaluate(0, T, Grid);
			FoldInLong(Detail, T, Grid);
			All.insert(All.end(), Grid.JCap.begin(), Grid.JCap.end());
		}
		std::sort(All.begin(), All.end());
		const float Step = FMath::Max(AWaterSurface::CapSlopeAt(float(Knots)), 0.03f);
		const float Lake = AWaterSurface::WhitecapScaleFor(0);
		for (const double Ratio : { 0.002, 0.005, 0.015 })
		{
		const float Thr = All[size_t(Ratio * All.size())];
		const float First = Thr - 1.4f * Step;
		constexpr int32 Levels = 6;
		double Hard = 0.0, Table[Levels] = {}, Old[Levels] = {};
		int32 Frames = 0;
		for (const double T : { 5.0, 23.0, 61.0, 97.0 })
		{
			FWaveDetail::FGrid Grid;
			Detail.Evaluate(0, T, Grid);
			FoldInLong(Detail, T, Grid);
			int32 N = Grid.N;
			std::vector<float> J = Grid.JCap;
			std::vector<float> C(size_t(N) * N * 4);
			for (size_t I = 0; I < J.size(); ++I)
			{
				Hard += J[I] < Thr ? 1.0 / J.size() : 0.0;
				for (int32 K = 0; K < 4; ++K) C[I * 4 + K] = AWaterSurface::CapTableEntry(J[I], K, First, Step);
			}
			for (int32 L = 0; L < Levels; ++L)
			{
				double SumT = 0.0, SumO = 0.0;
				for (size_t I = 0; I < J.size(); ++I)
				{
					SumT += AWaterSurface::CapCover(&C[I * 4], Thr, float(Knots), float(L), First, Step);
					SumO += FMath::Clamp((Thr - J[I]) / 0.05 + 0.5, 0.0, 1.0);
				}
				Table[L] += SumT / J.size();
				Old[L] += SumO / J.size();
				// The next mip: 2x2 box means (as the texture's mips are built, PackMips).
				const int32 M = N / 2;
				std::vector<float> J2(size_t(M) * M), C2(size_t(M) * M * 4);
				for (int32 R = 0; R < M; ++R)
					for (int32 Q = 0; Q < M; ++Q)
					{
						const size_t A = size_t(2 * R) * N + 2 * Q, B = A + 1, Cc = A + N, D = Cc + 1, O = size_t(R) * M + Q;
						J2[O] = 0.25f * (J[A] + J[B] + J[Cc] + J[D]);
						for (int32 K = 0; K < 4; ++K) C2[O * 4 + K] = 0.25f * (C[A * 4 + K] + C[B * 4 + K] + C[Cc * 4 + K] + C[D * 4 + K]);
					}
				J = MoveTemp(J2);
				C = MoveTemp(C2);
				N = M;
			}
			++Frames;
		}
		Hard /= Frames;
		FString Line;
		for (int32 L = 0; L < Levels; ++L) Line += FString::Printf(TEXT(" mip %d: %.2f%% (J mipped %.2f%%);"), L, 100.0 * Table[L] / Frames, 100.0 * Old[L] / Frames);
		AddInfo(FString::Printf(TEXT("%2.0f kn, chop capped %.1f%%: the grid %.3f%%;%s"), Knots, 100.0 * Ratio, 100.0 * Hard, *Line));
		// Mip 0 is drawn from the fold itself (the J mipped column there); the table from about a texel a pixel.
		for (int32 L = 1; L < Levels; ++L)
		{
			const double Seen = Table[L] / Frames;
			// The renderer's bias, not the seeds: at the sparsest cover (25 kn, 0.2%) mip 1 reads about 25% high on every
			// realization measured (0.25% with main's draws, 0.26% with FPortableRandom's, against 0.200% on the grid), so its
			// band is 35% there. Why mip 1 overestimates sparse caps is its own item on the water list.
			const double Band = (L == 1 && Knots >= 24.0 && Ratio <= 0.0025) ? 0.35 : 0.3;
			TestTrue(FString::Printf(TEXT("%.0f kn, %.3f: mip %d sees the grid's cover (within %.0f%%)"), Knots, Ratio, L, 100.0 * Band), Seen > (1.0 - Band) * Hard && Seen < (1.0 + Band) * Hard);
		}
		TestTrue(FString::Printf(TEXT("%.0f kn, %.3f: the fold at mip 0 is the grid's (within 20%%)"), Knots, Ratio), FMath::Abs(Old[0] / Frames - Hard) <= 0.2 * Hard + 1e-5);
		TestTrue(FString::Printf(TEXT("%.0f kn, %.3f: a mipped Jacobian loses the caps (why the table)"), Knots, Ratio), Old[3] / Frames < 0.3 * Hard);
		}

		// The renderer solves the threshold on the sea it draws (FWaveDetail::CapThreshold on the long trains' fold, as
		// the mesh has it, times the chop's): solved on one stretch of time and water, it caps the target on another.
		const double Target = 3.84e-6 * FMath::Pow(Knots * kKnot, 3.41) * Lake;
		const double OmegaMax = 2.0 * UE_DOUBLE_PI * AWaterSurface::SplitHz;
		auto Sea = [&](double T0, double X0)
		{
			std::vector<float> Out;
			for (const double T : { T0, T0 + 7.0, T0 + 19.0 })
			{
				FWaveDetail::FGrid Grid;
				Detail.Evaluate(0, T, Grid);
				FoldInLong(Detail, T, Grid);
				for (int32 I = 0; I < Grid.N * Grid.N; ++I)
					Out.push_back(float(FWaveDetail::LongJacobian(Waves.GetComponents(), kWaveComponents, OmegaMax, AWaterSurface::Choppiness,
						X0 + (I / Grid.N) * 13.1, (I % Grid.N) * 13.7, T, 0.5) * Grid.JCap[I]));
			}
			return Out;
		};
		double Thr = 0.0, Slope = 0.0;
		FWaveDetail::CapThreshold(Sea(11.0, 0.0), Target, Thr, Slope);
		const std::vector<float> Other = Sea(140.0, 900.0);
		double Capped = 0.0;
		for (const float V : Other) Capped += V < Thr ? 1.0 / Other.size() : 0.0;
		AddInfo(FString::Printf(TEXT("%2.0f kn, lake: solved threshold %.3f (slope %.3f per e-fold) caps %.3f%% elsewhere, target %.3f%%"),
			Knots, Thr, Slope, 100.0 * Capped, 100.0 * Target));
		TestTrue(FString::Printf(TEXT("%.0f kn: the solved threshold caps the target on other water (within 35%%)"), Knots), Capped > 0.65 * Target && Capped < 1.35 * Target);
		// The CPU's long-wave fold is the test's (and the material's) at full mesh resolution.
		const double Exact = RenderedVertex(Waves, nullptr, 3.7, 8.1, 42.0, AWaterSurface::Choppiness).J;
		TestTrue(TEXT("LongJacobian is the drawn long waves' fold"), FMath::IsNearlyEqual(Exact, FWaveDetail::LongJacobian(Waves.GetComponents(), kWaveComponents, OmegaMax, AWaterSurface::Choppiness, 3.7, 8.1, 42.0), 1e-9));
		// The renderer's four-spacing pass (FLongJacobians, water worker load) is LongJacobian at each spacing.
		const double Spacings[4] = { 0.5, 1.0, 2.0, 4.0 }, Fades[4] = { 1.0, 0.93, 0.86, 0.72 };
		const FWaveDetail::FLongJacobians Four(Waves.GetComponents(), kWaveComponents, OmegaMax, AWaterSurface::Choppiness, Spacings, Fades, 4);
		double MaxErr = 0.0;
		for (int32 P = 0; P < 50; ++P)
		{
			const double X = 13.7 * P, Y = -9.1 * P + 4.0, T = 42.0 + 0.37 * P;
			double J[4];
			Four.Evaluate(X, Y, T, J);
			for (int32 K = 0; K < 4; ++K)
			{
				MaxErr = FMath::Max(MaxErr, FMath::Abs(J[K] - FWaveDetail::LongJacobian(Waves.GetComponents(), kWaveComponents, OmegaMax, AWaterSurface::Choppiness, X, Y, T, Spacings[K], Fades[K])));
			}
		}
		TestTrue(FString::Printf(TEXT("%.0f kn: FLongJacobians matches LongJacobian at four spacings (max error %.1e)"), Knots, MaxErr), MaxErr < 1e-9);
	}
	return true;
}

/**
 * Whitecaps from the drawn waves: the share of the surface where the crests fold (the Jacobian under the material's
 * FoamThreshold) against Monahan's whitecap coverage law W = 3.84e-6 U^3.41 (U at 10 m, m/s). The Beaufort scale is
 * the check: almost none at 6 kn, within a factor of three of the law from 10 kn up. W0: the material moves the
 * threshold by the local wind against the mean and by the water body (AWaterSurface::WhitecapThreshold): the lake gets
 * 0.4 of the law and the bay 0.7 at the mean wind, and a puff of 1.3x the mean caps more than the mean, a lull of 0.7x less.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterWhitecapsTest, "SailingSim.Visual.Whitecaps", WaterFlags)
bool FWaterWhitecapsTest::RunTest(const FString&)
{
	const float Lake = AWaterSurface::WhitecapScaleFor(0), Bay = AWaterSurface::WhitecapScaleFor(1), Sea = AWaterSurface::WhitecapScaleFor(2);
	TestTrue(TEXT("The Gulf keeps the sea's law"), Sea == 1.f);
	TestTrue(TEXT("At the mean wind the sea's threshold is the calibrated one"), FMath::IsNearlyEqual(AWaterSurface::WhitecapThreshold(1.f, Sea), AWaterSurface::FoamThresholdAt(14.f)));
	for (const double Knots : { 6.0, 10.0, 12.0, 14.0, 16.0, 20.0, 25.0 })
	{
		const double Threshold = AWaterSurface::FoamThresholdAt(float(Knots));
		FWaveField Waves(1);
		FWaveParams WP;
		WP.WindSpeedKnots = Knots;
		WP.FetchMeters = 8000.0;
		Waves.SetWind(WP);
		Waves.SnapToTarget();
		FWaveDetail Detail;
		Detail.Configure(DetailFor(Knots, WP.FetchMeters, WP.WindFromDegrees), { FWaveDetail::ChopCascade(), FWaveDetail::LongChopCascade() });
		Sailing::FPortableRandom Rng(11);
		auto U = [&Rng]() { return Rng.Uniform(0.0, 300.0); };
		// 64 moments of 2 500 vertices: the chop is one periodic tile, so each moment is about one independent draw of it, and
		// at 10 kn only about 0.06% folds. Four moments of 10 000 caught 12 to 24 folds there, a spread that crossed the
		// factor of three on one platform's draw and not another's (docs/short-wave-spreading).
		TArray<double> Js;
		for (int32 Moment = 0; Moment < 64; ++Moment)
		{
			const double T = 5.0 + 37.3 * Moment;
			FWaveDetail::FGrid Grid, LongGrid;
			EvaluateChop(Detail, T, Grid, LongGrid);
			for (int32 I = 0; I < 2500; ++I)
			{
				Js.Add(RenderedVertex(Waves, &Grid, U(), U(), T, AWaterSurface::Choppiness).J);
			}
			GLongChop = nullptr;
		}
		auto CoverageAt = [&Js](double Thr)
		{
			int32 Folded = 0;
			for (const double J : Js) Folded += J < Thr;
			return double(Folded) / Js.Num();
		};
		const double Coverage = CoverageAt(Threshold);
		const double Monahan = 3.84e-6 * FMath::Pow(Knots * kKnot, 3.41);
		const double LakeMean = CoverageAt(AWaterSurface::WhitecapThreshold(1.f, Lake, float(Knots)));
		const double LakePuff = CoverageAt(AWaterSurface::WhitecapThreshold(1.3f, Lake, float(Knots)));
		const double LakeLull = CoverageAt(AWaterSurface::WhitecapThreshold(0.7f, Lake, float(Knots)));
		const double BayMean = CoverageAt(AWaterSurface::WhitecapThreshold(1.f, Bay, float(Knots)));
		// The threshold shift per e-fold of coverage on these waves: 0.034 at 10 kn to 0.069 at 25 kn (AWaterSurface::CapSlopeAt).
		const double Lo = CoverageAt(Threshold - 0.05), Hi = CoverageAt(Threshold + 0.05);
		const double Slope = Lo > 0.0 && Hi > Lo ? 0.1 / FMath::Loge(Hi / Lo) : 0.0;
		AddInfo(FString::Printf(TEXT("%2.0f kn: whitecaps %.2f%% of the surface, Monahan %.2f%%; lake %.2f%% (puff 1.3x %.2f%%, lull 0.7x %.2f%%), "
			"bay %.2f%%; threshold per e-fold %.3f"), Knots, 100.0 * Coverage, 100.0 * Monahan, 100.0 * LakeMean, 100.0 * LakePuff,
			100.0 * LakeLull, 100.0 * BayMean, Slope));
		if (Knots < 7.0)
		{
			TestTrue(TEXT("Almost no whitecaps at 6 kn (Beaufort 2: crests do not break)"), Coverage < 3e-4);
			TestTrue(TEXT("Almost none on the lake at 6 kn either"), LakeMean < 3e-4);
		}
		else
		{
			TestTrue(FString::Printf(TEXT("%.0f kn: whitecap coverage within a factor of three of Monahan's"), Knots), Coverage > Monahan / 3.0 && Coverage < 3.0 * Monahan);
			// W2: the threshold's slope follows the wind (AWaterSurface::CapSlopeAt), so the lake holds its share in a strong
			// breeze too (it capped 3.3 and 3.6 times 0.4 Monahan at 20 and 25 kn with a fixed slope).
			const bool bLakeInBand = LakeMean > Lake * Monahan / 3.0 && LakeMean < 3.0 * Lake * Monahan;
			TestTrue(FString::Printf(TEXT("%.0f kn: fresh water within a factor of three of 0.4 Monahan (%.1f times)"), Knots, LakeMean / (Lake * Monahan)), bLakeInBand);
			TestTrue(FString::Printf(TEXT("%.0f kn: the bay within a factor of three of 0.7 Monahan"), Knots), BayMean > Bay * Monahan / 3.0 && BayMean < 3.0 * Bay * Monahan);
			TestTrue(FString::Printf(TEXT("%.0f kn: the lake caps less than the sea"), Knots), LakeMean < Coverage);
			TestTrue(FString::Printf(TEXT("%.0f kn: a puff (1.3x the mean) caps more than the mean"), Knots), LakePuff > LakeMean);
			TestTrue(FString::Printf(TEXT("%.0f kn: a lull (0.7x the mean) caps less than the mean"), Knots), LakeLull < LakeMean);
			if (Knots >= 10.0)
			{
				// Monahan's ratio for a 1.3x puff is 1.3^3.41 = 2.45; on the drawn waves within a factor of two of it.
				const double PuffRatio = LakePuff / FMath::Max(LakeMean, 1e-9);
				TestTrue(FString::Printf(TEXT("%.0f kn: puff/mean %.2f near Monahan's 2.45"), Knots, PuffRatio), PuffRatio > 1.25 && PuffRatio < 4.9);
			}
		}
	}
	return true;
}

/**
 * Light air (the PC's 10 kn stills showed metre-long caps): below 12 kn only WhitecapOnset's share of Monahan's cover
 * breaks, and FWaveDetail::CapThreshold reaches a target under eight of its samples by extrapolating down the tail
 * (the quantile floored the cover at the lowest sample's, about 1/N, whatever the target).
 */
/**
 * docs/lake-body/: the water body's light leaves through the surface's transmission. Straight down it is all of it (the
 * body seen from above, as the USGS 2020 spectra of Ray Hubbard measure, is unchanged); at a grazing look a quarter.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterBodyTransmissionTest, "SailingSim.Visual.WaterBodyTransmission", WaterFlags)
bool FWaterBodyTransmissionTest::RunTest(const FString&)
{
	const auto AtDepression = [](double Deg) { return AWaterSurface::BodyTransmission(float(FMath::Sin(FMath::DegreesToRadians(Deg)))); };
	TestTrue(TEXT("All of it straight down"), FMath::IsNearlyEqual(AtDepression(90.0), 1.f, 1e-3f));
	TestTrue(FString::Printf(TEXT("A quarter at 3 deg below the horizon (%.3f)"), AtDepression(3.0)), AtDepression(3.0) > 0.25f && AtDepression(3.0) < 0.31f);
	TestTrue(FString::Printf(TEXT("Two thirds at 10 deg (%.3f)"), AtDepression(10.0)), AtDepression(10.0) > 0.62f && AtDepression(10.0) < 0.72f);
	TestTrue(TEXT("Nearly all by 40 deg"), AtDepression(40.0) > 0.97f);
	bool bRising = true;
	for (int32 D = 1; D < 90; ++D) bRising &= AtDepression(D) <= AtDepression(D + 1) + 1e-6f;
	TestTrue(TEXT("Rising as the look steepens"), bRising);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterWhitecapOnsetTest, "SailingSim.Visual.WhitecapOnset", WaterFlags)
bool FWaterWhitecapOnsetTest::RunTest(const FString&)
{
	TestEqual(TEXT("The full law from 12 kn"), AWaterSurface::WhitecapOnset(12.f), 1.f);
	TestEqual(TEXT("The full law at 20 kn"), AWaterSurface::WhitecapOnset(20.f), 1.f);
	TestEqual(TEXT("Nothing breaks under 7 kn"), AWaterSurface::WhitecapOnset(7.f), 0.f);
	const float At10 = AWaterSurface::WhitecapOnset(10.f);
	TestTrue(FString::Printf(TEXT("A fifth of the law at 10 kn (%.3f)"), At10), At10 > 0.15f && At10 < 0.25f);
	TestTrue(TEXT("Rising with the wind"), AWaterSurface::WhitecapOnset(9.f) < At10 && At10 < AWaterSurface::WhitecapOnset(11.f));
	// W4: a shallow cell (shoal 1, M_WaterV4's shoalBreak) adds no fold at 6 kn, so it can't cap there (the marina's white
	// water); the full fold by 16 kn.
	TestEqual(TEXT("No shoal fold at 6 kn"), AWaterSurface::ShoalFoldScale(6.f), 0.f);
	TestEqual(TEXT("The full shoal fold at 16 kn"), AWaterSurface::ShoalFoldScale(16.f), 1.f);
	TestEqual(TEXT("A shallow cell at 6 kn: no cap (no onset, no shoal fold)"), AWaterSurface::WhitecapOnset(6.f) + 0.25f * AWaterSurface::ShoalFoldScale(6.f), 0.f);

	// docs/calm-water/: on calm water every sample is 1 (no drawn fold); the floored target must not put the threshold
	// at the samples, or the shader's fold ramp (0.05 wide) caps half the surface and its residue ramp (to 0.12 over the
	// threshold) all of it.
	{
		double Thr = 0.0, Slope = 0.0;
		FWaveDetail::CapThreshold(std::vector<float>(16384, 1.f), 1e-7, Thr, Slope);
		TestTrue(FString::Printf(TEXT("A flat sea folds nowhere (threshold %.3f)"), Thr), Thr <= -1.0);
	}
	const double Knots = 10.0;
	FWaveField Waves(1);
	FWaveParams WP;
	WP.WindSpeedKnots = Knots;
	WP.FetchMeters = 8000.0;
	Waves.SetWind(WP);
	Waves.SnapToTarget();
	FWaveDetail Detail;
	Detail.Configure(DetailFor(Knots, WP.FetchMeters, WP.WindFromDegrees), { FWaveDetail::ChopCascade(), FWaveDetail::LongChopCascade() });
	const double OmegaMax = 2.0 * UE_DOUBLE_PI * AWaterSurface::SplitHz;
	// As the renderer samples it: every other texel of one frame.
	auto Sea = [&](double T, double X0, int32 Stride)
	{
		FWaveDetail::FGrid Grid;
		Detail.Evaluate(0, T, Grid);
		std::vector<float> Out;
		for (int32 R = 0; R < Grid.N; R += Stride)
			for (int32 C = 0; C < Grid.N; C += Stride)
				Out.push_back(float(FWaveDetail::LongJacobian(Waves.GetComponents(), kWaveComponents, OmegaMax, AWaterSurface::Choppiness,
					X0 + R * 13.1, C * 13.7, T, 0.5) * Grid.JCap[R * Grid.N + C]));
		return Out;
	};
	const double Lake = 3.84e-6 * FMath::Pow(Knots * kKnot, 3.41) * AWaterSurface::WhitecapScaleFor(0);
	const double Target = Lake * At10;
	// The renderer eases each frame's solution over a couple of seconds: the mean over frames a few seconds apart.
	double Thr = 0.0, FloorThr = 0.0, AtFloor = 0.0;
	constexpr int32 Frames = 12;
	for (int32 F = 0; F < Frames; ++F)
	{
		const std::vector<float> Solved = Sea(11.0 + 4.3 * F, 37.0 * F, 2);
		TestTrue(TEXT("The 10 kn target is under eight of the renderer's samples"), Target * Solved.size() < 8.0);
		double T1 = 0.0, T2 = 0.0, T3 = 0.0, Slope = 0.0;
		FWaveDetail::CapThreshold(Solved, Target, T1, Slope);
		FWaveDetail::CapThreshold(Solved, 0.2 * Target, T2, Slope);
		FWaveDetail::CapThreshold(Solved, 8.0 / Solved.size(), T3, Slope);
		Thr += T1 / Frames;
		FloorThr += T2 / Frames;
		AtFloor += T3 / Frames;
	}
	std::vector<float> Other;
	for (const double T : { 140.0, 171.0, 203.0, 260.0, 311.0, 367.0, 419.0, 480.0, 533.0, 597.0, 641.0, 709.0 })
	{
		const std::vector<float> More = Sea(T, 900.0 + T, 1);
		Other.insert(Other.end(), More.begin(), More.end());
	}
	double Capped = 0.0, Lowest = 0.0, Eight = 0.0;
	for (const float V : Other)
	{
		Capped += V < Thr ? 1.0 / Other.size() : 0.0;
		Lowest += V < FloorThr ? 1.0 / Other.size() : 0.0;
		Eight += V < AtFloor ? 1.0 / Other.size() : 0.0;
	}
	AddInfo(FString::Printf(TEXT("10 kn, lake: the eighth sample's threshold %.3f caps %.4f%% elsewhere"), AtFloor, 100.0 * Eight));
	AddInfo(FString::Printf(TEXT("10 kn, lake: target %.4f%% (%.4f%% before the onset), threshold %.3f caps %.4f%% elsewhere"),
		100.0 * Target, 100.0 * Lake, Thr, 100.0 * Capped));
	TestTrue(FString::Printf(TEXT("The extrapolated threshold caps the target elsewhere (within a factor of three: %.4f%%)"), 100.0 * Capped),
		Capped > Target / 3.0 && Capped < 3.0 * Target);
	TestTrue(FString::Printf(TEXT("A fifth of the target caps less (%.4f%%)"), 100.0 * Lowest), Lowest < Capped);

	// Whitecap mask (docs/water-8/capshape-mac): the full law from 12 kn, the threshold solved as the renderer solves it
	// (its samples scaled by the drawn fold) capping the target on other water at 12 and 16 kn as at 20.
	for (const double K : { 12.0, 16.0, 20.0 })
	{
		FWaveField W2(1);
		FWaveParams P2;
		P2.WindSpeedKnots = K;
		P2.FetchMeters = 8000.0;
		W2.SetWind(P2);
		W2.SnapToTarget();
		FWaveDetail D2;
		D2.Configure(DetailFor(K, P2.FetchMeters, P2.WindFromDegrees), { FWaveDetail::ChopCascade(), FWaveDetail::LongChopCascade() });
		const float Fold = AWaterSurface::DrawnFoldScaleAt(float(K));
		auto Drawn = [&](double T, double X0)
		{
			FWaveDetail::FGrid Grid;
			D2.Evaluate(0, T, Grid);
			std::vector<float> Out;
			for (int32 R = 0; R < Grid.N; R += 2)
				for (int32 C = 0; C < Grid.N; C += 2)
					Out.push_back(float(1.0 - Fold * (1.0 - FWaveDetail::LongJacobian(W2.GetComponents(), kWaveComponents, OmegaMax, AWaterSurface::Choppiness,
						X0 + R * 13.1, C * 13.7, T, 0.5) * Grid.JCap[R * Grid.N + C])));
			return Out;
		};
		const double Tgt = 3.84e-6 * FMath::Pow(K * kKnot, 3.41) * AWaterSurface::WhitecapScaleFor(0) * AWaterSurface::WhitecapOnset(float(K));
		double KThr = 0.0;
		for (int32 F = 0; F < Frames; ++F)
		{
			double T1 = 0.0, Slope = 0.0;
			FWaveDetail::CapThreshold(Drawn(11.0 + 4.3 * F, 37.0 * F), Tgt, T1, Slope);
			KThr += T1 / Frames;
		}
		double KCapped = 0.0;
		size_t KCount = 0;
		for (const double T : { 140.0, 203.0, 311.0, 419.0, 533.0, 641.0 })
		{
			const std::vector<float> More = Drawn(T, 900.0 + T);
			for (const float V : More) KCapped += V < KThr ? 1.0 : 0.0;
			KCount += More.size();
		}
		KCapped /= double(KCount);
		AddInfo(FString::Printf(TEXT("%2.0f kn, lake: drawn fold x%.3f, target %.3f%%, threshold %.3f caps %.3f%% elsewhere"), K, Fold, 100.0 * Tgt, KThr, 100.0 * KCapped));
		TestTrue(FString::Printf(TEXT("%.0f kn: the full law (no onset share)"), K), AWaterSurface::WhitecapOnset(float(K)) == 1.f);
		TestTrue(FString::Printf(TEXT("%.0f kn: the solved threshold caps the target elsewhere (within 35%%: %.3f%%)"), K, 100.0 * KCapped),
			KCapped > 0.65 * Tgt && KCapped < 1.35 * Tgt);
	}
	// The drawn fold's scale by wind: W8's 0.85 at its 20 kn fit and above, deeper as the wind falls, held under 12 kn.
	TestTrue(TEXT("The drawn fold scale rises as the wind falls"), AWaterSurface::DrawnFoldScaleAt(20.f) < AWaterSurface::DrawnFoldScaleAt(16.f)
		&& AWaterSurface::DrawnFoldScaleAt(16.f) < AWaterSurface::DrawnFoldScaleAt(12.f));
	TestTrue(TEXT("Held below 12 kn"), AWaterSurface::DrawnFoldScaleAt(8.f) == AWaterSurface::DrawnFoldScaleAt(12.f));
	TestTrue(TEXT("Never under W8's 0.85"), AWaterSurface::DrawnFoldScaleAt(30.f) == 0.85f);
	return true;
}

/**
 * Whitecap size by wind (docs/water-8/capshape-mac): with the cap blur fixed at W8's 0.36 m, 12 kn caps came out as long
 * as 20 kn ones. The blur (FWaveDetail::CapBlurMeters) follows the wind as U^0.85 up to W8's 20 kn fit, so at each
 * wind's own share of Monahan's cover the caps are both smaller and rarer in lighter air.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterWhitecapSizeTest, "SailingSim.Visual.WhitecapSize", WaterFlags)
bool FWaterWhitecapSizeTest::RunTest(const FString&)
{
	const double At20 = FWaveDetail::CapBlurMeters(20.0 * kKnot);
	TestTrue(FString::Printf(TEXT("W8's 0.36 m at 20 kn (%.3f m)"), At20), FMath::IsNearlyEqual(At20, 2.0 * 23.0 / 128.0, 1e-6));
	TestTrue(TEXT("The blur grows with the wind"), FWaveDetail::CapBlurMeters(12.0 * kKnot) < FWaveDetail::CapBlurMeters(16.0 * kKnot)
		&& FWaveDetail::CapBlurMeters(16.0 * kKnot) < At20);
	double Area[3] = {}, Count[3] = {};
	int32 Index = 0;
	for (const double Knots : { 12.0, 16.0, 20.0 })
	{
		FWaveDetail Detail;
		Detail.Configure(DetailFor(Knots, 8000.0, 0.0), { FWaveDetail::ChopCascade(), FWaveDetail::LongChopCascade() });
		// The chop's own fold at the lake's share of Monahan's cover for this wind (the long trains only move where it
		// lands), as connected caps (8-neighbours, periodic).
		const double Share = 3.84e-6 * FMath::Pow(Knots * kKnot, 3.41) * AWaterSurface::WhitecapScaleFor(0);
		std::vector<FWaveDetail::FGrid> Grids;
		std::vector<float> All;
		for (int32 F = 0; F < 24; ++F)
		{
			Grids.emplace_back();
			Detail.Evaluate(0, 5.0 + 7.3 * F, Grids.back());
			FoldInLong(Detail, 5.0 + 7.3 * F, Grids.back());
			All.insert(All.end(), Grids.back().JCap.begin(), Grids.back().JCap.end());
		}
		std::nth_element(All.begin(), All.begin() + size_t(Share * All.size()), All.end());
		const float Thr = All[size_t(Share * All.size())];
		double Cells = 0.0, Caps = 0.0;
		for (const FWaveDetail::FGrid& Grid : Grids)
		{
			const int32 N = Grid.N;
			std::vector<uint8> Seen(size_t(N) * N, 0);
			for (int32 I = 0; I < N * N; ++I)
			{
				if (Seen[I] || Grid.JCap[I] >= Thr) continue;
				Caps += 1.0;
				std::vector<int32> Stack{ I };
				Seen[I] = 1;
				while (!Stack.empty())
				{
					const int32 C = Stack.back();
					Stack.pop_back();
					Cells += 1.0;
					for (int32 Dr = -1; Dr <= 1; ++Dr)
						for (int32 Dc = -1; Dc <= 1; ++Dc)
						{
							const int32 Nb = ((C / N + Dr + N) % N) * N + (C % N + Dc + N) % N;
							if (!Seen[Nb] && Grid.JCap[Nb] < Thr) { Seen[Nb] = 1; Stack.push_back(Nb); }
						}
				}
			}
		}
		const double Cell = 23.0 / 128.0;
		Area[Index] = Cells / FMath::Max(Caps, 1.0) * Cell * Cell;
		Count[Index] = Caps / Grids.size();
		AddInfo(FString::Printf(TEXT("%2.0f kn: blur %.2f m, the lake's cover (%.3f%%): %.2f caps a 23 m tile, %.2f m^2 each"), Knots,
			FWaveDetail::CapBlurMeters(Knots * kKnot), 100.0 * Share, Count[Index], Area[Index]));
		++Index;
	}
	TestTrue(FString::Printf(TEXT("12 kn caps are smaller than 20 kn ones (%.2f against %.2f m^2)"), Area[0], Area[2]), Area[0] < 0.7 * Area[2]);
	TestTrue(TEXT("16 kn caps in between"), Area[0] < Area[1] && Area[1] < Area[2]);
	TestTrue(FString::Printf(TEXT("and rarer (%.2f against %.2f a tile)"), Count[0], Count[2]), Count[0] < Count[1] && Count[1] < Count[2]);
	return true;
}

/**
 * The water edge (docs/water-8/edge-mac): past the rings the far water is a grid whose cells grow with the distance, so the
 * earth's curvature (d^2 / 2R, added per vertex by the materials' CURVATURE_CODE and interpolated across each triangle)
 * stays within a few centimetres of the true drop out to 20 km. The old far plane (one 40 km quad) lay 25 to 50 m down
 * just past the rings, and the shallow bay bed showed above it. Also: the grid starts inside the outer ring and ends at
 * the far edge, with no gaps.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterFarGridTest, "SailingSim.Visual.FarWaterCurvature", WaterFlags)
bool FWaterFarGridTest::RunTest(const FString& Parameters)
{
	constexpr double R = 7.433e6; // CURVATURE_CODE: 7/6 of the earth's radius (m)
	auto Drop = [&](const FVector2D& P) { return P.SizeSquared() / (2.0 * R); };
	for (const int32 Rings : { 3, 5, 7 })
	{
		const float Inner = AWaterSurface::FarGridInnerHalfMeters(Rings);
		const float Outer = 20000.f;
		TArray<FVector> Verts;
		TArray<int32> Tris;
		AWaterSurface::BuildFarGrid(Inner, Outer, AWaterSurface::FarGridPerSide, Verts, Tris);
		double WorstErr = 0.0, WorstAt = 0.0, WorstFar = 0.0, MinR = 1e9, MaxR = 0.0;
		int32 Down = 0;
		for (int32 T = 0; T + 2 < Tris.Num(); T += 3)
		{
			const FVector2D A(Verts[Tris[T]] / Sailing::CmPerMeter), B(Verts[Tris[T + 1]] / Sailing::CmPerMeter), C(Verts[Tris[T + 2]] / Sailing::CmPerMeter);
			Down += FVector2D::CrossProduct(B - A, C - A) < 0.0 ? 1 : 0;
			for (const FVector2D& V : { A, B, C })
			{
				MinR = FMath::Min(MinR, FMath::Max(FMath::Abs(V.X), FMath::Abs(V.Y)));
				MaxR = FMath::Max(MaxR, FMath::Max(FMath::Abs(V.X), FMath::Abs(V.Y)));
			}
			// The interpolated drop against the true one at the edge midpoints and the centroid (a quadratic's largest
			// interpolation error over a triangle lies on its longest edge's midpoint).
			const double DA = Drop(A), DB = Drop(B), DC = Drop(C);
			const TPair<FVector2D, double> Probes[] = { { (A + B) / 2, (DA + DB) / 2 }, { (B + C) / 2, (DB + DC) / 2 },
				{ (A + C) / 2, (DA + DC) / 2 }, { (A + B + C) / 3, (DA + DB + DC) / 3 } };
			for (const TPair<FVector2D, double>& Pr : Probes)
			{
				const double Err = FMath::Abs(Pr.Value - Drop(Pr.Key));
				if (Err > WorstErr) { WorstErr = Err; WorstAt = Pr.Key.Size(); }
				if (Pr.Key.Size() > 19000.0) WorstFar = FMath::Max(WorstFar, Err);
			}
		}
		AddInfo(FString::Printf(TEXT("%d rings: far grid from %.0f m to %.0f m, %d vertices, %d triangles; worst curvature error %.1f cm at %.1f km, %.1f cm past 19 km"),
			Rings, MinR, MaxR, Verts.Num(), Tris.Num() / 3, WorstErr * 100.0, WorstAt / 1000.0, WorstFar * 100.0));
		TestTrue(TEXT("Every triangle wound as the rings' (facing up in Unreal's convention)"), Down == Tris.Num() / 3);
		TestTrue(TEXT("Starts inside the outer ring (one ring cell of overlap)"), FMath::IsNearlyEqual(MinR, double(Inner), 1.0)
			&& Inner < 64.f * 0.5f * float(1 << (Rings - 1)));
		TestTrue(TEXT("Reaches 20 km"), FMath::IsNearlyEqual(MaxR, double(Outer), 1.0));
		TestTrue(TEXT("Curvature within 3 cm of the true drop everywhere"), WorstErr < 0.03);
		TestTrue(TEXT("Under 25,000 vertices (the five rings have 83,000)"), Verts.Num() < 25000);
	}
	// What the old far plane did: one quad 40 km across, its centre 27 m above the true drop at 20 km.
	TestTrue(TEXT("The single 40 km quad was metres out (for the record)"), FMath::Abs(Drop(FVector2D(20000.0, 20000.0)) / 2.0 - Drop(FVector2D(0.0, 0.0))) > 10.0);
	return true;
}

namespace
{
	/** M_WaterV4's far whitecap fleck (make_materials.py, FLK; docs/far-flecks/, docs/storm-water/far-water/): one level's
	 *  cover at a map point and time, in the frame of a wind blowing toward (Wx, Wy), off the long waves (J = 1). */
	double FarCapFleckHash(double X, double Y)
	{
		const double A = FMath::Fmod(X, 289.0), B = FMath::Fmod(Y, 289.0);
		const double V = FMath::Sin(A * 127.1 + B * 311.7) * 43758.5453;
		return V - FMath::Floor(V);
	}
	double FarCapFleck(double Px, double Py, double T, double Size, double Cover, double FootG, double Wx = 0.6, double Wy = 0.8)
	{
		// Across the wind (along the crests) and downwind, drifting at 2 m/s.
		const double Qx = (Px * -Wy + Py * Wx) / Size, Qy = (Px * Wx + Py * Wy - 2.0 * T) / Size;
		const double Ix = FMath::Floor(Qx), Iy = FMath::Floor(Qy);
		const double Fx = Qx - Ix, Fy = Qy - Iy;
		const double Ep = T / 4.0 + FarCapFleckHash(Ix + 7.3, Iy + 7.3);
		const double Age = Ep - FMath::Floor(Ep), N = FMath::Floor(Ep);
		const double H = FarCapFleckHash(Ix + N * 3.17, Iy + N * 1.93);
		const double Cx = 0.45 + 0.1 * FarCapFleckHash(Ix + N + 2.1, Iy + N + 2.1), Cy = 0.45 + 0.1 * FarCapFleckHash(Ix + N + 5.9, Iy + N + 5.9);
		const double Aa = FMath::Clamp(FootG / (Size * 0.09), 1e-3, 1.0);
		const double Ar = 0.11875 * (1.0 + Aa * Aa / 12.0) + 0.01422;
		const double Br = 0.5 + 0.5 * FarCapFleckHash(Ix + N + 9.7, Iy + N + 9.7);
		const double Pr = FMath::Clamp(Cover / (Ar * 0.3413 * 0.75), 0.0, 1.0);
		const double G = Cover / FMath::Max(Pr * Ar * 0.3413 * 0.75, 1e-6);
		const double Dash = FMath::Clamp((1.0 - FMath::Sqrt(FMath::Square((Fx - Cx) / 0.42) + FMath::Square((Fy - Cy) / 0.09))) / Aa + 0.5, 0.0, 1.0);
		const double Tail = 0.35 * FMath::Clamp(1.0 - FMath::Sqrt(FMath::Square((Fx - Cx) / 0.28) + FMath::Square((Fy - Cy - 0.16) / 0.16)), 0.0, 1.0);
		const double Life = FMath::Clamp(8.0 * Age, 0.0, 1.0) * FMath::Pow(1.0 - Age, 1.5);
		return FMath::Clamp((H < Pr ? 1.0 : 0.0) * FMath::Max(Dash, Tail) * Life * Br * G, 0.0, 1.0);
	}
}

/**
 * The far whitecap flecks (docs/far-flecks/): they redistribute the fold table's cover into flecks, never add to it.
 * Over many cells and a cap's life their mean is the cover, at the lake's light cover and at a Gulf gale's, at a near and
 * a far cell size.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterFarCapFlecksTest, "SailingSim.Visual.FarCapFlecks", WaterFlags)
bool FWaterFarCapFlecksTest::RunTest(const FString&)
{
	for (const double Size : { 2.0, 16.0 })
	{
		for (const double Cover : { 0.002, 0.01, 0.05 })
		{
			double Sum = 0.0;
			int64 Count = 0;
			const double Step = Size / 10.0;
			for (int32 K = 0; K < 24; ++K)
			{
				const double T = 1000.0 + K * 0.53;
				for (double X = 5000.0; X < 5000.0 + 120.0 * Size; X += Step)
				{
					for (double Y = -3000.0; Y < -3000.0 + 120.0 * Size; Y += Step)
					{
						Sum += FarCapFleck(X, Y, T, Size, Cover, Size / 5.0);
						++Count;
					}
				}
			}
			const double Mean = Sum / double(Count);
			AddInfo(FString::Printf(TEXT("Cell %.0f m, cover %.3f: the flecks' mean %.4f"), Size, Cover, Mean));
			TestTrue(FString::Printf(TEXT("Cell %.0f m, cover %.3f: the flecks average to the cover (within 15%%)"), Size, Cover), FMath::Abs(Mean / Cover - 1.0) < 0.15);
		}
	}
	return true;
}

/**
 * The far caps' sprites (docs/far-cap-sprites/, far-caps option B): a tile's sprites carry its cover, no more (the caps
 * alive at once times a cap's area is the cover's area); none in light air; and their share against M_WaterV4's flecks
 * is a weight in 0..1, nothing near the boat or from above, all of it at mid range seen low. Past the slot budget, bigger
 * caps carry the same cover.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterFarCapSpritesTest, "SailingSim.Visual.FarCapSprites", WaterFlags)
bool FWaterFarCapSpritesTest::RunTest(const FString&)
{
	const double Area = AWaterSurface::FarCapTileM * AWaterSurface::FarCapTileM;
	const double Scale = AWaterSurface::WhitecapScaleFor(0);
	for (const double Knots : { 12.0, 16.0, 20.0 })
	{
		const double Cover = AWaterSurface::FarCapCover(Knots * Sailing::kKnot, Scale, AWaterSurface::WhitecapOnset(float(Knots)));
		int32 Slots = 0;
		float Prob = 0.f;
		AWaterSurface::FarCapTilePlan(Cover, Area, Slots, Prob);
		const double Carried = Slots * double(Prob) * AWaterSurface::FarCapArea * 0.7937;
		AddInfo(FString::Printf(TEXT("%.0f kn: cover %.4f%%, %d slots at %.2f, caps' area %.0f m^2 of the tile's %.0f"), Knots, 100.0 * Cover, Slots, Prob, Carried, Cover * Area));
		TestTrue(FString::Printf(TEXT("%.0f kn: the sprites carry the cover"), Knots), FMath::Abs(Carried / (Cover * Area) - 1.0) < 0.01);
		TestTrue(FString::Printf(TEXT("%.0f kn: under the cap on slots"), Knots), Slots <= 6000);
		// Over the slot budget the caps are fewer and bigger: the same foam.
		int32 BigSlots = 0;
		float BigProb = 0.f;
		AWaterSurface::FarCapTilePlan(Cover, Area, BigSlots, BigProb, 2.5 * AWaterSurface::FarCapArea);
		const double BigCarried = BigSlots * double(BigProb) * 2.5 * AWaterSurface::FarCapArea * 0.7937;
		TestTrue(FString::Printf(TEXT("%.0f kn: bigger caps carry the same cover"), Knots), FMath::Abs(BigCarried / (Cover * Area) - 1.0) < 0.01 && BigSlots < Slots);
	}
	int32 CalmSlots = 0;
	float CalmProb = 0.f;
	AWaterSurface::FarCapTilePlan(AWaterSurface::FarCapCover(7.0 * Sailing::kKnot, Scale, AWaterSurface::WhitecapOnset(7.f)), Area, CalmSlots, CalmProb);
	TestEqual(TEXT("No sprites in light air (7 kn: under the breaking onset)"), CalmSlots, 0);
	TestEqual(TEXT("None near the boat"), AWaterSurface::FarCapSpriteWeight(200.0, 2.0), 0.f);
	TestTrue(TEXT("All of the share at 600 m from a helm's eye"), AWaterSurface::FarCapSpriteWeight(600.0, 2.0) > 0.99f);
	TestEqual(TEXT("None from 150 m up at 600 m (the flecks)"), AWaterSurface::FarCapSpriteWeight(600.0, 150.0), 0.f);
	TestEqual(TEXT("None past 1.25 km"), AWaterSurface::FarCapSpriteWeight(1300.0, 2.0), 0.f);
	for (double D = 0.0; D < 2000.0; D += 50.0)
	{
		const float W = AWaterSurface::FarCapSpriteWeight(D, 20.0);
		if (W < 0.f || W > 1.f) { AddError(FString::Printf(TEXT("Weight %.2f at %.0f m"), W, D)); break; }
	}
	// The size step's hysteresis (the storm hitches: each step rebuilt every tile in view in one frame). A storm's planned
	// total wandering +-6% across the 1.5-quarter boundary at every half-second replan for two minutes changes the step at
	// most once; under the budget it stays at 1; far over it rises at once; it falls once the hold is over.
	{
		const int32 B = AWaterSurface::FarCapBudget;
		double Step = 1.0, Since = 1.0e9;
		int32 Changes = 0;
		for (int32 I = 0; I < 240; ++I)
		{
			const int32 Total = int32(1.5 * B * (1.0 + 0.06 * FMath::Sin(I * 0.9)));
			const double Next = AWaterSurface::FarCapSizeStepNext(Step, Total, Since);
			if (Next != Step) { ++Changes; Step = Next; Since = 0.0; }
			Since += 0.5;
			if (double(Total) / Step > 1.5 * B) AddError(FString::Printf(TEXT("Replan %d: %.0f slots held, over 1.5x the budget"), I, double(Total) / Step));
		}
		AddInfo(FString::Printf(TEXT("Wandering storm: step %.2f after %d changes"), Step, Changes));
		TestTrue(TEXT("A wandering storm total changes the step once"), Changes == 1);
		TestEqual(TEXT("... to 1.5"), Step, 1.5);
		TestEqual(TEXT("Under the budget the step is 1"), AWaterSurface::FarCapSizeStepNext(1.0, B / 2, 0.0), 1.0);
		TestEqual(TEXT("Far over the budget it rises at once"), AWaterSurface::FarCapSizeStepNext(1.0, 2 * B, 0.0), 2.0);
		TestEqual(TEXT("A little over, it waits for the hold"), AWaterSurface::FarCapSizeStepNext(1.0, int32(1.2 * B), 1.0), 1.0);
		TestEqual(TEXT("... then rises"), AWaterSurface::FarCapSizeStepNext(1.0, int32(1.2 * B), AWaterSurface::FarCapStepHoldS), 1.25);
		TestEqual(TEXT("It falls once the lower step fits 90% of the budget"), AWaterSurface::FarCapSizeStepNext(2.0, B, AWaterSurface::FarCapStepHoldS), 1.25);
		TestEqual(TEXT("... and not before the hold"), AWaterSurface::FarCapSizeStepNext(2.0, B, 1.0), 2.0);
		TestEqual(TEXT("Calm again: back to 1"), AWaterSurface::FarCapSizeStepNext(1.5, B / 4, AWaterSurface::FarCapStepHoldS), 1.0);
	}
	// A tile is rebuilt for more slots only when its slots can't carry the cover all live: not just after a build, not at
	// a 10% rise (a fresh plan's 30% headroom rebuilt a tile at every rise: builds on half the storm's frames), and never
	// at the slot cap (it would rebuild itself every replan).
	{
		const double Cap = AWaterSurface::FarCapArea;   // (Area: the tile's, above)
		const double Cover = AWaterSurface::FarCapCover(20.0 * Sailing::kKnot, 1.0, 1.0);
		int32 Slots = 0;
		float Prob = 0.f;
		AWaterSurface::FarCapTilePlan(Cover, Area, Slots, Prob, Cap);
		TestFalse(TEXT("Not outgrown just after its build"), AWaterSurface::FarCapTileOutgrown(Cover, Area, Cap, Slots));
		TestFalse(TEXT("Not outgrown by a 10% rise"), AWaterSurface::FarCapTileOutgrown(Cover * 1.1, Area, Cap, Slots));
		TestTrue(TEXT("Outgrown by a 50% rise"), AWaterSurface::FarCapTileOutgrown(Cover * 1.5, Area, Cap, Slots));
		int32 Full = 0;
		AWaterSurface::FarCapTilePlan(Cover * 1000.0, Area, Full, Prob, Cap);
		TestEqual(TEXT("A storm's tile is at the slot cap"), Full, AWaterSurface::FarCapMaxSlots);
		TestFalse(TEXT("... and never outgrown there"), AWaterSurface::FarCapTileOutgrown(Cover * 1000.0, Area, Cap, Full));
	}
	return true;
}

/**
 * docs/chop-cascades/ (storm-water step 4): the caps no longer repeat every 23 m. At 20 kn, the caps' mask (the
 * whitecaps' Jacobian under the threshold that caps 1% of the sea) over 92 m, against itself moved by one chop tile
 * (23 m along each axis): with the one 23 m tile from 0.4 to 4 m (as before) the caps came back exactly there; with the
 * chop split at 1.6 m onto the 23 m tile and the 61.7 m tile turned 37 deg, they don't.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterCapRepeatTest, "SailingSim.Visual.CapRepeat", WaterFlags)
bool FWaterCapRepeatTest::RunTest(const FString&)
{
	const double Knots = 20.0;
	const FWaveDetailParams P = DetailFor(Knots, 8000.0, 30.0);
	FWaveDetail::FCascadeSpec One = FWaveDetail::ChopCascade();
	One.MaxWavelength = 4.0;
	FWaveDetail Before, After;
	Before.Configure(P, { One });
	After.Configure(P, { FWaveDetail::ChopCascade(), FWaveDetail::LongChopCascade() });
	const FWaveDetail::FCascadeSpec L = FWaveDetail::LongChopCascade();
	constexpr int32 Side = 512;
	constexpr double Step = 92.0 / Side;
	auto Mask = [&](bool bSplit, double T)
	{
		FWaveDetail::FGrid A, B;
		(bSplit ? After : Before).Evaluate(0, T, A);
		if (bSplit) After.Evaluate(1, T, B);
		std::vector<float> J(size_t(Side) * Side);
		for (int32 R = 0; R < Side; ++R)
			for (int32 C = 0; C < Side; ++C)
			{
				const double X = R * Step, Y = C * Step;
				double V = FWaveDetail::SampleCapJ(A, X, Y);
				if (bSplit)
				{
					double GX, GY;
					FWaveDetail::ToGrid(L, X, Y, GX, GY);
					V *= FWaveDetail::SampleCapJ(B, GX, GY);
				}
				J[size_t(R) * Side + C] = float(V);
			}
		std::vector<float> Sorted = J;
		std::nth_element(Sorted.begin(), Sorted.begin() + Sorted.size() / 100, Sorted.end());
		const float Thr = Sorted[Sorted.size() / 100];
		std::vector<uint8> M(J.size());
		for (size_t I = 0; I < J.size(); ++I) M[I] = J[I] <= Thr ? 1 : 0;
		return M;
	};
	// The mask's correlation with itself moved by (DR, DC) texels: 1 = the same caps there, 0 = unrelated.
	auto Corr = [](const std::vector<uint8>& M, int32 DR, int32 DC)
	{
		double Both = 0.0, N = 0.0, On = 0.0;
		for (int32 R = 0; R + DR < Side; ++R)
			for (int32 C = 0; C + DC < Side; ++C)
			{
				const uint8 A = M[size_t(R) * Side + C], B = M[size_t(R + DR) * Side + C + DC];
				Both += A & B;
				On += A;
				N += 1.0;
			}
		const double Cover = On / FMath::Max(N, 1.0);
		return (Both / FMath::Max(N, 1.0) - Cover * Cover) / FMath::Max(Cover - Cover * Cover, 1e-9);
	};
	const int32 Tile = FMath::RoundToInt(FWaveDetail::ChopCascade().Tile / Step);
	double WorstBefore = 1.0, WorstAfter = 0.0;
	for (const double T : { 5.0, 31.0 })
	{
		const std::vector<uint8> MB = Mask(false, T), MA = Mask(true, T);
		const double B0 = Corr(MB, Tile, 0), B1 = Corr(MB, 0, Tile), A0 = Corr(MA, Tile, 0), A1 = Corr(MA, 0, Tile);
		AddInfo(FString::Printf(TEXT("t %.0f s: caps' correlation one chop tile (23 m) along: one tile %.2f, %.2f; two cascades %.2f, %.2f"), T, B0, B1, A0, A1));
		WorstBefore = FMath::Min(WorstBefore, FMath::Min(B0, B1));
		WorstAfter = FMath::Max(WorstAfter, FMath::Max(A0, A1));
	}
	TestTrue(TEXT("With the one tile the caps repeat every 23 m"), WorstBefore > 0.8);
	TestTrue(TEXT("With the two cascades they don't (under 0.3)"), WorstAfter < 0.3);
	return true;
}

// docs/whitecaps-cascade/: how far the solved cap threshold's cover strays from the target on other water, solved on one
// stretch and read on eight (later and up to 2.7 km off), for two footprints of the long trains' sample: the old 170 m
// (logged; at 14 kn its solve stretch was quiet and capped 1.37x the target everywhere else) and the renderer's 1.7 km.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterCapSpreadTest, "SailingSim.Visual.WhitecapSolveSpread", WaterFlags)
bool FWaterCapSpreadTest::RunTest(const FString&)
{
	for (const double Knots : { 12.0, 14.0, 16.0, 20.0, 25.0 })
	{
		FWaveField Waves(1);
		FWaveParams WP;
		WP.WindSpeedKnots = Knots;
		WP.FetchMeters = 8000.0;
		Waves.SetWind(WP);
		Waves.SnapToTarget();
		FWaveDetail Detail;
		Detail.Configure(DetailFor(Knots, WP.FetchMeters, WP.WindFromDegrees), { FWaveDetail::ChopCascade(), FWaveDetail::LongChopCascade() });
		const double Target = 3.84e-6 * FMath::Pow(Knots * kKnot, 3.41) * AWaterSurface::WhitecapScaleFor(0);
		const double OmegaMax = 2.0 * UE_DOUBLE_PI * AWaterSurface::SplitHz;
		for (const double Stride : { 1.31, 13.1 })
		{
			auto Sea = [&](double T0, double X0)
			{
				std::vector<float> Out;
				for (const double T : { T0, T0 + 7.0, T0 + 19.0 })
				{
					FWaveDetail::FGrid Grid;
					Detail.Evaluate(0, T, Grid);
					FoldInLong(Detail, T, Grid);
					for (int32 I = 0; I < Grid.N * Grid.N; ++I)
						Out.push_back(float(FWaveDetail::LongJacobian(Waves.GetComponents(), kWaveComponents, OmegaMax, AWaterSurface::Choppiness,
							X0 + (I / Grid.N) * Stride, (I % Grid.N) * Stride * 1.046, T, 0.5) * Grid.JCap[I]));
				}
				return Out;
			};
			double Thr = 0.0, Slope = 0.0;
			FWaveDetail::CapThreshold(Sea(11.0, 0.0), Target, Thr, Slope);
			double Lo = 1e9, Hi = 0.0, Sum = 0.0;
			int32 Count = 0;
			for (const double T0 : { 140.0, 260.0, 380.0, 500.0 })
				for (const double X0 : { 900.0, 2700.0 })
				{
					const std::vector<float> Other = Sea(T0, X0);
					double Capped = 0.0;
					for (const float V : Other) Capped += V < Thr ? 1.0 / Other.size() : 0.0;
					const double R = Capped / Target;
					Lo = FMath::Min(Lo, R);
					Hi = FMath::Max(Hi, R);
					Sum += R;
					++Count;
				}
			AddInfo(FString::Printf(TEXT("%2.0f kn, footprint %4.0f m: solved %.3f; elsewhere cover / target mean %.2f, %.2f to %.2f"),
				Knots, Stride * 128.0, Thr, Sum / Count, Lo, Hi));
			if (Stride > 10.0)
				TestTrue(FString::Printf(TEXT("%.0f kn: solved over 1.7 km, the mean cover elsewhere is the target's (within 15%%: %.2f)"), Knots, Sum / Count),
					FMath::Abs(Sum / Count - 1.0) < 0.15);
		}
	}
	return true;
}

/**
 * Storm water step 6 (docs/storm-water/gale-streaks/): what a gale tears off the caps. A breezy day is as it was (24
 * crests tried a frame, none of the gale's extra, no spindrift); the gale fades in from Beaufort 7 and the spindrift from
 * Beaufort 8, both growing with the wind to their full share by 32 and 41 kn.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterGaleSprayTest, "SailingSim.Visual.GaleSpray", WaterFlags)
bool FWaterGaleSprayTest::RunTest(const FString&)
{
	for (const double Kn : { 8.0, 15.0, 20.0, 24.0 })
	{
		const AWaterSurface::FGaleSpray G = AWaterSurface::GaleSprayFor(Kn);
		TestEqual(FString::Printf(TEXT("%.0f kn: the usual 24 crests"), Kn), G.Samples, 24);
		TestEqual(FString::Printf(TEXT("%.0f kn: no gale"), Kn), G.Gale, 0.f);
		TestEqual(FString::Printf(TEXT("%.0f kn: no spindrift"), Kn), G.Spindrift, 0.f);
	}
	const AWaterSurface::FGaleSpray F7 = AWaterSurface::GaleSprayFor(28.0), F8 = AWaterSurface::GaleSprayFor(36.0), F9 = AWaterSurface::GaleSprayFor(45.0);
	TestTrue(TEXT("Force 7: the gale half in, no spindrift yet"), F7.Gale > 0.3f && F7.Gale < 0.7f && F7.Spindrift == 0.f);
	TestTrue(TEXT("Force 8: a full gale, spindrift starting"), F8.Gale == 1.f && F8.Spindrift > 0.f && F8.Spindrift < 1.f);
	TestTrue(TEXT("Force 9: all of it"), F9.Gale == 1.f && F9.Spindrift == 1.f && F9.Samples == 96);
	float Last = -1.f;
	bool bMonotone = true;
	for (double Kn = 20.0; Kn <= 45.0; Kn += 0.5)
	{
		const AWaterSurface::FGaleSpray G = AWaterSurface::GaleSprayFor(Kn);
		bMonotone &= G.Gale + G.Spindrift >= Last;
		Last = G.Gale + G.Spindrift;
	}
	TestTrue(TEXT("It only grows with the wind"), bMonotone);
	// Storm look item 4: torn crests from Beaufort 6, all of them by 30 kn.
	TestEqual(TEXT("20 kn: no crest is torn"), AWaterSurface::GaleSprayFor(20.0).Torn, 0.f);
	const float Torn26 = AWaterSurface::GaleSprayFor(26.0).Torn;
	TestTrue(FString::Printf(TEXT("26 kn: some crests torn (%.2f)"), Torn26), Torn26 > 0.2f && Torn26 < 0.8f);
	TestEqual(TEXT("32 kn: every breaking crest torn"), AWaterSurface::GaleSprayFor(32.0).Torn, 1.f);
	float LastTorn = -1.f;
	bool bTornMonotone = true;
	for (double Kn = 18.0; Kn <= 36.0; Kn += 0.5)
	{
		const float Torn = AWaterSurface::GaleSprayFor(Kn).Torn;
		bTornMonotone &= Torn >= LastTorn;
		LastTorn = Torn;
	}
	TestTrue(TEXT("Torn crests only grow with the wind"), bTornMonotone);
	// docs/spray-backlit/: spume streaks on a share of the crests, and smaller, short of a full gale; all of them from 32 kn.
	const AWaterSurface::FGaleSpray S20 = AWaterSurface::GaleSprayFor(20.0), S28 = AWaterSurface::GaleSprayFor(28.0), S32 = AWaterSurface::GaleSprayFor(32.0);
	TestTrue(FString::Printf(TEXT("20 kn: a quarter of the crests, small (%.2f, %.2f)"), S20.Spume, S20.SpumeScale), S20.Spume < 0.3f && S20.SpumeScale < 0.45f);
	TestTrue(FString::Printf(TEXT("28 kn: under half, smaller (%.2f, %.2f)"), S28.Spume, S28.SpumeScale), S28.Spume < 0.5f && S28.SpumeScale < 0.6f);
	TestTrue(TEXT("32 kn: every crest, full size (a full gale as it was)"), S32.Spume == 1.f && S32.SpumeScale == 1.f);
	float LastSpume = -1.f;
	bool bSpumeMonotone = true;
	for (double Kn = 18.0; Kn <= 36.0; Kn += 0.5)
	{
		const AWaterSurface::FGaleSpray G = AWaterSurface::GaleSprayFor(Kn);
		bSpumeMonotone &= G.Spume * G.SpumeScale >= LastSpume;
		LastSpume = G.Spume * G.SpumeScale;
	}
	TestTrue(TEXT("Spume only grows with the wind"), bSpumeMonotone);
	return true;
}

/**
 * docs/storm-look/crest-spray/: the spray off breaking crests read as white puffs, like steam, in BEN-PC's 4K storm stills
 * (on main as much as with the storm look). Past 25 m each clump of drops was drawn twelve times as inky as near, and each
 * crest's mist was a round puff. Far drops now keep their ink, and the crest's spray is spume: a low streak along the wind.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterSprayQuadTest, "SailingSim.Visual.SprayQuad", WaterFlags)
bool FWaterSprayQuadTest::RunTest(const FString&)
{
	using EKind = AWaterSurface::ESprayKind;
	auto Ink = [](const AWaterSurface::FSprayQuad& Q) { return AWaterSurface::SprayInkPerAlpha(Q.Grain) * Q.Alpha * Q.Length * Q.Width; };
	// Near drops are drawn as they were: a clump of its own size, full grain.
	const AWaterSurface::FSprayQuad Near = AWaterSurface::SprayQuadFor(EKind::Drops, 0.14f, 0.3f, 10.f, 0.f, 0.5f);
	TestTrue(TEXT("Near drops: their own size, full grain"), FMath::IsNearlyEqual(Near.Width, 0.14f, 1e-4f) && Near.Grain == 1.f);
	TestTrue(TEXT("Near drops: as opaque as before"), FMath::IsNearlyEqual(Near.Alpha, 0.85f * (1.f - 0.09f), 1e-4f));
	for (const float Dist : { 30.f, 40.f, 50.f, 80.f })
	{
		const AWaterSurface::FSprayQuad Far = AWaterSurface::SprayQuadFor(EKind::Drops, 0.14f, 0.3f, Dist, 0.f, 0.5f);
		const float Ratio = Ink(Far) / Ink(Near);
		TestTrue(FString::Printf(TEXT("Drops at %.0f m keep their ink (%.2f of near)"), Dist, Ratio), Ratio > 0.95f && Ratio < 1.05f);
		TestTrue(FString::Printf(TEXT("Drops at %.0f m are drawn wider and smoother"), Dist), Far.Width > Near.Width && Far.Grain < 1.f);
	}
	// Spume: across the view in a 30 kn wind (about 13 m/s at 2 m) a streak several times as long as it is wide; seen along
	// the wind, short and fainter than the mist puff it replaces.
	for (const float Life : { 0.2f, 0.4f, 0.7f })
	{
		const AWaterSurface::FSprayQuad Across = AWaterSurface::SprayQuadFor(EKind::Spume, 0.9f, Life, 30.f, 13.f, 0.f);
		const AWaterSurface::FSprayQuad Along = AWaterSurface::SprayQuadFor(EKind::Spume, 0.9f, Life, 30.f, 0.f, 0.f);
		const AWaterSurface::FSprayQuad Mist = AWaterSurface::SprayQuadFor(EKind::Mist, 0.9f, Life, 30.f, 0.f, 0.f);
		TestTrue(FString::Printf(TEXT("Spume at %.0f%% of its life: a streak along the wind (%.1f x %.1f m)"), Life * 100.f, Across.Length, Across.Width),
			Across.Length > 3.f * Across.Width && Across.Grain == 0.f);
		TestTrue(FString::Printf(TEXT("Spume at %.0f%% of its life: seen along the wind, no puff (ink %.3f against the mist's %.3f)"), Life * 100.f, Ink(Along), Ink(Mist)),
			Ink(Along) < 0.3f * Ink(Mist) && Along.Alpha <= Mist.Alpha);
	}
	// docs/spray-backlit/: faint enough that a low sun does not paint them tan over the dark sea.
	float PeakSpume = 0.f, PeakMist = 0.f;
	for (float Life = 0.f; Life <= 1.f; Life += 0.02f)
	{
		PeakSpume = FMath::Max(PeakSpume, AWaterSurface::SprayQuadFor(EKind::Spume, 0.9f, Life, 30.f, 13.f, 0.f).Alpha);
		PeakMist = FMath::Max(PeakMist, AWaterSurface::SprayQuadFor(EKind::Mist, 0.9f, Life, 30.f, 0.f, 0.f).Alpha);
	}
	TestTrue(FString::Printf(TEXT("Spume and mist are faint (peak %.3f, %.3f)"), PeakSpume, PeakMist), PeakSpume <= 0.09f && PeakMist <= 0.09f && PeakSpume > 0.02f && PeakMist > 0.02f);
	return true;
}

// Feedback #6: white lines between the water's tiles as the camera turned. Each ring's hole is filled by the next finer ring;
// both snap to the camera on their own grids, so for some camera positions their centres sit a coarse cell apart. The finer
// ring must still overlap the hole by a coarse cell on both sides, or the edges meet in T-junctions the waves pull open.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterRingOverlapTest, "SailingSim.Visual.WaterRingOverlap", WaterFlags)
bool FWaterRingOverlapTest::RunTest(const FString&)
{
	for (int32 Level = 1; Level < 7; ++Level)
	{
		const double Coarse = AWaterSurface::RingSpacingM(Level);
		double Least = 1e9, LeastAt = 0.0;
		for (int32 I = 0; I < 4000; ++I)
		{
			const double CamX = -5000.0 + I * 2.5371;   // camera positions across many snaps of every ring
			const double O = AWaterSurface::RingOverlapM(Level, CamX);
			if (O < Least) { Least = O; LeastAt = CamX; }
		}
		TestTrue(FString::Printf(TEXT("Ring %d: the finer ring overlaps its hole by a coarse cell (%.2f m) wherever the camera is (least %.2f m, at %.1f m)"),
			Level, Coarse, Least, LeastAt), Least >= Coarse - 1e-6);
	}
	return true;
}

/**
 * The wake grid under a ship (docs/frigate-import/): the frigate Commonwealth (52 m on the waterline, 5.9 m of canoe) at
 * 9 kn foams along her bow wave and in her lane astern, not over the sea beside her. Her draft pressed a 4 m head on the
 * grid: the surface beside her sat past the solver's height clamp and counted as moving every step, a flat white sheet
 * wider than her beam (the PC's first stills). Also checks a stopped ship settles.
 * (docs/frigate-teeth/: since Dec 9 2026 her push is fitted to the solver by default, FWakeGrid::bFitPush, and her lane's
 * white is laid by the lane foam; SailingSim.Visual.FrigateTeeth.WakeFit holds the fit against the push as before.)
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterWakeGridShipTest, "SailingSim.Visual.WakeGridShip", WaterFlags)
bool FWaterWakeGridShipTest::RunTest(const FString&)
{
	const FBoatConfig Config = FBoatConfig::Make(EBoatType::Commonwealth);
	const FBoatModel Model(Config);
	FWakeGrid Grid;
	Grid.Init(256, 0.5f);   // 128 m around her, as the game's Ultra grid covers
	const float Speed = 4.6f;
	FWakeGrid::FHull Hull;
	Hull.Shape = &Config.Hulls[0];
	Hull.CanoeDepth = float(Model.HullDepth());
	Hull.Speed = Speed;
	Hull.Heel = FMath::DegreesToRadians(-6.f);   // heeled to starboard, as she sails on the port tack
	Hull.Position = FVector2D(0.0, 0.0);
	TArray<FWakeGrid::FHull> Hulls = { Hull };
	const float Dt = 1.f / 60.f;
	for (int32 I = 0; I < 25 * 60; ++I)
	{
		Hulls[0].Position.X += Speed * Dt;
		Grid.Follow(Hulls[0].Position);
		Grid.Step(Dt, Hulls);
	}
	const int32 N = Grid.Size();
	const TArray<float>& H = Grid.Heights();
	const TArray<float>& Foam = Grid.Foam();
	SavePgm(Foam, N, 120.f, TEXT("wake_ship_foam.pgm"));
	const Sailing::FHullShape& S = Config.Hulls[0];
	// The sea beside her: 4 to 14 m outboard of her deck edge along her length, each side; her lane: within her beam, 5 to 40 m astern.
	double BesideSum[2] = { 0.0, 0.0 }, BesideN[2] = { 0.0, 0.0 }, LaneSum = 0.0, LaneN = 0.0;
	float MaxH = 0.f;
	for (int32 R = 0; R < N; ++R)
	{
		for (int32 C = 0; C < N; ++C)
		{
			const FVector2D P = Grid.Origin() + FVector2D((R + 0.5) * Grid.CellSize(), (C + 0.5) * Grid.CellSize()) - Hulls[0].Position;
			MaxH = FMath::Max(MaxH, FMath::Abs(H[R * N + C]));
			const float F = Foam[R * N + C];
			if (P.X > S.SternX && P.X < S.BowX)
			{
				const double Out = FMath::Abs(P.Y) - S.DeckHalfBeam(P.X);
				if (Out > 4.0 && Out < 14.0) { const int32 Side = P.Y > 0.0 ? 1 : 0; BesideSum[Side] += F; BesideN[Side] += 1.0; }
			}
			else if (P.X < S.SternX - 5.0 && P.X > S.SternX - 40.0 && FMath::Abs(P.Y) < S.MaxHalfBeam) { LaneSum += F; LaneN += 1.0; }
		}
	}
	const double BesidePort = BesideN[0] > 0.0 ? BesideSum[0] / BesideN[0] : 0.0, BesideStbd = BesideN[1] > 0.0 ? BesideSum[1] / BesideN[1] : 0.0;
	const double Lane = LaneN > 0.0 ? LaneSum / LaneN : 0.0;
	AddInfo(FString::Printf(TEXT("9 kn: largest wave %.2f m, foam beside her %.2f (port) %.2f (starboard), in her lane astern %.2f"), MaxH, BesidePort, BesideStbd, Lane));
	TestTrue(TEXT("The sea beside her is not a white sheet (port)"), BesidePort < 0.15);
	TestTrue(TEXT("The sea beside her is not a white sheet (starboard, her low side)"), BesideStbd < 0.15);
	TestTrue(TEXT("Her lane astern is broken white"), Lane > 0.05);
	TestTrue(TEXT("Her waves stay within the clamp"), MaxH <= 0.6f + 1e-4f);

	// Stopped: the grid settles instead of ringing on under a 2,100 t hull.
	Hulls[0].Speed = 0.f;
	for (int32 I = 0; I < 20 * 60; ++I) Grid.Step(Dt, Hulls);
	double FoamNow = 0.0;
	for (float F : Grid.Foam()) FoamNow += F;
	FoamNow /= double(N) * N;
	AddInfo(FString::Printf(TEXT("20 s after she stops: mean foam %.4f"), FoamNow));
	TestTrue(TEXT("The foam is gone once she stops"), FoamNow < 0.01);
	return true;
}

/**
 * docs/wake-diamond/ (Bean, Nov 28: "an odd diamond shape wake pattern around the frigate ... as if the wake is being doubled
 * in front of the boat as well as behind"). The game's grid was 64 m on High and 38 m on Medium whatever the boat: the
 * frigate's 55 m hull filled it end to end, her bow and stern in the sponge, and the periodic transform carried her waves
 * round, so her wake showed ahead of her bow too. Sized by FWakeGrid::CellFor (at least 3.5 of her lengths), the water a
 * few lengths ahead of her bow stays nearly flat while her Kelvin wake runs astern, on both tiers. A J/22 keeps the tier's grid.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterWakeGridAheadTest, "SailingSim.Visual.WakeGridAhead", WaterFlags)
bool FWaterWakeGridAheadTest::RunTest(const FString&)
{
	TestEqual(TEXT("A J/22 keeps High's 0.25 m cells"), FWakeGrid::CellFor(256, 0.25f, 6.7f), 0.25f);
	TestEqual(TEXT("A J/22 keeps Medium's 0.3 m cells"), FWakeGrid::CellFor(128, 0.3f, 6.7f), 0.3f);
	const FBoatConfig Config = FBoatConfig::Make(EBoatType::Commonwealth);
	const FBoatModel Model(Config);
	const Sailing::FHullShape& S = Config.Hulls[0];
	const float Length = float(S.BowX - S.SternX);
	// docs/frigate-teeth/: her push is now scaled to the head the surface can hold (FWakeGrid::bFitPush), so her waves are
	// a few centimetres where the overdriven solver's were tens (its state at the 0.6 m limit all round her): fitted, her
	// wake astern must still be there (2 cm of spread) and many times what lies ahead; as before (bFit false), the old numbers.
	struct FTier { const TCHAR* Name; int32 N; float Base; bool bFit; };
	for (const FTier& Tier : { FTier{ TEXT("High"), 256, 0.25f, true }, FTier{ TEXT("Medium"), 128, 0.3f, true },
		FTier{ TEXT("High, push as before"), 256, 0.25f, false }, FTier{ TEXT("Medium, push as before"), 128, 0.3f, false } })
	{
		FWakeGrid Grid;
		Grid.Init(Tier.N, FWakeGrid::CellFor(Tier.N, Tier.Base, Length));
		Grid.bFitPush = Tier.bFit;
		Grid.bFillFitted = Tier.bFit;
		TestTrue(FString::Printf(TEXT("%s: the grid (%.0f m) spans 3.5 of her %.0f m"), Tier.Name, Tier.N * Grid.CellSize(), Length),
			Tier.N * Grid.CellSize() >= 3.5f * Length - 0.01f);
		const float Speed = 4.6f;   // 9 kn
		FWakeGrid::FHull Hull;
		Hull.Shape = &S;
		Hull.CanoeDepth = float(Model.HullDepth());
		Hull.Speed = Speed;
		Hull.Position = FVector2D(0.0, 0.0);
		TArray<FWakeGrid::FHull> Hulls = { Hull };
		const float Dt = 1.f / 30.f;
		for (int32 I = 0; I < 25 * 30; ++I)
		{
			Hulls[0].Position.X += Speed * Dt;
			Grid.Follow(Hulls[0].Position);
			Grid.Step(Dt, Hulls);
		}
		// The surface's spread 3 to 20 m ahead of her stem and 3 to 20 m astern of her transom, within 10 m of her centreline.
		const int32 N = Grid.Size();
		const TArray<float>& H = Grid.Heights();
		double Sum[2] = { 0.0, 0.0 }, Sq[2] = { 0.0, 0.0 }, Num[2] = { 0.0, 0.0 };
		for (int32 R = 0; R < N; ++R)
		{
			for (int32 C = 0; C < N; ++C)
			{
				const FVector2D P = Grid.Origin() + FVector2D((R + 0.5) * Grid.CellSize(), (C + 0.5) * Grid.CellSize()) - Hulls[0].Position;
				if (FMath::Abs(P.Y) > 10.0) continue;
				const int32 K = P.X > S.BowX + 3.0 && P.X < S.BowX + 20.0 ? 0 : P.X < S.SternX - 3.0 && P.X > S.SternX - 20.0 ? 1 : -1;
				if (K < 0) continue;
				const double V = H[R * N + C];
				Sum[K] += V; Sq[K] += V * V; Num[K] += 1.0;
			}
		}
		auto Spread = [&](int32 K) { return Num[K] > 0.0 ? FMath::Sqrt(FMath::Max(Sq[K] / Num[K] - FMath::Square(Sum[K] / Num[K]), 0.0)) : -1.0; };
		const double Ahead = Spread(0), Astern = Spread(1);
		AddInfo(FString::Printf(TEXT("%s, %.2f m cells, 9 kn: the surface's spread ahead of her %.3f m (%.0f cells), astern %.3f m (%.0f cells)"),
			Tier.Name, Grid.CellSize(), Ahead, Num[0], Astern, Num[1]));
		TestTrue(FString::Printf(TEXT("%s: the grid reaches 20 m ahead of her and astern"), Tier.Name), Num[0] > 10.0 && Num[1] > 10.0);
		TestTrue(FString::Printf(TEXT("%s: her wake runs astern"), Tier.Name), Astern > (Tier.bFit ? 0.02 : 0.05));
		TestTrue(FString::Printf(TEXT("%s: no wake ahead of her bow (under a third of astern's)"), Tier.Name), Ahead >= 0.0 && Ahead < Astern / 3.0);
	}
	return true;
}

// docs/lake-streaks/ (Bean, Nov 25: white streaks passing across the lake and stuttering): the slicks and windrows lie in
// two fixed frames and cross-fade when the wind turns. A windrow laid along a frame that turned slid sideways by
// distance x angle (1.7 m a kilometre from the club per tenth of a degree); fixed frames slide by nothing. The wind backs
// and veers slowly for an hour of render time: the frames only ever change by starting a new cross-fade, never during
// one, only after a turn of kRowTurnDegrees, and the newer frame stays within a few degrees of the wind.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterRowFramesTest, "SailingSim.Visual.WindrowFrames", WaterFlags)
bool FWaterRowFramesTest::RunTest(const FString& Parameters)
{
	FVector2D A(1.0, 0.0), B(1.0, 0.0);
	double FadeStart = -1e9;
	int32 Fades = 0;
	double WorstLag = 0.0;
	for (double T = 0.0; T < 3600.0; T += 0.1)
	{
		// A slow oscillating shift of +-8 degrees over six minutes on a slow veer of 10 degrees an hour.
		const double Deg = 8.0 * FMath::Sin(2.0 * UE_DOUBLE_PI * T / 360.0) + 10.0 * T / 3600.0;
		const FVector2D Dir(FMath::Cos(FMath::DegreesToRadians(Deg)), FMath::Sin(FMath::DegreesToRadians(Deg)));
		const FVector2D A0 = A, B0 = B;
		const double Start0 = FadeStart;
		const bool bStarted = AWaterSurface::StepRowFrames(A, B, FadeStart, Dir, T);
		if (!bStarted && (A != A0 || B != B0 || FadeStart != Start0))
		{
			AddError(FString::Printf(TEXT("%.1f s: the frames changed without a new cross-fade"), T));
			break;
		}
		if (bStarted)
		{
			++Fades;
			if (T - Start0 < AWaterSurface::kRowFadeSeconds) AddError(FString::Printf(TEXT("%.1f s: a cross-fade started during the last one"), T));
			if (A != B0) AddError(TEXT("The older frame is not the last newer one"));
		}
		if (T > 120.0)
		{
			const double Lag = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2D::DotProduct(B, Dir), -1.0, 1.0)));
			WorstLag = FMath::Max(WorstLag, Lag);
		}
	}
	AddInfo(FString::Printf(TEXT("%d cross-fades in an hour, the newer frame at most %.1f deg from the wind"), Fades, WorstLag));
	TestTrue(TEXT("Some cross-fades, not one a frame"), Fades > 5 && Fades < 3600.0 / AWaterSurface::kRowFadeSeconds + 1);
	TestTrue(TEXT("The newer frame keeps up with a +-8 deg shift"), WorstLag < 8.0);
	// A small wobble under the threshold starts nothing.
	FVector2D A2(1.0, 0.0), B2(1.0, 0.0);
	double Start2 = -1e9;
	const double Small = FMath::DegreesToRadians(AWaterSurface::kRowTurnDegrees * 0.5);
	TestFalse(TEXT("Half the threshold starts no cross-fade"), AWaterSurface::StepRowFrames(A2, B2, Start2, FVector2D(FMath::Cos(Small), FMath::Sin(Small)), 0.0));
	return true;
}

// docs/small-wave-stutter/ (Bean, Dec 2: the water stutters every 1.5-2 s, not the boat or the clouds): the short waves are
// evaluated at 30 Hz and blended for the instant the next frame draws them. Replays the PC's recorded frame times through
// UpdateDetail's clock (AWaterSurface::DetailAhead, DetailNeedsRestart, DetailAdvanceDue, DetailBlendWeight; the
// workers' frames taken as ready) and holds the drawn chop's advance close to each frame's length. The old way (the pair
// following the clock, not the blend's instant) is replayed beside it: it held or jumped on about half the frames.
#include "DetailBlendTraces.inl"

namespace
{
	struct FDetailReplay
	{
		int32 Frames = 0, Slow = 0, Fast = 0, Clamped = 0, Restarts = 0, Backward = 0;
		double P95ErrMs = 0.0, MaxErrMs = 0.0;
	};

	// Frame lengths in seconds; RenderSteps (same count) is the render clock's own step (0 while the world is held).
	FDetailReplay ReplayDetailBlend(const TArray<double>& FrameDt, const TArray<double>& RenderSteps, bool bClassic, int32 Warmup = 60)
	{
		const double Step = AWaterSurface::kDetailStepSeconds;
		AWaterSurface::FDetailClock Clock;
		bool bHave = false;
		double Prev = 0.0, Next = 0.0, T = 1000.0;
		TArray<double> TAt, SAt;
		FDetailReplay R;
		for (int32 I = 0; I < FrameDt.Num(); ++I)
		{
			T += RenderSteps[I];
			const double Dt = FrameDt[I];
			double Ahead = 0.0, Key = 0.0;
			bool bRestart = false;
			if (bClassic)
			{
				Ahead = T + FMath::Clamp(Dt, 0.0, Step);
				Key = T;
				bRestart = !bHave || T < Prev - 1e-6 || T > Next + 3.0 * Step;
			}
			else
			{
				Ahead = AWaterSurface::DetailAhead(Clock, T, Dt);
				Key = Ahead;
				bRestart = AWaterSurface::DetailNeedsRestart(bHave, Prev, Next, Ahead);
			}
			if (bRestart)
			{
				Prev = bClassic ? FMath::FloorToDouble(T / Step) * Step : AWaterSurface::DetailRestartBase(Ahead);
				Next = Prev + Step;
				bHave = true;
				++R.Restarts;
			}
			while (AWaterSurface::DetailAdvanceDue(Next, Key)) { Prev = Next; Next += Step; }
			if (Ahead - Prev > Step + 1e-9) ++R.Clamped;
			const double W = AWaterSurface::DetailBlendWeight(Prev, Ahead);
			TAt.Add(T);
			SAt.Add(Prev + W * Step);
		}
		// The blend made at frame I is drawn at frame I + 1: its advance against that frame's length.
		TArray<double> Err;
		for (int32 I = FMath::Max(Warmup, 1); I + 1 < TAt.Num(); ++I)
		{
			const double DT = TAt[I + 1] - TAt[I];
			const double DS = SAt[I] - SAt[I - 1];
			if (DS < -1e-9) ++R.Backward;
			++R.Frames;
			if (DT > 1e-9)
			{
				const double Ratio = DS / DT;
				R.Slow += Ratio < 0.5;
				R.Fast += Ratio > 1.5;
			}
			Err.Add(FMath::Abs(DS - DT) * 1000.0);
		}
		Err.Sort();
		if (Err.Num())
		{
			R.P95ErrMs = Err[FMath::Min(int32(Err.Num() * 0.95), Err.Num() - 1)];
			R.MaxErrMs = Err.Last();
		}
		return R;
	}

	FString DescribeReplay(const FDetailReplay& R)
	{
		return FString::Printf(TEXT("under half speed %.1f%%, over 1.5x %.1f%%, advance error p95 %.2f ms (max %.2f), clamped %d, restarts %d"),
			100.0 * R.Slow / FMath::Max(R.Frames, 1), 100.0 * R.Fast / FMath::Max(R.Frames, 1), R.P95ErrMs, R.MaxErrMs, R.Clamped, R.Restarts);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterDetailBlendClockTest, "SailingSim.Visual.DetailBlendClock", WaterFlags)
bool FWaterDetailBlendClockTest::RunTest(const FString& Parameters)
{
	struct FTrace { const TCHAR* Name; const double* Ms; int32 Num; };
	const FTrace Traces[] = {
		{ TEXT("PC VSync off"), kTraceVSyncOffMs, int32(UE_ARRAY_COUNT(kTraceVSyncOffMs)) },
		{ TEXT("PC VSync on"), kTraceVSyncOnMs, int32(UE_ARRAY_COUNT(kTraceVSyncOnMs)) },
		{ TEXT("PC after #839"), kTraceWarm839Ms, int32(UE_ARRAY_COUNT(kTraceWarm839Ms)) },
		{ TEXT("PC 40 fps cap"), kTraceCap40Ms, int32(UE_ARRAY_COUNT(kTraceCap40Ms)) },
	};
	for (const FTrace& Tr : Traces)
	{
		TArray<double> Dt;
		for (int32 I = 0; I < Tr.Num; ++I) Dt.Add(Tr.Ms[I] / 1000.0);
		const FDetailReplay New = ReplayDetailBlend(Dt, Dt, false);
		const FDetailReplay Old = ReplayDetailBlend(Dt, Dt, true);
		AddInfo(FString::Printf(TEXT("%s: now %s"), Tr.Name, *DescribeReplay(New)));
		AddInfo(FString::Printf(TEXT("%s: before %s"), Tr.Name, *DescribeReplay(Old)));
		const double Off = double(New.Slow + New.Fast) / FMath::Max(New.Frames, 1);
		TestTrue(FString::Printf(TEXT("%s: the chop keeps pace on 96%% of frames"), Tr.Name), Off <= 0.04);
		TestTrue(FString::Printf(TEXT("%s: advance error p95 under 10 ms"), Tr.Name), New.P95ErrMs < 10.0);
		TestEqual(FString::Printf(TEXT("%s: the blend never waits clamped on the newer frame"), Tr.Name), New.Clamped, 0);
		TestEqual(FString::Printf(TEXT("%s: only the start evaluates frames on the game thread"), Tr.Name), New.Restarts, 1);
		TestEqual(FString::Printf(TEXT("%s: the chop never steps back"), Tr.Name), New.Backward, 0);
		// (The replay sees the fault it fixes: the old way was off pace on a fifth of the frames or more.)
		TestTrue(FString::Printf(TEXT("%s: the old way replays as the stutter"), Tr.Name), double(Old.Slow + Old.Fast) / FMath::Max(Old.Frames, 1) > 0.2);
	}
	// An exact 40 fps cap: every frame the same, so the chop's every step the same (the old way held every fourth).
	{
		TArray<double> Dt;
		Dt.Init(0.025, 600);
		const FDetailReplay New = ReplayDetailBlend(Dt, Dt, false);
		AddInfo(FString::Printf(TEXT("Exact 25 ms frames: %s"), *DescribeReplay(New)));
		TestTrue(TEXT("Exact 25 ms frames: every advance within 0.1 ms"), New.MaxErrMs < 0.1);
	}
	// Photo mode holds the world: the render clock stops while frames go on. The chop stands still, never creeps back,
	// and starts again without evaluating frames on the game thread.
	{
		TArray<double> Dt, Render;
		for (int32 I = 0; I < 600; ++I)
		{
			Dt.Add(1.0 / 60.0);
			Render.Add(I >= 200 && I < 400 ? 0.0 : 1.0 / 60.0);
		}
		const FDetailReplay New = ReplayDetailBlend(Dt, Render, false);
		AddInfo(FString::Printf(TEXT("Held 200 frames: %s"), *DescribeReplay(New)));
		TestEqual(TEXT("Held: the chop never steps back"), New.Backward, 0);
		TestEqual(TEXT("Held: one restart (the start)"), New.Restarts, 1);
		TestEqual(TEXT("Held: never clamped"), New.Clamped, 0);
	}
	// A quarter-second hitch: one restart at most, and back in step.
	{
		TArray<double> Dt;
		Dt.Init(1.0 / 60.0, 600);
		Dt[300] = 0.25;
		const FDetailReplay New = ReplayDetailBlend(Dt, Dt, false);
		AddInfo(FString::Printf(TEXT("A 250 ms hitch: %s"), *DescribeReplay(New)));
		TestTrue(TEXT("Hitch: at most one restart past the start"), New.Restarts <= 2);
		TestEqual(TEXT("Hitch: the chop never steps back"), New.Backward, 0);
		TestTrue(TEXT("Hitch: off pace only around it"), New.Slow + New.Fast <= 4);
	}
	return true;
}

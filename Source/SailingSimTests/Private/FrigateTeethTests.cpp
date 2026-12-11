#include "Misc/AutomationTest.h"
#include "BoatModel.h"
#include "BowSheet.h"
#include "FoamMemory.h"
#include "HullClip.h"
#include "WakeGrid.h"
#include "WaterSurface.h"

#include <cmath>
#include <vector>

using namespace Sailing;

/**
 * docs/frigate-teeth/ (Bean, Dec 9 2026: "the waves along the side of the frigate ... look like teeth running along it at
 * many angles", and the water and her wake stutter at her zoom). Five fixes, each behind its own switch; these tests hold
 * each one to what it is for, and hold the boats it must not touch to what they were.
 */
namespace
{
	constexpr EAutomationTestFlags TeethFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** A boat sailed straight through the wake grid, and what the water beside her did. */
	struct FWakeRun
	{
		float Largest = 0.f;      // the largest height in the solver's state (m)
		float LargestDrawn = 0.f; // ... and in the wake as drawn
		float AtLimit = 0.f;      // the share of cells 0.5 to 8 m off her deck edge, along her length, within 1 cm of the 0.6 m limit
		float BowCrest = 0.f;     // the highest water 0.3 to 3 m off her side over her forward 8 m (m)
		float SkinStep = 0.f;     // the largest step in the drawn height across her deck edge, two cells apart (m)
		float Lane = 0.f;         // the mean foam within her beam, 5 to 40 m astern
		float Beside = 0.f;       // the mean foam 4 to 14 m off her deck edge (the worse side)
		TArray<float> Heights, Foam;
	};

	FWakeRun SailWake(EBoatType Type, bool bFit, int32 N, float BaseCell, float Speed, float HeelDeg, float Seconds)
	{
		const FBoatConfig Config = FBoatConfig::Make(Type);
		const FBoatModel Model(Config);
		const FHullShape& S = Config.Hulls[0];
		FWakeGrid Grid;
		Grid.Init(N, FWakeGrid::CellFor(N, BaseCell, float(S.BowX - S.SternX)));
		Grid.bFitPush = bFit;
		Grid.bFillFitted = bFit;
		TArray<FWakeGrid::FHull> Hulls;
		for (const FHullShape& Shape : Config.Hulls)
		{
			FWakeGrid::FHull Hull;
			Hull.Shape = &Shape;
			Hull.CanoeDepth = float(Model.HullDepth());
			Hull.Speed = Speed;
			Hull.Heel = FMath::DegreesToRadians(HeelDeg);
			Hull.Position = FVector2D(0.0, 0.0);
			Hulls.Add(Hull);
		}
		const float Dt = FWakeGrid::kStepSeconds;
		const int32 StepCount = FMath::RoundToInt(Seconds / Dt);
		for (int32 I = 0; I < StepCount; ++I)
		{
			for (FWakeGrid::FHull& Hull : Hulls) Hull.Position.X += Speed * Dt;
			Grid.Follow(Hulls[0].Position);
			Grid.Step(Dt, Hulls);
		}
		FWakeRun Out;
		const TArray<float>& H = Grid.Heights();
		const TArray<float>& Foam = Grid.Foam();
		double BesideSum[2] = { 0.0, 0.0 }, BesideN[2] = { 0.0, 0.0 }, LaneSum = 0.0, LaneN = 0.0, Near = 0.0, NearAtLimit = 0.0;
		for (int32 R = 0; R < N; ++R)
		{
			for (int32 C = 0; C < N; ++C)
			{
				const FVector2D P = Grid.Origin() + FVector2D((R + 0.5) * Grid.CellSize(), (C + 0.5) * Grid.CellSize()) - Hulls[0].Position;
				const float Height = H[R * N + C], Drawn = Grid.DrawnHeight(R * N + C);
				Out.Largest = FMath::Max(Out.Largest, FMath::Abs(Height));
				Out.LargestDrawn = FMath::Max(Out.LargestDrawn, FMath::Abs(Drawn));
				const float F = Foam[R * N + C];
				if (P.X > S.SternX && P.X < S.BowX)
				{
					const double Off = FMath::Abs(P.Y - S.CenterY) - S.DeckHalfBeam(P.X);
					if (Off > 4.0 && Off < 14.0) { const int32 Side = P.Y > 0.0 ? 1 : 0; BesideSum[Side] += F; BesideN[Side] += 1.0; }
					if (Off > 0.5 && Off < 8.0) { Near += 1.0; if (FMath::Abs(Height) > 0.59f) NearAtLimit += 1.0; }
					if (Off > 0.3 && Off < 3.0 && P.X > S.BowX - 8.0) Out.BowCrest = FMath::Max(Out.BowCrest, Height);
					if (Off > -1.5 * Grid.CellSize() && Off < 0.0 && C + 2 < N && C >= 2 && P.X > S.SternX + 5.0 && P.X < S.BowX - 5.0)
					{
						const int32 Outboard = P.Y > 0.0 ? C + 2 : C - 2;
						Out.SkinStep = FMath::Max(Out.SkinStep, FMath::Abs(Drawn - Grid.DrawnHeight(R * N + Outboard)));
					}
				}
				else if (P.X < S.SternX - 5.0 && P.X > S.SternX - 40.0 && FMath::Abs(P.Y) < S.MaxHalfBeam) { LaneSum += F; LaneN += 1.0; }
			}
		}
		Out.Beside = float(FMath::Max(BesideN[0] > 0.0 ? BesideSum[0] / BesideN[0] : 0.0, BesideN[1] > 0.0 ? BesideSum[1] / BesideN[1] : 0.0));
		Out.Lane = float(LaneN > 0.0 ? LaneSum / LaneN : 0.0);
		Out.AtLimit = float(Near > 0.0 ? NearAtLimit / Near : 0.0);
		Out.Heights = H;
		Out.Foam = Foam;
		return Out;
	}

	bool SameFloats(const TArray<float>& A, const TArray<float>& B)
	{
		if (A.Num() != B.Num()) return false;
		for (int32 I = 0; I < A.Num(); ++I)
		{
			if (A[I] != B[I]) return false;
		}
		return true;
	}
}

/**
 * P1 and P2 (FWakeGrid::bFitPush, bFillFitted). The frigate's 2.3 m of counted draft pressed a 1.6 m head on a solver whose
 * state is held within 0.6 m: 85% of the cells beside her sat at the limit, a raised shelf with a 1.2 m step at her skin.
 * Fitted, her push is scaled to the head the surface can hold: nothing beside her is at the limit, her bow wave is a wave,
 * the drawn wake is level across her skin and her lane astern is still white. The boats the fit does not reach (the J/22,
 * the Hobie 16's two hulls) come out bit for bit as they were.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFrigateTeethWakeFitTest, "SailingSim.Visual.FrigateTeeth.WakeFit", TeethFlags)
bool FFrigateTeethWakeFitTest::RunTest(const FString&)
{
	const float J22Depth = float(FBoatModel(FBoatConfig::Make(EBoatType::J22)).HullDepth());
	const float FrigateDepth = float(FBoatModel(FBoatConfig::Make(EBoatType::Commonwealth)).HullDepth());
	AddInfo(FString::Printf(TEXT("Fit scale: J/22 %.3f (canoe %.2f m), frigate %.3f (canoe %.2f m)"), FWakeGrid::FitScale(J22Depth), J22Depth,
		FWakeGrid::FitScale(FrigateDepth), FrigateDepth));
	TestTrue(TEXT("The J/22's push is not scaled"), FWakeGrid::FitScale(J22Depth) == 1.f);
	TestTrue(TEXT("The frigate's push is scaled well down"), FWakeGrid::FitScale(FrigateDepth) < 0.25f);
	TestTrue(TEXT("The J/22 counts as a shallow hull, the frigate as a deep one"), FWakeGrid::FitDepth(J22Depth) == 0.f && FWakeGrid::FitDepth(FrigateDepth) == 1.f);

	// The frigate at 9 kn, heeled 6 degrees, 25 s: as SailingSim.Visual.WakeGridShip sails her.
	const FWakeRun Classic = SailWake(EBoatType::Commonwealth, false, 256, 0.5f, 4.6f, -6.f, 25.f);
	const FWakeRun Fit = SailWake(EBoatType::Commonwealth, true, 256, 0.5f, 4.6f, -6.f, 25.f);
	AddInfo(FString::Printf(TEXT("Frigate, as before: largest %.2f m, at the limit beside her %.0f%%, bow crest %.2f m, step at her skin %.2f m, lane foam %.2f"),
		Classic.Largest, 100.f * Classic.AtLimit, Classic.BowCrest, Classic.SkinStep, Classic.Lane));
	AddInfo(FString::Printf(TEXT("Frigate, fitted: largest %.2f m (drawn %.2f), at the limit beside her %.1f%%, bow crest %.2f m, step at her skin %.2f m, lane foam %.2f, foam beside %.2f"),
		Fit.Largest, Fit.LargestDrawn, 100.f * Fit.AtLimit, Fit.BowCrest, Fit.SkinStep, Fit.Lane, Fit.Beside));
	TestTrue(TEXT("As before, most of the water beside her sat at the limit (the shelf this fixes)"), Classic.AtLimit > 0.5f);
	TestTrue(TEXT("As before, the drawn wake stepped a metre at her skin"), Classic.SkinStep > 0.9f);
	TestTrue(TEXT("Fitted, almost none of the water beside her is at the limit"), Fit.AtLimit < 0.02f);
	TestTrue(TEXT("Fitted, her bow wave is a wave: a few centimetres to a third of a metre"), Fit.BowCrest > 0.03f && Fit.BowCrest < 0.35f);
	TestTrue(TEXT("Fitted, the drawn wake is nearly level across her skin"), Fit.SkinStep < 0.3f);
	TestTrue(TEXT("Fitted, the drawn wake stays under the limit"), Fit.LargestDrawn <= 0.6f + 1e-4f);
	TestTrue(TEXT("Fitted, her lane astern is still white"), Fit.Lane > 0.25f);
	TestTrue(TEXT("Fitted, the sea beside her is not a white sheet"), Fit.Beside < 0.15f);

	// The boats the fit does not reach: the same heights and foam, bit for bit, with the switch on and off.
	const EBoatType Small[] = { EBoatType::J22, EBoatType::Hobie16 };
	for (const EBoatType Type : Small)
	{
		const FWakeRun Off = SailWake(Type, false, 128, 0.2f, 3.f, -20.f, 8.f), On = SailWake(Type, true, 128, 0.2f, 3.f, -20.f, 8.f);
		TestTrue(FString::Printf(TEXT("%hs: the wake's heights are the same with the fit on and off"), BoatTypeName(Type)), SameFloats(Off.Heights, On.Heights));
		TestTrue(FString::Printf(TEXT("%hs: the wake's foam is the same with the fit on and off"), BoatTypeName(Type)), SameFloats(Off.Foam, On.Foam));
		TestTrue(FString::Printf(TEXT("%hs: nothing is filled under her"), BoatTypeName(Type)), Off.LargestDrawn == On.LargestDrawn && On.LargestDrawn == On.Largest);
	}
	return true;
}

namespace
{
	/** The water mesh's rings about a camera (m, from the boat's origin), as AWaterSurface::Tick places them. */
	std::vector<FHullClipMap::FMeshRing> RingsAbout(double CamX, double CamY, double OriginX, double OriginY, std::vector<FVector2D>* OutCenters = nullptr)
	{
		std::vector<FHullClipMap::FMeshRing> Rings;
		for (int32 Level = 0; Level < 6; ++Level)
		{
			const double Snap = double(AWaterSurface::RingSnapM(Level));
			const FVector2D Center(FMath::GridSnap(CamX, Snap), FMath::GridSnap(CamY, Snap));
			FHullClipMap::FMeshRing Ring;
			Ring.CenterX = Center.X - OriginX;
			Ring.CenterY = Center.Y - OriginY;
			Ring.Spacing = double(AWaterSurface::RingSpacingM(Level));
			Ring.HoleHalf = AWaterSurface::RingHoleQuads(Level) * Ring.Spacing;
			Rings.push_back(Ring);
			if (OutCenters) OutCenters->push_back(Center);
		}
		return Rings;
	}

	/** The share of mesh vertices that drop under her and have a neighbour (one square away, diagonals too) outside her
	 *  waterline: each is a notch in the sea beside her. Counted over every ring's own vertices where that ring draws. */
	struct FNotches
	{
		int32 Dropped = 0, Showing = 0;
		double Deepest = 0.0;
	};

	FNotches CountNotches(const FHullClipMap& Built, const FHullClipMap& Used, const FHullShape& Hull, double Depth, double HeadingDeg, double CamX, double CamY)
	{
		const double Psi = FMath::DegreesToRadians(HeadingDeg);
		const double Cs = FMath::Cos(Psi), Sn = FMath::Sin(Psi);
		const double OriginX = 0.37, OriginY = 0.71;   // her origin off the lattice
		std::vector<FVector2D> Centers;
		RingsAbout(CamX, CamY, OriginX, OriginY, &Centers);
		auto Body = [&](double Wx, double Wy) { const double Qx = Wx - OriginX, Qy = Wy - OriginY; return FVector2D(Qx * Cs + Qy * Sn, -Qx * Sn + Qy * Cs); };
		auto DropAt = [&](double Wx, double Wy) { const FVector2D B = Body(Wx, Wy); return Used.Drop(B.X, B.Y, 0.0, 1.0); };
		auto Outside = [&](double Wx, double Wy)
		{
			const FVector2D B = Body(Wx, Wy);
			if (B.X <= Hull.SternX || B.X >= Hull.BowX || FMath::Abs(B.Y - Hull.CenterY) >= Hull.DeckHalfBeam(B.X)) return true;
			return Hull.BottomZ(B.X, B.Y - Hull.CenterY, Depth) >= 0.0;
		};
		FNotches Out;
		const double Reach = 0.5 * FMath::Sqrt(Built.SizeX * Built.SizeX + Built.SizeY * Built.SizeY) + 4.0;
		for (int32 Level = 0; Level < int32(Centers.size()); ++Level)
		{
			const double Sp = double(AWaterSurface::RingSpacingM(Level));
			const double Half = 0.5 * AWaterSurface::RingQuads() * Sp, Hole = AWaterSurface::RingHoleQuads(Level) * Sp;
			const int32 Count = FMath::CeilToInt(Reach / Sp);
			const FVector2D Mid(FMath::GridSnap(OriginX, Sp), FMath::GridSnap(OriginY, Sp));
			for (int32 A = -Count; A <= Count; ++A)
			{
				for (int32 B = -Count; B <= Count; ++B)
				{
					// (The ring's lattice passes through its centre, which is a whole number of squares from Mid.)
					const double Wx = Mid.X + A * Sp, Wy = Mid.Y + B * Sp;
					const double Dn = FMath::Max(FMath::Abs(Wx - Centers[Level].X), FMath::Abs(Wy - Centers[Level].Y));
					if (Dn > Half || Dn < Hole) continue;
					const double Drop = DropAt(Wx, Wy);
					if (Drop < 0.05) continue;
					++Out.Dropped;
					bool bShows = false;
					for (int32 Da = -1; Da <= 1; ++Da)
					{
						for (int32 Db = -1; Db <= 1; ++Db) bShows = bShows || Outside(Wx + Da * Sp, Wy + Db * Sp);
					}
					if (bShows)
					{
						++Out.Showing;
						Out.Deepest = FMath::Max(Out.Deepest, Drop);
					}
				}
			}
		}
		return Out;
	}
}

/**
 * P3 (FHullClipMap::Fitted). The clip drops the sea under her bottom at the mesh's vertices; on the 1 and 2 m squares a
 * ship is watched on, a vertex just inside her skin drops 1.7 m beside a neighbour that stays on the sea: a notch a
 * square. Fitted, no vertex that drops has a neighbour outside her waterline, from any of the cameras she is watched
 * from; a boat under 20 m is not fitted at all; aboard, the finest squares keep the map as built; and the margins the
 * waterline foam reads are untouched.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFrigateTeethHullClipFitTest, "SailingSim.Visual.FrigateTeeth.HullClipFit", TeethFlags)
bool FFrigateTeethHullClipFitTest::RunTest(const FString&)
{
	TestTrue(TEXT("The frigate is fitted"), FHullClipMap::FitsMesh(FBoatConfig::Make(EBoatType::Commonwealth).Hulls));
	TestTrue(TEXT("Bluebonnet is fitted"), FHullClipMap::FitsMesh(FBoatConfig::Make(EBoatType::Bluebonnet).Hulls));
	TestFalse(TEXT("The J/22 is not fitted"), FHullClipMap::FitsMesh(FBoatConfig::Make(EBoatType::J22).Hulls));
	TestFalse(TEXT("The Lagoon 42 is not fitted"), FHullClipMap::FitsMesh(FBoatConfig::Make(EBoatType::Lagoon42).Hulls));
	TestFalse(TEXT("The Catalina 30 is not fitted"), FHullClipMap::FitsMesh(FBoatConfig::Make(EBoatType::Catalina30).Hulls));
	TestTrue(TEXT("No margin under the finest squares aboard"), FHullClipMap::FitMargin(0.5, 0.5, true) == 0.0);
	TestTrue(TEXT("One and a half squares under the coarser ones"), FHullClipMap::FitMargin(2.0, 0.5, true) == 3.0 && FHullClipMap::FitMargin(0.5, 0.5, false) == 0.75);

	const FBoatConfig Config = FBoatConfig::Make(EBoatType::Commonwealth);
	const FBoatModel Model(Config);
	const FHullShape& Hull = Config.Hulls[0];
	const double Depth = Model.HullDepth();
	FHullClipMap Built;
	Built.Build(Config.Hulls, Depth);

	// No margins: the map as built, float for float.
	const std::vector<float> None(size_t(FHullClipMap::BlockCols) * FHullClipMap::BlockRows, 0.f);
	TestTrue(TEXT("With no margins the fitted map is the map as built"), Built.Fitted(None).Pixels() == Built.Pixels());

	// Aboard (a camera at her wheel): the finest squares all along her keep the map as built.
	{
		const FVector2D Wheel(Hull.SternX + 6.0, 0.0);
		TestTrue(TEXT("A camera over her quarterdeck is aboard"), Built.IsAboard(Wheel.X, Wheel.Y, 6.0));
		TestFalse(TEXT("A camera 47 m astern is not"), Built.IsAboard(Hull.SternX - 47.0, 0.0, 12.0));
		TestFalse(TEXT("A camera at her masthead is not"), Built.IsAboard(0.0, 0.0, 45.0));
		std::vector<float> Margins;
		Built.FitBlocks(RingsAbout(Wheel.X, Wheel.Y, 0.0, 0.0), 1.0, 0.0, 0.0, 1.0, true, Margins);
		bool bAnyAft = false;
		for (int32 R = 0; R < FHullClipMap::BlockRows; ++R)
		{
			for (int32 C = 0; C < FHullClipMap::BlockCols / 4; ++C) bAnyAft = bAnyAft || Margins[size_t(R) * FHullClipMap::BlockCols + C] > 0.f;
		}
		TestFalse(TEXT("Aboard, her after quarter (on the finest squares) keeps the map as built"), bAnyAft);
	}

	// Watched from off the ship: the chase camera at 47 and 75 m, abeam at 50 m, close aboard at 16 m; at three headings.
	const double Cams[][2] = { { -47.0, 0.0 }, { -75.0, 0.0 }, { -40.0, 30.0 }, { 0.0, 50.0 }, { -10.0, -16.0 } };
	int32 ShowingBefore = 0, ShowingAfter = 0, DroppedAfter = 0;
	double DeepestBefore = 0.0;
	for (const double HeadingDeg : { 0.0, 20.0, 45.0 })
	{
		const double Psi = FMath::DegreesToRadians(HeadingDeg);
		const double Cs = FMath::Cos(Psi), Sn = FMath::Sin(Psi);
		for (const double* Cam : Cams)
		{
			// The camera's place in the world (her frame turned to her heading, from her origin at 0.37, 0.71).
			const double CamX = 0.37 + Cam[0] * Cs - Cam[1] * Sn, CamY = 0.71 + Cam[0] * Sn + Cam[1] * Cs;
			std::vector<float> Margins;
			Built.FitBlocks(RingsAbout(CamX, CamY, 0.37, 0.71), Cs, Sn, -Sn, Cs, Built.IsAboard(Cam[0], Cam[1], 8.0), Margins);
			const FHullClipMap Fitted = Built.Fitted(Margins);
			const FNotches Before = CountNotches(Built, Built, Hull, Depth, HeadingDeg, CamX, CamY);
			const FNotches After = CountNotches(Built, Fitted, Hull, Depth, HeadingDeg, CamX, CamY);
			ShowingBefore += Before.Showing;
			ShowingAfter += After.Showing;
			DroppedAfter += After.Dropped;
			DeepestBefore = FMath::Max(DeepestBefore, Before.Deepest);
			if (After.Showing > 0)
			{
				AddError(FString::Printf(TEXT("Heading %.0f, camera %.0f, %.0f: %d of %d dropped vertices still have a neighbour outside her waterline (deepest %.2f m)"),
					HeadingDeg, Cam[0], Cam[1], After.Showing, After.Dropped, After.Deepest));
			}
			// The margins and the sheer are untouched.
			bool bSame = true;
			for (size_t I = 0; I < Built.Texels.size() && bSame; ++I)
			{
				bSame = Built.Texels[I].Side == Fitted.Texels[I].Side && Built.Texels[I].End == Fitted.Texels[I].End && Built.Texels[I].Sheer == Fitted.Texels[I].Sheer
					&& (Built.Texels[I].Bottom < 0.f || Built.Texels[I].Bottom == Fitted.Texels[I].Bottom);
			}
			TestTrue(TEXT("The fit leaves the margins, the sheer and every bottom above the waterline alone"), bSame);
		}
	}
	AddInfo(FString::Printf(TEXT("Frigate, 15 views: vertices that drop beside a neighbour outside her waterline %d as built (deepest %.2f m), %d fitted; %d still drop inside her"),
		ShowingBefore, DeepestBefore, ShowingAfter, DroppedAfter));
	TestTrue(TEXT("As built, the mesh cut notches beside her (what this fixes)"), ShowingBefore > 100 && DeepestBefore > 1.0);
	TestEqual(TEXT("Fitted, no dropped vertex has a neighbour outside her waterline"), ShowingAfter, 0);
	TestTrue(TEXT("Fitted, the sea still drops under her bottom along her middle"), DroppedAfter > 100);

	// Held margins (HoldMargins): she sails 20 s at 4 m/s with the chase camera 55 m astern, yawing and heeling a little,
	// the rings snapping about the camera. The margins as needed change on most frames; held, a few times a second, never
	// under what is needed, and still under her bottom along her middle.
	{
		std::vector<float> Held, Last;
		int32 NeedChanges = 0, HeldChanges = 0, Under = 0, Frames = 0;
		double Extra = 0.0;
		for (int32 F = 0; F < 20 * 72; ++F, ++Frames)
		{
			const double T = F / 72.0;
			const double Psi = FMath::DegreesToRadians(30.0 + 2.0 * FMath::Sin(T * 0.8));
			const double Cs = FMath::Cos(Psi), Sn = FMath::Sin(Psi);
			const double ShipX = 4.0 * T * FMath::Cos(FMath::DegreesToRadians(30.0)), ShipY = 4.0 * T * FMath::Sin(FMath::DegreesToRadians(30.0));
			const double CamX = ShipX - 55.0 * Cs + 0.3 * FMath::Sin(T * 2.0), CamY = ShipY - 55.0 * Sn;
			std::vector<float> Need, Roomy;
			Built.FitBlocks(RingsAbout(CamX, CamY, ShipX, ShipY), Cs, Sn, -Sn, Cs, false, Need);
			Built.FitBlocks(RingsAbout(CamX, CamY, ShipX, ShipY), Cs, Sn, -Sn, Cs, false, Roomy, FHullClipMap::HoldGuardSquares);
			if (Need != Last) { ++NeedChanges; Last = Need; }
			if (FHullClipMap::HoldMargins(Need, Roomy, Held)) ++HeldChanges;
			for (size_t I = 0; I < Need.size(); ++I)
			{
				if (Held[I] < Need[I] || Roomy[I] < Need[I]) ++Under;
				Extra += Held[I] - Need[I];
			}
		}
		AddInfo(FString::Printf(TEXT("Chase camera, 20 s: the margins as needed change %d times, held %d times; held margins are %.2f m wider on average"),
			NeedChanges, HeldChanges, Extra / (double(Frames) * FHullClipMap::BlockCols * FHullClipMap::BlockRows)));
		TestEqual(TEXT("A held margin is never under the one needed"), Under, 0);
		TestTrue(TEXT("As needed, the margins change on most frames (what the hold is for)"), NeedChanges > Frames / 4);
		TestTrue(TEXT("Held, they change a few times a second at most"), HeldChanges < 20 * 6);
	}
	return true;
}

/** P4 (BowSheet.h): a long hull's bow sheet has a pattern in metres and whole-cell wake reads, with the same points; a short hull's is untouched. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFrigateTeethBowSheetTest, "SailingSim.Visual.FrigateTeeth.BowSheet", TeethFlags)
bool FFrigateTeethBowSheetTest::RunTest(const FString&)
{
	const FHullShape J22 = FBoatConfig::Make(EBoatType::J22).Hulls[0], Frigate = FBoatConfig::Make(EBoatType::Commonwealth).Hulls[0];
	const SailingBowSheet::FLayout Short = SailingBowSheet::LayoutFor(false, true, J22.BowX - J22.SternX);
	const SailingBowSheet::FLayout Long = SailingBowSheet::LayoutFor(false, true, Frigate.BowX - Frigate.SternX);
	const SailingBowSheet::FLayout LongOff = SailingBowSheet::LayoutFor(false, false, Frigate.BowX - Frigate.SternX);
	const SailingBowSheet::FLayout Classic = SailingBowSheet::LayoutFor(true, true, Frigate.BowX - Frigate.SternX);
	TestTrue(TEXT("The J/22's sheet is 20 by 8, as before"), Short.Stations == 20 && Short.Across == 8 && !Short.bLong);
	TestTrue(TEXT("The frigate's sheet keeps 20 by 8 points (each point reads the sea: more cost game thread for nothing seen)"), Long.Stations == 20 && Long.Across == 8 && Long.bLong);
	TestTrue(TEXT("Switched off, the frigate's sheet is 20 by 8"), LongOff.Stations == 20 && LongOff.Across == 8 && !LongOff.bLong);
	TestTrue(TEXT("Bow wave 2 off, the sheet is the classic 10 by 6 on any hull"), Classic.Stations == 10 && Classic.Across == 6 && !Classic.bLong);
	// The pattern's coordinate along her: the frigate's sheet is 35% of her bow's length.
	const double SheetM = 0.35 * Frigate.BowX;
	TestEqual(TEXT("A short hull's pattern runs 0 to 1 over its sheet"), SailingBowSheet::PatternT(Short, 0.6, 0.5f), 0.5f);
	TestEqual(TEXT("A long hull's pattern counts 1.4 m lengths"), SailingBowSheet::PatternT(Long, 2.8, 0.3f), 2.f, 1e-4f);
	AddInfo(FString::Printf(TEXT("Frigate sheet %.1f m: the pattern repeats %.1f times along it (was once)"), SheetM, SheetM / SailingBowSheet::PatternM));
	TestTrue(TEXT("The frigate's sheet is several pattern lengths long"), SheetM / SailingBowSheet::PatternM > 4.0);
	double Near = 0.0, Far = 0.0;
	SailingBowSheet::GridReads(Short, 0.25, Near, Far);
	TestTrue(TEXT("A short hull reads the wake 15 and 30 cm out"), Near == 0.15 && Far == 0.3);
	SailingBowSheet::GridReads(Long, 0.75, Near, Far);
	TestTrue(TEXT("A long hull reads the wake one and two cells out"), Near == 0.75 && Far == 1.5);
	SailingBowSheet::GridReads(Long, 0.0, Near, Far);
	TestTrue(TEXT("Before the grid's first frame the reads fall back to 15 and 30 cm"), Near == 0.15 && Far == 0.3);

	// The sheet from her stem (the PC's stills from dead ahead: the frigate's curl began on her shoulder).
	const double J22Depth = FBoatModel(FBoatConfig::Make(EBoatType::J22)).HullDepth();
	const double FrigateDepth = FBoatModel(FBoatConfig::Make(EBoatType::Commonwealth)).HullDepth();
	TestTrue(TEXT("Only a long hull's sheet starts from her stem"), Long.bFromStem && !Short.bFromStem && !LongOff.bFromStem && !Classic.bFromStem);
	double X0 = 0.0, X1 = 0.0;
	SailingBowSheet::Span(Short, J22, J22Depth, X0, X1);
	TestTrue(TEXT("The J/22's sheet runs from 80% to 45% of BowX, as before"), X0 == J22.BowX * 0.8 && X1 == J22.BowX * 0.45);
	SailingBowSheet::Span(LongOff, Frigate, FrigateDepth, X0, X1);
	TestTrue(TEXT("Switched off, the frigate's does too"), X0 == Frigate.BowX * 0.8 && X1 == Frigate.BowX * 0.45);
	const double Stem = SailingBowSheet::StemX(Frigate, FrigateDepth);
	AddInfo(FString::Printf(TEXT("Frigate: BowX %.2f m, her keel line meets the sea at %.2f m (%.0f%% of BowX); the J/22's at %.0f%%"),
		Frigate.BowX, Stem, 100.0 * Stem / Frigate.BowX, 100.0 * SailingBowSheet::StemX(J22, J22Depth) / J22.BowX));
	TestTrue(TEXT("The frigate's stem is plumb: her waterline starts within 5% of BowX"), Stem > 0.95 * Frigate.BowX && Stem <= Frigate.BowX);
	TestTrue(TEXT("Her keel is in the water just aft of it and clear just ahead"), Frigate.BottomZ(Stem - 0.05, 0.0, FrigateDepth) < 0.0 && Frigate.BottomZ(Stem + 0.05, 0.0, FrigateDepth) >= 0.0);
	SailingBowSheet::Span(Long, Frigate, FrigateDepth, X0, X1);
	TestEqual(TEXT("The frigate's sheet starts at her stem"), X0, Stem, 1e-9);
	TestEqual(TEXT("and keeps its length, 35% of BowX"), X0 - X1, SheetM, 1e-9);
	// At 80% of BowX, where the sheet used to start, she is already metres wide: nothing was drawn at her cutwater.
	const auto WaterlineHalfBeam = [&Frigate, FrigateDepth](double X)
	{
		if (Frigate.BottomZ(X, 0.0, FrigateDepth) >= 0.0) return 0.0;
		double In = 0.0, Out = Frigate.DeckHalfBeam(X);
		if (Frigate.BottomZ(X, Out, FrigateDepth) < 0.0) return Out;
		for (int32 K = 0; K < 30; ++K)
		{
			const double Mid = 0.5 * (In + Out);
			(Frigate.BottomZ(X, Mid, FrigateDepth) < 0.0 ? In : Out) = Mid;
		}
		return Out;
	};
	TestTrue(TEXT("At the old start the frigate is over 4 m wide a side at the waterline"), WaterlineHalfBeam(0.8 * Frigate.BowX) > 4.0);
	// The way the sheet stands out: abeam on a wall side, turned forward round a bluff bow, never straight ahead.
	const FVector2D Abeam = SailingBowSheet::OutwardBody(0.0, -1.0);
	TestTrue(TEXT("A wall-sided station's sheet stands straight abeam"), Abeam.X == 0.0 && Abeam.Y == -1.0);
	const FVector2D Flare = SailingBowSheet::OutwardBody(0.5, 1.0);
	TestTrue(TEXT("A station narrowing aft does too (never turned aft)"), Flare.X == 0.0 && Flare.Y == 1.0);
	const FVector2D Capped = SailingBowSheet::OutwardBody(-50.0, 1.0);
	TestTrue(TEXT("The turn forward stops at 72 degrees, so the two sides never meet ahead of her"), Capped.X < 0.95 && Capped.Y > 0.3);
	const double Dx = 0.35 * Frigate.BowX / 19.0;   // one station
	const double SlopeFore = (WaterlineHalfBeam(X0 - 0.5 * Dx) - WaterlineHalfBeam(X0 - 1.5 * Dx)) / Dx;
	const double SlopeAft = (WaterlineHalfBeam(X1 + Dx) - WaterlineHalfBeam(X1)) / Dx;
	const FVector2D Fore = SailingBowSheet::OutwardBody(SlopeFore, 1.0), Aft = SailingBowSheet::OutwardBody(SlopeAft, 1.0);
	AddInfo(FString::Printf(TEXT("Frigate sheet's normal: %.0f deg forward of abeam a station aft of her stem, %.0f deg at its aft end"),
		57.29578 * std::atan2(Fore.X, Fore.Y), 57.29578 * std::atan2(Aft.X, Aft.Y)));
	TestTrue(TEXT("Round her bluff bow the sheet is turned well forward"), Fore.X > 0.5);
	TestTrue(TEXT("and stands nearly abeam at its aft end"), Aft.X < 0.35 && Aft.Y > 0.9);
	for (int32 I = 0; I < 2; ++I)
	{
		const FVector2D D = I == 0 ? Fore : Aft;
		TestEqual(TEXT("The outward direction is a unit vector"), D.X * D.X + D.Y * D.Y, 1.0, 1e-12);
	}

	// The crest's height by her entry (the frigate never drew a curl before: a ship's outside model skipped it).
	TestEqual(TEXT("RestHalfBeam is her waterline's half beam"), SailingBowSheet::RestHalfBeam(Frigate, FrigateDepth, 0.8 * Frigate.BowX), WaterlineHalfBeam(0.8 * Frigate.BowX), 1e-3);
	TestEqual(TEXT("and nothing ahead of her stem"), SailingBowSheet::RestHalfBeam(Frigate, FrigateDepth, Stem + 0.1), 0.0);
	const double FrigateSlope = SailingBowSheet::EntranceSlope(Frigate, FrigateDepth);
	const FHullShape Maxi = FBoatConfig::Make(EBoatType::Maxi).Hulls[0], Bluebonnet = FBoatConfig::Make(EBoatType::Bluebonnet).Hulls[0];
	const double MaxiSlope = SailingBowSheet::EntranceSlope(Maxi, FBoatModel(FBoatConfig::Make(EBoatType::Maxi)).HullDepth());
	const double BluebonnetSlope = SailingBowSheet::EntranceSlope(Bluebonnet, FBoatModel(FBoatConfig::Make(EBoatType::Bluebonnet)).HullDepth());
	const SailingBowSheet::FLayout MaxiSheet = SailingBowSheet::LayoutFor(false, true, Maxi.BowX - Maxi.SternX);
	const SailingBowSheet::FLayout BluebonnetSheet = SailingBowSheet::LayoutFor(false, true, Bluebonnet.BowX - Bluebonnet.SternX);
	AddInfo(FString::Printf(TEXT("Entrance slope and the crest's share of the speed head: frigate %.2f, %.2f; maxi %.2f, %.2f; J-Class %.2f, %.2f; J/22 %.2f, %.2f"),
		FrigateSlope, SailingBowSheet::HeadShare(Long, FrigateSlope), MaxiSlope, SailingBowSheet::HeadShare(MaxiSheet, MaxiSlope),
		BluebonnetSlope, SailingBowSheet::HeadShare(BluebonnetSheet, BluebonnetSlope),
		SailingBowSheet::EntranceSlope(J22, J22Depth), SailingBowSheet::HeadShare(Short, SailingBowSheet::EntranceSlope(J22, J22Depth))));
	TestTrue(TEXT("The frigate's entry is bluff"), FrigateSlope > 1.0);
	TestEqual(TEXT("so her crest stands 80% of the speed head"), SailingBowSheet::HeadShare(Long, FrigateSlope), SailingBowSheet::BluffHeadShare);
	TestTrue(TEXT("The maxi's and the J-Class yacht's entries are fine: 40%, as before"), MaxiSheet.bLong && BluebonnetSheet.bLong
		&& SailingBowSheet::HeadShare(MaxiSheet, MaxiSlope) == SailingBowSheet::FineHeadShare && SailingBowSheet::HeadShare(BluebonnetSheet, BluebonnetSlope) == SailingBowSheet::FineHeadShare);
	TestTrue(TEXT("A short hull's is 40% whatever its entry, and so is a long hull's with the fit off"), SailingBowSheet::HeadShare(Short, 5.0) == 0.4f && SailingBowSheet::HeadShare(LongOff, 5.0) == 0.4f);
	// At 7.9 kn the frigate's crest: 0.4 V^2/2g was 0.34 m on a hull 13 m wide; now 0.67 m.
	const double V79 = 7.9 * 0.514444;
	AddInfo(FString::Printf(TEXT("Frigate at 7.9 kn: speed head %.2f m, crest %.2f m (40%% was %.2f m)"), V79 * V79 / 19.62,
		SailingBowSheet::HeadShare(Long, FrigateSlope) * V79 * V79 / 19.62, 0.4 * V79 * V79 / 19.62));
	// The white: over the first third of a short sheet as before, over the first metre from a long hull's stem.
	TestEqual(TEXT("A short hull's white builds in over the sheet's first third"), SailingBowSheet::CrestIn(Short, 0.3, 0.225f), FMath::SmoothStep(0.1f, 0.35f, 0.225f));
	TestTrue(TEXT("From her stem a long hull's is none at 0.2 m, full a metre aft"), SailingBowSheet::CrestIn(Long, 0.2, 0.02f) == 0.f && SailingBowSheet::CrestIn(Long, 1.0, 0.1f) == 1.f);
	TestTrue(TEXT("so her crest (1.4 m aft, 15% along) is white; by the sheet's share it had a tenth"), SailingBowSheet::CrestIn(Long, 0.15 * SheetM, 0.15f) == 1.f && FMath::SmoothStep(0.1f, 0.35f, 0.15f) < 0.15f);
	return true;
}

/** P5 (FFoamMemory::WashAt, WashStepSeconds): the wash read between the wake grid's cells is continuous, and the layer steps at 30 Hz behind a long hull under way. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FFrigateTeethFoamWashTest, "SailingSim.Visual.FrigateTeeth.FoamWash", TeethFlags)
bool FFrigateTeethFoamWashTest::RunTest(const FString&)
{
	// A wake grid's foam with a hard edge: four floats a cell, the foam in the second (as AWaterSurface uploads it).
	const int32 N = 16;
	const double Cell = 1.5, OriginX = 10.0, OriginY = -4.0;
	TArray<float> Pixels;
	Pixels.SetNumZeroed(N * N * 4);
	for (int32 R = 0; R < N; ++R)
	{
		for (int32 C = 0; C < N; ++C) Pixels[4 * (R * N + C) + 1] = C >= 8 ? 0.6f : 0.f;
	}
	const float* Foam = Pixels.GetData() + 1;
	float JumpNearest = 0.f, JumpBetween = 0.f;
	bool bCentres = true, bClassic = true;
	const double X = OriginX + 5.3 * Cell;
	float LastNearest = 0.f, LastBetween = 0.f;
	for (int32 I = 0; I <= 200; ++I)
	{
		const double Y = OriginY + 6.0 * Cell + I * (4.0 * Cell / 200.0);
		const float Nearest = FFoamMemory::WashAt(Foam, 4, N, OriginX, OriginY, Cell, X, Y, false);
		const float Between = FFoamMemory::WashAt(Foam, 4, N, OriginX, OriginY, Cell, X, Y, true);
		if (I > 0)
		{
			JumpNearest = FMath::Max(JumpNearest, FMath::Abs(Nearest - LastNearest));
			JumpBetween = FMath::Max(JumpBetween, FMath::Abs(Between - LastBetween));
		}
		LastNearest = Nearest;
		LastBetween = Between;
		// As before: the cell the point is in, its foam past 0.2 doubled, at 85%.
		const int32 Col = FMath::Clamp(FMath::FloorToInt((Y - OriginY) / Cell), 0, N - 1);
		bClassic = bClassic && Nearest == FMath::Clamp(Pixels[4 * (5 * N + Col) + 1] * 2.f - 0.4f, 0.f, 1.f) * 0.85f;
	}
	for (int32 C = 0; C < N; ++C)
	{
		const double Y = OriginY + (C + 0.5) * Cell;
		bCentres = bCentres && FMath::IsNearlyEqual(FFoamMemory::WashAt(Foam, 4, N, OriginX, OriginY, Cell, OriginX + 5.5 * Cell, Y, true),
			FFoamMemory::WashAt(Foam, 4, N, OriginX, OriginY, Cell, OriginX + 5.5 * Cell, Y, false), 1e-5f);
	}
	AddInfo(FString::Printf(TEXT("Across a hard edge in 3 cm steps: the wash jumps %.2f read from the nearest cell, %.3f read between cells"), JumpNearest, JumpBetween));
	TestTrue(TEXT("Read from the nearest cell (as before) the wash is the cell's own value"), bClassic);
	TestTrue(TEXT("Read from the nearest cell the edge is a step"), JumpNearest > 0.5f);
	TestTrue(TEXT("Read between cells the edge is a ramp"), JumpBetween < 0.05f);
	TestTrue(TEXT("At a cell's centre both reads agree"), bCentres);
	TestTrue(TEXT("Outside the grid there is no wash"), FFoamMemory::WashAt(Foam, 4, N, OriginX, OriginY, Cell, OriginX - 0.1, OriginY + 3.0, true) == 0.f
		&& FFoamMemory::WashAt(Foam, 4, N, OriginX, OriginY, Cell, OriginX + N * Cell + 0.1, OriginY + 3.0, false) == 0.f);

	TestEqual(TEXT("A small boat's layer steps at 10 Hz"), FFoamMemory::WashStepSeconds(false, 5.0), FFoamMemory::kStepSeconds);
	TestEqual(TEXT("A long hull at rest: 10 Hz"), FFoamMemory::WashStepSeconds(true, 0.5), FFoamMemory::kStepSeconds);
	TestEqual(TEXT("A long hull under way: the wake grid's 30 Hz"), FFoamMemory::WashStepSeconds(true, 4.6), double(FWakeGrid::kStepSeconds), 1e-6);
	return true;
}

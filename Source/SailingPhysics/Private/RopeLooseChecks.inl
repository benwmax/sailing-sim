// docs/rope-sim/ (rope physics in the game): the checks of RopeLoose.h, the layer between the rope solver and a boat's
// drawn ropes. Included by RopeLayChecks.cpp after RopeSimChecks.inl (it uses that file's model boat and helpers), so
// scripts/rope-check.sh and SailingSim.Visual.RopeSim.* run the same code. Centimetres and seconds.

#include "RopeLoose.h"

namespace Sailing
{
	namespace
	{
		using RopeSim::FCapsule;
		using RopeSim::FHeightField;
		using RopeSim::FLooseRopes;

		/** The model boat (FDeckAndTrunk) baked as the game bakes a boat: asked point by point whether it is solid. */
		FHeightField LooseModelField(double Cell = 1.5)
		{
			const FDeckAndTrunk Boat;
			FHeightField Field;
			Field.Bake(Vec3(0.0, -120.0, -30.0), Vec3(400.0, 120.0, 100.0), Cell, 2.5, [&Boat](const Vec3& P) { Vec3 N; return Boat(P, N) < 0.0; });
			return Field;
		}

		/** A line of the rig as the lay gives it: from A to B with its slack's sag, lifted over the model boat. */
		void LooseLayLine(const Vec3& A, const Vec3& B, double Slack, std::vector<Vec3>& Out)
		{
			const FDeckAndTrunk Boat;
			const double Len = (B - A).Length();
			const Vec3 Sag = Vec3(0.0, 0.0, -1.0) * (Len * std::sqrt(std::max(Slack, 0.0) * 3.0 / 8.0));
			std::vector<RopeLay::FPoint> Pts;
			RopeLay::Lay(A, B, Sag, 0.45, Vec3(0.0, 0.0, 1.0), RopeLay::FSettings(), [&Boat](const Vec3& P) { Vec3 N; return Boat(P, N) < 0.0; }, Pts);
			for (size_t I = Out.empty() ? 0 : 1; I < Pts.size(); ++I) Out.push_back(Pts[I].P);
		}

		/** How far a drawn rope's centreline is inside a field (its points and four places along every span). */
		template <typename FieldFn>
		double LooseDeepest(const std::vector<Vec3>& P, const FieldFn& Field)
		{
			double Deep = 0.0;
			for (size_t I = 0; I + 1 < P.size(); ++I)
			{
				for (int K = 0; K < 5; ++K)
				{
					Vec3 N;
					Deep = std::max(Deep, -Field(RopeSim::Lerp(P[I], P[I + 1], double(K) / 4.0), N));
				}
			}
			return Deep;
		}

		/** The furthest any place along one drawn rope is from the same place (by its share of the length) on another. */
		double LooseApart(const std::vector<Vec3>& A, const std::vector<Vec3>& B)
		{
			if (A.size() < 2 || B.size() < 2) return 0.0;
			Vec3 Pa[49], Pb[49];
			RopeSim::Resample(A, 49, Pa);
			RopeSim::Resample(B, 49, Pb);
			double Far = 0.0;
			for (int I = 0; I < 49; ++I) Far = std::max(Far, (Pa[I] - Pb[I]).Length());
			return Far;
		}

		/** The model boat's jib sheets through a tack (the mast stands on the trunk at x 240; the clew goes round its
		 *  front from starboard to port between 2 s and 3.2 s; the sheets change places as it crosses the centreline). */
		struct FLooseTack
		{
			static constexpr double TackStart = 2.0;
			static constexpr double TackSeconds = 1.2;
			Vec3 Clew(double Time) const
			{
				const double U = std::clamp((Time - TackStart) / TackSeconds, 0.0, 1.0);
				const double S = 0.5 - 0.5 * std::cos(kSimPi * U);
				return Vec3(ClewX + Forward * std::sin(kSimPi * S), 55.0 - 110.0 * S, 110.0);
			}
			double ClewX = 300.0;   // (the mast is at 240)
			double Forward = 25.0;  // how far forward the clew swings on its way across
			/** Under 0 the sheets change over as the clew crosses the boat. Else at this time, as the game does it: when the
			 *  jib goes aback, before its clew has come across; the new working sheet has no load on it until it has. */
			double FlipAt = -1.0;
			double ViaX = 250.0;    // where the lazy sheet crosses the boat: over the trunk's roof, 10 cm in front of the mast
			double ViaZ = 73.5;
			bool StbdWorks(double Time) const { return FlipAt >= 0.0 ? Time < FlipAt : Clew(Time).Y > 0.0; }
			double WorkingSlack(double Time) const { return FlipAt >= 0.0 && Time >= FlipAt && Time < TackStart + TackSeconds + 0.3 ? 0.02 : 0.0005; }
			Vec3 Lead(bool bStbd) const { return Vec3(130.0, bStbd ? 78.0 : -78.0, 22.5); }
			/** A sheet's lay and the slack the rig gives it, as UpdateModelRig makes them. */
			double Lay(double Time, bool bStbd, std::vector<Vec3>& Out) const
			{
				Out.clear();
				const Vec3 C = Clew(Time);
				if (bStbd == StbdWorks(Time))
				{
					LooseLayLine(C, Lead(bStbd), WorkingSlack(Time), Out);
					return WorkingSlack(Time);
				}
				const Vec3 Via(ViaX, 0.0, ViaZ);
				LooseLayLine(C, Via, 0.03, Out);
				LooseLayLine(Via, Lead(bStbd), 0.05, Out);
				const double L0 = (Via - C).Length(), L1 = (Lead(bStbd) - Via).Length();
				return (0.03 * L0 + 0.05 * L1) / (L0 + L1);
			}
		};
	}

	FRopeLayCheck RopeLayChecks::SimEndFeed()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: a rope hauled and eased through its far fitting";
		// 3.3 m hanging between two points 3 m apart; 25 cm hauled out through the far one in half a second, then 40 cm
		// eased back in: the ledger says so to the micron, the rope lies as long as its ledger (1%), and the near half of it
		// is not dragged along (its first point's place along the rope does not change).
		FRope Rope;
		Rope.Build({ Vec3(0.0, 0.0, 200.0), Vec3(300.0, 0.0, 200.0) }, { FSpanSpec{ 66, 330.0, EEnd::Held } });
		RopeSim::FSettings Set;
		FFrame Frame;
		double WorstLength = 0.0;
		auto Look = [&](double) { WorstLength = std::max(WorstLength, std::fabs(Rope.Length(0) / Rope.Rest(0) - 1.0)); };
		SimRun(Rope, Set, Frame, FOpenAir(), 0.0, 3.0, 60.0, FNoEach(), Look);
		const double Start = Rope.Rest(0);
		SimRun(Rope, Set, Frame, FOpenAir(), 3.0, 3.5, 60.0, [&](double Time) { Rope.SetEndRest(330.0 - 25.0 * (Time - 3.0) / 0.5); }, Look);
		const double Hauled = Rope.Rest(0);
		SimRun(Rope, Set, Frame, FOpenAir(), 3.5, 4.5, 60.0, [&](double Time) { Rope.SetEndRest(305.0 + 40.0 * (Time - 3.5)); }, Look);
		const double Eased = Rope.Rest(0);
		SimRun(Rope, Set, Frame, FOpenAir(), 4.5, 8.0, 60.0, FNoEach(), Look);
		double Low = 1e9;
		for (const Vec3& P : Rope.Points()) Low = std::min(Low, P.Z);
		R.Lines.push_back(Fmt("its rope: %.4f cm, hauled to %.4f (305), eased to %.4f (345)", Start, Hauled, Eased));
		R.Lines.push_back(Fmt("it lay within %.2f%% of its ledger throughout; hanging %.1f cm deep at the end; laid again %.0f times", 100.0 * WorstLength, 200.0 - Low, double(Rope.Reseeds)));
		R.bPass = std::fabs(Start - 330.0) < 1e-4 && std::fabs(Hauled - 305.0) < 1e-4 && std::fabs(Eased - 345.0) < 1e-4 && WorstLength < 0.01
			&& Rope.Reseeds == 0 && Rope.MaterialAt(0) == 0.0 && 200.0 - Low > 60.0;
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimField()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: the boat's shape baked from 'is this point in the boat'";
		// The model boat baked at 1.5 cm, against the model itself at 60,000 points from 2 cm under its surface to 30 over.
		const FDeckAndTrunk Boat;
		const FHeightField Field = LooseModelField();
		double FlatError = 0.0, Unsafe = 0.0, Fat = 0.0;
		int Count = 0;
		for (int I = 0; I < 60000; ++I)
		{
			// (a fixed lattice walk, no dice)
			const double U = std::fmod(0.6180339887 * double(I), 1.0), V = std::fmod(0.7548776662 * double(I), 1.0), W = std::fmod(0.5698402910 * double(I), 1.0);
			const Vec3 P(20.0 + 360.0 * U, -100.0 + 200.0 * V, 18.0 + 82.0 * W);
			Vec3 N, M;
			const double True = Boat(P, N), Baked = Field.Distance(P, M);
			++Count;
			// On the safe side: where the baked field says a 9 mm rope's centre may be, the boat is not.
			if (Baked >= 0.45) Unsafe = std::max(Unsafe, -True);
			// Not fat: it calls nothing solid that is further from the boat than a cell on the flat and two beside a step.
			if (Baked < 0.0) Fat = std::max(Fat, True);
			// Just over the open deck and the middle of the roof (where the nearest of the boat is what is underneath) it
			// is the height itself.
			const bool bDeck = std::fabs(P.Y) > 70.0 || P.X < 70.0 || P.X > 265.0;
			const bool bRoof = std::fabs(P.Y) < 50.0 && P.X > 95.0 && P.X < 240.0 && P.Z > 70.0;
			if ((bDeck && P.Z < 26.0) || (bRoof && P.Z < 76.0)) FlatError = std::max(FlatError, std::fabs(True - Baked));
		}
		Vec3 Side;
		const double Beside = Field.Distance(Vec3(256.2, 0.0, 45.0), Side);
		R.Lines.push_back(Fmt("%.0f nodes at %.1f cm; %.0f points looked at", double(Field.NumNodes()), Field.CellSize(), double(Count)));
		R.Lines.push_back(Fmt("over the open deck and roof the baked distance is the model's within %.3f cm (pass under 0.1)", FlatError));
		R.Lines.push_back(Fmt("where the bake lets a rope's centre be, the model boat is at most %.3f cm in (pass: 0)", Unsafe));
		R.Lines.push_back(Fmt("the bake's solid reaches at most %.2f cm past the model's (pass under 3.5, two cells and the edge's round)", Fat));
		R.Lines.push_back(Fmt("just in front of the trunk's face the way out is forward: normal (%.2f, %.2f, %.2f), distance %.2f cm", Side.X, Side.Y, Side.Z, Beside));
		R.bPass = FlatError < 0.1 && Unsafe <= 0.0 && Fat < 3.5 && Side.X > 0.9 && Beside < 1.0;
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimLooseTack()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: both jib sheets through a tack, as the game hands them over";
		const FDeckAndTrunk Boat;
		const FHeightField Field = LooseModelField();
		std::vector<FCapsule> Round(1);
		Round[0].A = Vec3(240.0, 0.0, 20.0);
		Round[0].B = Vec3(240.0, 0.0, 900.0);
		Round[0].R = 5.0;
		auto Solid = [&](const Vec3& P, Vec3& N)
		{
			Vec3 M;
			const double D0 = Boat(P, N), D1 = RopeSim::CapsuleDistance(Round[0], P, M);
			if (D1 < D0) N = M;
			return std::min(D0, D1);
		};
		const FLooseTack Tack;
		FLooseRopes Ropes;
		FFrame Frame;
		std::vector<Vec3> Lay[2], Drawn[2], Last[2];
		double Deepest = 0.0, Jump = 0.0, JumpAt = 0.0, WorkingAgain = -1.0, LetGoSlack = 0.0;
		int MostPoints = 0;
		bool bLazyLoose = true;
		const double Fps = 60.0, End = 12.0;
		for (int K = 0; K <= int(End * Fps); ++K)
		{
			const double Time = double(K) / Fps;
			Ropes.Begin(Time, Frame, &Field, &Round);
			int Job[2];
			for (int Sd = 0; Sd < 2; ++Sd)
			{
				const double Slack = Tack.Lay(Time, Sd == 0, Lay[Sd]);
				Job[Sd] = Ropes.Submit(uint32_t(Sd + 1), 0.45, Slack, Lay[Sd]);
			}
			for (int J = 0; J < Ropes.NumJobs(); ++J) Ropes.RunJob(J);
			for (int Sd = 0; Sd < 2; ++Sd)
			{
				const std::vector<Vec3>* Loose = Ropes.Result(Job[Sd]);
				Drawn[Sd] = Loose ? *Loose : Lay[Sd];
				if (Loose) Deepest = std::max(Deepest, LooseDeepest(*Loose, Solid));
				if (K > 0)
				{
					const double Moved = LooseApart(Drawn[Sd], Last[Sd]);
					if (Moved > Jump) { Jump = Moved; JumpAt = Time; }
				}
				Last[Sd] = Drawn[Sd];
				const bool bWorks = (Sd == 0) == Tack.StbdWorks(Time);
				// (before the tack the lazy sheet, port, is a loose rope; after it the one let go, starboard, is)
				if (!bWorks && Time > 0.5 && !Loose) bLazyLoose = false;
				if (Sd == 1 && Time > FLooseTack::TackStart + FLooseTack::TackSeconds && !Loose && WorkingAgain < 0.0) WorkingAgain = Time;
			}
			Ropes.End();
			MostPoints = std::max(MostPoints, Ropes.NumLoosePoints());
			if (Time > 2.6 && Time < 2.62) LetGoSlack = Ropes.RestOf(1) / std::max((Tack.Clew(Time) - Tack.Lead(true)).Length(), 1.0) - 1.0;
		}
		// Where the sheet that was let go (starboard, now the lazy one) passes the mast: round its front, so on the
		// starboard side of it (the straight line from its lead to the clew passes 8 cm to port of the mast's middle).
		double PastMast = 0.0;
		for (size_t I = 0; I + 1 < Drawn[0].size(); ++I)
		{
			const Vec3& P0 = Drawn[0][I];
			const Vec3& P1 = Drawn[0][I + 1];
			if ((P0.X - 240.0) * (P1.X - 240.0) <= 0.0 && P0.X != P1.X) PastMast = P0.Y + (P1.Y - P0.Y) * (240.0 - P0.X) / (P1.X - P0.X);
		}
		R.Lines.push_back(Fmt("deepest a loose sheet's centreline went into the boat or the mast: %.2f mm (pass under %.2f mm, half the rope's radius)", 10.0 * Deepest, 5.0 * 0.45));
		R.Lines.push_back(Fmt("the most any place on a drawn sheet moved in a frame: %.1f cm, at %.2f s (pass under 12: the clew does 2.5; nothing is redrawn)", Jump, JumpAt));
		R.Lines.push_back(Fmt("the sheet let go: %.1f%% of slack half a second in; it passes the mast %.1f cm to starboard of its middle (pass over 5: round the front)", 100.0 * LetGoSlack, PastMast));
		R.Lines.push_back(Fmt("the new working sheet hauled tight and the lay again %.2f s after the tack (pass under 2.5)", WorkingAgain - FLooseTack::TackStart - FLooseTack::TackSeconds));
		R.Lines.push_back(Fmt("at the end %.0f loose, %.0f awake; most points loose at once %.0f; laid again by a fail-safe %.0f times", double(Ropes.NumLoose()), double(Ropes.NumAwake()),
			double(MostPoints), double(Ropes.Relays())));
		R.bPass = Deepest < 0.5 * 0.45 && Jump < 12.0 && bLazyLoose && PastMast > 5.0 && WorkingAgain > 0.0 && WorkingAgain - FLooseTack::TackStart - FLooseTack::TackSeconds < 2.5
			&& Ropes.Relays() == 0 && Ropes.NumLoose() == 1 && Ropes.NumAwake() == 0 && LetGoSlack > 0.01;
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimLooseFront()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: a lazy sheet's way across the boat, behind the mast and in front of it";
		// The hero J/22 in the game (SailingSim.Visual.SheetClearance on the PC, Dec 3 2026: her jib sheet 2.3 cm into the
		// mast's foot 4.3 s into a tack; the lazy sheet laid again three times in one tack on the Mac): her model lays the
		// lazy sheet across the cabin top 35 cm behind the mast, and her jib's clew, which sheets just forward of the mast,
		// goes round the mast's front in a tack. The model boat the same way (Way 0): the tack winds both sheets round the
		// mast and each is laid again by the mast's fail-safe. With the crossing where UpdateModelRig puts it for a loose
		// rope (Way 1: RopeSim::LazySheetFront in front of the mast, a hand over the deck there) nothing is laid again, the
		// same tack, and the sheet let go lies round the mast's front.
		const FHeightField Field = LooseModelField();
		std::vector<FCapsule> Round(1);
		Round[0].A = Vec3(240.0, 0.0, 20.0);
		Round[0].B = Vec3(240.0, 0.0, 900.0);
		Round[0].R = 5.0 + 1.1;   // (a 10 cm mast as the game gives it to the ropes)
		Round[0].bPost = true;
		const FLooseTack Model;
		const double Front = RopeSim::LazySheetFront(Round[0].R, 0.45, 240.0 - Model.Lead(true).X, Model.Lead(true).Y);
		// (the promise: the straight run from the crossing to the lead passes the mast by the rope's radius and 3 cm)
		const Vec3 Run = Vec3(Model.Lead(true).X - (240.0 + Front), Model.Lead(true).Y, 0.0);
		const double RunClear = std::fabs(Front * Run.Y) / std::max(Run.Length(), 1e-9) - Round[0].R - 0.45;
		int Relays[2] = { 0, 0 }, MastRelays[2] = { 0, 0 }, EndLoose[2] = { 0, 0 };
		double Deep[2] = { 0.0, 0.0 }, Jump[2] = { 0.0, 0.0 }, Again[2] = { -1.0, -1.0 }, CrossX[2] = { 0.0, 0.0 };
		for (int Way = 0; Way < 2; ++Way)
		{
			FLooseTack Tack;
			Tack.FlipAt = FLooseTack::TackStart;
			Tack.ClewX = 250.0;
			Tack.Forward = 40.0;
			Tack.ViaX = Way == 0 ? 240.0 - 35.0 : 240.0 + Front;
			if (Way == 1) Tack.ViaZ = 20.0 + 0.45 + 5.0;   // (in front of the trunk's face: over the deck)
			FLooseRopes Ropes;
			FFrame Frame;
			std::vector<Vec3> Lay[2], Drawn[2], Last[2];
			const double Fps = 60.0;
			for (int K = 0; K <= int(10.0 * Fps); ++K)
			{
				const double Time = double(K) / Fps;
				Ropes.Begin(Time, Frame, &Field, &Round);
				int Job[2];
				for (int Sd = 0; Sd < 2; ++Sd)
				{
					const double Slack = Tack.Lay(Time, Sd == 0, Lay[Sd]);
					Job[Sd] = Ropes.Submit(uint32_t(Sd + 1), 0.45, Slack, Lay[Sd]);
				}
				for (int J = 0; J < Ropes.NumJobs(); ++J) Ropes.RunJob(J);
				for (int Sd = 0; Sd < 2; ++Sd)
				{
					const std::vector<Vec3>* Loose = Ropes.Result(Job[Sd]);
					Drawn[Sd] = Loose ? *Loose : Lay[Sd];
					if (Loose)
					{
						Vec3 N;
						for (size_t I = 0; I + 1 < Loose->size(); ++I) for (int J = 0; J < 5; ++J) Deep[Way] = std::max(Deep[Way], -RopeSim::CapsuleDistance(Round[0], RopeSim::Lerp((*Loose)[I], (*Loose)[I + 1], double(J) / 4.0), N));
					}
					if (K > 0 && Time > 0.5) Jump[Way] = std::max(Jump[Way], LooseApart(Drawn[Sd], Last[Sd]));
					Last[Sd] = Drawn[Sd];
					if (Sd == 1 && Time > FLooseTack::TackStart + FLooseTack::TackSeconds && !Loose && Again[Way] < 0.0) Again[Way] = Time - FLooseTack::TackStart - FLooseTack::TackSeconds;
				}
				Ropes.End();
			}
			Relays[Way] = Ropes.Relays();
			MastRelays[Way] = Ropes.RelaysBy(2);
			EndLoose[Way] = Ropes.NumLoose();
			// Where the sheet let go (starboard, the lazy one at the end) crosses the centreline.
			for (size_t I = 0; I + 1 < Drawn[0].size(); ++I)
			{
				const Vec3& P0 = Drawn[0][I];
				const Vec3& P1 = Drawn[0][I + 1];
				if (P0.Y * P1.Y <= 0.0 && P0.Y != P1.Y) CrossX[Way] = P0.X + (P1.X - P0.X) * P0.Y / (P0.Y - P1.Y);
			}
		}
		R.Lines.push_back(Fmt("the crossing for a loose rope: %.1f cm in front of the mast's middle; its run to the lead passes the mast by %.2f cm (pass: 3, to a hundredth)", Front, RunClear));
		R.Lines.push_back(Fmt("laid 35 cm behind the mast (the model's way): laid again by a fail-safe %.0f times in one tack, %.0f of them the mast's; %.1f cm the most a place moved in a frame",
			double(Relays[0]), double(MastRelays[0]), Jump[0]));
		R.Lines.push_back(Fmt("laid in front of the mast: laid again %.0f times (pass: 0); %.1f cm the most a place moved in a frame (pass under 12); %.2f mm into the mast (pass under %.2f)",
			double(Relays[1]), Jump[1], 10.0 * Deep[1], 5.0 * 0.45));
		R.Lines.push_back(Fmt("the new working sheet hauled tight and the lay again %.2f s after the clew is across (pass under 2.5); the sheet let go crosses the boat %.1f cm in front of the mast's middle (pass over 6.5), %.0f loose at the end (pass: 1)",
			Again[1], CrossX[1] - 240.0, double(EndLoose[1])));
		R.bPass = std::fabs(RunClear - 3.0) < 0.01 && Relays[1] == 0 && Jump[1] < 12.0 && Deep[1] < 0.5 * 0.45 && Again[1] > 0.0 && Again[1] < 2.5
			&& CrossX[1] - 240.0 > Round[0].R + 0.4 && EndLoose[1] == 1;
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimLooseSettle()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: a boat put down, her jib finding its side behind the mast";
		// The game, Dec 3 2026 (the Mac's J/22 run with -SailingDebugRopeSim, frame 75, and frame 94 the run before): the
		// lazy jib sheet laid again by the mast's fail-safe a second and a half after every start. A boat put down
		// (ASailboatPawn::ResetBoat) has her jib where the reset left it, and its clew, which sheets aft of the mast,
		// swings out to its side behind the mast: nothing takes the lazy sheet round the mast's front as a tack does. The
		// rope lay behind the mast, its lay round the front, for CaughtSeconds; then it was laid again, for all to see.
		// With FLooseSettings::SettleSeconds (the game: 3 s from the ropes' start, and ResetBoat starts them again) the
		// rope goes straight back to its lay in the frames the boat is put down in, and nothing is laid again later.
		// 0: the clew from port to starboard behind the mast, no settling (the fault). 1: the same, settling, and the boat
		// put down again at 5 s (FLooseRopes::Reset). 2: the clew from the centreline, its lay through the mast at first.
		// 3: settling does not touch a tack sailed later (SimLooseFront's tack, 4 s after the start).
		const FHeightField Field = LooseModelField();
		std::vector<FCapsule> Round(1);
		Round[0].A = Vec3(240.0, 0.0, 20.0);
		Round[0].B = Vec3(240.0, 0.0, 900.0);
		Round[0].R = 5.0 + 1.1;
		Round[0].bPost = true;
		const FLooseTack Model;
		const double Front = RopeSim::LazySheetFront(Round[0].R, 0.45, 240.0 - Model.Lead(false).X, Model.Lead(false).Y);
		const Vec3 Via(240.0 + Front, 0.0, 20.0 + 0.45 + 5.0), Lead = Model.Lead(false);
		const double Fps = 60.0, PutAgain = 5.0;
		int Relays[3] = { 0, 0, 0 }, Settles[3] = { 0, 0, 0 };
		double Late[3] = { 0.0, 0.0, 0.0 }, LastSettle[3] = { -1.0, -1.0, -1.0 }, CrossX[3] = { 0.0, 0.0, 0.0 }, Deep[3] = { 0.0, 0.0, 0.0 };
		for (int Case = 0; Case < 3; ++Case)
		{
			FLooseRopes Ropes;
			Ropes.Set.SettleSeconds = Case == 0 ? 0.0 : 3.0;
			FFrame Frame;
			std::vector<Vec3> Lay, Drawn, Last;
			const double FromY = Case == 2 ? 0.0 : -45.0;
			double Put = 0.0;
			for (int K = 0; K <= int(9.0 * Fps); ++K)
			{
				const double Time = double(K) / Fps;
				if (Case > 0 && K == int(PutAgain * Fps))
				{
					Relays[Case] += Ropes.Relays();
					Settles[Case] += Ropes.Settles();
					Ropes.Reset();
					Put = Time;
				}
				// (the clew 18 cm aft of the mast's middle, out to starboard between 0.2 and 0.5 s after the boat is put down)
				const double U = std::clamp((Time - Put - 0.2) / 0.3, 0.0, 1.0);
				const Vec3 Clew(222.0, FromY + (45.0 - FromY) * (0.5 - 0.5 * std::cos(kSimPi * U)), 110.0);
				Lay.clear();
				LooseLayLine(Clew, Via, 0.03, Lay);
				LooseLayLine(Via, Lead, 0.05, Lay);
				const double L0 = (Via - Clew).Length(), L1 = (Lead - Via).Length();
				Ropes.Begin(Time, Frame, &Field, &Round);
				const int Job = Ropes.Submit(1u, 0.45, (0.03 * L0 + 0.05 * L1) / (L0 + L1), Lay);
				for (int J = 0; J < Ropes.NumJobs(); ++J) Ropes.RunJob(J);
				const std::vector<Vec3>* Loose = Ropes.Result(Job);
				Drawn = Loose ? *Loose : Lay;
				if (Ropes.Event(Job) == 4) LastSettle[Case] = std::max(LastSettle[Case], Time - Put);
				if (Loose && Time - Put > 1.0)
				{
					Vec3 N;
					for (size_t I = 0; I + 1 < Loose->size(); ++I) for (int J = 0; J < 5; ++J) Deep[Case] = std::max(Deep[Case], -RopeSim::CapsuleDistance(Round[0], RopeSim::Lerp((*Loose)[I], (*Loose)[I + 1], double(J) / 4.0), N));
				}
				// (what anyone sees: the boat is put down in a frame, her sails are on their side inside a second)
				if (K > 0 && Time - Put > 1.0) Late[Case] = std::max(Late[Case], LooseApart(Drawn, Last));
				Last = Drawn;
				Ropes.End();
			}
			Relays[Case] += Ropes.Relays();
			Settles[Case] += Ropes.Settles();
			for (size_t I = 0; I + 1 < Drawn.size(); ++I)
			{
				const Vec3& P0 = Drawn[I];
				const Vec3& P1 = Drawn[I + 1];
				if (P0.Y * P1.Y <= 0.0 && P0.Y != P1.Y) CrossX[Case] = P0.X + (P1.X - P0.X) * P0.Y / (P0.Y - P1.Y);
			}
		}
		// 3: a tack 4 s after the start, as SimLooseFront sails it.
		int TackRelays = 0, TackSettles = 0;
		double TackJump = 0.0, TackAgain = -1.0;
		{
			FLooseTack Tack;
			Tack.FlipAt = FLooseTack::TackStart;
			Tack.ClewX = 250.0;
			Tack.Forward = 40.0;
			Tack.ViaX = 240.0 + Front;
			Tack.ViaZ = 20.0 + 0.45 + 5.0;
			FLooseRopes Ropes;
			Ropes.Set.SettleSeconds = 3.0;
			FFrame Frame;
			std::vector<Vec3> Lay[2], Drawn[2], Last[2];
			const double Later = 4.0;
			for (int K = 0; K <= int((10.0 + Later) * Fps); ++K)
			{
				const double Time = double(K) / Fps, TackTime = Time - Later;
				Ropes.Begin(Time, Frame, &Field, &Round);
				int Job[2];
				for (int Sd = 0; Sd < 2; ++Sd)
				{
					const double Slack = Tack.Lay(TackTime, Sd == 0, Lay[Sd]);
					Job[Sd] = Ropes.Submit(uint32_t(Sd + 1), 0.45, Slack, Lay[Sd]);
				}
				for (int J = 0; J < Ropes.NumJobs(); ++J) Ropes.RunJob(J);
				for (int Sd = 0; Sd < 2; ++Sd)
				{
					const std::vector<Vec3>* Loose = Ropes.Result(Job[Sd]);
					Drawn[Sd] = Loose ? *Loose : Lay[Sd];
					if (K > 0 && Time > 0.5) TackJump = std::max(TackJump, LooseApart(Drawn[Sd], Last[Sd]));
					Last[Sd] = Drawn[Sd];
					if (Sd == 1 && TackTime > FLooseTack::TackStart + FLooseTack::TackSeconds && !Loose && TackAgain < 0.0) TackAgain = TackTime - FLooseTack::TackStart - FLooseTack::TackSeconds;
				}
				Ropes.End();
			}
			TackRelays = Ropes.Relays();
			TackSettles = Ropes.Settles();
		}
		R.Lines.push_back(Fmt("the clew out to its side behind the mast, the lazy sheet's lay round the front. No settling (as it was): laid again by a fail-safe %.0f times, %.1f cm the most a place moved in a frame later than a second after the start",
			double(Relays[0]), Late[0]));
		R.Lines.push_back(Fmt("settling, put down twice: laid again by a fail-safe %.0f times (pass: 0), back to its lay %.0f times in the frames she is put down in (pass: 2 or more), the last %.2f s after (pass under 1); later %.1f cm in a frame at most (pass under 12)",
			double(Relays[1]), double(Settles[1]), LastSettle[1], Late[1]));
		R.Lines.push_back(Fmt("it crosses the boat %.1f cm in front of the mast's middle at the end (pass over %.1f), %.2f mm into the mast at most (pass under %.2f)",
			CrossX[1] - 240.0, Round[0].R + 0.4, 10.0 * Deep[1], 5.0 * 0.45));
		R.Lines.push_back(Fmt("the clew from the centreline, its lay through the mast at first: laid again by a fail-safe %.0f times (pass: 0), back to its lay %.0f times, the last %.2f s after (pass under 1)",
			double(Relays[2]), double(Settles[2]), LastSettle[2]));
		R.Lines.push_back(Fmt("and later %.1f cm in a frame at most (pass under 12), crossing %.1f cm in front of the mast's middle at the end (pass over %.1f)", Late[2], CrossX[2] - 240.0, Round[0].R + 0.4));
		R.Lines.push_back(Fmt("a tack 4 s after the start: back to its lay for settling %.0f times, laid again by a fail-safe %.0f times (pass: 0 and 0); %.1f cm in a frame (pass under 12); the new working sheet the lay again %.2f s after the clew is across (pass under 2.5)",
			double(TackSettles), double(TackRelays), TackJump, TackAgain));
		R.bPass = Relays[1] == 0 && Settles[1] >= 2 && LastSettle[1] < 1.0 && Late[1] < 12.0 && CrossX[1] - 240.0 > Round[0].R + 0.4 && Deep[1] < 0.5 * 0.45
			&& Relays[2] == 0 && LastSettle[2] < 1.0 && Late[2] < 12.0 && CrossX[2] - 240.0 > Round[0].R + 0.4
			&& TackSettles == 0 && TackRelays == 0 && TackJump < 12.0 && TackAgain > 0.0 && TackAgain < 2.5;
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimLooseCaught()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: a sheet the wrong side of the mast from its lay";
		// 1. A tack as the game hands it over: the sheets change over when the jib goes aback, 1.2 s before its clew is
		// across (here a clew that sheets 25 cm aft of the mast and swings round its front). The new working sheet's lay
		// is then the straight line from its lead to the clew on the far side, passing behind the mast, and the rope lies
		// round the mast's front. Hauled all the same it is drawn snug to the mast (stretched a tenth, before hauling
		// stopped for a rope that does not come). It is not hauled until the clew has brought it round; then it is, and
		// nothing is laid again.
		const FHeightField Field = LooseModelField();
		std::vector<FCapsule> Round(1);
		Round[0].A = Vec3(240.0, 0.0, 20.0);
		Round[0].B = Vec3(240.0, 0.0, 900.0);
		Round[0].R = 5.0;
		Round[0].bPost = true;
		double TackDeep[2] = { 0.0, 0.0 }, TackJump[2] = { 0.0, 0.0 }, TackAgain[2] = { -1.0, -1.0 }, TackStrain[2] = { 0.0, 0.0 };
		int TackRelays[2] = { 0, 0 };
		for (int Rule = 0; Rule < 2; ++Rule)
		{
			FLooseTack Tack;
			Tack.FlipAt = FLooseTack::TackStart;
			Tack.ClewX = 215.0;
			Tack.Forward = 60.0;
			FLooseRopes Ropes;
			if (Rule == 0) Ropes.Set.CaughtSeconds = -1.0;
			FFrame Frame;
			std::vector<Vec3> Lay[2], Drawn[2], Last[2];
			const double Fps = 60.0;
			for (int K = 0; K <= int(10.0 * Fps); ++K)
			{
				const double Time = double(K) / Fps;
				Ropes.Begin(Time, Frame, &Field, &Round);
				int Job[2];
				for (int Sd = 0; Sd < 2; ++Sd)
				{
					const double Slack = Tack.Lay(Time, Sd == 0, Lay[Sd]);
					Job[Sd] = Ropes.Submit(uint32_t(Sd + 1), 0.45, Slack, Lay[Sd]);
				}
				for (int J = 0; J < Ropes.NumJobs(); ++J) Ropes.RunJob(J);
				for (int Sd = 0; Sd < 2; ++Sd)
				{
					const std::vector<Vec3>* Loose = Ropes.Result(Job[Sd]);
					Drawn[Sd] = Loose ? *Loose : Lay[Sd];
					if (Loose)
					{
						Vec3 N;
						for (size_t I = 0; I + 1 < Loose->size(); ++I) for (int J = 0; J < 5; ++J) TackDeep[Rule] = std::max(TackDeep[Rule], -RopeSim::CapsuleDistance(Round[0], RopeSim::Lerp((*Loose)[I], (*Loose)[I + 1], double(J) / 4.0), N));
						const double Rest = Ropes.RestOf(uint32_t(Sd + 1));
						if (Rest > 0.0) TackStrain[Rule] = std::max(TackStrain[Rule], RopeSim::PolyLength(*Loose) / Rest - 1.0);
					}
					if (K > 0) TackJump[Rule] = std::max(TackJump[Rule], LooseApart(Drawn[Sd], Last[Sd]));
					Last[Sd] = Drawn[Sd];
					if (Sd == 1 && Time > FLooseTack::TackStart + FLooseTack::TackSeconds && !Loose && TackAgain[Rule] < 0.0) TackAgain[Rule] = Time - FLooseTack::TackStart - FLooseTack::TackSeconds;
				}
				Ropes.End();
			}
			TackRelays[Rule] = Ropes.Relays();
		}
		R.Lines.push_back(Fmt("a tack, the sheets changing over 1.2 s before the clew is across. Hauled all the same: stretched %.1f%% round the mast, %.1f cm the most a place moved in a frame, %.1f mm into the mast",
			100.0 * TackStrain[0], TackJump[0], 10.0 * TackDeep[0]));
		R.Lines.push_back(Fmt("not hauled until the clew brings it round: stretched %.2f%% at most (pass under 5), %.1f cm in a frame (pass under 12), %.2f mm into the mast (pass under %.2f)",
			100.0 * TackStrain[1], TackJump[1], 10.0 * TackDeep[1], 5.0 * 0.45));
		R.Lines.push_back(Fmt("laid again by a fail-safe %.0f times, hauled, and %.0f times, not hauled (pass: 0); the new working sheet hauled tight and the lay again %.2f s after the clew is across (pass under 2.5)",
			double(TackRelays[0]), double(TackRelays[1]), TackAgain[1]));
		const bool bTack = TackRelays[1] == 0 && TackDeep[1] < 0.5 * 0.45 && TackJump[1] < 12.0 && TackAgain[1] > 0.0 && TackAgain[1] < 2.5 && TackStrain[1] < 0.05;

		// 2. An overlapping genoa's lazy sheet (SailingSim.Visual.SheetClearance, Bluebonnet on the PC, Dec 3 2026): with the
		// clew forward of the mast the lay goes over the cabin top in front of the mast, and the loose sheet lies there.
		// The clew comes aft past the mast and the lay changes its way: across the boat aft of the mast. A rope cannot
		// follow through the mast and nothing will bring it round: it lies round the front, not hauled into the mast, and
		// after CaughtSeconds it is laid again, the lay's side.
		const Vec3 Lead(130.0, -78.0, 22.5);
		auto LayAt = [&](double Time, double Aft, std::vector<Vec3>& Out)
		{
			const double U = std::clamp((Time - 2.0) / 1.2, 0.0, 1.0);
			const double S = 0.5 - 0.5 * std::cos(kSimPi * U);
			const Vec3 Clew(300.0 - Aft * S, 55.0 + 10.0 * S, 110.0);
			// (UpdateModelRig: the via on the centreline level with the clew once the clew is aft of it)
			const Vec3 Via(std::min(250.0, Clew.X), 0.0, 73.5);
			Out.clear();
			LooseLayLine(Clew, Via, 0.03, Out);
			LooseLayLine(Via, Lead, 0.05, Out);
			const double L0 = (Via - Clew).Length(), L1 = (Lead - Via).Length();
			return (0.03 * L0 + 0.05 * L1) / (L0 + L1);
		};
		// (Rule 0: without the rule; 1: with it; 2: with it, the clew stopping level with the mast, so the lay itself goes
		// through the mast and has no side: the rope must not be laid again and again, and after CaughtSeconds it is
		// hauled like any other. 3: the same with a post 12 cm in radius, so the way round it is 6% longer than the lay
		// through it: the rope is drawn snug to the post and keeps the rope it needs. At 47b63e0 a rope stretched 3% for
		// half a second was laid again: here once, through the post, 9.6 cm deep; in the game three times in one tack of
		// the J/22, Inputs/pr869/mac-47b63e0/game.)
		std::vector<FCapsule> Thick = Round;
		Thick[0].R = 12.0;
		double Wrong[4] = { 0.0, 0.0, 0.0, 0.0 }, Deep[4] = { 0.0, 0.0, 0.0, 0.0 }, EndFront[4] = { 0.0, 0.0, 0.0, 0.0 }, Strain[4] = { 0.0, 0.0, 0.0, 0.0 };
		int Relays[4] = { 0, 0, 0, 0 };
		bool bFrontFirst = true;
		const double CaughtSeconds = RopeSim::FLooseSettings().CaughtSeconds;
		for (int Rule = 0; Rule < 4; ++Rule)
		{
			FLooseRopes Ropes;
			if (Rule == 0) Ropes.Set.CaughtSeconds = -1.0;
			const double Aft = Rule >= 2 ? 62.0 : 72.0;
			const std::vector<FCapsule>& Posts = Rule == 3 ? Thick : Round;
			FFrame Frame;
			std::vector<Vec3> Lay;
			const double Fps = 60.0;
			for (int K = 0; K <= int(8.0 * Fps); ++K)
			{
				const double Time = double(K) / Fps;
				const double Slack = LayAt(Time, Aft, Lay);
				Ropes.Begin(Time, Frame, &Field, &Posts);
				const int Job = Ropes.Submit(1, 0.45, Slack, Lay);
				Ropes.RunJob(Job);
				const std::vector<Vec3>* Loose = Ropes.Result(Job);
				const std::vector<Vec3>& Drawn = Loose ? *Loose : Lay;
				// (the drawn sheet and its lay on different sides of the mast: counted here by where each crosses the mast's
				// station, not by the layer's own count)
				double LayX = -1e9, DrawnX = -1e9;
				for (const Vec3& P : Lay) if (std::fabs(P.Y) < 5.0) LayX = std::max(LayX, P.X);
				for (size_t I = 0; I + 1 < Drawn.size(); ++I)
				{
					const Vec3& P0 = Drawn[I];
					const Vec3& P1 = Drawn[I + 1];
					if (P0.Y * P1.Y <= 0.0 && P0.Y != P1.Y) DrawnX = std::max(DrawnX, P0.X + (P1.X - P0.X) * P0.Y / (P0.Y - P1.Y));
				}
				const bool bWrong = (LayX > 240.0) != (DrawnX > 240.0);
				if (bWrong) Wrong[Rule] += 1.0 / Fps;
				if (Time > 1.5 && Time < 2.0 && DrawnX < 245.0) bFrontFirst = false;
				// (the thick post stands in the lay from the start: looked at once the rope has been pushed out of it)
				if (Loose && (Rule != 3 || Time > 1.0))
				{
					Vec3 N;
					for (size_t I = 0; I + 1 < Drawn.size(); ++I) for (int J = 0; J < 5; ++J) Deep[Rule] = std::max(Deep[Rule], -RopeSim::CapsuleDistance(Posts[0], RopeSim::Lerp(Drawn[I], Drawn[I + 1], double(J) / 4.0), N));
					const double Rest = Ropes.RestOf(1);
					if (Rest > 0.0) Strain[Rule] = std::max(Strain[Rule], RopeSim::PolyLength(Drawn) / Rest - 1.0);
				}
				if (K == int(8.0 * Fps)) EndFront[Rule] = DrawnX - 240.0;
				Ropes.End();
			}
			Relays[Rule] = Ropes.Relays();
		}
		R.Lines.push_back(std::string("a genoa's clew coming aft past the mast. Before it does the loose sheet lies round the front of the mast: ") + (bFrontFirst ? "yes" : "NO"));
		R.Lines.push_back(Fmt("hauled all the same: %.2f s the wrong side of the mast from its lay, stretched %.1f%% at most, %.1f mm into the mast, laid again %.0f times",
			Wrong[0], 100.0 * Strain[0], 10.0 * Deep[0], double(Relays[0])));
		R.Lines.push_back(Fmt("not hauled: %.2f s the wrong side (pass under %.2f), stretched %.2f%% at most (pass under 1)", Wrong[1], CaughtSeconds + 0.25, 100.0 * Strain[1]));
		R.Lines.push_back(Fmt("and %.1f mm into the mast (pass under %.2f, half the rope's radius)", 10.0 * Deep[1], 5.0 * 0.45));
		R.Lines.push_back(Fmt("then laid again %.0f times (pass: 1), ending %.0f cm from the mast's station (pass: aft of it)", double(Relays[1]), EndFront[1]));
		R.Lines.push_back(Fmt("the clew stopping level with the mast (the lay goes through it): laid again %.0f times in 6 s (pass: 1 at most), stretched %.2f%% at most (pass under 3)",
			double(Relays[2]), 100.0 * Strain[2]));
		R.Lines.push_back(Fmt("the same with a post 12 cm in radius (6%% further round than through): laid again %.0f times in 6 s (pass: 0), stretched %.2f%% at most (pass under 4), %.1f mm into the post (pass under %.2f)",
			double(Relays[3]), 100.0 * Strain[3], 10.0 * Deep[3], 5.0 * 0.45));
		R.bPass = Relays[3] == 0 && Strain[3] < 0.04 && Deep[3] < 0.5 * 0.45 && bTack && bFrontFirst && Wrong[1] < CaughtSeconds + 0.25 && Strain[1] < 0.01 && Deep[1] < 0.5 * 0.45 && Relays[1] == 1 && EndFront[1] < 0.0 && Relays[2] <= 1 && Strain[2] < 0.03;
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimLooseRules()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: the loose layer's rules";
		R.bPass = true;
		const FHeightField Field = LooseModelField(3.0);
		const FLooseTack Tack;
		FFrame Frame;
		auto Run = [&](FLooseRopes& Ropes, double Time, const std::vector<std::vector<Vec3>>& Lays, const std::vector<double>& Slacks, std::vector<std::vector<Vec3>>& Out)
		{
			Ropes.Begin(Time, Frame, &Field, nullptr);
			std::vector<int> Jobs;
			for (size_t K = 0; K < Lays.size(); ++K) Jobs.push_back(Ropes.Submit(uint32_t(K + 1), 0.45, Slacks[K], Lays[K]));
			for (int J = 0; J < Ropes.NumJobs(); ++J) Ropes.RunJob(J);
			Out.assign(Lays.size(), std::vector<Vec3>());
			for (size_t K = 0; K < Lays.size(); ++K) if (const std::vector<Vec3>* Loose = Ropes.Result(Jobs[K])) Out[K] = *Loose;
			Ropes.End();
		};
		// 1. A tight piece is the lay and costs nothing; a short one too; one laid under the roof (through the trunk,
		// where the height field knows nothing) too.
		{
			std::vector<std::vector<Vec3>> Lays(4), Out;
			LooseLayLine(Vec3(300.0, 55.0, 110.0), Vec3(130.0, 78.0, 22.5), 0.0005, Lays[0]);
			Lays[1] = { Vec3(300.0, 90.0, 60.0), Vec3(303.0, 90.0, 55.0), Vec3(306.0, 90.0, 60.0) };
			Lays[2] = { Vec3(100.0, -90.0, 40.0), Vec3(170.0, 0.0, 30.0), Vec3(240.0, 90.0, 40.0) };
			LooseLayLine(Vec3(300.0, 90.0, 110.0), Vec3(130.0, 100.0, 22.5), 0.03, Lays[3]);
			FLooseRopes Ropes;
			for (int K = 0; K <= 60; ++K) Run(Ropes, double(K) / 60.0, Lays, { 0.0005, 0.05, 0.05, 0.03 }, Out);
			const bool bOk = Out[0].empty() && Out[1].empty() && Out[2].empty() && !Out[3].empty() && Ropes.NumLoose() == 1;
			R.Lines.push_back(std::string("a tight piece, a 12 cm piece and one laid under the roof are the lay; the slack one beside them is loose: ") + (bOk ? "yes" : "NO"));
			R.bPass = R.bPass && bOk;
		}
		// 2. The budget: three slack 3 m sheets with room for one and a half: one loose, and never more points than the budget.
		{
			std::vector<std::vector<Vec3>> Lays(3), Out;
			for (int K = 0; K < 3; ++K) LooseLayLine(Vec3(300.0, 90.0 + 5.0 * K, 110.0), Vec3(20.0, 100.0 + 5.0 * K, 22.5), 0.03, Lays[size_t(K)]);
			FLooseRopes Ropes;
			Ropes.Set.PointBudget = 100;
			int Most = 0;
			for (int K = 0; K <= 60; ++K) { Run(Ropes, double(K) / 60.0, Lays, { 0.03, 0.03, 0.03 }, Out); Most = std::max(Most, Ropes.NumLoosePoints()); }
			const bool bOk = Ropes.NumLoose() == 1 && Most <= 100 && !Out[0].empty() && Out[1].empty() && Out[2].empty();
			R.Lines.push_back(Fmt("three slack sheets and a budget of 100 points: %.0f loose, %.0f points at most", double(Ropes.NumLoose()), double(Most)));
			R.bPass = R.bPass && bOk;
			// 3. A piece not handed over is forgotten.
			Lays.resize(1);
			Run(Ropes, 61.0 / 60.0, Lays, { 0.03 }, Out);
			R.Lines.push_back(Fmt("two of them not handed over the next frame: %.0f piece kept", double(Ropes.NumPieces())));
			R.bPass = R.bPass && Ropes.NumPieces() == 1;
		}
		// 4. The same clock again gives the same rope to the bit (photo mode holds the world), and so does the whole run again.
		{
			bool bHeld = true, bSame = true;
			std::vector<std::vector<Vec3>> Lays(2), First, Again, Other;
			FLooseRopes A, B;
			for (int K = 0; K <= 240; ++K)
			{
				const double Time = double(K) / 60.0;
				const double S0 = Tack.Lay(Time, true, Lays[0]), S1 = Tack.Lay(Time, false, Lays[1]);
				Run(A, Time, Lays, { S0, S1 }, First);
				Run(B, Time, Lays, { S0, S1 }, Other);
				if (K % 40 == 39)
				{
					Run(A, Time, Lays, { S0, S1 }, Again);
					Run(B, Time, Lays, { S0, S1 }, Other);
					for (size_t Sd = 0; Sd < 2; ++Sd)
					{
						bHeld = bHeld && First[Sd].size() == Again[Sd].size();
						for (size_t I = 0; bHeld && I < First[Sd].size(); ++I) bHeld = (First[Sd][I] - Again[Sd][I]).Length() == 0.0;
					}
				}
				for (size_t Sd = 0; Sd < 2; ++Sd)
				{
					bSame = bSame && First[Sd].size() == Other[Sd].size();
					for (size_t I = 0; bSame && I < First[Sd].size(); ++I) bSame = (First[Sd][I] - Other[Sd][I]).Length() == 0.0;
				}
			}
			R.Lines.push_back(std::string("a held clock gives the same ropes to the bit: ") + (bHeld ? "yes" : "NO") + "; the run again does: " + (bSame ? "yes" : "NO"));
			R.bPass = R.bPass && bHeld && bSame;
		}
		// 5. A jump (the boat put somewhere else, a restart): a slack sheet two seconds old has its ends moved 2 m in one
		// frame, then the clock is set back. Each time it is on the new lay that frame, not stretched across the boat.
		{
			std::vector<std::vector<Vec3>> Lays(1), Out;
			LooseLayLine(Vec3(300.0, 90.0, 110.0), Vec3(130.0, 100.0, 22.5), 0.03, Lays[0]);
			FLooseRopes Ropes;
			for (int K = 0; K <= 120; ++K) Run(Ropes, double(K) / 60.0, Lays, { 0.03 }, Out);
			const double Before = Out[0].empty() ? 0.0 : LooseApart(Out[0], Lays[0]);
			Lays[0].clear();
			LooseLayLine(Vec3(100.0, -90.0, 110.0), Vec3(20.0, -100.0, 22.5), 0.03, Lays[0]);
			Run(Ropes, 121.0 / 60.0, Lays, { 0.03 }, Out);
			const double Moved = Out[0].empty() ? 0.0 : LooseApart(Out[0], Lays[0]);
			for (int K = 122; K <= 180; ++K) Run(Ropes, double(K) / 60.0, Lays, { 0.03 }, Out);
			Run(Ropes, 0.0, Lays, { 0.03 }, Out);
			const double SetBack = Out[0].empty() ? 0.0 : LooseApart(Out[0], Lays[0]);
			const bool bOk = Moved < 1.0 && SetBack < 1.0 && Ropes.Jumps() == 2 && Ropes.Relays() == 0 && Ropes.NumLoose() == 1;
			R.Lines.push_back(Fmt("a slack sheet two seconds old (%.1f cm off its lay), its ends moved 2 m in a frame: %.2f cm from the new lay that frame; the clock set back: %.2f cm (pass: under 1)", Before, Moved, SetBack));
			R.bPass = R.bPass && bOk;
		}
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimLooseCost()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: what the loose layer costs a frame";
		// The tack's two sheets with eight more slack lines beside them, at 45 frames a second for ten seconds: the time a
		// frame, all of it and the worst (printed, not a pass mark: the gate's frame rate is the judge).
		const FHeightField Field = LooseModelField();
		const FLooseTack Tack;
		FLooseRopes Ropes;
		FFrame Frame;
		std::vector<std::vector<Vec3>> Lays(10);
		for (int K = 2; K < 10; ++K) LooseLayLine(Vec3(300.0, 62.0 + 4.0 * K, 110.0), Vec3(60.0, 70.0 + 4.0 * K, 22.5), 0.02, Lays[size_t(K)]);
		double Total = 0.0, Worst = 0.0;
		int Frames = 0, MostPoints = 0, MostAwake = 0;
		for (int K = 0; K <= 450; ++K)
		{
			const double Time = double(K) / 45.0;
			const double S0 = Tack.Lay(Time, true, Lays[0]), S1 = Tack.Lay(Time, false, Lays[1]);
			// (the boat rolling, so nothing sleeps)
			const double Roll = 0.2 * std::sin(2.0 * kSimPi * 0.4 * Time);
			Frame.Gravity = Vec3(0.0, kSimG * std::sin(Roll), -kSimG * std::cos(Roll));
			const auto T0 = std::chrono::steady_clock::now();
			Ropes.Begin(Time, Frame, &Field, nullptr);
			for (size_t J = 0; J < Lays.size(); ++J) Ropes.Submit(uint32_t(J + 1), 0.45, J == 0 ? S0 : J == 1 ? S1 : 0.02, Lays[J]);
			for (int J = 0; J < Ropes.NumJobs(); ++J) Ropes.RunJob(J);
			Ropes.End();
			const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
			Total += Ms;
			Worst = std::max(Worst, Ms);
			++Frames;
			MostPoints = std::max(MostPoints, Ropes.NumLoosePoints());
			MostAwake = std::max(MostAwake, Ropes.NumAwake());
		}
		R.Lines.push_back(Fmt("ten pieces, up to %.0f points loose and %.0f pieces awake: %.3f ms a frame at 45 fps, %.3f at worst, on one thread here", double(MostPoints), double(MostAwake),
			Total / std::max(Frames, 1), Worst));
		R.Lines.push_back(Fmt("laid again by a fail-safe %.0f times (pass: 0)", double(Ropes.Relays())));
		R.bPass = Ropes.Relays() == 0 && MostPoints > 300;
		return R;
	}
}

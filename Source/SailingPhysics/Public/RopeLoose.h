#pragma once

#include "RopeSim.h"

#include <cstdint>
#include <memory>

namespace Sailing
{
	/**
	 * Rope physics in the game (docs/rope-sim/): what stands between the rope solver (RopeSim.h) and a boat's drawn ropes.
	 * Plain C++, so scripts/rope-check.sh runs it.
	 *
	 *   FHeightField is the boat as a rope meets it: the top of whatever is solid under each point of a grid, found by
	 *   asking the game's own "is this point in the boat" (the cabin trunk, the cockpit well, a catamaran's nets), so the
	 *   rope and the lay agree about where the boat is. A rope lies on it, slides off its edges and hangs down its sides.
	 *   It is on the safe side everywhere (its solid is the boat grown by a cell), and it knows nothing under an overhang:
	 *   a rope that has to pass under something (FLooseSettings::BuriedCm) is left to the lay.
	 *
	 *   FLooseRopes keeps one solver rope for each piece of rope a boat draws, whatever boat and whatever rope: the piece's
	 *   laid path comes in every frame (RopeLay.h: where it starts and ends, how long it is, the way round the boat), and
	 *   what comes out is the same piece as a loose rope: hanging, swinging with the boat, lying on the deck. A piece
	 *   pulled tight is the lay itself and costs nothing. Between the two the drawn rope moves over a quarter second, so
	 *   nothing jumps. A rope's length follows the lay's at the speed hands haul and ease, never shorter than the straight
	 *   line between its ends: a sheet let go at a tack falls slack and is taken up, not redrawn.
	 *
	 * Drawing only, on the clock it is handed, no randomness (online rules 1, 3 and 5), as RopeSim.h.
	 */
	namespace RopeSim
	{
		/** A round thing a rope lies against: a mast, a sailor's thigh. */
		struct FCapsule
		{
			Vec3 A;
			Vec3 B;
			double R = 0.0;
			bool bArm = false;   // an arm: a rope made fast within reach of Hand is in that hand, and the arm is not in its way
			Vec3 Hand;
			bool bPost = false;  // a post (the mast): nothing passes over its ends, so a rope is on one side of it or the other
		};

		inline double CapsuleDistance(const FCapsule& C, const Vec3& P, Vec3& OutNormal)
		{
			const Vec3 Axis = C.B - C.A;
			const double Len2 = Axis.Dot(Axis);
			const double U = Len2 > 1e-12 ? std::clamp((P - C.A).Dot(Axis) / Len2, 0.0, 1.0) : 0.0;
			const Vec3 Off = P - (C.A + Axis * U);
			const double Dist = Off.Length();
			OutNormal = Dist > 1e-9 ? Off / Dist : Vec3(0.0, 0.0, 1.0);
			return Dist - C.R;
		}

		/** Do two paths with the same ends pass a post on different sides: how often the loop out along Path and back along
		 *  Other goes round the post's axis (0: the same side). Counted where the loop crosses a half-plane from the axis. */
		inline int TurnsRound(const FCapsule& C, const std::vector<Vec3>& Path, const std::vector<Vec3>& Other)
		{
			const Vec3 Axis = C.B - C.A;
			const double Len = Axis.Length();
			if (Len < 1e-9 || Path.size() < 2 || Other.size() < 2) return 0;
			const Vec3 D = Axis / Len;
			const Vec3 Side = std::fabs(D.X) < 0.9 ? Vec3(1.0, 0.0, 0.0) : Vec3(0.0, 1.0, 0.0);
			const Vec3 U = (Side - D * Side.Dot(D)).Normalized();
			const Vec3 V = D.Cross(U);
			int Turns = 0;
			bool bHave = false;
			double U0 = 0.0, V0 = 0.0;
			auto Step = [&](const Vec3& P)
			{
				const Vec3 Off = P - C.A;
				const double U1 = Off.Dot(U), V1 = Off.Dot(V);
				if (bHave && (V0 > 0.0) != (V1 > 0.0) && U0 + (U1 - U0) * V0 / (V0 - V1) > 0.0) Turns += V1 > V0 ? 1 : -1;
				U0 = U1;
				V0 = V1;
				bHave = true;
			};
			for (size_t I = 0; I < Path.size(); ++I) Step(Path[I]);
			for (size_t I = Other.size(); I-- > 0; ) Step(Other[I]);
			Step(Path[0]);
			return Turns;
		}

		/** Does a path pass inside a capsule (looked at every radius or so along it). */
		inline bool PathInside(const FCapsule& C, const std::vector<Vec3>& Path)
		{
			Vec3 N;
			for (size_t I = 0; I + 1 < Path.size(); ++I)
			{
				const int Steps = std::clamp(int((Path[I + 1] - Path[I]).Length() / std::max(C.R, 1.0)) + 1, 1, 64);
				for (int K = 0; K <= Steps; ++K) if (CapsuleDistance(C, Path[I] + (Path[I + 1] - Path[I]) * (double(K) / double(Steps)), N) < 0.0) return true;
			}
			return false;
		}

		/** Where a lazy jib sheet's lay crosses the boat when the sheet is a loose rope: in front of the mast, as a real one
		 *  lies. In a tack the clew goes round the mast's front and takes its sheets with it, so a sheet laid across behind
		 *  the mast (a model's LazySheetVia a hand's width aft of it) is wound once round the mast at every tack, and the
		 *  rope can only be laid again (RopeLayChecks::SimLooseFront; the J/22 in SailingSim.Visual.SheetClearance on the
		 *  PC, Dec 3 2026). Returns how far forward of the post's axis the crossing is, for the straight run from there to
		 *  a lead LeadAft behind the axis and LeadOut out from the centreline to pass the post (PostR, as the ropes meet
		 *  it) by the rope's radius and Clear; no further than four times that. */
		inline double LazySheetFront(double PostR, double RopeR, double LeadAft, double LeadOut, double Clear = 3.0)
		{
			const double Need = PostR + RopeR + Clear;
			const double Out = std::fabs(LeadOut), Aft = std::max(LeadAft, 0.0);
			// (the line from (d, 0) to (-Aft, Out) passes the axis d Out / hypot(d + Aft, Out) off: that is Need)
			double D = 4.0 * Need;
			if (Out > 1.05 * Need) D = (Need * Need * Aft + Need * Out * std::sqrt(Aft * Aft + Out * Out - Need * Need)) / (Out * Out - Need * Need);
			return std::clamp(D, Need, 4.0 * Need);
		}

		inline double PolyLength(const std::vector<Vec3>& Line)
		{
			double L = 0.0;
			for (size_t I = 0; I + 1 < Line.size(); ++I) L += (Line[I + 1] - Line[I]).Length();
			return L;
		}

		class FHeightField
		{
		public:
			/** The grid's cell for a box, no finer than MinCell and with no more than MaxNodes nodes (a ship gets a coarser
			 *  grid than a dinghy, and the same time to bake). */
			static double CellFor(const Vec3& Lo, const Vec3& Hi, double MinCell, int MaxNodes)
			{
				const double Area = std::max(Hi.X - Lo.X, 1.0) * std::max(Hi.Y - Lo.Y, 1.0);
				return std::max(MinCell, std::sqrt(Area / double(std::max(MaxNodes, 16))));
			}

			/** Ask Inside(point) down each column of the box, from the top, every ScanStep (finer than the thinnest thing
			 *  aboard that matters), and keep the top of the first solid found (to half a millimetre); no solid: the box's
			 *  bottom. Then each node takes the highest of itself and its eight neighbours, so the straight lines between
			 *  nodes are never under the boat's surface where it steps (a trunk's side, the deck's edge).
			 *  (To save asking: the highest solid is found first on every CoarseCm-th column, and the rest are asked from
			 *  CoarseMargin over that down. Nothing narrower than CoarseCm stands that much higher than all the rest.) */
			template <typename InsideFn>
			void Bake(const Vec3& Lo, const Vec3& Hi, double InCell, double ScanStep, const InsideFn& Inside, double CoarseCm = 15.0, double CoarseMargin = 25.0)
			{
				X0 = Lo.X;
				Y0 = Lo.Y;
				Floor = Lo.Z;
				Cell = std::max(InCell, 1e-3);
				NX = std::max(2, int(std::ceil((Hi.X - Lo.X) / Cell)) + 1);
				NY = std::max(2, int(std::ceil((Hi.Y - Lo.Y) / Cell)) + 1);
				std::vector<float> Raw(size_t(NX) * size_t(NY), float(Floor));
				const int Levels = std::max(1, int(std::ceil((Hi.Z - Lo.Z) / std::max(ScanStep, 1e-3))));
				const double Step = (Hi.Z - Lo.Z) / double(Levels);
				// The top of the solid in a column, asked from level K0 down.
				auto ColumnTop = [&](double X, double Y, int K0)
				{
					for (int K = K0; K <= Levels; ++K)
					{
						double In = Hi.Z - Step * double(K);
						if (!Inside(Vec3(X, Y, In))) continue;
						double Out = K > 0 ? In + Step : In;
						for (int Half = 0; Half < 8 && K > K0 && Out - In > 0.05; ++Half)
						{
							const double Mid = 0.5 * (In + Out);
							if (Inside(Vec3(X, Y, Mid))) In = Mid; else Out = Mid;
						}
						return Out;
					}
					return Floor;
				};
				const int Stride = std::max(1, int(std::lround(CoarseCm / Cell)));
				double CoarseTop = Floor;
				for (int J = 0; J < NY; J += Stride)
				{
					for (int I = 0; I < NX; I += Stride) CoarseTop = std::max(CoarseTop, ColumnTop(X0 + double(I) * Cell, Y0 + double(J) * Cell, 0));
				}
				const int From = Stride > 1 ? std::clamp(int(std::floor((Hi.Z - (CoarseTop + CoarseMargin)) / Step)), 0, Levels) : 0;
				for (int J = 0; J < NY; ++J)
				{
					for (int I = 0; I < NX; ++I) Raw[size_t(J) * size_t(NX) + size_t(I)] = float(ColumnTop(X0 + double(I) * Cell, Y0 + double(J) * Cell, From));
				}
				H.assign(Raw.size(), float(Floor));
				Highest = Floor;
				for (int J = 0; J < NY; ++J)
				{
					for (int I = 0; I < NX; ++I)
					{
						float Top = float(Floor);
						for (int DJ = -1; DJ <= 1; ++DJ)
						{
							for (int DI = -1; DI <= 1; ++DI)
							{
								const int II = I + DI, JJ = J + DJ;
								if (II < 0 || JJ < 0 || II >= NX || JJ >= NY) continue;
								Top = std::max(Top, Raw[size_t(JJ) * size_t(NX) + size_t(II)]);
							}
						}
						H[size_t(J) * size_t(NX) + size_t(I)] = Top;
						Highest = std::max(Highest, double(Top));
					}
				}
			}

			bool Valid() const { return NX >= 2 && NY >= 2 && !H.empty(); }
			int NumNodes() const { return NX * NY; }
			double CellSize() const { return Cell; }
			double Top() const { return Highest; }

			/** How far P is from the boat (negative inside) and the way out: its height over the surface under it, turned by
			 *  the surface's slope there (exact over a flat or evenly sloping deck; beside a step, the way out is sideways).
			 *  Well clear above everything it is the height over the highest thing aboard, which is never too much. */
			double Distance(const Vec3& P, Vec3& OutNormal) const
			{
				OutNormal = Vec3(0.0, 0.0, 1.0);
				if (!Valid()) return 1e9;
				if (P.Z - Highest > 8.0) return P.Z - Highest;
				const double U = (P.X - X0) / Cell, V = (P.Y - Y0) / Cell;
				if (!(U >= 0.0) || !(V >= 0.0) || U > double(NX - 1) || V > double(NY - 1)) return P.Z - Floor;
				const int I = std::min(int(U), NX - 2), J = std::min(int(V), NY - 2);
				const double Fx = U - double(I), Fy = V - double(J);
				const size_t At = size_t(J) * size_t(NX) + size_t(I);
				const double H00 = H[At], H10 = H[At + 1], H01 = H[At + size_t(NX)], H11 = H[At + size_t(NX) + 1];
				const double Hx0 = H00 + (H10 - H00) * Fx, Hx1 = H01 + (H11 - H01) * Fx;
				const double Height = Hx0 + (Hx1 - Hx0) * Fy;
				const double Gx = ((H10 - H00) * (1.0 - Fy) + (H11 - H01) * Fy) / Cell, Gy = (Hx1 - Hx0) / Cell;
				const double Inv = 1.0 / std::sqrt(1.0 + Gx * Gx + Gy * Gy);
				OutNormal = Vec3(-Gx * Inv, -Gy * Inv, Inv);
				return (P.Z - Height) * Inv;
			}

		private:
			std::vector<float> H;
			double X0 = 0.0;
			double Y0 = 0.0;
			double Floor = 0.0;
			double Cell = 1.0;
			double Highest = 0.0;
			int NX = 0;
			int NY = 0;
		};

		/** What one piece of rope can touch: the boat and the round things near it. */
		struct FBoatField
		{
			const FHeightField* Heights = nullptr;
			const FCapsule* const* Near = nullptr;
			int NumNear = 0;

			double operator()(const Vec3& P, Vec3& OutNormal) const
			{
				double Best = 1e9;
				OutNormal = Vec3(0.0, 0.0, 1.0);
				if (Heights) Best = Heights->Distance(P, OutNormal);
				for (int K = 0; K < NumNear; ++K)
				{
					Vec3 N;
					const double D = CapsuleDistance(*Near[K], P, N);
					if (D < Best) { Best = D; OutNormal = N; }
				}
				return Best;
			}
		};

		/** The feel of the game's ropes: what Bean set on the preview (docs/rope-sim/preview.html), Dec 2 2026:
		 *  "Rope feel: swing 0.10, wriggle 14, limp 4.00, grip 0.40, settle 5, wind 45%, block 0.005" (the preview's
		 *  Lively). Livelier than FSettings' own values, which stay the solver checks' reference rope. */
		inline FSettings GameFeel()
		{
			FSettings Feel;
			Feel.Damping = 0.10;                    // swing
			Feel.BendDamping = 14.0;                // wriggle
			Feel.BendCompliance = 4.00e-3;          // limp (shown in thousandths)
			Feel.Friction = 0.40;                   // grip
			Feel.ContactDamping = 5.0;              // settle
			Feel.DragPerLength = 0.0011 * 0.45;     // wind: 45% of a 9 mm braid's drag
			Feel.FittingFriction = 0.005;           // block
			return Feel;
		}

		struct FLooseSettings
		{
			FSettings Rope = GameFeel();   // the feel (the preview's sliders)
			double SegmentCm = 5.0;        // a piece's points are this far apart when it is built,
			int MinSegments = 6;
			int MaxSegments = 96;          // and it is built again when its length has taken them to twice or half that
			double MinLengthCm = 15.0;     // shorter pieces are the lay
			double LooseAbove = 0.004;     // a piece the lay gives more slack than this is a loose rope;
			double LayBelow = 0.002;       // back under this, and its length caught up, it is the lay again
			double HaulSpeed = 170.0;      // cm/s: how fast a rope's length comes in (hand over hand)
			double EaseSpeed = 150.0;      // and goes out, when nothing pulls it out faster
			double TautSlack = 0.0005;     // a rope is never shorter than the straight line between its ends, and this
			double MixSeconds = 0.25;      // lay to loose and back, on the drawn rope
			double BuriedCm = 6.0;         // a laid point this far under the height field is under an overhang: the piece is the lay
			double HandReach = 25.0;       // FCapsule::bArm
			int PointBudget = 900;         // loose points at once, the boat over: a piece that would pass it waits as the lay
			double HaulFreeStrain = 0.015; // stretched more than this a rope is hauled slower (hauling itself stretches it 1 to 2%),
			double StuckStrain = 0.03;     // and at this not at all; past it the rope is given what it is short of
			double StuckSeconds = 0.5;     // a rope whose lay is tight, with more rope out than its lay, that will not come for this long: laid again
			double OverStrain = 0.25;      // a rope whose lay is slack, with this much more rope out than its lay and OverCm,
			double OverCm = 20.0;          // that will not come for CaughtSeconds: laid again
			double CaughtSeconds = 1.5;    // the wrong side of a post (FCapsule::bPost) from its lay: not hauled, for this long; then laid again (under 0: neither)
			double RunStrain = 0.002;      // stretched more than this, a rope runs out through its block (see RunJob)
			double JumpCm = 60.0;          // an end moved this far in a frame, and faster than JumpSpeed (the boat put
			double JumpSpeed = 3000.0;     // somewhere else, a restart), or the clock set: the rope starts again from the lay
			double JumpSeconds = 0.5;
			double SettleSeconds = 0.0;    // this long after the ropes start (their first frame, a jump, Reset: the boat was put down a
			                               // moment ago and her jib is still finding its side, behind the mast as likely as round it) a rope
			                               // the wrong side of a post goes back to its lay at once, not after CaughtSeconds: there is
			                               // nothing of it to keep yet (the game: 3 s; 0: never)
		};

		class FLooseRopes
		{
		public:
			FLooseSettings Set;

			/** Start a frame: the world's clock, what the boat is doing, the boat's shape (null: open air) and the round
			 *  things aboard (both must stay as they are until End). */
			void Begin(double InTime, const FFrame& InFrame, const FHeightField* InHeights, const std::vector<FCapsule>* InCapsules)
			{
				bJump = bBegun && (InTime < Time - 1e-9 || InTime - Time > Set.JumpSeconds);
				Dt = bBegun ? std::clamp(InTime - Time, 0.0, 0.1) : 0.0;
				Since = bBegun && !bJump ? Since + Dt : 0.0;
				bBegun = true;
				Time = InTime;
				Frame = InFrame;
				Heights = InHeights && InHeights->Valid() ? InHeights : nullptr;
				Capsules = InCapsules;
				Jobs.clear();
				++FrameCount;
			}

			/** One piece of rope this frame: who it is (the same Key every frame for the same piece of rope), its radius,
			 *  the slack the rig gives it (extra length as a share) and its laid path, end to end. Returns its job, or -1
			 *  (no path, or the key given twice: the lay). */
			int Submit(uint32_t Key, double RadiusCm, double Slack, const std::vector<Vec3>& Lay)
			{
				if (Lay.size() < 2) return -1;
				FPiece* Piece = nullptr;
				for (const std::unique_ptr<FPiece>& Have : Pieces) if (Have->Key == Key) { Piece = Have.get(); break; }
				if (!Piece)
				{
					Pieces.push_back(std::make_unique<FPiece>());
					Piece = Pieces.back().get();
					Piece->Key = Key;
				}
				if (Piece->Seen == FrameCount) return -1;
				// (last frame's lay is what was drawn if the piece was the lay then: a rope let go starts from there)
				Piece->bHadPrev = Piece->Seen == FrameCount - 1;
				Piece->Seen = FrameCount;
				Piece->PrevLay.swap(Piece->Lay);
				Piece->Lay = Lay;
				Piece->RadiusCm = RadiusCm;
				Piece->Slack = Slack;
				// The budget is settled here, in the order the pieces come (RunJob may be on any thread).
				Piece->bRoom = true;
				if (!Piece->bLoose)
				{
					const int Points = SegmentsFor(PolyLength(Lay)) + 1;
					Piece->bRoom = LoosePoints + Points <= Set.PointBudget;
					if (Piece->bRoom && Slack > Set.LooseAbove) LoosePoints += Points;
				}
				Jobs.push_back(Piece);
				return int(Jobs.size()) - 1;
			}

			int NumJobs() const { return int(Jobs.size()); }

			/** Work one piece out for this frame. Jobs do not touch one another: they can run side by side. */
			void RunJob(int Job)
			{
				FPiece& Pc = *Jobs[Job];
				const std::vector<Vec3>& Lay = Pc.Lay;
				const Vec3 A = Lay.front(), B = Lay.back();
				Pc.Event = -1;
				const double LayLen = PolyLength(Lay), Chord = (B - A).Length();
				Pc.bDrawn = false;

				// May it be loose at all: long enough, and not laid under an overhang.
				bool bMay = LayLen >= Set.MinLengthCm && Finite(A) && Finite(B);
				if (bMay && Heights)
				{
					Vec3 N;
					for (const Vec3& P : Lay) if (Heights->Distance(P, N) < -Set.BuriedCm) { bMay = false; break; }
				}
				// A jump: the clock set, or an end somewhere else all at once. Nothing of the frame before is this rope's.
				bool bJumped = bJump;
				if (!bJumped && Pc.bHadPrev && Pc.PrevLay.size() >= 2)
				{
					const double Moved = std::max((A - Pc.PrevLay.front()).Length(), (B - Pc.PrevLay.back()).Length());
					bJumped = Moved > std::max(Set.JumpCm, Set.JumpSpeed * Dt);
				}
				const bool bWant = bMay && (Pc.bLoose ? Pc.Slack > Set.LayBelow || Pc.Rest > LayLen * (1.0 + Set.LayBelow) : Pc.bRoom && Pc.Slack > Set.LooseAbove);
				if (Pc.bLoose && bJumped)
				{
					++Pc.Jumps;
					Pc.Event = 3;
					if (!bWant)
					{
						Pc.bLoose = false;
						return;
					}
					BuildFrom(Pc, Lay, LayLen);
					Pc.Mix = 0.0;
				}
				else if (bWant && !Pc.bLoose)
				{
					// From where it was drawn a frame ago (the lay then: a working sheet's straight line, when it is let go at
					// a tack and the lay is now the lazy sheet's way over the cabin top), so it falls slack from there and is
					// not redrawn; its length then follows the new lay's.
					const std::vector<Vec3>& From = Pc.bHadPrev && !bJumped && Pc.PrevLay.size() >= 2 ? Pc.PrevLay : Lay;
					BuildFrom(Pc, From, PolyLength(From));
					Pc.Mix = 0.0;
				}
				if (!Pc.bLoose) return;

				// The round things it can reach (not the one an end is made fast to, nor the arm of the hand that holds it).
				Vec3 Lo = A, Hi = A;
				auto Grow = [&Lo, &Hi](const Vec3& P)
				{
					Lo = Vec3(std::min(Lo.X, P.X), std::min(Lo.Y, P.Y), std::min(Lo.Z, P.Z));
					Hi = Vec3(std::max(Hi.X, P.X), std::max(Hi.Y, P.Y), std::max(Hi.Z, P.Z));
				};
				for (const Vec3& P : Lay) Grow(P);
				for (const Vec3& P : Pc.Rope.Points()) Grow(P);
				Pc.Near.clear();
				if (Capsules)
				{
					const double Pad = 12.0 + Pc.RadiusCm;
					for (const FCapsule& C : *Capsules)
					{
						if (C.bArm && ((C.Hand - A).Length() < Set.HandReach || (C.Hand - B).Length() < Set.HandReach)) continue;
						Vec3 N;
						if (CapsuleDistance(C, A, N) < 1.0 || CapsuleDistance(C, B, N) < 1.0) continue;
						const double Reach = C.R + Pad;
						if (std::max(C.A.X, C.B.X) < Lo.X - Reach || std::min(C.A.X, C.B.X) > Hi.X + Reach
							|| std::max(C.A.Y, C.B.Y) < Lo.Y - Reach || std::min(C.A.Y, C.B.Y) > Hi.Y + Reach
							|| std::max(C.A.Z, C.B.Z) < Lo.Z - Reach || std::min(C.A.Z, C.B.Z) > Hi.Z + Reach) continue;
						Pc.Near.push_back(&C);
					}
				}
				FBoatField Field;
				Field.Heights = Heights;
				Field.Near = Pc.Near.data();
				Field.NumNear = int(Pc.Near.size());

				// The wrong side of the mast from its lay (the sheets change over before the clew has come across, and the new
				// working sheet's lay is the straight line to the clew, behind the mast or through it, while the rope lies round
				// the mast's front): the sail brings it round, hands cannot.
				bool bWrongSide = false, bLayInside = false;
				if (Set.CaughtSeconds >= 0.0)
				{
					for (const FCapsule* C : Pc.Near)
					{
						if (!C->bPost) continue;
						bWrongSide = bWrongSide || TurnsRound(*C, Pc.Rope.Points(), Lay) != 0;
						bLayInside = bLayInside || PathInside(*C, Lay);
					}
				}
				// (a lay through the mast holds its rope for CaughtSeconds at most: one that stays there must not keep its rope
				// from ever being hauled; the wrong side ends in the fail-safe below)
				// The boat was put down a moment ago (Set.SettleSeconds): the rope has only just been laid and the sail is still
				// finding its side, so nothing will bring the rope round and there is nothing of it to keep. Its lay, at once
				// (the game, Dec 3 2026: the lazy jib sheet laid again by the mast's fail-safe 1.5 s after every start).
				if (bWrongSide && !bLayInside && Since < Set.SettleSeconds)
				{
					++Pc.Settles;
					Pc.Event = 4;
					BuildFrom(Pc, Lay, LayLen);
					bWrongSide = false;
				}
				Pc.Inside = bLayInside ? Pc.Inside + Dt : 0.0;
				const bool bHeld = bLayInside ? Pc.Inside <= Set.CaughtSeconds : bWrongSide;

				// Its length follows the lay's, at the speed of hands, and is never less than the straight line. A rope held
				// round the mast is not hauled: it would only be pulled into the mast. Nor is one that does not come: hauling
				// slows as the rope stretches (Pc.Strain, as the solver left it a frame ago) and stops at StuckStrain, so a
				// rope lying round something is drawn snug to it and no further.
				const double Comes = std::clamp((Set.StuckStrain - Pc.Strain) / std::max(Set.StuckStrain - Set.HaulFreeStrain, 1e-6), 0.0, 1.0);
				if (Pc.Rest > LayLen)
				{
					if (!bHeld) Pc.Rest = std::max(LayLen, Pc.Rest - Set.HaulSpeed * Dt * Comes);
				}
				else Pc.Rest = std::min(LayLen, Pc.Rest + Set.EaseSpeed * Dt);
				// And a rope pulled on runs out through its block: to the lay's length when it is easing, as far as it is
				// pulled while it is held, and whatever it is short of past StuckStrain always (a lazy sheet dragged by the
				// clew, a tail over an edge: rope is given, nothing is laid again).
				const double Has = Pc.Rope.Length(0);
				if (Dt > 0.0 && Has > Pc.Rest * (1.0 + Set.RunStrain))
				{
					Pc.Rest = std::max(Pc.Rest, bHeld ? Has : std::min(Has, LayLen));
					Pc.Rest = std::max(Pc.Rest, Has / (1.0 + Set.StuckStrain));
				}
				Pc.Rest = std::max(Pc.Rest, Chord * (1.0 + Set.TautSlack));
				Pc.Rope.SetFitting(0, A);
				Pc.Rope.SetFitting(1, B);
				if (std::fabs(Pc.Rest - Pc.Rope.Rest(0)) > 0.01) Pc.Rope.SetEndRest(Pc.Rest);
				Pc.RopeSet = Set.Rope;
				Pc.RopeSet.Radius = Pc.RadiusCm;
				Pc.Rope.Advance(Time, Pc.RopeSet, Frame, Field);

				// The fail-safes: a rope the solver had to lay again starts again from the lay. So does one that cannot come
				// home: its lay is tight (a working sheet) and it has more rope out than its lay but will not be hauled, for
				// StuckSeconds; or its lay is slack and it has far more rope out than its lay (caught round something a long
				// way off), for CaughtSeconds.
				Pc.Strain = Pc.Rope.Length(0) / std::max(Pc.Rope.Rest(0), 1e-6) - 1.0;
				const bool bTightLay = Pc.Slack <= Set.LayBelow;
				const bool bOver = bTightLay ? Pc.Rest > LayLen * (1.0 + Set.LayBelow) : Pc.Rest > LayLen * (1.0 + Set.OverStrain) + Set.OverCm;
				const bool bWillNotCome = Pc.Strain > Set.StuckStrain - 0.25 * (Set.StuckStrain - Set.HaulFreeStrain);
				Pc.Stuck = bOver && bWillNotCome && !bHeld ? Pc.Stuck + Dt : 0.0;
				const bool bStuck = Pc.Stuck > (bTightLay ? Set.StuckSeconds : std::max(Set.StuckSeconds, Set.CaughtSeconds));
				// Or one the sail did not bring round: still the wrong side of the mast from its lay after CaughtSeconds (the
				// clew went through the mast, or the lay changed its way). It is the lay's side that the rig's lengths are for.
				// (Not while the lay itself goes through the post: it has no side then.)
				Pc.Caught = bWrongSide && !bLayInside ? Pc.Caught + Dt : 0.0;
				const int Cause = Pc.Rope.Reseeds > 0 ? 0 : bStuck ? 1 : Pc.Caught > 0.0 && Pc.Caught >= Set.CaughtSeconds ? 2 : -1;
				if (Cause >= 0)
				{
					++Pc.Relays;
					++Pc.RelaysBy[Cause];
					Pc.Event = Cause;
					BuildFrom(Pc, Lay, LayLen);
					Pc.Mix = 1.0;
				}
				Pc.Rope.Draw(Pc.Sim);
				// Its points have drifted to twice or half the spacing it was built with: built again as it lies.
				const double Seg = Pc.Rope.Rest(0) / double(Pc.Rope.SpanSegments(0));
				const int Fresh = SegmentsFor(Pc.Rope.Rest(0));
				if ((Seg > 2.0 * Set.SegmentCm || Seg < 0.5 * Set.SegmentCm) && Fresh != Pc.Rope.SpanSegments(0))
				{
					Pc.Tmp = Pc.Sim;
					BuildFrom(Pc, Pc.Tmp, Pc.Rest);
					Pc.Rope.Draw(Pc.Sim);
				}

				// Lay to loose and back on the drawn rope.
				const double Turn = Set.MixSeconds > 1e-6 ? Dt / Set.MixSeconds : 1.0;
				Pc.Mix = bWant ? std::max(0.0, Pc.Mix - Turn) : std::min(1.0, Pc.Mix + Turn);
				if (!bWant && Pc.Mix >= 1.0)
				{
					Pc.bLoose = false;
					return;
				}
				if (Pc.Mix > 0.0)
				{
					const double W = Pc.Mix * Pc.Mix * (3.0 - 2.0 * Pc.Mix);
					Pc.Tmp.resize(Pc.Sim.size());
					Resample(Lay, int(Pc.Sim.size()), Pc.Tmp.data());
					for (size_t I = 0; I < Pc.Sim.size(); ++I) Pc.Sim[I] = Lerp(Pc.Sim[I], Pc.Tmp[I], W);
				}
				Pc.bDrawn = true;
			}

			/** The piece as a loose rope, end to end, or null: draw the lay. */
			const std::vector<Vec3>* Result(int Job) const
			{
				return Job >= 0 && Job < NumJobs() && Jobs[Job]->bDrawn ? &Jobs[Job]->Sim : nullptr;
			}

			/** What started the piece again from its lay this frame: -1 nothing, 0 the solver laid it again, 1 caught
			 *  stretched, 2 the wrong side of the mast too long, 3 a jump, 4 the wrong side of the mast while the boat settles
			 *  after a start (Set.SettleSeconds: not a fail-safe, counted by Settles). (-SailingDebugRopeSim names them.) */
			int Event(int Job) const { return Job >= 0 && Job < NumJobs() ? Jobs[Job]->Event : -1; }

			/** End the frame: a piece not seen in it is gone (a spinnaker dropped, another boat). */
			void End()
			{
				size_t Keep = 0;
				LoosePoints = 0;
				LooseCount = 0;
				AwakeCount = 0;
				for (size_t I = 0; I < Pieces.size(); ++I)
				{
					if (Pieces[I]->Seen != FrameCount) continue;
					if (Pieces[I]->bLoose)
					{
						LoosePoints += Pieces[I]->Rope.NumPoints();
						++LooseCount;
						if (!Pieces[I]->Rope.Asleep()) ++AwakeCount;
					}
					if (Keep != I) Pieces[Keep] = std::move(Pieces[I]);
					++Keep;
				}
				Pieces.resize(Keep);
				Jobs.clear();
			}

			/** Forget every piece (another boat, a restart): the next frame starts from the lay. */
			void Reset()
			{
				Pieces.clear();
				Jobs.clear();
				LoosePoints = 0;
				LooseCount = 0;
				AwakeCount = 0;
				bBegun = false;
				Since = 0.0;
			}

			int NumPieces() const { return int(Pieces.size()); }
			int NumLoose() const { return LooseCount; }
			int NumAwake() const { return AwakeCount; }
			int NumLoosePoints() const { return LoosePoints; }
			/** How often the fail-safes laid a piece again, all pieces now aboard. */
			int Relays() const
			{
				int Sum = 0;
				for (const std::unique_ptr<FPiece>& Pc : Pieces) Sum += Pc->Relays;
				return Sum;
			}
			/** The same by cause: 0 the solver laid it again, 1 caught stretched, 2 the wrong side of the mast too long. */
			int RelaysBy(int Cause) const
			{
				int Sum = 0;
				if (Cause >= 0 && Cause < 3) for (const std::unique_ptr<FPiece>& Pc : Pieces) Sum += Pc->RelaysBy[Cause];
				return Sum;
			}
			/** How often a piece started again from the lay after a jump, all pieces now aboard. */
			int Jumps() const
			{
				int Sum = 0;
				for (const std::unique_ptr<FPiece>& Pc : Pieces) Sum += Pc->Jumps;
				return Sum;
			}
			/** How often a piece went back to its lay while the boat settled after a start (Set.SettleSeconds), all pieces
			 *  now aboard. */
			int Settles() const
			{
				int Sum = 0;
				for (const std::unique_ptr<FPiece>& Pc : Pieces) Sum += Pc->Settles;
				return Sum;
			}
			/** For the checks: a piece's length of rope now (0: not loose). */
			double RestOf(uint32_t Key) const
			{
				for (const std::unique_ptr<FPiece>& Pc : Pieces) if (Pc->Key == Key) return Pc->bLoose ? Pc->Rope.Rest(0) : 0.0;
				return 0.0;
			}

		private:
			struct FPiece
			{
				uint32_t Key = 0;
				FRope Rope;
				FSettings RopeSet;
				std::vector<Vec3> Lay;
				std::vector<Vec3> PrevLay;
				std::vector<Vec3> Sim;
				std::vector<Vec3> Tmp;
				std::vector<const FCapsule*> Near;
				double RadiusCm = 0.45;
				double Slack = 0.0;
				double Rest = 0.0;
				double Mix = 1.0;      // 1: drawn as the lay, 0: as the loose rope
				double Stuck = 0.0;
				double Strain = 0.0;
				double Caught = 0.0;
				double Inside = 0.0;
				long long Seen = -1;
				int Relays = 0;
				int RelaysBy[3] = { 0, 0, 0 };
				int Jumps = 0;
				int Settles = 0;
				int Event = -1;
				bool bLoose = false;
				bool bRoom = true;
				bool bHadPrev = false;
				bool bDrawn = false;
			};

			std::vector<std::unique_ptr<FPiece>> Pieces;
			std::vector<FPiece*> Jobs;
			FFrame Frame;
			const FHeightField* Heights = nullptr;
			const std::vector<FCapsule>* Capsules = nullptr;
			double Time = 0.0;
			double Dt = 0.0;
			double Since = 0.0;    // since the ropes started (the first Begin, a jump, Reset)
			long long FrameCount = 0;
			int LoosePoints = 0;
			int LooseCount = 0;
			int AwakeCount = 0;
			bool bBegun = false;
			bool bJump = false;

			int SegmentsFor(double LengthCm) const
			{
				return std::clamp(int(std::lround(LengthCm / std::max(Set.SegmentCm, 0.1))), std::max(Set.MinSegments, 2), std::max(Set.MaxSegments, 2));
			}

			/** A fresh rope along a path, as long as RestCm, at rest. */
			void BuildFrom(FPiece& Pc, const std::vector<Vec3>& Path, double RestCm)
			{
				FSpanSpec Span;
				Span.Segments = SegmentsFor(RestCm);
				Span.Rest = RestCm;
				Span.End = EEnd::Held;
				Pc.Rope.Build({ Path.front(), Path.back() }, { Span });
				Pc.Rope.Seed(0, Path);
				Pc.Rope.Reseeds = 0;
				Pc.Rest = RestCm;
				Pc.Stuck = 0.0;
				Pc.Strain = 0.0;
				Pc.Caught = 0.0;
				Pc.Inside = 0.0;
				Pc.bLoose = true;
			}
		};
	}
}

#pragma once

#include "SailingMath.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace Sailing
{
	/**
	 * Rope physics phase A (docs/rope-sim/): a rope that swings, hangs, drapes and runs through its fittings. Drawing only
	 * (online-readiness rule 1: the shape never feeds the boat's simulation), fixed steps counted off the clock it is
	 * handed (rule 3: the same clock gives the same rope at any frame rate, and a held clock holds the rope), no
	 * randomness (rule 5). RopeLay.h still lays a loaded rope; this is the loose one, and Hold blends between the two.
	 *
	 * A rope is a chain of points in the boat's frame. Fittings (the clew, a lead block, a cleat, a hand) cut it into
	 * spans; the caller says where each fitting is, the rope does the rest.
	 *
	 *   Length is a ledger, not a guess: every fitting has a material coordinate (how far along the rope it is), a span's
	 *   length is the difference of its two fittings', and the rope's total never changes. Trimming is Feed(): the cleat
	 *   moves along the rope, the working part shortens and the tail grows by the same length. A Running fitting (a
	 *   block, a fairlead) lets rope through to the side that pulls (a stretched one: slack does not find its own way
	 *   through a block), what that side is short by, until both are as tight as each other, less its friction.
	 *   A span keeps its point count; when its length changes its points are moved along the rope so each stays on the
	 *   same piece of rope's place in space (new rope comes out of the fitting, the far end is not dragged).
	 *
	 *   Each step (1/240 s): the felt gravity of the moving boat (the same terms the crew's balance uses), air drag
	 *   toward the apparent wind, then the constraints once each: length (solved along the whole span at once, a
	 *   tridiagonal system, so a rope does not stretch like rubber as it does with one pass of point-by-point fixes),
	 *   bending (soft: a rope's body), contact with friction against the boat's distance field (the points and each
	 *   segment's middle), and the hold toward the lay.
	 *
	 *   It goes to sleep when nothing has moved for a while and wakes when anything it is given changes. A point that
	 *   is not a number, or a rope that has left its fittings, is laid again from its targets (Reseeds counts them).
	 *
	 * Units are the caller's (the rig works in cm: gravity 981, wind in cm/s). The field is any callable
	 * double(const Vec3& P, Vec3& OutNormal): the signed distance from P to the boat (negative inside) and the way out.
	 */
	namespace RopeSim
	{
		struct FSettings
		{
			double StepSeconds = 1.0 / 240.0;
			int MaxSteps = 12;                 // the most one Advance runs; what a hitch leaves over is dropped, not chased
			double Radius = 0.45;              // the rope's radius: its centre stays this far off the boat
			double Damping = 0.25;             // 1/s: what a swinging rope loses whatever its shape
			double BendDamping = 30.0;         // 1/s: what its bending loses (the braid's own friction): wriggles die, swings do not
			double DragPerLength = 0.0011;     // air drag: acceleration = this x |u| u, u the air past the rope (9 mm braid, 60 g/m, in cm)
			double BendCompliance = 2e-3;      // s^2: 0 is a wire, bigger is limper
			double StretchSoftness = 1e-4;     // the length solve's regularisation (keeps it solvable when a span is pulled bar tight)
			int LengthPasses = 3;              // Newton steps at most; one does when the rope is not being whipped
			double LengthTolerance = 0.002;    // of a segment: the length solve stops here
			double LengthAtRest = 0.02;        // cm: a span no further out than this (what gravity does in a step) is taken to be at rest
			double LengthAccept = 0.5;         // a Newton step that leaves the worst error over this share of what it was
			int LengthTries = 3;               // is tried by half and by a quarter too (the best is kept),
			int LengthSweeps = 4;              // and the span gets this many point-by-point sweeps after, not one
			double Friction = 0.5;             // rope on gelcoat, Coulomb
			double ContactDamping = 8.0;       // 1/s: what a rope lying on the boat loses to it besides
			double FittingFriction = 0.01;     // a running fitting holds until one side's strain is this much past the other's
			double FlowShare = 0.5;            // of the length a running fitting wants to pass, how much it passes a step
			double TautBand = 0.005;           // a span whose ends are within this of as far apart as it is long is drawn toward straight
			double HoldRate = 5.0;             // 1/s at Hold 0.5: how hard the hold pulls to the lay
			double SleepSpeed = 1.5;           // under this for SleepSeconds, with nothing changing: asleep
			double SleepSeconds = 0.5;
			double MaxSpeed = 4000.0;          // no point goes faster (a snapped-tight span is not a slingshot)
			double PushOutSpeed = 30.0;        // a point found inside the boat is put outside at once, but leaves no faster than this
		};

		/** What the boat does to a loose rope aboard, in the boat's frame. */
		struct FFrame
		{
			Vec3 Gravity = Vec3(0.0, 0.0, -981.0);   // felt at Origin: gravity in the boat's axes less the boat's acceleration there
			Vec3 Origin;                             // where Gravity was taken (the boat's centre of mass)
			Vec3 AngularVel;                         // rad/s, boat axes
			Vec3 AngularAccel;                       // rad/s^2
			Vec3 Wind;                               // the air past the boat (apparent wind), boat axes
		};

		enum class EEnd { Held, Running, Free };

		struct FSpanSpec
		{
			int Segments = 16;
			double Rest = 100.0;       // the span's length of rope
			EEnd End = EEnd::Held;     // the fitting at its far end (Free only on the last span: a tail)
		};

		inline bool Finite(const Vec3& A) { return std::isfinite(A.X) && std::isfinite(A.Y) && std::isfinite(A.Z); }
		inline Vec3 Lerp(const Vec3& A, const Vec3& B, double T) { return A + (B - A) * T; }

		/** Count points evenly along a polyline (by its length). */
		inline void Resample(const std::vector<Vec3>& Line, int Count, Vec3* Out)
		{
			const int N = int(Line.size());
			if (N == 0 || Count <= 0) return;
			double Total = 0.0;
			for (int I = 0; I + 1 < N; ++I) Total += (Line[I + 1] - Line[I]).Length();
			int Seg = 0;
			double Before = 0.0;
			for (int I = 0; I < Count; ++I)
			{
				const double Want = Count > 1 ? Total * double(I) / double(Count - 1) : 0.0;
				double SegLen = Seg + 1 < N ? (Line[Seg + 1] - Line[Seg]).Length() : 0.0;
				while (Seg + 2 < N && Before + SegLen < Want) { Before += SegLen; ++Seg; SegLen = (Line[Seg + 1] - Line[Seg]).Length(); }
				const double T = SegLen > 1e-12 ? std::clamp((Want - Before) / SegLen, 0.0, 1.0) : 0.0;
				Out[I] = Seg + 1 < N ? Lerp(Line[Seg], Line[Seg + 1], T) : Line[N - 1];
			}
			Out[Count - 1] = Line[N - 1];
		}

		class FRope
		{
		public:
			/** Lay the rope out hanging between its fittings (a parabola as deep as its slack; a tail straight down). */
			void Build(const std::vector<Vec3>& InFittings, const std::vector<FSpanSpec>& InSpans, const Vec3& Down = Vec3(0.0, 0.0, -1.0))
			{
				Spans = InSpans;
				const int SpanCount = int(Spans.size());
				First.assign(SpanCount + 1, 0);
				Mat.assign(SpanCount + 1, 0.0);
				for (int S = 0; S < SpanCount; ++S)
				{
					Spans[S].Segments = std::max(Spans[S].Segments, 1);
					First[S + 1] = First[S] + Spans[S].Segments;
					Mat[S + 1] = Mat[S] + std::max(Spans[S].Rest, 1e-6);
				}
				const int Count = First[SpanCount] + 1;
				P.assign(Count, Vec3());
				Q.assign(Count, Vec3());
				V.assign(Count, Vec3());
				T.assign(Count, Vec3());
				W.assign(Count, 1.0);
				Hold.assign(SpanCount, 0.0);
				HasTarget.assign(SpanCount, 0);
				Fit = InFittings;
				Fit.resize(SpanCount + 1, InFittings.empty() ? Vec3() : InFittings.back());
				for (int S = 0; S < SpanCount; ++S)
				{
					const int A = First[S], N = Spans[S].Segments;
					const double RopeLen = Mat[S + 1] - Mat[S];
					const bool bFree = Spans[S].End == EEnd::Free;
					if (bFree) Fit[S + 1] = Fit[S] + Down * RopeLen;
					const Vec3 Chord = Fit[S + 1] - Fit[S];
					const double Len = Chord.Length();
					for (int I = 0; I <= N; ++I) P[A + I] = Fit[S] + Chord * (double(I) / double(N));
					W[A] = 0.0;
					W[A + N] = bFree ? 1.0 : 0.0;
					if (!bFree && Len > 1e-9) Sag(S, Down);
				}
				Q = P;
				PrevFit = Fit;
				Feeds.assign(SpanCount + 1, 0.0);
				bStarted = false;
				StepCount = 0;
				bAsleep = false;
				Quiet = 0.0;
				Reseeds = 0;
				TopSpeed = 0.0;
				bWake = true;
			}

			int NumSpans() const { return int(Spans.size()); }
			int NumPoints() const { return int(P.size()); }
			const std::vector<Vec3>& Points() const { return P; }
			const std::vector<Vec3>& Velocities() const { return V; }
			int SpanFirst(int S) const { return First[S]; }
			int SpanSegments(int S) const { return Spans[S].Segments; }
			/** A span's length of rope, from the ledger. */
			double Rest(int S) const { return Mat[S + 1] - Mat[S]; }
			/** How far along the rope a fitting is (fitting 0 is the rope's start). */
			double Material(int F) const { return Mat[F]; }
			/** How far along the rope a point is: the braid's U, so the pattern runs through a fitting as the rope does. */
			double MaterialAt(int Point) const
			{
				for (int S = 0; S < NumSpans(); ++S)
				{
					if (Point <= First[S + 1]) return Mat[S] + (Mat[S + 1] - Mat[S]) * double(Point - First[S]) / double(Spans[S].Segments);
				}
				return Mat.back();
			}
			/** A span's length as it lies (the sum of its segments). */
			double Length(int S) const
			{
				double L = 0.0;
				for (int I = First[S]; I < First[S + 1]; ++I) L += (P[I + 1] - P[I]).Length();
				return L;
			}
			bool Asleep() const { return bAsleep; }
			double MaxSpeed() const { return TopSpeed; }
			int Reseeds = 0;

			/** Where a fitting is now (boat frame). The rope gets there over the next Advance's steps. */
			void SetFitting(int F, const Vec3& Where)
			{
				if ((Where - Fit[F]).Length() > 1e-9) bWake = true;
				Fit[F] = Where;
			}
			const Vec3& Fitting(int F) const { return Fit[F]; }

			/** The lay's path for a span and how hard to hold to it: 0 loose, 1 the lay itself (a loaded sheet). */
			void SetTarget(int S, const std::vector<Vec3>& Line, double InHold)
			{
				const double H = std::clamp(InHold, 0.0, 1.0);
				if (H > 0.0 || Hold[S] > 0.0) bWake = true;
				Hold[S] = H;
				HasTarget[S] = Line.size() >= 2 ? 1 : 0;
				if (HasTarget[S]) Resample(Line, Spans[S].Segments + 1, &T[First[S]]);
			}

			/** Pass Amount of rope through fitting F toward the rope's end (negative: back toward its start), over the next
			 *  Advance's steps: trimming a sheet at its cleat is Feed(cleat, +) (the tail grows). */
			void Feed(int F, double Amount)
			{
				if (F <= 0 || F >= NumSpans() || Amount == 0.0) return;
				Feeds[F] -= Amount;
				bWake = true;
			}

			/** The last span's length of rope from now on (its far fitting Held or Running): the difference comes in or goes
			 *  out through that fitting over the next Advance's steps, as a sheet is hauled or eased at a block the rope
			 *  beyond which is not this rope's business. The rest of the rope is not dragged: what is new comes out of the
			 *  fitting, what is taken goes into it. */
			void SetEndRest(double InRest)
			{
				const int S = NumSpans() - 1;
				if (S < 0 || Spans[S].End == EEnd::Free) return;
				const double Change = std::max(InRest, MinRest(S)) - (Mat[S + 1] - Mat[S]);
				if (Change == Feeds[S + 1]) return;
				Feeds[S + 1] = Change;
				bWake = true;
			}

			/** Lay a span along a path now (no velocity): the first frame, a boat swap, a teleport. A path shorter than the
			 *  span's rope leaves it bunched along the path, and it shakes out in its first steps; Sag() hangs the slack
			 *  below the path instead, Clear() lifts out of the boat whatever that put inside. */
			void Seed(int S, const std::vector<Vec3>& Line)
			{
				if (Line.size() < 2) return;
				const int A = First[S], N = Spans[S].Segments;
				Resample(Line, N + 1, &P[A]);
				for (int I = A; I <= A + N; ++I) { Q[I] = P[I]; V[I] = Vec3(); }
				Fit[S] = P[A];
				PrevFit[S] = P[A];
				if (Spans[S].End != EEnd::Free) { Fit[S + 1] = P[A + N]; PrevFit[S + 1] = P[A + N]; }
				bWake = true;
			}

			/** Where a span lies on a path shorter than its rope, hang the difference below the path (as the rig has
			 *  always drawn a slack line): each point goes along Down by a parabola's share, deepened until the points'
			 *  own length is the rope's, and the points are then put evenly along the curve. */
			void Sag(int S, const Vec3& Down = Vec3(0.0, 0.0, -1.0))
			{
				const int A = First[S], N = Spans[S].Segments;
				const double RopeLen = Mat[S + 1] - Mat[S], Lies = Length(S);
				if (N < 2 || Lies <= 1e-9 || Lies >= RopeLen * 0.99) return;   // under 1% of slack: it lies on the path
				TmpP.assign(P.begin() + A, P.begin() + A + N + 1);
				auto LengthAt = [&](double Depth)
				{
					for (int I = 0; I <= N; ++I)
					{
						const double U = double(I) / double(N);
						P[A + I] = TmpP[I] + Down * (Depth * 4.0 * U * (1.0 - U));
					}
					return Length(S);
				};
				// The shallowest sag that is long enough (a path that arches up gets shorter before it gets longer).
				double Lo = 0.0, Hi = 0.0;
				for (int Try = 0; Try < 64 && LengthAt(Hi) < RopeLen; ++Try) { Lo = Hi; Hi += RopeLen / 64.0; }
				for (int Try = 0; Try < 30; ++Try)
				{
					const double Depth = 0.5 * (Lo + Hi);
					if (LengthAt(Depth) < RopeLen) Lo = Depth; else Hi = Depth;
				}
				LengthAt(Hi);
				TmpP.assign(P.begin() + A, P.begin() + A + N + 1);
				Resample(TmpP, N + 1, &P[A]);
				for (int I = A; I <= A + N; ++I) { Q[I] = P[I]; V[I] = Vec3(); }
				bWake = true;
			}

			/** Lift a span's points out of the boat (as the lay lifts a line over what it would cross): each point inside
			 *  goes out along the field's normal until its skin is clear. */
			template <typename FieldFn>
			void Clear(int S, const FieldFn& Field, double Radius)
			{
				for (int I = First[S] + 1; I <= First[S + 1]; ++I)
				{
					if (W[I] == 0.0) continue;
					for (int Try = 0; Try < 8; ++Try)
					{
						Vec3 Nrm;
						const double In = Radius - Field(P[I], Nrm);
						if (In <= 0.0) break;
						P[I] += Nrm * (In + 1e-6);
					}
					Q[I] = P[I];
				}
				bWake = true;
			}

			/** Run the steps due by Time (seconds on the world's clock). The same Time again does nothing at all; a Time
			 *  before the last one (a reset) starts the count again without a step. */
			template <typename FieldFn>
			void Advance(double Time, const FSettings& Set, const FFrame& Frame, const FieldFn& Field)
			{
				const double H = Set.StepSeconds;
				const long long Due = (long long)std::floor(Time / H + 1e-9);
				if (!bStarted || Due < StepIndex)
				{
					bStarted = true;
					StepIndex = Due;
					PlaceFittings(1.0);
					PrevFit = Fit;
					LastFrame = Frame;
					InputTime = Time;
					Ahead = 0.0;
					return;
				}
				const long long Steps = Due - StepIndex;
				if (Steps <= 0) return;
				if (FrameChanged(Frame)) bWake = true;
				if (bAsleep && !bWake)
				{
					StepIndex = Due;
					InputTime = Time;
					return;
				}
				if (bAsleep || bWake) Quiet = 0.0;   // woken, or given something new: the wait for stillness starts again
				bAsleep = false;
				bWake = false;
				// What the rope is given (where its fittings are, what the boat is doing, rope to feed) is seen once a frame.
				// Each step gets its share by its own time between the last frame's inputs and this one's, so the rope does
				// not depend on how often it is looked at, or on how many steps fall in a frame (5 or 6 at 45 fps).
				const int Count = int(std::min<long long>(Steps, std::max(Set.MaxSteps, 1)));
				const int SpanCount = NumSpans();
				const double Gap = Time - InputTime;
				const FFrame From = LastFrame;
				FromFit = PrevFit;
				double Done = 0.0;
				for (int K = 1; K <= Count; ++K)
				{
					const double StepTime = double(Due - Count + K) * H;
					const double U = Gap > 1e-12 ? std::clamp((StepTime - InputTime) / Gap, 0.0, 1.0) : 1.0;
					for (int F = 0; F <= SpanCount; ++F) PrevFit[F] = Lerp(FromFit[F], Fit[F], U);
					PlaceFittings(0.0);
					for (int F = 1; F < SpanCount; ++F)
					{
						if (Feeds[F] != 0.0) MoveMaterial(F, Feeds[F] * (U - Done));
					}
					if (Feeds[SpanCount] != 0.0) MoveEnd(Feeds[SpanCount] * (U - Done));
					Done = U;
					LastFrame.Gravity = Lerp(From.Gravity, Frame.Gravity, U);
					LastFrame.Origin = Frame.Origin;
					LastFrame.AngularVel = Lerp(From.AngularVel, Frame.AngularVel, U);
					LastFrame.AngularAccel = Lerp(From.AngularAccel, Frame.AngularAccel, U);
					LastFrame.Wind = Lerp(From.Wind, Frame.Wind, U);
					StepOnce(Set, LastFrame, Field);
				}
				for (int F = 0; F <= SpanCount; ++F) Feeds[F] *= 1.0 - Done;
				StepIndex = Due;
				InputTime = double(Due) * H;
				Ahead = bAsleep ? 0.0 : std::max(0.0, Time - InputTime);
				if (!Sound()) Reseed();
			}

			/** The rope as it should be drawn at the time last given to Advance: the steps stop up to one short of it, so
			 *  each point is carried on by its velocity for what is left (under 1/240 s), which puts a fitting's point on
			 *  its fitting. */
			void Draw(std::vector<Vec3>& Out) const
			{
				Out.resize(P.size());
				for (int I = 0; I < NumPoints(); ++I) Out[I] = P[I] + V[I] * Ahead;
			}

			/** Lay every span again: on its target where it has one, hanging between its fittings where not. */
			void Reseed()
			{
				++Reseeds;
				for (int S = 0; S < NumSpans(); ++S)
				{
					const int A = First[S], N = Spans[S].Segments;
					if (HasTarget[S])
					{
						for (int I = 0; I <= N; ++I) P[A + I] = T[A + I];
					}
					else
					{
						const Vec3 B = Spans[S].End == EEnd::Free ? Fit[S] + Vec3(0.0, 0.0, -1.0) * Rest(S) : Fit[S + 1];
						for (int I = 0; I <= N; ++I) P[A + I] = Lerp(Fit[S], B, double(I) / double(N));
					}
				}
				for (int I = 0; I < NumPoints(); ++I) { Q[I] = P[I]; V[I] = Vec3(); }
				bWake = true;
				bAsleep = false;
				Quiet = 0.0;
			}

			/** For the checks: put a point somewhere (and nowhere good). */
			void Poke(int Point, const Vec3& Where) { P[Point] = Where; bWake = true; }

		private:
			std::vector<FSpanSpec> Spans;
			std::vector<int> First;        // a span's first point; spans share the point at the fitting between them
			std::vector<double> Mat;       // the ledger: each fitting's place along the rope
			std::vector<Vec3> P;
			std::vector<Vec3> Q;           // where each point was at the start of the step
			std::vector<Vec3> V;
			std::vector<Vec3> T;           // targets (the lay)
			std::vector<double> W;         // 0: a fitting's point (it goes where the fitting goes)
			std::vector<double> Hold;
			std::vector<char> HasTarget;
			std::vector<Vec3> Fit;
			std::vector<Vec3> PrevFit;     // where the fittings were at the last step run
			std::vector<Vec3> FromFit;
			std::vector<double> Feeds;
			std::vector<double> SolveC;
			std::vector<double> SolveD;
			std::vector<double> Lam;
			std::vector<Vec3> SegDir;
			std::vector<Vec3> TmpP;
			std::vector<Vec3> TmpV;
			std::vector<Vec3> Touch;       // the boat's normal at each point that touched it this step (zero: it did not)
			FFrame LastFrame;
			long long StepIndex = 0;
			long long StepCount = 0;
			double InputTime = 0.0;        // the time PrevFit and LastFrame are at
			double Ahead = 0.0;            // how far the time last given is past the last step
			double Quiet = 0.0;
			double TopSpeed = 0.0;
			bool bStarted = false;
			bool bAsleep = false;
			bool bWake = true;

			/** The fittings' points go where the fittings are by now: PrevFit, or Fit itself at Alpha 1. */
			void PlaceFittings(double Alpha)
			{
				for (int S = 0; S < NumSpans(); ++S)
				{
					P[First[S]] = Lerp(PrevFit[S], Fit[S], Alpha);
					if (S + 1 == NumSpans() && Spans[S].End != EEnd::Free) P[First[S + 1]] = Lerp(PrevFit[S + 1], Fit[S + 1], Alpha);
				}
			}

			bool FrameChanged(const FFrame& F) const
			{
				const double G = std::max(LastFrame.Gravity.Length(), 1e-9);
				return (F.Gravity - LastFrame.Gravity).Length() > 0.002 * G
					|| (F.Wind - LastFrame.Wind).Length() > 1.0 + 0.02 * LastFrame.Wind.Length()
					|| (F.AngularVel - LastFrame.AngularVel).Length() > 1e-3
					|| (F.AngularAccel - LastFrame.AngularAccel).Length() > 1e-2;
			}

			bool Sound() const
			{
				const double Reach = (Mat.back() - Mat.front()) * 1.5 + 100.0;
				for (int S = 0; S < NumSpans(); ++S)
				{
					for (int I = First[S]; I <= First[S + 1]; ++I)
					{
						if (!Finite(P[I]) || !Finite(V[I])) return false;
						if ((P[I] - P[First[S]]).Length() > Reach) return false;
					}
				}
				return true;
			}

			double MinRest(int S) const { return 0.25 * double(Spans[S].Segments); }

			/** Move a fitting along the rope by D (the span before it grows by D, the one after shrinks) and put both spans'
			 *  points back at even spacing along the rope as it lies. */
			void MoveMaterial(int F, double D)
			{
				const double Lo = Mat[F - 1] + std::min(MinRest(F - 1), 0.5 * (Mat[F] - Mat[F - 1]));
				const double Hi = Mat[F + 1] - std::min(MinRest(F), 0.5 * (Mat[F + 1] - Mat[F]));
				const double New = std::clamp(Mat[F] + D, std::min(Lo, Mat[F]), std::max(Hi, Mat[F]));
				if (New == Mat[F]) return;
				const double Old = Mat[F];
				Respace(F - 1, Mat[F - 1], Old, Mat[F - 1], New);
				Respace(F, Old, Mat[F + 1], New, Mat[F + 1]);
				Mat[F] = New;
			}

			/** The rope's end moves along the rope by D (the last span grows by D): through its far fitting. */
			void MoveEnd(double D)
			{
				const int S = NumSpans() - 1;
				const double Old = Mat[S + 1];
				const double New = std::max(Old + D, Mat[S] + std::min(MinRest(S), Old - Mat[S]));
				if (New == Old) return;
				Respace(S, Mat[S], Old, Mat[S], New);
				Mat[S + 1] = New;
			}

			void Respace(int S, double OldA, double OldB, double NewA, double NewB)
			{
				const int A = First[S], N = Spans[S].Segments;
				if (N < 2 || OldB - OldA < 1e-9) return;
				TmpP.resize(N + 1);
				TmpV.resize(N + 1);
				for (int I = 1; I < N; ++I)
				{
					const double M = NewA + (NewB - NewA) * double(I) / double(N);
					const double U = std::clamp((M - OldA) / (OldB - OldA), 0.0, 1.0) * double(N);
					const int K = std::min(int(U), N - 1);
					TmpP[I] = Lerp(P[A + K], P[A + K + 1], U - double(K));
					TmpV[I] = Lerp(V[A + K], V[A + K + 1], U - double(K));
				}
				for (int I = 1; I < N; ++I) { P[A + I] = TmpP[I]; V[A + I] = TmpV[I]; }
			}

			double WorstLengthError(int S, double Seg) const
			{
				double Worst = 0.0;
				for (int I = First[S]; I < First[S + 1]; ++I) Worst = std::max(Worst, std::fabs((P[I + 1] - P[I]).Length() - Seg));
				return Worst;
			}

			/** The length constraints of one span. First all at once: a Newton step of |p[i+1] - p[i]| = segment for every
			 *  segment, a tridiagonal system in the segments' tensions (Thomas's algorithm), which is what keeps a hanging
			 *  or swinging rope from stretching like rubber (one pass of point-by-point fixes leaves a 4 m rope 5% long).
			 *  A rope whipped by its end takes a second or third step. The step sees the rope as straight lines, so where
			 *  it does not help (a span snapping nearly straight: a little slack is a lot of sag) it is taken back and the
			 *  plain point-by-point sweeps, which cannot overshoot, do the work instead. */
			void SolveLength(int S, const FSettings& Set, bool bFromEnd)
			{
				const int A = First[S], N = Spans[S].Segments;
				double Seg = (Mat[S + 1] - Mat[S]) / double(N);
				SolveC.resize(N);
				SolveD.resize(N);
				Lam.resize(N);
				SegDir.resize(N);
				TmpP.resize(N + 1);
				TmpV.resize(N + 1);
				// Pulled bar tight (its fittings as far apart as it is long, or further): it is the straight line between
				// them. Coming up to that, within TautBand, it is solved as a rope a little shorter than it is (its slack
				// goes to none as the square of what is left), so it draws straight smoothly and is the line itself for the
				// last tenth of the band: the last few millimetres of slack are where the solve below is at its worst (a
				// little slack is a lot of sag), and a span left there trembled and never came to rest.
				const bool bFarHeld = W[A + N] == 0.0;
				if (bFarHeld && N >= 2)
				{
					const double Chord = (P[A + N] - P[A]).Length();
					const double Slack = 1.0 - Chord / (Seg * double(N));
					if (Slack <= 0.1 * Set.TautBand)
					{
						for (int I = 1; I < N; ++I) P[A + I] = Lerp(P[A], P[A + N], double(I) / double(N));
						return;
					}
					if (Slack < Set.TautBand) Seg += (Chord / double(N) - Seg) * (1.0 - Slack / Set.TautBand);
				}
				int Sweeps = 1;
				double Worst = WorstLengthError(S, Seg);
				// The first step is always taken: left out while the error was inside the tolerance, a still rope fell
				// freely until it was past it, was pulled back, and fell again (a buzz of a centimetre on 25 cm segments).
				// And a rope at rest (inside the tolerance, or no further out than gravity puts it in a step) takes two
				// whole steps, not one: one leaves a part of gravity's pull each time (the softness, and the straight lines
				// the step sees), which added up until the rope was past the tolerance and was put back all at once, 20 to
				// 50 times a second on 3 cm segments. (Segments under 2 cm, two of the rope's diameters, can still tremble
				// a fraction of a millimetre when nearly tight: docs/rope-sim.)
				const bool bSmall = Worst <= std::max(Set.LengthTolerance * Seg, Set.LengthAtRest);
				for (int Pass = 0; Pass < Set.LengthPasses && (Pass == 0 || (bSmall ? Pass < 2 : Worst > Set.LengthTolerance * Seg)); ++Pass)
				{
					for (int J = 0; J < N; ++J)
					{
						const Vec3 D = P[A + J + 1] - P[A + J];
						const double L = D.Length();
						SegDir[J] = L > 1e-9 ? D / L : (J > 0 ? SegDir[J - 1] : Vec3(0.0, 0.0, -1.0));
						Lam[J] = Seg - L;   // the right-hand side: minus the error
					}
					// Forward sweep. Diagonal: w[j] + w[j+1] + softness; off-diagonal j, j+1: -w[j+1] (dir[j] . dir[j+1]).
					double PrevUpper = 0.0;
					for (int J = 0; J < N; ++J)
					{
						const double Lower = J > 0 ? -W[A + J] * SegDir[J - 1].Dot(SegDir[J]) : 0.0;
						const double Upper = J + 1 < N ? -W[A + J + 1] * SegDir[J].Dot(SegDir[J + 1]) : 0.0;
						const double Diag = W[A + J] + W[A + J + 1] + Set.StretchSoftness - Lower * PrevUpper;
						SolveC[J] = Upper / Diag;
						SolveD[J] = (Lam[J] - Lower * (J > 0 ? SolveD[J - 1] : 0.0)) / Diag;
						PrevUpper = SolveC[J];
					}
					Lam[N - 1] = SolveD[N - 1];
					for (int J = N - 2; J >= 0; --J) Lam[J] = SolveD[J] - SolveC[J] * Lam[J + 1];
					for (int I = 0; I <= N; ++I)
					{
						TmpP[I] = P[A + I];
						Vec3 Move;
						if (I > 0) Move += SegDir[I - 1] * Lam[I - 1];
						if (I < N) Move -= SegDir[I] * Lam[I];
						TmpV[I] = Move * W[A + I];
					}
					// Take the whole step if it does well; if not, see what a half and a quarter of it do and keep the best;
					// if none helps, put the points back and leave it to the sweeps.
					if (bSmall)
					{
						// At rest when the solve began (a rope hanging or lying still, pulled a hair by gravity since the
						// last step): the whole step, twice, and nothing to choose between.
						for (int I = 0; I <= N; ++I) P[A + I] = TmpP[I] + TmpV[I];
						continue;
					}
					double Take = 1.0, Best = Worst, BestTake = 0.0;
					for (int Try = 0; Try < Set.LengthTries; ++Try, Take *= 0.5)
					{
						for (int I = 0; I <= N; ++I) P[A + I] = TmpP[I] + TmpV[I] * Take;
						const double Now = WorstLengthError(S, Seg);
						if (Now < Best) { Best = Now; BestTake = Take; }
						if (Now <= Set.LengthAccept * Worst) break;
					}
					for (int I = 0; I <= N; ++I) P[A + I] = TmpP[I] + TmpV[I] * BestTake;
					if (Best > Set.LengthAccept * Worst) Sweeps = Set.LengthSweeps;
					if (BestTake == 0.0) break;
					Worst = Best;
				}
				for (int Sweep = 0; Sweep < Sweeps; ++Sweep)
				{
					const bool bBack = bFromEnd != ((Sweep & 1) != 0);
					for (int K = 0; K < N; ++K)
					{
						const int J = bBack ? N - 1 - K : K;
						const double Sum = W[A + J] + W[A + J + 1];
						const Vec3 D = P[A + J + 1] - P[A + J];
						const double L = D.Length();
						if (Sum == 0.0 || L < 1e-9) continue;
						const Vec3 Fix = D * ((L - Seg) / (L * Sum));
						P[A + J] += Fix * W[A + J];
						P[A + J + 1] -= Fix * W[A + J + 1];
					}
				}
				// And the one thing that is always true of a rope: no point is further from a fitting than the rope
				// between them is long. It costs a square root a point, it is what makes a span snapped tight a straight
				// line and not a stretched one, and nothing above can run away past it.
				for (int I = 1; I <= N; ++I)
				{
					if (W[A + I] == 0.0) continue;
					const Vec3 FromA = P[A + I] - P[A];
					const double DistA = FromA.Length(), MostA = Seg * double(I);
					if (DistA > MostA) P[A + I] = P[A] + FromA * (MostA / DistA);
					if (!bFarHeld) continue;
					const Vec3 FromB = P[A + I] - P[A + N];
					const double DistB = FromB.Length(), MostB = Seg * double(N - I);
					if (DistB <= MostB) continue;
					P[A + I] = P[A + N] + FromB * (MostB / DistB);
					if ((P[A + I] - P[A]).Length() <= MostA * (1.0 + 1e-12)) continue;
					// Too far from both: the nearest place that is not is on the circle where the two limits meet. (Drawn toward
					// one end and then the other, a point hardly moves across a nearly tight span, whose limits are thin: such a
					// span sagged 3 cm where 1 cm was all its rope allowed, and bounced.)
					const Vec3 Axis = P[A + N] - P[A];
					const double Chord2 = Axis.Dot(Axis);
					if (Chord2 < 1e-18) continue;
					const double Along = std::clamp((MostA * MostA - MostB * MostB + Chord2) / (2.0 * Chord2), 0.0, 1.0);
					const Vec3 Off = FromA - Axis * (FromA.Dot(Axis) / Chord2);
					const double OffNow = Off.Length(), Off2 = MostA * MostA - Along * Along * Chord2;
					P[A + I] = P[A] + Axis * Along;
					if (Off2 > 0.0 && OffNow > 1e-12) P[A + I] += Off * (std::sqrt(Off2) / OffNow);
				}
			}

			template <typename FieldFn>
			void StepOnce(const FSettings& Set, const FFrame& Frame, const FieldFn& Field)
			{
				const double H = Set.StepSeconds;
				const int Count = NumPoints();
				const double Keep = std::max(0.0, 1.0 - Set.Damping * H);
				for (int I = 0; I < Count; ++I)
				{
					if (W[I] == 0.0) continue;   // a fitting's point: PlaceFittings moved it, Q is where it was
					Q[I] = P[I];
					const Vec3 R = P[I] - Frame.Origin;
					Vec3 Acc = Frame.Gravity - Frame.AngularAccel.Cross(R) - Frame.AngularVel.Cross(Frame.AngularVel.Cross(R))
						- Frame.AngularVel.Cross(V[I]) * 2.0;
					const Vec3 Air = Frame.Wind - V[I];
					Acc += Air * (Set.DragPerLength * Air.Length());
					V[I] = (V[I] + Acc * H) * Keep;
					const double Speed = V[I].Length();
					if (Speed > Set.MaxSpeed) V[I] *= Set.MaxSpeed / Speed;
					P[I] += V[I] * H;
				}

				++StepCount;
				const double BendSoft = Set.BendCompliance / (H * H);
				for (int S = 0; S < NumSpans(); ++S)
				{
					SolveLength(S, Set, (StepCount & 1) != 0);
					const int A = First[S], N = Spans[S].Segments;
					const double Two = 2.0 * (Mat[S + 1] - Mat[S]) / double(N);
					for (int I = A; I + 2 <= A + N; ++I)
					{
						const double Sum = W[I] + W[I + 2];
						Vec3 D = P[I + 2] - P[I];
						double L = D.Length();
						if (Sum == 0.0 || L >= Two) continue;
						if (L < 1e-6 * Two)
						{
							// Folded flat on itself (rope fed straight down onto a deck does it): which way it opens is the
							// rope's own set, a direction that turns by the golden angle from point to point, so a pile
							// spreads into loops instead of standing as a stack. No dice: the same rope opens the same way.
							const double Turn = 2.399963229728653 * double(I);
							D = Vec3(std::cos(Turn), std::sin(Turn), 0.0);
							L = 1.0;
							const Vec3 Open = D * (-Two / (Sum + BendSoft));
							P[I] += Open * W[I];
							P[I + 2] -= Open * W[I + 2];
							continue;
						}
						const Vec3 Fix = D * ((L - Two) / ((Sum + BendSoft) * L));
						P[I] += Fix * W[I];
						P[I + 2] -= Fix * W[I + 2];
					}
				}

				// A held span is pulled toward its lay before the contacts, not after: after them, a lay through a sailor's
				// leg pulled the rope back into it every step and nothing put it out again (SailingSim.Visual.SheetClearance:
				// Bluebonnet's lazy jib sheet through a knee on a tack).
				for (int S = 0; S < NumSpans(); ++S)
				{
					if (Hold[S] <= 0.0 || !HasTarget[S]) continue;
					const double Pull = Hold[S] >= 1.0 ? 1.0 : 1.0 - std::exp(-H * Set.HoldRate * Hold[S] / (1.0 - Hold[S]));
					for (int I = First[S]; I <= First[S + 1]; ++I)
					{
						if (W[I] != 0.0) P[I] += (T[I] - P[I]) * Pull;
					}
				}

				Touch.assign(Count, Vec3());
				for (int I = 0; I < Count; ++I)
				{
					if (W[I] != 0.0)
					{
						Vec3 Nrm;
						const double In = Set.Radius - Field(P[I], Nrm);
						if (In > 0.0)
						{
							P[I] += Nrm * In;
							Touch[I] = Nrm;
							const Vec3 Moved = P[I] - Q[I];
							const Vec3 Along = Moved - Nrm * Moved.Dot(Nrm);
							const double Slip = Along.Length();
							if (Slip > 1e-12) P[I] -= Along * std::min(1.0, Set.Friction * In / Slip);
						}
					}
					if (I + 1 < Count && W[I] + W[I + 1] > 0.0)
					{
						Vec3 Nrm;
						const double In = Set.Radius - Field((P[I] + P[I + 1]) * 0.5, Nrm);
						if (In > 0.0)
						{
							const double Each = 2.0 * In / (W[I] + W[I + 1]);
							P[I] += Nrm * (Each * W[I]);
							P[I + 1] += Nrm * (Each * W[I + 1]);
							Touch[I] = Nrm;
							Touch[I + 1] = Nrm;
						}
					}
				}

				TopSpeed = 0.0;
				const double Lying = std::max(0.0, 1.0 - Set.ContactDamping * H);
				for (int I = 0; I < Count; ++I)
				{
					V[I] = (P[I] - Q[I]) / H;
					if (W[I] == 0.0) { Q[I] = P[I]; continue; }
					// Being pushed out of the boat is not being thrown: a point that was inside leaves at PushOutSpeed at most.
					const double Out = V[I].Dot(Touch[I]);
					if (Out > Set.PushOutSpeed) V[I] -= Touch[I] * (Out - Set.PushOutSpeed);
					// And a rope lying on something loses what little speed it has to it (it is soft, the deck is not smooth):
					// a pile stops creeping.
					if (Touch[I].X != 0.0 || Touch[I].Y != 0.0 || Touch[I].Z != 0.0) V[I] *= Lying;
					const double Speed = V[I].Length();
					if (Speed > Set.MaxSpeed) V[I] *= Set.MaxSpeed / Speed;
					TopSpeed = std::max(TopSpeed, std::min(Speed, Set.MaxSpeed));
				}

				// A rope's own friction is in its bending: each point's velocity is drawn toward the mean of its neighbours',
				// which stills a wriggle or a short bight in a second and hardly touches a long swing.
				const double Share = std::min(0.5, Set.BendDamping * H);
				if (Share > 0.0)
				{
					for (int S = 0; S < NumSpans(); ++S)
					{
						const int A = First[S], N = Spans[S].Segments;
						Vec3 Before = V[A];
						for (int I = A + 1; I < A + N; ++I)
						{
							const Vec3 Mine = V[I];
							V[I] += ((Before + V[I + 1]) * 0.5 - Mine) * Share;
							Before = Mine;
						}
					}
					TopSpeed = 0.0;
					for (int I = 0; I < Count; ++I) { if (W[I] != 0.0) TopSpeed = std::max(TopSpeed, V[I].Length()); }
				}

				// Running fittings: rope goes to the side that pulls, until both sides' stretch is within the fitting's
				// friction. Only a stretched side pulls (a span lying as long as its rope is slack, however it lies: slack
				// does not find its own way through a block), and it takes what it is short by, or what evens the two
				// when both are tight.
				for (int F = 1; F < NumSpans(); ++F)
				{
					if (Spans[F - 1].End != EEnd::Running) continue;
					const double La = Length(F - 1), Lb = Length(F), Ra = Rest(F - 1), Rb = Rest(F);
					const double Diff = std::max(0.0, Lb / Rb - 1.0) - std::max(0.0, La / Ra - 1.0);
					if (std::fabs(Diff) <= Set.FittingFriction || La + Lb < 1e-9) continue;
					const double Even = (Ra * Lb - Rb * La) / (La + Lb);   // to the span after, for equal strain
					const double Short = Diff > 0.0 ? Lb - Rb : La - Ra;
					const double Pass = std::min(std::fabs(Even), Short) * (Diff > 0.0 ? 1.0 : -1.0);
					MoveMaterial(F, -Pass * (1.0 - Set.FittingFriction / std::fabs(Diff)) * Set.FlowShare);
				}

				Quiet = TopSpeed < Set.SleepSpeed ? Quiet + H : 0.0;
				if (Quiet >= Set.SleepSeconds)
				{
					bAsleep = true;
					for (int I = 0; I < Count; ++I) V[I] = Vec3();
				}
			}
		};
	}
}

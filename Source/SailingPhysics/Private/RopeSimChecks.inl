// docs/rope-sim/ (rope physics phase A): the rope solver's checks (RopeSim.h). Included by RopeLayChecks.cpp, so the
// standalone tool (scripts/rope-check.sh) and SailingSim.Visual.RopeSim.* run the same code. Centimetres and seconds.

#include "RopeSim.h"

#include <chrono>

namespace Sailing
{
	namespace
	{
		using RopeSim::EEnd;
		using RopeSim::FFrame;
		using RopeSim::FRope;
		using RopeSim::FSpanSpec;

		constexpr double kSimG = 981.0;
		constexpr double kSimPi = 3.14159265358979323846;

		/** Nothing aboard. */
		struct FOpenAir
		{
			double operator()(const Vec3&, Vec3& N) const { N = Vec3(0.0, 0.0, 1.0); return 1e9; }
		};

		/** The model boat as a distance field: the deck at 20 cm and a cabin trunk 175 x 120 cm standing 50 cm above it, its
		 *  edges rounded at 3 cm (RopeLayChecks' trunk, with the radius a moulded edge has). The trunk's box goes on down
		 *  through the deck, so the nearest way out of it is never its underside. */
		struct FDeckAndTrunk
		{
			double operator()(const Vec3& P, Vec3& N) const
			{
				const double Round = 3.0;
				const Vec3 C(167.5, 0.0, 10.0), Half(87.5, 60.0, 60.0);
				const Vec3 L = P - C;
				const Vec3 A(std::fabs(L.X) - Half.X + Round, std::fabs(L.Y) - Half.Y + Round, std::fabs(L.Z) - Half.Z + Round);
				const Vec3 Out(std::max(A.X, 0.0), std::max(A.Y, 0.0), std::max(A.Z, 0.0));
				const double OutLen = Out.Length();
				const double Box = OutLen + std::min(std::max(A.X, std::max(A.Y, A.Z)), 0.0) - Round;
				const double Deck = P.Z - 20.0;
				if (Deck < Box) { N = Vec3(0.0, 0.0, 1.0); return Deck; }
				Vec3 G;
				if (OutLen > 1e-9) G = Out / OutLen;
				else if (A.X >= A.Y && A.X >= A.Z) G = Vec3(1.0, 0.0, 0.0);
				else if (A.Y >= A.Z) G = Vec3(0.0, 1.0, 0.0);
				else G = Vec3(0.0, 0.0, 1.0);
				N = Vec3(L.X < 0.0 ? -G.X : G.X, L.Y < 0.0 ? -G.Y : G.Y, L.Z < 0.0 ? -G.Z : G.Z);
				return Box;
			}
		};

		/** A round spar lying athwartships: its axis along Y through (150, 100), 15 cm in radius. */
		struct FSpar
		{
			static constexpr double CX = 150.0;
			static constexpr double CZ = 100.0;
			static constexpr double R = 15.0;
			double operator()(const Vec3& P, Vec3& N) const
			{
				const double DX = P.X - CX, DZ = P.Z - CZ;
				const double D = std::sqrt(DX * DX + DZ * DZ);
				N = D > 1e-9 ? Vec3(DX / D, 0.0, DZ / D) : Vec3(0.0, 0.0, 1.0);
				return D - R;
			}
		};

		/** Run a rope from T0 to T1 at Fps frames a second; Each(time) sets that frame's inputs before its Advance and
		 *  After(time) looks at the result. */
		template <typename FieldFn, typename EachFn, typename AfterFn>
		void SimRun(FRope& Rope, const RopeSim::FSettings& Set, FFrame& Frame, const FieldFn& Field, double T0, double T1, double Fps,
			const EachFn& Each, const AfterFn& After)
		{
			const int Frames = int(std::floor((T1 - T0) * Fps + 0.5));
			Rope.Advance(T0, Set, Frame, Field);   // the first call starts the rope's clock (and the same time again does nothing)
			for (int K = 1; K <= Frames; ++K)
			{
				const double Time = T0 + double(K) / Fps;
				Each(Time);
				Rope.Advance(Time, Set, Frame, Field);
				After(Time);
			}
		}
		struct FNoEach { void operator()(double) const {} };

		double SimBesselJ0(double X)
		{
			double Sum = 0.0, Term = 1.0;
			for (int K = 0; K < 24; ++K)
			{
				Sum += Term;
				Term *= -(X * X * 0.25) / (double(K + 1) * double(K + 1));
			}
			return Sum;
		}

		/** How far inside the field a rope's centreline goes: the points and four places along every segment. */
		template <typename FieldFn>
		double SimDeepest(const FRope& Rope, const FieldFn& Field)
		{
			double Deep = 0.0;
			const std::vector<Vec3>& P = Rope.Points();
			for (int I = 0; I + 1 < int(P.size()); ++I)
			{
				for (int K = 0; K < 5; ++K)
				{
					Vec3 N;
					Deep = std::max(Deep, -Field(RopeSim::Lerp(P[I], P[I + 1], double(K) / 4.0), N));
				}
			}
			return Deep;
		}

		/** The lazy jib sheet of RopeLayChecks: from a high clew over the trunk onto the side deck, with 40 cm to spare. */
		FRope SimLazySheet()
		{
			const std::vector<Vec3> Path = { Vec3(60.0, -40.0, 150.0), Vec3(100.0, -30.0, 75.0), Vec3(200.0, 55.0, 72.0), Vec3(203.0, 64.0, 66.0),
				Vec3(203.0, 66.0, 26.0), Vec3(200.0, 80.0, 22.0) };
			FRope Rope;
			Rope.Build({ Path.front(), Path.back() }, { FSpanSpec{ 66, 330.0, EEnd::Held } });
			Rope.Seed(0, Path);
			return Rope;
		}
	}

	FRopeLayCheck RopeLayChecks::SimHang()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: a hanging rope is a catenary";
		// 3.3 m of rope between two points 3 m apart at the same height.
		const double Span = 300.0, Length = 330.0;
		FRope Rope;
		Rope.Build({ Vec3(0.0, 0.0, 200.0), Vec3(Span, 0.0, 200.0) }, { FSpanSpec{ 66, Length, EEnd::Held } });
		RopeSim::FSettings Set;
		Set.Damping = 2.0;
		FFrame Frame;
		double Low = 1e9;
		SimRun(Rope, Set, Frame, FOpenAir(), 0.0, 10.0, 60.0, FNoEach(), [&](double) {});
		for (const Vec3& P : Rope.Points()) Low = std::min(Low, P.Z);
		// The catenary of that length: 2 a sinh(span / 2a) = length.
		double Lo = 10.0, Hi = 10000.0;
		for (int I = 0; I < 200; ++I)
		{
			const double Mid = 0.5 * (Lo + Hi);
			if (2.0 * Mid * std::sinh(Span / (2.0 * Mid)) > Length) Lo = Mid; else Hi = Mid;
		}
		const double Sag = Lo * (std::cosh(Span / (2.0 * Lo)) - 1.0);
		const double Got = 200.0 - Low;
		const double LengthErr = Rope.Length(0) / Length - 1.0;
		R.Lines.push_back(Fmt("sag %.2f cm, the catenary's %.2f cm (%.2f%% off; pass under 2%%)", Got, Sag, 100.0 * (Got / Sag - 1.0)));
		R.Lines.push_back(Fmt("its length as it hangs is %.3f%% off the rope's (pass under 1%%)", 100.0 * LengthErr));
		R.bPass = std::fabs(Got / Sag - 1.0) < 0.02 && std::fabs(LengthErr) < 0.01;
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimSwing()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: a hanging rope swings at a hanging chain's period";
		// A 2 m rope hung by one end, started in the chain's first mode: J0(2.405 sqrt(z / L)), z up from the free end.
		const double L = 200.0, Amp = 6.0;
		const int N = 40;
		FRope Rope;
		Rope.Build({ Vec3(0.0, 0.0, 300.0) }, { FSpanSpec{ N, L, EEnd::Free } });
		std::vector<Vec3> Line;
		for (int I = 0; I <= N; ++I)
		{
			const double Z = L * (1.0 - double(I) / double(N));
			Line.push_back(Vec3(Amp * SimBesselJ0(2.404826 * std::sqrt(Z / L)), 0.0, 300.0 - (L - Z)));
		}
		Rope.Seed(0, Line);
		RopeSim::FSettings Set;
		Set.Damping = 0.0;
		Set.DragPerLength = 0.0;
		Set.SleepSpeed = 0.0;
		FFrame Frame;
		std::vector<double> Crossings;
		double LastX = Rope.Points().back().X, LastT = 0.0;
		SimRun(Rope, Set, Frame, FOpenAir(), 0.0, 12.0, 240.0, FNoEach(), [&](double Time)
		{
			const double X = Rope.Points().back().X;
			if ((LastX > 0.0) != (X > 0.0)) Crossings.push_back(LastT + (Time - LastT) * LastX / (LastX - X));
			LastX = X;
			LastT = Time;
		});
		const double Expect = 2.0 * kSimPi / (1.202413 * std::sqrt(kSimG / L));
		double Period = 0.0;
		if (Crossings.size() >= 3) Period = 2.0 * (Crossings.back() - Crossings.front()) / double(Crossings.size() - 1);
		R.Lines.push_back(Fmt("period %.3f s over %.0f half swings, a hanging chain's %.3f s (%.2f%% off; pass under 5%%)",
			Period, double(Crossings.size()) - 1.0, Expect, 100.0 * (Period / Expect - 1.0)));
		R.bPass = Crossings.size() >= 6 && std::fabs(Period / Expect - 1.0) < 0.05;
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimLength()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: a rope keeps its length (it is not elastic)";
		RopeSim::FSettings Set;
		FFrame Frame;
		// A 4 m tail whipped by its end (round a 40 cm circle twice a second: 5 m/s), a 4 m sheet between two points with
		// one end swung at 2 m/s, and the same sheet flogged at 5 m/s, which snaps it tight twice a second.
		auto Shake = [&](bool bTail, double Hz, double& Worst, double& Mean)
		{
			FRope Rope;
			if (bTail) Rope.Build({ Vec3(0.0, 0.0, 500.0) }, { FSpanSpec{ 80, 400.0, EEnd::Free } });
			else Rope.Build({ Vec3(0.0, 0.0, 300.0), Vec3(300.0, 0.0, 300.0) }, { FSpanSpec{ 80, 400.0, EEnd::Held } });
			double Sum = 0.0;
			int Frames = 0;
			Worst = 0.0;
			SimRun(Rope, Set, Frame, FOpenAir(), 0.0, 8.0, 60.0,
				[&](double Time)
				{
					const double Grow = 40.0 * std::min(1.0, Time), Turn = 2.0 * kSimPi * Hz * Time;   // the circle opens over the first second
					Rope.SetFitting(0, bTail ? Vec3(Grow * std::cos(Turn), Grow * std::sin(Turn), 500.0)
						: Vec3(Grow * (std::cos(Turn) - 1.0), 0.0, 300.0 + Grow * std::sin(Turn)));
				},
				[&](double)
				{
					const double Off = std::fabs(Rope.Length(0) / 400.0 - 1.0);
					Worst = std::max(Worst, Off);
					Sum += Off;
					++Frames;
				});
			Mean = Sum / double(Frames);
			return Rope.Reseeds;
		};
		double TailWorst = 0.0, TailMean = 0.0, SwungWorst = 0.0, SwungMean = 0.0, SnapWorst = 0.0, SnapMean = 0.0;
		const int Laid = Shake(true, 2.0, TailWorst, TailMean) + Shake(false, 0.8, SwungWorst, SwungMean) + Shake(false, 2.0, SnapWorst, SnapMean);
		R.Lines.push_back(Fmt("4 m tail whipped at 5 m/s: at worst %.3f%% off its length; 4 m sheet swung at 2 m/s: %.3f%% (pass under 1%%)", 100.0 * TailWorst, 100.0 * SwungWorst));
		R.Lines.push_back(Fmt("the sheet flogged at 5 m/s, snapping tight: %.2f%% off on average (pass under 1%%), %.1f%% at the worst instant (pass under 20%%: it is never thrown)",
			100.0 * SnapMean, 100.0 * SnapWorst));
		R.bPass = TailWorst < 0.01 && SwungWorst < 0.01 && SnapMean < 0.01 && SnapWorst < 0.2 && Laid == 0;
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimOverCurve()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: a rope lies on a curve it is draped over";
		// 1.8 m of rope over a round spar (15 cm radius), its ends made off 60 cm below the spar's axis either side: 8 cm
		// more than the tight path, so its own weight holds it on the top.
		FRope Rope;
		Rope.Build({ Vec3(120.0, 0.0, 40.0), Vec3(180.0, 0.0, 40.0) }, { FSpanSpec{ 60, 180.0, EEnd::Held } });
		Rope.Seed(0, { Vec3(120.0, 0.0, 40.0), Vec3(128.0, 0.0, 120.0), Vec3(172.0, 0.0, 120.0), Vec3(180.0, 0.0, 40.0) });
		RopeSim::FSettings Set;
		FFrame Frame;
		const FSpar Spar;
		SimRun(Rope, Set, Frame, Spar, 0.0, 6.0, 60.0, FNoEach(), [&](double) {});
		int Touching = 0;
		double WorstOff = 0.0, WorstIn = 0.0, TopGap = 1e9;
		for (const Vec3& P : Rope.Points())
		{
			Vec3 N;
			const double Gap = Spar(P, N) - Set.Radius;   // the rope's skin to the spar
			WorstIn = std::max(WorstIn, -Gap);
			if (P.Z > FSpar::CZ + 5.0 && std::fabs(P.X - FSpar::CX) < 12.0) { ++Touching; WorstOff = std::max(WorstOff, std::fabs(Gap)); }
			if (std::fabs(P.X - FSpar::CX) < 2.0 && P.Z > FSpar::CZ) TopGap = std::min(TopGap, std::fabs(Gap));
		}
		R.Lines.push_back(Fmt("%.0f points over the top of the spar, the furthest %.2f mm off its surface (pass under 2 mm); on the crown %.2f mm",
			double(Touching), 10.0 * WorstOff, 10.0 * TopGap));
		R.Lines.push_back(Fmt("deepest into the spar %.3f mm; asleep %.0f; length %.2f%% off", 10.0 * WorstIn, Rope.Asleep() ? 1.0 : 0.0,
			100.0 * (Rope.Length(0) / 180.0 - 1.0)));
		R.bPass = Touching >= 6 && WorstOff < 0.2 && WorstIn < 0.05 && TopGap < 0.2;
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimHeldStaysOut()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: a rope held toward a lay through a leg stays out of the leg";
		// A sheet half held to a lay that runs straight through a round thing (a sailor's leg, as the spar: the lay is the
		// lay's own business; the rope must not follow it in). Bluebonnet's lazy jib sheet through a sailor's knee on a tack
		// (SailingSim.Visual.SheetClearance) was the hold pulling the rope back in after the contacts every step.
		FRope Rope;
		Rope.Build({ Vec3(0.0, 0.0, 100.0), Vec3(300.0, 0.0, 100.0) }, { FSpanSpec{ 60, 310.0, EEnd::Held } });
		Rope.Seed(0, { Vec3(0.0, 0.0, 100.0), Vec3(130.0, 0.0, 125.0), Vec3(170.0, 0.0, 125.0), Vec3(300.0, 0.0, 100.0) });
		RopeSim::FSettings Set;
		FFrame Frame;
		const FSpar Spar;
		const std::vector<Vec3> Through = { Vec3(0.0, 0.0, 100.0), Vec3(300.0, 0.0, 100.0) };
		double Deepest = 0.0;
		for (const double Hold : { 0.3, 0.7, 0.95 })
		{
			Rope.SetTarget(0, Through, Hold);
			SimRun(Rope, Set, Frame, Spar, 4.0 * (Hold == 0.3 ? 0.0 : Hold == 0.7 ? 1.0 : 2.0), 4.0 * (Hold == 0.3 ? 1.0 : Hold == 0.7 ? 2.0 : 3.0), 60.0, FNoEach(),
				[&](double Time) { if (Time > 4.0 * (Hold == 0.3 ? 0.0 : Hold == 0.7 ? 1.0 : 2.0) + 1.0) Deepest = std::max(Deepest, SimDeepest(Rope, Spar)); });
			R.Lines.push_back(Fmt("held %.2f to a lay through the spar: deepest so far %.2f mm into it (pass under %.2f mm, half the rope's radius)", Hold, 10.0 * Deepest, 5.0 * Set.Radius));
		}
		R.bPass = Deepest < 0.5 * Set.Radius;
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimStaysOut()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: a loose sheet thrown about stays out of the boat";
		// The lazy sheet over the trunk, its clew flogging (30 x 60 x 40 cm, up to 3.5 m/s) while the boat rolls 15 degrees
		// each way: its centreline never more than half its radius into the trunk or the deck.
		FRope Rope = SimLazySheet();
		RopeSim::FSettings Set;
		FFrame Frame;
		const FDeckAndTrunk Boat;
		double Deepest = 0.0, Fastest = 0.0, WorstLength = 0.0;
		SimRun(Rope, Set, Frame, Boat, 0.0, 8.0, 60.0,
			[&](double Time)
			{
				Rope.SetFitting(0, Vec3(60.0 + 30.0 * std::sin(2.0 * kSimPi * 0.7 * Time), -40.0 + 60.0 * std::sin(2.0 * kSimPi * 0.45 * Time),
					150.0 + 40.0 * std::sin(2.0 * kSimPi * 1.1 * Time)));
				const double Roll = 0.26 * std::sin(2.0 * kSimPi * 0.4 * Time);
				Frame.Gravity = Vec3(0.0, kSimG * std::sin(Roll), -kSimG * std::cos(Roll));
			},
			[&](double)
			{
				Deepest = std::max(Deepest, SimDeepest(Rope, Boat));
				Fastest = std::max(Fastest, Rope.MaxSpeed());
				WorstLength = std::max(WorstLength, std::fabs(Rope.Length(0) / 330.0 - 1.0));
			});
		R.Lines.push_back(Fmt("deepest the centreline went into the boat: %.2f mm (pass under %.2f mm, half the rope's radius)", 10.0 * Deepest, 5.0 * Set.Radius));
		R.Lines.push_back(Fmt("fastest point %.1f m/s; length at worst %.2f%% off; laid again %.0f times", Fastest / 100.0, 100.0 * WorstLength, double(Rope.Reseeds)));
		R.bPass = Deepest < 0.5 * Set.Radius && Rope.Reseeds == 0;
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimTightSteady()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: a loaded sheet is the lay, and lets go and takes up without a jump";
		// The sheet over the trunk's corner to its lead, as the lay draws it loaded: the rope is as long as that path.
		const Vec3 Clew(60.0, -40.0, 150.0), Lead(200.0, 80.0, 22.0);
		const std::vector<Vec3> Over = { Vec3(150.0, 20.0, 71.0), Vec3(185.0, 58.0, 71.0), Vec3(187.0, 61.5, 68.0), Vec3(190.0, 61.5, 24.0) };
		auto LayFor = [&](double In)
		{
			std::vector<Vec3> Line = { Clew + (Over[0] - Clew).Normalized() * In };
			Line.insert(Line.end(), Over.begin(), Over.end());
			Line.push_back(Lead);
			return Line;
		};
		double Length = 0.0;
		{
			const std::vector<Vec3> Line = LayFor(0.0);
			for (int I = 0; I + 1 < int(Line.size()); ++I) Length += (Line[I + 1] - Line[I]).Length();
		}
		FRope Rope;
		Rope.Build({ Clew, Lead }, { FSpanSpec{ 52, Length, EEnd::Held } });
		Rope.Seed(0, LayFor(0.0));
		RopeSim::FSettings Set;
		FFrame Frame;
		const FDeckAndTrunk Boat;
		std::vector<Vec3> Want(Rope.NumPoints());
		RopeSim::Resample(LayFor(0.0), Rope.NumPoints(), Want.data());
		double HeldOff = 0.0, LetGoStep = 0.0, TakeUpStep = 0.0, EndOff = 0.0, Dropped = 0.0;
		std::vector<Vec3> Last = Rope.Points();
		auto Biggest = [&]()
		{
			double M = 0.0;
			for (int I = 0; I < Rope.NumPoints(); ++I) M = std::max(M, (Rope.Points()[I] - Last[I]).Length());
			Last = Rope.Points();
			return M;
		};
		// Loaded for a second in a boat thrown about: on the lay.
		SimRun(Rope, Set, Frame, Boat, 0.0, 1.0, 60.0,
			[&](double Time) { Rope.SetTarget(0, LayFor(0.0), 1.0); Frame.Gravity = Vec3(0.0, 300.0 * std::sin(9.0 * Time), -kSimG); },
			[&](double)
			{
				for (int I = 0; I < Rope.NumPoints(); ++I) HeldOff = std::max(HeldOff, (Rope.Points()[I] - Want[I]).Length());
				Biggest();
			});
		Frame.Gravity = Vec3(0.0, 0.0, -kSimG);
		// The sheet let fly: over half a second the load goes (the hold to nothing) and the clew comes 30 cm in; loose for
		// a second and a half.
		SimRun(Rope, Set, Frame, Boat, 1.0, 3.0, 60.0,
			[&](double Time)
			{
				const double U = std::min(1.0, (Time - 1.0) / 0.5);
				Rope.SetFitting(0, LayFor(30.0 * U)[0]);
				Rope.SetTarget(0, LayFor(30.0 * U), 1.0 - U);
			},
			[&](double) { LetGoStep = std::max(LetGoStep, Biggest()); });
		for (int I = 0; I < Rope.NumPoints(); ++I) Dropped = std::max(Dropped, (Rope.Points()[I] - Want[I]).Length());
		// Sheeted in again over half a second.
		SimRun(Rope, Set, Frame, Boat, 3.0, 3.75, 60.0,
			[&](double Time)
			{
				const double U = std::min(1.0, (Time - 3.0) / 0.5);
				Rope.SetFitting(0, LayFor(30.0 * (1.0 - U))[0]);
				Rope.SetTarget(0, LayFor(30.0 * (1.0 - U)), U);
			},
			[&](double) { TakeUpStep = std::max(TakeUpStep, Biggest()); });
		for (int I = 0; I < Rope.NumPoints(); ++I) EndOff = std::max(EndOff, (Rope.Points()[I] - Want[I]).Length());
		R.Lines.push_back(Fmt("loaded: at most %.3f mm off the lay (pass under 2 mm)", 10.0 * HeldOff));
		R.Lines.push_back(Fmt("let fly: it hung up to %.0f cm off the lay, the most any point moved in a frame %.1f cm; sheeted in: %.1f cm a frame (pass under 15 cm, 9 m/s: no jump), ending %.3f mm off the lay",
			Dropped, LetGoStep, TakeUpStep, 10.0 * EndOff));
		R.bPass = HeldOff < 0.2 && Dropped > 5.0 && LetGoStep < 15.0 && TakeUpStep < 15.0 && EndOff < 0.2 && SimDeepest(Rope, Boat) < 0.5 * Set.Radius;
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimComesToRest()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: a rope dropped on deck comes to rest and goes to sleep";
		// A 1.5 m tail from a cleat 40 cm above the side deck, let go from straight out along the deck.
		FRope Rope;
		Rope.Build({ Vec3(300.0, 90.0, 60.0) }, { FSpanSpec{ 30, 150.0, EEnd::Free } }, Vec3(1.0, 0.0, 0.0));
		RopeSim::FSettings Set;
		FFrame Frame;
		const FDeckAndTrunk Boat;
		double AsleepAt = -1.0, MovedAfter = 0.0;
		std::vector<Vec3> AtSleep;
		SimRun(Rope, Set, Frame, Boat, 0.0, 5.0, 60.0, FNoEach(), [&](double Time)
		{
			if (AsleepAt < 0.0 && Rope.Asleep()) { AsleepAt = Time; AtSleep = Rope.Points(); }
			else if (AsleepAt >= 0.0)
			{
				for (int I = 0; I < Rope.NumPoints(); ++I) MovedAfter = std::max(MovedAfter, (Rope.Points()[I] - AtSleep[I]).Length());
			}
		});
		int OnDeck = 0;
		for (const Vec3& P : Rope.Points()) OnDeck += P.Z < 20.0 + Set.Radius + 0.2 ? 1 : 0;
		R.Lines.push_back(Fmt("asleep %.2f s after it was let go (pass under 3 s), %.0f of its 31 points lying on the deck, moved %.3f mm since",
			AsleepAt, double(OnDeck), 10.0 * MovedAfter));
		// A rope hanging still in the air goes to sleep too: 3 m between two points on long segments and short, and 1 m on
		// 3 cm ones, nearly tight to deep (on long segments it buzzed for ever, nearly tight it bounced, and on short
		// ones it trembled, until the preview showed all three).
		double Slowest = 0.0;
		int Hung = 0, HungAsleep = 0;
		struct FHung { double Span; int Segments; };
		for (const FHung& Case : { FHung{ 300.0, 12 }, FHung{ 300.0, 36 }, FHung{ 100.0, 36 } })
		{
			for (const double Slack : { 0.001, 0.003, 0.02, 0.15 })
			{
				const Vec3 A(0.0, 0.0, 200.0), B(Case.Span, 0.3 * Case.Span, 210.0);
				FRope Hang;
				Hang.Build({ A, B }, { FSpanSpec{ Case.Segments, (B - A).Length() * (1.0 + Slack), EEnd::Held } });
				double At = -1.0;
				SimRun(Hang, Set, Frame, FOpenAir(), 0.0, 8.0, 60.0, FNoEach(), [&](double Time) { if (At < 0.0 && Hang.Asleep()) At = Time; });
				if (At < 0.0) R.Lines.push_back(Fmt("  still awake after 8 s: %.0f m on %.0f segments, %.1f%% of slack, fastest point %.1f cm/s", Case.Span / 100.0, double(Case.Segments), 100.0 * Slack, Hang.MaxSpeed()));
				++Hung;
				HungAsleep += At > 0.0 ? 1 : 0;
				Slowest = std::max(Slowest, At);
			}
		}
		R.Lines.push_back(Fmt("hanging in the air (3 m on 12 and 36 segments, 1 m on 36; 0.1%% to 15%% of slack): %.0f of %.0f asleep, the slowest in %.2f s (pass under 6 s)",
			double(HungAsleep), double(Hung), Slowest));
		R.bPass = AsleepAt > 0.0 && AsleepAt < 3.0 && MovedAfter == 0.0 && OnDeck >= 10 && SimDeepest(Rope, Boat) < 0.5 * Set.Radius
			&& HungAsleep == Hung && Slowest < 6.0;
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimTrim()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: trimming takes rope from the sheet into the tail, and a block lets it run";
		RopeSim::FSettings Set;
		FFrame Frame;
		const FDeckAndTrunk Boat;
		bool bPass = true;
		{
			// A sheet from the clew to a cleat with a 60 cm tail; a metre trimmed in over a second.
			FRope Rope;
			Rope.Build({ Vec3(0.0, 90.0, 150.0), Vec3(200.0, 90.0, 60.0) }, { FSpanSpec{ 50, 340.0, EEnd::Held }, FSpanSpec{ 32, 60.0, EEnd::Free } },
				Vec3(0.3, 0.2, -1.0).Normalized());
			SimRun(Rope, Set, Frame, Boat, 0.0, 1.0, 60.0, FNoEach(), [&](double) {});
			const double Sheet0 = Rope.Rest(0), Tail0 = Rope.Rest(1), Braid0 = Rope.MaterialAt(Rope.SpanFirst(1));
			double Step = 0.0;
			std::vector<Vec3> Last = Rope.Points();
			SimRun(Rope, Set, Frame, Boat, 1.0, 4.0, 60.0,
				[&](double Time) { if (Time <= 2.0 + 1e-9) Rope.Feed(1, 100.0 / 60.0); },
				[&](double)
				{
					for (int I = 0; I < Rope.NumPoints(); ++I) Step = std::max(Step, (Rope.Points()[I] - Last[I]).Length());
					Last = Rope.Points();
				});
			const double Sheet = Sheet0 - Rope.Rest(0), Tail = Rope.Rest(1) - Tail0, Braid = Braid0 - Rope.MaterialAt(Rope.SpanFirst(1));
			const double TailLies = Rope.Length(1) / Rope.Rest(1) - 1.0;
			R.Lines.push_back(Fmt("1 m trimmed: the sheet %.2f cm shorter, the tail %.2f cm longer, the braid run %.2f cm through the cleat", Sheet, Tail, Braid));
			R.Lines.push_back(Fmt("the tail as it lies is %.2f%% off its length; the most a point moved in a frame %.1f cm; in the boat %.2f mm",
				100.0 * TailLies, Step, 10.0 * SimDeepest(Rope, Boat)));
			bPass = bPass && std::fabs(Sheet - 100.0) < 1e-6 && std::fabs(Tail - 100.0) < 1e-6 && std::fabs(Braid - 100.0) < 1e-6
				&& std::fabs(TailLies) < 0.02 && Step < 8.0 && SimDeepest(Rope, Boat) < 0.5 * Set.Radius;
		}
		{
			// A sheet through a lead block: the clew goes 70 cm further off and the rope it needs comes through the block.
			FRope Rope;
			Rope.Build({ Vec3(0.0, 90.0, 150.0), Vec3(150.0, 90.0, 25.0), Vec3(300.0, 90.0, 60.0) },
				{ FSpanSpec{ 44, 220.0, EEnd::Running }, FSpanSpec{ 40, 200.0, EEnd::Held } });
			SimRun(Rope, Set, Frame, Boat, 0.0, 1.0, 60.0, FNoEach(), [&](double) {});
			const double Total0 = Rope.Rest(0) + Rope.Rest(1), Before = Rope.Rest(0);
			const double Need = (Vec3(-55.0, 90.0, 185.0) - Vec3(150.0, 90.0, 25.0)).Length() - Before;
			double WorstStrain = 0.0;
			SimRun(Rope, Set, Frame, Boat, 1.0, 4.0, 60.0,
				[&](double Time)
				{
					const double U = std::min(1.0, Time - 1.0);
					Rope.SetFitting(0, Vec3(-55.0 * U, 90.0, 150.0 + 35.0 * U));
				},
				[&](double) { WorstStrain = std::max(WorstStrain, Rope.Length(0) / Rope.Rest(0) - 1.0); });
			const double Through = Rope.Rest(0) - Before;
			const double StrainA = Rope.Length(0) / Rope.Rest(0) - 1.0, StrainB = Rope.Length(1) / Rope.Rest(1) - 1.0;
			R.Lines.push_back(Fmt("through the block: %.1f cm ran to the clew's side (it was %.1f cm short); the rope's total changed by %.6f cm",
				Through, Need, Rope.Rest(0) + Rope.Rest(1) - Total0));
			R.Lines.push_back(Fmt("the two sides end %.2f%% and %.2f%% tight (within the block's friction, 1%%); at worst %.2f%% stretched on the way",
				100.0 * StrainA, 100.0 * StrainB, 100.0 * WorstStrain));
			bPass = bPass && Need > 20.0 && Through > Need - 0.02 * Rope.Rest(0) && std::fabs(Rope.Rest(0) + Rope.Rest(1) - Total0) < 1e-9
				&& std::fabs(StrainA - StrainB) < Set.FittingFriction + 0.005 && WorstStrain < 0.03;
		}
		{
			// Slack does not find its own way through a block: both sides hang slack and the clew's end is shaken.
			FRope Rope;
			Rope.Build({ Vec3(0.0, 0.0, 200.0), Vec3(150.0, 0.0, 200.0), Vec3(300.0, 0.0, 200.0) },
				{ FSpanSpec{ 30, 180.0, EEnd::Running }, FSpanSpec{ 30, 180.0, EEnd::Held } });
			SimRun(Rope, Set, Frame, FOpenAir(), 0.0, 1.0, 60.0, FNoEach(), [&](double) {});
			const double Before = Rope.Rest(0);
			double Crept = 0.0;
			SimRun(Rope, Set, Frame, FOpenAir(), 1.0, 5.0, 60.0,
				[&](double Time)
				{
					const double Open = std::min(1.0, Time - 1.0), Ang = 2.0 * kSimPi * 4.0 * (Time - 1.0);
					Rope.SetFitting(0, Vec3(20.0 * Open * std::sin(Ang), 20.0 * Open * std::sin(1.3 * Ang), 200.0 + 10.0 * Open * (1.0 - std::cos(Ang))));
				},
				[&](double) { Crept = std::max(Crept, std::fabs(Rope.Rest(0) - Before)); });
			R.Lines.push_back(Fmt("both sides slack and one end flogged at 5 m/s for 4 s (never tight): %.2f cm crept through the block (pass under 1 cm)", Crept));
			bPass = bPass && Crept < 1.0;
		}
		R.bPass = bPass;
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimFrameRates()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: the same rope at 30, 45, 60 and 120 frames a second";
		// Two seconds of a sheet over the trunk with a 60 cm tail: the clew swinging, the boat rolling, 30 cm trimmed in.
		RopeSim::FSettings Set;
		const FDeckAndTrunk Boat;
		auto Run = [&](double Fps)
		{
			FRope Rope;
			Rope.Build({ Vec3(60.0, -40.0, 150.0), Vec3(200.0, 80.0, 30.0) }, { FSpanSpec{ 66, 330.0, EEnd::Held }, FSpanSpec{ 24, 60.0, EEnd::Free } });
			Rope.Seed(0, { Vec3(60.0, -40.0, 150.0), Vec3(100.0, -30.0, 75.0), Vec3(200.0, 55.0, 72.0), Vec3(203.0, 64.0, 66.0), Vec3(203.0, 66.0, 34.0), Vec3(200.0, 80.0, 30.0) });
			FFrame Frame;
			double LastTime = 0.0;
			SimRun(Rope, Set, Frame, Boat, 0.0, 2.0, Fps,
				[&](double Time)
				{
					Rope.SetFitting(0, Vec3(60.0 + 15.0 * std::sin(2.0 * kSimPi * 0.5 * Time), -40.0 + 20.0 * std::sin(2.0 * kSimPi * 0.35 * Time), 150.0));
					const double Roll = 0.17 * std::sin(2.0 * kSimPi * 0.4 * Time);
					Frame.Gravity = Vec3(0.0, kSimG * std::sin(Roll), -kSimG * std::cos(Roll));
					const double A = std::clamp(LastTime, 0.5, 1.5), B = std::clamp(Time, 0.5, 1.5);
					Rope.Feed(1, 30.0 * (B - A));
					LastTime = Time;
				},
				[&](double) {});
			return Rope;
		};
		const FRope Ref = Run(120.0);
		double Worst = 0.0;
		bool bPass = true;
		for (double Fps : { 30.0, 45.0, 60.0 })
		{
			const FRope Rope = Run(Fps);
			double Off = 0.0;
			for (int I = 0; I < Rope.NumPoints(); ++I) Off = std::max(Off, (Rope.Points()[I] - Ref.Points()[I]).Length());
			R.Lines.push_back(Fmt("%.0f fps: at most %.2f cm from the rope at 120 fps after 2 s; rope trimmed %.3f cm", Fps, Off, 330.0 - Rope.Rest(0)));
			Worst = std::max(Worst, Off);
			bPass = bPass && std::fabs(330.0 - Rope.Rest(0) - 30.0) < 1e-6;
		}
		R.Lines.push_back(Fmt("pass under 2 cm on a 3.9 m rope (the frames only differ in how finely they see the clew and the roll)"));
		R.bPass = bPass && Worst < 2.0;
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimFailSafe()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: a held clock, a reset, a hitch and a bad number";
		RopeSim::FSettings Set;
		FFrame Frame;
		const FDeckAndTrunk Boat;
		FRope Rope = SimLazySheet();
		double Time = 0.0;
		for (int K = 0; K < 60; ++K) { Time += 1.0 / 60.0; Rope.Advance(Time, Set, Frame, Boat); }
		auto Same = [](const std::vector<Vec3>& A, const std::vector<Vec3>& B)
		{
			for (int I = 0; I < int(A.size()); ++I) { if (A[I].X != B[I].X || A[I].Y != B[I].Y || A[I].Z != B[I].Z) return false; }
			return true;
		};
		auto Moved = [](const std::vector<Vec3>& A, const std::vector<Vec3>& B)
		{
			double M = 0.0;
			for (int I = 0; I < int(A.size()); ++I) M = std::max(M, (A[I] - B[I]).Length());
			return M;
		};
		// The world held (photo mode, rule 9): the same time again and again changes nothing, to the bit.
		std::vector<Vec3> Was = Rope.Points();
		for (int K = 0; K < 10; ++K) Rope.Advance(Time, Set, Frame, Boat);
		const bool bHeld = Same(Was, Rope.Points());
		// A reset (the clock back to zero): no step, no move; then it carries on.
		Rope.Advance(0.0, Set, Frame, Boat);
		const bool bReset = Same(Was, Rope.Points());
		Rope.Advance(1.0 / 60.0, Set, Frame, Boat);
		const double AfterReset = Moved(Was, Rope.Points());
		// A two second hitch: only MaxSteps steps are run.
		Was = Rope.Points();
		Rope.Advance(2.0 + 1.0 / 60.0, Set, Frame, Boat);
		const double AfterHitch = Moved(Was, Rope.Points());
		// A point that is not a number: the rope is laid again on its target, and sound.
		const std::vector<Vec3> Lay = { Vec3(60.0, -40.0, 150.0), Vec3(110.0, -20.0, 90.0), Vec3(170.0, 40.0, 80.0), Vec3(200.0, 72.0, 60.0), Vec3(200.0, 80.0, 22.0) };
		Rope.SetTarget(0, Lay, 0.0);
		Rope.Poke(20, Vec3(std::nan(""), 0.0, 0.0));
		Rope.Advance(2.0 + 2.0 / 60.0, Set, Frame, Boat);
		bool bFinite = Rope.Reseeds == 1;
		for (const Vec3& P : Rope.Points()) bFinite = bFinite && RopeSim::Finite(P);
		for (int K = 3; K < 240; ++K) Rope.Advance(2.0 + double(K) / 60.0, Set, Frame, Boat);
		const double Deep = SimDeepest(Rope, Boat);
		// A tail lying on the deck is asleep after 4 s; its cleat moved 2 cm wakes it, and so does the boat heeling.
		FRope Tail;
		Tail.Build({ Vec3(300.0, 90.0, 60.0) }, { FSpanSpec{ 30, 150.0, EEnd::Free } }, Vec3(1.0, 0.0, 0.0));
		SimRun(Tail, Set, Frame, Boat, 0.0, 4.0, 60.0, FNoEach(), [&](double) {});
		const bool bSlept = Tail.Asleep();
		Tail.SetFitting(0, Vec3(300.0, 90.0, 62.0));
		Tail.Advance(4.1, Set, Frame, Boat);
		bool bWoke = !Tail.Asleep();
		SimRun(Tail, Set, Frame, Boat, 4.1, 8.0, 60.0, FNoEach(), [&](double) {});
		const bool bSleptAgain = Tail.Asleep();
		Frame.Gravity = Vec3(0.0, 170.0, -966.0);
		Tail.Advance(8.1, Set, Frame, Boat);
		bWoke = bWoke && bSleptAgain && !Tail.Asleep();
		Frame.Gravity = Vec3(0.0, 0.0, -kSimG);
		R.Lines.push_back(Fmt("held clock: unchanged to the bit %.0f; reset: unchanged %.0f, then a frame moved it %.2f cm", bHeld ? 1.0 : 0.0, bReset ? 1.0 : 0.0, AfterReset));
		R.Lines.push_back(Fmt("a 2 s hitch moved it %.2f cm (%.0f steps run, not 480)", AfterHitch, double(Set.MaxSteps)));
		R.Lines.push_back(Fmt("a bad number: laid again once and sound %.0f; then %.2f mm into the boat; asleep %.0f, woken by its clew %.0f",
			bFinite ? 1.0 : 0.0, 10.0 * Deep, bSlept ? 1.0 : 0.0, bWoke ? 1.0 : 0.0));
		R.bPass = bHeld && bReset && AfterReset < 3.0 && AfterHitch < 10.0 && bFinite && Rope.Reseeds == 1 && Deep < 0.5 * Set.Radius && bSlept && bWoke;
		return R;
	}

	FRopeLayCheck RopeLayChecks::SimCost()
	{
		FRopeLayCheck R;
		R.Name = "Rope sim: what it costs";
		// Eight 4 m ropes over the trunk at 5 cm (648 points), the boat rolling so none sleeps: time per point per step.
		RopeSim::FSettings Set;
		FFrame Frame;
		const FDeckAndTrunk Boat;
		std::vector<FRope> Ropes(8);
		for (int K = 0; K < 8; ++K)
		{
			const double X = 70.0 + 25.0 * double(K);
			Ropes[K].Build({ Vec3(X, -110.0, 120.0), Vec3(X, 110.0, 30.0) }, { FSpanSpec{ 80, 400.0, EEnd::Held } });
			Ropes[K].Seed(0, { Vec3(X, -110.0, 120.0), Vec3(X, -50.0, 110.0), Vec3(X, 60.0, 100.0), Vec3(X, 110.0, 30.0) });
		}
		const int Frames = 600;
		long long Points = 0;
		const auto T0 = std::chrono::steady_clock::now();
		for (int K = 1; K <= Frames; ++K)
		{
			const double Time = double(K) / 60.0;
			const double Roll = 0.21 * std::sin(2.0 * kSimPi * 0.4 * Time);
			Frame.Gravity = Vec3(0.0, kSimG * std::sin(Roll), -kSimG * std::cos(Roll));
			for (FRope& Rope : Ropes) { Rope.Advance(Time, Set, Frame, Boat); Points += 4 * Rope.NumPoints(); }
		}
		const double Ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - T0).count();
		double Deep = 0.0;
		int Reseeds = 0;
		for (const FRope& Rope : Ropes) { Deep = std::max(Deep, SimDeepest(Rope, Boat)); Reseeds += Rope.Reseeds; }
		const double PerPoint = Ns / double(Points);
		R.Lines.push_back(Fmt("%.0f ns a point a step on this machine: 648 points cost %.3f ms a frame at 60 fps, %.3f ms at 45 (the plan's budget: 0.3 ms on a worker)",
			PerPoint, PerPoint * 648.0 * 4.0 / 1e6, PerPoint * 648.0 * 5.333 / 1e6));
		R.Lines.push_back(Fmt("after 10 s: %.2f mm into the boat at most, laid again %.0f times (the time itself is not a pass mark: machines differ)", 10.0 * Deep, double(Reseeds)));
		R.bPass = Reseeds == 0 && Deep < 0.5 * Set.Radius;
		return R;
	}
}

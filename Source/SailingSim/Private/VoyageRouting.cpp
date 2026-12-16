#include "Voyage.h"
#include "VoyageForecast.h"
#include "Chart.h"
#include "Navigation.h"
#include "ReefCover.h"
#include <queue>

namespace VoyageRouting
{
	// Index chart edges independently of the terrain resolution. Small cays,
	// breakwaters and point hazards can fall between successive depth samples.
	struct FEdge { FVector2D A, B; double Radius; };
	struct FWater
	{
		TFunctionRef<double(FVector2D)> Depth;
		double Minimum, ReefEast;
		TMap<FIntPoint,TArray<FEdge>> Edges;
		TArray<const FChartData::FLine*> Areas;

		FWater(const FChartData& Chart,TFunctionRef<double(FVector2D)> Sample,double Draft,double Bank)
			: Depth(Sample), Minimum(Draft+.6), ReefEast(Bank)
		{
			Index(Chart.Coast,15.,false);
			Index(Chart.Docks,10.,false);
			Index(Chart.Hazards,55.,true);
		}

		bool ClearLeg(const FVoyageForecast& Model,FVector2D A,FVector2D B,double& At)
		{
			At = TimeLeg(&Model,A,B,At);
			return (!Model.Tide || At>=0.) && !InsideHazard(A) && Risk(A)>=0. && Cost(A,B)>=0.;
		}

		// Time the search corridor along its proposed axis. Check the final
		// segments again on their own timelines after any detours.
		FVector2D TideOrigin = FVector2D::ZeroVector, Axis = FVector2D::ZeroVector;
		TArray<FVector2D> Levels; // fraction along the leg, water above datum
		double TimeLeg(const FVoyageForecast* Model,FVector2D A,FVector2D B,double Time)
		{
			if (!Model) return Time;
			TArray<FVoyageForecast::FStep> Steps;
			const auto End = Model->Leg(A,B,Time,&Steps);
			if (!Model->Tide) return End.Seconds;
			TideOrigin = A;
			Axis = (B-A)/FMath::Max(1.e-8,(B-A).SizeSquared());
			Levels.Reset();
			for (const auto& Step : Steps)
			{
				if (Step.Seconds < 0.) break;
				const double Height = Model->Tide(FMath::Lerp(A,B,Step.Fraction),Step.Seconds);
				if (Levels.Num() && Step.Fraction == Levels.Last().X)
					Levels.Last().Y = FMath::Min(Height,Levels.Last().Y);
				else Levels.Emplace(Step.Fraction,Height);
			}
			return End.Seconds;
		}

		double WaterLevel(FVector2D P) const
		{
			if (Levels.IsEmpty()) return 0.;
			const double U = FMath::Clamp((P-TideOrigin)|Axis,0.,1.);
			int Lo=0, Hi=Levels.Num()-1;
			while (Hi-Lo>1)
			{
				const int Mid = (Lo+Hi)/2;
				if (Levels[Mid].X < U) Lo=Mid;
				else Hi=Mid;
			}
			if (Lo == Hi) return Levels[Lo].Y;
			return FMath::Lerp(Levels[Lo].Y,Levels[Hi].Y,
				FMath::Clamp((U-Levels[Lo].X)/(Levels[Hi].X-Levels[Lo].X),0.,1.));
		}

		static FIntPoint Cell(FVector2D P)
		{
			return {FMath::FloorToInt32(P.X/256.), FMath::FloorToInt32(P.Y/256.)};
		}

		void Index(const TArray<FChartData::FLine>& Lines, double Radius, bool bHazard)
		{
			for (const auto& Line : Lines)
			{
				const auto& Points = Line.Points;
				if (Points.IsEmpty()) continue;
				if (bHazard && Points.Num() >= 3 && Points[0].Equals(Points.Last(), .1)) Areas.Add(&Line);
				FVector2D A = Points[0];
				for (const auto B : Points)
				{
					const int Parts = FMath::Max(1,FMath::CeilToInt(FVector2D::Distance(A,B)/180.));
					for (int I=0; I<Parts; ++I)
					{
						const auto U = FMath::Lerp(A,B,double(I)/Parts);
						const auto V = FMath::Lerp(A,B,double(I+1)/Parts);
						const auto Box = FBox2D(U.ComponentMin(V), U.ComponentMax(V)).ExpandBy(Radius);
						const auto Lo = Cell(Box.Min), Hi = Cell(Box.Max);
						for (int X=Lo.X; X<=Hi.X; ++X)
							for (int Y=Lo.Y; Y<=Hi.Y; ++Y)
								Edges.FindOrAdd({X,Y}).Add({U,V,Radius});
					}
					A = B;
				}
			}
		}

		bool InsideHazard(FVector2D P) const
		{
			for (const auto* L : Areas)
			{
				if (!L->Bounds.IsInsideOrOn(P)) continue;
				bool Inside = false;
				FVector2D A = L->Points.Last();
				for (auto B : L->Points)
				{
					if ((A.Y > P.Y) != (B.Y > P.Y) && P.X < A.X + (P.Y-A.Y)*(B.X-A.X)/(B.Y-A.Y)) Inside = !Inside;
					A = B;
				}
				if (Inside) return true;
			}
			return false;
		}

		static double CoralHeight(FVector2D P,double D,double Bank)
		{
			return P.Y > Bank ? BiminiScenery::ReefCover(P.X,P.Y,D) : 0.;
		}

		// Negative means blocked. Leave extra room over the procedural coral bed.
		double Risk(FVector2D P) const
		{
			const double D = Depth(P);
			// High tide must never open dry land or a missing terrain tile.
			if (!(D > 0.)) return -1.;
			if (const auto* List = Edges.Find(Cell(P)))
				for (const auto& Edge : *List)
				{
					const auto AB = Edge.B - Edge.A;
					const double U = FMath::Clamp(((P-Edge.A) | AB) / FMath::Max(AB.SizeSquared(),1.e-9),0.,1.);
					if ((P-Edge.A-AB*U).SizeSquared() < Edge.Radius*Edge.Radius) return -1.;
				}
			const double Coral = CoralHeight(P,D,ReefEast);
			const double Margin = D + WaterLevel(P) - Minimum - Coral;
			if (Margin < 0.) return -1.;
			return 1.5*FMath::Max(0.,1.-Margin) + .8*Coral;
		}

		double Cost(FVector2D A, FVector2D B) const
		{
			const double Distance = FVector2D::Distance(A,B);
			const int N = FMath::Max(1,FMath::CeilToInt(Distance/8.));
			double Total = 0.;
			for (int I=1; I<=N; ++I)
			{
				const double R = Risk(FMath::Lerp(A,B,double(I)/N));
				if (R < 0.) return -1.;
				Total += R;
			}
			return Distance*(1.+Total/N);
		}

		// Sparse 8-way A*. Exact endpoints connect to the grid without rounding
		// the selected port into a dock. Bound time and memory on impossible legs.
		bool Search(FVector2D Start, FVector2D End, double Step, TArray<FVector2D>& Turns) const
		{
			struct FNode { double G; FIntPoint Parent; };
			struct FOpen
			{
				double F, G;
				FIntPoint At;
				bool operator<(const FOpen& B) const { return F > B.F; }
			};
			auto Point = [&](FIntPoint K) { return Start + FVector2D(K.X,K.Y)*Step; };
			TMap<FIntPoint,FNode> Nodes;
			std::priority_queue<FOpen> Open;
			Nodes.Add(FIntPoint::ZeroValue, {0.,FIntPoint::ZeroValue});
			Open.push({0.,0.,FIntPoint::ZeroValue});
			while (!Open.empty() && Nodes.Num() < 90000)
			{
				const FOpen Top = Open.top();
				Open.pop();
				if (Top.G > Nodes.FindChecked(Top.At).G) continue;
				const auto P = Point(Top.At);
				if (FVector2D::Distance(P,End) <= 2.*Step && Cost(P,End) >= 0.)
				{
					TArray<FVector2D> Back{End};
					for (auto K = Top.At; K != FIntPoint::ZeroValue; K = Nodes.FindChecked(K).Parent)
						Back.Add(Point(K));
					Back.Add(Start);
					// Skip grid zigzags only when a checked shortcut is comparably clear.
					int I = Back.Num()-1;
					while (I > 0)
					{
						int Best = I-1;
						double Via = 0.;
						for (int J=I-1, Misses=0; J>=0 && Misses<5 && I-J<=128; --J)
						{
							Via += Cost(Back[J+1],Back[J]);
							const double Direct = Cost(Back[I],Back[J]);
							if (Direct >= 0. && Direct <= Via*1.04) { Best = J; Misses = 0; }
							else ++Misses;
						}
						I = Best;
						if (I > 0 && !Back[I].Equals(End,.01)) Turns.Add(Back[I]);
					}
					return true;
				}
				for (int X=-1; X<=1; ++X)
				for (int Y=-1; Y<=1; ++Y)
				{
					if (!X && !Y) continue;
					const FIntPoint K = Top.At + FIntPoint(X,Y);
					const auto Q = Point(K);
					const auto* Old = Nodes.Find(K);
					if (Old && Old->G <= Top.G + FVector2D::Distance(P,Q)) continue;
					const double C = Cost(P,Q);
					if (C < 0. || (Old && Old->G <= Top.G+C)) continue;
					Nodes.Add(K,{Top.G+C,Top.At});
					Open.push({Top.G+C+1.12*FVector2D::Distance(Q,End),Top.G+C,K});
				}
			}
			return false;
		}
	};
}

int32 FVoyageForecast::FirstBlockedLeg(const FVoyage& Plan,FVector2D Here,const FChartData& Chart,
	TFunctionRef<double(FVector2D)> Depth,double Draft,double ReefEast,double Delay) const
{
	VoyageRouting::FWater Water(Chart,Depth,Draft,ReefEast);
	double Seconds = Delay;
	for (int I=Plan.Next; I<Plan.Marks.Num(); ++I)
	{
		const auto To = Plan.Marks[I].Value;
		if (!Water.ClearLeg(*this,Here,To,Seconds)) return I;
		Here = To;
	}
	return INDEX_NONE;
}

bool FVoyage::RouteLast(FVector2D From, const FChartData& Chart, TFunctionRef<double(FVector2D)> Depth,
	double Draft, double ReefEast, const FVoyageForecast* Model, double StartSeconds)
{
	if (Groups.IsEmpty() || !Marks.IsValidIndex(Groups.Last())) return false;
	VoyageRouting::FWater Water(Chart,Depth,Draft,ReefEast);
	if (Water.InsideHazard(From)) return false;
	FRoute Result;
	for (int I=Groups.Last(); I<Marks.Num(); ++I)
	{
		const auto To = Marks[I].Value;
		const int First = Result.Num();
		const double EndSeconds = Water.TimeLeg(Model,From,To,StartSeconds);
		if (Model && Model->Tide && EndSeconds < 0.) return false;
		if (Water.Risk(From)<0. || Water.Risk(To)<0. || Water.InsideHazard(To)) return false;
		const double Distance = FVector2D::Distance(From,To);
		const double Cost = Water.Cost(From,To);
		if (Cost < 0. || (Distance < 12000. && Cost > 1.12*Distance))
		{
			TArray<FVector2D> Turns;
			const double Step = FMath::Clamp(Distance/200.,20.,400.);
			if (!Water.Search(From,To,Step,Turns) && Cost < 0.) return false;
			for (const auto& Turn : Turns)
				Result.Emplace(FString::Printf(TEXT("Via %d"),Result.Num()+1),Turn);
		}
		Result.Add(Marks[I]);
		if (Result.Num()+Groups.Last()>64) return false;
		if (Model && Result.Num() > First+1)
		{
			for (int J=First; J<Result.Num(); ++J)
			{
				const auto Point = Result[J].Value;
				StartSeconds = Water.TimeLeg(Model,From,Point,StartSeconds);
				if ((Model->Tide && StartSeconds<0.) || Water.Risk(From)<0. || Water.Cost(From,Point)<0.) return false;
				From = Point;
			}
		}
		else
		{
			StartSeconds = EndSeconds;
			From = To;
		}
	}
	Marks.SetNum(Groups.Last());
	Marks.Append(MoveTemp(Result));
	return true;
}

double FVoyage::ForecastHours(const Sailing::FGeoAnchor& Anchor, FVector2D Here,
	TFunctionRef<FConditions(double)> Forecast) const
{
	FVoyageForecast Model;
	Model.Anchor = Anchor;
	Model.Reach = Knots;
	Model.Weather = [&Forecast](double Seconds) { return Forecast(Seconds); };
	const double Duration = Model.Predict(*this,Here,Marks.Num()).Seconds;
	return Duration < 0. ? -1. : Duration/3600.;
}

FVoyageForecast::FDeparture FVoyageForecast::BestDeparture(const FVoyage& Plan,FVector2D Here,
	const FChartData& Chart,TFunctionRef<double(FVector2D)> Depth,double Draft,double ReefEast) const
{
	if (!Plan.Marks.IsValidIndex(Plan.Next)) return {};
	TArray<FDeparture> Options;
	const double D = Depth(Here);
	if (!(D>0.)) return {};
	const double Required = Draft+.6+VoyageRouting::FWater::CoralHeight(Here,D,ReefEast);
	// All later departures share the same wait. Stop at the first low-water
	// gap, even when the tide would float the boat again by departure.
	int NextSample = 0;
	for (int H=0; H<=24; ++H)
	{
		double At = H*3600.;
		if (Tide)
		{
			while (NextSample<=At && D+Tide(Here,NextSample)>=Required) NextSample+=300;
			if (NextSample<=At) break;
		}
		auto P = Here;
		for (int I=Plan.Next; I<Plan.Marks.Num(); ++I)
		{
			const auto To = Plan.Marks[I].Value;
			const auto Run = Leg(P,To,At);
			if (Run.Seconds<0. || (I==Plan.Next && Run.bWaiting)) { At=-1.; break; }
			At = Run.Seconds;
			P = To;
		}
		if (At>=0.) Options.Add({H,At});
	}
	// Compare actual arrivals including the wait. Only pay for terrain checks
	// until we have found the earliest feasible candidate.
	Options.StableSort([](const FDeparture& A,const FDeparture& B) { return A.ArrivalSeconds<B.ArrivalSeconds; });
	for (const auto& Option : Options)
		if (FirstBlockedLeg(Plan,Here,Chart,Depth,Draft,ReefEast,Option.WaitHours*3600.)==INDEX_NONE)
			return Option;
	return {};
}

// Split open-water legs at the intersection of opposite laylines. Test both
// orders and keep the original checked route if the new timing dries a later leg.
bool FVoyageForecast::SailTurns(FVoyage& Plan,FVector2D From,const FChartData& Chart,
	TFunctionRef<double(FVector2D)> Depth,double Draft,double ReefEast,double StartSeconds) const
{
	if (Plan.Groups.IsEmpty() || StartSeconds<0. || Plan.Marks.Num()>=64) return false;
	const int First = Plan.Groups.Last();
	VoyageRouting::FWater Water(Chart,Depth,Draft,ReefEast);
	FVoyage::FRoute Legs;
	double At = StartSeconds;
	for (int I=First; I<Plan.Marks.Num(); ++I)
	{
		const auto To = Plan.Marks[I].Value;
		const auto D = To-From;
		const auto Straight = Leg(From,To,At);
		if (Straight.Seconds<0.) return false;
		const auto W = Weather(At);
		const auto Geo = SailingNav::PassageLeg(Anchor,From,To);
		const double Twa = FMath::Abs(FMath::FindDeltaAngleDegrees(W.FromDeg,Geo.TrueDeg));
		double Beat=45., Run=155.;
		double Nearest=1.e9;
		for (const auto& Row : Polar)
		{
			const double Diff = FMath::Abs(Row.Wind-W.WindKnots);
			if (Diff>=Nearest || Row.Speeds.IsEmpty()) continue;
			Nearest=Diff;
			Beat=FMath::Clamp(Row.Speeds[0].X+4.,43.,72.);
			Run=FMath::Clamp(Row.Speeds.Last().X,135.,160.);
		}
		const bool Upwind = Twa<Beat-4.;
		double Finish=-1.;
		FVector2D Bend = From;
		if (W.WindKnots>=3. && D.Size()>900. && (Upwind || Twa>Run+5.) && First+Legs.Num()+Plan.Marks.Num()-I<64)
		{
			const double GridWind = W.FromDeg + SailingNav::BearingDeg(From,To)-Geo.TrueDeg;
			const double Axis = FMath::DegreesToRadians(GridWind+(Upwind ? 0. : 180.));
			const FVector2D U(FMath::Cos(Axis),FMath::Sin(Axis)), V(-U.Y,U.X);
			const double Slope = FMath::Tan(FMath::DegreesToRadians(Upwind ? Beat : 180.-Run));
			for (double Side : {-1.,1.})
			{
				const auto P = From + (U+V*Side*Slope)*(.5*((D|U)+Side*(D|V)/Slope));
				if ((P-From).Size()<180. || (P-To).Size()<180.) continue;
				const auto One = Leg(From,P,At);
				if (One.Seconds<0. || One.bWaiting) continue;
				const auto Two = Leg(P,To,One.Seconds);
				if (Two.Seconds<0. || Two.bWaiting || (Finish>=0. && Two.Seconds>=Finish)) continue;
				const double SecondAngle = FMath::Abs(FMath::FindDeltaAngleDegrees(Weather(One.Seconds).FromDeg,
					SailingNav::PassageLeg(Anchor,P,To).TrueDeg+Two.Correction));
				if (SecondAngle<Beat-6. || SecondAngle>Run+10.) continue;
				// Only rank feasible orders. A faster tack may cross a charted
				// obstruction while the opposite tack clears it at the same tide.
				double Arrival = At;
				if (Water.ClearLeg(*this,From,P,Arrival) && Water.ClearLeg(*this,P,To,Arrival))
				{
					Bend = P;
					Finish = Arrival;
				}
			}
		}
		if (Finish>=0.)
		{
			Legs.Emplace(Upwind ? TEXT("Tack") : TEXT("Gybe"),Bend);
			At = Finish;
		}
		else if (!Water.ClearLeg(*this,From,To,At)) return false;
		Legs.Add(Plan.Marks[I]);
		From = To;
	}
	if (First+Legs.Num()==Plan.Marks.Num()) return false;
	Plan.Marks.SetNum(First);
	Plan.Marks.Append(MoveTemp(Legs));
	return true;
}

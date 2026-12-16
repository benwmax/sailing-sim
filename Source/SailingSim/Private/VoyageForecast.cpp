#include "VoyageForecast.h"
#include "Navigation.h"
#include "PolarReference.h"
#include <algorithm>

void FVoyageForecast::Configure(Sailing::EBoatType Type, const FVoyage& Plan)
{
	Polar.Reset();
	Scale = 1.;
	// Prefer plain sails where both speeds exist. Some boats only have
	// reaching and running points under their asymmetric or spinnaker.
	const auto& Table = Sailing::FleetReferencePolar(Type);
	for (const auto& P : Table)
	{
		if (P.TrueWindKnots <= 0.) continue;
		if (P.bSpinnaker && std::any_of(Table.begin(),Table.end(),[&](const auto& Q)
		{
			return !Q.bSpinnaker && Q.TrueWindKnots == P.TrueWindKnots && Q.TrueWindAngleDeg == P.TrueWindAngleDeg;
		})) continue;
		auto* Row = Polar.FindByPredicate([&](const FRow& R) { return R.Wind == P.TrueWindKnots; });
		if (!Row) Row = &Polar.Add_GetRef({P.TrueWindKnots,{}});
		Row->Speeds.Emplace(P.TrueWindAngleDeg,P.BoatSpeedKnots);
	}
	Polar.Sort([](const FRow& A,const FRow& B) { return A.Wind < B.Wind; });
	for (auto& Row : Polar)
		Row.Speeds.Sort([](const FVector2D& A,const FVector2D& B) { return A.X < B.X; });
	Reach = 5.;
	Reach = Speed(12.,90.);
	if (!Plan.bBoatSpeed && Reach > 0.) Scale = Plan.Knots / Reach;
}

double FVoyageForecast::Speed(double Wind, double Angle) const
{
	if (Wind <= 0.) return 0.;
	if (Polar.IsEmpty())
	{
		const double Point = Angle < 90. ? .48+.52*Angle/90. : 1.-.22*(Angle-90.)/90.;
		return Scale*Reach*Point*FMath::Min(1.,Wind/12.);
	}
	// Inside the beating or gybing angle use the component made good on
	// alternating tacks. Interpolate between measured angles elsewhere.
	auto RowSpeed = [Angle](const FRow& Row)
	{
		const auto& S = Row.Speeds;
		if (Angle < S[0].X || Angle > S.Last().X)
		{
			const double Sign = Angle < S[0].X ? 1. : -1.;
			double Best = 0.;
			for (const auto& P : S)
				Best = FMath::Max(Best,Sign*P.Y*FMath::Cos(FMath::DegreesToRadians(P.X)));
			return Best/FMath::Max(.01,FMath::Abs(FMath::Cos(FMath::DegreesToRadians(Angle))));
		}
		for (int I=1; I<S.Num(); ++I)
			if (Angle <= S[I].X)
				return FMath::Lerp(S[I-1].Y,S[I].Y,(Angle-S[I-1].X)/FMath::Max(.001,S[I].X-S[I-1].X));
		return S.Last().Y;
	};
	double Previous = 0., Low = 0.;
	for (const auto& Row : Polar)
	{
		const double Value = RowSpeed(Row);
		if (Wind <= Row.Wind) return Scale*FMath::Lerp(Previous,Value,(Wind-Low)/(Row.Wind-Low));
		Previous = Value;
		Low = Row.Wind;
	}
	return Scale*Previous;
}

FVoyageForecast::FProgress FVoyageForecast::Leg(FVector2D A,FVector2D B,double Start,TArray<FStep>* Steps) const
{
	constexpr double Horizon = 7.*86400.;
	FProgress Result;
	Result.Seconds = Start;
	if (Steps) { Steps->Reset(); Steps->Add({0.,Start}); }
	if (Start < 0.) return Result;
	const auto Geo = SailingNav::PassageLeg(Anchor,A,B);
	const auto Along = (B-A).GetSafeNormal();
	const double Grid = SailingNav::BearingDeg(A,B);
	double Done = 0.;
	while (Geo.Metres-Done > .001)
	{
		if (Result.Seconds >= Horizon) { Result.Seconds = -1.; break; }
		const auto W = Weather(Result.Seconds);
		const double Sea = FMath::Clamp(1.-.025*FMath::Max(0.,W.WindKnots-20.)-.2*W.Rain,.3,1.);
		const auto P = FMath::Lerp(A,B,Done/Geo.Metres);
		const auto Flow = Current ? Current(P,Result.Seconds) : FVector2D::ZeroVector;
		const double Cross = Flow.Y*Along.X-Flow.X*Along.Y;
		// Steering into the flow changes the point of sail. Solve again at
		// the corrected angle before computing progress over the ground.
		double Offset = 0., Ground = 0.;
		for (int I=0; I<6; ++I)
		{
			const double Angle = FMath::Abs(FMath::FindDeltaAngleDegrees(Geo.TrueDeg+Offset,W.FromDeg));
			const double Through = Speed(W.WindKnots,Angle)*Sailing::kKnot*Sea;
			double Course;
			if (!SailingNav::CourseThroughWater(Grid,Through,Flow,Course)) { Ground = 0.; break; }
			Ground = FMath::Sqrt(FMath::Max(0.,Through*Through-Cross*Cross)) + (Flow | Along);
			const double Correction = FMath::FindDeltaAngleDegrees(Grid,Course);
			if (FMath::Abs(Offset-Correction)<.05) { Offset = Correction; break; }
			Offset = .5*(Offset+Correction);
		}
		if (Result.Seconds == Start) { Result.Correction = Offset; Result.bWaiting = Ground <= 0.; }
		// At most ten minutes or one nautical mile between current samples.
		double Dt = FMath::Min(600.,Horizon-Result.Seconds);
		if (Ground > 0.) Dt = FMath::Min(Dt,FMath::Min(Geo.Metres-Done,1852.)/Ground);
		Done += Ground*Dt;
		Result.Seconds += Dt;
		if (Steps) Steps->Add({Done/Geo.Metres,Result.Seconds});
	}
	return Result;
}

FVoyageForecast::FProgress FVoyageForecast::Predict(const FVoyage& Plan,FVector2D Here,int32 End) const
{
	FProgress Out;
	for (int I=Plan.Next; I<End; ++I)
	{
		const auto To = Plan.Marks[I].Value;
		const auto Progress = Leg(Here,To,Out.Seconds);
		if (I == Plan.Next) Out = Progress;
		Out.Seconds = Progress.Seconds;
		if (Out.Seconds < 0.) break;
		Here = To;
	}
	return Out;
}

#pragma once

#include "ClubGrounds.h"
#include "MarinaActor.h"

// A station is a small group of props along one edge of a dock. All distances
// are metres along the local deck. Live sailors and baked gear share this plan.
namespace DockLife
{
	using namespace ClubGrounds;
	using ClubGrounds::FFrame;
	enum class EJob { Cart, Loading, Rigging, Service, Watch };
	struct FStation
	{
		FVector Centre;
		double Heading;
		EJob Job;
		uint32 Seed;
		bool bRail;
	};

	inline void Visit(const FMarina& M,TFunctionRef<bool(const FString&)> Generated,TFunctionRef<void(const FStation&)> Add)
	{
		if (!M.bDockLife) return;
		auto Place=[&](const FMarinaLine& L,FVector2D A,FVector2D Axis,double T,double Side,
			bool bRail,double Z,EJob Job,int32 Index)
		{
			const double Inset=bRail ? 0.48 : 0.375;
			const FVector2D Q=A+Axis*T+FVector2D(-Axis.Y,Axis.X)*(Side*(L.Width*0.5-Inset));
			const double Yaw=FMath::RadiansToDegrees(FMath::Atan2(Axis.Y,Axis.X));
			Add({FVector(Q,Z),Yaw+(Side<0 ? 180.:0.),Job,FCrc::StrCrc32(*L.Id)+uint32(Index),bRail});
		};
		for (int32 I=0; I<M.Rows.Num(); ++I)
		{
			const FMarinaRow& R=M.Rows[I];
			if (R.Points.Num()<2 || R.Width<1.76 || R.SlipWidth<3.4 || !Generated(R.Id)) continue;
			const FVector2D D=R.Points.Last()-R.Points[0];
			const double Length=D.Size();
			const auto Unit=D.GetSafeNormal();
			// Midway between fingers, well away from the paired cleats and utility posts.
			for (int32 K=0; K<4; ++K)
			{
				const int32 Slot=K*6;
				const double T=R.StartOffset+(Slot+0.5)*R.SlipWidth;
				if (T<4. || T>Length-3.) continue;
				if (M.Slips.IsValidIndex(M.HomeSlip) && M.Slips[M.HomeSlip].Row==I &&
					FMath::Abs(M.Slips[M.HomeSlip].Index-Slot)<=1) continue;
				const EJob Jobs[]={EJob::Cart,EJob::Loading,EJob::Rigging,EJob::Service};
				double Side=(I+K)%2 ? -1.:1.;
				const int32 Pile=FMath::RoundToInt((T-1.)/9.);
				if (FMath::Abs(1.+9.*Pile-T)<1.15) Side=Pile%2 ? -1.:1.;
				else if (K==1) Side=I%2 ? -1.:1.;
				Place(R,R.Points[0],Unit,T,Side,false,AMarinaActor::FloatingDeckHeight,Jobs[K],K);
			}
		}
		auto Fixed=[&](const FMarinaLine& L,bool bWalk)
		{
			if (L.Width<1.95 || !Generated(L.Id)) return;
			for (int32 I=1; I<L.Points.Num(); ++I)
			{
				const FVector2D A=L.Points[I-1], D=L.Points[I]-A;
				const auto Unit=D.GetSafeNormal();
				for (int32 K=0; K<3; ++K)
				{
					const double T=14.+32.*K;
					if (T>D.Size()-3.) break;
					// Leave the full width clear at gangway landings, on either side.
					if (M.Rows.ContainsByPredicate([&](const FMarinaRow& R)
					{
						if (R.Points.IsEmpty()) return false;
						const FVector2D Landing=FMath::ClosestPointOnSegment2D(R.Points[0],A,A+D);
						return (R.Points[0]-Landing).Size()<14. && (A+Unit*T-Landing).Size()<3.2;
					})) continue;
					const EJob Jobs[]={EJob::Cart,EJob::Service,EJob::Watch};
					Place(L,A,Unit,T,bWalk ? 1.:-1.,true,L.Height,Jobs[K],I*3+K);
				}
			}
		};
		for (const auto& L:M.Walkways) Fixed(L,true);
		for (const auto& L:M.Piers) Fixed(L,false);
	}

	const FColor Teal(39,108,112,Paint), Sail(217,211,188,Paint), Orange(220,86,28,Paint);

	// A round section along a line, with a stable reference axis for joins.
	inline void Tube(const FFrame& F,FColor C,FVector A,FVector B,double R,int32 N=6)
	{
		const FVector D=(B-A).GetSafeNormal();
		const FVector U=(FMath::Abs(D.Z)>0.95 ? FVector::RightVector : FVector::UpVector)^D;
		const FVector X=U.GetSafeNormal()*R, Y=D^X;
		auto Point=[&](int32 I){return X*FMath::Cos(2.*UE_DOUBLE_PI*I/N)+Y*FMath::Sin(2.*UE_DOUBLE_PI*I/N);};
		for (int32 I=0; I<N; ++I)
		{
			const auto P=Point(I),Q=Point(I+1);
			F.Face(C,A+P,B+P,B+Q,A+Q);
		}
	}
	inline void Coil(const FFrame& F,double X,double Y,double Z,FColor C)
	{
		auto At=[&](int32 I)
		{
			const double T=I*UE_DOUBLE_PI/10., R=0.075+I*0.0011;
			return F.P(X+1.16*R*FMath::Cos(T),Y+R*FMath::Sin(T),Z+0.012+0.002*FMath::Sin(T*3.));
		};
		for (int32 I=0; I<80; ++I) Tube(F,C,At(I),At(I+1),0.0115,5);
		Tube(F,C,At(80),F.P(X+0.25,Y+0.15,Z+0.012),0.011);
	}
	inline void Duffel(const FFrame& F,FColor Colour,double X,double Y,double Z,double Length)
	{
		// Soft barrel with gathered ends, contrasting webbing and carry loops.
		double Rings[]={-0.5,-0.455,-0.32,-0.265,0.265,0.32,0.455,0.5};
		auto At=[&](int32 I,int32 J)
		{
			const double A=J*UE_DOUBLE_PI/6.;
			const double R=(I==0 || I==7) ? 0.108:0.145;
			return F.P(X+Length*Rings[I],Y+R*1.14*FMath::Cos(A),Z+0.14+R*FMath::Sin(A));
		};
		for (int32 J=0; J<12; ++J)
		{
			for (int32 I=0; I<7; ++I)
				F.Face(I==2 || I==4 ? Rubber:Colour,At(I,J),At(I+1,J),At(I+1,J+1),At(I,J+1));
			const FVector A=F.P(X-Length*0.5,Y,Z+0.14), B=F.P(X+Length*0.5,Y,Z+0.14);
			F.Face(Colour,At(0,J),At(0,J+1),A,A);
			F.Face(Colour,At(7,J+1),At(7,J),B,B);
		}
		for (double S:{-1.,1.})
		{
			const FVector A=F.P(X-0.09,Y+S*0.04,Z+0.36), B=F.P(X+0.09,Y+S*0.04,Z+0.36);
			Tube(F,Rubber,F.P(X-0.29*Length,Y+S*0.08,Z+0.25),A,0.013);
			Tube(F,Rubber,A,B,0.013);
			Tube(F,Rubber,B,F.P(X+0.29*Length,Y+S*0.08,Z+0.25),0.013);
		}
	}
	inline void Cooler(const FFrame& F,double X,double Z,FColor C)
	{
		F.Box(C,X,0,Z+0.165,0.57,0.35,0.33);
		F.Box(White,X,0,Z+0.365,0.594,0.376,0.074);
		for (double S:{-1.,1.})
		{
			F.Box(Rubber,X+0.288*S,0,Z+0.27,0.038,0.18,0.046);
			for (double T:{-1.,1.}) F.Box(Chrome,X+S*0.178,T*0.18,Z+0.32,0.043,0.026,0.084);
		}
	}

	inline void Cart(const FFrame& F,FColor C,bool bLoading)
	{
		// Four small pneumatic wheels, tubular handle, slatted basket.
		F.Box(Rubber,0,0,0.235,1.06,0.48,0.067);
		for (double S:{-1.,1.})
		{
			for (double T:{-1.,1.})
			{
				const double X=S*0.375;
				auto Rim=[&](int32 I,double R,double Y)
				{
					const double A=I*UE_DOUBLE_PI/6.;
					return F.P(X+R*FMath::Cos(A),T*Y,0.13+T*R*FMath::Sin(A));
				};
				for (int32 I=0; I<12; ++I)
				{
					auto Band=[&](double R,double Y,double R1,double Y1,FColor Colour)
					{
						F.Face(Colour,Rim(I,R,Y),Rim(I+1,R,Y),Rim(I+1,R1,Y1),Rim(I,R1,Y1));
					};
					Band(0.13,0.185,0.13,0.269,Rubber);
					Band(0.13,0.269,0.073,0.275,Rubber);
					Band(0.073,0.275,0.,0.282,Chrome);
					Band(0.,0.185,0.13,0.185,Rubber);
				}
				F.Box(Chrome,S*0.51,T*0.235,0.414,0.041,0.041,0.35);
			}
			for (double Z:{0.314,0.416,0.518})
			{
				F.Box(C,0,S*0.235,Z,1.01,0.031,0.073);
				F.Box(C,S*0.51,0,Z,0.031,0.46,0.073);
			}
			F.Box(Chrome,0,S*0.235,0.59,1.065,0.043,0.032);
			Tube(F,Chrome,F.P(-0.51,S*0.208,0.35),F.P(-0.68,S*0.208,0.985),0.021);
		}
		Tube(F,Rubber,F.P(-0.68,-0.23,0.985),F.P(-0.68,0.23,0.985),0.031,10);
		Cooler(F,0.145,0.274,bLoading ? Teal:Navy);
		Duffel(F,bLoading ? Orange:Sail,0.015,0,0.68,0.84);
		F.Box(Sail,-0.332,0,0.455,0.268,0.33,0.37);
	}

	// A striped towel over the top rail. Keep both faces for water and deck views.
	inline void Towel(const FFrame& F,FColor Stripe)
	{
		const FVector2D Profile[]={{0.339,0.61},{0.363,0.98},{0.376,1.046},{0.40,1.062},
			{0.46,1.062},{0.49,1.046},{0.501,0.99},{0.516,0.49},{0.52,0.443},{0.524,0.385}};
		auto P=[&](int32 I,int32 J)
		{
			const double Ripple=FMath::Sin(J*1.8+0.5);
			const double Drop=1.065-Profile[I].Y;
			return F.P(0.35+J*0.057,Profile[I].X+0.042*Drop*Ripple,Profile[I].Y+0.018*Drop*Ripple);
		};
		for (int32 I=0; I<UE_ARRAY_COUNT(Profile)-1; ++I) for (int32 J=0; J<10; ++J)
		{
			const auto C=I==7 || J==1 || J==8 ? White:Stripe;
			F.Face(C,P(I,J),P(I+1,J),P(I+1,J+1),P(I,J+1));
			F.Face(C,P(I,J+1),P(I+1,J+1),P(I+1,J),P(I,J));
		}
	}

	inline void Dress(const FStation& S,FKitGeometry& G)
	{
		FFrame F{G[EKitLook::HouseWall],S.Centre,S.Heading};
		F.W.Tag={0.,0.};
		const FColor Colour=(S.Seed%2) ? Teal:Navy;
		if (S.bRail && S.Job!=EJob::Service) Towel(F,S.Job==EJob::Watch ? Orange:Colour);
		switch (S.Job)
		{
		case EJob::Loading:
		case EJob::Cart:
			Cart(F,S.Seed%2 ? Red:Teal,S.Job==EJob::Loading);
			break;
		case EJob::Rigging:
			// A spare folded boat cover, sail bag, and dock line ready to run.
			for (int32 K=0; K<4; ++K)
				F.Box(K%2 ? Colour:Pine,-0.22+0.012*K,0,0.031+0.058*K,0.93,0.42,0.059);
			for (double X:{-0.46,0.062}) F.Box(Canvas,X,0,0.126,0.043,0.43,0.246);
			Duffel(F,Orange,-0.185,0,0.25,0.89);
			Coil(F,0.51,0,0,Sail);
			break;
		case EJob::Service:
			// Rolling service chest, tool tray, driver and two bottles.
			F.Box(Rubber,0,0,0.076,0.82,0.415,0.15);
			F.Box(Red,0,0,0.4,0.83,0.42,0.6);
			for (double D:{-1.,1.}) for (double Z:{0.23,0.42,0.59})
			{
				F.Box(Rubber,0,D*0.212,Z,0.77,0.017,0.018);
				F.Box(Chrome,0,D*0.226,Z-0.047,0.29,0.04,0.023);
			}
			F.Box(Chrome,0,0,0.726,0.9,0.47,0.055);
			for (double D:{-1.,1.})
			{
				Tube(F,Chrome,F.P(-0.4,0.17*D,0.75),F.P(-0.47,0.17*D,1.012),0.016);
				F.Box(Rubber,D*0.423,0,0.52,0.025,0.29,0.073);
				F.Box(Chrome,D*0.44,0,0.52,0.022,0.23,0.027);
			}
			Tube(F,Rubber,F.P(-0.47,-0.18,1.012),F.P(-0.47,0.18,1.012),0.023);
			for (double Y:{-0.105,0.1})
			{
				F.Box(Y<0 ? Gold:White,0.31,Y,0.844,0.106,0.088,0.18);
				F.Box(Rubber,0.31,Y,0.949,0.06,0.06,0.034);
			}
			Tube(F,Orange,F.P(-0.26,-0.08,0.778),F.P(-0.14,0,0.778),0.024);
			Tube(F,Chrome,F.P(-0.14,0,0.778),F.P(-0.02,0.08,0.778),0.007);
			Coil(F,0.706,0,0,Gold);
			break;
		case EJob::Watch:
			Cooler(F,0.22,0,Colour);
			Coil(F,0.19,0,0.405,Sail);
			Duffel(F,Red,-0.47,0,0,0.676);
			break;
		}
	}
}

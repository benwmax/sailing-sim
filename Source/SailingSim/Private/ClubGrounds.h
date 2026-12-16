#pragma once
#include "ClubDetails.h"

// Furnishings in metres, relative to the standard clubhouse and its parking row.
// Baked with the marina so the props share its tile culling and material sections.
namespace ClubGrounds
{
	using namespace ClubDetails;
	const FColor Rubber(27,31,33,Paint), Chrome(169,175,172,Paint), Red(188,46,34,Paint),
		Gold(238,157,47,Paint), Glass(38,61,72,Paint), White(242,242,228,Paint);

	struct FFrame
	{
		FKitSection& W;
		FVector Origin;
		double Yaw;
		FVector P(double X,double Y,double Z) const
		{
			return Origin+FVector(FVector2D(X,Y).GetRotated(Yaw),Z);
		}
		void Box(FColor C,double X,double Y,double Z,double L,double D,double H) const
		{
			W.Paint=C;
			W.Box(P(X,Y,Z),FVector(L,D,H)*0.5,Yaw,true);
		}
		void Face(FColor C,FVector A,FVector B,FVector E,FVector D) const
		{
			W.Paint=C;
			W.Quad(A,B,E,D,{0,0},{0,1},{1,1},{1,0});
		}
		// Rings of a wheel or fender, axis along local Y.
		void Wheel(double X,double Y,double Z,double S,double R) const
		{
			auto Rim=[&](int32 I,double Radius,double Out)
			{
				double T=I*UE_DOUBLE_PI/8.;
				return P(X+Radius*FMath::Cos(T),Y+S*Out,Z+S*Radius*FMath::Sin(T));
			};
			for (int32 I=0; I<16; ++I)
			{
				auto Band=[&](FColor C,double R0,double D0,double R1,double D1)
				{
					Face(C,Rim(I,R0,D0),Rim(I+1,R0,D0),Rim(I+1,R1,D1),Rim(I,R1,D1));
				};
				Band(Rubber,R,-0.12,R,0.085);
				Band(Rubber,R,0.085,R*0.92,0.115);
				Band(Rubber,R*0.92,0.115,R*0.65,0.115);
				Band(Chrome,R*0.65,0.115,R*0.54,0.119);
				Band(I%2 ? Chrome : Rubber,R*0.54,0.119,R*0.19,0.125);
				Band(Chrome,R*0.19,0.125,0.,0.132);
			}
		}
	};

	inline void ParkedCar(const FFrame& F,FColor Colour,bool bWagon)
	{
		// Chamfered side panels, tapered hood and trunk, raked windscreen.
		struct FStation { double X, Width, Belt, Top, Roof; };
		const FStation Body[] = {
			{-2.28,0.73,0.79,0.82,0.67},{-2.11,0.89,0.92,bWagon?1.22:0.94,0.78},
			{-1.88,0.94,0.99,bWagon?1.56:1.01,0.76},{-1.49,0.95,1.02,bWagon?1.64:1.04,0.74},
			{-0.94,0.95,1.01,bWagon?1.66:1.42,0.72},{-0.27,0.95,0.98,bWagon?1.67:1.49,0.72},
			{-0.16,0.95,0.98,bWagon?1.67:1.49,0.72},{0.43,0.94,0.95,bWagon?1.61:1.44,0.71},
			{1.14,0.94,0.91,0.93,0.84},{1.89,0.91,0.81,0.84,0.81},{2.22,0.78,0.68,0.71,0.72}};
		constexpr int32 Last=UE_ARRAY_COUNT(Body)-1;
		auto Point=[&](int32 I,int32 J)
		{
			const auto& V=Body[I];
			const double S=J<5 ? -1.:1.;
			switch (J<5 ? J : 9-J)
			{
				case 0:return F.P(V.X,S*(V.Width-0.08),0.29);
				case 1:return F.P(V.X,S*V.Width,0.41);
				case 2:return F.P(V.X,S*V.Width,V.Belt-0.09);
				case 3:return F.P(V.X,S*(V.Width-0.052),V.Belt);
				default:return F.P(V.X,S*V.Roof,V.Top);
			}
		};
		for (int32 I=0; I<Last; ++I)
		{
			for (int32 J=0; J<10; ++J)
			{
				const int32 K=(J+1)%10;
				const bool Window=(J==3 || J==5) && I>=(bWagon?2:3) && I<8 && I!=5;
				const bool Screen=J==4 && (I==7 || I==(bWagon?1:3));
				F.Face(Window || Screen ? Glass : (J==9 ? Rubber : Colour),
					Point(I,J),Point(I,K),Point(I+1,K),Point(I+1,J));
			}
		}
		for (int32 J=0; J<4; ++J)
		{
			F.Face(Colour,Point(0,J),Point(0,9-J),Point(0,8-J),Point(0,J+1));
			F.Face(Colour,Point(Last,J),Point(Last,J+1),Point(Last,8-J),Point(Last,9-J));
		}
		for (double S : {-1.,1.})
		{
			for (double X : {-1.44,1.39}) F.Wheel(X,0.87*S,0.33,S,0.337);
			F.Box(Rubber,0,S*0.94,0.34,2.18,0.052,0.08);
			F.Box(Colour,0.89,S*0.97,1.01,0.18,0.24,0.112);
			for (double X : {-1.02,0.02}) F.Box(Chrome,X,S*0.953,0.814,0.16,0.03,0.034);
			F.Box(Red,-2.282,S*0.54,0.694,0.054,0.36,0.146);
			F.Box(White,2.216,S*0.55,0.61,0.056,0.39,0.113);
			F.Box(Rubber,S*2.24-0.03,0,0.38,0.105,1.47,0.088);
			if (bWagon) F.Box(Rubber,-0.61,0.62*S,1.67,1.98,0.048,0.07);
		}
		F.Box(Rubber,2.227,0,0.55,0.04,0.71,0.19);
		F.Box(White,-2.295,0,0.59,0.025,0.37,0.15);
	}

	inline void Rack(const FFrame& F)
	{
		// Three sea kayaks, resting on padded crossbars. The gunwale
		// rises towards the ends, with a contrasting rub rail and cockpit.
		const FColor Hulls[]={Gold,Red,FColor(42,143,155,Paint)};
		for (double X : {-1.22,1.22})
		{
			F.Box(Pine,X,-0.48,0.89,0.105,0.105,2.12);
			F.Box(Pine,X,0,0.08,0.15,1.35,0.13);
		}
		for (int32 I=0; I<3; ++I)
		{
			const double Z=0.51+0.59*I;
			for (double X : {-1.22,1.22})
			{
				F.Box(Chrome,X,0,Z-0.205,0.085,1.04,0.07);
				F.Box(Rubber,X,0,Z-0.157,0.11,0.66,0.04);
			}
			auto Hull=[&](int32 K,int32 J)
			{
				const double T=K/10.-1., U=T*T, W=0.374*(1.-0.98*U);
				const double S=J<4 ? -1.:1.;
				const double H=Z+0.15*U*U;
				const double X=T*(2.22-0.12*I);
				switch (J<4 ? J : 7-J)
				{
					case 0:return F.P(X,S*W*0.18,H-0.19*(1.-U));
					case 1:return F.P(X,S*W*0.76,H-0.11*(1.-U));
					case 2:return F.P(X,S*W,H);
					default:return F.P(X,S*W*0.98,H+0.027);
				}
			};
			for (int32 K=0; K<20; ++K)
			{
				for (int32 J=0; J<8; ++J)
				{
					const int32 L=(J+1)%8;
					const FColor Colour=(J==2 || J==4) ? Rubber : J==3 ? Hulls[I] : Canvas;
					F.Face(Colour,Hull(K,J),Hull(K,L),Hull(K+1,L),Hull(K+1,J));
				}
			}
			for (int32 K=0; K<20; ++K)
			{
				auto Rim=[&](int32 J,double Scale)
				{
					const double T=J*UE_DOUBLE_PI/10.;
					return F.P(-0.14+0.51*Scale*FMath::Cos(T),0.234*Scale*FMath::Sin(T),Z+0.046+0.025*Scale);
				};
				F.Face(Rubber,Rim(K,1.),Rim(K+1,1.),Rim(K+1,0.),Rim(K,0.));
				F.Face(Chrome,Rim(K,1.05),Rim(K+1,1.05),Rim(K+1,0.92),Rim(K,0.92));
			}
		}
	}

	inline void DockSign(const FFrame& F)
	{
		for (double X : {-0.67,0.67})
		{
			F.Box(Pine,X,0,0.64,0.104,0.104,1.68);
			F.Box(Canvas,X,0,1.49,0.14,0.14,0.055);
		}
		F.Box(Canvas,0,0.083,1.14,1.86,0.08,0.51);
		F.Box(Navy,0,0.134,1.14,1.796,0.032,0.451);
		// Left arrow and DOCKS, legible from the approach without a font asset.
		const int32 Rows[][7]={
			{4,8,16,31,16,8,4},{30,17,17,17,17,17,30},{14,17,17,17,17,17,14},
			{15,16,16,16,16,16,15},{17,18,20,24,20,18,17},{15,16,16,14,1,1,30}};
		for (int32 I=0; I<6; ++I) for (int32 J=0; J<7; ++J)
		{
			for (int32 K=0; K<5; ++K)
			{
				if (!(Rows[I][J] & (16>>K))) continue;
				const int32 Start=K;
				while (K<4 && (Rows[I][J] & (8>>K))) ++K;
				const double X=-0.775+I*0.273+(Start+K)*0.02;
				const double Z=1.26-J*0.04, D=(K-Start+1)*0.02;
				F.Face(I ? White : Gold,F.P(X-D,0.155,Z-0.02),F.P(X+D,0.155,Z-0.02),
					F.P(X+D,0.155,Z+0.02),F.P(X-D,0.155,Z+0.02));
			}
		}
	}

	// Shared positioning for the baked planter and its scanned groundcover.
	inline void Borders(const FMarinaBuilding& B,TFunctionRef<void(FVector2D,FVector2D)> Add)
	{
		const double X=B.Size.X/2., Y=B.Size.Y/2.;
		Add(Site(B,X+9.35,-11.8),Site(B,X+9.35,-1.3));
		Add(Site(B,-4.9,Y+7.6),Site(B,-1.3,Y+7.6));
		Add(Site(B,X+8.5,8.1),Site(B,X+8.5,13.8));
	}

	inline void Furnish(const FMarinaBuilding& B,FKitGeometry& G,TFunctionRef<float(const FVector2D&)> Height,
		double StallX,double FirstY,double StallWidth)
	{
		auto& W=G[EKitLook::HouseWall];
		W.Tag={0.,0.};
		auto Frame=[&](double X,double Y,double Heading,double Lift)
		{
			const auto Q=Site(B,X,Y);
			return FFrame{W,FVector(Q,Height(Q)+Lift),B.HeadingDeg+Heading};
		};
		const double HX=B.Size.X*0.5, HY=B.Size.Y*0.5;
		const FColor Colours[]={White,Navy,Red,Chrome,Pine};
		const int32 Spaces[]={0,2,3,5,7};
		for (int32 I=0; I<5; ++I)
		{
			const double Y=FirstY+(Spaces[I]+0.5)*StallWidth;
			ParkedCar(Frame(StallX,Y,(I%3==1 ? 180.:0.)+0.7*(I-2),0.077),Colours[I],I%2==0);
		}
		Rack(Frame(HX+6.45,10.65,90.,0.));
		DockSign(Frame(-3.8,HY+7.1,0.,0.));
		Borders(B,[&](FVector2D A,FVector2D D)
		{
			const int32 Count=FMath::CeilToInt((D-A).Size()/1.2);
			for (int32 I=0; I<Count; ++I)
			{
				const auto U=FMath::Lerp(A,D,double(I)/Count), V=FMath::Lerp(A,D,double(I+1)/Count);
				const double Z=Height((U+V)*0.5);
				W.Paint=FColor(140,91,68,0);
				W.Span(U,V,0.88f,float(Z-0.24),float(Z+0.24));
				W.Paint=FColor(67,48,37,Paint);
				W.Span(U,V,0.74f,float(Z+0.24),float(Z+0.25));
			}
		});
	}
}

#pragma once
#include "Marina.h"
#include "WorldKit.h"
#include "LakeTerrain.h"

// Local metres. X follows the ridge, +Y faces the docks. The house kit
// carries finish codes in vertex alpha, shared by the bake and live mesh.
namespace ClubDetails
{
	constexpr uint8 Paint = 6, Water = 7, Pane = 8, Louvre = 9;
	const FColor Pine(34,76,75,Paint), Canvas(238,225,194,Paint), Navy(32,69,98,Paint);
	inline FVector2D Site(const FMarinaBuilding& B, double X, double Y)
	{
		return B.Center + FVector2D(X,Y).GetRotated(B.HeadingDeg);
	}

	inline void Beds(const FMarinaBuilding& B, TFunctionRef<void(FVector2D,FVector2D)> Bed)
	{
		const double X = B.Size.X/2., Y = B.Size.Y/2.;
		if (X < 12. || Y < 5.) return;
		for (double S : {-1.,1.})
		{
			Bed(Site(B,S*10.,Y+0.96), Site(B,S*(X-0.45),Y+0.96));
			for (double V : {-1.,1.})
				Bed(Site(B,S*(X+0.96),V*1.9),Site(B,S*(X+0.96),V*(Y-0.55)));
		}
		Bed(Site(B,-8.9,-Y-0.96), Site(B,X-0.5,-Y-0.96));
	}

	inline void Window(const FMarinaBuilding& B,FKitGeometry& G,double Floor,bool bLong,
		double Sign,double T,double Half,bool bShutters)
	{
		auto& W = G[EKitLook::HouseWall];
		const double Depth = (bLong ? B.Size.Y : B.Size.X)*0.5;
		auto Part = [&](FColor Finish,double X,double Offset,double Z,double Width,double D,double H)
		{
			const double Y = Sign*(Depth+Offset);
			W.Paint = Finish;
			W.Tag = FVector2D(B.Height,0.5+0.47*FMath::Sin(T*3.7+Sign));
			W.Box(FVector(bLong ? Site(B,X,Y) : Site(B,Y,X),Floor+Z),FVector(Width,D,H)*0.5,
				B.HeadingDeg+(bLong ? 0.f : 90.f),true);
		};
		Part(FColor(49,73,81,Pane),T,0.012,1.6,1.19,0.024,1.39);
		Part(Pine,T,0.084,2.445,1.54,0.19,0.065);
		if (!bShutters || FMath::Abs(T)+1.06>Half-0.12) return;
		for (double S : {-1.,1.})
		{
			const double X = T+0.857*S;
			Part(FColor(39,84,81,Louvre),X,0.041,1.605,0.34,0.087,1.42);
			for (double Side : {-1.,1.})
				Part(Pine,X+Side*0.154,0.094,1.605,0.038,0.036,1.42);
			for (double Z : {0.94,1.58,2.27}) Part(Pine,X,0.094,Z,0.34,0.036,0.065);
		}
	}

	inline void Parasol(FKitGeometry& G,FVector Base,double R,double Height)
	{
		G[EKitLook::Metal].Cylinder(Base,0.031f,Height,10);
		G[EKitLook::Steel].Cylinder(Base,0.28f,0.075f,16);
		auto& W = G[EKitLook::HouseWall];
		const FVector Peak = Base+FVector(0,0,Height);
		for (int32 I=0; I<12; ++I)
		{
			auto Rim = [&](int32 K)
			{
				const double A = UE_DOUBLE_PI*K/6.;
				return Base+FVector(R*FMath::Cos(A),R*FMath::Sin(A),Height-R*0.32);
			};
			const FVector A=Rim(I), D=Rim(I+1), Drop(0,0,0.105);
			W.Paint = I%2 ? Canvas : Navy;
			W.Tri(Peak,A,D,{0.5,1},{0,0},{1,0});
			W.Quad(Peak,A,D,D,{0.5,1},{0,0},{1,0},{1,0});
			W.Quad(A,A-Drop,D-Drop,D,{0,0},{0,0.1},{1,0.1},{1,0});
		}
	}

	inline void Pool(const FMarinaBuilding& B,FKitGeometry& G,double Ground)
	{
		const double X=B.Size.X/2., Y=B.Size.Y/2., Deck=Ground+0.17;
		auto P = [&](double U,double V,double Z){return FVector(Site(B,U,V),Deck+Z);};
		auto& W=G[EKitLook::HouseWall];
		W.Paint=FColor(37,153,164,Water);
		W.Box(P(0,0,-0.043),FVector(X,Y,0.055),B.HeadingDeg);
		for (double S : {-1.,1.})
		{
			G[EKitLook::Trim].Box(P(0,S*(Y+0.12),0.036),FVector(X+0.24,0.12,0.04),B.HeadingDeg);
			G[EKitLook::Trim].Box(P(S*(X+0.12),0,0.036),FVector(0.12,Y,0.04),B.HeadingDeg);
		}
		if (X<4.5 || Y<2.4) return;
		for (double S : {-1.,1.})
		{
			const double U = S*(X+1.13);
			Parasol(G,P(U,0,0),1.32,2.64);
			for (double Side : {-1.,1.})
			{
				const double V = Side*1.92;
				for (double A : {-0.27,0.27}) for (double D : {-0.64,0.64})
					G[EKitLook::Trim].Cylinder(P(U+A,V+D,0),0.032f,0.32f,8);
				W.Paint = Navy;
				W.Box(P(U,V,0.31),FVector(0.35,0.95,0.055),B.HeadingDeg);
				W.Paint = Canvas;
				W.Box(P(U,V+Side*0.66,0.41),FVector(0.33,0.235,0.061),B.HeadingDeg);
			}
		}
	}

	// Shared attachment curve for the baked line and its live signal pennants.
	inline FVector PennantLine(const FMarinaBuilding& B, double Ground, int32 Bay, double T)
	{
		const double Posts[] = {-8.85,-3.,3.,8.85};
		return FVector(Site(B,FMath::Lerp(Posts[Bay],Posts[Bay+1],T),B.Size.Y/2.+3.97),
			Ground+2.7-0.85*T*(1.-T));
	}

	inline void Finish(const FMarinaBuilding& B,FKitGeometry& G,double Ground,const Sailing::FLakeTerrain* Terrain)
	{
		const double HX=B.Size.X/2., HY=B.Size.Y/2., Floor=Ground+0.2, Top=B.Height;
		auto P = [&](double X,double Y,double Z){return FVector(Site(B,X,Y),Floor+Z);};
		auto& W=G[EKitLook::HouseWall];
		auto Box = [&](FColor Colour,double X,double Y,double Z,double DX,double DY,double DZ)
		{
			W.Paint=Colour;
			W.Tag=FVector2D(Top,0.2);
			W.Box(P(X,Y,Z),FVector(DX,DY,DZ)*0.5,B.HeadingDeg,true);
		};
		// Brick skirt, drip cap, boxed soffit and painted gutter.
		auto Skirt = [&](bool bLong,double S,double Start,double Stop)
		{
			if (Stop<=Start) return;
			const double T=(Start+Stop)*0.5, D=S*((bLong ? HY : HX)+0.045);
			Box(FColor(144,100,76,0),bLong ? T:D,bLong ? D:T,0.215,
				bLong ? Stop-Start:0.105,bLong ? 0.105:Stop-Start,0.43);
			Box(Canvas,bLong ? T:D,bLong ? D:T,0.455,
				bLong ? Stop-Start:0.17,bLong ? 0.17:Stop-Start,0.065);
		};
		Skirt(true,-1,-HX,-11.73);
		Skirt(true,-1,-10.27,HX);
		Skirt(true,1,-HX,-9.);
		Skirt(true,1,9.,HX);
		Skirt(false,1,-HY,-0.73);
		Skirt(false,1,0.73,HY);
		Skirt(false,-1,-HY,HY);
		// Carry the threshold over the foundation and step down to each walk.
		for (bool bPool : {true,false})
		{
			auto OnWalk = [&](double D){return bPool ? Site(B,-11.,-HY-D) : Site(B,HX+D,0.);};
			const auto Foot=OnWalk(1.52);
			const double Drop=Floor-(Terrain ? Terrain->HeightAt(Foot.X,Foot.Y) : Ground)-0.04;
			const int32 Steps=FMath::Clamp(FMath::CeilToInt(Drop/0.17),1,4);
			for (int32 I=0; I<Steps; ++I)
			{
				const double Run=I ? 0.32 : 0.92;
				const double D=I ? 0.92+(I-0.5)*Run : Run*0.5;
				const double Z=Floor+0.01-Drop*I/Steps;
				G[EKitLook::Concrete].Box(FVector(OnWalk(D),Z-0.45),
					FVector(bPool ? 0.86 : Run/2,bPool ? Run/2 : 0.86,0.45),B.HeadingDeg);
			}
		}
		for (double X : {-8.24,-5.76})
		{
			Box(Pine,X,HY+0.08,1.91,0.12,0.16,0.42);
			G[EKitLook::LampGlow].Box(P(X,HY+0.21,1.91),FVector(0.085,0.08,0.13),B.HeadingDeg);
			for (double Z : {1.76,2.06}) Box(Pine,X,HY+0.21,Z,0.23,0.22,0.05);
		}
		Box(Canvas,0,0,Top-0.17,2*HX+1.38,2*HY+1.38,0.11);
		Box(Pine,0,0,Top-0.064,2*HX+1.49,2*HY+1.49,0.13);
		const double Ridge = FMath::Max(0.5,HX-HY);
		Box(Pine,0,0,Top+B.Roof+0.016,2*Ridge+0.18,0.19,0.08);
		// Standing seams following the actual hip slope.
		for (double S : {-1.,1.})
		{
			for (double X=-HX+0.09; X<HX+0.45; X+=0.62)
			{
				const double Rise = FMath::Min(HY+0.7,HX+0.7-FMath::Abs(X));
				const FVector A=P(X,S*(HY+0.7),Top+0.014), D=P(X,S*(HY+0.7-Rise),Top+0.014+B.Roof*Rise/(HY+0.7));
				const FVector Across = FVector(Site(B,0.026,0)-B.Center,0.);
				W.Paint=Pine;
				W.Quad(A,D,D+Across,A+Across,{0,0},{0,Rise},{0.026,Rise},{0.026,0});
				W.Quad(A+Across,D+Across,D,A,{0,0},{0,Rise},{0.026,Rise},{0.026,0});
			}
		}
		// Slatted cornice and painted plinths on the porch columns.
		Box(Pine,0,HY+4.43,2.67,18.72,0.09,0.155);
		for (double X : {-8.85,-3.,3.,8.85})
		{
			Box(Canvas,X,HY+3.85,0.32,0.37,0.37,0.64);
			Box(Pine,X,HY+3.85,0.66,0.41,0.41,0.08);
			Box(Canvas,X,HY+3.85,2.38,0.42,0.42,0.17);
			Box(Pine,X,HY+3.85,2.27,0.36,0.36,0.06);
		}
		// Only the suspension line belongs in the baked tiles.
		for (int32 Bay=0; Bay<3; ++Bay)
		{
			for (int32 I=0; I<9; ++I)
			{
				const FVector A=PennantLine(B,Ground,Bay,I/9.), D=PennantLine(B,Ground,Bay,(I+1)/9.), Down(0,0,0.016);
				W.Paint=Canvas;
				W.Quad(A,D,D-Down,A-Down,{0,0},{1,0},{1,1},{0,1});
			}
		}
		for (double X : {-3.9,0.4,5.4})
		{
			const double Y=HY+1.94;
			G[EKitLook::Metal].Cylinder(P(X,Y,0),0.073f,0.72f,10);
			G[EKitLook::Decking].Cylinder(P(X,Y,0.72),0.55f,0.076f,24);
			for (int32 I=0; I<24; ++I)
			{
				const auto A=FVector2D(0.55,0).GetRotated(15.*I), D=FVector2D(0.55,0).GetRotated(15.*(I+1));
				G[EKitLook::Decking].Tri(P(X,Y,0.796),P(X+A.X,Y+A.Y,0.796),P(X+D.X,Y+D.Y,0.796),{0,0},A,D);
			}
			for (double S : {-1.,1.})
			{
				const double U=X+S*0.96;
				Box(Navy,U,Y,0.46,0.51,0.54,0.11);
				for (double A : {-0.2,0.2}) for (double D : {-0.22,0.22})
					Box(Canvas,U+A,Y+D,0.21,0.045,0.045,0.43);
				for (double Z : {0.62,0.76,0.9}) Box(Canvas,U+S*0.23,Y,Z,0.05,0.52,0.105);
				for (double D : {-0.24,0.24}) Box(Canvas,U+S*0.23,Y+D,0.7,0.045,0.045,0.52);
			}
		}
		Beds(B,[&](FVector2D A,FVector2D End)
		{
			const int32 Count=FMath::CeilToInt((End-A).Size()/0.95);
			for (int32 I=0; I<Count; ++I)
			{
				const auto U=FMath::Lerp(A,End,double(I)/Count), V=FMath::Lerp(A,End,double(I+1)/Count);
				const auto Mid=(U+V)*0.5;
				const double Z=Terrain ? Terrain->HeightAt(Mid.X,Mid.Y) : Ground;
				W.Paint=FColor(137,91,63,0);
				W.Span(U,V,1.1f,Z-0.16,Z+0.13);
				W.Paint=FColor(71,51,35,Paint);
				W.Span(U,V,0.88f,Z+0.13,Z+0.145);
			}
		});
	}
}

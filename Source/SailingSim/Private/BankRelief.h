#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"

// Local shore geometry in metres. Render each section with the same
// material as the adjacent terrain or trees.
namespace Sailing
{
struct FBankRelief
{
	TArray<FVector> V, N;
	TArray<FVector2D> UV;
	TArray<FColor> C;
	TArray<FProcMeshTangent> Tangents;
	TArray<int32> Indices;

	void SoilQuad(FVector A, FVector B, FVector D, FVector E, bool bClay)
	{
		const int32 I = V.Num();
		const FVector Normal = FVector::CrossProduct(E-A,B-A).GetSafeNormal();
		if (Normal.IsNearlyZero()) return;
		for (const FVector& P : {A,B,D,E})
		{
			V.Add(P*100.);
			N.Add(Normal);
			// M_Ground takes bank weight in alpha and mowing in U.
			C.Add(bClay ? FColor(75,49,30,255) : FColor(74,60,37,240));
			UV.Add(FVector2D(0.,P.Z));
		}
		Indices.Append({I,I+1,I+2,I,I+2,I+3});
	}

	// Carry a cross-section along a bent, tapering root. The secondary
	// roots share the parent centreline at the fork and end in the soil.
	void Root(const FVector& Start, const FVector& End, FVector Side, double Radius, FRandomStream& Rng, bool bFork)
	{
		const FVector Axis = (End-Start).GetSafeNormal();
		const FVector U = FVector::CrossProduct(Axis,Side).GetSafeNormal();
		const FVector W = FVector::CrossProduct(Axis,U);
		const double Bow = Rng.FRandRange(-0.17f,0.17f);
		const double Phase = Rng.FRandRange(0.f,6.28f);
		const double Reach = (End-Start).Size();
		const int32 Fork = Rng.RandRange(2,4);
		const int32 Steps = bFork ? 11 : 7;
		int32 Prev = INDEX_NONE;
		for (int32 I=0; I<=Steps; ++I)
		{
			const double T = double(I)/Steps;
			const FVector P = FMath::Lerp(Start,End,T) + FMath::Sin(PI*T) *
				(Side*(Bow + 0.045*FMath::Sin(T*10.+Phase)) + U*(0.018*FMath::Cos(T*13.+Phase)+(bFork ? 0.045 : 0.013)));
			const double R = Radius*(1.-0.92*T)*(1.+0.11*FMath::Sin(T*18.+Phase));
			const int32 Row = V.Num();
			// Split only at the UV seam. M_TreeBark tiles twice around U
			// and at half the input frequency along V.
			for (int32 K=0; K<=6; ++K)
			{
				const double A = K*PI/3.;
				const FVector Out = U*FMath::Cos(A) + W*FMath::Sin(A);
				V.Add((P + R*Out)*100.);
				N.Add(Out);
				Tangents.Add(FProcMeshTangent(FVector::CrossProduct(Axis,Out),false));
				UV.Add(FVector2D(Phase+K/12.,Phase+T*Reach*4.));
				// M_TreeBark uses red as the wind weight. Keep roots fixed.
				C.Add(FColor::Black);
			}
			if (Prev!=INDEX_NONE)
			{
				for (int32 K=0; K<6; ++K)
					Indices.Append({Prev+K,Row+K,Row+K+1,Prev+K,Row+K+1,Prev+K+1});
			}
			Prev = Row;
			if (bFork && (I==Fork || I==Fork+4))
			{
				const double Spread = Rng.FRandRange(0.11f,0.33f);
				Root(P,End + Side*(I==Fork ? Spread : -Spread),Side,Radius*0.44,Rng,false);
			}
		}
	}

	void Cut(FBankRelief& Roots, const FVector2D& Centre, const FVector2D& Up, double Width, double Height,
		TFunctionRef<void(FVector)> Plant,
		TFunctionRef<double(FVector2D)> Ground, FRandomStream& Rng)
	{
		const FVector2D Along(Up.Y,-Up.X);
		const FVector Side(Along,0.);
		// The buried ends and back follow local height, even around a bend.
		// The clay recedes beneath a darker overhanging organic layer.
		FVector Last[7];
		double Wander = 0.;
		for (int32 I=0; I<=24; ++I)
		{
			const double T = I/24.;
			const double Blend = FMath::Pow(FMath::Max(0.,FMath::Sin(T*3.14159265)),0.72);
			Wander = 0.72*Wander + Rng.FRandRange(-0.042f,0.042f);
			const FVector2D P = Centre + Along*((T-0.5)*Width) + Up*(Wander - 0.16*Blend);
			const double Z = Ground(P) - (1.-Blend)*0.14;
			const double H = Height*Blend*Rng.FRandRange(0.89f,1.09f);
			const double Lip = Rng.FRandRange(0.012f,0.063f);
			const FVector2D Back = P + Up*0.51;
			FVector Row[] = {
				FVector(P-Up*0.24, Z-0.22), FVector(P-Up*0.09,Z+H*0.13),
				FVector(P+Up*0.011,Z+H*0.38), FVector(P-Up*Lip,Z+H*0.73),
				FVector(P-Up*(Lip+0.016),Z+H*0.91), FVector(P+Up*0.065,Z+H),
				FVector(Back,Ground(Back)-0.13)
			};
			if (I>0)
				for (int32 J=0; J<6; ++J)
					SoilQuad(Last[J], Last[J+1], Row[J+1], Row[J], J<3);
			for (int32 J=0; J<7; ++J) Last[J]=Row[J];
			if (I>=5 && I<=19 && Rng.FRand()<0.53f) Plant(Row[5]);
			if (I>=6 && I<=18 && (I==12 || I==9 || Rng.FRand()<0.23f))
			{
				const FVector2D Toe = P - Up*Rng.FRandRange(0.37f,0.82f) + Along*Rng.FRandRange(-0.35f,0.35f);
				const double Radius = Rng.FRandRange(0.014f,0.034f);
				Roots.Root(Row[4] + FVector(Up*0.035,0.),FVector(Toe,Ground(Toe)-0.045),Side,Radius,Rng,true);
			}
		}
	}
};
}

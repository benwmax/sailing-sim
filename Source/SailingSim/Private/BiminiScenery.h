#pragma once

#include "CoreMinimal.h"
#include "LakeTerrainActor.h"
#include "ReefCover.h"

// Decorative geometry only. All positions and random seeds use map metres so reloading
// a chunk, changing detail or moving the render origin preserves the same shoreline.
namespace BiminiScenery
{
	inline float Patch(double X, double Y)
	{
		return FMath::PerlinNoise2D(FVector2D(X, Y) * 0.013)
			+ 0.45f * FMath::PerlinNoise2D(FVector2D(Y, X) * 0.032);
	}

	inline FLinearColor Ground(double X, double Y, double DatumZ, double WaterZ, float Beach)
	{
		const float Field = Patch(X, Y);
		const FLinearColor Sand(0.92f, 0.83f, 0.62f);
		if (DatumZ < 0)
		{
			// Pale carbonate sand broken by darker submerged patches. The water material
			// handles attenuation along the view ray. Fade out before the bed mesh ends.
			const float Grass = FMath::SmoothStep(0.06f, 0.45f, Field)
				* FMath::SmoothStep(0.4f, 1.8f, float(-DatumZ));
			const float Fade = FMath::SmoothStep(14.f, 31.f, float(-WaterZ));
			return FMath::Lerp(FMath::Lerp(FLinearColor(0.96f, 0.98f, 0.87f), FLinearColor(0.11f, 0.27f, 0.16f), Grass),
				FLinearColor::Black, Fade);
		}
		const float Cover = FMath::SmoothStep(0.95f, 2.45f, float(DatumZ) + 0.85f * Field) * (1 - Beach);
		return FMath::Lerp(Sand, FLinearColor(0.17f, 0.28f, 0.087f), Cover);
	}

	// Both the terrain and the shore-wave depth texture sample this visual surface.
	template<class Sample>
	double BeachHeight(const Sample& H, int R, int C, double Level)
	{
		const double Original = H(R, C);
		const double Z = Original - Level;
		if (Z < -1.0 || Z > 3.0) return Original;
		// A separable binomial filter softens the transition from flat land to
		// sloping sand. Avoid drawing offshore channels and missing tiles into it.
		const double West = H(R,C-2) - Level, East = H(R,C+2) - Level;
		const double North = H(R+2,C) - Level, South = H(R-2,C) - Level;
		if (Z > 1.6 && West > 1.6 && East > 1.6 && North > 1.6 && South > 1.6) return Original;
		if (Z < 0.8 && West < 0.8 && East < 0.8 && North < 0.8 && South < 0.8) return Original;
		constexpr int Kernel[] = {1, 4, 6, 4, 1};
		double Sum = 0;
		bool Land = false, Wet = false;
		for (int DU = -2; DU <= 2; ++DU)
		for (int DV = -2; DV <= 2; ++DV)
		{
			const double Q = H(R + DU, C + DV) - Level;
			if (Q > 3.0 || Q < -2.0) return Original;
			Land |= Q > 1.6;
			Wet |= Q < 0.8;
			Sum += Kernel[DU + 2] * Kernel[DV + 2] * Q;
		}
		if (!Land || !Wet) return Original;
		return Original + FMath::Clamp(Sum / 256 - Z, -0.64, 0.38);
	}

	// Sample the same two triangles as BuildChunk. Bilinear heights can leave small
	// objects hanging above the sand at the transition from dry land to the beach.
	struct FGroundSurface
	{
		const Sailing::FLakeTerrain& Terrain;
		const TArray<FVector>& Nodes;
		double X, Y, Cell;
		int32 Cells;

		FVector At(FVector P) const
		{
			const double R = (P.X - X) / Cell, C = (P.Y - Y) / Cell;
			const int32 I = FMath::FloorToInt(R), J = FMath::FloorToInt(C);
			if (I < 0 || J < 0 || I >= Cells || J >= Cells)
			{
				P.Z = Terrain.HeightAt(P.X, P.Y);
				return P;
			}
			const int32 A = I * (Cells + 1) + J, B = A + Cells + 1;
			const double U = R - I, V = C - J;
			P.Z = 0.01 * (U + V <= 1
				? Nodes[A].Z * (1 - U - V) + Nodes[B].Z * U + Nodes[A + 1].Z * V
				: Nodes[B + 1].Z * (U + V - 1) + Nodes[B].Z * (1 - V) + Nodes[A + 1].Z * (1 - U));
			return P;
		}

		bool Dry(FVector P) const
		{
			const double Height = P.Z - Terrain.GetLevelBelowPool();
			return Height > 1.05 && Height < 3.2;
		}
	};

	// Opaque scenery shares the terrain buffers. Masked foliage has one extra section per wooded chunk.
	struct FIslandMesh
	{
		TArray<FVector>& Vertices;
		TArray<FVector>& Normals;
		TArray<int32>& Triangles;
		TArray<FLinearColor>& Colors;
		TArray<FVector2D>& UV;
		FBiminiLeafMesh* Leaves;
		FGroundSurface Surface;
		bool bLandscape;
		TArray<FTransform>& CarSites;

		void Face(FVector A, FVector B, FVector C, FLinearColor Tint, const FVector* D = nullptr)
		{
			const int32 I = Vertices.Num();
			const FVector N = FVector::CrossProduct(B - A, C - A).GetSafeNormal();
			Tint.A = 0;
			auto Add = [&](FVector V)
			{
				Vertices.Add(V * 100.0);
				Normals.Add(N);
				Colors.Add(Tint);
				UV.Add(FVector2D::ZeroVector);
			};
			Add(A); Add(B); Add(C);
			Triangles.Append({I, I + 2, I + 1});
			if (D)
			{
				Add(*D);
				Triangles.Append({I, I + 3, I + 2});
			}
		}

		static FVector Radial(double Angle) { return FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0); }

		void Crown(FVector P, double R, double H, FLinearColor Leaf, int32 Sides)
		{
			// Two irregular rings with shared normals keep the profile soft without leaf cards.
			const int32 Start = Vertices.Num();
			auto Add = [&](FVector Dir, float Shade)
			{
				Vertices.Add((P + Dir * FVector(R, R, H)) * 100.0);
				Normals.Add(Dir.GetSafeNormal());
				Colors.Emplace(Leaf.R * Shade, Leaf.G * Shade, Leaf.B * Shade, 0);
				UV.Add(FVector2D::ZeroVector);
			};
			Add(FVector::UpVector, 1.15f);
			Add(-FVector::UpVector, 0.45f);
			for (int K = 0; K < Sides; ++K)
			{
				const double Angle = 2 * UE_DOUBLE_PI * K / Sides + H;
				const float V = float(0.5 + 0.5 * FMath::Sin(K * 13.77 + P.X));
				Add(Radial(Angle) * (0.58 + 0.32 * V) + FVector::UpVector * (0.56 + 0.26 * V), 0.82f + 0.32f * V);
				Add(Radial(Angle + 0.31) * (1.1 - 0.19 * V) - FVector::UpVector * 0.21, 0.77f - 0.25f * V);
				const int32 A = Start + 2 + 2 * K, B = Start + 2 + 2 * ((K + 1) % Sides);
				Triangles.Append({Start, B, A, A, B, A + 1, A + 1, B, B + 1, Start + 1, A + 1, B + 1});
			}
		}

		// A tapered stem, also used for the exposed branches of the coppice.
		void Stem(FVector A, FVector B, double R0, double R1, FLinearColor Bark, int Sides)
		{
			for (int I = 0; I < Sides; ++I)
			{
				const FVector U = Radial(I * 2 * UE_DOUBLE_PI / Sides);
				const FVector V = Radial((I + 1) * 2 * UE_DOUBLE_PI / Sides);
				const FVector D = B + U * R1;
				Face(A + U * R0, A + V * R0, B + V * R1, Bark, &D);
			}
		}

		void LeafBlade(FVector Root, FVector A, FVector Tip, FVector B, FLinearColor Leaf)
		{
			const int32 I = Vertices.Num();
			if ((A - Root).Cross(Tip - Root).Z < 0) Swap(A, B);
			Face(Root, A, Tip, Leaf, &B);
			Triangles.Append({I, I + 1, I + 2, I, I + 2, I + 3});
		}

		void Palm(FVector P, double H, double Ang, bool Near)
		{
			const FVector Up = FVector::UpVector;
			auto Trunk = [&](double T)
			{
				return P + H * (Up * T + Radial(Ang) * (0.25 * T - 0.11 * T * T));
			};
			const int Rings = Near ? 6 : 1;
			for (int I = 0; I < Rings; ++I)
			{
				const double T = double(I) / Rings;
				Stem(Trunk(T), Trunk(double(I + 1) / Rings), 0.245 - 0.104 * T,
					0.24 - 0.104 * (T + 1.0 / Rings), FLinearColor(0.32f,0.235f,0.16f) * (I % 2 ? 0.86f : 1.f), Near ? 6 : 4);
			}
			const FVector Top = Trunk(1);
			const int Fronds = Near ? 12 : 9;
			for (int K = 0; K < Fronds; ++K)
			{
				// Young leaves rise from the heart. Older fronds bend down under their own weight.
				const double Age = double(K) / (Fronds - 1);
				const FVector Dir = Radial(Ang + K * 2.39996);
				const FVector Side = Up.Cross(Dir);
				const double Reach = (2.35 + 2.15 * FMath::Sin(Age * UE_DOUBLE_PI * 0.79)) * (0.7 + H / 35);
				const FLinearColor Leaf = FMath::Lerp(FLinearColor(0.23f, 0.41f, 0.065f), FLinearColor(0.042f,0.122f,0.019f), float(Age));
				auto Spine = [&](double T)
				{
					return Top + Dir * (Reach * T) + Up * ((5.2 - 4.3 * Age) * T - (2.3 + Age) * T * T);
				};
				const FVector Mid = Spine(0.5);
				if (!Near)
				{
					LeafBlade(Top, Mid - Side * 0.68, Spine(1), Mid + Side * 0.68, Leaf);
					continue;
				}
				for (int J = 0; J < 4; ++J)
				{
					const double T = J * 0.25;
					const FVector Root = Spine(T), End = Spine(T + 0.25);
					const double W = 0.17 + 0.54 * FMath::Sin((T + 0.1) * UE_DOUBLE_PI);
					for (double Sign : {-1., 1.})
					{
						const FVector Sweep = (Side * Sign - Up * (0.48 + Age * 0.35)) * W;
						const FVector Edge = Spine(T + 0.21) + Sweep;
						LeafBlade(Root, Edge, Spine(T + 0.32) + Sweep * 0.9, End, Leaf * (Sign > 0 ? 1.08f : 0.84f));
					}
				}
			}
		}

		// A shaded interior behind two-sided sprays from the existing 4 by 2 leaf atlas.
		// Use an independent sequence so changing the card budget never moves branches.
		void Sprays(FVector Centre, double Radius, int Tile, int Seed)
		{
			FRandomStream Random(Seed);
			const FVector Up = FVector::UpVector;
			constexpr int Count = 10;
			for (int K = 0; K < Count; ++K)
			{
				const double Rise = -0.44 + 1.36 * K / (Count - 1);
				const FVector Out = Radial(K * 2.39996 + Random.FRandRange(-0.32f, 0.32f));
				const FVector N = Out * FMath::Sqrt(1 - Rise * Rise) + Up * Rise;
				const FVector P = Centre + N * FVector(1, 1, 0.78) * (Radius * Random.FRandRange(0.76f, 1.04f));
				const FVector U = Up.Cross(Out).RotateAngleAxis(Random.FRand() * 360, N);
				const FVector V = N.Cross(U);
				const double Half = Radius * Random.FRandRange(0.54f, 0.79f);
				const FLinearColor Wind(0.47f + 0.3f * Rise, Random.FRand(), Random.FRand(), 1);
				const int32 A = Leaves->Vertices.Num();
				for (const FVector2D Corner : {FVector2D(0,0), FVector2D(1,0), FVector2D(1,1), FVector2D(0,1)})
				{
					const FVector Shift = U * (2 * Corner.X - 1) + V * (2 * Corner.Y - 1);
					Leaves->Vertices.Add((P + Shift * Half) * 100);
					Leaves->Normals.Add(N);
					Leaves->Tangents.Emplace(U, false);
					Leaves->UV.Emplace((Tile % 4 + 0.01 + Corner.X * 0.98) / 4, (Tile / 4 + 0.01 + Corner.Y * 0.98) / 2);
					Leaves->Colors.Add(Wind);
				}
				Leaves->Triangles.Append({A,A+2,A+1, A,A+3,A+2});
			}
		}

		void Coppice(FVector P, double H, FLinearColor Leaf, FRandomStream& Rng, int Step)
		{
			const FVector Up = FVector::UpVector;
			const double Ang = Rng.FRand() * 2 * UE_DOUBLE_PI;
			const bool Tree = H > 3.3 && Rng.FRand() > 0.28f;
			const double Height = Tree ? H * 1.45 : H * 0.74;
			const FVector Fork = P + Up * (Height * 0.42);
			const FLinearColor Bark(0.17f,0.115f,0.074f);
			if (Tree && Step <= 2) Stem(P, Fork, 0.23, 0.14, Bark, 4);
			if (Step >= 4)
			{
				Crown(Fork, H, Height * 0.72, Leaf, 4);
				return;
			}
			const int Lobes = Step == 1 ? 5 : 3;
			for (int I = 0; I < Lobes; ++I)
			{
				const FVector Offset = Radial(Ang + I * 2.39996) * (I == 0 ? 0 : H * Rng.FRandRange(0.51f, 0.94f));
				const FVector Centre = Fork + Offset + Up * (Height * (I == 0 ? 0.50 : Rng.FRandRange(0.02f, 0.4f)));
				const float Size = Rng.FRandRange(0.34f, 0.60f);
				if (Tree && Step == 1 && I <= 3) Stem(Fork, Centre, 0.145, 0.046, Bark, 3);
				const double Radius = H * Size;
				const FLinearColor Shade = Leaf * Rng.FRandRange(0.58f, 1.03f);
				if (Leaves && Step == 1)
				{
					Crown(Centre, Radius * 0.81, Radius * 0.58, Shade * 0.72f, 5);
					Sprays(Centre, Radius, Tree ? 1 : 4, Rng.GetCurrentSeed());
					continue;
				}
				Crown(Centre, Radius, Radius * 0.74, Shade, Step == 1 ? 5 : 4);
				// Small sunlit shoots interrupt the larger shaded masses at the canopy edge.
				if (Step == 1)
				{
					for (int J = 0; J < 2; ++J)
					{
						const FVector Dir = Radial(Ang + I * 1.5 + J * 3.1);
						const FVector Tip = Centre + (Dir * 0.76 + Up * (0.23 + J * 0.25)) * Radius;
						Crown(Tip, Radius * 0.47, Radius * 0.35, Shade * (1.06f + J * 0.22f), 4);
					}
				}
			}
		}


		void Box(FVector Centre, FVector U, FVector V, double HalfHeight, FLinearColor Tint)
		{
			const FVector Z = FVector::UpVector * HalfHeight;
			for (double S : {-1., 1.})
			{
				const FVector A = Centre + (U + V) * S;
				const FVector B = A - U * (2 * S), C = B - V * (2 * S);
				const FVector E = A + Z, F = B + Z;
				Face(A - Z, B - Z, F, Tint, &E);
				Face(B - Z, C - Z, C + Z, Tint, &F);
			}
			const FVector A = Centre + U + V, B = Centre - U + V, C = Centre - U - V, D = Centre + U - V;
			const FVector Top = D + Z, Bottom = B - Z;
			Face(A + Z, B + Z, C + Z, Tint, &Top);
			Face(A - Z, D - Z, C - Z, Tint, &Bottom);
		}

		void Bench(FVector P, FVector U, FVector V, FLinearColor Paint)
		{
			const FVector Z = FVector::UpVector;
			const FLinearColor Teak(0.42f, 0.23f, 0.11f);
			for (double S : {-1., 1.})
			{
				const FVector End = P + U * (S * 0.71);
				Box(End + V * 0.24 + Z * 0.4, U * 0.046, V * 0.045, 0.56, Teak);
				Box(End - V * 0.19 + Z * 0.13, U * 0.046, V * 0.045, 0.29, Teak);
				Box(End + Z * 0.38, U * 0.048, V * 0.26, 0.043, Teak);
				Box(P + Z * (0.76 + S * 0.093) + V * 0.182, U * 0.92, V * 0.025, 0.078, Paint);
			}
			for (int I = -1; I <= 1; ++I)
				Box(P + V * (0.16 * I) + Z * 0.45, U * 0.92, V * 0.071, 0.03, Paint);
		}

		void Parasol(FVector P, FLinearColor Stripe)
		{
			const FVector Z = FVector::UpVector;
			const FLinearColor Linen(0.97f, 0.91f, 0.74f);
			Stem(P - Z * 0.14, P + Z * 2.55, 0.046, 0.036, Linen, 6);
			const FVector Top = P + Z * 2.54;
			for (int K = 0; K < 12; ++K)
			{
				const FVector A = P + Z * 1.98 + Radial(K * UE_DOUBLE_PI / 6) * 1.61;
				const FVector B = P + Z * 1.98 + Radial((K + 1) * UE_DOUBLE_PI / 6) * 1.61;
				const FLinearColor Cloth = K % 2 ? Stripe : Linen;
				const int32 Index = Vertices.Num();
				Face(Top, A, B, Cloth);
				Triangles.Append({Index, Index + 1, Index + 2});
				Face(B, A, (A + B) * 0.5 - Z * 0.16, Cloth);
			}
		}

		// A light open skiff hauled clear of the water, with a raked bow and two thwarts.
		void Skiff(FVector P, FVector U, FLinearColor Paint)
		{
			const FVector Z = FVector::UpVector, V = Z.Cross(U);
			const FLinearColor Liner(0.88f,0.84f,0.69f), Rail(0.32f,0.19f,0.09f);
			const double Width[] = {0.66,0.81,0.84,0.75,0.51,0.035};
			auto Hull = [&](int K, double S, bool Rim)
			{
				return P + U * ((K * 0.84 - 2.1) * (Rim ? 1 : 0.89)) + V * (S * Width[K] * (Rim ? 1 : 0.68))
					+ Z * (Rim ? 0.52 + 0.025 * (K - 2) * (K - 2) : -0.095);
			};
			for (int K = 0; K < 5; ++K)
			{
				for (double S : {-1.,1.})
				{
					const int I = S > 0 ? K + 1 : K, J = S > 0 ? K : K + 1;
					const FVector A = Hull(I,S,false), B = Hull(J,S,false), C = Hull(J,S,true), D = Hull(I,S,true);
					Face(A,B,C,Paint,&D);
					Face(B,A,D,Liner,&C);
					const FVector Inner = D - V * (S * 0.075);
					Face(C,D,Inner,Rail);
					const FVector Lip = C - V * (S * 0.075);
					Face(C,Inner,Lip,Rail);
				}
			}
			Box(P - U * 1.98 + Z * 0.26, U * 0.058, V * 0.59, 0.31, Paint);
			Box(P + Z * 0.085, U * 1.48, V * 0.5, 0.05, Liner);
			for (double X : {-0.96,0.55}) Box(P + U * X + Z * 0.39, U * 0.15, V * 0.735, 0.047, Rail);
		}

		void Beach(FVector P, FRandomStream Random, bool Seating)
		{
			const FVector Z = FVector::UpVector, U = Radial(Random.FRandRange(0.28f, 0.61f)), V = Z.Cross(U);
			if (Seating && Random.FRand() < 0.56f && Surface.Dry(P) && Surface.Dry(Surface.At(P - V * 4)))
			{
				const FVector Seat = Surface.At(P - V * 0.62);
				if (Surface.Dry(Seat) && FMath::Abs(Seat.Z - P.Z) < 0.08)
				{
					const FLinearColor Paint = Random.FRand() < 0.5f ? FLinearColor(0.035f,0.46f,0.51f) : FLinearColor(0.88f,0.21f,0.11f);
					if (Random.FRand() < 0.48f)
						Skiff(Seat, Radial(Random.FRandRange(-0.16f,1.05f)), Paint);
					else
					{
						Parasol(P, Paint);
						Bench(Seat, U, V, Paint);
					}
				}
			}
			// Clumps along the upper beach with bare gaps between them.
			for (double S : {-1., 1.})
			{
				if (Random.FRand() < 0.24f) continue;
				const FVector PatchCentre = P + U * (S * Random.FRandRange(3.2f, 6.2f)) + V * Random.FRandRange(-2.f, 3.f);
				if (!Surface.Dry(Surface.At(PatchCentre - V * 6))) continue;
				const int Tufts = Random.RandRange(4, 12);
				const FLinearColor Grass = FMath::Lerp(FLinearColor(0.17f,0.28f,0.042f), FLinearColor(0.57f,0.51f,0.16f), Random.FRand());
				for (int I = 0; I < Tufts; ++I)
				{
					const double Along = Random.FRandRange(-0.19f,0.19f) * Tufts;
					const FVector Q = Surface.At(PatchCentre + U * Along + V * Random.FRandRange(-0.7f,0.7f));
					if (!Surface.Dry(Q)) continue;
					const double Height = Random.FRandRange(0.28f, 0.79f);
					for (int J = 0; J < 5; ++J)
					{
						const FVector Dir = Radial(J * 2.4 + I);
						const FVector Root = Q + Dir * 0.08 - Z * 0.09;
						const FVector Edge = Z.Cross(Dir) * 0.092;
						const FVector Tip = Q + (Z * (1 - J * 0.103) + Dir * (0.16 + J * 0.16) + V * 0.18) * Height;
						const int32 Index = Vertices.Num();
						Face(Root + Edge, Root - Edge, Tip, Grass * (1.13f - J * 0.075f));
						Triangles.Append({Index, Index + 1, Index + 2});
					}
				}
			}
		}

		void Garden(FVector Base, FVector U, FVector V, double W, double D, bool Shop, FRandomStream Random, double Frontage)
		{
			const FVector Z = FVector::UpVector;
			const FLinearColor White(0.91f,0.87f,0.72f), Timber(0.44f,0.27f,0.14f);
			const FLinearColor Paint = Random.FRand() < 0.68f ? White : Timber;
			const FLinearColor Paver = Random.FRand() < 0.5f ? FLinearColor(0.64f,0.43f,0.27f) : FLinearColor(0.72f,0.64f,0.49f);
			const double Start = D + (Shop ? 1.46 : 2.65);
			const double Gate = Start + Random.FRandRange(1.75f,2.42f);
			const double End = Frontage + 0.14;
			const double Bend = Random.FRandRange(-0.42f,0.42f);
			const FVector Entry = Surface.At(Base - V * Gate);
			if (!Surface.Dry(Entry) || FMath::Abs(Entry.Z - Base.Z - 0.45) > 0.4) return;
			// A continuous walk from the porch to a clear opening, laid in individual slabs.
			const int Count = FMath::CeilToInt((End - Start) / 0.68);
			auto Corner = [&](double T, double Side)
			{
				const double Offset = Bend * T * T + Side * (Shop ? 0.91 : 0.69);
				return Surface.At(Base - V * FMath::Lerp(Start, End, T) + U * Offset) + Z * 0.045;
			};
			for (int K = 0; K < Count; ++K)
			{
				const double T = double(K) / Count, Next = (K + 0.96) / Count;
				const FVector Last = Corner(T, 1);
				Face(Corner(T,-1), Corner(Next,-1), Corner(Next,1), Paver * Random.FRandRange(0.72f,0.94f), &Last);
			}
			const double Side = Random.FRand() < 0.5f ? 1. : -1.;
			const FVector Seat = Surface.At(Base - V * (Gate - 1.17) + U * (Side * 3.2));
			if (Surface.Dry(Seat) && (Shop || Random.FRand() < 0.45f))
			{
				Bench(Seat, U, V, Paint);
				if (Shop) Parasol(Seat + V * 0.52, FLinearColor(0.03f,0.35f,0.39f));
			}
			const bool Fence = !Shop && Random.FRand() < 0.62f;
			for (double S : {-1., 1.})
			{
				const double Half = FMath::Min(W, 5.5);
				const FVector A = Entry + U * (S * 1.35), B = Entry + U * (S * Half);
				if (Fence)
				{
					for (int I = 0; I <= 2; ++I)
					{
						const FVector Post = Surface.At(FMath::Lerp(A, B, I * 0.5));
						Box(Post + Z * 0.44, U * 0.08, V * 0.08, 0.57, Paint);
					}
					for (double Height : {0.32, 0.81})
						Box((A + B) * 0.5 + Z * Height, U * ((Half - 1.35) * 0.5), V * 0.041, 0.064, Paint);
				}
				else
				{
					const FLinearColor Green = FMath::Lerp(FLinearColor(0.04f,0.16f,0.044f), FLinearColor(0.18f,0.34f,0.055f), Random.FRand());
					for (int I = 0; I < 6; ++I)
					{
						const FVector Shrub = Surface.At(FMath::Lerp(A, B, (I + 0.5) / 6));
						if (!Surface.Dry(Shrub)) continue;
						const FVector Centre = Shrub + Z * 0.38;
						Crown(Centre, 0.68, Random.FRandRange(0.46f,0.72f), Green * Random.FRandRange(0.8f,1.12f), 5);
						if (Leaves && I % 3 == 0) Sprays(Centre, 0.61, 4, Random.GetCurrentSeed());
					}
				}
			}
		}

		void Cottage(FVector Base, double Angle, FRandomStream& Rng, bool Near, double Frontage)
		{
			const FVector U = Radial(Angle), V = FVector::UpVector.Cross(U), Z = FVector::UpVector;
			const double W = Rng.FRandRange(4.5f, 6.6f), D = Rng.FRandRange(3.2f, 4.7f);
			// Choose the profile before any near-only work so rooflines persist at the next LOD.
			const float Style = Rng.FRand();
			const bool Gallery = Style < 0.26f;
			const bool Shop = Style > 0.82f;
			const bool Gable = !Shop && Style > 0.48f;
			const double H = Gallery ? 6.2 : (Shop ? 4.1 : 3.5);
			const FLinearColor Walls[] = {{0.94f,0.76f,0.52f}, {0.63f,0.83f,0.79f}, {0.87f,0.56f,0.52f}, {0.92f,0.9f,0.79f}};
			const FLinearColor Roofs[] = {{0.61f,0.25f,0.16f}, {0.74f,0.77f,0.75f}, {0.19f,0.47f,0.52f}};
			const FLinearColor Wall = Walls[Rng.RandRange(0,3)], Roof = Roofs[Rng.RandRange(0,2)];
			const FLinearColor Trim(0.97f,0.94f,0.81f), Shutter = Rng.FRand() < 0.5f
				? FLinearColor(0.042f,0.22f,0.23f) : FLinearColor(0.08f,0.18f,0.32f);
			if (Near && bLandscape) Garden(Base, U, V, W, D, Shop, Rng, Frontage);
			if (Near && Shop)
			{
				const FVector Top = Base - V * D + Z * 3.4;
				const FVector Drop = -V * 2.15 - Z * 0.68;
				const FLinearColor Canvas = Rng.FRand() < 0.5f ? FLinearColor(0.76f,0.16f,0.08f) : Shutter;
				const int Stripes = 19;
				for (int K = 0; K < Stripes; ++K)
				{
					const FLinearColor Stripe = K % 2 ? Trim : Canvas;
					const FVector A = Top + U * (W * (2.0 * K / Stripes - 1));
					const FVector B = A + U * (2 * W / Stripes), End = B + Drop;
					Face(A, A + Drop, End, Stripe, &B);
					Face(B, End, A + Drop, Stripe * 0.65f, &A);
					const FVector Hem = End - Z * 0.23;
					Face(A + Drop, A + Drop - Z * 0.23, Hem, Stripe, &End);
				}
				Box(Base - V * (D + 0.7) + Z * 0.42, U * (W + 0.2), V * 0.78, 0.16, Trim);
			}
			if (Near && !Shop)
			{
				// A raised veranda facing the bank, with an opening in the rails for the steps.
				const FVector Front = Base - V * D;
				const double Width = Gable ? W * 0.55 : W - 0.45;
				if (Gallery)
				{
					const FVector Balcony = Front - V * 2.09;
					Box(Front - V * 1.13 + Z * 5.84, U * (Width + 0.22), V * 1.16, 0.12, Roof);
					for (double Offset : {-Width + 0.15, -1.12, 1.12, Width - 0.15})
						Box(Balcony + U * Offset + Z * 4.43, U * 0.075, V * 0.075, 1.31, Trim);
					for (double Height : {3.35, 4.14})
						Box(Balcony + Z * Height, U * Width, V * 0.07, 0.056, Trim);
					for (int K = -12; K <= 12; ++K)
						Box(Balcony + U * (Width * K / 12) + Z * 3.75, U * 0.035, V * 0.035, 0.39, Trim);
				}
				Box(Front - V + Z * 0.46, U * Width, V, 0.24, Trim);
				Box(Front - V * 1.13 + Z * 3.04, U * (Width + 0.28), V * 1.16, 0.11, Roof);
				Box(Front - V * 2.29 + Z * 2.98, U * (Width + 0.3), V * 0.05, 0.09, Trim);
				for (int I = 0; I < 2; ++I)
					Box(Front - V * (2.17 + I * 0.34) + Z * (0.42 - I * 0.09), U * 1.02, V * 0.17, 0.19, Trim);
				for (double S : {-1., 1.})
				{
					const FVector Rail = Front - V * 1.84;
					for (double Offset : {1.12, Width - 0.15})
						Box(Rail + U * (Offset * S) + Z * 1.81, U * 0.085, V * 0.085, 1.12, Trim);
					for (double Height : {0.94, 1.56})
						Box(Rail + U * ((Width + 0.97) * S * 0.5) + Z * Height, U * ((Width - 1.27) * 0.5), V * 0.06, 0.05, Trim);
					Box(Base + V * ((D + 0.5) * S) + Z * (H - 0.08), U * (W + 0.4), V * 0.055, 0.09, Trim);
				}
			}
			for (double S : {-1., 1.})
			{
				const FVector A = Base + (U * W + V * D) * S;
				const FVector B = A - U * (2 * W * S);
				const FVector C = B - V * (2 * D * S);
				const FVector E = A + Z * H, F = B + Z * H;
				Face(A, B, F, Wall, &E);
				Face(B, C, C + Z * H, Wall, &F);
				if (Shop)
				{
					if (S > 0) Box(Base + Z * H, U * (W + 0.25), V * (D + 0.25), 0.14, Trim);
					Box(Base + V * (S * D) + Z * (H + 0.34), U * W, V * 0.12, 0.23, Wall);
					Box(Base + U * (S * W) + Z * (H + 0.34), U * 0.12, V * (D - 0.12), 0.23, Wall);
				}
				else if (Gable)
				{
					const FVector Peak = Base + V * (S * D) + Z * (H + 2.35);
					Face(E, F, Peak, Wall);
					const FVector Overhang = V * (0.48 * S);
					const FVector High = Peak + Overhang, Low = F + Overhang - U * (0.36 * S) - Z * 0.18;
					Face(Low, Low - V * (2 * S * (D + 0.48)), High - V * (2 * S * (D + 0.48)), Roof, &High);
					if (Near)
					{
						const FVector Under = High - Z * 0.16;
						for (double Side : {-1.,1.})
						{
							const FVector Edge = Low + U * ((W + 0.36) * S * (1 + Side));
							const FVector End = Edge - Z * 0.16;
							if (Side < 0) Face(Edge, High, Under, Trim, &End);
							else Face(High, Edge, End, Trim, &Under);
						}
						for (int K = 0; K < 5; ++K)
							Box(Peak - Z * (0.84 + 0.13 * K), U * (0.24 + K * 0.09), V * 0.055, 0.046, Shutter);
					}
				}
				else
				{
					const FVector Ridge = Base + Z * (H + 1.8);
					const FVector R = Ridge + U * ((W - 2) * S);
					const FVector L = Ridge - U * ((W - 2) * S);
					const FVector Lip = V * (0.55 * S);
					Face(E + Lip + U * (0.4*S), F + Lip - U * (0.4*S), L, Roof, &R);
					Face(F + Lip - U * (0.4*S), C + Z * H - Lip - U * (0.4*S), L, Roof);
				}
				if (!Near) continue;
				for (double Floor = 1.3; Floor < H - 0.9; Floor += 2.7)
					for (int I = -1; I <= 1; ++I)
					{
						const FVector P = Base + Z * Floor + V * ((D + 0.03) * S) + U * (I * W * 0.62);
						const double Pane = Shop && I != 0 ? W * 0.26 : 0.72;
						const FVector Q = P + U * (Pane*S), T = P - U * (Pane*S);
						const FVector J = Q + Z * 1.32;
						const FVector Down = I == 0 && (Floor < 2 || Gallery) ? Z * (Floor < 2 ? 0.64 : 0.85) : FVector::ZeroVector;
						Face(Q - Down, T - Down, T + Z * 1.32, FLinearColor(0.05f, 0.105f, 0.13f), &J);
						const FVector Frame = P + V * (0.035 * S) + Z * 0.66;
						auto Panel = [&](FVector Centre, double Width, double Height, FLinearColor Paint)
						{
							const FVector X = U * (S * Width), Y = Z * Height;
							const FVector Corner = Centre + X + Y;
							Face(Centre + X - Y, Centre - X - Y, Centre - X + Y, Paint, &Corner);
						};
						Panel(Frame, 0.037, 0.66, Trim);
						Panel(Frame + V * (0.01 * S), Pane, 0.038, Trim);
						if (I != 0 && !Shop)
							for (double K : {-1.,1.})
								Panel(Frame + U * (0.915 * K), 0.195, 0.69, Shutter);
						if (S > 0 || (Gable && I != 0))
						{
							const FVector Hood = V * (S * 0.58) - Z * 0.18;
							const FVector LipEnd = J + Hood, HighLeft = T + Z * 1.32;
							Face(J, LipEnd, T + Z * 1.32 + Hood, Roof, &HighLeft);
						}
						if (I == 0) continue;
						const FVector Side = Base + Z * Floor - U * ((W + 0.03) * S) + V * (I * D * 0.48);
						const FVector Edge = V * (0.6 * S);
						const FVector High = Side + Edge + Z * 1.32;
						Face(Side + Edge, Side - Edge, Side - Edge + Z * 1.32, FLinearColor(0.05f, 0.105f, 0.13f), &High);
					}
			}
		}

		static double StreetBend(double I) { return 4.1 * FMath::Sin(I * 0.65) + 3.2 * FMath::Sin(I * 0.29); }

		// Streets and lots share one local frame. Each segment belongs to its midpoint's
		// chunk, including when a cross street or a path straddles a streaming boundary.
		void Village(FVector Origin, FVector U, FVector V, int Step)
		{
			const double Span = Surface.Cells * Surface.Cell * Step;
			auto Owns = [&](FVector Q)
			{
				return Q.X >= Surface.X && Q.Y >= Surface.Y && Q.X < Surface.X + Span && Q.Y < Surface.Y + Span;
			};
			const FVector Z = FVector::UpVector;
			const FLinearColor Paving(0.62f,0.54f,0.42f), Road(0.22f,0.225f,0.21f);
			auto Strip = [&](FVector A, FVector B, FVector Half, double Lift, FLinearColor Color)
			{
				const FVector Offset = Z * Lift;
				const FVector L = Surface.At(A - Half), R = Surface.At(A + Half);
				const FVector NextL = Surface.At(B - Half), NextR = Surface.At(B + Half);
				if (!Surface.Dry(L) || !Surface.Dry(R) || !Surface.Dry(NextL) || !Surface.Dry(NextR)) return false;
				const FVector Corner = R + Offset;
				Face(L + Offset, NextL + Offset, NextR + Offset, Color, &Corner);
				return true;
			};
			// Shared stations keep bends continuous across neighbouring parcels and
			// across chunk boundaries. The paths follow the same curve as the roads.
			const double Level = Surface.Terrain.GetLevelBelowPool();
			for (int I = -45; I < 120; ++I)
			for (int J = 0; J < 9; ++J)
			{
				const FVector Junction = Origin + U * (I * 24.) + V * (J * 28. + StreetBend(I));
				const FVector Segment = U * 24 + V * (StreetBend(I + 1) - StreetBend(I));
				const FVector Along = Segment.GetSafeNormal();
				const FVector Mid = Junction + Segment * 0.5;
				FRandomStream Lot(int32(uint32(I) * 73856093u ^ uint32(J) * 19349663u));
				const FVector Centre = Mid + V * 14 + Along * Lot.FRandRange(-1.4f,1.4f);
				const bool Cross = I % 5 == 0 && J < 8 && Owns(Junction + V * 14);
				if (!Owns(Mid) && !Owns(Centre) && !Cross) continue;

				const bool Street = J % 3 == 1;
				const double Half = Street ? 2.48 : 0.84;
				// Use map heights so lots on either side of a chunk edge agree on access.
				bool Dry = true;
				for (double T : {0., 0.5, 1.})
					for (double S : {-1., 1.})
					{
						const FVector Q = Junction + Segment * T + V * (S * (Street ? 4. : 1.));
						if (Surface.Terrain.HeightAt(Q.X, Q.Y) - Level < 2.2) Dry = false;
					}
				if (Dry && Owns(Mid))
				{
					Strip(Junction, Junction + Segment, V * Half, 0.064, Street ? Road : Paving);
					if (Street)
					{
						for (double S : {-1., 1.})
						{
							const FVector A = Junction + V * (S * (Half + 0.51));
							Strip(A, A + Segment, V * 0.51, 0.052, Paving);
						}
						FRandomStream Cars(int32(uint32(I) * 31013u ^ uint32(J) * 56737u));
						if (bLandscape && Step == 1 && Cars.FRand() < 0.32f)
						{
							const FVector Park = Surface.At(Mid - V * 4.72 + Along * Cars.FRandRange(-4.f,4.f));
							const FVector Heading = Cars.FRand() < 0.5f ? Along : -Along;
							if (Park.Z - Level > 2.2 && Strip(Park - Along * 3.35, Park + Along * 3.35, V * 1.22, 0.056, Paving * 0.82f))
								CarSites.Add(FTransform(Heading.Rotation(), (Park + Z * 0.056) * 100));
						}
					}
				}
				if (Cross)
				{
					const bool Drive = I % 15 == 0;
					for (int K = 0; K < 4; ++K)
					{
						const FVector A = Junction + V * (K * 7.);
						Strip(A, A + V * 7, -U * (Drive ? 2.1 : 0.85), Drive ? 0.081 : 0.04, Drive ? Road : Paving);
					}
				}
				if (!Owns(Centre)) continue;
				const FVector Site = Surface.At(Centre);
				if (!Surface.Dry(Site)) continue;
				const FVector Base = Site - Z * 0.45;
				const float Choice = Lot.FRand();
				if (Dry && Choice < 0.48f)
				{
					bool Clear = true;
					for (double Side : {-10., 10.})
						for (double Depth : {-14., 10.})
							if (Surface.At(Site + U * Side + V * Depth).Z - Surface.Terrain.GetLevelBelowPool() < 2.2) Clear = false;
					if (Clear)
					{
						Cottage(Base, FMath::Atan2(Along.Y, Along.X) + Lot.FRandRange(-0.065f,0.065f), Lot, Step == 1, 14 - Half);
						continue;
					}
				}
				if (Choice < 0.67f)
				{
					const double H = Lot.FRandRange(8.f, 15.f);
					Palm(Base, H, Lot.FRand() * 2 * UE_DOUBLE_PI, Step == 1);
				}
				else if (Choice < 0.95f)
					Coppice(Base, Lot.FRandRange(3.4f,5.5f), FLinearColor(0.095f,0.24f,0.054f), Lot, Step);
			}
		}

		void Scatter(const Sailing::FLakeTerrain& Terrain, FVector2D Alice, double OX, double OY, double Span, int32 Step)
		{
			if (Step > 4 || OY + Span < Alice.Y - 6000) return;
			const double Level = Terrain.GetLevelBelowPool();
			const FVector U = Radial(FMath::Atan(0.49)), V = FVector::UpVector.Cross(U);
			const FVector Origin = FVector(Alice, 0) + V * 20;
			if (Step <= 2 && OX + Span > Alice.X - 1400 && OX < Alice.X + 2800
				&& OY + Span > Alice.Y - 600 && OY < Alice.Y + 1700)
				Village(Origin, U, V, Step);
			constexpr double Pitch = 20;
			// Half-open global cells. Each plant belongs to exactly one terrain chunk.
			for (int32 I = FMath::FloorToInt(OX / Pitch); I * Pitch < OX + Span; ++I)
			for (int32 J = FMath::FloorToInt(OY / Pitch); J * Pitch < OY + Span; ++J)
			{
				FRandomStream Rng(int32(uint32(I) * 73856093u ^ uint32(J) * 19349663u));
				const double X = (I + Rng.FRandRange(0.34f, 0.66f)) * Pitch;
				const double Y = (J + Rng.FRandRange(0.34f, 0.66f)) * Pitch;
				if (X < OX || Y < OY || X >= OX + Span || Y >= OY + Span) continue;
				const double H = Terrain.HeightAt(X, Y);
				if (Step == 1 && Y > Alice.Y - 6000 && H < Level - 1.6 && H > Level - 10)
				{
					if (Rng.FRand() < 0.16f * ReefCover(X, Y, Level - H))
					{
						for (int K = 0; K < 5; ++K)
						{
							const FVector Q = FVector(X,Y,0) + Radial(K * 2.4) * (K * 0.54);
							const double Bed = Terrain.HeightAt(Q.X, Q.Y);
							if (Bed > Level - 1.6 || Bed < Level - 10) continue;
							const FLinearColor Tint = FMath::Lerp(FLinearColor(0.12f,0.15f,0.06f), FLinearColor(0.42f,0.23f,0.11f), Rng.FRand());
							Crown(Q + FVector::UpVector * Bed, Rng.FRandRange(0.55f, 1.64f), Rng.FRandRange(0.17f,0.36f), Tint, 4);
						}
					}
					continue;
				}
				if (H - Level < 1.05 || H - Level > 3.0) continue;
				const float Group = Patch(X, Y);
				const FVector P(X, Y, H - 0.45);
				const double North = X - Alice.X, East = Y - Alice.Y;
				const double Along = (P - Origin).Dot(U), Across = (P - Origin).Dot(V);
				if (Step <= 2 && Along > -1086 && Along < 2886 && Across > -6 + StreetBend(Along / 24) && Across < 252) continue;
				const float Choice = Rng.FRand();
				if (bLandscape && Step == 1 && Y > Alice.Y - 6000 && Terrain.HeightAt(X, Y - 24) - Level < 1.4)
				{
					// Seat only on unoccupied lots along the inhabited stretch of the west beach.
					const bool Open = H - Level < 1.8 || Choice > 0.92f + Group * 0.32f
						|| (Choice > 0.18f && Terrain.HeightAt(X, Y - 13) - Level < 0.8);
					const bool Waterfront = North > -1000 && North < 2600 && FMath::Abs(East - North * 0.49) < 190;
					Beach(Surface.At(P), Rng, Waterfront && Open);
				}
				if (H - Level < 1.8) continue;
				if (Choice > 0.92f + Group * 0.32f) continue;
				if (Terrain.HeightAt(X, Y - 13) - Level < 0.8 && Choice > 0.18f) continue;
				if (Step <= 2 && Choice < 0.19f)
				{
					const double Height = Rng.FRandRange(8.f, 15.f);
					Palm(P, Height, Rng.FRand() * 2 * UE_DOUBLE_PI, Step == 1);
				}
				else
				{
					const double Ht = FMath::Max(1.8, 4.8 + 3.2 * Group + Rng.FRandRange(-1.6f, 1.6f));
					const FLinearColor Leaf = FMath::Lerp(FLinearColor(0.034f,0.115f,0.047f),
						FLinearColor(0.19f,0.31f,0.063f), Rng.FRand());
					Coppice(P, Ht, Leaf, Rng, Step);
				}
			}
		}
	};
}

// docs/waterspouts/ (storm plan O9): the waterspouts' funnels and spray skirts. The spouts themselves (where, how strong, what
// stage) are the game mode's (Waterspout.h, on the sim clock); this draws each as a procedural tube round its bent axis,
// rebuilt every frame (40 rings x 20 sides near, half that far: about 1,000 vertices a spout, three at most), plus a short
// flared skirt of spray at its foot, both in M_Waterspout (lit translucent, no shadow, not in ray tracing or distance
// fields). The shape comes from FWaterspout::FunnelRadiusAt/FunnelOpacityAt/SprayRingRadius so tests hold it; the material
// makes it see-through in the middle and denser at its edges, with spiral streaks turning with the spout's spin.
#include "SailingEnvironment.h"
#include "SailingGameMode.h"
#include "SailingFrame.h"
#include "SailingSettings.h"
#include "BenchRunner.h"
#include "SailingSim.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"


namespace SailingSpoutVisuals
{
	constexpr double kDrawKm = 15.0;    // past this the haze has them
	constexpr int32 kSidesNear = 20, kRingsNear = 40;
	constexpr int32 kSidesFar = 12, kRingsFar = 20;
	constexpr double kFarM = 3000.0;
	constexpr int32 kSkirtRings = 6;

	struct FBuild
	{
		TArray<FVector> V;
		TArray<int32> Tris;
		TArray<FVector> N;
		TArray<FVector2D> UV0, UV1;
		void Reset() { V.Reset(); Tris.Reset(); N.Reset(); UV0.Reset(); UV1.Reset(); }
		/** A tube of Rings x (Sides + 1) vertices (the seam doubled for its UVs); Ring(k) gives centre (cm, relative), radius
		 * (cm), opacity and height share. U turns with the spin (UV0.x = Spin * angle / 2 pi), V is the height share. */
		template <typename F>
		void Tube(int32 Rings, int32 Sides, double Spin, double Seed, F&& Ring)
		{
			const int32 Base = V.Num();
			for (int32 K = 0; K < Rings; ++K)
			{
				FVector C;
				double R, A, S;
				Ring(K, C, R, A, S);
				for (int32 J = 0; J <= Sides; ++J)
				{
					const double Ang = 2.0 * PI * J / Sides;
					const FVector Out(FMath::Cos(Ang), FMath::Sin(Ang), 0.0);
					V.Add(C + Out * R);
					N.Add(Out);
					UV0.Add(FVector2D(Spin * double(J) / Sides, S));
					UV1.Add(FVector2D(A, Seed));
				}
			}
			for (int32 K = 0; K + 1 < Rings; ++K)
			{
				for (int32 J = 0; J < Sides; ++J)
				{
					const int32 A0 = Base + K * (Sides + 1) + J, A1 = A0 + 1, B0 = A0 + (Sides + 1), B1 = B0 + 1;
					Tris.Append({ A0, B0, A1, A1, B0, B1 });
				}
			}
		}
	};

	/** The section's vertices updated in place when their count is the same (the usual frame), made anew when it changed. */
	void Send(UProceduralMeshComponent* M, int32 Section, const FBuild& B)
	{
		const FProcMeshSection* Have = M->GetProcMeshSection(Section);
		static const TArray<FVector2D> NoUV;
		static const TArray<FColor> NoColor;
		static const TArray<FProcMeshTangent> NoTangent;
		if (Have && Have->ProcVertexBuffer.Num() == B.V.Num() && Have->ProcIndexBuffer.Num() == B.Tris.Num())
			M->UpdateMeshSection(Section, B.V, B.N, B.UV0, B.UV1, NoUV, NoUV, NoColor, NoTangent);
		else
			M->CreateMeshSection(Section, B.V, B.Tris, B.N, B.UV0, B.UV1, NoUV, NoUV, NoColor, NoTangent, false);
	}
}

void ASailingEnvironment::UpdateWaterspouts(const FVector& CameraPos)
{
	using namespace SailingSpoutVisuals;
	using namespace Sailing;
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM) return;
	// -SailingNoWaterspoutLook: the spouts' air and wind map stay, nothing drawn (comparisons, the cost on the bench).
	static SailingArgs::FCachedFlag NoLookArg(TEXT("SailingNoWaterspoutLook"));
	const FWaterspoutField& Field = GM->GetWaterspouts();
	const bool bOff = NoLookArg.Get() || !SpoutMaterial;
	if (Field.Num == 0 && SpoutMeshes.Num() == 0) return;
	const double Now = GM->GetSimTime();
	const FVector2D Cam = SailingFrame::ToMap(GetWorld(), CameraPos);
	const bool bMedium = USailingSettings::Get()->Quality <= ESailingQuality::Medium;
	static FBuild B;
	for (int32 I = 0; I < FWaterspoutField::kMax; ++I)
	{
		const bool bHas = !bOff && I < Field.Num && Field.Spouts[I].Alive(Now);
		if (!bHas)
		{
			if (SpoutMeshes.IsValidIndex(I) && SpoutMeshes[I]) SpoutMeshes[I]->SetVisibility(false);
			continue;
		}
		const FWaterspout& S = Field.Spouts[I];
		const Vec3 Foot = S.FootAt(Now);
		const double Dist = FMath::Sqrt(FMath::Square(Foot.X - Cam.X) + FMath::Square(Foot.Y - Cam.Y));
		const double Tip = S.FunnelTipS(Now);
		const double Ring = S.SprayRing(Now);
		if (Dist > kDrawKm * 1000.0 || (Tip >= 0.999 && Ring <= 0.0))
		{
			if (SpoutMeshes.IsValidIndex(I) && SpoutMeshes[I]) SpoutMeshes[I]->SetVisibility(false);
			continue;
		}
		while (SpoutMeshes.Num() <= I) SpoutMeshes.Add(nullptr);
		UProceduralMeshComponent* M = SpoutMeshes[I];
		if (!M)
		{
			M = NewObject<UProceduralMeshComponent>(this, *FString::Printf(TEXT("Waterspout%d"), I));
			M->SetupAttachment(RootComponent);
			M->SetUsingAbsoluteLocation(true);
			M->SetUsingAbsoluteRotation(true);
			M->SetUsingAbsoluteScale(true);
			M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			M->SetCastShadow(false);
			M->TranslucencySortPriority = 0;   // the storm briefs' draw order: with the curtains, rain wall and spray (scud -1)
			M->bVisibleInRayTracing = false;
			M->SetAffectDistanceFieldLighting(false);
			M->bAffectDynamicIndirectLighting = false;
			M->bUseAsyncCooking = true;
			M->RegisterComponent();
			SpoutMeshes[I] = M;
		}
		M->SetVisibility(true);
		// Relative to the foot (cm), so the vertices stay small; the component sits at the foot.
		const FVector Origin = SailingFrame::FromMapCm(GetWorld(), FVector(Foot.X, Foot.Y, 0.0) * CmPerMeter);
		M->SetWorldLocation(Origin);
		const double H = S.CloudBaseM;
		const bool bFar = Dist > kFarM;
		const int32 Rings = bFar ? kRingsFar : kRingsNear, Sides = bFar || bMedium ? kSidesFar : kSidesNear;
		const double Unravel = S.Unravel(Now);
		const double Age = Now - S.StartTime;
		// Section 0: the funnel, from its tip (lowering from the cloud as it forms) to the cloud base, round its bent axis;
		// unravelling, the rope wriggles (two slow waves along it, growing with the decay).
		B.Reset();
		if (Tip < 0.999)
		{
			B.Tube(Rings, Sides, S.Spin, S.Seed, [&](int32 K, FVector& C, double& R, double& A, double& Sh)
			{
				Sh = Tip + (1.0 - Tip) * (double(K) / (Rings - 1));
				const Vec3 Ax = S.AxisAt(Sh * H, Now);
				const double Wig = Unravel * 0.5 * S.CoreRadius * (1.0 + 4.0 * Sh);
				const double Wx = Wig * FMath::Sin(Sh * 11.0 + 0.2 * Age + 6.0 * S.Seed), Wy = Wig * FMath::Sin(Sh * 7.0 + 0.13 * Age + 2.0);
				C = FVector(Ax.X - Foot.X + Wx, Ax.Y - Foot.Y + Wy, Sh * H) * CmPerMeter;
				R = S.FunnelRadiusAt(Sh, Now) * CmPerMeter;
				A = S.FunnelOpacityAt(Sh, Now);
			});
			Send(M, 0, B);
			if (M->GetMaterial(0) != SpoutMaterial) M->SetMaterial(0, SpoutMaterial);
		}
		else if (M->GetNumSections() > 0)
		{
			M->ClearMeshSection(0);
		}
		// Section 1: the spray skirt at the foot: a flared ring of spray, densest at the water (M_Waterspout's Skirt = 1).
		const double RingR = S.SprayRingRadius(Now), RingH = S.SprayRingHeight(Now);
		B.Reset();
		if (Ring > 0.0 && RingH > 0.5)
		{
			B.Tube(kSkirtRings, Sides, S.Spin, S.Seed, [&](int32 K, FVector& C, double& R, double& A, double& Sh)
			{
				Sh = double(K) / (kSkirtRings - 1);
				C = FVector(0.0, 0.0, Sh * RingH) * CmPerMeter;
				// From 60% of its radius at the water to 125% at its top: spray thrown outward and up.
				R = RingR * (0.6 + 0.65 * FMath::Sqrt(Sh)) * CmPerMeter;
				A = Ring * (1.0 - Sh * Sh);
			});
			Send(M, 1, B);
			if (!Cast<UMaterialInstanceDynamic>(M->GetMaterial(1)))
			{
				UMaterialInstanceDynamic* Skirt = UMaterialInstanceDynamic::Create(SpoutMaterial, M);
				Skirt->SetScalarParameterValue(TEXT("Skirt"), 1.f);
				M->SetMaterial(1, Skirt);
			}
		}
		else if (M->GetNumSections() > 1)
		{
			M->ClearMeshSection(1);
		}
	}
}

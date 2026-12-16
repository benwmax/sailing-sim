// docs/waterspouts/ (storm plan O9): the waterspouts' funnels and spray skirts. The spouts themselves (where, how strong, what
// stage) are the game mode's (Waterspout.h, on the sim clock); this draws each as a procedural tube round its bent axis,
// rebuilt every frame (40 rings x 20 sides near, half that far: about 1,000 vertices a spout, three at most), plus a short
// flared skirt of spray at its foot, both in M_Waterspout (lit translucent, no shadow, not in ray tracing or distance
// fields). The shape comes from FWaterspout::FunnelRadiusAt/FunnelOpacityAt/SprayRingRadius so tests hold it; the material
// makes it see-through in the middle and denser at its edges, with spiral streaks turning with the spout's spin.
// First stages and decay (Dec 18 storm extra): the shape by stage comes from WaterspoutLook.h (a funnel stub and a low spray
// smoke while it forms, a thinning, leaning, S-bent rope that draws up into the cloud as it dies); -SailingSpoutLook=k=v,...
// sets its values, -SailingClassicWaterspout draws main's (#906) shape for pairs.
#include "SailingEnvironment.h"
#include "WaterspoutLookArgs.h"
#include "SailingGameMode.h"
#include "SailingFrame.h"
#include "SailingSettings.h"
#include "BenchRunner.h"
#include "SailingSim.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"


namespace SailingSpoutLookArgs
{
	const Sailing::FWaterspoutLook* Get()
	{
		static SailingArgs::FOnce Once;
		static Sailing::FWaterspoutLook Look;
		static bool bClassic = false;
		if (Once.Take())
		{
			Look = Sailing::FWaterspoutLook();
			bClassic = FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicWaterspout"));
			if (FParse::Param(SailingArgs::Dev(), TEXT("SailingSoftWaterspout")))
			{
				Look.BelowNormal = 0.7;
				Look.BelowOpacity = 1.2;
				Look.BelowMelt = Look.BelowKeepMature = 1.0;
			}
			FString Arg;
			int Rejected = 0;
			if (SailingArgs::LastValue(SailingArgs::Dev(), TEXT("SailingSpoutLook="), Arg)) Look.Parse(TCHAR_TO_ANSI(*Arg), Rejected);
			char Line[512];
			Look.Describe(Line, sizeof(Line));
			SAIL_LOG(Display, TEXT("Waterspout look values%s: %s%s"), bClassic ? TEXT(" (unused: -SailingClassicWaterspout)") : TEXT(""),
				ANSI_TO_TCHAR(Line), Rejected > 0 ? *FString::Printf(TEXT(" (%d entries of -SailingSpoutLook not understood)"), Rejected) : TEXT(""));
		}
		return bClassic ? nullptr : &Look;
	}

	int32 DebugLevel()
	{
		static SailingArgs::FOnce Once;
		static int32 Level = 0;
		if (Once.Take())
		{
			Level = 0;
			if (FCString::Strifind(SailingArgs::Dev(), TEXT("SailingDebugWaterspout")))
			{
				Level = 1;
				FParse::Value(SailingArgs::Dev(), TEXT("SailingDebugWaterspout="), Level);
			}
		}
		return Level;
	}
}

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
		// Set by a ring's callback (zeroed before each): its normals turned this far toward this direction (the camera), so a
		// funnel seen from below shades flat instead of as a lit cylinder (WaterspoutLook's BelowNormal).
		FVector RingToward = FVector::ZeroVector;
		double RingTowardW = 0.0;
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
				RingToward = FVector::ZeroVector;
				RingTowardW = 0.0;
				Ring(K, C, R, A, S);
				const double Tw = FMath::Clamp(RingTowardW, 0.0, 1.0);
				for (int32 J = 0; J <= Sides; ++J)
				{
					const double Ang = 2.0 * PI * J / Sides;
					const FVector Out(FMath::Cos(Ang), FMath::Sin(Ang), 0.0);
					V.Add(C + Out * R);
					N.Add(Tw > 0.0 ? (Out * (1.0 - Tw) + RingToward * Tw).GetSafeNormal(UE_SMALL_NUMBER, Out) : Out);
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
	// -SailingDebugWaterspout: a line a spout every 5 s (where it is, its stage, whether it is drawn and where it lands on
	// screen), and the funnel drawn three times as dense, to tell "not drawn" from "drawn but not seen" in a still.
	// -SailingDebugWaterspout=2: the forming stub and smoke painted magenta, the water marks three times as strong, and the
	// line every second with the look's stage values.
	static SailingArgs::FCachedFlag DebugArg(TEXT("SailingDebugWaterspout"));
	const int32 DebugLevel = SailingSpoutLookArgs::DebugLevel();
	const FWaterspoutLook* Look = SailingSpoutLookArgs::Get();
	static double NextLog = 0.0;
	const bool bLog = DebugArg.Get() && (Now >= NextLog || Now < NextLog - 10.0);
	if (bLog) NextLog = Now + (DebugLevel >= 2 ? 1.0 : 5.0);
	const APlayerController* LogPC = bLog ? UGameplayStatics::GetPlayerController(this, 0) : nullptr;
	if (bLog)
	{
		SAIL_LOG(Display, TEXT("Waterspout look: %d spouts, camera at map %.0f,%.0f, material %s%s"), Field.Num, Cam.X, Cam.Y,
			SpoutMaterial ? *SpoutMaterial->GetName() : TEXT("MISSING"), NoLookArg.Get() ? TEXT(", hidden by -SailingNoWaterspoutLook") : TEXT(""));
	}
	for (int32 I = 0; I < FWaterspoutField::kMax; ++I)
	{
		if (bLog && I < Field.Num)
		{
			const FWaterspout& S = Field.Spouts[I];
			const Vec3 F = S.FootAt(Now);
			const FVector FootW = SailingFrame::FromMapCm(GetWorld(), FVector(F.X, F.Y, 0.0) * CmPerMeter);
			const FVector MidW = SailingFrame::FromMapCm(GetWorld(), FVector(F.X, F.Y, 0.3 * S.CloudBaseM) * CmPerMeter);
			FVector2D PxFoot(-1.0, -1.0), PxMid(-1.0, -1.0);
			const bool bFoot = LogPC && LogPC->ProjectWorldLocationToScreen(FootW, PxFoot);
			const bool bMid = LogPC && LogPC->ProjectWorldLocationToScreen(MidW, PxMid);
			SAIL_LOG(Display, TEXT("Waterspout look: spout %d foot at map %.0f,%.0f, %.0f m from the camera, alive %d, stage %d, age %.0f of %.0f s, tip %.2f, ring %.2f, opacity at 0.3 %.2f, radius at 0.3 %.1f m, mesh %s, foot %s %.0f,%.0f, 30%% up %s %.0f,%.0f"),
				I, F.X, F.Y, FMath::Sqrt(FMath::Square(F.X - Cam.X) + FMath::Square(F.Y - Cam.Y)), S.Alive(Now) ? 1 : 0, int32(S.StageAt(Now)),
				Now - S.StartTime, S.LifeSeconds, S.FunnelTipS(Now), S.SprayRing(Now), S.FunnelOpacityAt(0.3, Now), S.FunnelRadiusAt(0.3, Now),
				SpoutMeshes.IsValidIndex(I) && SpoutMeshes[I] ? (SpoutMeshes[I]->IsVisible() ? TEXT("shown") : TEXT("hidden")) : TEXT("none yet"),
				bFoot ? TEXT("on") : TEXT("off"), PxFoot.X, PxFoot.Y, bMid ? TEXT("on") : TEXT("off"), PxMid.X, PxMid.Y);
			if (Look)
			{
				double SkS = 0.0, SkR = 0.0, SkH = 0.0;
				SpoutLook::Skirt(S, *Look, Now, SkS, SkR, SkH);
				const Vec3 TopOff = SpoutLook::AxisOffsetAt(S, *Look, 1.0, Now);
				SAIL_LOG(Display, TEXT("Waterspout look: spout %d life %.3f, tip %.3f (stub %.2f), radius at 0.5 %.1f m, opacity at 0.5 %.2f, lean %.1f deg, decay %.2f, end %.2f, skirt %.2f %.1f m wide %.1f m high, marks %.2f"),
					I, S.LifeFrac(Now), SpoutLook::TipS(S, *Look, Now), SpoutLook::StubLength(S, *Look, Now), SpoutLook::RadiusAt(S, *Look, 0.5, Now),
					SpoutLook::OpacityAt(S, *Look, 0.5, Now), FMath::RadiansToDegrees(FMath::Atan2(FMath::Sqrt(TopOff.X * TopOff.X + TopOff.Y * TopOff.Y), S.CloudBaseM)),
					SpoutLook::DecayPhase(S, *Look, Now), SpoutLook::EndPhase(S, *Look, Now), SkS, 2.0 * SkR, SkH, SpoutLook::MarkWeight(S, Now));
			}
		}
		const bool bHas = !bOff && I < Field.Num && Field.Spouts[I].Alive(Now);
		if (!bHas)
		{
			if (SpoutMeshes.IsValidIndex(I) && SpoutMeshes[I]) SpoutMeshes[I]->SetVisibility(false);
			continue;
		}
		const FWaterspout& S = Field.Spouts[I];
		const Vec3 Foot = S.FootAt(Now);
		const double Dist = FMath::Sqrt(FMath::Square(Foot.X - Cam.X) + FMath::Square(Foot.Y - Cam.Y));
		const double Tip = Look ? SpoutLook::TipS(S, *Look, Now) : S.FunnelTipS(Now);
		double Ring = 0.0, RingR = 0.0, RingH = 0.0;
		if (Look) SpoutLook::Skirt(S, *Look, Now, Ring, RingR, RingH);
		else
		{
			Ring = S.SprayRing(Now);
			RingR = S.SprayRingRadius(Now);
			RingH = S.SprayRingHeight(Now);
		}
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
		// Main's wriggle grows with its unravelling; the look's with its decay.
		const double Unravel = Look ? FMath::SmoothStep(0.0, 1.0, SpoutLook::DecayPhase(S, *Look, Now)) : S.Unravel(Now);
		const double Age = Now - S.StartTime;
		// Metres per pixel at a metre's distance (the view's width): far off, the rope is held at 1.5 px wide and fades by as
		// much instead of thinning to a broken hairline (the Mac, Dec 8: at 6 km its lower half drew as a dashed line).
		double MPerPxPerM = 0.0;
		if (const APlayerCameraManager* PCM = UGameplayStatics::GetPlayerCameraManager(this, 0))
		{
			FVector2D VS(0.0, 0.0);
			if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(VS);
			if (VS.X > 1.0) MPerPxPerM = 2.0 * FMath::Tan(FMath::DegreesToRadians(0.5 * PCM->GetFOVAngle())) / VS.X;
		}
		// Section 0: the funnel, from its tip (lowering from the cloud as it forms) to the cloud base, round its bent axis;
		// unravelling, the rope wriggles (two slow waves along it, growing with the decay).
		B.Reset();
		if (Tip < 0.999)
		{
			B.Tube(Rings, Sides, S.Spin, S.Seed, [&](int32 K, FVector& C, double& R, double& A, double& Sh)
			{
				Sh = Tip + (1.0 - Tip) * (double(K) / (Rings - 1));
				const Vec3 Off = Look ? SpoutLook::AxisOffsetAt(S, *Look, Sh, Now) : S.AxisAt(Sh * H, Now) - Foot;
				const double Wig = Unravel * 0.5 * S.CoreRadius * (1.0 + 4.0 * Sh);
				const double Wx = Wig * FMath::Sin(Sh * 11.0 + 0.2 * Age + 6.0 * S.Seed), Wy = Wig * FMath::Sin(Sh * 7.0 + 0.13 * Age + 2.0);
				C = FVector(Off.X + Wx, Off.Y + Wy, Sh * H) * CmPerMeter;
				R = (Look ? SpoutLook::RadiusAt(S, *Look, Sh, Now) : S.FunnelRadiusAt(Sh, Now)) * CmPerMeter;
				// Seen from below: how far the camera looks up at this ring (its weight fades in between BelowFromDeg and
				// BelowToDeg, so a level view is unchanged).
				double Below = 0.0;
				if (Look && (Look->BelowNormal > 0.0 || Look->BelowMelt > 0.0 || Look->BelowOpacity != 1.0))
				{
					const FVector ToCam = CameraPos - (Origin + C);
					const double Elev = FMath::RadiansToDegrees(FMath::Atan2(-ToCam.Z, FMath::Max(ToCam.Size2D(), 1.0)));
					Below = SpoutLook::BelowWeight(*Look, Elev);
					B.RingToward = ToCam.GetSafeNormal();
					B.RingTowardW = Look->BelowNormal * Below;
				}
				A = Look ? SpoutLook::OpacityAt(S, *Look, Sh, Now, Below) : S.FunnelOpacityAt(Sh, Now);
				const double MinR = 0.75 * MPerPxPerM * FVector::Dist(Origin + C, CameraPos);   // cm: 0.75 px at its distance
				if (R > 0.0 && R < MinR) { A *= R / MinR; R = MinR; }
			});
			Send(M, 0, B);
			if (DebugArg.Get())
			{
				if (!Cast<UMaterialInstanceDynamic>(M->GetMaterial(0)))
				{
					UMaterialInstanceDynamic* Dense = UMaterialInstanceDynamic::Create(SpoutMaterial, M);
					Dense->SetScalarParameterValue(TEXT("Density"), 2.1f);
					M->SetMaterial(0, Dense);
				}
				// Level 2: the stub painted while it forms (before the funnel nears the water), the funnel's own grey after.
				if (UMaterialInstanceDynamic* Dense = Cast<UMaterialInstanceDynamic>(M->GetMaterial(0)); Dense && DebugLevel >= 2 && Look)
				{
					const bool bForming = S.LifeFrac(Now) < FWaterspout::kSprayAt;
					Dense->SetVectorParameterValue(TEXT("FunnelColor"), bForming ? FLinearColor(1.f, 0.f, 1.f, 1.f) : FLinearColor(0.62f, 0.64f, 0.68f, 1.f));
				}
			}
			else if (M->GetMaterial(0) != SpoutMaterial) M->SetMaterial(0, SpoutMaterial);
		}
		else if (M->GetNumSections() > 0)
		{
			M->ClearMeshSection(0);
		}
		// Section 1: the spray skirt at the foot: a flared ring of spray, densest at the water (M_Waterspout's Skirt = 1); with
		// the look, first the forming smoke, a few metres high. Far off it is held 2 px tall and fades by as much (at 2 km a
		// 4 m smoke is about 2 px on a 1080p screen).
		B.Reset();
		if (Look && RingH > 0.0 && MPerPxPerM > 0.0)
		{
			const double MinH = 2.0 * MPerPxPerM * FVector::Dist(Origin, CameraPos) / CmPerMeter;
			if (RingH < MinH) { Ring *= RingH / MinH; RingH = MinH; }
		}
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
			if (DebugLevel >= 2 && Look)
			{
				if (UMaterialInstanceDynamic* Skirt = Cast<UMaterialInstanceDynamic>(M->GetMaterial(1)))
				{
					const bool bSmoke = S.LifeFrac(Now) < FWaterspout::kSprayAt - 0.02;
					Skirt->SetVectorParameterValue(TEXT("SprayColor"), bSmoke ? FLinearColor(1.f, 0.f, 1.f, 1.f) : FLinearColor(0.86f, 0.88f, 0.9f, 1.f));
				}
			}
		}
		else if (M->GetNumSections() > 1)
		{
			M->ClearMeshSection(1);
		}
	}
}

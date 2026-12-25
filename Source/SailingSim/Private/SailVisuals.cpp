// Visual V3: the sails as cloth and the telltales as ribbons (the cloth itself is SailCloth.cpp).
#include "SailboatPawn.h"
#include "SailingSim.h"
#include "SailingSettings.h"
#include "SailingFrame.h"
#include "SailingGameMode.h"
#include "WaterSurface.h"
#include "Waves.h"
#include "GaleSpray.h"
#include "ProceduralMeshComponent.h"
#include "BenchRunner.h"
#include "Async/ParallelFor.h"
#include "CrewPose.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Misc/App.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"

using namespace Sailing;

double ASailboatPawn::ClothCpuSeconds = 0.0;
double ASailboatPawn::WrinkleCpuSeconds = 0.0;

namespace
{
	// The clips and their reinforcement tabs share the same luff stations.
	void UpdateJibHanks(UProceduralMeshComponent& Mesh, const FSailCloth& Cloth, UMaterialInterface* Metal,
		const FVector& Tack, const FVector& Hounds, int32 Count)
	{
		constexpr int32 Around = 12, Sides = 6;
		const int32 VertCount = Count * 2 * Around * Sides;
		const FProcMeshSection* Section = Mesh.GetProcMeshSection(1);
		const bool bCreate = !Section || Section->ProcVertexBuffer.Num() != VertCount;
		TArray<FVector> Verts, Normals;
		TArray<int32> Indices;
		TArray<FColor> Colors;
		Verts.Reserve(VertCount);
		Normals.Reserve(VertCount);
		if (bCreate)
		{
			Indices.Reserve(6 * VertCount);
			Colors.Init(FColor(0, 255, 0), VertCount); // green selects bronze in M_RigWire
		}
		const FVector Up = (Hounds - Tack).GetSafeNormal();
		for (int32 I = 1; I <= Count; ++I)
		{
			const float V = float(I) / (Count + 1);
			const FVector Luff = Cloth.PointAt(0.f, V);
			// The planform's luff and the model's wire have different endpoints.
			// Span the actual gap to the wire as the mast bends and the jib tacks.
			const FVector Stay = Tack + FVector::DotProduct(Luff - Tack, Up) * Up;
			const FVector Eye = Luff + 1.9 * Cloth.ChordTangentAt(0.f, V);
			const FVector Side = FVector::CrossProduct(Up, Eye - Stay).GetSafeNormal();
			const FVector Aft = FVector::CrossProduct(Side, Up);
			const double HalfSpan = 0.5 * FVector::DotProduct(Eye - Stay, Aft);
			// Elliptical jaws enclose the stay and fold back over the luff tape.
			// A smaller collar wraps the upper end of the pin.
			for (int32 Part = 0; Part < 2; ++Part)
			{
				const int32 Base = Verts.Num();
				const FVector Center = Stay + (Part ? Up * 0.46 : Aft * HalfSpan);
				const double Major = Part ? 0.61 : HalfSpan + 0.72, Minor = Part ? 0.61 : 0.96;
				for (int32 J = 0; J < Around; ++J)
				{
					const double A = 2.0 * PI * J / Around;
					const FVector P = Center + Major * FMath::Cos(A) * Aft + Minor * FMath::Sin(A) * Side;
					const FVector Out = (Minor * FMath::Cos(A) * Aft + Major * FMath::Sin(A) * Side).GetSafeNormal();
					for (int32 K = 0; K < Sides; ++K)
					{
						const double B = 2.0 * PI * K / Sides;
						const FVector N = Out * FMath::Cos(B) + Up * FMath::Sin(B);
						Verts.Add(P + N * (Part ? 0.24 : 0.35));
						Normals.Add(N);
						if (!bCreate) continue;
						const int32 A0 = Base + J * Sides, B0 = Base + (J + 1) % Around * Sides;
						const int32 Next = (K + 1) % Sides;
						Indices.Append({ A0 + K, A0 + Next, B0 + Next, A0 + K, B0 + Next, B0 + K });
					}
				}
			}
		}
		if (bCreate)
		{
			Mesh.CreateMeshSection(1, Verts, Indices, Normals, TArray<FVector2D>(), Colors, TArray<FProcMeshTangent>(), false);
			Mesh.SetMaterial(1, Metal);
		}
		else Mesh.UpdateMeshSection(1, Verts, Normals, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>());
	}

	/**
	 * docs/sail-shadow-steps/: the sails are drawn on a grid three times finer than the cloth's (FSailCloth::Rows x Cols,
	 * about 30 cm a cell on a J/22's spinnaker). Each of the cloth's cells is a flat facet, so a shadow grazing the curved
	 * sail (its own far half, the main's on the spinnaker) fell on whole facets: an edge in steps along the grid, which no
	 * shadow resolution changes (the shadow terminator). The positions between the cloth's are Catmull-Rom (the surface
	 * curves between them; bilinear points would stay on the old facets), the normals, tangents and UVs bilinear. The cloth,
	 * its telltales and its clew stay on the cloth's own grid.
	 */
	constexpr int32 SailRenderSub = 3;
	constexpr int32 SailRenderRows = (FSailCloth::Rows - 1) * SailRenderSub + 1;
	constexpr int32 SailRenderCols = (FSailCloth::Cols - 1) * SailRenderSub + 1;

	template <typename T> T CatmullRom(const T& P0, const T& P1, const T& P2, const T& P3, float t)
	{
		const float t2 = t * t, t3 = t2 * t;
		return (P1 * 2.f + (P2 - P0) * t + (P0 * 2.f - P1 * 5.f + P2 * 4.f - P3) * t2 + (P1 * 3.f - P0 - P2 * 3.f + P3) * t3) * 0.5f;
	}

	/** Where on the cloth's grid a render vertex falls: the cell (R, C) and the fractions in it. */
	void SailRenderCell(int32 Rr, int32 Rc, int32& R, int32& C, float& Tr, float& Tc)
	{
		R = FMath::Min(Rr / SailRenderSub, FSailCloth::Rows - 2);
		C = FMath::Min(Rc / SailRenderSub, FSailCloth::Cols - 2);
		Tr = float(Rr - R * SailRenderSub) / SailRenderSub;
		Tc = float(Rc - C * SailRenderSub) / SailRenderSub;
	}

	template <typename T> T SailBilinear(const TArray<T>& G, int32 R, int32 C, float Tr, float Tc)
	{
		auto At = [&](int32 Ri, int32 Ci) -> const T& { return G[Ri * FSailCloth::Cols + Ci]; };
		return (At(R, C) * (1.f - Tc) + At(R, C + 1) * Tc) * (1.f - Tr) + (At(R + 1, C) * (1.f - Tc) + At(R + 1, C + 1) * Tc) * Tr;
	}

	template <typename T> void RefineSailUV(const TArray<T>& G, TArray<T>& Out);

	/**
	 * Ultra audit item 5: the wrinkles (FSailWrinkles) on the render grid, each vertex moved along its normal, and the
	 * normals taken again from the wrinkled surface so the light catches them. docs/sail-wrinkles-cost/: the fixed part is
	 * kept in the cloth's FSailWrinkleCache and only the vertices a wrinkle can reach are visited.
	 */
	void WrinkleSail(const FSailCloth& Cloth, const FSailWrinkles& W, TArray<FVector>& Pos, TArray<FVector>& Normals)
	{
		if (!W.bOn) return;
		FSailWrinkleCache& Cache = Cloth.Wrinkles;
		if (!Cache.IsBuilt())
		{
			TArray<FVector2D> UV;
			RefineSailUV(Cloth.UV0(), UV);
			TArray<FVector4f> Grid;
			Grid.SetNumUninitialized(UV.Num());
			for (int32 Rr = 0; Rr < SailRenderRows; ++Rr)
			{
				for (int32 Rc = 0; Rc < SailRenderCols; ++Rc)
				{
					// The cell here: its steps along the chord and up the sail.
					const FVector2D& U0 = UV[Rr * SailRenderCols + Rc];
					const double Du = 0.5 * (FVector2D::Distance(U0, UV[Rr * SailRenderCols + FMath::Min(Rc + 1, SailRenderCols - 1)]) + FVector2D::Distance(U0, UV[Rr * SailRenderCols + FMath::Max(Rc - 1, 0)]));
					const double Dv = 0.5 * (FVector2D::Distance(U0, UV[FMath::Min(Rr + 1, SailRenderRows - 1) * SailRenderCols + Rc]) + FVector2D::Distance(U0, UV[FMath::Max(Rr - 1, 0) * SailRenderCols + Rc]));
					Grid[Rr * SailRenderCols + Rc] = FVector4f(float(U0.X), float(U0.Y), float(Du), float(Dv));
				}
			}
			Cache.Build(W, Grid, SailRenderRows, SailRenderCols);
		}
		const uint8 WrinkleKinds = Cache.Offsets(W);
		if (!WrinkleKinds) return;
		// The wrinkles' own turn of the normal (the wrinkled surface's against the same surface unwrinkled, both by central
		// differences) added to the cloth's normals: no seam where the wrinkles end. Only vertices with a moved neighbour can
		// turn (elsewhere both are the same numbers), so the smooth ones are taken first, at the Near vertices alone.
		auto FdNormal = [&Pos](int32 I)
		{
			const int32 Rr = I / SailRenderCols, Rc = I % SailRenderCols;
			const FVector Du = Pos[Rr * SailRenderCols + FMath::Min(Rc + 1, SailRenderCols - 1)] - Pos[Rr * SailRenderCols + FMath::Max(Rc - 1, 0)];
			const FVector Dv = Pos[FMath::Min(Rr + 1, SailRenderRows - 1) * SailRenderCols + Rc] - Pos[FMath::Max(Rr - 1, 0) * SailRenderCols + Rc];
			return FVector::CrossProduct(Du, Dv).GetSafeNormal();
		};
		const TArray<FSailWrinkleCache::FNear>& Near = Cache.Near;
		TArray<FVector>& Smooth = Cache.SmoothNormal;
		Smooth.SetNumUninitialized(Near.Num());
		for (int32 K = 0; K < Near.Num(); ++K)
		{
			if (Near[K].Bits & WrinkleKinds) Smooth[K] = FdNormal(Near[K].I);
		}
		bool bAny = false;
		for (int32 I = 0; I < Cache.NumVerts; ++I)
		{
			const float Cm = float(Cache.Offset[I] * Sailing::CmPerMeter);
			if (Cm == 0.f) continue;
			Pos[I] += Normals[I] * Cm;
			bAny = true;
		}
		if (!bAny) return;
		for (int32 K = 0; K < Near.Num(); ++K)
		{
			if (!(Near[K].Bits & WrinkleKinds)) continue;
			const int32 I = Near[K].I;
			FVector Nw = FdNormal(I), Ns = Smooth[K];
			if (Nw == Ns || Nw.IsNearlyZero() || Ns.IsNearlyZero()) continue; // (no neighbour moved: as the old pass left it)
			if (FVector::DotProduct(Ns, Normals[I]) < 0.f) { Nw = -Nw; Ns = -Ns; }
			Normals[I] = (Normals[I] + (Nw - Ns)).GetSafeNormal();
		}
	}

	/**
	 * The render grid from the cloth's. docs/sail-wrinkles-cost/: the Catmull-Rom is done in two passes, along each of the
	 * cloth's rows at every render column first (RowCurve), then up the render rows through those: the old SailCubic's exact sums (git history)
	 * (the same four row curves, the same clamps), about a quarter of its work.
	 */
	void RefineSail(const FSailCloth& Cloth, const TArray<FVector>& Normals, const TArray<FProcMeshTangent>& Tangents,
		TArray<FVector>& OutPos, TArray<FVector>& OutNormals, TArray<FProcMeshTangent>& OutTangents, TArray<FVector>& RowCurve, TArray<FVector>& TanX)
	{
		const int32 N = SailRenderRows * SailRenderCols;
		OutPos.SetNumUninitialized(N);
		OutNormals.SetNumUninitialized(N);
		OutTangents.SetNumUninitialized(N);
		const TArray<FVector>& P = Cloth.Positions();
		TanX.SetNumUninitialized(Tangents.Num());
		for (int32 I = 0; I < Tangents.Num(); ++I) TanX[I] = Tangents[I].TangentX;
		RowCurve.SetNumUninitialized(FSailCloth::Rows * SailRenderCols);
		for (int32 Rc = 0; Rc < SailRenderCols; ++Rc)
		{
			int32 R, C;
			float Tr, Tc;
			SailRenderCell(0, Rc, R, C, Tr, Tc);
			auto At = [&P](int32 Ri, int32 Ci) -> const FVector& { return P[Ri * FSailCloth::Cols + FMath::Clamp(Ci, 0, FSailCloth::Cols - 1)]; };
			for (int32 Ri = 0; Ri < FSailCloth::Rows; ++Ri)
			{
				RowCurve[Ri * SailRenderCols + Rc] = CatmullRom(At(Ri, C - 1), At(Ri, C), At(Ri, C + 1), At(Ri, C + 2), Tc);
			}
		}
		for (int32 Rr = 0; Rr < SailRenderRows; ++Rr)
		{
			int32 R, C;
			float Tr, Tc;
			SailRenderCell(Rr, 0, R, C, Tr, Tc);
			const FVector* H0 = &RowCurve[FMath::Max(R - 1, 0) * SailRenderCols];
			const FVector* H1 = &RowCurve[R * SailRenderCols];
			const FVector* H2 = &RowCurve[(R + 1) * SailRenderCols];
			const FVector* H3 = &RowCurve[FMath::Min(R + 2, FSailCloth::Rows - 1) * SailRenderCols];
			for (int32 Rc = 0; Rc < SailRenderCols; ++Rc)
			{
				SailRenderCell(Rr, Rc, R, C, Tr, Tc);
				const int32 I = Rr * SailRenderCols + Rc;
				OutPos[I] = CatmullRom(H0[Rc], H1[Rc], H2[Rc], H3[Rc], Tr);
				OutNormals[I] = SailBilinear(Normals, R, C, Tr, Tc).GetSafeNormal();
				OutTangents[I] = FProcMeshTangent(SailBilinear(TanX, R, C, Tr, Tc).GetSafeNormal(), Tangents[R * FSailCloth::Cols + C].bFlipTangentY);
			}
		}
	}

	template <typename T> void RefineSailUV(const TArray<T>& G, TArray<T>& Out)
	{
		Out.SetNumUninitialized(SailRenderRows * SailRenderCols);
		for (int32 Rr = 0; Rr < SailRenderRows; ++Rr)
		{
			for (int32 Rc = 0; Rc < SailRenderCols; ++Rc)
			{
				int32 R, C;
				float Tr, Tc;
				SailRenderCell(Rr, Rc, R, C, Tr, Tc);
				Out[Rr * SailRenderCols + Rc] = SailBilinear(G, R, C, Tr, Tc);
			}
		}
	}

	/** FSailCloth::Triangles' winding on the render grid (its front face to starboard: M_SailCloth's TwoSidedSign). */
	void SailRenderTriangles(TArray<int32>& Out)
	{
		Out.Reset();
		for (int32 R = 0; R < SailRenderRows - 1; ++R)
		{
			for (int32 C = 0; C < SailRenderCols - 1; ++C)
			{
				const int32 A = R * SailRenderCols + C, B = A + 1, D = A + SailRenderCols, E = D + 1;
				Out.Append({ A, D, B, B, D, E });
			}
		}
	}
}

void ASailboatPawn::UpdateSailCloth(UProceduralMeshComponent* Mesh, FSailCloth& Cloth, const FSailGeometry& Geo, ESailKind Kind,
	const FSailStripState* Strips, int32 Side, float DeltaSeconds)
{
	const FSailUpdate One{ Mesh, &Cloth, Strips, Side };
	UpdateSailCloths(MakeArrayView(&One, 1), DeltaSeconds);
}

void ASailboatPawn::UpdateSailCloths(TArrayView<const FSailUpdate> Sails, float DeltaSeconds)
{
	// docs/sail-parallel/: each sail's cloth step, normals, tangents and render grid touch only its own FSailCloth and the
	// inputs read here, so the sails run on the task graph side by side; only the meshes' updates stay on the game thread.
	// Run one after another on the game thread they cost about 1.2 ms a frame on the Mac (main, jib and spinnaker).
	FSailClothDrive Drive;
	Drive.DeltaSeconds = DeltaSeconds;
	Drive.Time = VisualTime;
	Drive.ApparentWindKnots = float(Boat.GetTelemetry().ApparentWindSpeed / kKnot);
	Drive.Cunningham = float(Controls.Cunningham);
	// docs/gale-spray/ (O8): past 24 kn of apparent wind a slack sail flogs harder (same 4 Hz beat), at sea (SailingGaleSpray::FlogFor).
	if (const ASailingGameMode* FlogGM = GetWorld()->GetAuthGameMode<ASailingGameMode>())
	{
		Drive.bGaleFlog = SailingGaleSpray::On() && FlogGM->GetLake().bOcean;
	}
	Drive.GravityBody = BoatRoot->GetComponentTransform().InverseTransformVectorNoScale(FVector(0.f, 0.f, -1.f));
	// Low draws the physics shape directly; Medium and High run the cloth (and traffic boats in the distance don't).
	Drive.bSimulate = USailingSettings::Get()->Quality != ESailingQuality::Low && !bTrafficBoat;
	// Drawn on the finer render grid (above); -SailingClassicSailGrid draws the cloth's own grid (compare).
	static SailingArgs::FCachedFlag ClassicGridArg(TEXT("SailingClassicSailGrid"));
	const bool bClassicGrid = ClassicGridArg.Get();
	// Ultra audit item 5: -SailingNoSailWrinkles draws the sails smooth (compare).
	static SailingArgs::FCachedFlag NoWrinklesArg(TEXT("SailingNoSailWrinkles"));
	// (High and Ultra: millimetre wrinkles are lost at Medium's resolution, and the frame there is the tightest.)
	const bool bNoWrinkles = NoWrinklesArg.Get() || USailingSettings::Get()->Quality < ESailingQuality::High;
	// docs/sail-wrinkles-cost/: each sail's arrays are its cloth's, kept between frames (FSailCloth::FRenderScratch).
	struct FWork { bool bWrinkle = false; double WrinkleSeconds = 0.0; };
	TArray<FWork, TInlineAllocator<3>> Work;
	Work.SetNum(Sails.Num());
	// docs/sail-wrinkles-cost/: the wrinkles only where they can show: a sail drawn in the last moments, and near enough that
	// a 20 cm wrinkle (about the shortest the render grid keeps) spans a pixel or more (on again at 1.2 px, so a sail at the
	// edge doesn't flicker between the two). Off screen or far off, the sail is drawn smooth, as it would look there anyway.
	// Automation (no renderer, no player: SailingSim.Visual.SailShrouds checks the wrinkles against the wires) always wrinkles.
	if (!bNoWrinkles && !bClassicGrid)
	{
		const bool bAlways = GIsAutomationTesting || !FApp::CanEverRender();
		FVector Eye = FVector::ZeroVector;
		float PxAngle = 0.f;
		const APlayerController* ViewPC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
		if (ViewPC && ViewPC->PlayerCameraManager && GEngine && GEngine->GameViewport)
		{
			FVector2D ViewSize;
			GEngine->GameViewport->GetViewportSize(ViewSize);
			PxAngle = 2.f * FMath::Tan(FMath::DegreesToRadians(ViewPC->PlayerCameraManager->GetFOVAngle() * 0.5f)) / FMath::Max(ViewSize.X, 1.0);
			Eye = ViewPC->PlayerCameraManager->GetCameraLocation();
		}
		constexpr float kWrinkleCm = 20.f, kOffPx = 1.f, kOnPx = 1.2f;
		for (int32 K = 0; K < Sails.Num(); ++K)
		{
			const UProceduralMeshComponent* Mesh = Sails[K].Mesh;
			FSailWrinkleCache& Cache = Sails[K].Cloth->Wrinkles;
			bool bShow = bAlways || (Mesh && Mesh->WasRecentlyRendered(0.25f));
			if (!bAlways && bShow && PxAngle > 0.f)
			{
				const float Dist = FMath::Max(float(FVector::Dist(Eye, Mesh->Bounds.Origin) - Mesh->Bounds.SphereRadius), 0.f);
				const float Px = kWrinkleCm / FMath::Max(Dist * PxAngle, 1e-6f);
				bShow = Px >= (Cache.bShownLast ? kOffPx : kOnPx);
			}
			Cache.bShownLast = bShow;
			Work[K].bWrinkle = bShow;
		}
	}
	for (const FSailUpdate& U : Sails)
	{
		if (U.Cloth->IsValid()) U.Cloth->SetObstacles(bJibInsideShrouds && U.Cloth->GetKind() == ESailKind::Jib ? JibSailObstacles : SailObstacles);
		if (U.Cloth->IsValid() && U.Cloth->GetKind() == ESailKind::Jib)
		{
			// The deck and cabin top under the jib (a genoa's foot over the trunk through a tack), for this boat and model.
			const Sailing::FBoatConfig& FloorCfg = Boat.GetConfig();
			const uint64 Key = (uint64(FloorCfg.Type) + 1) * 2 + (bModelTravelerBridge ? 1 : 0);
			if (U.Cloth->GetFloorKey() != Key)
			{
				double Top = -1e9;
				for (const Sailing::FHullShape& H : FloorCfg.Hulls) Top = FMath::Max(Top, H.SheerZ + H.SheerRise);
				FCrewCabinTrunk Trunk;
				if (CrewCabinTrunk(FloorCfg, Trunk, bModelTravelerBridge)) Top += Trunk.Height;
				Top += 0.5;   // (deck crowns, a coachroof's camber and crown: only a bound for the test)
				U.Cloth->SetFloor([Cfg = FloorCfg, bBridge = bModelTravelerBridge](double X, double Y)
					{ return CrewFloorZ(Cfg, X / Sailing::CmPerMeter, Y / Sailing::CmPerMeter, bBridge) * Sailing::CmPerMeter; },
					Top * Sailing::CmPerMeter, Key);
			}
		}
	}
	// Capsize water (docs/capsize-water/): far over, the sails meet the sea and lie on it (FSailClothDrive::WaterDepthCm).
	// The sea's height under each vertex in the map frame (the waves are there), at the boat's own clock.
	const ASailingGameMode* WaterMode = GetWorld() ? Cast<ASailingGameMode>(GetWorld()->GetAuthGameMode()) : nullptr;
	const Sailing::FWaveField* SailWaves = WaterMode ? &WaterMode->GetWaves() : nullptr;
	const bool bSailWater = Drive.bSimulate && AWaterSurface::CapsizeWaterOn() &&
		Boat.GetState().Orientation.Tilt() > 35.0 * Sailing::kDegToRad;
	const FVector SeaOrigin = SailingFrame::OriginCm(GetWorld());
	const double SeaTime = Boat.GetState().Time;
	const double SeaZ = WaterSurfaceZ;
	TArray<FTransform, TInlineAllocator<3>> SailFrames;
	SailFrames.SetNum(Sails.Num());
	for (int32 K = 0; K < Sails.Num(); ++K)
	{
		if (Sails[K].Mesh) SailFrames[K] = Sails[K].Mesh->GetComponentTransform();
	}
	const double Start = FPlatformTime::Seconds();
	ParallelFor(Sails.Num(), [&](int32 K)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_SailClothRender); // docs/frame-pacing/: named for traces
		const FSailUpdate& U = Sails[K];
		FSailCloth& Cloth = *U.Cloth;
		if (!Cloth.IsValid()) return;
		FWork& W = Work[K];
		FSailCloth::FRenderScratch& S = Cloth.Render;
		if (bSailWater && U.Mesh)
		{
			FSailClothDrive SailDrive = Drive;
			const FTransform Xf = SailFrames[K];
			SailDrive.UpBody = Xf.InverseTransformVectorNoScale(FVector::UpVector);
			SailDrive.WaterDepthCm = [Xf, SailWaves, SeaOrigin, SeaTime, SeaZ](const FVector& ClothCm)
			{
				const FVector AtWorld = Xf.TransformPosition(ClothCm);
				const double Wave = SailWaves ?
					SailWaves->Height((AtWorld.X + SeaOrigin.X) / 100.0, (AtWorld.Y + SeaOrigin.Y) / 100.0, SeaTime) : 0.0;
				return float(SeaZ + Wave * Sailing::CmPerMeter - AtWorld.Z);
			};
			Cloth.Step(U.Strips, U.Side, SailDrive);
		}
		else
		{
			Cloth.Step(U.Strips, U.Side, Drive);
		}
		Cloth.ComputeNormals(S.Normals);
		Cloth.ComputeTangents(S.Tangents);
		if (!bClassicGrid)
		{
			RefineSail(Cloth, S.Normals, S.Tangents, S.RPos, S.RNormals, S.RTangents, S.RowCurve, S.TanX);
			if (W.bWrinkle)
			{
				const double WrinkleStart = FPlatformTime::Seconds();
				WrinkleSail(Cloth, SailWrinklesFor(Cloth, U.Strips, Drive), S.RPos, S.RNormals);
				W.WrinkleSeconds = FPlatformTime::Seconds() - WrinkleStart;
			}
		}
	});
	ClothCpuSeconds += FPlatformTime::Seconds() - Start;
	for (const FWork& W : Work) WrinkleCpuSeconds += W.WrinkleSeconds;
	for (int32 K = 0; K < Sails.Num(); ++K)
	{
		UProceduralMeshComponent* Mesh = Sails[K].Mesh;
		const FSailCloth& Cloth = *Sails[K].Cloth;
		if (!Cloth.IsValid()) continue;
		const FSailCloth::FRenderScratch& W = Cloth.Render;
		if (bClassicGrid)
		{
			if (Mesh->GetNumSections() == 0)
			{
				TArray<int32> Tris;
				Cloth.Triangles(Tris);
				Mesh->CreateMeshSection(0, Cloth.Positions(), Tris, W.Normals, Cloth.UV0(), Cloth.UV1(), Cloth.UV2(), TArray<FVector2D>(), TArray<FColor>(), W.Tangents, false);
			}
			else
			{
				Mesh->UpdateMeshSection(0, Cloth.Positions(), W.Normals, TArray<FVector2D>(), TArray<FVector2D>(), TArray<FVector2D>(), TArray<FVector2D>(), TArray<FColor>(), W.Tangents);
			}
			continue;
		}
		if (Mesh->GetNumSections() == 0)
		{
			TArray<int32> Tris;
			SailRenderTriangles(Tris);
			TArray<FVector2D> UV0, UV1, UV2;
			RefineSailUV(Cloth.UV0(), UV0);
			RefineSailUV(Cloth.UV1(), UV1);
			RefineSailUV(Cloth.UV2(), UV2);
			Mesh->CreateMeshSection(0, W.RPos, Tris, W.RNormals, UV0, UV1, UV2, TArray<FVector2D>(), TArray<FColor>(), W.RTangents, false);
		}
		else
		{
			// Perf 1 fix 3: the section is updated in place (same topology); the UVs never change after it was made, so only
			// positions, normals and tangents go across.
			Mesh->UpdateMeshSection(0, W.RPos, W.RNormals, TArray<FVector2D>(), TArray<FVector2D>(), TArray<FVector2D>(), TArray<FVector2D>(), TArray<FColor>(), W.RTangents);
		}
		const TArray<float>& Params = Mesh->GetCustomPrimitiveData().Data;
		if (Mesh == JibSail.Get() && Params.Num() >= 2 && Params[1] > 0.f && ModelHull && ModelMast && WireMaterial)
		{
			UpdateJibHanks(*Mesh, Cloth, WireMaterial.Get(), RigPoint(ModelHull, TEXT("ForestayTack")), RigPoint(ModelMast, TEXT("Hounds")), int32(Params[1]));
		}
	}
}

void ASailboatPawn::UpdateTelltaleRibbons()
{
	const FBoatState& S = Boat.GetState();
	const FBoatTelemetry& T = Boat.GetTelemetry();
	const FBoatConfig& Cfg = Boat.GetConfig();
	const FVector Up = BoatRoot->GetComponentTransform().InverseTransformVectorNoScale(FVector::UpVector);

	struct FRibbon { FVector Root, Dir, Side; float LengthCm; float Wave; FColor Color; };
	TArray<FRibbon> Ribbons;
	auto Add = [&](const FVector& Root, const FVector& Along, const FVector& Out, ETelltaleState State, float Length, float Phase, FColor Color)
	{
		// Streaming: along the cloth, a gentle ripple. Lifting: up and out, spinning. Stalled: droops and twirls on
		// the leeward face. Fluttering: streams but flicks hard.
		const float Flick = FMath::Sin(VisualTime * 26.f + Phase);
		FVector Dir;
		float Wave = 0.6f;
		switch (State)
		{
		case ETelltaleState::Lifting: Dir = Along * 0.35f + Up * 0.8f + Out * (0.35f + 0.25f * Flick); Wave = 2.0f; break;
		case ETelltaleState::Stalled: Dir = Along * 0.2f - Up * 0.85f + Out * (0.3f * Flick); Wave = 1.2f; break;
		case ETelltaleState::Fluttering: Dir = Along + Up * (0.4f * Flick); Wave = 3.0f; break;
		default: Dir = Along + Up * (0.04f * Flick); break;
		}
		Ribbons.Add({ Root, Dir.GetSafeNormal(), Out, Length, Wave, Color });
	};
	// Which face is windward: the side the sail bellies away from.
	auto WindwardOut = [](const FVector& Normal, int32 Side) { return (FVector::DotProduct(Normal, FVector(0.f, Side, 0.f)) > 0.f ? -Normal : Normal); };

	if (Cfg.HasJib() && JibCloth.IsValid())
	{
		// Jib luff telltales at a quarter, half and three-quarters height, a hand's width behind the luff: red to
		// port, green to starboard, as on a real boat.
		for (int32 K = 0; K < 3; ++K)
		{
			const float V = 0.25f * (K + 1);
			const int32 StripIndex = FMath::Clamp(int32(V * T.NumJibStrips), 0, T.NumJibStrips - 1);
			const FSailStripState& St = T.JibStrips[StripIndex];
			const FVector Root = JibCloth.PointAt(0.1f, V), Along = JibCloth.ChordTangentAt(0.1f, V);
			const FVector Windward = WindwardOut(JibCloth.NormalAt(0.1f, V), S.JibSide);
			const bool bPortWindward = Windward.Y < 0.f;
			Add(Root + Windward * 0.6f, Along, Windward, JibTelltaleState(St, true), 18.f, K * 2.f, bPortWindward ? FColor(200, 15, 15) : FColor(15, 160, 30));
			Add(Root - Windward * 0.6f, Along, -Windward, JibTelltaleState(St, false), 18.f, K * 2.f + 1.f, bPortWindward ? FColor(15, 160, 30) : FColor(200, 15, 15));
		}
	}
	if (MainCloth.IsValid())
	{
		// Main leech telltales at the battens: stream aft off the leech, or curl behind it when the main stalls.
		for (int32 K = 0; K < 3; ++K)
		{
			const float V = 0.4f + 0.2f * K;
			const int32 StripIndex = FMath::Clamp(int32(V * T.NumMainStrips), 0, T.NumMainStrips - 1);
			const FSailStripState& St = T.MainStrips[StripIndex];
			const FVector Root = MainCloth.PointAt(1.f, V), Along = MainCloth.ChordTangentAt(0.97f, V);
			const FVector Leeward = -WindwardOut(MainCloth.NormalAt(0.97f, V), S.MainSide);
			const ETelltaleState State = LeechTelltaleState(St);
			Add(Root, State == ETelltaleState::Stalled ? (Leeward * 0.9f + Along * 0.2f) : Along, Leeward, State == ETelltaleState::Stalled ? ETelltaleState::Streaming : State,
				22.f, 7.f + K * 1.7f, FColor(200, 15, 15));
		}
	}

	// Ribbons: 6 segments, 1.2 cm wide, waving across their width direction.
	// pc/cloud-mast-specks (docs/mast-specks): each ribbon is turned to face the camera about its length and kept at least
	// kMinTelltalePx across, as the rig lines are (docs/rig-lines). A 1.2 cm ribbon seen edge-on, or from the cockpit at the
	// leech 7 m away, fell under a pixel and broke into the dark-red specks along the mast's edge (Ultra audit follow-up).
	constexpr float kMinTelltalePx = 1.2f;
	FVector Eye = FVector::ZeroVector;
	float PxAngle = 0.f;
	const APlayerController* ViewPC = GetWorld()->GetFirstPlayerController();
	if (ViewPC && ViewPC->PlayerCameraManager && GEngine && GEngine->GameViewport)
	{
		FVector2D ViewSize;
		GEngine->GameViewport->GetViewportSize(ViewSize);
		PxAngle = 2.f * FMath::Tan(FMath::DegreesToRadians(ViewPC->PlayerCameraManager->GetFOVAngle() * 0.5f)) / FMath::Max(ViewSize.X, 1.0);
		Eye = BoatRoot->GetComponentTransform().InverseTransformPosition(ViewPC->PlayerCameraManager->GetCameraLocation());
	}
	TArray<FVector> Verts, Normals;
	TArray<FColor> Colors;
	TArray<int32> Tris;
	constexpr int32 Segs = 6;
	for (const FRibbon& R : Ribbons)
	{
		const FVector Flat = FVector::CrossProduct(R.Dir, R.Side).GetSafeNormal();
		const int32 Base = Verts.Num();
		for (int32 I = 0; I <= Segs; ++I)
		{
			const float S01 = float(I) / Segs;
			const FVector C = R.Root + R.Dir * (R.LengthCm * S01) + R.Side * (R.Wave * S01 * FMath::Sin(VisualTime * 22.f - S01 * 6.f + R.LengthCm));
			FVector Across = Flat * 0.6f;
			if (PxAngle > 0.f)
			{
				const FVector Facing = FVector::CrossProduct(R.Dir, C - Eye).GetSafeNormal();
				Across = (Facing.IsNearlyZero() ? Flat : Facing) * FMath::Max(0.6f, 0.5f * kMinTelltalePx * PxAngle * float(FVector::Dist(Eye, C)));
			}
			Verts.Add(C - Across);
			Verts.Add(C + Across);
			Normals.Add(R.Side);
			Normals.Add(R.Side);
			Colors.Add(R.Color);
			Colors.Add(R.Color);
			if (I < Segs && !bTelltalesBuilt)
			{
				const int32 A = Base + 2 * I;
				Tris.Append({ A, A + 2, A + 1, A + 1, A + 2, A + 3 });
			}
		}
	}
	if (Verts.Num() == 0) return;
	if (!bTelltalesBuilt || TelltaleRibbons->GetNumSections() == 0)
	{
		if (Tris.Num() == 0)
		{
			for (int32 K = 0; K < Ribbons.Num(); ++K)
			{
				for (int32 I = 0; I < Segs; ++I)
				{
					const int32 A = K * 2 * (Segs + 1) + 2 * I;
					Tris.Append({ A, A + 2, A + 1, A + 1, A + 2, A + 3 });
				}
			}
		}
		TelltaleRibbons->CreateMeshSection(0, Verts, Tris, Normals, TArray<FVector2D>(), Colors, TArray<FProcMeshTangent>(), false);
		TelltaleRibbons->SetMaterial(0, TelltaleMaterial);
		bTelltalesBuilt = true;
	}
	else
	{
		TelltaleRibbons->UpdateMeshSection(0, Verts, Normals, TArray<FVector2D>(), Colors, TArray<FProcMeshTangent>());
	}
}

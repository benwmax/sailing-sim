#include "MooringScene.h"
#include "MooringMotion.h"
#include "BerthContact.h"
#include "DockMotion.h"
#include "MarinaWind.h"
#include "BoatModel.h"
#include "SailingGameMode.h"
#include "SailingFrame.h"
#include "WaterSurface.h"
#include "WorldKit.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

int32 FMooringScene::Add(const FBerthedBoat& Plan, const FTransform& Base, int32 Dress)
{
	using Sailing::EBoatType;
	FBerth& B = Berths.AddDefaulted_GetRef();
	B.Plan = Plan;
	B.Rest = Base;
	B.Seed = (FWearSeed::IdAt(Plan.Center) & 65535u) * (2. * UE_PI / 65536.);
	auto AddPairs = [&B](bool bBlue, std::initializer_list<FVector> Eyes)
	{
		B.bBlue = bBlue;
		for (FVector P : Eyes)
		{
			B.Eyes.Add(P);
			P.Y *= -1.;
			B.Eyes.Add(P);
		}
	};
	auto AddLine = [&](FVector Rail, FVector End, double Slack)
	{
		if (Plan.PierY != 0.f)
		{
			// Only the pier side is tied. Never run a line out into the channel.
			if (End.Y * Plan.PierY < 0.) return;
			End.Y = 100. * Plan.PierY;
			End.Z = 100. * Plan.PierHeight + 1.;
		}
		else if (Docks || !Plan.UsesHitches())
		{
			// An end slip still has both bow cleats, but only one finger.
			if (Rail.X < 0. && !Plan.HasFinger(End.Y)) return;
			// Route directly to the kit cleats when the four-hitch assembly does not fit.
			const double Side = FMath::Sign(End.Y);
			const double Edge = 50. * Plan.FingerLength + 40.;
			End = Rail.X > 0. ? FVector(Edge + 15., Side * 90., 46.7)
				: FVector(Edge - (Side > 0. ? 95. : 45.) * Plan.FingerLength, Side * 50. * Plan.SlipWidth, 46.7);
		}
		// The shared four-hitch mesh cannot articulate between three separate floats.
		// Terminate each span at its own cleat when the pontoons move.
		const bool bMoving = Docks && Plan.PierY == 0.f;
		if (bMoving) End.Z = Rail.X > 0. ? 49. : 47.;
		const FVector Anchor = Base.TransformPosition(End);
		B.Lines.Add({Rail, Anchor, Slack, (Rail - End).Size(),
			bMoving ? Docks->Nearest(FVector2D(Anchor)*0.01, Rail.X > 0.) : INDEX_NONE,
			bMoving && Plan.UsesHitches() ? Base.TransformVectorNoScale(Rail.X > 0. ? FVector::RightVector : FVector::ForwardVector)
				: FVector::ZeroVector});
	};
	switch (EBoatType(Plan.Type))
	{
#include "MooringPoints.inl"
	default: break;
	}
	return Berths.Num() - 1;
}

void FMooringScene::Bind(int32 Id, UInstancedStaticMeshComponent* Mesh, int32 Instance, const FTransform& At)
{
	if (Id == INDEX_NONE) return;
	FBerth& B = Berths[Id];
	B.Parts.Add({Mesh, Instance, At.GetRelativeTransform(B.Rest), false});
}

void FMooringScene::Build(AMarinaActor& Actor, TArray<TObjectPtr<UInstancedStaticMeshComponent>>& Boats)
{
	TMap<FString, UInstancedStaticMeshComponent*> Kit;
	for (FBerth& B : Berths)
	{
		const bool bCruiser = B.Plan.Type == uint8(Sailing::EBoatType::Catalina30);
		const TCHAR* Tag = bCruiser ? TEXT("Catalina30") :
			B.Plan.Type == uint8(Sailing::EBoatType::Catalina22) ? TEXT("Catalina22") : TEXT("J22");
		auto Part = [&](const TCHAR* Name, bool bFixed) -> UInstancedStaticMeshComponent*
		{
			const FString Key = FString::Printf(TEXT("/Game/Boats/%s/SM_%s_%s"), Tag, Tag, Name);
			if (auto* Entry = Kit.Find(Key)) return *Entry;
			UStaticMesh* Asset = LoadObject<UStaticMesh>(nullptr, *Key);
			if (!Asset) return nullptr;
			auto* C = NewObject<UInstancedStaticMeshComponent>(&Actor);
			C->SetMobility(bFixed ? EComponentMobility::Static : EComponentMobility::Movable);
			C->SetupAttachment(Actor.GetRootComponent());
			C->SetStaticMesh(Asset);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetCastShadow(!bFixed);
			C->SetCullDistances(0, bFixed ? 3500 : 12000);
			C->RegisterComponent();
			Boats.Add(C);
			Kit.Add(Key, C);
			return C;
		};
		if (!Docks && !bCruiser && B.Plan.UsesHitches())
		{
			if (auto* C = Part(TEXT("Hitches"), true)) C->AddInstance(B.Rest);
		}
		if (auto* C = Part(B.bBlue ? TEXT("FenderBlue") : TEXT("Fender"), false))
		{
			for (const FVector& Eye : B.Eyes)
			{
				const FTransform Pivot(Eye);
				const double Face = BerthContact::Face(B.Plan, Eye);
				int32 Finger = INDEX_NONE;
				if (Face > 0. && Docks && B.Plan.PierY == 0.f)
				{
					const FVector Axis(Eye.X, FMath::Sign(Eye.Y) * 50. * B.Plan.SlipWidth, 0.);
					Finger = Docks->Nearest(FVector2D(B.Rest.TransformPosition(Axis)) * 0.01);
				}
				B.Parts.Add({C, C->AddInstance(Pivot * B.Rest), Pivot, true, Face, Finger});
			}
		}
	}
	Ropes = NewObject<UProceduralMeshComponent>(&Actor);
	Ropes->SetupAttachment(Actor.GetRootComponent());
	Ropes->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ropes->SetCastShadow(true);
	Ropes->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Boats/Materials/MI_Boat_Rope.MI_Boat_Rope")));
	Ropes->RegisterComponent();

	Transfer = NewObject<UProceduralMeshComponent>(&Actor);
	Transfer->SetupAttachment(Actor.GetRootComponent());
	Transfer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Transfer->SetCastShadow(false);
	Transfer->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/World/MI_World_Floats.MI_World_Floats")));
	Transfer->RegisterComponent();
}

namespace { constexpr int32 StepsPerSpan = 10, RopeSides = 5; }

// One mesh for the visible spans. Endpoints stay on the moving rail and dock fitting respectively.
void FMooringScene::DrawLine(const FLine& Line, const FTransform& Pose, double Radius, bool bJ22)
{
	const FVector A = Pose.TransformPosition(Line.Rail);
	const FVector End = Line.Section == INDEX_NONE ? Line.Fixed :
		Docks->Units[Line.Section].Pose.TransformPosition(Line.Fixed);
	// A separate turn and figure eight per moving cleat. Coordinates in centimetres
	// about the throat of the 25 cm dock cleat (Tools/blender/build_docks.py).
	static const FVector Turns[] = {
		{0,2.2,-1.1},{-3,2.2,-1.1},{-4.5,1.9,-1.1},{-5,0,-1.1},{-4.5,-1.9,-1.},
		{-3,-2.2,-0.9},{0,-2.2,-0.7},{3,-2.2,-0.5},{4.8,-1.9,-0.4},{5.2,0,-0.3},{4.8,2.1,-0.2},
		{3,2.3,0.1},{0,2.3,0.2},{-3,2.3,0.3},{-5.6,2.1,0.3},{-6.2,0,0.4},
		{-6,-2.,0.6},{-5,-2.35,2.5},{-4,-2.25,3.8},{-2,-1.25,4.1},{0,0,4.15},
		{2,1.25,4.1},{4,2.25,3.8},{5.6,2.3,2.5},{6.2,2.1,0.65},{6.3,0,0.6},
		{6,-2.1,0.8},{5,-2.45,3.1},{3,-2.05,4.5},{0,0,5.15},{-4,2.4,4.2}
	};
	static_assert(UE_ARRAY_COUNT(Turns) == 3 * StepsPerSpan + 1);
	const bool bTurn = Line.Section != INDEX_NONE && !Line.Horn.IsZero();
	FVector X, Y, Z;
	if (bTurn)
	{
		const auto& Dock = Docks->Units[Line.Section].Pose;
		X = Dock.TransformVectorNoScale(Line.Horn);
		Z = Dock.TransformVectorNoScale(FVector::UpVector);
		Y = FVector::CrossProduct(Z, X);
		if (FVector::DotProduct(A - End, Y) < 0.) { X = -X; Y = -Y; }
	}
	// The lead settles a few millimetres down the cleat as it loads.
	const double Seat = bTurn ? 0.5 * (1. - FMath::SmoothStep(0., Line.Slack,
		MooringMotion::Sag(Line.Slack, Line.Length, (End - A).Size()))) : 0.;
	auto Point = [&](int32 I)
	{
		const FVector& P = Turns[I];
		return End + X * P.X + Y * P.Y + Z * (P.Z - Seat * FMath::Max(0., 1. - I / 4.));
	};
	const FVector D = (bTurn ? Point(0) : End) - A;
	const double Sag = MooringMotion::Sag(Line.Slack, Line.Length, D.Size());
	// The spring runs along the quarter rail before dropping to the
	// dock. Resolve sag separately so the slack clears the aft fender.
	const FVector Guide = BerthContact::SpringLead(Line.Rail, Pose.InverseTransformVectorNoScale(D), bJ22);
	const bool bSpring = !Guide.IsZero();
	const FVector Fair = bSpring ? Pose.TransformPosition(Guide) : A;

	for (int32 I = 0; I <= StepsPerSpan; ++I)
	{
		const double T = double(I) / StepsPerSpan;
		const bool bFirst = T < 0.5;
		const double S = bSpring ? (bFirst ? 2. * T : 2. * T - 1.) : T;
		const FVector Start = bSpring && !bFirst ? Fair : A;
		const FVector Span = (bSpring && bFirst ? Fair : A + D) - Start;
		const double Drop = bSpring ? (bFirst ? 0.06 : 0.28) * Sag : Sag;
		const FVector Curve = -FVector::UpVector * Drop;
		const FVector Center = Start + Span * S + Curve * (4. * S * (1. - S));
		const FVector Tangent = Span + Curve * (4. * (1. - 2. * S));
		const FVector U = FVector::CrossProduct(Tangent, FVector::UpVector).GetSafeNormal();
		const FVector V = FVector::CrossProduct(Tangent, U).GetSafeNormal();
		for (int32 J = 0; J < RopeSides; ++J)
		{
			const double Angle = (2. * UE_PI / RopeSides) * J;
			const FVector N = U * FMath::Cos(Angle) + V * FMath::Sin(Angle);
			Positions.Add(Center + N * Radius);
			Normals.Add(N);
		}
	}
	if (!bTurn) return;
	// Match the rope buffer's fixed ten-segment strips, duplicating the shared end ring.
	for (int32 Part = 0; Part < 3; ++Part)
	{
		for (int32 I = 0; I <= StepsPerSpan; ++I)
		{
			const int32 K = Part * StepsPerSpan + I;
			const FVector Dir = (Point(FMath::Min(K+1, 3*StepsPerSpan)) - Point(FMath::Max(0,K-1))).GetSafeNormal();
			const FVector Right = FVector::CrossProduct(Dir,Z).GetSafeNormal();
			const FVector Up = FVector::CrossProduct(Dir,Right);
			const FVector Centre = Point(K);
			for (int32 J = 0; J < RopeSides; ++J)
			{
				const double Angle = 2. * UE_DOUBLE_PI * J / RopeSides;
				const FVector N = Right * FMath::Cos(Angle) + Up * FMath::Sin(Angle);
				Positions.Add(Centre + N * Radius);
				Normals.Add(N);
			}
		}
	}
}

// Small worn streaks on the exposed vinyl, fixed in the barrel frame.
// One batch for the close berths. Taper each streak over the moulded ribs.
void FMooringScene::AddWear(const FTransform& At, double Side, double Radius, double Seed, double Fade)
{
	const double Z = -Radius * (2.35 + 0.45 * FMath::Cos(Seed));
	for (int32 J = 0; J < 3; ++J)
	{
		const double Start = 0.38 * FMath::Sin(Seed + J * 0.6);
		const double Width = (0.16 + 0.08 * FMath::Cos(Seed + J)) * Fade;
		for (int32 I = -3; I <= 3; ++I)
		{
			const double T = I / 3.;
			const double Angle = Start + Width * T;
			const FVector N(FMath::Sin(Angle), Side * FMath::Cos(Angle), 0.);
			const int32 K = Marks.Num();
			const FVector Center = N * (Radius + 0.035) + FVector::UpVector * (Z - 0.61 * J + T * Width * 1.7);
			const double Thickness = (0.05 + 0.11 * (1. - T * T)) * Fade;
			for (double Edge : {-1., 1.})
			{
				Marks.Add(At.TransformPosition(Center + FVector::UpVector * (Side * Edge * Thickness)));
				MarkNormals.Add(At.TransformVectorNoScale(N));
			}
			if (I > -3) MarkIndices.Append({K-2, K, K+1, K-2, K+1, K-1});
		}
	}
}

void FMooringScene::Tick(const ASailingGameMode& Mode)
{
	UWorld* World = Mode.GetWorld();
	const auto* Camera = UGameplayStatics::GetPlayerCameraManager(World, 0);
	if (!Camera) return;
	if (!Water.IsValid())
	{
		if (TActorIterator<AWaterSurface> It{World}) Water = *It;
	}
	const FVector2D View = SailingFrame::ToMap(World, Camera->GetCameraLocation());
	const double Time = Mode.GetRenderTime();
	DrawFlags(Mode, View);
	Rings.clear();
	if (Docks) Docks->Tick(Mode, View);
	if (!Ropes)
	{
		if (Docks) Docks->AppendContacts(Rings);
		if (Docks && Water.IsValid()) Water->SetMooringRings(Rings);
		SubmitFlags();
		return;
	}
	const int32 LastCount = Positions.Num();
	const int32 LastMarks = Marks.Num();
	Marks.Reset();
	MarkNormals.Reset();
	MarkIndices.Reset();
	Positions.Reset();
	Normals.Reset();
	for (FBerth& B : Berths)
	{
		const FVector2D P = B.Plan.Center;
		const double Distance = FVector2D::Distance(P, View);
		// Ease to the original instance transform before dropping a distant boat from updates.
		const double Fade = 1. - FMath::SmoothStep(32., 65., Distance);
		if (Fade <= 0. && !B.bActive) continue;
		B.bActive = Fade > 0.;
		const bool bCruiser = B.Plan.Type == uint8(Sailing::EBoatType::Catalina30);
		double H, Vz, Sx, Sy;
		Mode.GetWaves().Sample(P.X, P.Y, Time, H, Vz, Sx, Sy);
		const auto Air = Mode.GetWind().VelocityAt(Sailing::Vec3(P.X, P.Y, 10.), Time);
		const double Wind = Air.LengthXY();
		const FVector Slope = B.Rest.InverseTransformVectorNoScale(FVector(Sx, Sy, 0.));
		const auto Response = MooringMotion::Sample(Time, B.Seed, Wind, H, Vz, Slope.X, Slope.Y, bCruiser, Fade);
		// Allow the hull to drift downwind until a line takes up or a
		// fender bears on the waler. Solve in the original berth frame.
		const double Detail = 1. - FMath::SmoothStep(20., 35., Distance);
		const double Radius = BerthContact::Radius(bCruiser, B.bBlue);
		FTransform Offset = Response.Offset;
		const double RestRail = B.Plan.PierY != 0.f ? 100. * B.Plan.PierHeight - 9. :
			100. * AMarinaActor::FloatingDeckHeight - 13.;
		auto RailHeight = [&](const FPart& Part)
		{
			if (Part.Finger == INDEX_NONE) return RestRail;
			const FVector Eye = Part.Local.GetTranslation();
			const FVector Edge(Eye.X, FMath::Sign(Eye.Y) * Part.Face, RestRail);
			return B.Rest.InverseTransformPosition(Docks->Units[Part.Finger].Pose.TransformPosition(
				B.Rest.TransformPosition(Edge))).Z;
		};
		if (Detail > 0. && !B.Eyes.IsEmpty())
		{
			const FVector Breeze = B.Rest.InverseTransformVectorNoScale(FVector(Air.X, Air.Y, 0.));
			const double Set = FMath::Clamp(Breeze.Y / 6., -1., 1.) * (bCruiser ? 12. : 15.);
			Offset.AddToTranslation(FVector(0., Detail * Set, 0.));
			FVector Pull = FVector::ZeroVector;
			for (const FLine& Line : B.Lines)
			{
				const FVector Cleat = Line.Section == INDEX_NONE ? Line.Fixed :
					Docks->Units[Line.Section].Pose.TransformPosition(Line.Fixed);
				Pull += BerthContact::Pull(B.Rest.InverseTransformPosition(Cleat) -
					Offset.TransformPosition(Line.Rail), Line.Length, Line.Slack);
			}
			Offset.AddToTranslation(Pull.GetClampedToMaxSize(24.) * (0.32 * Detail));

			// Constrain by the closest fender per side, independent of part order.
			double Port = 0., Starboard = 0.;
			for (const FPart& Part : B.Parts)
			{
				if (Part.Face <= 0.) continue;
				const FVector Eye = Part.Local.GetTranslation();
				const FVector At = Offset.TransformPosition(Eye);
				const double Drop = At.Z - RailHeight(Part);
				if (Drop < 0. || Drop > (bCruiser ? 65. : 52.)) continue;
				const double Overlap = FMath::Sign(Eye.Y) * At.Y + Radius - Part.Face;
				double& Max = Eye.Y > 0. ? Starboard : Port;
				Max = FMath::Max(Max, Overlap);
			}
			const double Stop = BerthContact::Limit(Port, Radius) - BerthContact::Limit(Starboard, Radius);
			Offset.AddToTranslation(FVector(0., Detail * Stop, 0.));
		}
		const FTransform Pose = Offset * B.Rest;
		const auto Deck = Mode.GetWind().VelocityAt(Sailing::Vec3(P.X, P.Y, 2.5), Time);
		const FVector Load = MarinaWind::Load(FVector(Deck.X, Deck.Y, 0.)) * Fade;
		const double Phase = Time * (7.5 + FMath::Sin(B.Seed)) + B.Seed * 4.;
		if (!B.Burgee.IsZero())
		{
			const FVector Stay = Pose.TransformVectorNoScale(B.Stay).GetSafeNormal();
			Fly(Pose.TransformPosition(B.Burgee) + Stay*27., Load, Phase, false, Stay);
		}
		for (const FPart& Part : B.Parts)
		{
			FTransform Local = Part.Local;
			if (Part.bFender)
			{
				// Lag the hull around the upper eye. Limit inboard travel against the topsides.
				const FVector Eye = Local.GetTranslation();
				const double Swing = Response.Swing + 3. * Response.Strength * FMath::Sin(Response.Phase * 1.48 + Eye.X * 0.013);
				const FVector At = Offset.TransformPosition(Eye);
				const double Depth = At.Z - RailHeight(Part);
				const double Reach = bCruiser ? 65. : 52.;
				const double Band = FMath::SmoothStep(0., 8., Depth) * FMath::SmoothStep(0., 8., Reach - Depth);
				const double Gap = Part.Face > 0. ? Part.Face - FMath::Sign(Eye.Y) * At.Y - Radius : 100.;
				Local = BerthContact::Fender(Eye, Swing, Gap, Radius, At.X - Eye.X,
					Depth - Eye.Z + RestRail,
					FMath::Max(8., Depth), Detail * Band);
				if (!B.bBlue && Distance < 12. && Part.Face > 0. && Part.Face - FMath::Abs(Eye.Y) < Radius + 18.)
					AddWear(Local * Pose, FMath::Sign(Eye.Y), Radius, B.Seed + Eye.X,
						1. - FMath::SmoothStep(7., 12., Distance));
			}
			if (Part.Mesh->NumCustomDataFloats == FWearSeed::TotalFloats + 3)
			{
				static_assert(FWearSeed::TotalFloats == 16, "Keep marina_canvas.py in sync");
				Part.Mesh->SetCustomDataValue(Part.Index, 16, float(Load.X), false);
				Part.Mesh->SetCustomDataValue(Part.Index, 17, float(Load.Y), false);
				Part.Mesh->SetCustomDataValue(Part.Index, 18, float(Phase), false);
			}
			// Queue only this instance's transform delta. Rebuilding the entire ISM invalidates distant shadows.
			Part.Mesh->UpdateInstanceTransform(Part.Index, Local * Pose, false, false, false);
		}
		if (Distance < 35.)
			for (const auto& Line : B.Lines)
				DrawLine(Line, Pose, bCruiser ? 0.635 : 0.475, B.Plan.Type == uint8(Sailing::EBoatType::J22));

		// Each side dips once per roll. The crest expands away from a fixed point in the
		// water, then dies before the next dip. These are normals, never a propulsive wake.
		if (Distance < 24. && Response.Strength > 0.01)
		{
			for (int32 Side : {-1, 1})
			{
				const double Cycle = (Response.Phase + (Side > 0 ? 0. : UE_PI)) / (2. * UE_PI);
				const double Age = Cycle - FMath::FloorToDouble(Cycle);
				if (Age >= 0.68) continue;
				const FVector Center = Pose.TransformPosition(FVector(55. * FMath::Cos(B.Seed), Side * (bCruiser ? 145. : 96.), 0.));
				Sailing::FWaterRing Ring;
				Ring.North = Center.X * 0.01;
				Ring.East = Center.Y * 0.01;
				Ring.RadiusM = float(0.12 + 1.38 * Age);
				Ring.WidthM = float(0.062 + 0.085 * Age);
				Ring.Alpha = float(FMath::Min(1., Response.Strength * 1.65) * FMath::SmoothStep(0., 0.1, Age)
					* (1. - FMath::SmoothStep(0.18, 0.68, Age)) * (1. - FMath::SmoothStep(14., 24., Distance)));
				Ring.Key = (uint64(FWearSeed::IdAt(P)) << 1) | uint64(Side > 0);
				Rings.push_back(Ring);
			}
		}
	}
	SubmitFlags();
	if (Docks) Docks->AppendContacts(Rings);
	if (Water.IsValid()) Water->SetMooringRings(Rings);
	if (Marks.Num() != LastMarks)
	{
		if (Marks.IsEmpty()) Transfer->ClearAllMeshSections();
		else Transfer->CreateMeshSection(0, Marks, MarkIndices, MarkNormals, {}, {}, {}, false);
	}
	else if (!Marks.IsEmpty()) Transfer->UpdateMeshSection(0, Marks, MarkNormals, {}, {}, {});
	if (Positions.Num() != LastCount)
	{
		// Rebuild indices only when the number of nearby lines changes.
		Triangles.Reset();
		for (int32 Start = 0; Start < Positions.Num(); Start += RopeSides)
		{
			if ((Start / RopeSides) % (StepsPerSpan + 1) == 0) continue;
			for (int32 J = 0; J < RopeSides; ++J)
			{
				const int32 L = Start + J, R = Start + (J + 1) % RopeSides;
				Triangles.Append({L - RopeSides, L, R, L - RopeSides, R, R - RopeSides});
			}
		}
		if (Positions.IsEmpty()) Ropes->ClearAllMeshSections();
		else Ropes->CreateMeshSection(0, Positions, Triangles, Normals, {}, {}, {}, false);
	}
	else if (!Positions.IsEmpty()) Ropes->UpdateMeshSection(0, Positions, Normals, {}, {}, {});
}

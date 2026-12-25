#include "MooringScene.h"
#include "MarinaWind.h"
#include "ClubDetails.h"
#include "SailingGameMode.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"

void FMooringScene::AddClub(const FMarinaBuilding& B, double Ground, const FVector& Pole)
{
	const FVector Out(ClubDetails::Site(B, 0., 1.) - B.Center, 0.);
	Hoists.Add({Pole * 100. + FVector(0., 0., 985.), FVector::ZeroVector, Out, INDEX_NONE});
	for (int32 Bay = 0; Bay < 3; ++Bay)
	{
		for (int32 I = 0; I < 9; ++I)
		{
			const FVector A = ClubDetails::PennantLine(B, Ground, Bay, I / 9.) * 100.;
			const FVector D = ClubDetails::PennantLine(B, Ground, Bay, (I+1) / 9.) * 100.;
			Hoists.Add({FMath::Lerp(A,D,0.21), FMath::Lerp(A,D,0.79), Out, Bay*9+I});
		}
	}
}

void FMooringScene::BuildFlags(AMarinaActor& Actor)
{
	Cloth = NewObject<UProceduralMeshComponent>(&Actor);
	Cloth->SetupAttachment(Actor.GetRootComponent());
	Cloth->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Cloth->SetCastShadow(true);
	Cloth->SetMaterial(0, KitMaterial(EKitLook::HouseWall));
	Cloth->RegisterComponent();
}

void FMooringScene::Panel(FVector A, FVector B, FVector C, FVector D, FColor Colour)
{
	// Separate front and back normals keep both faces lit as the cloth turns.
	const FVector N = FVector::CrossProduct(C-A, B-D).GetSafeNormal();
	const int32 I = ClothVertices.Num();
	ClothVertices.Append({A,B,C,D,D,C,B,A});
	ClothNormals.Append({N,N,N,N,-N,-N,-N,-N});
	for (int32 K = 0; K < 8; ++K) Colours.Add(Colour);
	Indices.Append({I,I+1,I+2,I,I+2,I+3,I+4,I+5,I+6,I+4,I+6,I+7});
}

void FMooringScene::Fly(FVector Anchor, const FVector& Load, double Phase, bool bClub, FVector Luff)
{
	using namespace ClubDetails;
	const FColor Red(194,48,37,Paint);
	const double Length = bClub ? 217. : 58., Height = bClub ? 104. : 27.;
	const int32 Steps = bClub ? 26 : 12;
	const FVector Across(-Load.Y,Load.X,0.);
	// The luff is fixed. As the flag droops, successive sections fold
	// sideways a little so a slack flag still has width when seen edge-on.
	FVector Centre = Anchor - Luff * (Height * 0.5);
	if (bClub) Centre += Load.GetSafeNormal() * 8.;
	auto Edge = [&](double U, double V)
	{
		const double Half = Height * 0.5 * (bClub ? 1. - 0.19*U : 1. - 0.98*U);
		const double Twist = U * FMath::Sin(Phase-7.*U+V);
		return Centre + FMath::Lerp(Luff,FVector::UpVector,U).GetSafeNormal() * (V*Half) + Across * (0.21 * Twist * V * Half)
			+ FVector::ForwardVector * (V * U * Half * 0.34 * (1.-Load.Size()));
	};
	const double Bands[] = {-1.,-0.42,-0.23,0.23,0.42,1.};
	const FColor Stripe[] = {Navy,Canvas,Red,Canvas,Navy};
	FVector Last[6];
	for (int32 I=0; I<=Steps; ++I)
	{
		const double U = double(I)/Steps;
		if (I) Centre += MarinaWind::Tangent(Load,U,Phase) * (Length/Steps);
		FVector Next[6];
		const int32 Count = bClub ? 6 : 2;
		for (int32 J=0; J<Count; ++J) Next[J] = Edge(U, bClub ? Bands[J] : 2.*J-1.);
		if (I)
			for (int32 J=1; J<Count; ++J)
				Panel(Last[J-1],Next[J-1],Next[J],Last[J], I==1 ? Canvas : (bClub ? Stripe[J-1] : Red));
		for (int32 J=0; J<Count; ++J) Last[J] = Next[J];
	}
}

void FMooringScene::DrawFlags(const ASailingGameMode& Mode, const FVector2D& View)
{
	using namespace ClubDetails;
	ClothVertices.Reset();
	ClothNormals.Reset();
	Colours.Reset();
	Indices.Reset();
	const double Time = Mode.GetRenderTime();
	const FColor Palette[] = {Navy,Canvas,FColor(194,48,37,Paint),FColor(238,172,41,Paint)};
	for (const FHoist& H : Hoists)
	{
		const FVector P = H.A * 0.01;
		const bool bPole = H.Index == INDEX_NONE;
		if (FVector2D::Distance(View,FVector2D(P)) > (bPole ? 520. : 110.)) continue;
		const auto Air = Mode.GetWind().VelocityAt(Sailing::Vec3(P.X,P.Y,bPole ? 10. : 2.7), Time);
		const FVector V(Air.X, Air.Y, 0.);
		if (bPole)
		{
			Fly(H.A, MarinaWind::Load(V), Time*5.9, true);
			continue;
		}
		const double Phase = Time * (8. + 0.9*FMath::Sin(H.Index*3.3)) + H.Index*1.36;
		const FVector Load = MarinaWind::Load(V, MarinaWind::Shelter(V,H.Out));
		const FVector Along = (H.B-H.A).GetSafeNormal();
		// A hanging pennant can curl sideways even in the lee, where the
		// flow normal to the line is weak. Keep the two attachment points fixed.
		const double Gust = FMath::Sqrt(Load.Size());
		const FVector Force = Load - Along * (0.52 * Along.Dot(Load));
		FVector Mid = (H.A+H.B)*0.5, L = H.A, R = H.B;
		for (int32 I=1; I<=8; ++I)
		{
			const double U = I/8.;
			const double Flap = U * Gust * FMath::Sin(Phase-4.*U);
			const double Curl = Gust * U * FMath::Sin(Phase*0.79 - 2.7*U + 0.65*H.Index);
			Mid += (Force*1.4 + H.Out*(1.25*Flap) + Along*(0.62*Curl) - FVector::UpVector).GetSafeNormal()*5.6;
			const FVector Half = (H.B-H.A)*(0.5-0.49*U) + H.Out*(12.*Flap*(1.-U));
			Panel(L,R,Mid+Half,Mid-Half,Palette[H.Index%4]);
			L=Mid-Half;
			R=Mid+Half;
		}
	}
}

void FMooringScene::SubmitFlags()
{
	const auto* Existing = Cloth->GetProcMeshSection(0);
	if (!ClothVertices.Num())
	{
		if (Existing && Existing->ProcVertexBuffer.Num()) Cloth->ClearAllMeshSections();
	}
	else if (!Existing || Existing->ProcVertexBuffer.Num()!=ClothVertices.Num())
		Cloth->CreateMeshSection(0,ClothVertices,Indices,ClothNormals,{},Colours,{},false);
	else
		Cloth->UpdateMeshSection(0,ClothVertices,ClothNormals,{},Colours,{});
}

#include "Misc/AutomationTest.h"
#include "HR69Walk.h"
#include "HR69Rig.h"
#include "BoatModel.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "StaticMeshResources.h"
#include "Materials/MaterialInterface.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHR69WalkTest, "SailingSim.Fleet.HR69Walk",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FHR69WalkTest::RunTest(const FString&)
{
	using namespace HR69Walk;
	TestTrue(TEXT("Companionway landing clear"), Clear(Entrance()));
	TestFalse(TEXT("Inside the saloon table"), Clear(FVector2D(-0.5, 0.95)));
	TestFalse(TEXT("Forward writing table"), Clear(FVector2D(4.43, 1.17)));
	TestFalse(TEXT("Engine bay strainers"), Clear(FVector2D(-5.75, -.2)));
	TestTrue(TEXT("A hitch cannot take the camera through the engine room"),
		Move(FVector2D(-1.75, 0), FVector2D(-5, 0)).X > -2);
	// Flood the floor at 5 cm. All the open rooms need to connect to the bottom of the steps.
	auto Metres = [](FIntPoint P) { return FVector2D(P.X * .05, P.Y * .05); };
	TArray<FIntPoint> Stack = { FIntPoint(-35, -13) };
	TSet<FIntPoint> Visited;
	while (Stack.Num())
	{
		const FIntPoint P = Stack.Pop(EAllowShrinking::No);
		if (Visited.Contains(P) || !Clear(Metres(P))) continue;
		Visited.Add(P);
		for (const FIntPoint D : { FIntPoint(1,0), FIntPoint(0,1), FIntPoint(-1,0), FIntPoint(0,-1) })
			Stack.Add(P + D);
	}
	for (const FIntPoint P : { FIntPoint(-80, -7), FIntPoint(-124, 0), FIntPoint(-125, 25), FIntPoint(-60, 30),
		FIntPoint(-62, -33), FIntPoint(-20, -17), FIntPoint(40, -20), FIntPoint(40, 18),
		FIntPoint(68, -22), FIntPoint(68, 17), FIntPoint(90, 0), FIntPoint(-100, 30), FIntPoint(-145, -23),
		FIntPoint(103, -17), FIntPoint(-105, -9), FIntPoint(-97, -24) })
		TestTrue(FString::Printf(TEXT("Can walk to %s"), *Metres(P).ToString()), Visited.Contains(P));
	return true;
}

#if WITH_EDITOR
// Check the buffers Unreal actually draws on non-Nanite hardware. Simplifying
// tiny bevels can collapse tangent frames even when the FBX source is sound.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHR69HelmTest, "SailingSim.Visual.HR69Helm",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FHR69HelmTest::RunTest(const FString&)
{
	for (const TCHAR* Path : { TEXT("/Game/Boats/HR69/SM_HR69_Cockpit"),
		TEXT("/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_HelmPedestal"),
		TEXT("/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_PortHelmPedestal"),
		TEXT("/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_ChartPlotter"),
		TEXT("/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_InstrumentRepeaters") })
	{
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
		if (!TestNotNull(Path, Mesh)) continue;
		const int32 Index = Mesh->GetMaterialIndex(TEXT("HR69Helm"));
		if (!TestTrue(FString(Path) + TEXT(" instrument material slot"), Index != INDEX_NONE)) continue;
		const UMaterialInterface* Panel = Mesh->GetMaterial(Index);
		FLinearColor Values;
		TestTrue(FString(Path) + TEXT(" heading, speed and apparent wind inputs"),
			Panel && Panel->GetVectorParameterValue(TEXT("Telemetry"), Values));
	}
	const UStaticMesh* Wheel = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Boats/HR69/SM_HR69_Wheel"));
	if (TestNotNull(TEXT("Steering wheel"), Wheel))
	{
		const FBox Bounds = Wheel->GetBoundingBox();
		TestTrue(TEXT("Rim centred on shaft"), FMath::Abs(Bounds.GetCenter().Y) < .1 && FMath::Abs(Bounds.GetCenter().Z) < .1);
		TestTrue(TEXT("Hands on 45 cm grip"), FMath::IsNearlyEqual(Bounds.GetExtent().Y, 46.6, .3));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHR69FallbackTest, "SailingSim.Visual.HR69Fallback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FHR69FallbackTest::RunTest(const FString&)
{
	for (const TCHAR* Path : { TEXT("/Game/Boats/HR69/SM_HR69_Cockpit"), TEXT("/Game/Boats/HR69/SM_HR69_Wheel"),
		TEXT("/Game/Boats/HR69/SM_HR69_Boom"), TEXT("/Game/Boats/HR69/SM_HR69_Interior"),
		TEXT("/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_MastWinchesAndHalyardOrganisers") })
	{
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path);
		if (!TestNotNull(Path, Mesh) || !TestNotNull(Path, Mesh->GetRenderData())) continue;
		const int32 Triangles = Mesh->GetNumTriangles(0);
		TestTrue(FString::Printf(TEXT("%s fallback triangle budget"), Path), Triangles > 0 && Triangles <= 40000);
		const FStaticMeshLODResources& Lod = Mesh->GetRenderData()->LODResources[0];
		const FStaticMeshVertexBuffer& Buffer = Lod.VertexBuffers.StaticMeshVertexBuffer;
		int32 Bad = 0;
		for (uint32 I = 0; I < Buffer.GetNumVertices(); ++I)
		{
			if (Buffer.VertexTangentX(I).IsNearlyZero() || Buffer.VertexTangentY(I).IsNearlyZero() ||
				Buffer.VertexTangentZ(I).IsNearlyZero()) ++Bad;
		}
		AddInfo(FString::Printf(TEXT("%s fallback, %d triangles, %d collapsed frames"), Path, Triangles, Bad));
		TestEqual(FString::Printf(TEXT("%s collapsed tangent frames"), Path), Bad, 0);
	}
	return true;
}
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHR69RigTest, "SailingSim.Visual.HR69Rig",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FHR69RigTest::RunTest(const FString&)
{
	auto Load = [this](const TCHAR* Part)
	{
		const FString Path = FString::Printf(TEXT("/Game/Boats/HR69/SM_HR69_%s"), Part);
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
		TestNotNull(Path, Mesh);
		return Mesh;
	};
	auto Point = [this](UStaticMesh* Part, FName Name) -> FVector
	{
		const UStaticMeshSocket* S = Part ? Part->FindSocket(Name) : nullptr;
		if (!TestNotNull(Name.ToString(), S)) return FVector::ZeroVector;
		return S->RelativeLocation;
	};
	UStaticMesh* Hull = Load(TEXT("Hull"));
	UStaticMesh* Mast = Load(TEXT("Mast"));
	UStaticMesh* Boom = Load(TEXT("Boom"));
	UStaticMesh* Car = Load(TEXT("Traveler"));
	UStaticMesh* High = Load(TEXT("SheetBlock"));
	UStaticMesh* Low = Load(TEXT("ReturnBlock"));
	const Sailing::FBoatConfig C = Sailing::FBoatConfig::Make(Sailing::EBoatType::HR69);
	const FVector Pivot(C.MainLuffX * 100, 0, C.BoomZ * 100);
	const FVector Centre = Point(Hull, TEXT("Traveler_C"));
	const double Travel = FMath::Abs(Centre.X - Pivot.X) * FMath::Tan(FMath::DegreesToRadians(C.TravelerRangeDeg));
	TestTrue(TEXT("Car stops before the end buffers"), Travel + 12.6 < Point(Hull, TEXT("Traveler_S")).Y);
	TestTrue(TEXT("Upper swivel seats below its cross pin"),
		(Point(Boom,TEXT("SheetSwivel")) + FVector(0,0,6.4)).Equals(Point(Boom,TEXT("Boom_Mainsheet")),.01));
	for (const TCHAR* Side : { TEXT("P"), TEXT("S") })
	{
		for (const TCHAR* Stay : { TEXT("Lower"), TEXT("Upper") })
		{
			const bool bUpper = FCString::Strcmp(Stay, TEXT("Upper")) == 0;
			const FVector Pin = Point(Hull, *FString::Printf(TEXT("Chainplate%s_%s"), Stay, Side));
			const FVector End = Point(Hull, *FString::Printf(TEXT("Swage%s_%s"), Stay, Side));
			const FName Tip = bUpper ? FName(*FString::Printf(TEXT("SpreaderTip_%s"), Side)) : FName(TEXT("LowerTang"));
			const FVector Top = Point(Hull, TEXT("MastStep")) + Point(Mast, Tip);
			TestTrue(TEXT("Swage on the shroud centreline"), (Pin + (Top-Pin).GetSafeNormal()*49.608).Equals(End,.03));
		}
	}
	for (int32 Step = -12; Step <= 12; ++Step)
	{
		const FTransform Swing(FRotator(0, Step*C.MainMaxEaseDeg/12., 0), Pivot);
		TestTrue(TEXT("Gooseneck seats on its pin"), Swing.TransformPosition(Point(Boom,TEXT("GooseneckHub"))).Equals(Point(Hull,TEXT("GooseneckPin")),.01));
		TestTrue(TEXT("Vang heel stays on its pin"), Swing.TransformPosition(Point(Boom,TEXT("VangHub"))).Equals(Point(Hull,TEXT("VangPin")),.01));
		for (double Offset : { -Travel, 0., Travel })
		{
			const FVector CarPin = Centre + Point(Car,TEXT("CarSwivel")) + FVector(0,Offset,0);
			const HR69Rig::FTackle Tackle(Swing.TransformPosition(Point(Boom,TEXT("SheetSwivel"))), CarPin);
			FVector A[4], B[4];
			for (int32 K = 0; K < 4; ++K)
			{
				A[K] = Tackle.Upper.TransformPosition(Point(High,HR69Rig::UpperFall(K)));
				B[K] = Tackle.Lower.TransformPosition(Point(Low,HR69Rig::LowerFall(K)));
				TestTrue(TEXT("Separate upper and lower sheaves"), FVector::Dist(A[K],B[K]) > 70.);
				for (int32 J = 0; J < K; ++J)
				{
					// Closest transverse spacing along the straight, loaded sheet.
					const FVector From = A[K]-A[J], Delta = B[K]-B[J]-From;
					const double T = FMath::Clamp(-FVector::DotProduct(From,Delta)/FMath::Max(Delta.SizeSquared(),1.e-8), 0., 1.);
					TestTrue(TEXT("Four 16 mm falls stay clear"), (From + Delta*T).Size() > 1.6);
				}
			}
		}
	}
	return true;
}
#endif

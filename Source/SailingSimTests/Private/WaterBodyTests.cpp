#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "LakeData.h"
#include "WaterLife.h"
#include "Wildlife.h"
#include "WildlifeActor.h"
#include <string>

#if WITH_DEV_AUTOMATION_TESTS

// Wildlife Phase 2b (docs/wildlife-2b/README.md): which mesh each drawn body uses, where its instance goes and the colours
// every world's water animals are drawn in.
namespace WaterBodyTestsLocal
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;
	double Lum(const float* C) { return 0.2126 * C[0] + 0.7152 * C[1] + 0.0722 * C[2]; }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSailingWaterBodiesTest, "SailingSim.Wildlife.WaterBodies", WaterBodyTestsLocal::Flags)
bool FSailingWaterBodiesTest::RunTest(const FString& Parameters)
{
	using Sailing::EWaterShape;
	using EMesh = AWildlifeActor::EWaterMesh;
	TestTrue(TEXT("A fish in the air is a fish"), AWildlifeActor::WaterMeshFor(EWaterShape::Fish, false, false) == EMesh::Fish);
	TestTrue(TEXT("A devil ray's leap is a ray"), AWildlifeActor::WaterMeshFor(EWaterShape::Fish, true, false) == EMesh::Ray);
	TestTrue(TEXT("A rolling gar is a back"), AWildlifeActor::WaterMeshFor(EWaterShape::Back, false, false) == EMesh::Back);
	TestTrue(TEXT("A shark's dorsal is a fin"), AWildlifeActor::WaterMeshFor(EWaterShape::Fin, false, false) == EMesh::Fin);
	TestTrue(TEXT("The sunfish's flopping fin is the tall fin"), AWildlifeActor::WaterMeshFor(EWaterShape::Fin, false, true) == EMesh::FinTall);
	TestTrue(TEXT("A turtle's head is a head"), AWildlifeActor::WaterMeshFor(EWaterShape::Head, false, false) == EMesh::Head);
	TestTrue(TEXT("A sea turtle's shell is a shell"), AWildlifeActor::WaterMeshFor(EWaterShape::Shell, false, false) == EMesh::Shell);
	TSet<FString> Names;
	for (int32 M = 0; M < int32(EMesh::Count); ++M) Names.Add(AWildlifeActor::WaterMeshName(EMesh(M)));
	TestEqual(TEXT("Every mesh has its own name (SM_WaterLife_<Name>, build_water_life.py)"), Names.Num(), int32(EMesh::Count));

	// A mullet leaving the water heading east, nose up: over its spot, on the water's surface plus its height, scaled to it.
	Sailing::FWaterLifeDraw D;
	D.Shape = EWaterShape::Fish;
	D.North = 10.0; D.East = -20.0; D.Up = 0.5;
	D.HeadingRad = float(0.5 * UE_DOUBLE_PI); D.PitchRad = 0.5f;
	FTransform X = AWildlifeActor::WaterBodyTransform(D, 30.0, 0.4);
	TestTrue(*FString::Printf(TEXT("Its middle is over its spot, 0.5 m over a wave 0.3 m high (%s)"), *X.GetLocation().ToString()),
		X.GetLocation().Equals(FVector(1000.0, -2000.0, 80.0), 0.01));
	const FVector Fwd = X.GetRotation().GetForwardVector();
	TestTrue(*FString::Printf(TEXT("Its nose points east and up (%s)"), *Fwd.ToString()), Fwd.Equals(FVector(0.0, FMath::Cos(0.5), FMath::Sin(0.5)), 1e-4));
	TestTrue(TEXT("Scaled to its length"), X.GetScale3D().Equals(FVector(0.4), 1e-6));
	D.PitchRad = 0.f; D.RollRad = 0.4f;
	X = AWildlifeActor::WaterBodyTransform(D, 0.0, 0.4);
	TestTrue(TEXT("Rolled, its right side goes down (as the birds' bank)"), X.GetRotation().GetRightVector().Z < -0.3);
	// A sunfish's fin standing 0.3 m and flopping 0.5 rad: its tip turns about the water under it, the base stays put.
	Sailing::FWaterLifeDraw F;
	F.Shape = EWaterShape::Fin;
	F.North = 5.0; F.East = 5.0; F.Up = 0.3; F.RollRad = 0.5f;
	X = AWildlifeActor::WaterBodyTransform(F, 0.0, 0.5);
	const FVector Tip = X.GetLocation() - FVector(500.0, 500.0, 0.0);
	TestTrue(*FString::Printf(TEXT("The tip stays 30 cm from the water's surface under it (%.2f cm)"), Tip.Size()), FMath::IsNearlyEqual(Tip.Size(), 30.0, 0.01));
	TestTrue(*FString::Printf(TEXT("and leans over (%.2f cm up)"), Tip.Z), FMath::IsNearlyEqual(Tip.Z, 30.0 * FMath::Cos(0.5), 0.01));
	F.RollRad = 0.f;
	X = AWildlifeActor::WaterBodyTransform(F, 12.0, 0.5);
	TestTrue(TEXT("Upright, the tip is straight over its spot on the wave"), X.GetLocation().Equals(FVector(500.0, 500.0, 42.0), 0.01));

	// Every world's water animals: colours in range, fish, rays and sharks dark above and pale below (countershaded), a
	// shark's fin drawn its fin height over the water and FinBelowM under it.
	int32 Animals = 0;
	for (const TCHAR* World : { TEXT("RayHubbard"), TEXT("GalvestonBay"), TEXT("GulfPassage"), TEXT("Marseille"), TEXT("TexasCoast") })
	{
		FString Text;
		if (!TestTrue(FString::Printf(TEXT("%s.wildlife.json is staged"), World),
			FFileHelper::LoadFileToString(Text, *(FLakeData::DefaultDirectory() / FString(World) + TEXT(".wildlife.json"))))) continue;
		Sailing::FWildlifeTable T;
		std::string Error;
		if (!TestTrue(FString::Printf(TEXT("%s's table loads"), World), T.LoadText(TCHAR_TO_UTF8(*Text), &Error))) continue;
		for (const Sailing::FWaterAnimal& A : T.WaterLife)
		{
			++Animals;
			const AWildlifeActor::FWaterLook L = AWildlifeActor::WaterLookFor(A);
			bool bRange = L.Wet >= 0.f && L.Wet <= 1.f;
			for (int32 C = 0; C < 3; ++C) bRange &= L.Back[C] > 0.f && L.Back[C] <= 1.f && L.Belly[C] > 0.f && L.Belly[C] <= 1.f;
			const FString Id = UTF8_TO_TCHAR(A.Id.c_str());
			TestTrue(FString::Printf(TEXT("%s %s: colours in range"), World, *Id), bRange);
			if (A.Kind != "turtle")
			{
				TestTrue(FString::Printf(TEXT("%s %s: darker above than below"), World, *Id), WaterBodyTestsLocal::Lum(L.Back) < WaterBodyTestsLocal::Lum(L.Belly));
			}
			if (A.Kind == "shark")
			{
				const double FinUp = Sailing::WaterProfileFor(A).FinUpM;
				TestTrue(FString::Printf(TEXT("%s %s: a dorsal fin 0.1 to 0.5 m over the water (%.2f m)"), World, *Id, FinUp), FinUp > 0.1 && FinUp < 0.5);
			}
		}
	}
	TestTrue(*FString::Printf(TEXT("The five worlds have water animals to draw (%d)"), Animals), Animals >= 15);
	return true;
}

#endif

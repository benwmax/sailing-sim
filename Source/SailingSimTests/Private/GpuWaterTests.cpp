// docs/gpu-water/: the GPU short waves' checks (GpuWaveChecks.h), the same scripts/gpu-water-check.sh runs: the compute
// shaders' own arithmetic (Shaders/Private/SailingWaveFFTCommon.ush, read as C++) against the CPU water. No GPU needed, so
// they run headless; -SailingGpuWaterCheck in a real run holds the GPU's own maps to the CPU (the log's "GPU water check").
#include "Misc/AutomationTest.h"
#include "GpuWaveChecks.h"
#include "GpuWakeReference.h"
#include "GpuSprayReference.h"
#include "GpuSprayPool.h"
#include "Materials/MaterialInterface.h"
#include "UObject/SoftObjectPath.h"
#include "BoatModel.h"
#include "WakeGrid.h"
#include "WaterSurface.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace Sailing;

namespace
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	bool Report(FAutomationTestBase& Test, const FGpuWaveCheck& Check)
	{
		for (const std::string& Line : Check.Lines) Test.AddInfo(UTF8_TO_TCHAR(Line.c_str()));
		Test.TestTrue(UTF8_TO_TCHAR(Check.Name.c_str()), Check.bPass);
		return true;
	}
}

#define GPU_WATER_TEST(Name) \
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGpuWater##Name##Test, "SailingSim.Visual.GpuWater." #Name, Flags) \
	bool FGpuWater##Name##Test::RunTest(const FString& Parameters) { return Report(*this, GpuWaveChecks::Name()); }

GPU_WATER_TEST(MatchesCpu)
GPU_WATER_TEST(LongClock)
GPU_WATER_TEST(CapJacobian)
GPU_WATER_TEST(FoldTable)
GPU_WATER_TEST(Mips)
GPU_WATER_TEST(RoundTrip)
GPU_WATER_TEST(WakeExactSteps)
GPU_WATER_TEST(WakeKelvin)
GPU_WATER_TEST(WakeFrameTime)
GPU_WATER_TEST(WakeBubbles)
GPU_WATER_TEST(WakeLap)
GPU_WATER_TEST(WakeFineGrid)
GPU_WATER_TEST(HullFlowLayout)
GPU_WATER_TEST(SprayFly)
GPU_WATER_TEST(SprayHull)

#undef GPU_WATER_TEST

// The modes are turned to the minute, so the shader's phase never runs past 90 s in float (LongClock's bound).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGpuWaterModesBaseTest, "SailingSim.Visual.GpuWater.ModesBase", Flags)
bool FGpuWaterModesBaseTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("base at 0"), AWaterSurface::GpuModesBase(0.0), 0.0);
	TestEqual(TEXT("base at 59.99 s"), AWaterSurface::GpuModesBase(59.99), 0.0);
	TestEqual(TEXT("base at 60 s"), AWaterSurface::GpuModesBase(60.0), 60.0);
	TestEqual(TEXT("base at a day and a bit"), AWaterSurface::GpuModesBase(86400.0 + 125.5), 86400.0 + 120.0);
	return true;
}

// docs/gpu-water/ part 2: the GPU wake (its arithmetic, FGpuWakeReference) against the CPU solver it replaces, FWakeGrid, step
// by step: a hull sailing across the grid, a blow on the water, the grid moving with her, at 30 Hz and at jittery frame
// times. The same stamp feeds both (FWakeGrid::GpuStamp is StepOnce's own stamp). Three boats: a J/22 heeled at 6 kn; the
// frigate at 9 kn (docs/frigate-teeth/: her push fitted, the fill under her, her long lane; bow wave 4's limits and bone in
// her teeth); a Hobie 16 at 12 kn (bow wave 4's tunnel between her hulls).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGpuWakeMatchesWakeGridTest, "SailingSim.Visual.GpuWake.MatchesWakeGrid", Flags)
bool FGpuWakeMatchesWakeGridTest::RunTest(const FString& Parameters)
{
	for (int32 Boat = 0; Boat < 3; ++Boat)
	{
		const EBoatType Type = Boat == 0 ? EBoatType::J22 : (Boat == 1 ? EBoatType::Commonwealth : EBoatType::Hobie16);
		const FBoatConfig Config = Boat == 0 ? FBoatConfig() : FBoatConfig::Make(Type);
		if (!TestTrue(FString::Printf(TEXT("%hs has a hull"), BoatTypeName(Type)), !Config.Hulls.empty())) return false;
		const std::vector<FHullShape> Shapes = Config.Hulls;
		const FWakeGrid::FLimits Limits = FWakeGrid::LimitsFor(float(Config.WaterlineLength));
		float TX0 = 0.f, TX1 = 0.f, TY0 = 0.f, TY1 = 0.f;
		const bool bTunnel = FWakeGrid::TunnelFor(Shapes, TX0, TX1, TY0, TY1);
		for (int32 Mode = 0; Mode < 2; ++Mode)
		{
			const int32 N = 128;
			const float Cell = Boat == 1 ? 0.4f : 0.25f;   // the frigate on a 51 m grid, so it moves within the run
			FWakeGrid Cpu;
			Cpu.Init(N, Cell);
			FGpuWakeReference Ref;
			Ref.Init(N, Cell);
			const FVector2D Start(1000.3, -2000.7);
			const FVector2D Dir(FMath::Cos(0.3), FMath::Sin(0.3));
			const float Speed = Boat == 0 ? 3.f : (Boat == 1 ? 4.6f : 6.2f);
			Cpu.Follow(Start);
			TArray<FWakeGrid::FHull> Hulls;
			for (size_t S = 0; S < Shapes.size(); ++S)
			{
				FWakeGrid::FHull H;
				H.Shape = &Shapes[S];
				H.CanoeDepth = Boat == 0 ? 0.25f : (Boat == 1 ? 4.2f : 0.12f);   // about FBoatModel::HullDepth at rest
				H.Heading = 0.3f;
				H.Heel = Boat == 0 ? 0.15f : 0.03f;
				H.Sink = 0.02f;
				H.Speed = Speed;
				H.MaxDepth = Limits.MaxDepth;
				H.MaxHeight = Limits.MaxHeight;
				H.BowFoamFroude = Limits.BowFoamFroude;
				if (bTunnel && S == 0) { H.TunnelX0 = TX0; H.TunnelX1 = TX1; H.TunnelY0 = TY0; H.TunnelY1 = TY1; }
				Hulls.Add(H);
			}
			Ref.StateLimit = Cpu.StateLimit();
			Ref.bFillFitted = Cpu.bFillFitted;
			const float Steps[] = { 1.f / 45.f, 1.f / 60.f, 1.f / 38.f, 1.f / 52.f };
			double T = 0.0;
			double WorstH = 0.0, WorstDrawn = 0.0, WorstFold = 0.0, WorstSlick = 0.0, WorstFoamShare = 0.0;
			double MostFill = 0.0, MostTunnel = 0.0, MostLane = 0.0;
			int32 Shifts = 0;
			for (int32 Step = 0; Step < 150; ++Step)
			{
				const float Dt = Mode == 0 ? FWakeGrid::kStepSeconds : Steps[Step % 4];
				for (FWakeGrid::FHull& H : Hulls) H.Position = Start + Dir * (double(Speed) * T);
				// The grid follows her (whole cells), as both solvers move it.
				const FVector2D Before = Cpu.Origin();
				Cpu.Follow(Hulls[0].Position);
				const FVector2D Moved = (Cpu.Origin() - Before) / double(Cell);
				if (!Moved.IsNearlyZero())
				{
					Ref.Shift(FMath::RoundToInt(Moved.X), FMath::RoundToInt(Moved.Y));
					++Shifts;
				}
				if (Step == 20)
				{
					FWakeGrid::FKick K;
					K.At = Hulls[0].Position + FVector2D(-Dir.Y, Dir.X) * 2.0;
					K.Radius = 0.5f;
					K.Down = 0.8f;
					K.Foam = 0.9f;
					K.Calm = 0.6f;
					TArray<FWakeGrid::FKick> Kicks;
					Kicks.Add(K);
					Cpu.ApplyKicks(Kicks);
					FGpuWakeReference::FKick Rk;
					Rk.X = float(K.At.X - Cpu.Origin().X);
					Rk.Y = float(K.At.Y - Cpu.Origin().Y);
					Rk.Radius = K.Radius;
					Rk.Down = K.Down;
					Rk.Foam = K.Foam;
					Rk.Calm = K.Calm;
					Ref.ApplyKicks({ Rk });
				}
				FWakeGrid::FGpuStamp Stamp;
				Cpu.GpuStamp(Hulls, Stamp);
				FGpuWakeReference::FStamp RefStamp;
				RefStamp.Depth.assign(size_t(N) * N, 0.f);
				RefStamp.Stir = RefStamp.Push = RefStamp.Tunnel = RefStamp.Lane = RefStamp.StirMid = RefStamp.Depth;
				for (int32 I = 0; I < Stamp.Cells.Num(); ++I)
				{
					const FVector4f A = Stamp.Values[2 * I], B = Stamp.Values[2 * I + 1];
					RefStamp.Depth[Stamp.Cells[I]] = A.X;
					RefStamp.Stir[Stamp.Cells[I]] = A.Y;
					RefStamp.StirMid[Stamp.Cells[I]] = A.Z;
					RefStamp.Push[Stamp.Cells[I]] = A.W;
					RefStamp.Tunnel[Stamp.Cells[I]] = B.X;
					RefStamp.Lane[Stamp.Cells[I]] = B.Y;
					MostTunnel = FMath::Max(MostTunnel, double(B.X));
				}
				std::vector<FGpuWakeReference::FHullNear> Near;
				for (const FWakeGrid::FHull& H : Hulls)
				{
					FVector4f Place, Terms;
					if (!Cpu.GpuHullTerms(H, Place, Terms)) continue;
					FGpuWakeReference::FHullNear Hn;
					Hn.X = Place.X;
					Hn.Y = Place.Y;
					Hn.ReachSq = Place.Z;
					Hn.MaxHeight = Place.W;
					Hn.NearStir = Terms.X;
					Hn.Froude = Terms.Y;
					Hn.BowFoamFroude = Terms.W;
					Near.push_back(Hn);
				}
				Ref.LaneLife = Cpu.LaneLifeFor(Hulls);
				Cpu.StepOnceForTest(Dt, Hulls);
				Ref.Step(Dt, RefStamp, Near);
				T += Dt;

				double MaxH = 1e-6, DH = 0.0, DDrawn = 0.0, DFold = 0.0, DSlick = 0.0;
				int32 FoamOff = 0;
				for (int32 I = 0; I < N * N; ++I)
				{
					MaxH = FMath::Max(MaxH, double(FMath::Abs(Cpu.Heights()[I])));
					DH = FMath::Max(DH, double(FMath::Abs(Cpu.Heights()[I] - Ref.H[I])));
					DDrawn = FMath::Max(DDrawn, double(FMath::Abs(Cpu.DrawnHeight(I) - Ref.DrawnAt(I / N, I % N))));
					DFold = FMath::Max(DFold, double(FMath::Abs(Cpu.Fold()[I] - Ref.Fold[I])));
					DSlick = FMath::Max(DSlick, double(FMath::Abs(Cpu.Slick()[I] - Ref.Slick[I])));
					if (FMath::Abs(Cpu.Foam()[I] - Ref.Foam[I]) > 0.02f) ++FoamOff;
					MostFill = FMath::Max(MostFill, double(Ref.Fill[I]));
					MostLane = FMath::Max(MostLane, double(Ref.LaneFoam[I]));
				}
				WorstH = FMath::Max(WorstH, DH / MaxH);
				WorstDrawn = FMath::Max(WorstDrawn, DDrawn / MaxH);
				WorstFold = FMath::Max(WorstFold, DFold);
				WorstSlick = FMath::Max(WorstSlick, DSlick);
				WorstFoamShare = FMath::Max(WorstFoamShare, double(FoamOff) / double(N * N));
			}
			const FString Name = FString::Printf(TEXT("%hs, %s"), BoatTypeName(Type), Mode == 0 ? TEXT("30 Hz") : TEXT("frame times"));
			AddInfo(FString::Printf(TEXT("%s: height %.2e of its largest (drawn %.2e), fold %.2e, slick %.2e, foam off by 0.02 in %.3f%% of cells; %d grid moves; most fill %.3f m, tunnel %.2f, lane %.2f"),
				*Name, WorstH, WorstDrawn, WorstFold, WorstSlick, 100.0 * WorstFoamShare, Shifts, MostFill, MostTunnel, MostLane));
			TestTrue(FString::Printf(TEXT("%s: heights match (3e-3 of the largest; 0.4e-3 to 0.9e-3 in the cloud: float transforms of two kinds over 150 steps)"), *Name), WorstH < 3e-3);
			TestTrue(FString::Printf(TEXT("%s: drawn heights match (3e-3)"), *Name), WorstDrawn < 3e-3);
			TestTrue(FString::Printf(TEXT("%s: fold matches (1e-3)"), *Name), WorstFold < 1e-3);
			TestTrue(FString::Printf(TEXT("%s: slick matches (1e-3)"), *Name), WorstSlick < 1e-3);
			TestTrue(FString::Printf(TEXT("%s: foam matches (under 0.2%% of cells off by 0.02)"), *Name), WorstFoamShare < 0.002);
			TestTrue(FString::Printf(TEXT("%s: the grid moved with her"), *Name), Shifts > 0);
			if (Boat == 1)
			{
				TestTrue(FString::Printf(TEXT("%s: her push is fitted (a fill under her) and she lays a lane"), *Name), MostFill > 0.05 && MostLane > 0.3);
			}
			if (Boat == 2) TestTrue(FString::Printf(TEXT("%s: water between her hulls"), *Name), MostTunnel > 0.3);
		}
	}
	return true;
}

// docs/gpu-spray/ (V6): the GPU spray's quads (SailingSprayCommon.ush's SP_QuadFor, read as C++) against the CPU's own
// (AWaterSurface::SprayQuadFor) for every kind over its life, near and far, still and streaking, rising and falling.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGpuSprayQuadMatchesCpuTest, "SailingSim.Visual.GpuSpray.QuadMatchesCpu", Flags)
bool FGpuSprayQuadMatchesCpuTest::RunTest(const FString& Parameters)
{
	float Worst = 0.f;
	int32 Cases = 0;
	for (int32 Kind = 0; Kind < 4; ++Kind)
	{
		for (const float Size : { 0.05f, 0.3f, 1.2f })
		{
			for (int32 L = 0; L <= 10; ++L)
			{
				for (const float Dist : { 3.f, 24.f, 37.f, 80.f })
				{
					for (const float Across : { 0.f, 2.5f, 14.f })
					{
						for (const float Rise : { 3.f, -4.f })
						{
							const AWaterSurface::FSprayQuad C = AWaterSurface::SprayQuadFor(AWaterSurface::ESprayKind(Kind), Size, L / 10.f, Dist, Across, Rise);
							const GpuSpray::FQuad G = GpuSpray::QuadFor(Kind, Size, L / 10.f, Dist, Across, Rise);
							const float Off = FMath::Max(FMath::Max(FMath::Abs(G.Length - C.Length), FMath::Abs(G.Width - C.Width)) / FMath::Max(C.Length, 0.01f),
								FMath::Max(FMath::Abs(G.Alpha - C.Alpha), FMath::Abs(G.Grain - C.Grain)));
							Worst = FMath::Max(Worst, Off);
							++Cases;
						}
					}
				}
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d quads, worst difference %.2e (size relative, alpha and grain absolute)"), Cases, Worst));
	TestTrue(TEXT("SP_QuadFor = SprayQuadFor within 1e-4"), Worst < 1e-4f);
	for (const float G : { 0.f, 0.3f, 0.6f, 0.8f, 1.f })
	{
		TestTrue(*FString::Printf(TEXT("ink per alpha at grain %.1f"), G), FMath::IsNearlyEqual(GpuSpray::InkPerAlpha(G), AWaterSurface::SprayInkPerAlpha(G), 1e-6f));
	}
	return true;
}

// V6: the CPU's slots for the GPU's drops (FGpuSprayPool): a ring of free slots, held until each drop's estimated end, full
// when every slot is held; a thrown drop's end comes where its flight falls back through the sea it left.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGpuSprayPoolTest, "SailingSim.Visual.GpuSpray.Pool", Flags)
bool FGpuSprayPoolTest::RunTest(const FString& Parameters)
{
	FGpuSprayPool Pool;
	Pool.Init(256);
	Pool.BeginFrame(0.0);
	TestEqual(TEXT("empty pool"), Pool.LiveCount(), 0);
	TSet<int32> Seen;
	for (int32 I = 0; I < 256; ++I)
	{
		const int32 S = Pool.Take(0.0, 1.0 + I * 0.001, I % 4 == 0);
		TestTrue(TEXT("a slot while there is room"), S != INDEX_NONE);
		Seen.Add(S);
	}
	TestEqual(TEXT("every slot handed out once"), Seen.Num(), 256);
	TestEqual(TEXT("full: no slot"), Pool.Take(0.0, 1.0, false), int32(INDEX_NONE));
	Pool.BeginFrame(1.1);   // the first hundred have ended
	TestEqual(TEXT("held at 1.1 s"), Pool.LiveCount(), 155);
	TestEqual(TEXT("bow crash's held"), Pool.BowLiveCount(), 38);
	const int32 Next = Pool.Take(1.1, 2.0, false);
	TestTrue(TEXT("a freed slot comes back"), Next >= 0 && Next <= 100);

	// A drop thrown up at 4 m/s from the sea in still air falls back through it after about 0.75 s (ballistic 0.82 s, less
	// with the drag); one 2 m up falling from rest about 0.65 s; mist lives its life.
	const float Up = FGpuSprayPool::PredictEnd(FVector(0.0, 0.0, 4.0), 0, FVector::ZeroVector, 3.f, 0.f);
	const float Down = FGpuSprayPool::PredictEnd(FVector::ZeroVector, 0, FVector::ZeroVector, 3.f, 2.f);
	AddInfo(FString::Printf(TEXT("thrown up at 4 m/s: end %.2f s; dropped from 2 m: end %.2f s"), Up, Down));
	TestTrue(TEXT("thrown up: back down in 0.6-0.95 s"), Up > 0.6f && Up < 0.95f);
	TestTrue(TEXT("dropped from 2 m: 0.6-0.9 s"), Down > 0.6f && Down < 0.9f);
	TestEqual(TEXT("short life first"), FGpuSprayPool::PredictEnd(FVector(0.0, 0.0, 4.0), 0, FVector::ZeroVector, 0.3f, 0.f), 0.3f);
	TestEqual(TEXT("mist: its life"), FGpuSprayPool::PredictEnd(FVector(0.0, 0.0, 1.0), 2, FVector::ZeroVector, 2.f, 0.f), 2.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGpuSpraySlotsTest, "SailingSim.Visual.GpuSpray.MaterialSlots", Flags)
bool FGpuSpraySlotsTest::RunTest(const FString&)
{
	const FSoftObjectPath Path(TEXT("/Game/Materials/M_SprayGpu.M_SprayGpu"));
	UMaterialInterface* Mat = Cast<UMaterialInterface>(Path.TryLoad());
	if (!TestNotNull(TEXT("GPU spray material is cooked"), Mat)) return false;
	float Stride = 0.f;
	TestTrue(TEXT("GPU spray uses two-coordinate slot addresses"),
		Mat->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("SprayTexelsPerSlot")), Stride));
	TestEqual(TEXT("The render texture stores three texels per particle"), Stride, 3.f);
	return true;
}

#endif

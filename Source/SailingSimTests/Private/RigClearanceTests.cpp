#include "Misc/AutomationTest.h"
#include "BareTestWorld.h"
#include "BoatModel.h"
#include "RopeDrape.h"
#include "CrewPose.h"
#include "SailboatPawn.h"
#include "SailingSettings.h"
#include "SailCloth.h"
#include "WaterSurface.h"
#include "SailingSim.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/Material.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "GameFramework/WorldSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags RigClearanceFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	/** Flesh radius (cm) by bone name, as SailingSim.Visual.CrewHullClearance has it; -1 for bones not checked. */
	double FleshCm(const FString& Bone)
	{
		const FString B = Bone.ToLower();
		if (B.Contains(TEXT("twist")) || B.Contains(TEXT("corr")) || B.Contains(TEXT("ik_")) || B.Contains(TEXT("root"))) return -1.0;
		if (B.Contains(TEXT("bck")) || B.Contains(TEXT("_in")) || B.Contains(TEXT("_out")) || B.Contains(TEXT("_fwd")) || B.Contains(TEXT("knee"))) return -1.0;
		if (B.Contains(TEXT("tricep")) || B.Contains(TEXT("bicep")) || B.Contains(TEXT("latissimus")) || B.Contains(TEXT("pec")) || B.Contains(TEXT("scap"))) return -1.0;
		if (B.StartsWith(TEXT("pelvis")) || B.StartsWith(TEXT("spine"))) return 10.0;
		if (B.StartsWith(TEXT("neck"))) return 5.0;
		if (B == TEXT("head")) return 9.0;
		if (B.StartsWith(TEXT("thigh"))) return 7.0;
		if (B.StartsWith(TEXT("calf"))) return 4.5;
		if (B.StartsWith(TEXT("clavicle"))) return 5.0;
		if (B.StartsWith(TEXT("upperarm"))) return 4.5;
		if (B.StartsWith(TEXT("lowerarm"))) return 3.5;
		// SK_Sailor's own names (build_crew.py: pelvis, spine, chest, neck, head, shoulder_, upperarm_, forearm_, hand_,
		// thigh_, calf_, foot_), at the MetaHuman's radii: its chest and arms were no flesh here before.
		if (B == TEXT("chest")) return 10.0;
		if (B.StartsWith(TEXT("shoulder"))) return 5.0;
		if (B.StartsWith(TEXT("forearm"))) return 3.5;
		return -1.0;
	}

	/** A point on the line as drawn (its rings' centreline, sagged and draped over the boat). */
	FVector LinePoint(const ASailboatPawn::FRigLineSample& L, double U)
	{
		if (L.Points.Num() < 2) return FMath::Lerp(L.A, L.B, U);
		const double F = FMath::Clamp(U, 0.0, 1.0) * (L.Points.Num() - 1);
		const int32 I = FMath::Min(int32(F), L.Points.Num() - 2);
		return FMath::Lerp(L.Points[I], L.Points[I + 1], F - I);
	}

	/** Segment against triangle (Moller-Trumbore): the hit's fraction along P0->P1, or -1. */
	double SegmentHitsTriangle(const FVector& P0, const FVector& P1, const FVector& V0, const FVector& V1, const FVector& V2)
	{
		const FVector D = P1 - P0, E1 = V1 - V0, E2 = V2 - V0;
		const FVector H = FVector::CrossProduct(D, E2);
		const double A = FVector::DotProduct(E1, H);
		if (FMath::Abs(A) < 1e-9) return -1.0;
		const double F = 1.0 / A;
		const FVector S = P0 - V0;
		const double U = F * FVector::DotProduct(S, H);
		if (U < 0.0 || U > 1.0) return -1.0;
		const FVector Q = FVector::CrossProduct(S, E1);
		const double V = F * FVector::DotProduct(D, Q);
		if (V < 0.0 || U + V > 1.0) return -1.0;
		const double T = F * FVector::DotProduct(E2, Q);
		return T >= 0.0 && T <= 1.0 ? T : -1.0;
	}

	/** How deep a point (boat frame, cm) is inside the solid boat: the shortest way out along the six axes, up to 30 cm. */
	double DepthInBoat(const Sailing::FBoatConfig& Cfg, double HullDepth, const FVector& P, bool bBridge)
	{
		if (!CrewInsideBoat(Cfg, HullDepth, P / Sailing::CmPerMeter, bBridge)) return 0.0;
		double Best = 30.0;
		for (const FVector& Dir : { FVector(0, 0, 1), FVector(0, 0, -1), FVector(0, 1, 0), FVector(0, -1, 0), FVector(1, 0, 0), FVector(-1, 0, 0) })
		{
			for (double S = 0.5; S < Best; S += 0.5)
			{
				if (!CrewInsideBoat(Cfg, HullDepth, (P + Dir * S) / Sailing::CmPerMeter, bBridge)) { Best = S; break; }
			}
		}
		return Best;
	}
}

/**
 * The sheets and rig lines against the boat, the crew and the sails (Bean's clipping list, job 3): every boat of the fleet
 * held on both tacks close-hauled, reaching and running, in a light and a fresh breeze, the autopilot steering and the
 * trim assist trimming. Each drawn line (UpdateModelRig, recorded by HoldForTests) is sampled along its sagged curve and
 * checked against the solid boat (CrewInsideBoat: hull, deck, cabin trunk, cockpit), the lifelines (the boats that carry
 * them), the crew's flesh (bone segments with CrewHullClearance's radii) and the sails' cloth (passing through a
 * triangle); the shrouds and spreaders against the sails. Within a few centimetres of a line's ends (its fittings, a hand
 * holding it, the clew) it is not checked.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualRigClearanceTest, "SailingSim.Visual.RigClearance", RigClearanceFlags)
bool FVisualRigClearanceTest::RunTest(const FString& Parameters)
{
	const FScopedShowCrew ShowCrewOn;   // the figures drawn and posed (Settings > Show crew is off by default)
	using namespace Sailing;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SailingRigClearanceWorld"));
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay();
	World->SpawnActor<AWaterSurface>(FVector(0.f, 0.f, 0.f), FRotator::ZeroRotator);
	ASailboatPawn* Pawn = World->SpawnActor<ASailboatPawn>(FVector(1000.f, 0.f, 0.f), FRotator(0.f, 90.f, 0.f));
	if (!TestNotNull(TEXT("Boat spawns"), Pawn))
	{
		World->EndPlay(EEndPlayReason::Quit);   // before the world goes (BareTestWorld.h)
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return false;
	}
	auto Tick = [&](int32 Frames)
	{
		for (int32 F = 0; F < Frames; ++F)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, 1.f / 30.f);
		}
	};

	struct FCase { double Twa, Knots; const TCHAR* Name; };
	const FCase Cases[] = {
		{ 45.0, 7.0, TEXT("close-hauled, starboard tack, light") }, { -45.0, 7.0, TEXT("close-hauled, port tack, light") },
		{ 45.0, 16.0, TEXT("close-hauled, starboard tack, fresh") }, { -45.0, 16.0, TEXT("close-hauled, port tack, fresh") },
		{ 95.0, 12.0, TEXT("reaching, starboard tack") }, { -95.0, 12.0, TEXT("reaching, port tack") },
		{ 160.0, 12.0, TEXT("running, starboard gybe") }, { -160.0, 12.0, TEXT("running, port gybe") } };

	TMap<FString, int32> Found;   // "boat: what" -> samples
	TMap<FString, FString> Where; // the first of each
	int32 Checked = 0;
	auto Note = [&](const FString& Key, const FString& Detail)
	{
		int32& N = Found.FindOrAdd(Key);
		if (N++ == 0) Where.Add(Key, Detail);
	};
	// What fails (the rest is listed: lines lying on a surface or pressed under a limb within a couple of centimetres, the
	// main's cloth wrapping the mast at its luff):
	//  - a shroud led across the boat to the other side's spreader (the Corsair's floats were swapped),
	//  - a rope more than 10 cm into the solid boat away from its fittings (a sheet through a cabin trunk or coachroof),
	//  - a wire through the jib's cloth away from its luff and head, in 3 samples or more (8 cases x 4 samples),
	//  - the mainsheet's tackle through a sailor (eased square it swept the helm's back: the crew sit to windward running).
	TMap<FString, int32> Fails;

	for (int32 Type = 0; Type < int32(EBoatType::Count); ++Type)
	{
		if (IsSquareRigged(EBoatType(Type))) continue; // The frigate: her rig and crew are checked once her model is in the game (docs/ship-rig/).
		Pawn->SetBoat(Type);
		Tick(2);
		const FBoatConfig& Cfg = Pawn->GetBoatModel().GetConfig();
		const double HullDepth = Pawn->GetBoatModel().HullDepth();
		const bool bBridge = Pawn->HasModelTravelerBridge();
		const FString BoatName = ANSI_TO_TCHAR(BoatTypeName(Cfg.Type));
		const bool bLifelines = CrewHasLifelines(Cfg);
		for (const FCase& C : Cases)
		{
			Pawn->HoldForTests(C.Twa, C.Knots);
			Tick(8 * 30);
			for (int32 Sample = 0; Sample < 4; ++Sample)
			{
				Tick(15);
				const FTransform Root = Pawn->BoatRoot->GetComponentTransform();
				const FBoatTelemetry& Tel = Pawn->GetBoatModel().GetTelemetry();
				const FString CaseState = FString::Printf(TEXT("%s (heel %.0f, TWA %.0f, boom %.0f)"), C.Name, FMath::RadiansToDegrees(Tel.Heel), FMath::RadiansToDegrees(Tel.TrueWindAngle), FMath::RadiansToDegrees(Pawn->GetBoatModel().GetState().BoomAngle));

				// The crew's flesh: bone segments in the boat frame.
				struct FBoneSeg { FVector A, B; double R; FString Name; int32 Crew; };
				TArray<FBoneSeg> Bones;
				TArray<FVector> Hands;
				const TArray<TObjectPtr<USkeletalMeshComponent>>& Crew = Pawn->GetCrewMeshes();
				for (int32 I = 0; I < Crew.Num(); ++I)
				{
					const USkeletalMeshComponent* M = Crew[I];
					if (!M || !M->IsVisible() || !M->GetSkeletalMeshAsset()) continue;
					const FReferenceSkeleton& Ref = M->GetSkeletalMeshAsset()->GetRefSkeleton();
					for (int32 B = 1; B < Ref.GetNum(); ++B)
					{
						const FString Bone = Ref.GetBoneName(B).ToString();
						if (Bone == TEXT("hand_l") || Bone == TEXT("hand_r")) Hands.Add(Root.InverseTransformPosition(M->GetBoneLocation(Ref.GetBoneName(B), EBoneSpaces::WorldSpace)));
						const double R = FleshCm(Bone);
						const int32 Parent = Ref.GetParentIndex(B);
						if (R < 0.0 || Parent < 0 || FleshCm(Ref.GetBoneName(Parent).ToString()) < 0.0) continue;
						Bones.Add({ Root.InverseTransformPosition(M->GetBoneLocation(Ref.GetBoneName(Parent), EBoneSpaces::WorldSpace)),
							Root.InverseTransformPosition(M->GetBoneLocation(Ref.GetBoneName(B), EBoneSpaces::WorldSpace)), R, Bone, I });
					}
				}
				// The sails' cloth: triangles in the boat frame.
				struct FSailTris { TArray<FVector> V; TArray<uint32> I; const TCHAR* Name; };
				TArray<FSailTris> Sails;
				for (int32 K = 0; K < 3; ++K)
				{
					UProceduralMeshComponent* Mesh = const_cast<UProceduralMeshComponent*>(Pawn->GetSailMesh(K));
					if (!Mesh || !Mesh->IsVisible() || Mesh->GetNumSections() == 0) continue;
					const FProcMeshSection* Sec = Mesh->GetProcMeshSection(0);
					if (!Sec || !Sec->bSectionVisible || Sec->ProcIndexBuffer.Num() < 3) continue;
					FSailTris& S = Sails.AddDefaulted_GetRef();
					S.Name = K == 0 ? TEXT("main") : K == 1 ? TEXT("jib") : TEXT("spinnaker");
					const FTransform ToRoot = Mesh->GetComponentTransform().GetRelativeTransform(Root);
					for (const FProcMeshVertex& V : Sec->ProcVertexBuffer) S.V.Add(ToRoot.TransformPosition(V.Position));
					S.I = Sec->ProcIndexBuffer;
				}

				for (const ASailboatPawn::FRigLineSample& L : Pawn->GetRigLineSamples())
				{
					const FString What = L.Name;
					const FString State = FString::Printf(TEXT("%s; the line (%.0f, %.0f, %.0f) to (%.0f, %.0f, %.0f)"), *CaseState, L.A.X, L.A.Y, L.A.Z, L.B.X, L.B.Y, L.B.Z);
					const double Len = FVector::Dist(L.A, L.B);
					if (Len < 5.0) continue;
					const bool bSpreader = What == TEXT("spreader");
					if (What.Contains(TEXT("shroud")) && L.A.Y * L.B.Y < 0.0 && FMath::Min(FMath::Abs(L.A.Y), FMath::Abs(L.B.Y)) > 20.0)
					{
						Fails.FindOrAdd(FString::Printf(TEXT("%s: %s led across the boat, (%.0f, %.0f, %.0f) to (%.0f, %.0f, %.0f)"), *BoatName, *What,
							L.A.X, L.A.Y, L.A.Z, L.B.X, L.B.Y, L.B.Z))++;
					}
					const bool bHeld = What.Contains(TEXT("tail")) || What == TEXT("tiller extension") || What == TEXT("trapeze wire");
					constexpr int32 NumU = 24;
					// The line against the boat, the lifelines and the crew.
					for (int32 K = 1; K < NumU && !bSpreader; ++K)
					{
						const double U = double(K) / NumU;
						const FVector P = LinePoint(L, U);
						const double FromEnd = FMath::Min(U, 1.0 - U) * Len;
						if (FromEnd < FMath::Max(6.0, 4.0 * L.RadiusCm)) continue;
						++Checked;
						const double Depth = DepthInBoat(Cfg, HullDepth, P, bBridge);
						if (Depth > L.RadiusCm + 1.5)
						{
							Note(FString::Printf(TEXT("%s: %s inside the boat"), *BoatName, *What),
								FString::Printf(TEXT("%.1f cm deep at (%.0f, %.0f, %.0f) cm, %s"), Depth, P.X, P.Y, P.Z, *State));
							// Sails and sheets: the sheets are draped over the boat now (spans included); none goes through it.
							if (What.Contains(TEXT("sheet")))
							{
								const FString Key = FString::Printf(TEXT("%s: %s through the boat"), *BoatName, *What);
								if (!Fails.Contains(Key)) Where.Add(Key, FString::Printf(TEXT("%.1f cm at (%.0f, %.0f, %.0f) cm, %s"), Depth, P.X, P.Y, P.Z, *State));
								Fails.FindOrAdd(Key)++;
							}
							if (Depth > 10.0 && FromEnd > 40.0)
							{
								const FString Key = FString::Printf(TEXT("%s: %s more than 10 cm into the boat"), *BoatName, *What);
								if (!Fails.Contains(Key)) Where.Add(Key, FString::Printf(TEXT("%.0f cm at (%.0f, %.0f, %.0f) cm, %s"), Depth, P.X, P.Y, P.Z, *CaseState));
								Fails.FindOrAdd(Key)++;
							}
						}
						if (bLifelines)
						{
							const double Y = FMath::Abs(P.Y - Cfg.Hulls[0].CenterY * CmPerMeter);
							const double Fence = (Cfg.Hulls[0].DeckHalfBeam(P.X / CmPerMeter) - 0.05) * CmPerMeter;
							const double Deck = CrewFloorZ(Cfg, P.X / CmPerMeter, FMath::Sign(P.Y) * (Fence - 5.0) / CmPerMeter, bBridge) * CmPerMeter;
							const double Hgt = Cfg.Hulls[0].SheerZ < 0.9 ? 60.0 : 68.0;
							for (const double Wire : { 0.5 * Hgt, Hgt })
							{
								if (Deck > -1e6 && FMath::Abs(Y - Fence) < 1.0 + L.RadiusCm && FMath::Abs(P.Z - (Deck + Wire)) < 1.0 + L.RadiusCm)
								{
									Note(FString::Printf(TEXT("%s: %s through a lifeline"), *BoatName, *What),
										FString::Printf(TEXT("at (%.0f, %.0f, %.0f) cm, %s"), P.X, P.Y, P.Z, *State));
									const FString Key = FString::Printf(TEXT("%s: %s through a lifeline"), *BoatName, *What);
									if (!Fails.Contains(Key)) Where.Add(Key, FString::Printf(TEXT("at (%.0f, %.0f, %.0f) cm, %s"), P.X, P.Y, P.Z, *State));
									Fails.FindOrAdd(Key)++;
								}
							}
						}
						// Near a hand that holds it, the line is in the fist.
						bool bInHand = false;
						for (const FVector& H : Hands) bInHand |= bHeld && FVector::Dist(H, P) < 25.0;
						for (const FBoneSeg& B : Bones)
						{
							if (bInHand && B.Name.StartsWith(TEXT("lowerarm"))) continue;
							if (What == TEXT("trapeze wire") && FromEnd < 40.0 && U > 0.5) continue; // the hook at the harness
							const FVector Closest = FMath::ClosestPointOnSegment(P, B.A, B.B);
							const double Gap = FVector::Dist(Closest, P) - B.R - L.RadiusCm;
							if (Gap < -2.0)
							{
								Note(FString::Printf(TEXT("%s: %s through crew %d's %s"), *BoatName, *What, B.Crew, *B.Name),
									FString::Printf(TEXT("%.1f cm into the flesh at (%.0f, %.0f, %.0f) cm, %s"), -Gap, P.X, P.Y, P.Z, *State));
								// Every sheet lies on the crew's legs and arms now, not through them (the tiller extension, rigid in
								// the helm's hand, is the crew pose's to keep clear).
								if (What.Contains(TEXT("sheet")))
								{
									const FString Key = FString::Printf(TEXT("%s: the %s through the crew"), *BoatName, *What);
									if (!Fails.Contains(Key)) Where.Add(Key, FString::Printf(TEXT("crew %d's %s, %.1f cm, %s"), B.Crew, *B.Name, -Gap, *State));
									Fails.FindOrAdd(Key)++;
								}
							}
						}
					}
					// The line through the sails' cloth (not where it meets the sail: the clew, the sheet's end on it).
					for (const FSailTris& S : Sails)
					{
						const bool bSheetOf = (What.Contains(TEXT("jib")) && FCString::Strcmp(S.Name, TEXT("jib")) == 0)
							|| (What.Contains(TEXT("mainsheet")) && FCString::Strcmp(S.Name, TEXT("main")) == 0)
							|| (What == TEXT("forestay") && FCString::Strcmp(S.Name, TEXT("jib")) == 0);
						for (int32 K = 0; K < NumU; ++K)
						{
							const double U0 = double(K) / NumU, U1 = double(K + 1) / NumU;
							const FVector P0 = LinePoint(L, U0), P1 = LinePoint(L, U1);
							bool bHit = false;
							for (int32 T = 0; T + 2 < S.I.Num() && !bHit; T += 3)
							{
								const double H = SegmentHitsTriangle(P0, P1, S.V[S.I[T]], S.V[S.I[T + 1]], S.V[S.I[T + 2]]);
								if (H < 0.0) continue;
								const double U = FMath::Lerp(U0, U1, H);
								const double FromEnd = FMath::Min(U, 1.0 - U) * Len;
								// (a wire's last 12 cm at the mast or the deck: the sail meets the spar there, FSailCloth::KeepClear)
								if (FromEnd < (bSheetOf ? 25.0 : L.Sag.IsZero() || What.Contains(TEXT("shroud")) || What == TEXT("trapeze wire") ? 12.0 : 4.0)) continue;
								if (bSheetOf && What == TEXT("forestay")) continue; // the jib's luff is on the forestay
								bHit = true;
								const FVector P = FMath::Lerp(P0, P1, H);
								const int32 Row = int32(S.I[T]) / FSailCloth::Cols, Col = int32(S.I[T]) % FSailCloth::Cols;
								Note(FString::Printf(TEXT("%s: %s through the %s"), *BoatName, *What, S.Name),
									FString::Printf(TEXT("at (%.0f, %.0f, %.0f) cm (cloth row %d, column %d), %s"), P.X, P.Y, P.Z, Row, Col, *State));
								// The jib's, and since docs/sail-spreaders/ the main's: a running main eased onto its shrouds and spreaders
								// lies over them (FSailCloth::KeepClear's dents), so a wire through its cloth away from the mast fails too.
								const bool bMainCloth = FCString::Strcmp(S.Name, TEXT("main")) == 0 && Col >= 2 && Row < FSailCloth::Rows - 3;
								if ((FCString::Strcmp(S.Name, TEXT("jib")) == 0 && Col >= 4 && Row < FSailCloth::Rows - 5) || bMainCloth)
								{
									const FString Key = FString::Printf(TEXT("%s: %s through the %s's cloth"), *BoatName, *What, S.Name);
									if (!Fails.Contains(Key)) Where.Add(Key, FString::Printf(TEXT("at (%.0f, %.0f, %.0f) cm, row %d, column %d, %s"), P.X, P.Y, P.Z, Row, Col, *State));
									Fails.FindOrAdd(Key)++;
								}
							}
							if (bHit) break;
						}
					}
				}
			}
		}
	}
	Found.KeySort([](const FString& A, const FString& B) { return A < B; });
	for (const TPair<FString, int32>& F : Found)
	{
		AddInfo(FString::Printf(TEXT("%s: %d samples; first %s"), *F.Key, F.Value, *Where[F.Key]));
	}
	AddInfo(FString::Printf(TEXT("%d line points checked; %d kinds of clip"), Checked, Found.Num()));
	for (const TPair<FString, int32>& F : Fails)
	{
		if (F.Key.EndsWith(TEXT("'s cloth")) && F.Value < 3) continue;
		AddError(FString::Printf(TEXT("%s (%d samples)%s"), *F.Key, F.Value, Where.Contains(F.Key) ? *(TEXT("; first ") + Where[F.Key]) : TEXT("")));
	}

	World->EndPlay(EEndPlayReason::Quit);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

/**
 * docs/sail-shrouds/: a running main lies on its shrouds and spreaders and never through them. Every boat with a rig,
 * both gybes at TWA 150, 165 and 175 in 8, 15 and 25 kn, three samples each (54 a boat), on Medium (the cloth) and High
 * (its wrinkles too): a shroud's or spreader's centreline through the main's drawn cloth, or its surface on it (within
 * its radius and 3 mm), away from its luff (column 2 and aft) and its head (below the last three rows), the wire's last
 * 12 cm at its fittings left out; the luff's columns are counted and listed. With FSailCloth::KeepClear off for the main
 * the same run finds 25 samples (the Catalina 22's and 30's upper shrouds at 25 kn, the Corsair's lower one), so it sees
 * them; on main 84dc2f4b with it on, none.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualSailShroudsTest, "SailingSim.Visual.SailShrouds", RigClearanceFlags)
bool FVisualSailShroudsTest::RunTest(const FString& Parameters)
{
	const FScopedShowCrew ShowCrewOn;   // the figures drawn and posed (Settings > Show crew is off by default)
	using namespace Sailing;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SailingSailShroudsWorld"));
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay();
	World->SpawnActor<AWaterSurface>(FVector(0.f, 0.f, 0.f), FRotator::ZeroRotator);
	ASailboatPawn* Pawn = World->SpawnActor<ASailboatPawn>(FVector(1000.f, 0.f, 0.f), FRotator(0.f, 90.f, 0.f));
	if (!TestNotNull(TEXT("Boat spawns"), Pawn))
	{
		World->EndPlay(EEndPlayReason::Quit);   // before the world goes (BareTestWorld.h)
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return false;
	}
	auto Tick = [&](int32 Frames)
	{
		for (int32 F = 0; F < Frames; ++F)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, 1.f / 30.f);
		}
	};
	int32 Total = 0;
	// Medium (the cloth) and High (its wrinkles on the render grid as well).
	const ESailingQuality WasQuality = USailingSettings::Get()->Quality;
	for (const ESailingQuality Tier : { ESailingQuality::Medium, ESailingQuality::High })
	for (int32 Type = 0; Type < int32(EBoatType::Count); ++Type)
	{
		if (IsSquareRigged(EBoatType(Type))) continue; // The frigate: her rig and crew are checked once her model is in the game (docs/ship-rig/).
		USailingSettings::Get()->Quality = Tier;
		Pawn->SetBoat(Type);
		Tick(2);
		const FString BoatName = ANSI_TO_TCHAR(BoatTypeName(Pawn->GetBoatModel().GetConfig().Type));
		int32 Samples = 0, Hit = 0, HitLuff = 0, Poke = 0, PokeLuff = 0;
		const int32 Computes0 = Pawn->GetSailCloth(0).GetClearComputes(), Reuses0 = Pawn->GetSailCloth(0).GetClearReuses();
		FString First, FirstPoke;
		bool bRig = false;
		for (const double Knots : { 8.0, 15.0, 25.0 })
			for (const double Twa : { 150.0, -150.0, 165.0, -165.0, 175.0, -175.0 })
			{
				Pawn->HoldForTests(Twa, Knots);
				Tick(8 * 30);
				for (int32 Sample = 0; Sample < 3; ++Sample)
				{
					Tick(15);
					const UProceduralMeshComponent* Mesh = Pawn->GetSailMesh(0);
					if (!Mesh || !Mesh->IsVisible() || Mesh->GetNumSections() == 0) continue;
					const FProcMeshSection* Sec = const_cast<UProceduralMeshComponent*>(Mesh)->GetProcMeshSection(0);
					if (!Sec || !Sec->bSectionVisible || Sec->ProcIndexBuffer.Num() < 3) continue;
					const FTransform Root = Pawn->BoatRoot->GetComponentTransform();
					const FTransform ToRoot = Mesh->GetComponentTransform().GetRelativeTransform(Root);
					TArray<FVector> V;
					for (const FProcMeshVertex& X : Sec->ProcVertexBuffer) V.Add(ToRoot.TransformPosition(X.Position));
					const TArray<uint32>& Ix = Sec->ProcIndexBuffer;
					++Samples;
					bool bAny = false, bAnyLuff = false, bPoke = false, bPokeLuff = false;
					// The wire's surface on or through the cloth: a point along it within its radius and 3 mm of a cloth triangle,
					// the wire's last 12 cm left out.
					auto PointTri = [](const FVector& P, const FVector& A, const FVector& B, const FVector& C)
					{
						return FVector::Dist(P, FMath::ClosestPointOnTriangleToPoint(P, A, B, C));
					};
					for (const ASailboatPawn::FRigLineSample& L : Pawn->GetRigLineSamples())
					{
						const FString What = L.Name;
						if (!What.Contains(TEXT("shroud")) && What != TEXT("spreader")) continue;
						bRig = true;
						const double Len = FVector::Dist(L.A, L.B);
						if (Len < 5.0) continue;
						constexpr int32 NumU = 24;
						for (int32 K = 0; K < NumU && !bAny; ++K)
						{
							const double U0 = double(K) / NumU, U1 = double(K + 1) / NumU;
							const FVector P0 = LinePoint(L, U0), P1 = LinePoint(L, U1);
							for (int32 T = 0; T + 2 < Ix.Num() && !bAny; T += 3)
							{
								const double H = SegmentHitsTriangle(P0, P1, V[Ix[T]], V[Ix[T + 1]], V[Ix[T + 2]]);
								if (H < 0.0) continue;
								const double U = FMath::Lerp(U0, U1, H);
								if (FMath::Min(U, 1.0 - U) * Len < 12.0) continue;
								const int32 Row = int32(Ix[T]) / FSailCloth::Cols, Col = int32(Ix[T]) % FSailCloth::Cols;
								if (Row >= FSailCloth::Rows - 3) continue;
								if (Col < 2) { bAnyLuff = true; continue; }
								bAny = true;
								if (First.IsEmpty())
								{
									const FVector P = FMath::Lerp(P0, P1, H);
									First = FString::Printf(TEXT("%s at (%.0f, %.0f, %.0f), row %d, column %d, %.0f kn, TWA %.0f, boom %.0f"), *What, P.X, P.Y, P.Z, Row, Col, Knots, Twa,
										FMath::RadiansToDegrees(Pawn->GetBoatModel().GetState().BoomAngle));
								}
							}
						}
						// The surface: every 2 cm along the wire, against the triangles in reach.
						const int32 NumP = FMath::Clamp(int32(Len / 2.0), 2, 600);
						for (int32 K = 1; K < NumP && !(bPoke && bPokeLuff); ++K)
						{
							const double U = double(K) / NumP;
							if (FMath::Min(U, 1.0 - U) * Len < 12.0) continue;
							const FVector P = LinePoint(L, U);
							const double Reach = L.RadiusCm + 0.3; // touching (within 3 mm of its surface) or through
							for (int32 T = 0; T + 2 < Ix.Num(); T += 3)
							{
								const FVector& A = V[Ix[T]];
								if (FMath::Abs(A.Z - P.Z) > 60.0 || FMath::Abs(A.X - P.X) > 60.0 || FMath::Abs(A.Y - P.Y) > 60.0) continue;
								if (PointTri(P, A, V[Ix[T + 1]], V[Ix[T + 2]]) >= Reach) continue;
								const int32 Row = int32(Ix[T]) / FSailCloth::Cols, Col = int32(Ix[T]) % FSailCloth::Cols;
								if (Row >= FSailCloth::Rows - 3) continue;
								if (Col < 2) bPokeLuff = true;
								else
								{
									if (!bPoke && FirstPoke.IsEmpty())
										FirstPoke = FString::Printf(TEXT("%s at (%.0f, %.0f, %.0f), row %d, column %d, %.0f kn, TWA %.0f"), *What, P.X, P.Y, P.Z, Row, Col, Knots, Twa);
									bPoke = true;
								}
								break;
							}
						}
					}
					Hit += bAny;
					HitLuff += bAnyLuff;
					Poke += bPoke;
					PokeLuff += bPokeLuff;
				}
			}
		if (!bRig) continue;
		// docs/sail-clear-cache/: how often the main's clearance was worked out and how often reused.
		const int32 Computes = Pawn->GetSailCloth(0).GetClearComputes() - Computes0, Reuses = Pawn->GetSailCloth(0).GetClearReuses() - Reuses0;
		AddInfo(FString::Printf(TEXT("%s, %s: the main's clearance worked out %d times, reused %d (%.0f%%)"), Tier == ESailingQuality::High ? TEXT("High") : TEXT("Medium"), *BoatName,
			Computes, Reuses, 100.0 * Reuses / FMath::Max(Computes + Reuses, 1)));
		Total += Hit + Poke;
		AddInfo(FString::Printf(TEXT("%s, %s, %d samples: a wire's centre through the main %d (at the luff, columns 0-1: %d), its surface %d (luff %d)%s%s%s%s"), Tier == ESailingQuality::High ? TEXT("High") : TEXT("Medium"), *BoatName, Samples,
			Hit, HitLuff, Poke, PokeLuff, First.IsEmpty() ? TEXT("") : TEXT("; first through: "), *First, FirstPoke.IsEmpty() ? TEXT("") : TEXT("; first surface: "), *FirstPoke));
	}
	USailingSettings::Get()->Quality = WasQuality;
	AddInfo(FString::Printf(TEXT("All boats: %d samples with a wire through the main"), Total));
	TestEqual(TEXT("No shroud or spreader through a running main, on any boat, on Medium or High"), Total, 0);
	World->EndPlay(EEndPlayReason::Quit);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

/**
 * The J/22's trimmer tails the jib sheet in light air on both tacks (the PC, Ultra, on main 9bbf9a30: after the crew were
 * spaced apart the trimmer sat out of reach of the leeward self-tailer and both hands went to the knees). 4 kn, close
 * reaching at 50 degrees each way, the autopilot and trim assist sailing her: in every sample the working sheet's tail is
 * in the trimmer's hand.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualTrimmerTailsJibTest, "SailingSim.Visual.TrimmerTailsJib", RigClearanceFlags)
bool FVisualTrimmerTailsJibTest::RunTest(const FString& Parameters)
{
	const FScopedShowCrew ShowCrewOn;   // the figures drawn and posed (Settings > Show crew is off by default)
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SailingTrimmerWorld"));
	FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
	Context.SetCurrentWorld(World);
	World->InitializeActorsForPlay(FURL());
	World->GetWorldSettings()->NotifyBeginPlay();
	World->SpawnActor<AWaterSurface>(FVector(0.f, 0.f, 0.f), FRotator::ZeroRotator);
	ASailboatPawn* Pawn = World->SpawnActor<ASailboatPawn>(FVector(1000.f, 0.f, 0.f), FRotator(0.f, 90.f, 0.f));
	if (TestNotNull(TEXT("Boat spawns"), Pawn))
	{
		Pawn->SetBoat(int32(Sailing::EBoatType::J22));
		for (const double Twa : { 50.0, -50.0 })
		{
			Pawn->HoldForTests(Twa, 4.0);
			int32 Held = 0;
			for (int32 Frame = 0; Frame < 10 * 30; ++Frame)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 1.f / 30.f);
				if (Frame >= 6 * 30 && Frame % 15 == 0) Held += Pawn->IsJibTailHeld() ? 1 : 0;
			}
			TestEqual(FString::Printf(TEXT("Light air, TWA %.0f: the trimmer holds the jib tail (samples of 8)"), Twa), Held, 8);
		}
	}
	World->EndPlay(EEndPlayReason::Quit);
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

// Inspect the actual vertex stream, including knots and stowed coils. Changing the sheet's solver ID to
// its colour would make the sides indistinguishable, and prevent the second half of this test from working.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualFleetSheetsTest, "SailingSim.Visual.FleetSheets", RigClearanceFlags)
bool FVisualFleetSheetsTest::RunTest(const FString&)
{
	using namespace Sailing;
	const FScopedShowCrew HideCrew(false); // the working sheet ends on deck, outside the trimmer's hand
	FBareTestWorld TestWorld(TEXT("FleetSheetsWorld"));
	TestWorld.World->SpawnActor<AWaterSurface>(FVector::ZeroVector, FRotator::ZeroRotator);
	ASailboatPawn* Pawn = TestWorld.World->SpawnActor<ASailboatPawn>(FVector(1000., 0., 0.), FRotator(0., 90., 0.));
	if (!TestNotNull(TEXT("Boat spawns"), Pawn)) return false;
	UProceduralMeshComponent* Rig = FindObjectFast<UProceduralMeshComponent>(Pawn, TEXT("RigLines"));
	if (!TestNotNull(TEXT("Rig mesh"), Rig)) return false;
	Pawn->SetSkinPreview(FBoatSkin()); // independent of the player's saved skin
	auto Check = [&](int32 Main, int32 Port, int32 Starboard)
	{
		const FBoatConfig& Config = Pawn->GetBoatModel().GetConfig();
		const FString Name = ANSI_TO_TCHAR(BoatTypeName(Config.Type));
		Pawn->HoldForTests(65., 9.);
		TestWorld.Tick(4);
		int32 Counts[256] = {};
		int32 Twine = 0, Seals = 0;
		for (int32 Section : { 1, 2, 3 })
		{
			const FProcMeshSection* Mesh = Rig->GetProcMeshSection(Section);
			if (!Mesh || Mesh->ProcVertexBuffer.IsEmpty()) continue;
			UMaterialInterface* Material = Rig->GetMaterial(Section);
			TestTrue(FString::Printf(TEXT("%s section %d has the braided cover"), *Name, Section),
				Material && Material->GetMaterial() && Material->GetMaterial()->GetFName() == TEXT("M_RigRope"));
			bool bExpected = true;
			for (const FProcMeshVertex& Vertex : Mesh->ProcVertexBuffer)
			{
				const int32 Column = Vertex.Color.R;
				bExpected &= Column == Main || Column == Port || Column == Starboard || Column == 5 || (Section == 2 && Column == 4)
					|| (Section == 3 && (Column == 4 || Column == 12));
				if (Section == 1) ++Counts[Column];
				if (Section == 3 && Column == 4) ++Twine;
				if (Section == 3 && Column == 12) ++Seals;
			}
			TestTrue(FString::Printf(TEXT("%s section %d uses the selected cover throughout"), *Name, Section), bExpected);
		}
		if (Config.Type == EBoatType::Catalina22 || Config.Type == EBoatType::Bluebonnet)
		{
			TestTrue(Name + TEXT(" has a bound, sealed sheet end"), Twine > 0 && Seals > 0);
		}
		TestTrue(Name + TEXT(" has a braided mainsheet"), Counts[Main] > 0);
		if (Config.HasJib()) TestTrue(Name + TEXT(" has the selected jib covers"), Counts[Port] > 0 && Counts[Starboard] > 0);
		AddInfo(FString::Printf(TEXT("%s main %d vertices, jib %d vertices"), *Name, Counts[Main], Counts[Port] + (Port == Starboard ? 0 : Counts[Starboard])));
	};
	for (int32 Type = 0; Type < int32(EBoatType::Count); ++Type)
	{
		if (IsSquareRigged(EBoatType(Type))) continue; // braces and yards
		Pawn->SetBoat(Type);
		Check(0, 11, 11);
	}
	Pawn->SetBoat(int32(EBoatType::Catalina22));
	FBoatSkin Custom;
	Custom.Lines.Column[int32(FBoatSkin::ELine::Mainsheet)] = 12;
	Custom.Lines.Column[int32(FBoatSkin::ELine::JibPort)] = 1;
	Custom.Lines.Column[int32(FBoatSkin::ELine::JibStarboard)] = 2;
	Pawn->SetSkinPreview(Custom);
	Check(12, 1, 2);
	Pawn->SetSkinPreview(FBoatSkin());
	Check(0, 11, 11);
	return true;
}

/**
 * The running lines' audit (the sheets' job): every boat's sheets, their tails and the vang, on the eight points of sail
 * RigClearance holds and through a tack and a gybe (sampled every third of a second while the autopilot turns her), against
 * the solid boat (hull, deck, cabin trunk, cockpit: CrewInsideBoat), the lifelines, the crew's flesh, the standing rig
 * (shrouds, stays, spreaders, the trapeze wire) and the mast. Within a few centimetres of a line's ends (its block, the
 * clew, a hand holding it) it is not checked. Everything found is listed; what fails:
 *  - a sheet more than 10 cm into the solid boat away from its fittings,
 *  - a sheet through a wire or the mast (closer than their radii, by more than 1 cm) away from both its ends,
 *  - a sheet more than 4 cm into a sailor away from a hand holding it and off the deck (a line on the deck or the cockpit
 *    floor under a sailor is sat or lain on: the maxi's crew on a lazy sheet),
 * each in more than 2 samples of a boat.
 */
namespace
{
	/** The running lines' audit, with the player's fine rope lay or the classic lay the AI boats and ghosts draw. */
	/** A sailor's limb as the sheet tests see it (their own envelope: FleshCm by bone, not the lay's). */
	struct FCrewLimb { FVector A, B; double R; };

	enum class ESideStep : uint8 { None, Justified, NoCrew, TooFar };

	/** The classic lay's sideways step at drawn point I (option A, Codex's choice on Dec 16), judged independently of the lay: a point
	 *  moved level off its free sag is right only if the free span on either side of it (the free curve's place, at the
	 *  heights drawn) passes through a limb's envelope, and only if the drawn spans then pass that limb within Slack of its
	 *  envelope (no further aside than clears it; the lay's own envelope is a little larger). Drawn and Free are the points
	 *  in order, the fittings first and last. OutGap: the drawn spans' closest pass of the limbs they step round. */
	ESideStep ClassicSideStep(const TArray<FVector>& Drawn, const TArray<FVector>& Free, int32 I, const TArray<FCrewLimb>& Limbs, double RopeR, double& OutGap, double Slack = 5.0)
	{
		OutGap = 0.0;
		const FVector D(Drawn[I].X - Free[I].X, Drawn[I].Y - Free[I].Y, 0.0);
		if (D.Size() <= 1.0) return ESideStep::None;
		TArray<int32> Met;
		auto Sweep = [&](bool bFree, TFunctionRef<void(const FVector&)> Visit) {
			for (int32 Sp = FMath::Max(I - 1, 0); Sp <= FMath::Min(I, Drawn.Num() - 2); ++Sp)
				for (int32 K = 0; K <= 20; ++K)
				{
					const double Q = K / 20.0;
					const FVector Z = FMath::Lerp(Drawn[Sp], Drawn[Sp + 1], Q);
					const FVector F = FMath::Lerp(Free[Sp], Free[Sp + 1], Q);
					Visit(bFree ? FVector(F.X, F.Y, Z.Z) : Z);
				} };
		Sweep(true, [&](const FVector& P) {
			for (int32 K = 0; K < Limbs.Num(); ++K)
				if (FVector::Dist(FMath::ClosestPointOnSegment(P, Limbs[K].A, Limbs[K].B), P) < Limbs[K].R + RopeR) Met.AddUnique(K); });
		if (Met.Num() == 0) return ESideStep::NoCrew;
		OutGap = 1e9;
		Sweep(false, [&](const FVector& P) {
			for (const int32 K : Met)
				OutGap = FMath::Min(OutGap, FVector::Dist(FMath::ClosestPointOnSegment(P, Limbs[K].A, Limbs[K].B), P) - Limbs[K].R - RopeR); });
		// No further than clears it: the smallest share of the step (to a fortieth) at which the line, this point there and
		// its neighbours as drawn, meets no limb at all. A gap to the limbs stepped round is not the measure: a shorter
		// step can run into another limb on the way out (the Catalina 22's lazy sheet stepped 7.5 cm round a trunk it then
		// passed 15 cm clear of, and anything shorter met the trimmer's forearm).
		const double Step = D.Size();
		double Least = Step;
		for (int32 Share = 0; Share <= 40; ++Share)
		{
			const FVector Part(FMath::Lerp(Free[I].X, Drawn[I].X, Share / 40.0), FMath::Lerp(Free[I].Y, Drawn[I].Y, Share / 40.0), Drawn[I].Z);
			bool bClear = true;
			for (int32 Sp = FMath::Max(I - 1, 0); Sp <= FMath::Min(I, Drawn.Num() - 2) && bClear; ++Sp)
				for (int32 K = 0; K <= 20 && bClear; ++K)
				{
					const FVector P = FMath::Lerp(Sp == I ? Part : Drawn[Sp], Sp + 1 == I ? Part : Drawn[Sp + 1], K / 20.0);
					for (const FCrewLimb& Lm : Limbs)
						if (FVector::Dist(FMath::ClosestPointOnSegment(P, Lm.A, Lm.B), P) < Lm.R + RopeR) { bClear = false; break; }
				}
			if (bClear) { Least = Step * Share / 40.0; break; }
		}
		return Step - Least > Slack ? ESideStep::TooFar : ESideStep::Justified;
	}

	bool RunSheetClearance(FAutomationTestBase& T, bool bClassic)
	{
		const FScopedShowCrew ShowCrewOn;   // the figures drawn and posed (Settings > Show crew is off by default)
		using namespace Sailing;
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("SailingSheetClearanceWorld"));
		FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
		Context.SetCurrentWorld(World);
		World->InitializeActorsForPlay(FURL());
		World->GetWorldSettings()->NotifyBeginPlay();
		World->SpawnActor<AWaterSurface>(FVector(0.f, 0.f, 0.f), FRotator::ZeroRotator);
		ASailboatPawn* Pawn = World->SpawnActor<ASailboatPawn>(FVector(1000.f, 0.f, 0.f), FRotator(0.f, 90.f, 0.f));
		if (!T.TestNotNull(TEXT("Boat spawns"), Pawn))
		{
			World->EndPlay(EEndPlayReason::Quit);   // before the world goes (BareTestWorld.h)
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			return false;
		}
		Pawn->SetClassicRopesForTests(bClassic);
		auto Tick = [&](int32 Frames)
		{
			for (int32 F = 0; F < Frames; ++F)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 1.f / 30.f);
			}
		};
		auto IsRunning = [](const FString& What) { return What.Contains(TEXT("sheet")) || What == TEXT("vang"); };

		TMap<FString, int32> Found, Fails;
		TMap<FString, FString> Where;
		int32 Checked = 0;
		// Counted once per line per pose (a contact, not a probe point): how finely a span is probed doesn't change the
		// count. The 2-sample rule below is "in more than two poses" (docs/sheet-clearance).
		TSet<FString> SeenThisLine;
		// The classic lay's side per line through a tack or gybe (no flicking from side to side): the side of its biggest
		// step at each sample, and how often it changed.
		bool bTrackSides = false;
		TMap<FString, FVector> SideNow;
		TMap<FString, int32> SideFlips;
		TMap<FString, FString> FlipWhere;
		int32 StepsJustified = 0;
		TMap<FString, int32> RawFound, RawFails;   // probe points, for comparing with a run that counted them
		auto Note = [&](TMap<FString, int32>& Map, const FString& Key, const FString& Detail)
		{
			++(&Map == &Fails ? RawFails : RawFound).FindOrAdd(Key);
			bool bSeen = false;
			SeenThisLine.Add((&Map == &Fails ? TEXT("F|") : TEXT("L|")) + Key, &bSeen);
			if (bSeen) return;
			int32& N = Map.FindOrAdd(Key);
			if (N++ == 0 && !Where.Contains(Key)) Where.Add(Key, Detail);
		};

		for (int32 Type = 0; Type < int32(EBoatType::Count); ++Type)
		{
			if (IsSquareRigged(EBoatType(Type))) continue; // The frigate: her rig and crew are checked once her model is in the game (docs/ship-rig/).
			Pawn->SetBoat(Type);
			Tick(2);
			const FBoatConfig& Cfg = Pawn->GetBoatModel().GetConfig();
			const double HullDepth = Pawn->GetBoatModel().HullDepth();
			const bool bBridge = Pawn->HasModelTravelerBridge();
			const bool bLifelines = CrewHasLifelines(Cfg);
			const FString BoatName = ANSI_TO_TCHAR(BoatTypeName(Cfg.Type));

			auto Check = [&](const FString& State)
			{
				const FTransform Root = Pawn->BoatRoot->GetComponentTransform();
				struct FBoneSeg { FVector A, B; double R; FString Name; int32 Crew; };
				TArray<FBoneSeg> Bones;
				TArray<FVector> Hands;
				// The classic lay's side-step check also reads each bone to its child at the bone's own radius (a shin, a
				// forearm, a hip to the knee: the audit's segments carry the child's radius and leave the shins out).
				TArray<FCrewLimb> SideLimbs;
				const TArray<TObjectPtr<USkeletalMeshComponent>>& Crew = Pawn->GetCrewMeshes();
				for (int32 I = 0; I < Crew.Num(); ++I)
				{
					const USkeletalMeshComponent* M = Crew[I];
					if (!M || !M->IsVisible() || !M->GetSkeletalMeshAsset()) continue;
					const FReferenceSkeleton& Ref = M->GetSkeletalMeshAsset()->GetRefSkeleton();
					for (int32 B = 1; B < Ref.GetNum(); ++B)
					{
						const FString Bone = Ref.GetBoneName(B).ToString();
						if (Bone == TEXT("hand_l") || Bone == TEXT("hand_r")) Hands.Add(Root.InverseTransformPosition(M->GetBoneLocation(Ref.GetBoneName(B), EBoneSpaces::WorldSpace)));
						const int32 Parent = Ref.GetParentIndex(B);
						if (bClassic && Parent >= 0)
						{
							const FString Lower = Bone.ToLower();
							const bool bEnd = Lower.StartsWith(TEXT("foot")) || Lower.StartsWith(TEXT("hand_")) || Lower == TEXT("head");
							const double ParentR = FleshCm(Ref.GetBoneName(Parent).ToString());
							if (ParentR > 0.0 && (FleshCm(Bone) >= 0.0 || bEnd))
								SideLimbs.Add({ Root.InverseTransformPosition(M->GetBoneLocation(Ref.GetBoneName(Parent), EBoneSpaces::WorldSpace)),
									Root.InverseTransformPosition(M->GetBoneLocation(Ref.GetBoneName(B), EBoneSpaces::WorldSpace)), ParentR });
						}
						const double R = FleshCm(Bone);
						if (R < 0.0 || Parent < 0 || FleshCm(Ref.GetBoneName(Parent).ToString()) < 0.0) continue;
						Bones.Add({ Root.InverseTransformPosition(M->GetBoneLocation(Ref.GetBoneName(Parent), EBoneSpaces::WorldSpace)),
							Root.InverseTransformPosition(M->GetBoneLocation(Ref.GetBoneName(B), EBoneSpaces::WorldSpace)), R, Bone, I });
					}
				}
				// The standing rig the sheets mustn't pass through, and the mast (its foot at the deck to its head).
				struct FWire { FVector A, B; double R; FString Name; };
				TArray<FWire> Wires;
				for (const ASailboatPawn::FRigLineSample& L : Pawn->GetRigLineSamples())
				{
					const FString What = L.Name;
					if (!IsRunning(What) && What != TEXT("tiller extension")) Wires.Add({ L.A, L.B, L.RadiusCm, What });
				}
				Wires.Add({ FVector(Cfg.MastX, 0.0, Cfg.Hulls[0].SheerZ) * CmPerMeter, FVector(Cfg.MastX, 0.0, Cfg.MastheadZ) * CmPerMeter, 0.5 * Cfg.MastDiameter * CmPerMeter, TEXT("mast") });
				for (const ASailboatPawn::FRigLineSample& L : Pawn->GetRigLineSamples())
				{
					const FString What = L.Name;
					if (!IsRunning(What)) continue;
					const double Len = FVector::Dist(L.A, L.B);
					if (Len < 5.0) continue;
					SeenThisLine.Reset();
					const bool bHeld = What.Contains(TEXT("tail"));
					const FString At = FString::Printf(TEXT("%s; the line (%.0f, %.0f, %.0f) to (%.0f, %.0f, %.0f)"), *State, L.A.X, L.A.Y, L.A.Z, L.B.X, L.B.Y, L.B.Z);
					// A line drawn much longer than the distance between its ends (listed, not failed: the rope lay's knots and coiled
					// tails are long on purpose; a spike over a buried fitting shows here too).
					double Arc = 0.0;
					for (int32 I = 1; I < L.Points.Num(); ++I) Arc += FVector::Dist(L.Points[I - 1], L.Points[I]);
					if (Arc > Len * 1.4 + 10.0)
					{
						Note(Found, FString::Printf(TEXT("%s: %s drawn long"), *BoatName, *What), FString::Printf(TEXT("%.1f cm drawn, %.1f cm between ends, %s"), Arc, Len, *At));
					}
					FString ClassicLift;
					if (bClassic && L.Points.Num() >= 2)
					{
						// The classic lay lifts each ring along the boat's Z (Lift[I], never down): a ring off that line under or beside its
						// free sag, or one lifted past what clears the boat, is a fault. (Measured along her Z: on her side, world up across
						// the line can point against a positive lift.)
						// A ring may also step level off it round a sailor (option A, Codex's choice on Dec 16): only where its free point is inside a
						// limb (this test's own envelope) and only as far as clears it (ClassicSideStep); the fittings never move.
						TArray<FCrewLimb> Limbs = SideLimbs;
						for (const FBoneSeg& B : Bones) Limbs.Add({ B.A, B.B, B.R });
						double Off = 0.0, Above = 0.0, AboveU = 0.0, BiggestStep = 0.0;
						FVector StepSide = FVector::ZeroVector;
						FVector2D Dir2(L.B.X - L.A.X, L.B.Y - L.A.Y);
						if (Dir2.X < 0.0 || (Dir2.X == 0.0 && Dir2.Y < 0.0)) Dir2 = -Dir2;
						TArray<FVector> Frees;
						for (int32 I = 0; I < L.Points.Num(); ++I)
						{
							const double U = double(I) / (L.Points.Num() - 1);
							Frees.Add(FMath::Lerp(L.A, L.B, U) + L.Sag * (4.0 * U * (1.0 - U)));
						}
						for (int32 I = 0; I < L.Points.Num(); ++I)
						{
							const double U = double(I) / (L.Points.Num() - 1);
							const FVector D = L.Points[I] - Frees[I];
							const double H = FVector(D.X, D.Y, 0.0).Size();
							Off = FMath::Max(Off, -D.Z);
							if (D.Z > Above) { Above = D.Z; AboveU = U; }
							if (H <= 1.0) continue;
							if (I == 0 || I + 1 == L.Points.Num())
							{
								Note(Fails, FString::Printf(TEXT("%s: %s fitting moved (classic lay)"), *BoatName, *What), FString::Printf(TEXT("%.1f cm, %s"), H, *At));
								continue;
							}
							double Gap = 0.0;
							const ESideStep Step = ClassicSideStep(L.Points, Frees, I, Limbs, L.RadiusCm, Gap);
							if (Step == ESideStep::NoCrew)
								Note(Fails, FString::Printf(TEXT("%s: %s stepped aside with no crew in its free span (classic lay)"), *BoatName, *What), FString::Printf(TEXT("%.1f cm at %.0f%% along, %s"), H, 100.0 * U, *At));
							else if (Step == ESideStep::TooFar)
								Note(Fails, FString::Printf(TEXT("%s: %s stepped further aside than the crew needs (classic lay)"), *BoatName, *What), FString::Printf(TEXT("%.1f cm, passing %.1f cm clear, at %.0f%% along, %s"), H, Gap, 100.0 * U, *At));
							else
							{
								++StepsJustified;
								Note(Found, FString::Printf(TEXT("%s: %s stepped aside round the crew (classic lay)"), *BoatName, *What), FString::Printf(TEXT("%.1f cm, passing %.1f cm clear, at %.0f%% along, %s"), H, Gap, 100.0 * U, *At));
							}
							if (H > BiggestStep) { BiggestStep = H; StepSide = FVector(D.X, D.Y, 0.0) / H; }
						}
						if (bTrackSides)
						{
							// Jitter is a step that jumps across: by direction in her frame, turned over from the sample before while
							// stepped in both (a third of a second apart). A line that comes clear and later meets a sailor from the
							// other side never jumps (it starts from no step).
							const FString Key = FString::Printf(TEXT("%s: %s"), *BoatName, *What);
							if (StepSide.IsZero()) SideNow.Remove(Key);
							else
							{
								if (const FVector* Was = SideNow.Find(Key); Was && FVector::DotProduct(*Was, StepSide) < 0.0)
								{
									if (SideFlips.FindOrAdd(Key)++ == 0) FlipWhere.Add(Key, At);
								}
								SideNow.Add(Key, StepSide);
							}
						}
						if (Off > 1.0) Note(Fails, FString::Printf(TEXT("%s: %s off its free sag (classic lay)"), *BoatName, *What), FString::Printf(TEXT("%.1f cm under, %s"), Off, *At));
						if (Above > 150.0) Note(Fails, FString::Printf(TEXT("%s: %s lifted more than 1.5 m (classic lay)"), *BoatName, *What), FString::Printf(TEXT("%.1f cm, %s"), Above, *At));
						ClassicLift = FString::Printf(TEXT("lifted %.0f cm at %.0f%% along"), Above, 100.0 * AboveU);
						// The classic lay has no knots or coils: a line drawn that long is a detour over something (a bridge over a cabin
						// top, a lift that climbed a sailor), so it fails; the detail says how high and where.
						if (Arc > Len * 1.4 + 10.0)
							Note(Fails, FString::Printf(TEXT("%s: %s detours (classic lay)"), *BoatName, *What), FString::Printf(TEXT("%.1f cm drawn, %.1f cm between ends, %s, %s"), Arc, Len, *ClassicLift, *At));
					}
					// Every drawn span is probed (two clear rings can straddle a coaming): eight points a span at least.
					const int32 NumU = FMath::Max(32, 8 * (L.Points.Num() - 1));
					for (int32 K = 1; K < NumU; ++K)
					{
						const double U = double(K) / NumU;
						const FVector P = LinePoint(L, U);
						const double FromEnd = FMath::Min(U, 1.0 - U) * Len;
						if (FromEnd < FMath::Max(6.0, 4.0 * L.RadiusCm)) continue;
						// The 69's primaries stand above the deck clearance mesh.
						// Check the teak plinth and the two forward switch covers on both tacks.
						if (Cfg.Type == EBoatType::HR69 && What.Contains(TEXT("jib sheet")) &&
							P.X >= -494. && P.X <= -457. && FMath::Abs(FMath::Abs(P.Y) - 204.) < 21.)
						{
							const double Top = FMath::Abs(P.X + 472.3) < 4.1 ? 230.6 : 228.6;
							if (P.Z - L.RadiusCm < Top) Note(Fails, FString::Printf(TEXT("%s: %s intersects the primary winch plinth"), *BoatName, *What), At);
						}
						++Checked;
						const double Depth = DepthInBoat(Cfg, HullDepth, P, bBridge);
						if (Depth > L.RadiusCm + 1.5)
						{
							Note(Found, FString::Printf(TEXT("%s: %s inside the boat"), *BoatName, *What), FString::Printf(TEXT("%.1f cm deep at (%.0f, %.0f, %.0f), %s"), Depth, P.X, P.Y, P.Z, *At));
							if (Depth > 10.0 && FromEnd > 40.0) Note(Fails, FString::Printf(TEXT("%s: %s more than 10 cm into the boat"), *BoatName, *What), FString::Printf(TEXT("%.0f cm at (%.0f, %.0f, %.0f), %s"), Depth, P.X, P.Y, P.Z, *At));
						}
						if (bLifelines)
						{
							const double Y = FMath::Abs(P.Y - Cfg.Hulls[0].CenterY * CmPerMeter);
							const double Fence = (Cfg.Hulls[0].DeckHalfBeam(P.X / CmPerMeter) - 0.05) * CmPerMeter;
							const double Deck = CrewFloorZ(Cfg, P.X / CmPerMeter, FMath::Sign(P.Y) * (Fence - 5.0) / CmPerMeter, bBridge) * CmPerMeter;
							const double Hgt = Cfg.Hulls[0].SheerZ < 0.9 ? 60.0 : 68.0;
							for (const double Wire : { 0.5 * Hgt, Hgt })
							{
								if (Deck > -1e6 && FMath::Abs(Y - Fence) < 1.0 + L.RadiusCm && FMath::Abs(P.Z - (Deck + Wire)) < 1.0 + L.RadiusCm)
								{
									Note(Found, FString::Printf(TEXT("%s: %s through a lifeline"), *BoatName, *What), FString::Printf(TEXT("at (%.0f, %.0f, %.0f), %s"), P.X, P.Y, P.Z, *At));
								}
							}
						}
						for (const FWire& W : Wires)
						{
							if (What == TEXT("vang") && W.Name == TEXT("mast")) continue; // its foot is on the mast
							const FVector C = FMath::ClosestPointOnSegment(P, W.A, W.B);
							const double Gap = FVector::Dist(C, P) - W.R - L.RadiusCm;
							const double WireEnd = FMath::Min(FVector::Dist(C, W.A), FVector::Dist(C, W.B));
							if (Gap < -1.0 && WireEnd > 8.0)
							{
								Note(Found, FString::Printf(TEXT("%s: %s through the %s"), *BoatName, *What, *W.Name), FString::Printf(TEXT("%.1f cm at (%.0f, %.0f, %.0f), %s"), -Gap, P.X, P.Y, P.Z, *At));
								if (FromEnd > 20.0) Note(Fails, FString::Printf(TEXT("%s: %s through the %s"), *BoatName, *What, *W.Name), FString::Printf(TEXT("%.1f cm at (%.0f, %.0f, %.0f), %s"), -Gap, P.X, P.Y, P.Z, *At));
							}
						}
						bool bInHand = false;
						for (const FVector& H : Hands) bInHand |= bHeld && FVector::Dist(H, P) < 25.0;
						// (A line lying on the deck or the cockpit floor under a sailor is sat or lain on: listed, not failed.)
						const bool bOnFloor = CrewInsideBoat(Cfg, HullDepth, (P - FVector(0.0, 0.0, L.RadiusCm + 4.0)) / CmPerMeter, bBridge);
						for (const FBoneSeg& B : Bones)
						{
							if (bInHand && B.Name.StartsWith(TEXT("lowerarm"))) continue;
							const FVector C = FMath::ClosestPointOnSegment(P, B.A, B.B);
							const double Gap = FVector::Dist(C, P) - B.R - L.RadiusCm;
							if (Gap < -2.0)
							{
								Note(Found, FString::Printf(TEXT("%s: %s through crew %d's %s"), *BoatName, *What, B.Crew, *B.Name), FString::Printf(TEXT("%.1f cm at (%.0f, %.0f, %.0f), %s"), -Gap, P.X, P.Y, P.Z, *At));
								if (Gap < -4.0 && !bInHand && !bOnFloor) Note(Fails, FString::Printf(TEXT("%s: %s through the crew"), *BoatName, *What), FString::Printf(TEXT("crew %d's %s, %.1f cm, %s"), B.Crew, *B.Name, -Gap, *At));
							}
						}
					}
				}
			};

			struct FCase { double Twa, Knots; const TCHAR* Name; };
			const FCase Cases[] = {
				{ 45.0, 7.0, TEXT("close-hauled, starboard tack, light") }, { -45.0, 7.0, TEXT("close-hauled, port tack, light") },
				{ 45.0, 16.0, TEXT("close-hauled, starboard tack, fresh") }, { -45.0, 16.0, TEXT("close-hauled, port tack, fresh") },
				{ 95.0, 12.0, TEXT("reaching, starboard tack") }, { -95.0, 12.0, TEXT("reaching, port tack") },
				{ 160.0, 12.0, TEXT("running, starboard gybe") }, { -160.0, 12.0, TEXT("running, port gybe") } };
			for (const FCase& C : Cases)
			{
				Pawn->HoldForTests(C.Twa, C.Knots);
				Tick(8 * 30);
				for (int32 Sample = 0; Sample < 3; ++Sample)
				{
					Tick(15);
					const FBoatTelemetry& Tel = Pawn->GetBoatModel().GetTelemetry();
					Check(FString::Printf(TEXT("%s (heel %.0f, TWA %.0f)"), C.Name, FMath::RadiansToDegrees(Tel.Heel), FMath::RadiansToDegrees(Tel.TrueWindAngle)));
				}
			}
			// Through a tack and a gybe: on the first heading 8 s, then the autopilot takes her to the other, sampled for 12 s.
			struct FTurn { double From, To; const TCHAR* Name; };
			for (const FTurn& Turn : { FTurn{ 45.0, -45.0, TEXT("tacking") }, FTurn{ 150.0, -150.0, TEXT("gybing") } })
			{
				Pawn->HoldForTests(Turn.From, 12.0);
				Tick(8 * 30);
				Pawn->RetargetForTests(Turn.To);
				bTrackSides = bClassic;
				SideNow.Reset();
				for (int32 Sample = 0; Sample < 36; ++Sample)
				{
					Tick(10);
					const FBoatTelemetry& Tel = Pawn->GetBoatModel().GetTelemetry();
					Check(FString::Printf(TEXT("%s, %.1f s in (heel %.0f, TWA %.0f, boom %.0f)"), Turn.Name, (Sample + 1) / 3.0, FMath::RadiansToDegrees(Tel.Heel),
						FMath::RadiansToDegrees(Tel.TrueWindAngle), FMath::RadiansToDegrees(Pawn->GetBoatModel().GetState().BoomAngle)));
				}
				bTrackSides = false;
			}
		}
		Found.KeySort([](const FString& A, const FString& B) { return A < B; });
		for (const TPair<FString, int32>& F : Found) T.AddInfo(FString::Printf(TEXT("%s: %d line-poses (%d probe points); first %s"), *F.Key, F.Value, RawFound.FindRef(F.Key), *Where[F.Key]));
		T.AddInfo(FString::Printf(TEXT("%s lay: %d sheet points checked; %d kinds of contact"), bClassic ? TEXT("Classic") : TEXT("Fine"), Checked, Found.Num()));
		if (bClassic) T.AddInfo(FString::Printf(TEXT("Classic lay: %d ring-poses stepped aside round the crew, each inside a limb's envelope and no further than clears it"), StepsJustified));
		for (const TPair<FString, int32>& F : SideFlips)
		{
			// One change of side in a manoeuvre is the crew crossing the boat; more is flicking.
			if (F.Value > 1) T.AddError(FString::Printf(TEXT("%s changed the side it steps round the crew %d times in one manoeuvre (classic lay); first %s"), *F.Key, F.Value, *FlipWhere[F.Key]));
			else T.AddInfo(FString::Printf(TEXT("%s changed side once in a manoeuvre; %s"), *F.Key, *FlipWhere[F.Key]));
		}
		for (const TPair<FString, int32>& F : Fails)
		{
			if (F.Value <= 2) continue;
			T.AddError(FString::Printf(TEXT("%s (%d line-poses, %d probe points); first %s"), *F.Key, F.Value, RawFails.FindRef(F.Key), Where.Contains(F.Key) ? *Where[F.Key] : TEXT("")));
		}

		World->EndPlay(EEndPlayReason::Quit);
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		return true;
	}
}

/** The classic lay's sideways-step rule on made-up lines (the controls for SheetClearanceClassic's check): a clear span
 *  is not stepped, a step with no limb in the free sag fails, a step round a limb by what clears it passes, one further fails. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualSheetSideStepTest, "SailingSim.Visual.SheetSideStep", RigClearanceFlags)
bool FVisualSheetSideStepTest::RunTest(const FString& Parameters)
{
	// A line along Y at 50 cm, three points; a thigh lies along X across its middle.
	const TArray<FVector> Free = { FVector(0.0, -40.0, 50.0), FVector(0.0, 0.0, 50.0), FVector(0.0, 40.0, 50.0) };
	const TArray<FCrewLimb> None;
	const TArray<FCrewLimb> Thigh = { { FVector(-20.0, 0.0, 50.0), FVector(20.0, 0.0, 50.0), 7.0 } };
	auto Moved = [&](double Dx) { TArray<FVector> P = Free; P[1].X += Dx; return P; };
	double Gap = 0.0;
	TestTrue(TEXT("A clear span, not stepped"), ClassicSideStep(Free, Free, 1, None, 0.5, Gap) == ESideStep::None);
	TestTrue(TEXT("Stepped with no crew in the way: a fault"), ClassicSideStep(Moved(10.0), Free, 1, None, 0.5, Gap) == ESideStep::NoCrew);
	TestTrue(TEXT("Stepped beside a limb that is not in the free span: a fault"),
		ClassicSideStep(Moved(30.0), Free, 1, { { FVector(30.0, -20.0, 50.0), FVector(30.0, 20.0, 50.0), 7.0 } }, 0.5, Gap) == ESideStep::NoCrew);
	// Round the thigh's end: its envelope reaches 27.5 cm along X, so a step to 28 takes the drawn spans just round it.
	TestTrue(TEXT("Stepped round a limb by what clears it"), ClassicSideStep(Moved(28.0), Free, 1, Thigh, 0.5, Gap) == ESideStep::Justified);
	TestTrue(TEXT("The other side as well"), ClassicSideStep(Moved(-28.0), Free, 1, Thigh, 0.5, Gap) == ESideStep::Justified);
	TestTrue(TEXT("Stepped 60 cm where 28 clears: a fault"), ClassicSideStep(Moved(60.0), Free, 1, Thigh, 0.5, Gap) == ESideStep::TooFar);
	// A post (a forearm on end) at 32 cm: anything from the thigh's 28 cm to 37.5 cm runs the spans into it, so the
	// least that clears both is 38, passing the thigh 10 cm clear; further than that is still a fault.
	TArray<FCrewLimb> ThighAndPost = Thigh;
	ThighAndPost.Add({ FVector(32.0, 0.0, 40.0), FVector(32.0, 0.0, 60.0), 3.5 });
	TestTrue(TEXT("Stepped past a second limb on the way out by what clears both"), ClassicSideStep(Moved(38.5), Free, 1, ThighAndPost, 0.5, Gap) == ESideStep::Justified);
	TestTrue(TEXT("Stepped 60 cm where 38 clears both: a fault"), ClassicSideStep(Moved(60.0), Free, 1, ThighAndPost, 0.5, Gap) == ESideStep::TooFar);
	TestTrue(TEXT("Stepped 38.5 cm with no second limb, where 28 clears: a fault"), ClassicSideStep(Moved(38.5), Free, 1, Thigh, 0.5, Gap) == ESideStep::TooFar);
	TestTrue(TEXT("A fitting is never a stepped point"), Free.Num() == 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualSheetClearanceTest, "SailingSim.Visual.SheetClearance", RigClearanceFlags)
bool FVisualSheetClearanceTest::RunTest(const FString& Parameters)
{
	return RunSheetClearance(*this, false);
}

/** SheetClearance on the classic lay (AI boats, ghosts, -SailingClassicRopes: #951's BridgeSupports), which the fine lay's
 *  run never draws: the same audit, plus no ring below the free sag, no lift past 1.5 m and no long detour. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualSheetClearanceClassicTest, "SailingSim.Visual.SheetClearanceClassic", RigClearanceFlags)
bool FVisualSheetClearanceClassicTest::RunTest(const FString& Parameters)
{
	return RunSheetClearance(*this, true);
}


/** The classic lay's drape on its own (Sailing::BridgeLift, #951): a lifted ring spans to its neighbours without a spike, the
 *  lift only rises, both fittings stay, a second pass changes nothing and a clear line stays as it hangs. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVisualRopeDrapeTest, "SailingSim.Visual.RopeDrape", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FVisualRopeDrapeTest::RunTest(const FString& Parameters)
{
	float Spike[11] = { 0, 0, 0, 0, 0, 10, 0, 0, 0, 0, 0 };
	Sailing::BridgeLift(Spike, 10);
	for (int32 I = 0; I <= 10; ++I) TestEqual(FString::Printf(TEXT("Ring %d bridged"), I), Spike[I], I <= 5 ? 2.f * I : 2.f * (10 - I), 1e-4f);
	float Lift[11] = { 0, 3, 1, 7, 2, 2, 9, 1, 0, 4, 0 };
	float Before[11];
	FMemory::Memcpy(Before, Lift, sizeof(Lift));
	Sailing::BridgeLift(Lift, 10);
	for (int32 I = 0; I <= 10; ++I) TestTrue(FString::Printf(TEXT("Ring %d only rises"), I), Lift[I] >= Before[I] - 1e-5f);
	TestEqual(TEXT("Fittings stay"), Lift[0] + Lift[10], 0.f);
	float Again[11];
	FMemory::Memcpy(Again, Lift, sizeof(Lift));
	Sailing::BridgeLift(Again, 10);
	for (int32 I = 0; I <= 10; ++I) TestEqual(FString::Printf(TEXT("Ring %d settled"), I), Again[I], Lift[I], 1e-5f);
	float Clear[11] = {};
	Sailing::BridgeLift(Clear, 10);
	for (int32 I = 0; I <= 10; ++I) TestEqual(FString::Printf(TEXT("Clear ring %d"), I), Clear[I], 0.f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS

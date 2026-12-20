// Visual V2: the modelled boats (the J/22 first). The pawn's other visuals live in SailboatPawn.cpp.
//
// A class with a model (Tools/blender/build_<boat>.py, imported by scripts/make-boat-models.sh) shows its hull, mast,
// boom and rudder meshes instead of the procedural hull and shapes. The standing and running rigging is drawn here
// every frame from the meshes' sockets, with sag from the physics: a loaded sheet or the windward shroud runs straight,
// an eased or lazy sheet droops, the leeward shroud goes slack in a breeze. The mast bends with the backstay and the
// wind (its material's world position offset; the rig points on it follow the same curve), the traveler car moves
// with the trim, and the hull's wet line and the deck's wetness come from the waves, spray and rain (MPC_Boat).
#include "SailboatPawn.h"
#include "Misc/PackageName.h"
#include "CourseMarks.h"
#include "GreenWater.h"
#include "GaleSpray.h"
#include "RopeDrape.h"
#include "SailingFrame.h"
#include "HR69Rig.h"
#include "HR69Platform.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "BenchRunner.h"
#include "CrewAnimInstance.h"
#include "CrewMotion.h"
#include "EngineUtils.h"
#include "TrafficManager.h"
#include "Race.h"
#include "Traffic.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Components/SkeletalMeshComponent.h"
#include "BoatLivery.h"
#include "BoatPacks.h"
#include "FleetDeck.h"
#include "HullName.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SailingSim.h"
#include "SailingGameMode.h"
#include "SailingSettings.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "RHI.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "ProceduralMeshComponent.h"
#include "BowWave4.h"
#include "WaterSurface.h"
#include "BowSheet.h"
#include "BowSplit.h"
#include "BowSplitSwitch.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "CrewPose.h"
#include "RopeLay.h"
#include "RopeKnots.h"
#include "RopeLoose.h"
#include "Async/Async.h"
#include "Async/Future.h"
#include "Async/ParallelFor.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "DeckRunoff.h"

#include <cmath>

using namespace Sailing;

namespace
{
	constexpr int32 kLineSides = 8;
	constexpr int32 kLineSegments = 10;

	/** Boat detail pass: which colourway a rope wears, the row of T_RopeColourways (Inputs/rope/colourways.json order).
	 *  M_RigRope reads it from the vertex colour's red channel; wires use kLookPlain for a smooth tube (the tiller
	 *  extension) and 0 for 1x19 strand. */
	namespace RopeLook
	{
		constexpr uint8 Mainsheet = 0;      // white with red flecks (TX 7295 EC, Bean's lesson photos)
		constexpr uint8 JibPort = 1;        // port sheet role, even when the two sides share a cover
		constexpr uint8 JibStbd = 2;        // starboard sheet role
		constexpr uint8 Vang = 5;           // blue/white mix
		constexpr uint8 Whipping = 4;      // white twine with blue flecks
		constexpr uint8 CutEnd = 12;        // dark, sealed polyester
		constexpr uint8 Ocean = 11;         // ocean blue with silver tracer, matching the 69's primary wraps
		constexpr uint8 Plain = 255;
	}

	/** Boat skins (docs/skins): the colourway column each look draws with on the boat whose lines are being built (set
	 *  at the top of UpdateModelRig, on the game thread; null: each look's own column). The look still names the rope:
	 *  only the colour sent to M_RigRope changes. */
	const uint8* GSkinRopeColumns = nullptr;
	inline float LookRed(uint8 Look) { return float(GSkinRopeColumns ? GSkinRopeColumns[Look] : Look) / 255.f; }

	/** One drawn line: from A to B (boat frame, cm), its radius, its slack (extra length as a fraction) and its look. */
	struct FRigLine
	{
		FVector A, B;
		float RadiusCm;
		float Slack;
		uint8 Look = 0;
		const TCHAR* Name = TEXT(""); // what the line is (the rig clearance test's reports): set by Label after each group
		// Rig clearance: how far each ring of the tube is lifted to lie over the boat instead of through it (a lazy sheet
		// over the cabin top, a sheet led up to a coachroof winch). AI boats' lines only (the classic lay); BridgeSupports.
		float Lift[kLineSegments + 1] = {};
		// The classic lay's sideways step (option A, Codex's choice on Dec 16): how far each ring is moved across the line, level in her
		// frame, to pass a sailor's limb that stands in its free sag rather than climb over it. Only rings whose free point is
		// inside a crew member's flesh, only as far as clears it. AI boats' lines only.
		FVector2f Side[kLineSegments + 1] = {};
		// Rope lay (the player's boat, docs/rope-lay): where this line runs on into the next line of the same rope (the
		// one starting within 3 cm of its end, in the same look), the radius it bends on there (a lead block's sheave, the
		// pass over the cabin top, a cam's fairlead; 0: it doesn't run on), and an explicit path that replaces the lay
		// (a winch's turns).
		float EndBendCm = 0.f;
		TArray<FVector> Path;
		// Rope realism 2: the Path's points are the rings themselves (a knot, baked with its own spacing): Path.Num() rings.
		bool bPathRings = false;
		bool bWhipTail = false; // exposed figure-eight end only
		// Rope physics (docs/rope-sim/): which piece of loose rope the line belongs to. 0: one of its own, known by its name,
		// its look and its place among the lines like it. Lines that follow one another in a rope with the same number are
		// one piece end to end (a lazy sheet's two lines over the cabin top), and the number stays with the rope when the
		// lines change (a jib sheet is the same rope working and lazy). kNeverLoose: always the lay.
		uint32 Loose = 0;
	};
	constexpr uint32 kNeverLoose = MAX_uint32;

	/** Rope lay (docs/rope-lay): the player's boat's ropes. Every rope there has kRopeRings + 1 rings of kRopeSides sides
	 *  (the section keeps its vertex count; the rings are packed where the rope bends), against kLineSegments + 1 of
	 *  kLineSides on AI boats, which keep the free curve and the old drape. */
	constexpr int32 kRopeRings = 24;
	constexpr int32 kRopeSides = 12;
	constexpr int32 kWhipTurns = 8;
	constexpr int32 kWhipProfile = 4;
	constexpr int32 kWhipVerts = kRopeSides + (kWhipTurns * kRopeSides + 1) * kWhipProfile;
	static_assert(kRopeSides % (2 * (kWhipProfile - 1)) == 0);

	/** Rope lay: the jib sheet winches' drums (cm) on the boats whose sheets go to a winch (build_fleet.py winch(): the
	 *  kit's Winch16 drum, 3.2 cm, scaled to the catalogue size), 0 for none (the J/22's cam cleat, the Hobie's cars). */
	float JibWinchDrumCm(EBoatType Type)
	{
		// (the sockets: JibWinch_ is 8 cm over the winch's base on the monohulls and the Corsair, 6 cm on the cruising cat's roof)
		switch (Type)
		{
		case EBoatType::Catalina22: case EBoatType::Corsair880: return 3.2f;   // size 16
		case EBoatType::Catalina30: return 4.05f;                             // size 30
		case EBoatType::Lagoon42: return 4.67f;                               // size 40
		default: return 0.f;
		}
	}

	/** Rope lay: how far the JibWinch_ socket is over the winch's base (build_fleet.py: deck + 8 cm, the cruising cat's roof + 6). */
	double WinchBaseDropCm(EBoatType Type) { return Type == EBoatType::Lagoon42 ? 6.0 : 8.0; }

	inline Vec3 ToVec3(const FVector& V) { return Vec3(V.X, V.Y, V.Z); }
	inline FVector ToFVector(const Vec3& V) { return FVector(V.X, V.Y, V.Z); }

	FVector LinePoint(const FRigLine& L, const FVector& Sag, int32 I)
	{
		const float T = float(I) / kLineSegments;
		return L.A + (L.B - L.A) * T + Sag * (4.f * T * (1.f - T)) + FVector(L.Side[I].X, L.Side[I].Y, L.Lift[I]);
	}

	/** The classic lay's drape (AI boats, ghosts, -SailingClassicRopes): a rope under tension bridges the things it rests
	 *  on. A single lifted ring made a spike in the rope; instead the lift follows its upper convex hull between contacts,
	 *  which keeps the free parabola's curve between them. It only raises rings, and both fittings stay where they are.
	 *  (Ported from codex/sheet-hull-clearance 01036d175; docs/sheet-clearance. Sailing::BridgeLift, RopeDrape.h.) */
	void BridgeSupports(FRigLine& L) { Sailing::BridgeLift(L.Lift, kLineSegments); }

	/** Mid-span sag of a line of length L with a small extra length fraction e: a parabola with e = 8/3 (s/L)^2. */
	float SagFor(float LengthCm, float Slack)
	{
		return LengthCm * FMath::Sqrt(FMath::Max(Slack, 0.f) * 3.f / 8.f);
	}

	/** The tube's streams. UV0: U = arc length over one lay of the cover (5 diameters for braid, 11 for 1x19 wire), V once
	 *  round, with a seam column so V runs 0..1; the tangent runs along the line (the braid's normal map is in that frame);
	 *  the vertex colour's red is the look (RopeLook). */
	struct FTubeStreams
	{
		TArray<FVector> Verts, Normals;
		TArray<FVector2D> UV0;
		TArray<FLinearColor> Colors;
		TArray<FProcMeshTangent> Tangents;
		TArray<int32> Tris;
	};

	/** The mid-span sag of a line: across it, in the plane of the line and gravity. */
	FVector SagOf(const FRigLine& L, const FVector& Down)
	{
		const FVector D = L.B - L.A;
		const float Len = D.Size();
		const FVector Dir = Len > 1e-3f ? D / Len : FVector::UpVector;
		const FVector Sag = Down - FVector::DotProduct(Down, Dir) * Dir;
		return Sag.GetSafeNormal() * SagFor(Len, L.Slack);
	}

	/** pc/rig-lines: the camera for the on-screen minimum width (boat frame), or off. */
	struct FLineWidening
	{
		FVector Eye = FVector::ZeroVector;
		float PxAngle = 0.f;   // radians per pixel across the view
		bool bOn = false;
	};

	/** pc/rig-lines (docs/rig-lines): a ring's drawn radius, at least kMinLinePx across at its own distance from the camera.
	 *  It steps by a quarter at a time (Exponent counts the steps), so a moving camera changes a line only now and then. */
	constexpr float kMinLinePx = 1.2f;
	float RingRadius(float RadiusCm, const FVector& C, const FLineWidening& W, int32* Exponent = nullptr)
	{
		const float MinR = W.bOn ? 0.5f * kMinLinePx * W.PxAngle * float(FVector::Dist(W.Eye, C)) : 0.f;
		if (MinR <= RadiusCm || RadiusCm <= 0.f) return RadiusCm;
		const float Steps = FMath::CeilToFloat(FMath::Loge(MinR / RadiusCm) / FMath::Loge(1.25f));
		if (Exponent) *Exponent += int32(Steps);
		return RadiusCm * FMath::Pow(1.25f, Steps);
	}

	/** Round the tube: the ring's cosines and sines, worked out once. */
	struct FRingTable
	{
		float Cos[kLineSides + 1], Sin[kLineSides + 1];
		FRingTable()
		{
			for (int32 K = 0; K <= kLineSides; ++K)
			{
				Cos[K] = FMath::Cos(2.f * PI * K / kLineSides);
				Sin[K] = FMath::Sin(2.f * PI * K / kLineSides);
			}
		}
	};

	void AppendTube(const FRigLine& L, const FVector& Sag, float LayDiameters, const FLineWidening& Widen, FTubeStreams& Out, bool bTris)
	{
		static const FRingTable Ring;
		const FVector D = L.B - L.A;
		const float Len = D.Size();
		const FVector Dir = Len > 1e-3f ? D / Len : FVector::UpVector;
		const FVector Ref = FMath::Abs(Dir.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector;
		const FVector U = FVector::CrossProduct(Dir, Ref).GetSafeNormal();
		const FVector W = FVector::CrossProduct(Dir, U);
		const int32 Base = Out.Verts.Num();
		const float Lay = FMath::Max(LayDiameters * 2.f * L.RadiusCm, 0.01f);
		const FLinearColor Look(LookRed(L.Look), 0.f, 0.f, 1.f);
		float Arc = 0.f;
		FVector Prev = L.A;
		for (int32 I = 0; I <= kLineSegments; ++I)
		{
			const float T = float(I) / kLineSegments;
			const FVector C = LinePoint(L, Sag, I);
			Arc += FVector::Dist(C, Prev);
			Prev = C;
			// Along the sagged curve: the parabola's derivative (and the drape's, between its neighbours).
			const FVector Along = (D + Sag * (4.f - 8.f * T)).GetSafeNormal()
				+ FVector(L.Side[FMath::Min(I + 1, kLineSegments)].X - L.Side[FMath::Max(I - 1, 0)].X, L.Side[FMath::Min(I + 1, kLineSegments)].Y - L.Side[FMath::Max(I - 1, 0)].Y,
					L.Lift[FMath::Min(I + 1, kLineSegments)] - L.Lift[FMath::Max(I - 1, 0)]) / FMath::Max(2.f * Len / kLineSegments, 1.f);
			const FProcMeshTangent Tangent(Along.GetSafeNormal(), false);
			const float UArc = Arc / Lay;
			const float R = RingRadius(L.RadiusCm, C, Widen);
			for (int32 K = 0; K <= kLineSides; ++K)
			{
				const FVector N = U * Ring.Cos[K] + W * Ring.Sin[K];
				Out.Verts.Add(C + N * R);
				Out.Normals.Add(N);
				Out.UV0.Add(FVector2D(UArc, float(K) / kLineSides));
				if (bTris) Out.Colors.Add(Look); // the look never changes: sent once, at build (an update skips an empty stream)
				Out.Tangents.Add(Tangent);
			}
		}
		if (!bTris) return;
		constexpr int32 RingVerts = kLineSides + 1;
		for (int32 I = 0; I < kLineSegments; ++I)
		{
			for (int32 K = 0; K < kLineSides; ++K)
			{
				const int32 A0 = Base + I * RingVerts + K, A1 = A0 + 1;
				const int32 B0 = A0 + RingVerts, B1 = A1 + RingVerts;
				Out.Tris.Append({ A0, B0, B1, A0, B1, A1 });
			}
		}
	}

	/** Boat fidelity 4: a rope along a polyline (a coiled tail), Catmull-Rom smoothed (two steps per span), its rings carried
	 *  along by parallel transport so the braid doesn't twist; the same streams as AppendTube (U over 5 diameters). */
	void AppendPolyTube(const TArray<FVector>& P, float RadiusCm, uint8 Look, FTubeStreams& Out)
	{
		static const FRingTable Ring;
		if (P.Num() < 2) return;
		TArray<FVector> C;
		for (int32 I = 0; I + 1 < P.Num(); ++I)
		{
			const FVector P0 = P[FMath::Max(I - 1, 0)], P1 = P[I], P2 = P[I + 1], P3 = P[FMath::Min(I + 2, P.Num() - 1)];
			for (int32 S = 0; S < 2; ++S)
			{
				const float T = S * 0.5f, T2 = T * T, T3 = T2 * T;
				C.Add(0.5f * (2.f * P1 + (P2 - P0) * T + (2.f * P0 - 5.f * P1 + 4.f * P2 - P3) * T2 + (3.f * P1 - P0 - 3.f * P2 + P3) * T3));
			}
		}
		C.Add(P.Last());
		const int32 Base = Out.Verts.Num();
		const float Lay = 5.f * 2.f * RadiusCm;
		const FLinearColor Col(LookRed(Look), 0.f, 0.f, 1.f);
		FVector Along = (C[1] - C[0]).GetSafeNormal();
		FVector U = FVector::CrossProduct(Along, FMath::Abs(Along.Z) < 0.9f ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
		float Arc = 0.f;
		for (int32 I = 0; I < C.Num(); ++I)
		{
			const FVector NewAlong = (C[FMath::Min(I + 1, C.Num() - 1)] - C[FMath::Max(I - 1, 0)]).GetSafeNormal();
			U = (U - FVector::DotProduct(U, NewAlong) * NewAlong).GetSafeNormal();   // parallel transport
			Along = NewAlong;
			const FVector W = FVector::CrossProduct(Along, U);
			if (I > 0) Arc += FVector::Dist(C[I], C[I - 1]);
			const FProcMeshTangent Tangent(Along, false);
			for (int32 K = 0; K <= kLineSides; ++K)
			{
				const FVector N = U * Ring.Cos[K] + W * Ring.Sin[K];
				Out.Verts.Add(C[I] + N * RadiusCm);
				Out.Normals.Add(N);
				Out.UV0.Add(FVector2D(Arc / Lay, float(K) / kLineSides));
				Out.Colors.Add(Col);
				Out.Tangents.Add(Tangent);
			}
		}
		constexpr int32 RingVerts = kLineSides + 1;
		for (int32 I = 0; I + 1 < C.Num(); ++I)
		{
			for (int32 K = 0; K < kLineSides; ++K)
			{
				const int32 A0 = Base + I * RingVerts + K, A1 = A0 + 1;
				const int32 B0 = A0 + RingVerts, B1 = A1 + RingVerts;
				Out.Tris.Append({ A0, B0, B1, A0, B1, A1 });
			}
		}
	}

	/** Rope lay: how many rings a line of the player's boat has (fixed for the line, so the mesh keeps its vertex count). */
	int32 RopeRingCount(const FRigLine& L) { return L.bPathRings ? L.Path.Num() : kRopeRings + 1; }

	// Both axes must agree at a handoff. Transporting only U left a wedge of daylight between
	// the last ring of the straight lead and the first ring of the helical winch turns.
	struct FRopeFrame
	{
		FVector Along = FVector::ZeroVector;
		FVector U = FVector::ZeroVector;
	};

	/** Rope lay (docs/rope-lay): a rope through its laid rings (kRopeSides round), carried along by parallel transport so
	 *  the braid doesn't twist. U = (UStartCm + arc) over one lay of the cover, so where a sheet runs on from one line to
	 *  the next (through a block) its braid does too, and trimming moves it; the start is kept to its fraction (the texture
	 *  repeats every lay). Widened to the on-screen minimum ring by ring as AppendTube does. */
	void AppendRingTube(const std::vector<Vec3>& Rings, float RadiusCm, double UStartCm, float LayDiameters, uint8 Look,
		const FLineWidening& Widen, FTubeStreams& Out, bool bTris, bool bWhipTail, FRopeFrame* InOutFrame = nullptr)
	{
		struct FSides
		{
			float Cos[kRopeSides + 1], Sin[kRopeSides + 1];
			FSides()
			{
				for (int32 K = 0; K <= kRopeSides; ++K)
				{
					Cos[K] = FMath::Cos(2.f * PI * K / kRopeSides);
					Sin[K] = FMath::Sin(2.f * PI * K / kRopeSides);
				}
			}
		};
		static const FSides Ring;
		const int32 N = int32(Rings.size());
		const int32 Base = Out.Verts.Num();
		const double Lay = FMath::Max(double(LayDiameters) * 2.0 * RadiusCm, 0.01);
		const FLinearColor Col(LookRed(Look), 0.f, 0.f, 1.f);
		const double U0 = FMath::Frac(UStartCm / Lay);
		FVector Along = N >= 2 ? (ToFVector(Rings[1]) - ToFVector(Rings[0])).GetSafeNormal() : FVector::ForwardVector;
		if (Along.IsNearlyZero()) Along = FVector::ForwardVector;
		const bool bJoin = InOutFrame && !InOutFrame->Along.IsNearlyZero();
		if (bJoin) Along = InOutFrame->Along;
		FVector U = bJoin ? InOutFrame->U : FVector::ZeroVector;
		if (U.IsNearlyZero()) U = FVector::CrossProduct(Along, FMath::Abs(Along.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
		double Arc = 0.0;
		for (int32 I = 0; I < N; ++I)
		{
			const FVector C = ToFVector(Rings[I]);
			FVector NewAlong = (ToFVector(Rings[FMath::Min(I + 1, N - 1)]) - ToFVector(Rings[FMath::Max(I - 1, 0)])).GetSafeNormal();
			if ((I == 0 && bJoin) || NewAlong.IsNearlyZero()) NewAlong = Along;
			U = (U - FVector::DotProduct(U, NewAlong) * NewAlong).GetSafeNormal();   // parallel transport
			if (U.IsNearlyZero()) U = FVector::CrossProduct(NewAlong, FMath::Abs(NewAlong.Z) < 0.9 ? FVector::UpVector : FVector::ForwardVector).GetSafeNormal();
			Along = NewAlong;
			const FVector W = FVector::CrossProduct(Along, U);
			if (I > 0) Arc += FVector::Dist(C, ToFVector(Rings[I - 1]));
			const FProcMeshTangent Tangent(Along, false);
			const float R = RingRadius(RadiusCm, C, Widen);
			const float UArc = float(U0 + Arc / Lay);
			for (int32 K = 0; K <= kRopeSides; ++K)
			{
				const FVector Nrm = U * Ring.Cos[K] + W * Ring.Sin[K];
				Out.Verts.Add(C + Nrm * R);
				Out.Normals.Add(Nrm);
				Out.UV0.Add(FVector2D(UArc, float(K) / kRopeSides));
				if (bTris) Out.Colors.Add(Col);
				Out.Tangents.Add(Tangent);
			}
		}
		if (InOutFrame) *InOutFrame = { Along, U };
		if (bWhipTail && N >= 2)
		{
			// Veyrholm stopper: a sealed end and eight close turns of waxed twine centred .65 diameters
			// back from the cut. Follow the last laid ring, including its on-screen widening. Only draw
			// the exposed half of each turn. The underside is inside the rope.
			const FVector End = ToFVector(Rings.back());
			const float R = RingRadius(RadiusCm, End, Widen);
			const FVector W = FVector::CrossProduct(Along, U);
			const int32 Cap = Out.Verts.Num();
			for (int32 K = 0; K < kRopeSides; ++K)
			{
				Out.Verts.Add(End + (U * Ring.Cos[K] + W * Ring.Sin[K]) * R);
				Out.Normals.Add(Along);
				Out.Tangents.Add(FProcMeshTangent(U, false));
				Out.UV0.Emplace(.5 + .1 * Ring.Cos[K], .5 + .1 * Ring.Sin[K]);
				if (bTris) Out.Colors.Emplace(LookRed(RopeLook::CutEnd), 0.f, 0.f, 1.f);
			}
			if (bTris)
			{
				for (int32 K = 1; K + 1 < kRopeSides; ++K) Out.Tris.Append({ Cap, Cap + K + 1, Cap + K });
			}

			constexpr float Pitch = .19f; // in rope radii
			const int32 Start = Out.Verts.Num();
			for (int32 I = 0; I <= kWhipTurns * kRopeSides; ++I)
			{
				const float T = float(I) / kRopeSides;
				const int32 K = I % kRopeSides;
				const FVector Radial = U * Ring.Cos[K] + W * Ring.Sin[K];
				const FVector Around = W * Ring.Cos[K] - U * Ring.Sin[K];
				const FVector C = End + R * (Radial + Along * (Pitch * (T - .5f * kWhipTurns) - 1.3f));
				const FProcMeshTangent Tangent(Around, false);
				for (int32 J = 0; J < kWhipProfile; ++J)
				{
					const int32 A = J * kRopeSides / (2 * (kWhipProfile - 1)); // 0, 60, 120 and 180 degrees
					const FVector Normal = Radial * Ring.Sin[A] - Along * Ring.Cos[A];
					Out.Verts.Add(C + (.515f * Pitch * R) * Normal);
					Out.Normals.Add(Normal);
					Out.Tangents.Add(Tangent);
					Out.UV0.Emplace(2.f * PI * T / (5.f * Pitch), float(J) / (2 * (kWhipProfile - 1)));
					if (!bTris) continue;
					Out.Colors.Emplace(LookRed(RopeLook::Whipping), 0.f, 0.f, 1.f);
					if (I == 0 || J == 0) continue;
					const int32 B = Start + I * kWhipProfile + J;
					Out.Tris.Append({ B - kWhipProfile - 1, B - kWhipProfile, B, B - kWhipProfile - 1, B, B - 1 });
				}
			}
		}
		if (!bTris) return;
		constexpr int32 RingVerts = kRopeSides + 1;
		for (int32 I = 0; I + 1 < N; ++I)
		{
			for (int32 K = 0; K < kRopeSides; ++K)
			{
				const int32 A0 = Base + I * RingVerts + K, A1 = A0 + 1;
				const int32 B0 = A0 + RingVerts, B1 = A1 + RingVerts;
				Out.Tris.Append({ A0, B0, B1, A0, B1, A1 });
			}
		}
	}

	/** Rope lay (docs/rope-lay, RopeLay.h): lays the player's boat's ropes. Each line on its own over the boat, the crew and
	 *  the lifelines (Context finds what a line could touch, Blocked says whether a point is in it); then each rope as a
	 *  whole, its lines in the order they run (a line runs on into the one that starts where it ends: EndBendCm), with its
	 *  joins rounded on their blocks and its own bends over edges; then each line's kRopeRings + 1 rings, packed where it
	 *  bends, its spans checked clear. UStartCm: how far along its rope each line starts (the braid runs on through a
	 *  block; the mainsheet tackle's parts follow one another round its sheaves).
	 *  Rope physics (docs/rope-sim/, RopeLoose.h): with Loose, each piece of rope's laid path is handed to it once the rope
	 *  is rounded, and where it gives the piece back as a loose rope (slack, swinging, lying on the boat) the line's rings
	 *  are placed along that instead; a piece pulled tight comes back as the lay. The rings are still checked clear. */
	template <typename FNearFleshT, typename ContextFn, typename BlockedFn>
	void LayFineRopes(const TArray<FRigLine>& Ropes, const FVector& Down, const ContextFn& Context, const BlockedFn& Blocked,
		Sailing::RopeSim::FLooseRopes* Loose, TArray<std::vector<Vec3>>& Rings, TArray<double>& UStartCm, TArray<int32>& PrevOut)
	{
		const int32 N = Ropes.Num();
		Rings.SetNum(N);
		UStartCm.Init(0.0, N);
		TArray<FNearFleshT> Near;
		Near.SetNum(N);
		TArray<bool> Reaches, Lifted, Laid;
		Reaches.Init(false, N);
		Lifted.Init(false, N);
		Laid.Init(false, N);
		std::vector<std::vector<RopeLay::FPoint>> Dense(size_t(FMath::Max(N, 0)));
		const RopeLay::FSettings Set;
		const Vec3 Up(0.0, 0.0, 1.0);
		// 1. Each line laid on its own: an explicit path (a winch's turns) as it is, the vang free between its blocks.
		for (int32 K = 0; K < N; ++K)
		{
			const FRigLine& L = Ropes[K];
			if (L.Path.Num() >= 2)
			{
				for (const FVector& P : L.Path) { RopeLay::FPoint Q; Q.P = ToVec3(P); Dense[K].push_back(Q); }
				continue;
			}
			const FVector Sag = SagOf(L, Down);
			if (FCString::Strcmp(L.Name, TEXT("vang")) == 0)
			{
				RopeLay::Lay(ToVec3(L.A), ToVec3(L.B), ToVec3(Sag), L.RadiusCm, Up, Set, [](const Vec3&) { return false; }, Dense[K]);
				continue;
			}
			Laid[K] = true;
			Reaches[K] = Context(L, Sag, Near[K]);
			auto InLine = [&](const Vec3& P) { return Blocked(L, Near[K], Reaches[K], ToFVector(P)); };
			Lifted[K] = RopeLay::Lay(ToVec3(L.A), ToVec3(L.B), ToVec3(Sag), L.RadiusCm, Up, Set, InLine, Dense[K]);
		}
		// 2. Which line each runs on into: the one of the same look starting within 3 cm of its end.
		TArray<int32> Next, Prev;
		Next.Init(INDEX_NONE, N);
		Prev.Init(INDEX_NONE, N);
		for (int32 K = 0; K < N; ++K)
		{
			if (Ropes[K].EndBendCm <= 0.f) continue;
			for (int32 J = 0; J < N; ++J)
			{
				if (J == K || Prev[J] != INDEX_NONE || Next[J] == K || Ropes[J].Look != Ropes[K].Look) continue;
				if (FVector::DistSquared(Ropes[J].A, Ropes[K].B) < 9.0) { Next[K] = J; Prev[J] = K; break; }
			}
		}
		// 3. Each rope rounded as a whole.
		TArray<TArray<int32, TInlineAllocator<8>>> Chains;
		// (rope physics: the pieces handed to Loose, each the lines it runs through; a line that came back loose)
		struct FLoosePiece { int32 Job = -1; TArray<int32, TInlineAllocator<4>> Lines; };
		TArray<FLoosePiece> LoosePieces;
		TArray<bool> Loosened;
		Loosened.Init(false, N);
		auto CanLoose = [&Ropes, &Dense](int32 K)
		{
			return Ropes[K].Loose != kNeverLoose && Ropes[K].Path.Num() < 2 && Ropes[K].RadiusCm > 0.05f && Dense[K].size() >= 2;
		};
		// (a piece's key: its own number, or its name, its look and its place among the lines like it)
		auto LooseKey = [&Ropes](int32 K) -> uint32
		{
			const FRigLine& L = Ropes[K];
			if (L.Loose != 0) return 0x80000000u | L.Loose;
			uint32 Hash = 2166136261u, Ordinal = 0;
			for (const TCHAR* C = L.Name; *C; ++C) Hash = (Hash ^ uint32(*C)) * 16777619u;
			for (int32 J = 0; J < K; ++J) if (Ropes[J].Look == L.Look && FCString::Strcmp(Ropes[J].Name, L.Name) == 0) ++Ordinal;
			return (Hash & 0x7fff0000u) | (uint32(L.Look) << 8) | (Ordinal & 0xffu);
		};
		for (int32 Head = 0; Head < N; ++Head)
		{
			if (Prev[Head] != INDEX_NONE) continue;
			std::vector<std::vector<RopeLay::FPoint>*> Members;
			std::vector<double> Joins;
			TArray<int32, TInlineAllocator<8>> Order;
			for (int32 K = Head, Steps = 0; K != INDEX_NONE && Steps < N; K = Next[K], ++Steps)
			{
				Order.Add(K);
				Members.push_back(&Dense[K]);
				Joins.push_back(Next[K] != INDEX_NONE ? double(Ropes[K].EndBendCm) : 0.0);
			}
			const double Radius = Ropes[Head].RadiusCm;
			RopeLay::RoundChain(Members, Joins, 6.0 * Radius, RopeLay::kDipShare * Radius);
			for (int32 At = 0; Loose && At < Order.Num(); )
			{
				const int32 K0 = Order[At];
				int32 EndAt = At + 1;
				if (!CanLoose(K0)) { At = EndAt; continue; }
				while (EndAt < Order.Num() && Ropes[K0].Loose != 0 && Ropes[Order[EndAt]].Loose == Ropes[K0].Loose && CanLoose(Order[EndAt])) ++EndAt;
				// The piece's laid path end to end, and the slack the rig gives it (by its lines' lengths).
				std::vector<Vec3> Path;
				double SlackSum = 0.0, LenSum = 0.0;
				for (int32 M = At; M < EndAt; ++M)
				{
					const int32 K = Order[M];
					for (size_t I = Path.empty() ? 0 : 1; I < Dense[K].size(); ++I) Path.push_back(Dense[K][I].P);
					const double Len = FVector::Dist(Ropes[K].A, Ropes[K].B);
					SlackSum += double(Ropes[K].Slack) * Len;
					LenSum += Len;
				}
				const int32 Job = Loose->Submit(LooseKey(K0), Ropes[K0].RadiusCm, LenSum > 1e-6 ? SlackSum / LenSum : 0.0, Path);
				if (Job >= 0)
				{
					FLoosePiece& Piece = LoosePieces.AddDefaulted_GetRef();
					Piece.Job = Job;
					for (int32 M = At; M < EndAt; ++M) Piece.Lines.Add(Order[M]);
				}
				At = EndAt;
			}
			Chains.Add(MoveTemp(Order));
		}
		// 3b. Rope physics: every piece worked out (side by side: they don't touch one another), and the loose ones' points
		// put in place of the lay's, shared among the piece's lines by their laid lengths. A piece starts and ends where the
		// lay does (its fittings), so it meets its neighbours as the lay did.
		if (Loose)
		{
			TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_RopeSim);
			const int32 NumJobs = Loose->NumJobs();
			if (NumJobs > 2) ParallelFor(NumJobs, [Loose](int32 J) { Loose->RunJob(J); });
			else for (int32 J = 0; J < NumJobs; ++J) Loose->RunJob(J);
			static SailingArgs::FCachedFlag DebugRopeEventsArg(TEXT("SailingDebugRopeSim"));
			const bool bDebugEvents = DebugRopeEventsArg.Get();
			for (const FLoosePiece& Piece : LoosePieces)
			{
				// (-SailingDebugRopeSim: every rope started again from its lay, by name and why)
				if (bDebugEvents && Loose->Event(Piece.Job) == 4)
				{
					// (not a fail-safe: the boat was put down a moment ago, FLooseSettings::SettleSeconds)
					UE_LOG(LogTemp, Log, TEXT("Rope sim: frame %llu, the %s (look %d) is put back on its lay while the boat settles after a start"), (unsigned long long)GFrameCounter,
						Ropes[Piece.Lines[0]].Name, int32(Ropes[Piece.Lines[0]].Look));
				}
				else if (bDebugEvents && Loose->Event(Piece.Job) >= 0)
				{
					static const TCHAR* const Why[4] = { TEXT("the solver laid it again"), TEXT("caught stretched"), TEXT("the wrong side of the mast too long"), TEXT("a jump") };
					UE_LOG(LogTemp, Log, TEXT("Rope sim: frame %llu, the %s (look %d) starts again from its lay: %s"), (unsigned long long)GFrameCounter, Ropes[Piece.Lines[0]].Name,
						int32(Ropes[Piece.Lines[0]].Look), Why[FMath::Clamp(Loose->Event(Piece.Job), 0, 3)]);
				}
				const std::vector<Vec3>* Sim = Loose->Result(Piece.Job);
				const int32 Count = Sim ? int32(Sim->size()) : 0;
				const int32 NumLines = Piece.Lines.Num();
				if (Count < 2 || Count <= NumLines) continue;
				TArray<double, TInlineAllocator<4>> Lens;
				double Total = 0.0;
				for (const int32 K : Piece.Lines)
				{
					double Len = 0.0;
					for (size_t I = 0; I + 1 < Dense[K].size(); ++I) Len += (Dense[K][I + 1].P - Dense[K][I].P).Length();
					Lens.Add(Len);
					Total += Len;
				}
				const Vec3 First = Dense[Piece.Lines[0]].front().P, Last = Dense[Piece.Lines.Last()].back().P;
				int32 From = 0;
				double Cum = 0.0;
				for (int32 M = 0; M < NumLines; ++M)
				{
					const int32 K = Piece.Lines[M];
					Cum += Lens[M];
					const int32 Want = int32(std::lround(double(Count - 1) * Cum / FMath::Max(Total, 1e-6)));
					const int32 To = M + 1 == NumLines ? Count - 1 : FMath::Clamp(Want, From + 1, Count - 1 - (NumLines - 1 - M));
					Dense[K].clear();
					for (int32 I = From; I <= To; ++I)
					{
						RopeLay::FPoint Q;
						Q.P = (*Sim)[size_t(I)];
						Q.T = double(I - From) / double(FMath::Max(To - From, 1));
						Dense[K].push_back(Q);
					}
					Loosened[K] = true;
					From = To;
				}
				Dense[Piece.Lines[0]].front().P = First;
				Dense[Piece.Lines.Last()].back().P = Last;
			}
		}
		// 3c. Each line's rings; the braid's start runs on along the rope.
		double Tackle = 0.0;
		for (const TArray<int32, TInlineAllocator<8>>& Order : Chains)
		{
			const int32 Head = Order[0];
			double Along = 0.0;
			for (const int32 K : Order)
			{
				if (Ropes[K].bPathRings)
				{
					Rings[K].clear();
					for (const FVector& P : Ropes[K].Path) Rings[K].push_back(ToVec3(P));
				}
				else
				{
					// (A loose rope's line can be metres long and wrap a sailor's hips on the way: its rings are packed harder
					// where it bends, or the straight spans between them cut the wrap's chord through the body, which no lift
					// clears against an upright trunk: Bluebonnet's lazy jib sheet, SailingSim.Visual.SheetClearance.)
					RopeLay::PlaceRings(Dense[K], kRopeRings, Loosened[K] ? 1.5 : 0.35, Rings[K]);
				}
				// (a line that touched nothing, near no sailor and clear of the lifelines has no span to check; a loose rope's
				// rings are always checked: its own boat is the lay's grown by a cell, and nothing of the crew is thin to it)
				if (Laid[K] && (Lifted[K] || Near[K].Num() > 0 || Reaches[K] || Loosened[K]))
				{
					const FRigLine& L = Ropes[K];
					// A loose rope's line is the stretch of the rope the length split gave it, not its lay's chord: the crew
					// near it are found along that (Bluebonnet's lazy jib sheet, on a tack, lay its stretch over a sailor's knee
					// 9 m from its line's chord, and the rings, never told of the knee, cut through it:
					// SailingSim.Visual.SheetClearance).
					if (Loosened[K] && Dense[K].size() >= 2)
					{
						FRigLine Stretch = L;
						Stretch.A = ToFVector(Dense[K].front().P);
						Stretch.B = ToFVector(Dense[K].back().P);
						FVector Off = FVector::ZeroVector;
						for (const RopeLay::FPoint& DP : Dense[K])
						{
							const FVector Pt = ToFVector(DP.P);
							const FVector Dv = Pt - FMath::ClosestPointOnSegment(Pt, Stretch.A, Stretch.B);
							if (Dv.SizeSquared() > Off.SizeSquared()) Off = Dv;
						}
						Reaches[K] = Context(Stretch, Off, Near[K]) || Reaches[K];
					}
					auto InLine = [&](const Vec3& P) { return Blocked(L, Near[K], Reaches[K], ToFVector(P)); };
					// (a line across the lifelines every 0.9 cm against the wires grown by half a centimetre: no piece that short
					// steps over one, SailingSim.Visual.RopeLay.OverALifeline)
					RopeLay::ClearSpans(Rings[K], L.RadiusCm, Up, Set, InLine, 24, Reaches[K] ? 0.9 : Near[K].Num() > 0 ? 2.0 : 0.0);
				}
				UStartCm[K] = Along;
				Along += RopeLay::Length(Rings[K]);
			}
			// (the mainsheet tackle's parts, each a rope of its own here, run on round the sheaves one after another)
			if (Order.Num() == 1 && FCString::Strcmp(Ropes[Head].Name, TEXT("mainsheet")) == 0)
			{
				UStartCm[Head] = Tackle;
				Tackle += RopeLay::Length(Rings[Head]);
			}
		}
		// 4. Every line has exactly kRopeRings + 1 rings (the section's vertex count is fixed): one a chain never reached
		// (a ring of lines, which no rig makes) is placed on its own, unrounded.
		for (int32 K = 0; K < N; ++K)
		{
			if (int32(Rings[K].size()) == RopeRingCount(Ropes[K])) continue;
			Rings[K].clear();
			if (Ropes[K].bPathRings) for (const FVector& P : Ropes[K].Path) Rings[K].push_back(ToVec3(P));
			else RopeLay::PlaceRings(Dense[K], kRopeRings, 0.35, Rings[K]);
			Prev[K] = INDEX_NONE;
		}
		PrevOut = MoveTemp(Prev);
	}

#include "J22CoilData.inl"

	/** Rope physics (docs/rope-sim/): the boat as a loose rope meets it, baked from the solid boat the lay and the crew
	 *  already use (CrewInsideBoat), on a worker: a 2 cm grid on the small boats, coarser on the big ones (150,000 nodes at
	 *  most), from 0.6 m under the lowest sheer to 1.7 m over the highest. */
	TSharedPtr<Sailing::RopeSim::FHeightField, ESPMode::ThreadSafe> BakeRopeField(const FBoatConfig& Cfg, double HullDepth, bool bBridge)
	{
		TRACE_CPUPROFILER_EVENT_SCOPE(Sailing_RopeFieldBake);
		const double BakeStart = FPlatformTime::Seconds();
		double X0 = 1e9, X1 = -1e9, Y0 = 1e9, Y1 = -1e9, ZLow = 1e9, ZHigh = -1e9;
		for (const FHullShape& H : Cfg.Hulls)
		{
			X0 = FMath::Min(X0, H.SternX);
			X1 = FMath::Max(X1, H.BowX);
			for (int32 I = 0; I <= 24; ++I)
			{
				const double X = FMath::Lerp(H.SternX, H.BowX, double(I) / 24.0);
				const double Half = FMath::Max(H.MaxHalfBeam, H.DeckHalfBeam(X));
				Y0 = FMath::Min(Y0, H.CenterY - Half);
				Y1 = FMath::Max(Y1, H.CenterY + Half);
				ZLow = FMath::Min(ZLow, H.SheerHeight(X));
				ZHigh = FMath::Max(ZHigh, H.SheerHeight(X));
			}
		}
		TSharedPtr<Sailing::RopeSim::FHeightField, ESPMode::ThreadSafe> Field = MakeShared<Sailing::RopeSim::FHeightField, ESPMode::ThreadSafe>();
		if (X1 <= X0 || Y1 <= Y0) return Field;
		const Vec3 Lo((X0 - 0.3) * CmPerMeter, (Y0 - 0.3) * CmPerMeter, (ZLow - 0.6) * CmPerMeter);
		const Vec3 Hi((X1 + 0.3) * CmPerMeter, (Y1 + 0.3) * CmPerMeter, (ZHigh + 1.7) * CmPerMeter);
		const double Cell = Sailing::RopeSim::FHeightField::CellFor(Lo, Hi, 2.0, 150000);
		Field->Bake(Lo, Hi, Cell, 2.5, [&Cfg, HullDepth, bBridge](const Vec3& P) { return CrewInsideBoat(Cfg, HullDepth, FVector(P.X, P.Y, P.Z) / CmPerMeter, bBridge); });
		UE_LOG(LogTemp, Log, TEXT("Rope sim: the boat's shape for her ropes, %d nodes %.1f cm apart, baked in %.0f ms"), Field->NumNodes(), Field->CellSize(),
			(FPlatformTime::Seconds() - BakeStart) * 1000.0);
		return Field;
	}
}

/** Rope physics: the mast as a loose rope meets it (cm). A rope's rings cut a bend's corner, so a rope round the mast is
 *  kept a little further off than its skin: 1 cm on a dinghy's mast, 2.5 on the biggest. */
static double RopeMastRadiusCm(const FBoatConfig& Cfg)
{
	const double Skin = 0.5 * Cfg.MastDiameter * CmPerMeter;
	return Skin + FMath::Clamp(0.1 * Skin + 0.6, 1.0, 2.5);
}

/** Rope physics (docs/rope-sim/): the player's boat's loose ropes from frame to frame (RopeLoose.h), the boat's shape for
 *  them and what it was baked for, and the boat's felt gravity as they are given it (eased over a twelfth of a second: a
 *  slam is a jolt to a rope, not a kick). */
struct FRopeLooseState
{
	Sailing::RopeSim::FLooseRopes Ropes;
	TSharedPtr<Sailing::RopeSim::FHeightField, ESPMode::ThreadSafe> Field;
	TFuture<TSharedPtr<Sailing::RopeSim::FHeightField, ESPMode::ThreadSafe>> Pending;
	std::vector<Sailing::RopeSim::FCapsule> Round;
	Sailing::Vec3 Felt = Sailing::Vec3(0.0, 0.0, -981.0);
	double FeltTime = -1.0;
	double HullDepth = 0.0;
	int32 BoatType = -1;
	bool bBridge = true;
	bool bBaking = false;
};

bool ASailboatPawn::UseC22Hero(EBoatType Type) const
{
	// The rebuilt Catalina 22 on every Catalina 22 once imported: the player's, the gallery's, AI boats and the ghost (Bean,
	// Nov 18: AI boats too; docs/c22-13). The cabin below stays the player's (BuildModelVisuals). -SailingClassicC22 keeps
	// the fleet model everywhere, for compared stills and benches.
	if (Type != EBoatType::Catalina22 || FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicC22"))) return false;
	return FPackageName::DoesPackageExist(TEXT("/Game/Boats/C22Hero/SM_C22Hero_Hull"));
}

bool ASailboatPawn::UseHobie16Hero(EBoatType Type) const
{
	// The rebuilt Hobie 16 (Tools/shipkit/hobie16, docs/hobie16-11) on every Hobie 16 once imported, as the Catalina 22: the
	// player's, the gallery's, AI boats and the ghost. -SailingClassicHobie16 keeps the fleet model, for compared stills.
	if (Type != EBoatType::Hobie16 || FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicHobie16"))) return false;
	return FPackageName::DoesPackageExist(TEXT("/Game/Boats/Hobie16Hero/SM_Hobie16Hero_Hull"));
}

// Fixed fittings share the hull pivot. Only load them on the matching full-size model.
FSoftObjectPath ASailboatPawn::DeckFittingsPath(EBoatType Type) const
{
	// The trimaran carries its seats and netting on this mesh.
	if ((bTrafficBoat || bGhost) && !bGalleryDisplay && Type != EBoatType::Corsair880) return {};
	if ((Type == EBoatType::Catalina22 && !UseC22Hero(Type)) ||
		(Type == EBoatType::Hobie16 && !UseHobie16Hero(Type)) ||
		(Type == EBoatType::J22 && FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicJ22")))) return {};

	// Tools/blender/build_deck_fittings.py, indexed by EBoatType.
	static const TCHAR* const Names[] = {
		TEXT("J22"), nullptr, nullptr, TEXT("Catalina22"), nullptr, TEXT("Hobie16"),
		TEXT("Corsair880"), nullptr, TEXT("Maxi"), TEXT("Bluebonnet"), TEXT("Commonwealth"), TEXT("Moth"), nullptr
	};
	static_assert(UE_ARRAY_COUNT(Names) == int32(EBoatType::Count));
	if (uint32(Type) >= uint32(EBoatType::Count) || !Names[int32(Type)]) return {};
	const FString Name = FString::Printf(TEXT("SM_%s_Fittings"), Names[int32(Type)]);
	const FString Package = TEXT("/Game/Boats/Detail/Fittings/") + Name;
	return FPackageName::DoesPackageExist(Package) ? FSoftObjectPath(Package + TEXT(".") + Name) : FSoftObjectPath();
}

TArray<FSoftObjectPath> ASailboatPawn::ModelAssetPaths(EBoatType Type) const
{
	// The same paths ModelMeshesFor loads (keep them in step): the showroom loads them asynchronously before SetBoat.
	// A ship drawn from her export (the frigate) loads all of hers, every stage's parts (ShipModelAssetPaths).
	TArray<FSoftObjectPath> Paths;
	const FSoftObjectPath Fittings = DeckFittingsPath(Type);
	if (Fittings.IsValid()) Paths.Add(Fittings);
	if (Sailing::IsSquareRigged(Type))
	{
		Paths.Append(ShipModelAssetPaths(FBoatConfig::Make(Type).Name));
		return Paths;
	}
	if (UseC22Hero(Type))
	{
		Paths.Add(FleetDeck::VisibilityPath(TEXT("C22Hero")));
		for (const TCHAR* Part : { TEXT("Hull"), TEXT("Mast"), TEXT("Boom"), TEXT("Rudder") })
		{
			Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Boats/C22Hero/SM_C22Hero_%s.SM_C22Hero_%s"), Part, Part)));
		}
		for (const TCHAR* Part : { TEXT("Interior"), TEXT("Glass"), TEXT("Keel"), TEXT("RudderBlade"), TEXT("Car") })
		{
			if (FPackageName::DoesPackageExist(FString::Printf(TEXT("/Game/Boats/C22Hero/SM_C22Hero_%s"), Part))) Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Boats/C22Hero/SM_C22Hero_%s.SM_C22Hero_%s"), Part, Part)));
		}
		return Paths;
	}
	if (UseHobie16Hero(Type))
	{
		Paths.Add(FleetDeck::VisibilityPath(TEXT("Hobie16Hero")));
		for (const TCHAR* Part : { TEXT("Hull"), TEXT("Mast"), TEXT("Boom"), TEXT("Rudder") })
		{
			Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Boats/Hobie16Hero/SM_Hobie16Hero_%s.SM_Hobie16Hero_%s"), Part, Part)));
		}
		for (const TCHAR* Part : { TEXT("RudderBlade"), TEXT("TillerBar"), TEXT("Car") })
		{
			if (FPackageName::DoesPackageExist(FString::Printf(TEXT("/Game/Boats/Hobie16Hero/SM_Hobie16Hero_%s"), Part))) Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Boats/Hobie16Hero/SM_Hobie16Hero_%s.SM_Hobie16Hero_%s"), Part, Part)));
		}
		return Paths;
	}
	const bool bHero = Type == EBoatType::J22 && !FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicJ22"))
		&& ((!bTrafficBoat && !bGhost) || bGalleryDisplay || FParse::Param(SailingArgs::Dev(), TEXT("SailingJ22Hero")));
	if (bHero)
	{
		for (const TCHAR* Part : { TEXT("Hull"), TEXT("Mast"), TEXT("Boom"), TEXT("Rudder"), TEXT("Interior"), TEXT("Glass") })
		{
			Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Boats/J22Hero/SM_J22H_%s.SM_J22H_%s"), Part, Part)));
		}
		// #618: its stowed tiller extension, once the hero has it as a part of its own.
		if (FPackageName::DoesPackageExist(TEXT("/Game/Boats/J22Hero/SM_J22H_TillerExt"))) Paths.Add(FSoftObjectPath(TEXT("/Game/Boats/J22Hero/SM_J22H_TillerExt.SM_J22H_TillerExt")));
		return Paths;
	}
	// The foiling moth (docs/moth-13): her nine parts, once imported (/Game/Boats/Moth).
	if (Type == EBoatType::Moth)
	{
		if (!FPackageName::DoesPackageExist(TEXT("/Game/Boats/Moth/SM_Moth_Hull")) || FParse::Param(SailingArgs::Dev(), TEXT("SailingProceduralBoats"))) return Paths;
		Paths.Add(FleetDeck::VisibilityPath(TEXT("Moth")));
		for (const TCHAR* Part : { TEXT("Hull"), TEXT("Mast"), TEXT("Boom"), TEXT("Rudder"), TEXT("Elevator"), TEXT("Flap"), TEXT("Wand"), TEXT("Rigging") })
		{
			const FString Path = FString::Printf(TEXT("/Game/Boats/Moth/SM_Moth_%s"), Part);
			if (FPackageName::DoesPackageExist(Path)) Paths.Add(FSoftObjectPath(Path + FString::Printf(TEXT(".SM_Moth_%s"), Part)));
		}
		return Paths;
	}
	static const TCHAR* BoatTags[] = { TEXT("J22"), TEXT("Sunfish"), TEXT("ILCA7"), TEXT("Catalina22"), TEXT("Catalina30"), TEXT("Hobie16"), TEXT("Corsair880"), TEXT("Lagoon42"), TEXT("Maxi"), TEXT("Bluebonnet"), nullptr, nullptr, TEXT("HR69") };   // (the frigate and the moth load their own above)
	static_assert(UE_ARRAY_COUNT(BoatTags) == int32(EBoatType::Count), "indexed by EBoatType");
	if (int32(Type) <= 0 || int32(Type) >= int32(UE_ARRAY_COUNT(BoatTags)) || FParse::Param(SailingArgs::Dev(), TEXT("SailingProceduralBoats"))) return Paths;
	const TCHAR* Tag = BoatTags[int32(Type)];
	if (!Tag) return Paths;
	// Bluebonnet's parts come from her shipkit build (Tools/shipkit/jclass): until they are imported she is drawn from her config.
	if (Type == EBoatType::Bluebonnet && !FPackageName::DoesPackageExist(TEXT("/Game/Boats/Bluebonnet/SM_Bluebonnet_Hull"))) return Paths;
	Paths.Add(FleetDeck::VisibilityPath(Tag));
	for (const TCHAR* Part : { TEXT("Hull"), TEXT("Mast"), TEXT("Boom"), TEXT("Rudder") })
	{
		Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Boats/%s/SM_%s_%s.SM_%s_%s"), Tag, Tag, Part, Tag, Part)));
	}
	// #618: a stowed tiller extension of its own (the Sunfish's), where the class has one.
	const FString Ext = FString::Printf(TEXT("/Game/Boats/%s/SM_%s_TillerExt"), Tag, Tag);
	if (FPackageName::DoesPackageExist(Ext)) Paths.Add(FSoftObjectPath(Ext + FString::Printf(TEXT(".SM_%s_TillerExt"), Tag)));
	if (Type == EBoatType::Bluebonnet && FPackageName::DoesPackageExist(TEXT("/Game/Boats/Bluebonnet/SM_Bluebonnet_Glass")))
		Paths.Add(FSoftObjectPath(TEXT("/Game/Boats/Bluebonnet/SM_Bluebonnet_Glass.SM_Bluebonnet_Glass")));
	// J-Class 14: a wheel of its own (Bluebonnet's), where the class has one.
	const FString Wheel = FString::Printf(TEXT("/Game/Boats/%s/SM_%s_Wheel"), Tag, Tag);
	if (FPackageName::DoesPackageExist(Wheel)) Paths.Add(FSoftObjectPath(Wheel + FString::Printf(TEXT(".SM_%s_Wheel"), Tag)));
	// The Veyrholm 69's cockpit assemblies (helm console with the live instruments, traveler car, mainsheet blocks) on every
	// 69; her cabin and its glazing on the player's boat only.
	if (Type == EBoatType::HR69)
	{
		for (const TCHAR* Part : { TEXT("Transom"), TEXT("Cockpit"), TEXT("Traveler"), TEXT("SheetBlock"), TEXT("ReturnBlock") })
			Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Boats/HR69/SM_HR69_%s.SM_HR69_%s"), Part, Part)));
	}
	if (Type == EBoatType::HR69 && !bTrafficBoat && !bGhost)
	{
		Paths.Add(FSoftObjectPath(HR69Wipers::Link));
		Paths.Add(FSoftObjectPath(HR69Wipers::Blade));
		for (const TCHAR* Part : HR69Platform::Parts)
			Paths.Add(FSoftObjectPath(HR69Platform::Path(Part)));
		for (const TCHAR* Part : { TEXT("Interior"), TEXT("Glass") })
			Paths.Add(FSoftObjectPath(FString::Printf(TEXT("/Game/Boats/HR69/SM_HR69_%s.SM_HR69_%s"), Part, Part)));
	}
	return Paths;
}

ASailboatPawn::FBoatModelMeshes ASailboatPawn::ModelMeshesFor(EBoatType Type) const
{
	FBoatModelMeshes M;
	// Boats 10: the script-built hero J/22 (Inputs/j22-hero, imported to /Game/Boats/J22Hero by scripts/import_j22_hero.py)
	// in the J/22's place, with the same sockets. Since round 12 it is the player's boat (the blind test caught the older
	// model's lifelines, grey box outboard and flat surfaces); AI boats and the ghost keep the light model and their
	// liveries. -SailingClassicJ22 compares with the older model; -SailingJ22Hero puts the hero on AI boats too.
	const bool bHero = Type == EBoatType::J22 && !FParse::Param(SailingArgs::Dev(), TEXT("SailingClassicJ22"))
		&& ((!bTrafficBoat && !bGhost) || bGalleryDisplay || FParse::Param(SailingArgs::Dev(), TEXT("SailingJ22Hero")));
	if (bHero)
	{
		auto LoadHero = [](const TCHAR* Part) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Boats/J22Hero/SM_J22H_%s.SM_J22H_%s"), Part, Part)); };
		M.Hull = LoadHero(TEXT("Hull"));
		M.Mast = LoadHero(TEXT("Mast"));
		M.Boom = LoadHero(TEXT("Boom"));
		M.Rudder = LoadHero(TEXT("Rudder"));
		// Boat detail pass: the cabin below decks (optional: older imports have none).
		M.Interior = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, TEXT("/Game/Boats/J22Hero/SM_J22H_Interior.SM_J22H_Interior"), nullptr, LOAD_NoWarn | LOAD_Quiet));
		// and its glass: the smoked portlights and fore hatch over the cabin, and the bilge water (translucent, M_J22HeroGlass).
		M.Glass = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, TEXT("/Game/Boats/J22Hero/SM_J22H_Glass.SM_J22H_Glass"), nullptr, LOAD_NoWarn | LOAD_Quiet));
		// #618: the stowed tiller extension as a part of its own (optional: until the hero is split it is baked into the rudder).
		// (Only when the package exists, as ModelAssetPaths checks: a missing one is a failed load every time a boat is built.)
		if (FPackageName::DoesPackageExist(TEXT("/Game/Boats/J22Hero/SM_J22H_TillerExt")))
		{
			M.TillerExt = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, TEXT("/Game/Boats/J22Hero/SM_J22H_TillerExt.SM_J22H_TillerExt"), nullptr, LOAD_NoWarn | LOAD_Quiet));
		}
		M.bOwnOutboard = true; // on its bracket on the port quarter (build_j22_hero.py)
		M.bTravelerBridge = false; // its traveler track lies on the cockpit sole
		if (M.Hull && M.Mast && M.Boom && M.Rudder) return M;
		M = FBoatModelMeshes();
	}
	if (Type == EBoatType::J22 && J22HullMesh && J22MastMesh && J22BoomMesh && J22RudderMesh)
	{
		M.Hull = J22HullMesh;
		M.Mast = J22MastMesh;
		M.Boom = J22BoomMesh;
		M.Rudder = J22RudderMesh;
		M.bOwnOutboard = J22HullMesh->FindSocket(TEXT("Outboard")) != nullptr; // build_j22.py draws one since round 12
		return M;
	}
	// Catalina 22 rebuild (docs/c22-12): the rebuilt Catalina 22 (Tools/shipkit/catalina22, cut into the game's parts by
	// export_game_c22.py and imported to /Game/Boats/C22Hero by scripts/make-c22-hero.sh) as the player's boat, once it is
	// imported; until then (and on AI boats, the ghost, or with -SailingClassicC22) the fleet model below stands in.
	if (UseC22Hero(Type))
	{
		auto LoadC22 = [](const TCHAR* Part) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Boats/C22Hero/SM_C22Hero_%s.SM_C22Hero_%s"), Part, Part)); };
		M.Hull = LoadC22(TEXT("Hull"));
		M.Mast = LoadC22(TEXT("Mast"));
		M.Boom = LoadC22(TEXT("Boom"));
		M.Rudder = LoadC22(TEXT("Rudder"));
		// The cabin below (slice 7; optional: a build before it has none). Her ports are opaque CabinWindow, so no glass part.
		if (FPackageName::DoesPackageExist(TEXT("/Game/Boats/C22Hero/SM_C22Hero_Glass"))) M.Glass = LoadC22(TEXT("Glass"));
		if (FPackageName::DoesPackageExist(TEXT("/Game/Boats/C22Hero/SM_C22Hero_Interior")))
		{
			M.Interior = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, TEXT("/Game/Boats/C22Hero/SM_C22Hero_Interior.SM_C22Hero_Interior"), nullptr, LOAD_NoWarn | LOAD_Quiet));
		}
		// Her swing keel and the rudder's blade as parts of their own (docs/c22-13), turned by the pawn as the physics swings
		// and kicks them; an import from before them has both in the hull and rudder parts.
		if (FPackageName::DoesPackageExist(TEXT("/Game/Boats/C22Hero/SM_C22Hero_Keel")) && FPackageName::DoesPackageExist(TEXT("/Game/Boats/C22Hero/SM_C22Hero_RudderBlade")))
		{
			M.Keel = LoadC22(TEXT("Keel"));
			M.RudderBlade = LoadC22(TEXT("RudderBlade"));
		}
		if (FPackageName::DoesPackageExist(TEXT("/Game/Boats/C22Hero/SM_C22Hero_Car")))
		{
			M.Car = LoadC22(TEXT("Car"));
		}
		M.bOwnOutboard = true;      // on its bracket on the transom (keel_c22.py)
		M.bTravelerBridge = false;  // her traveller is the build's own, across the cockpit (hardware_c22.py)
		if (M.Hull && M.Mast && M.Boom && M.Rudder) return M;
		M = FBoatModelMeshes();
	}
	// Hobie 16 rebuild (docs/hobie16-11): the rebuilt Hobie 16 (Tools/shipkit/hobie16, cut into the game's parts by
	// export_game_hobie16.py and imported to /Game/Boats/Hobie16Hero by scripts/make-hobie16-hero.sh) on every Hobie 16 once it
	// is imported. Her port rudder is drawn on both stocks, mirrored on the starboard one; its kick-up blade, the tiller
	// crossbar joining the two arms and the traveller car are parts of their own (each optional, as ModelAssetPaths checks).
	if (UseHobie16Hero(Type))
	{
		auto LoadH16 = [](const TCHAR* Part) -> UStaticMesh*
		{
			const FString Path = FString::Printf(TEXT("/Game/Boats/Hobie16Hero/SM_Hobie16Hero_%s"), Part);
			return FPackageName::DoesPackageExist(Path) ? LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s.SM_Hobie16Hero_%s"), *Path, Part)) : nullptr;
		};
		M.Hull = LoadH16(TEXT("Hull"));
		M.Mast = LoadH16(TEXT("Mast"));
		M.Boom = LoadH16(TEXT("Boom"));
		M.Rudder = LoadH16(TEXT("Rudder"));
		M.RudderBlade = LoadH16(TEXT("RudderBlade"));
		M.TillerBar = LoadH16(TEXT("TillerBar"));
		M.Car = LoadH16(TEXT("Car"));
		M.bMirrorTwinRudder = true;   // (her crew's ground as the fleet model's: no cockpit, so the bridge flag reads nothing)
		if (M.Hull && M.Mast && M.Boom && M.Rudder) return M;
		M = FBoatModelMeshes();
	}
	// The foiling moth (docs/moth-13): her parts from Tools/shipkit/moth, imported to /Game/Boats/Moth. Hull, mast, boom and
	// rudder as every boat's; the elevator hangs on the rudder, the flap and wand on the hull, each turned by the tick
	// (docs/moth-physics); her standing rigging is drawn as built. Until they are imported she is drawn from her config.
	if (Type == EBoatType::Moth && !FParse::Param(SailingArgs::Dev(), TEXT("SailingProceduralBoats")))
	{
		auto LoadMoth = [](const TCHAR* Part) -> UStaticMesh*
		{
			const FString Path = FString::Printf(TEXT("/Game/Boats/Moth/SM_Moth_%s"), Part);
			return FPackageName::DoesPackageExist(Path) ? LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("%s.SM_Moth_%s"), *Path, Part)) : nullptr;
		};
		M.Hull = LoadMoth(TEXT("Hull"));
		M.Mast = LoadMoth(TEXT("Mast"));
		M.Boom = LoadMoth(TEXT("Boom"));
		M.Rudder = LoadMoth(TEXT("Rudder"));
		M.Elevator = LoadMoth(TEXT("Elevator"));
		M.Flap = LoadMoth(TEXT("Flap"));
		M.Wand = LoadMoth(TEXT("Wand"));
		M.Rigging = LoadMoth(TEXT("Rigging"));
		M.bTravelerBridge = false; // no cockpit: the sailor sits on the wings (CrewWingZ)
		if (M.Hull && M.Mast && M.Boom && M.Rudder) return M;
		return FBoatModelMeshes();
	}
	// Visual V7: the other seven from Tools/blender/build_fleet.py (scripts/make-boat-models.sh), loaded by class. The
	// prologue's maxi is the PC's hero model (Tools/boats/maxi/build_maxi.py, imported by import_boats.py `maxi`) on every
	// boat: her deck gear is in the hull, the traveller lies on the cockpit floor, the diesel is inboard and her canted twin
	// rudders are one blade, mirrored on the starboard stock.
	static const TCHAR* BoatTags[] = { TEXT("J22"), TEXT("Sunfish"), TEXT("ILCA7"), TEXT("Catalina22"), TEXT("Catalina30"), TEXT("Hobie16"), TEXT("Corsair880"), TEXT("Lagoon42"), TEXT("Maxi"), TEXT("Bluebonnet"), nullptr, nullptr, TEXT("HR69") };   // (the frigate and the moth load their own above)
	static_assert(UE_ARRAY_COUNT(BoatTags) == int32(EBoatType::Count), "indexed by EBoatType");
	if (int32(Type) <= 0 || int32(Type) >= int32(UE_ARRAY_COUNT(BoatTags)) || FParse::Param(SailingArgs::Dev(), TEXT("SailingProceduralBoats"))) return M;
	const TCHAR* Tag = BoatTags[int32(Type)];
	if (!Tag) return M;
	if (Type == EBoatType::Bluebonnet && !FPackageName::DoesPackageExist(TEXT("/Game/Boats/Bluebonnet/SM_Bluebonnet_Hull"))) return M;
	auto Load = [Tag](const TCHAR* Part) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Boats/%s/SM_%s_%s.SM_%s_%s"), Tag, Tag, Part, Tag, Part)); };
	M.Hull = Load(TEXT("Hull"));
	M.Mast = Load(TEXT("Mast"));
	M.Boom = Load(TEXT("Boom"));
	M.Rudder = Load(TEXT("Rudder"));
	if (!M.Hull || !M.Mast || !M.Boom || !M.Rudder) return FBoatModelMeshes();
	// #618: the stowed tiller extension, a part of its own where the class has one (build_fleet.py: the Sunfish).
	M.TillerExt = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, *FString::Printf(TEXT("/Game/Boats/%s/SM_%s_TillerExt.SM_%s_TillerExt"), Tag, Tag, Tag), nullptr, LOAD_NoWarn | LOAD_Quiet));
	if (Type == EBoatType::Bluebonnet && FPackageName::DoesPackageExist(TEXT("/Game/Boats/Bluebonnet/SM_Bluebonnet_Glass")))
		M.Glass = Load(TEXT("Glass"));
	// J-Class 14: a wheel of its own that turns with the rudder (Bluebonnet's: export_game.py), where the class has one. (Only
	// when the package exists, as ModelAssetPaths checks; the hull must carry WheelHub to hang it on.)
	const FString WheelPath = FString::Printf(TEXT("/Game/Boats/%s/SM_%s_Wheel"), Tag, Tag);
	if (FPackageName::DoesPackageExist(WheelPath) && M.Hull->FindSocket(TEXT("WheelHub")))
	{
		M.Wheel = Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, *(WheelPath + FString::Printf(TEXT(".SM_%s_Wheel"), Tag)), nullptr, LOAD_NoWarn | LOAD_Quiet));
	}
	// The Veyrholm 69's twin wheels (no WheelHub: RebuildBoatVisuals places one at each helm), cockpit assemblies, cabin and
	// glazing.
	if (Type == EBoatType::HR69 && !M.Wheel) M.Wheel = Load(TEXT("Wheel"));
	if (Type == EBoatType::HR69)
	{
		M.Cockpit = Load(TEXT("Cockpit"));
		M.Transom = Load(TEXT("Transom"));
		M.Traveler = Load(TEXT("Traveler"));
		M.SheetBlock = Load(TEXT("SheetBlock"));
		M.ReturnBlock = Load(TEXT("ReturnBlock"));
	}
	if (Type == EBoatType::HR69 && !bTrafficBoat && !bGhost)
	{
		M.Interior = Load(TEXT("Interior"));
		M.Glass = Load(TEXT("Glass"));
		M.WiperLink = LoadObject<UStaticMesh>(nullptr, HR69Wipers::Link);
		M.WiperBlade = LoadObject<UStaticMesh>(nullptr, HR69Wipers::Blade);
		for (const TCHAR* Part : HR69Platform::Parts)
		{
			UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *HR69Platform::Path(Part));
			if (!Mesh)
			{
				M.PlatformParts.Reset();
				break;
			}
			M.PlatformParts.Add(Mesh);
		}
	}
	if (Type == EBoatType::Maxi || Type == EBoatType::HR69)
	{
		M.bOwnOutboard = true;
		M.bTravelerBridge = false;
		M.bMirrorTwinRudder = true;
	}
	// Bluebonnet (Tools/shipkit/jclass): no engine; her mainsheet horse is on deck aft of the wheel, not across a cockpit.
	if (Type == EBoatType::Bluebonnet) M.bTravelerBridge = false;
	return M;
}

UStaticMeshComponent* ASailboatPawn::AddModelPart(UStaticMesh* Mesh, USceneComponent* Parent, const FVector& LocationCm)
{
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this);
	Part->SetupAttachment(Parent ? Parent : BoatRoot.Get());
	Part->SetStaticMesh(Mesh);
	// Limit the fleet finish to model parts. Other scenery and clothing
	// share these material parents. The hero J/22 has its own shaders.
	if (Boat.GetConfig().Type != EBoatType::J22 || !Mesh->GetName().StartsWith(TEXT("SM_J22H_"))) Part->SetCustomPrimitiveDataFloat(0, 1.f);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetRelativeLocation(LocationCm);
	// Measuring: -SailingNoBoatDF keeps the boats' parts out of the distance-field lighting (moving meshes re-mark it).
	static SailingArgs::FCachedFlag NoBoatDFArg(TEXT("SailingNoBoatDF"));
	if (NoBoatDFArg.Get()) Part->bAffectDistanceFieldLighting = false;
	Part->RegisterComponent();
	BoatParts.Add(Part);
	return Part;
}

void ASailboatPawn::UpdatePlatform(float DeltaSeconds)
{
	using namespace HR69Platform;
	if (PlatformParts.IsEmpty()) return;
	const double Next = Advance(PlatformPhase, IsTiedUp(), DeltaSeconds);
	if (Next == PlatformPhase) return;

	// The static closed assembly includes both detachable lifelines. Keep the
	// tender and garage out of the render passes until the seal breaks.
	if (Next == 0. || PlatformPhase == 0.)
	{
		ClosedTransom->SetVisibility(Next == 0.);
		for (UStaticMeshComponent* Part : PlatformParts) Part->SetVisibility(Next > 0.);
	}
	PlatformPhase = Next;
	if (Next == 0.) return;

	const double Time = Next * TravelSeconds;
	const FPose Pose(FMath::Min(1., Time / DoorSeconds));
	// Both packs are entirely enclosed during the door stroke. The swim
	// cassette is in the leaf, the upper ladder lives above the garage.
	const bool bOut = Time > DoorSeconds;
	for (int32 I = BoardingSlide; I < Cylinder; ++I)
		PlatformParts[I]->SetVisibility(bOut);
	if (bOut)
	{
		const FLadderPose Upper(false, Time - DoorSeconds), Lower(true, Time - DoorSeconds);
		PlatformParts[BoardingSlide]->SetRelativeTransform(Upper.Slide);
		PlatformParts[SwimSlide]->SetRelativeTransform(Lower.Slide);
		PlatformParts[Handles]->SetRelativeTransform(Lower.Grips);
		for (int32 I = 0; I < 4; ++I)
		{
			PlatformParts[Boarding + I]->SetRelativeTransform(Upper.Stages[I]);
			PlatformParts[Swim + I]->SetRelativeTransform(Lower.Stages[I]);
		}
	}
	PlatformParts[Leaf]->SetRelativeTransform(Pose.Door);
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const FVector Shift(0, Side * 2 * HalfSpacing, 0);
		const int32 Base = Cylinder + Side * (PartCount - Cylinder);
		const FTransform* Sections[] = { &Pose.Barrel, &Pose.Tube, &Pose.Rod };
		for (int32 I = 0; I < UE_ARRAY_COUNT(Sections); ++I)
		{
			FTransform Section = *Sections[I];
			Section.AddToTranslation(Shift);
			PlatformParts[Base + I]->SetRelativeTransform(Section);
		}
	}
}

void ASailboatPawn::BuildModelVisuals(const FBoatModelMeshes& Model)
{
	ModelHull = AddModelPart(Model.Hull, BoatRoot, FVector::ZeroVector);
	// Boat fidelity 1 stills: -SailingBoatAge=<years>[,<care 0..1>] ages this boat's hull slots as E1 ages a berthed one.
	// Hero ageing (docs/hero-ageing): and the rudder's, the boom's and the mast's (AgeDevPart below), whose tiller, blade,
	// varnish and fittings stayed new in the Nov 9 ageing stills. Unset in play: nothing changes.
	FString AgeArg;
	bool bAge = !bTrafficBoat && FParse::Value(SailingArgs::Dev(), TEXT("SailingBoatAge="), AgeArg, false);
	FString AgeStr, CareStr;
	if (bAge && !AgeArg.Split(TEXT(","), &AgeStr, &CareStr)) { AgeStr = AgeArg; CareStr = TEXT("0.5"); }
	// Boat skins (docs/skins): a skin's wear ages her the same way (the stills' switch beats it; the club level and no
	// skin leave Age unset, as before).
	float SkinAge = 0.f, SkinCare = 0.5f;
	if (!bAge && bHasSkin && Skin.AgeCare(SkinAge, SkinCare))
	{
		bAge = true;
		AgeStr = FString::SanitizeFloat(SkinAge);
		CareStr = FString::SanitizeFloat(SkinCare);
	}
	auto AgeDevPart = [&](UStaticMeshComponent* Part)
	{
		if (!bAge || !Part) return;
		for (int32 I = 0; I < Part->GetNumMaterials(); ++I)
		{
			// (An existing dynamic instance, such as the mast's bend material, is returned as it is.)
			if (UMaterialInstanceDynamic* Mid = Part->CreateDynamicMaterialInstance(I))
			{
				Mid->SetScalarParameterValue(TEXT("Age"), FCString::Atof(*AgeStr));
				Mid->SetScalarParameterValue(TEXT("Care"), FCString::Atof(*CareStr));
			}
		}
	};
	// Graphics G3: this boat's livery and wear (sampled in RebuildBoatVisuals) on each hull slot.
	{
		const FBoatLivery& L = Livery;
		// -SailingDeckWet=<0..1> starts the deck that wet (it dries over about five minutes: UpdateBoatWetness).
		float StartWet = 0.f;
		if (!bTrafficBoat && FParse::Value(SailingArgs::Dev(), TEXT("SailingDeckWet="), StartWet)) DeckWetness = FMath::Clamp(StartWet, 0.f, 1.f);
		// Rain deck stills: -SailingPuddle=<0..1> starts the deck's puddles that full.
		float StartPuddle = 0.f;
		if (!bTrafficBoat && FParse::Value(SailingArgs::Dev(), TEXT("SailingPuddle="), StartPuddle)) PuddleLevel = FMath::Clamp(StartPuddle, 0.f, 1.f);
		// Name on the hull (docs/skins): the skin's lettering, drawn once into a texture and laid on the quarters by the
		// hull's material (HullName.h). No name, no renderer or a class without a place for one: nothing is set, and the
		// material's NameColour stays at alpha 0.
		FHullNamePlace NamePlace;
		// -SailingHullName="<name>" letters one for stills, whatever the skin says.
		FString NameText = bHasSkin ? Skin.HullName() : FString();
		const FLinearColor NameInk = (bHasSkin ? Skin : FBoatSkin()).HullNameColour(L.Hull);   // (against the hull she wears: the livery, with the skin applied)
		if (FString NameArg; FParse::Value(SailingArgs::Dev(), TEXT("SailingHullName="), NameArg, false)) NameText = FBoatSkin::CleanHullName(NameArg);
		if (bTrafficBoat || bGhost) NameText.Reset();
		// (the texture is kept while the name is the same: drawing it stalls for a read-back, and the Customize screen
		// rebuilds her on every change of the draft)
		if (NameText.IsEmpty()) { HullNameTexture = nullptr; HullNameDrawn.Reset(); }
		else if (!HullNameTexture || HullNameDrawn != NameText)
		{
			HullNameTexture = SailingHullName::Draw(this, NameText, HullNamePx);
			HullNameDrawn = HullNameTexture ? NameText : FString();
		}
		if (HullNameTexture && !SailingHullName::Place(int32(Boat.GetConfig().Type), float(HullNamePx.X / HullNamePx.Y), NamePlace)) HullNameTexture = nullptr;
		if (HullNameTexture)
		{
			SAIL_LOG(Log, TEXT("Hull name \"%s\": %.0f x %.0f px at aft %.1f, low %.1f, %.1f x %.1f cm on %s"), *NameText, HullNamePx.X, HullNamePx.Y,
				NamePlace.XAftCm, NamePlace.ZLowCm, NamePlace.LengthCm, NamePlace.HeightCm, *GetNameSafe(ModelHull->GetStaticMesh()));
		}
		const TArray<FName> Slots = ModelHull->GetMaterialSlotNames();
		const FleetDeck::FProjection Deck(*Model.Hull);
		for (int32 I = 0; I < Slots.Num(); ++I)
		{
			UMaterialInstanceDynamic* Mid = ModelHull->CreateDynamicMaterialInstance(I);
			if (!Mid) continue;
			Deck.Apply(Mid);
			if (Slots[I] == TEXT("J22H_Hull")) J22HullMaterial = Mid;
			if (HullNameTexture)
			{
				Mid->SetTextureParameterValue(TEXT("NameTex"), HullNameTexture);
				Mid->SetVectorParameterValue(TEXT("NameRect"), NamePlace.AsParam());
				Mid->SetVectorParameterValue(TEXT("NameSpan"), NamePlace.AsSpan());
				Mid->SetVectorParameterValue(TEXT("NameColour"), FLinearColor(NameInk.R, NameInk.G, NameInk.B, 1.f));
			}
			Mid->SetVectorParameterValue(TEXT("Wear"), FLinearColor(L.Wear.X, L.Wear.Y, L.Wear.Z, L.Wear.W));
			Mid->SetScalarParameterValue(TEXT("SteelHull"), Boat.GetConfig().Type == EBoatType::Bluebonnet ? 1.f : 0.f);
			// #405: the wear noise sized to the boat (M_BoatSurface's WearScale): the dinghies' 4 m decks take a finer grime.
			Mid->SetScalarParameterValue(TEXT("WearScale"), (Boat.GetConfig().Type == EBoatType::Sunfish || Boat.GetConfig().Type == EBoatType::ILCA7) ? 0.7f : 1.f);
			if (bAge)
			{
				Mid->SetScalarParameterValue(TEXT("Age"), FCString::Atof(*AgeStr));
				Mid->SetScalarParameterValue(TEXT("Care"), FCString::Atof(*CareStr));
			}
			auto LiveryFor = [&L](const FString& Name) -> const FLinearColor*
			{
				return Name == TEXT("Topsides") ? &L.Hull : Name == TEXT("Deck") ? &L.Deck : Name == TEXT("NonSkid") ? &L.NonSkid
					: Name == TEXT("Antifouling") ? &L.Bottom : Name == TEXT("Bootstripe") ? &L.Boot : Name == TEXT("CoveStripe") ? &L.Cove
					: (Name == TEXT("Teak") || Name == TEXT("LaidTeak")) ? (L.bTeak ? &L.Teak : &L.Deck) : nullptr;   // Graphics G6: the toe rails; J-Class 15: her laid deck
			};
			// pc/boat-slots: a pack (BoatPacks.h) takes each of its entries' livery colours.
			const TConstArrayView<const TCHAR*> Packed = SailingBoatPacks::Entries(Slots[I]);
			for (int32 K = 0; K < Packed.Num(); ++K)
			{
				if (const FLinearColor* Col = LiveryFor(Packed[K])) Mid->SetVectorParameterValue(SailingBoatPacks::ColourParam(K), *Col);
			}
			if (const FLinearColor* Col = Packed.Num() ? nullptr : LiveryFor(Slots[I].ToString())) Mid->SetVectorParameterValue(TEXT("Color"), *Col);
			// Boat skins (docs/skins): the hero J/22's hull, deck and teak are baked textures, so no slot takes a livery
			// colour; M_J22HeroSurface paints its zones from these instead (alpha 1: paint it; unset, the bake as it is).
			// Only what the skin itself names is painted, so a skin of wear or sails leaves the bake alone. Materials
			// without the parameters ignore them.
			if (bHasSkin)
			{
				const FBoatSkin::FPaint& Paint = Skin.Paint;
				auto SetPaint = [Mid](const TCHAR* Param, const TOptional<FLinearColor>& Colour, bool bOn)
				{
					const FLinearColor C = Colour.Get(FLinearColor::White);
					Mid->SetVectorParameterValue(Param, FLinearColor(C.R, C.G, C.B, bOn && Colour.IsSet() ? 1.f : 0.f));
				};
				SetPaint(TEXT("PaintHull"), Paint.Hull, true);
				SetPaint(TEXT("PaintBottom"), Paint.Bottom, true);
				SetPaint(TEXT("PaintBoot"), Paint.Boot, Paint.bBoot.Get(true));
				SetPaint(TEXT("PaintDeck"), Paint.Deck, true);
				SetPaint(TEXT("PaintNonSkid"), Paint.NonSkid, true);
				// (no trim: the rails take the deck's colour, as the livery has it)
				const bool bNoTrim = Paint.bTrim.IsSet() && !Paint.bTrim.GetValue();
				SetPaint(TEXT("PaintTrim"), bNoTrim ? TOptional<FLinearColor>(L.Deck) : Paint.Trim, true);
			}
		}
	}
	if (Model.Transom)
	{
		ClosedTransom = AddModelPart(Model.Transom, BoatRoot, FVector::ZeroVector);
		// Reuse the hull's actual gelcoat, stripe and teak colours, including wear.
		auto MatchFinish = [this](UStaticMeshComponent* Part)
		{
			for (const FName Slot : Part->GetMaterialSlotNames())
			{
				const int32 Index = ModelHull->GetMaterialIndex(Slot);
				if (Index != INDEX_NONE) Part->SetMaterialByName(Slot, ModelHull->GetMaterial(Index));
			}
		};
		MatchFinish(ClosedTransom);
		if (Model.PlatformParts.Num() == HR69Platform::PartCount)
		{
			auto Add = [&](int32 Index)
			{
				UStaticMeshComponent* Part = AddModelPart(Model.PlatformParts[Index], BoatRoot, FVector::ZeroVector);
				MatchFinish(Part);
				Part->SetVisibility(false);
				PlatformParts.Add(Part);
			};
			for (int32 I = 0; I < HR69Platform::PartCount; ++I) Add(I);
			for (int32 I = HR69Platform::Cylinder; I < HR69Platform::PartCount; ++I) Add(I);
		}
	}
	if (Model.Cockpit)
	{
		UStaticMeshComponent* Console = AddModelPart(Model.Cockpit, BoatRoot, FVector::ZeroVector);
		// A single instrument material drives both helms and the companionway repeaters.
		const int32 Index = Console->GetMaterialIndex(TEXT("HR69Helm"));
		if (Index != INDEX_NONE && !bTrafficBoat && !bGhost)
			HelmInstruments = Console->CreateDynamicMaterialInstance(Index);
	}
	if (Model.Wheel && Boat.GetConfig().Type == EBoatType::HR69 && !Model.Hull->FindSocket(TEXT("WheelHub")))
	{
		for (float Centre : { -88.f, 88.f })
			HelmWheels.Add(AddModelPart(Model.Wheel, BoatRoot, FVector(-564, Centre, 246)));
	}
	// Boat detail pass: the cabin interior, same pivot as the hull; only on the player's boat (it shows through the
	// companionway and portlights, never from an AI boat's distance).
	if (Model.Interior && !bTrafficBoat && !bGhost)
	{
		AddModelPart(Model.Interior, BoatRoot, FVector::ZeroVector);
		if (Boat.GetConfig().Type == EBoatType::HR69)
		{
			// Pools of warm light under the headlining. Local falloff keeps the topsides dark.
			auto AddCabinLamp = [this](FVector At, bool bHead)
			{
				UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this);
				Lamp->SetupAttachment(BoatRoot);
				Lamp->SetRelativeLocation(At);
				Lamp->SetCastShadows(false);
				// Shorter throw and neutral white for the four small washrooms.
				Lamp->SetLightColor(bHead ? FLinearColor(1.f, .935f, .86f) : FLinearColor(1.f, .845f, .704f));
				Lamp->SetIntensityUnits(ELightUnits::Candelas);
				Lamp->SetIntensity(bHead ? 1.85f : 2.75f);
				Lamp->SetAttenuationRadius(bHead ? 137.f : 260.f);
				Lamp->RegisterComponent();
				BoatParts.Add(Lamp);
			};
			for (const FVector& At : { FVector(-705, 0, 157), FVector(-456, -124, 141), FVector(-298, 151, 152),
				FVector(-83, -93, 170), FVector(-58, 115, 174), FVector(195, 0, 158), FVector(487, 0, 157) })
				AddCabinLamp(At, false);
			for (const FVector& At : { FVector(-548, 149, 145), FVector(-338, -173, 145), FVector(354, -107, 162), FVector(354, 101, 162) })
				AddCabinLamp(At, true);
		}
	}
	// Bluebonnet's below-deck mesh streams separately. Keep glazing on the hull even
	// when the cabin is absent. The Club's glass also contains player-only bilge water.
	if (Model.Glass && (Boat.GetConfig().Type != EBoatType::J22 || (!bTrafficBoat && !bGhost)))
	{
		UStaticMeshComponent* GlassPart = AddModelPart(Model.Glass, BoatRoot, FVector::ZeroVector);
		GlassPart->SetCastShadow(false);
		AgeDevPart(GlassPart);
		// The Veyrholm 69's windscreen wipers (player's boat: the parts load only there).
		if (Model.WiperLink && Model.WiperBlade)
		{
			using namespace HR69Wipers;
			for (int32 I = 0; I < 6; ++I)
			{
				auto* Part = AddModelPart(I % 3 == 2 ? Model.WiperBlade : Model.WiperLink, BoatRoot, FVector::ZeroVector);
				Part->SetRelativeTransform(Wipers.Pose(I));
				WiperParts.Add(Part);
			}
			Windscreen = GlassPart->CreateDynamicMaterialInstance(0);
			if (Windscreen)
			{
				Windscreen->SetVectorParameterValue(TEXT("WipeArc"), FLinearColor(PivotY, PivotZ, Arm));
				Windscreen->SetVectorParameterValue(TEXT("WipeSpan"), FLinearColor(Reach, BladeHalf, 0));
			}
			if (FParse::Param(SailingArgs::Dev(), TEXT("SailingWiperDemo"))) WiperDemoTime = 0.;
		}
	}
	// (The moth's step is MastBase: docs/moth-13.)
	const FName StepSocket = Model.Hull->FindSocket(TEXT("MastStep")) || !Model.Hull->FindSocket(TEXT("MastBase")) ? FName(TEXT("MastStep")) : FName(TEXT("MastBase"));
	ModelMast = AddModelPart(Model.Mast, BoatRoot, ModelHull->GetSocketTransform(StepSocket, RTS_Component).GetLocation());
	MastBendHeightCm = FMath::Max(Model.Mast->GetBounds().GetBox().Max.Z, 100.f);
	// The Veyrholm 69's mast uses separate bending finishes on its terminals and isolators: keep those in step with the
	// painted extrusion and rig sockets (other boats bend only the spar's own slot).
	const int32 SparSlot = FMath::Max(0, ModelMast->GetMaterialIndex(TEXT("Aluminium")));
	for (int32 Slot = 0; Slot < ModelMast->GetNumMaterials(); ++Slot)
	{
		if (Slot != SparSlot && Boat.GetConfig().Type != EBoatType::HR69) continue;
		if (UMaterialInstanceDynamic* Mid = ModelMast->CreateDynamicMaterialInstance(Slot))
		{
			Mid->SetScalarParameterValue(TEXT("BendHeightCm"), MastBendHeightCm);
			MastMaterials.Add(Mid);
		}
	}
	// The boom hangs on the gooseneck pivot (placed from the physics rig); the rudder turns on its stock.
	ModelBoom = AddModelPart(Model.Boom, BoomPivot, FVector::ZeroVector);
	// pc/j22-detail: painted spars where the livery has them (the player's J/22: white, as on Bean's club boats).
	PaintSpars(ModelMast, Livery);
	PaintSpars(ModelBoom, Livery);
	// (Bluebonnet's spinnaker pole lies stowed on her deck, in the hull's mesh: the same buff paint.)
	if (Boat.GetConfig().Type == EBoatType::Bluebonnet) PaintSpars(ModelHull, Livery);
	// Every rudder (the cats have two: RudderPivot, RudderPivot_1) turns on its own stock; the mesh is the same.
	TArray<UStaticMeshComponent*> RudderParts;
	for (int32 K = 0; ; ++K)
	{
		const FName Name = K == 0 ? FName(TEXT("RudderPivot")) : FName(*FString::Printf(TEXT("RudderPivot_%d"), K));
		if (!Model.Hull->FindSocket(Name)) break;
		USceneComponent* Pivot = NewObject<USceneComponent>(this);
		Pivot->SetupAttachment(BoatRoot);
		const FVector Stock = ModelHull->GetSocketTransform(Name, RTS_Component).GetLocation();
		Pivot->SetRelativeLocation(Stock);
		Pivot->RegisterComponent();
		BoatParts.Add(Pivot);
		RudderPivots.Add(Pivot);
		// J-Class 14: a raked stock (Bluebonnet's, 39 deg aft) has a second socket up its axis, RudderAxis(_n); the blade turns
		// about the line through the two (the tick's FQuat). Without one it turns about the vertical, as before.
		const FName AxisName = K == 0 ? FName(TEXT("RudderAxis")) : FName(*FString::Printf(TEXT("RudderAxis_%d"), K));
		FVector Axis = FVector::UpVector;
		if (Model.Hull->FindSocket(AxisName))
		{
			const FVector Up = (ModelHull->GetSocketTransform(AxisName, RTS_Component).GetLocation() - Stock).GetSafeNormal();
			if (Up.Z > 0.1) Axis = Up;
		}
		RudderAxes.Add(Axis);
		UStaticMeshComponent* Blade = AddModelPart(Model.Rudder, Pivot, FVector::ZeroVector); // built about its own stock
		if (K > 0 && Model.bMirrorTwinRudder) Blade->SetRelativeScale3D(FVector(1.f, -1.f, 1.f)); // canted outboard each side
		if (K == 0) ModelRudder = Blade;
		RudderParts.Add(Blade);
		AgeDevPart(Blade);
		// #618: the stowed tiller extension, built about the same stock, turns with the (first) blade.
		if (K == 0 && Model.TillerExt)
		{
			ModelTillerExt = AddModelPart(Model.TillerExt, Pivot, FVector::ZeroVector);
			AgeDevPart(ModelTillerExt);
		}
	}
	// Catalina 22 rebuild (docs/c22-13): the swing keel on its pin, the blade on its bolt in the rudder's head (so it steers with
	// it); the tick turns them (KeelSwingTurn, BladeKickTurn). Each part is built about its own pivot.
	if (Model.Keel && Model.Hull->FindSocket(TEXT("KeelPin")))
	{
		KeelPivot = NewObject<USceneComponent>(this);
		KeelPivot->SetupAttachment(BoatRoot);
		const FVector Pin = ModelHull->GetSocketTransform(TEXT("KeelPin"), RTS_Component).GetLocation();
		KeelPivot->SetRelativeLocation(Pin);
		KeelPivot->RegisterComponent();
		BoatParts.Add(KeelPivot);
		KeelPinM = FVector2D(Pin.X, Pin.Z) / CmPerMeter;
		AgeDevPart(AddModelPart(Model.Keel, KeelPivot, FVector::ZeroVector));
	}
	// (Hobie 16 rebuild, docs/hobie16-11: a blade in each rudder's head, the starboard one mirrored with its head.)
	if (Model.RudderBlade && Model.Rudder->FindSocket(TEXT("RudderBolt")))
	{
		for (UStaticMeshComponent* Head : RudderParts)
		{
			USceneComponent* BladePivot = NewObject<USceneComponent>(this);
			BladePivot->SetupAttachment(Head);
			BladePivot->SetRelativeLocation(Head->GetSocketTransform(TEXT("RudderBolt"), RTS_Component).GetLocation());
			BladePivot->RegisterComponent();
			BoatParts.Add(BladePivot);
			BladePivots.Add(BladePivot);
			AgeDevPart(AddModelPart(Model.RudderBlade, BladePivot, FVector::ZeroVector));
		}
	}
	// The foiling moth (docs/moth-13): each moving part on a pivot at its socket, built about it (turned by the tick); the
	// elevator on the rudder's socket so it steers with it. Her shrouds, forestay and lines are drawn as built.
	auto AddPivot = [this](USceneComponent* Parent, const FVector& At) -> USceneComponent*
	{
		USceneComponent* Pivot = NewObject<USceneComponent>(this);
		Pivot->SetupAttachment(Parent);
		Pivot->SetRelativeLocation(At);
		Pivot->RegisterComponent();
		BoatParts.Add(Pivot);
		return Pivot;
	};
	if (Model.Elevator && ModelRudder && Model.Rudder->FindSocket(TEXT("ElevatorPivot")))
	{
		ElevatorPivot = AddPivot(ModelRudder, ModelRudder->GetSocketTransform(TEXT("ElevatorPivot"), RTS_Component).GetLocation());
		AgeDevPart(AddModelPart(Model.Elevator, ElevatorPivot, FVector::ZeroVector));
	}
	if (Model.Flap && Model.Hull->FindSocket(TEXT("FlapHinge")))
	{
		FlapPivot = AddPivot(BoatRoot, ModelHull->GetSocketTransform(TEXT("FlapHinge"), RTS_Component).GetLocation());
		AgeDevPart(AddModelPart(Model.Flap, FlapPivot, FVector::ZeroVector));
	}
	if (Model.Wand && Model.Hull->FindSocket(TEXT("WandPivot")))
	{
		WandPivot = AddPivot(BoatRoot, ModelHull->GetSocketTransform(TEXT("WandPivot"), RTS_Component).GetLocation());
		AgeDevPart(AddModelPart(Model.Wand, WandPivot, FVector::ZeroVector));
	}
	// Her shrouds and forestay as built (the live rig below leaves her standing rigging to it). Her Lines part (mainsheet,
	// vang, cunningham, the wand's shock cord as built at rest) stays out: the boom swings, so the live sheet from her boat's
	// sockets draws it.
	if (Model.Rigging) AddModelPart(Model.Rigging, BoatRoot, FVector::ZeroVector);
	// Hobie 16 rebuild: the tiller crossbar across the two arms' ends (TillerBarPose in the tick keeps it on them), built about
	// its middle at rest (the hull's TillerBarMid); the arm's end is the rudder part's TillerBarJoint.
	if (Model.TillerBar && RudderParts.Num() >= 2 && Model.Hull->FindSocket(TEXT("TillerBarMid")) && Model.Rudder->FindSocket(TEXT("TillerBarJoint")))
	{
		TillerArmCm = ModelRudder->GetSocketTransform(TEXT("TillerBarJoint"), RTS_Component).GetLocation();
		TillerBarRestCm = ModelHull->GetSocketTransform(TEXT("TillerBarMid"), RTS_Component).GetLocation();
		ModelTillerBar = AddModelPart(Model.TillerBar, BoatRoot, TillerBarRestCm);
		AgeDevPart(ModelTillerBar);
	}
	// J-Class 14: the wheel on its shaft (WheelHub, the part's origin), turned in the tick about the line to WheelAxis
	// (WheelTurnFor); its WheelRim socket, at the rim's top with the king spoke upright, gives the radius the helm's hands take.
	if (Model.Wheel && Model.Hull->FindSocket(TEXT("WheelHub")))
	{
		WheelPivot = NewObject<USceneComponent>(this);
		WheelPivot->SetupAttachment(BoatRoot);
		const FVector Hub = ModelHull->GetSocketTransform(TEXT("WheelHub"), RTS_Component).GetLocation();
		WheelPivot->SetRelativeLocation(Hub);
		WheelPivot->RegisterComponent();
		BoatParts.Add(WheelPivot);
		WheelAxis = FVector::ForwardVector;
		if (Model.Hull->FindSocket(TEXT("WheelAxis")))
		{
			const FVector Along = (ModelHull->GetSocketTransform(TEXT("WheelAxis"), RTS_Component).GetLocation() - Hub).GetSafeNormal();
			if (!Along.IsNearlyZero()) WheelAxis = Along;
		}
		ModelWheel = AddModelPart(Model.Wheel, WheelPivot, FVector::ZeroVector); // built about its hub
		WheelRimRadiusCm = Model.Wheel->FindSocket(TEXT("WheelRim")) ? float(ModelWheel->GetSocketTransform(TEXT("WheelRim"), RTS_Component).GetLocation().Size()) : 0.f;
		AgeDevPart(ModelWheel);
	}
	AgeDevPart(ModelMast);
	AgeDevPart(ModelBoom);
	// Graphics G6: the berthed dress for the player's keelboat tied up in her slip (the marina's neighbours wear the same).
	StowedDress = nullptr;
	bStowedShown = false;
	const EBoatType Type = Boat.GetConfig().Type;
	if (!bTrafficBoat && !bGhost && (Type == EBoatType::J22 || Type == EBoatType::Catalina22 || Type == EBoatType::Catalina30))
	{
		const TCHAR* Tag = Type == EBoatType::J22 ? TEXT("J22") : (Type == EBoatType::Catalina22 ? TEXT("Catalina22") : TEXT("Catalina30"));
		if (UStaticMesh* Dress = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Boats/%s/SM_%s_Berthed.SM_%s_Berthed"), Tag, Tag, Tag)))
		{
			StowedDress = AddModelPart(Dress, BoatRoot, FVector::ZeroVector);
			StowedDress->SetVisibility(false);
		}
	}
	// The traveler car slides along the bar with the trim. The Veyrholm 69's car and mainsheet blocks are modelled parts.
	if (Model.Traveler && Model.SheetBlock && Model.ReturnBlock && Model.Hull->FindSocket(TEXT("Traveler_C")))
	{
		TravelerCar = AddModelPart(Model.Traveler, BoatRoot, ModelHull->GetSocketTransform(TEXT("Traveler_C"), RTS_Component).GetLocation());
		UpperSheetBlock = AddModelPart(Model.SheetBlock, BoatRoot, FVector::ZeroVector);
		LowerSheetBlock = AddModelPart(Model.ReturnBlock, BoatRoot, FVector::ZeroVector);
	}
	else if (Model.Hull->FindSocket(TEXT("Traveler_C")) && !Model.Hull->FindSocket(TEXT("CounterSheetFwd")))
	{
		// Sunfish deck gear (docs/part-detail-loop/sunfish.md): the Sunfish has no car, the mainsheet's snap hook rides the
		// bridle: the kit's SnapHook once imported (turned over: its eye up to the sheet, the wire in its bite).
		UStaticMesh* Hook = Boat.GetConfig().Type == EBoatType::Sunfish ? CourseMarks::Load(TEXT("SnapHook")) : nullptr;
		// Hobie 16 rebuild (docs/hobie16-11): the model's own car with its ratchet block, built about Traveler_C on the track.
		if (Model.Car)
		{
			TravelerCar = AddModelPart(Model.Car, BoatRoot, ModelHull->GetSocketTransform(TEXT("Traveler_C"), RTS_Component).GetLocation());
			AgeDevPart(TravelerCar);
			bModelCar = true;
		}
		else if (Hook)
		{
			TravelerCar = AddModelPart(Hook, BoatRoot, ModelHull->GetSocketTransform(TEXT("Traveler_C"), RTS_Component).GetLocation());
			TravelerCar->SetRelativeRotation(FRotator(0.f, 0.f, 180.f));
			bTravelerHook = true;
		}
		else
		{
			TravelerCar = AddBoatPart(CubeMesh, ModelHull->GetSocketTransform(TEXT("Traveler_C"), RTS_Component).GetLocation(), FVector(8.f, 7.f, 3.f), FLinearColor(0.02f, 0.02f, 0.02f));
			if (CarMaterial) TravelerCar->SetMaterial(0, CarMaterial);
		}
	}
}

FVector ASailboatPawn::RigPoint(const UStaticMeshComponent* Part, FName Socket) const
{
	FVector P = BoatRoot->GetComponentTransform().InverseTransformPosition(Part->GetSocketLocation(Socket));
	if (Part == ModelMast)
	{
		// The mast bends in its material (M_BoatMast): the same half-sine forward and a little aft at the head.
		const float T = FMath::Clamp(Part->GetSocketTransform(Socket, RTS_Component).GetLocation().Z / MastBendHeightCm, 0.f, 1.f);
		P.X += MastBendCm * (FMath::Sin(PI * T) - 0.35f * T * T);
	}
	return P;
}

void ASailboatPawn::UpdateModelRig(float DeltaSeconds)
{
	// Boat skins: no boat's rope colours until this one's rope sections are built below (never left pointing at a boat).
	GSkinRopeColumns = nullptr;
	// AI boats and the ghost come here at their paced rate (UpdateRigVisuals, docs/traffic-rig-rate/), DeltaSeconds the time
	// since their last build; between builds the lines stay drawn where they were, in the boat's frame (the mesh keeps its
	// vertex count). The player's boat is rebuilt every frame.
	const FBoatState& S = Boat.GetState();
	const FBoatTelemetry& T = Boat.GetTelemetry();
	const float Aws = float(T.ApparentWindSpeed / 0.514444); // knots
	if (HelmInstruments)
	{
		const int32 Heading = FMath::RoundToInt(FRotator::ClampAxis(FMath::RadiansToDegrees(T.Heading))) % 360;
		const float Speed = FMath::RoundToFloat(T.BoatSpeed * 10.0 / Sailing::kKnot) * .1f;
		const float Angle = FMath::RoundToFloat(FMath::RadiansToDegrees(T.ApparentWindAngle));
		HelmInstruments->SetVectorParameterValue(TEXT("Telemetry"),
			FLinearColor(Heading, Speed, FMath::RoundToFloat(Aws * 10.f) * .1f, Angle));
	}
	const float Breeze = FMath::Clamp((Aws - 8.f) / 12.f, 0.f, 1.f);

	// Mast bend: the backstay pulls the middle forward; the breeze adds to it (cm at mid-height).
	MastBendCm = FMath::FInterpTo(MastBendCm, 2.f + 7.f * float(Controls.Backstay) + 4.f * Breeze * Breeze, DeltaSeconds, 2.f);
	// J-Class 14: Bluebonnet's mast stands straight (her runners hold it): her standing rigging and fittings are in the mast's
	// mesh as built (Tools/shipkit/jclass/export_game.py) and would not bend with M_BoatMast.
	if (Boat.GetConfig().Type == EBoatType::Bluebonnet) MastBendCm = 0.f;
	for (UMaterialInstanceDynamic* Mid : MastMaterials)
		Mid->SetScalarParameterValue(TEXT("BendCm"), MastBendCm);

	// Sockets a class may not have (an unstayed ILCA has no shrouds, the Sunfish no jib): their lines are left out.
	auto Has = [](const UStaticMeshComponent* Part, const TCHAR* Socket) { return Part && Part->DoesSocketExist(Socket); };
	// Traveler car: centered at 0, toward the boom's side when eased down (1 = all the way to leeward).
	FVector Car = RigPoint(ModelBoom, TEXT("Boom_Mainsheet")) - FVector(0.f, 0.f, 60.f);
	if (TravelerCar && Has(ModelHull, TEXT("Traveler_S")))
	{
		const FVector TravC = RigPoint(ModelHull, TEXT("Traveler_C")), TravS = RigPoint(ModelHull, TEXT("Traveler_S"));
		const float BoomSide = S.BoomAngle >= 0.0 ? 1.f : -1.f;
		// By the angle the physics gives the boom (TravelerRangeDeg about the gooseneck), not by the track's length: the
		// J/22's track spans the cockpit seat to seat, 3 m aft of the gooseneck, and full travel along it would have led
		// the sheet well outboard of the boom.
		const double Arm = FMath::Abs(TravC.X - BoomPivot->GetRelativeLocation().X);
		const double Out = Arm * FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Controls.Traveler, -1.0, 1.0) * Boat.GetConfig().TravelerRangeDeg));
		const FVector Along = TravS - TravC;
		const double Half = Along.Size();
		Car = TravC + Along.GetSafeNormal() * FMath::Clamp(Out, -Half, Half) * BoomSide;
		// (the snap hook's bite, 5.35 cm from its eye, sits on the wire)
		// (the model's own car sits on the track as built)
		TravelerCar->SetRelativeLocation(Car + FVector(0.f, 0.f, (bModelCar || LowerSheetBlock) ? 0.f : (bTravelerHook ? TravelerHookBiteCm : 1.5f)));
	}

	// Which side is to leeward: the side the boom (the sails) are on; the windward rig takes the load.
	const bool bLeeStbd = S.BoomAngle >= 0.0;
	const float Loaded = FMath::Clamp((Aws - 3.f) / 5.f, 0.f, 1.f); // below about 3 kn nothing is loaded

	TArray<FRigLine> Wires, Ropes;
	// Rope lay (docs/rope-lay): the player's boat's ropes lie over the boat, run on through their blocks and wrap the winch;
	// AI boats and the ghost keep the free curve and the old drape. -SailingClassicRopes compares.
	static SailingArgs::FCachedFlag ClassicRopesArg(TEXT("SailingClassicRopes"));
	const bool bFineRopes = !bTrafficBoat && !bGhost && !ClassicRopesArg.Get() && !bClassicRopesForTests;
	// Rope physics (docs/rope-sim/, RopeLoose.h): the player's boat's slack ropes are loose ropes, on Medium and up;
	// -SailingNoRopeSim keeps the lay alone.
	static SailingArgs::FCachedFlag NoRopeSimArg(TEXT("SailingNoRopeSim"));
	const bool bRopePhysics = bFineRopes && !NoRopeSimArg.Get() && USailingSettings::Get()->Quality != ESailingQuality::Low;
	auto Label = [](TArray<FRigLine>& Lines, const TCHAR* Name) { for (FRigLine& L : Lines) if (!*L.Name) L.Name = Name; };
	// Standing rigging: forestay, uppers via the spreaders, lowers, backstay (each where the class has it).
	const float WireR = 0.25f * FMath::Clamp(float(Boat.GetConfig().MastheadZ / 8.0), 0.8f, 2.4f);
	// Running rigging's radii (cm): the small boats' (the J/22's 9 mm sheets); J-Class 14: Bluebonnet's are her build's
	// (Tools/shipkit/jclass/running_bluebonnet.json "ropes": manila genoa sheet 28 mm, mainsheet and guy 26, spinnaker sheet
	// 24). Her mainsheet's four parts keep their spacing in diameters.
	const bool bJClass = Boat.GetConfig().Type == EBoatType::Bluebonnet;
	// (the Veyrholm 69's jib sheets: 18 mm double braid from clew to drum)
	const float JibSheetR = bJClass ? 1.4f : Boat.GetConfig().Type == EBoatType::HR69 ? 0.9f : 0.45f, MainPartR = bJClass ? 1.3f : 0.35f, MainTailR = bJClass ? 1.3f : 0.4f;
	const float SpinGuyR = bJClass ? 1.3f : 0.4f, SpinSheetR = bJClass ? 1.2f : 0.4f;
	// (The moth's standing rigging is her SM_Moth_Rigging part, drawn as built: docs/moth-13.)
	const bool bBuiltRigging = Boat.GetConfig().Type == EBoatType::Moth;
	if (!bBuiltRigging && Has(ModelMast, TEXT("Hounds")))
	{
		const FVector Hounds = RigPoint(ModelMast, TEXT("Hounds"));
		if (Has(ModelHull, TEXT("ForestayTack"))) Wires.Add({ RigPoint(ModelHull, TEXT("ForestayTack")), Hounds, WireR, 0.f });
		Label(Wires, TEXT("forestay"));
		for (const TCHAR* Tag : { TEXT("S"), TEXT("P") })
		{
			const bool bStbd = Tag[0] == TEXT('S');
			const bool bLee = bStbd == bLeeStbd;
			if (!Has(ModelHull, *FString::Printf(TEXT("ChainplateUpper_%s"), Tag))) continue;
			// The leeward shrouds go slack in a breeze (the windward ones carry the rig).
			const float Slack = bLee ? 0.0002f + 0.0007f * Breeze * FMath::Clamp(float(FMath::Abs(T.Heel)) / 0.1f, 0.f, 1.f) : 0.f;
			// On the Veyrholm 69 the threaded studs and swages are solid geometry: run the standing rigging from their tips,
			// clear of the open barrels.
			const bool bSwages = Has(ModelHull, TEXT("SwageUpper_S"));
			const auto Foot = [&](const TCHAR* Stay)
			{
				const FString Name = FString::Printf(TEXT("%s%s_%s"), bSwages ? TEXT("Swage") : TEXT("Chainplate"), Stay, Tag);
				return RigPoint(ModelHull, *Name);
			};
			const FVector Upper = Foot(TEXT("Upper"));
			const FString TipName = FString::Printf(TEXT("SpreaderTip_%s"), Tag);
			if (Has(ModelMast, *TipName))
			{
				const FVector Tip = RigPoint(ModelMast, *TipName);
				Wires.Add({ Upper, Tip, WireR, Slack });
				FVector LastTip = Tip;
				// The 69 has three swept spreader pairs, with diagonals to each next root.
				if (Boat.GetConfig().Type == EBoatType::HR69)
				{
					for (int32 Level = 2; Level <= 3; ++Level)
					{
						const FVector Next = RigPoint(ModelMast, *FString::Printf(TEXT("Spreader%d_%s"), Level, Tag));
						Wires.Add({ LastTip, Next, WireR, Slack });
						Wires.Add({ LastTip, RigPoint(ModelMast, *FString::Printf(TEXT("Tang%d"), Level)), WireR, Slack });
						LastTip = Next;
					}
				}
				Wires.Add({ LastTip, Hounds, WireR, Slack });
				Label(Wires, TEXT("upper shroud"));
				Wires.Add({ Foot(TEXT("Lower")), RigPoint(ModelMast, TEXT("LowerTang")), WireR, Slack });
				Label(Wires, TEXT("lower shroud"));
			}
			else
			{
				Wires.Add({ Upper, Hounds, WireR, Slack });
				Label(Wires, TEXT("shroud"));
			}
		}
		if (Boat.GetConfig().Type == EBoatType::HR69)
		{
			for (const TCHAR* Plate : { TEXT("Backstay_P"), TEXT("Backstay_S") })
				Wires.Add({ RigPoint(ModelHull, Plate), RigPoint(ModelMast, TEXT("MastheadAft")), WireR, 0.f });
			Label(Wires, TEXT("backstay"));
		}
		if (Has(ModelHull, TEXT("BackstayPlate")))
		{
			Wires.Add({ RigPoint(ModelHull, TEXT("BackstayPlate")), RigPoint(ModelMast, TEXT("MastheadAft")), WireR * 0.8f, 0.0008f * (1.f - float(Controls.Backstay)) * (1.f - Loaded) });
			Label(Wires, TEXT("backstay"));
		}
		// The clipping audit (the Hobie's crew out on the trapeze hung from nothing): the trapeze wire from the hounds to the
		// harness of each crew member out beyond the rail, taut. In on the boat it hangs on its shock cord, which the
		// mast model draws (build_fleet.py), so this one shrinks to a stub at the hounds (always drawn: the rig mesh keeps
		// its vertex count).
		if (Boat.GetConfig().bTrapeze && ModelHull && ModelHull->GetStaticMesh())
		{
			const double RailCm = 0.85 * ModelHull->GetStaticMesh()->GetBounds().BoxExtent.Y;
			const FTransform& Root = BoatRoot->GetComponentTransform();
			for (int32 I = 0; I + 1 < Crew.Num(); ++I)   // the last is the helm, who sits in on the tiller
			{
				FVector Harness = Hounds - FVector(0.f, 0.f, 1.f);
				// (Only on the wire: sitting out on the hull, beyond the rail too, the wire ran a metre aft and down to their seat,
				// across the eased main: docs/hobie-downwind/.)
				const bool bOnWire = CrewFigures.IsValidIndex(I) && CrewFigures[I].Stance == ECrewStance::Trapeze;
				if (bOnWire && Crew[I] && Crew[I]->IsVisible())
				{
					const FVector Pelvis = Root.InverseTransformPosition(Crew[I]->GetBoneLocation(TEXT("pelvis"), EBoneSpaces::WorldSpace));
					// The hook at the front of the harness: a hand's width up and forward of the hips, toward the mast.
					if (FMath::Abs(Pelvis.Y) > RailCm) Harness = Pelvis + FVector(8.f, 0.f, 10.f);
				}
				// Drawn thicker than the 3 mm wire (with its ring and handle it reads as a cord): at the real size it vanished from the
				// chase camera.
				Wires.Add({ Hounds, Harness, FMath::Max(WireR * 2.4f, 0.6f), 0.f });
				Label(Wires, TEXT("trapeze wire"));
			}
		}
	}

	// J-Class 14: Bluebonnet's halyards (running_bluebonnet.json "halyards": 7x19 wire, the main's 16 mm, the headsail's 14).
	// They run inside her mast, so what shows is the wire from its sheave box aloft to the sail's head: the headsail's from
	// its box on the mast's forward face just under the hounds, 3.8 m down beside the forestay to the genoa's head, the
	// main's from its box on the after face at 46.85 m to the headboard. The boxes' sheaves (where the wire leaves them,
	// Tools/shipkit/jclass/running.py box_frame) relative to the forestay's tang, Hounds, which is on the same mast part.
	// (The wire from the foot boxes to the reels is in her hull's mesh; a halyard out of use is hauled up to its box.)
	auto HeadCm = [](const FSailCloth& Cloth)
	{
		const double Z = Cloth.TopZ();
		return FVector(Cloth.LuffXAt(Z, FSailCloth::Rows - 1), 0.0, Z) * CmPerMeter;
	};
	if (bJClass && Has(ModelMast, TEXT("Hounds")))
	{
		const FVector Hounds = RigPoint(ModelMast, TEXT("Hounds"));
		if (Boat.GetConfig().HasJib() && JibCloth.IsValid()) Wires.Add({ Hounds + FVector(-8.7f, 0.f, -27.6f), HeadCm(JibCloth), 0.7f, 0.f });
		Label(Wires, TEXT("headsail halyard"));
		if (MainCloth.IsValid()) Wires.Add({ Hounds + FVector(-86.3f, 0.f, 941.0f), HeadCm(MainCloth), 0.8f, 0.f });
		Label(Wires, TEXT("main halyard"));
	}

	// Rope realism 2 (docs/rope-lay/, RopeKnots.h): a knot drawn as a line of the rope it is tied in (its rings are the baked
	// centreline, so it keeps its bends; same look and radius, so knot and sheet read as one rope). Returns where the live
	// rope joins it. bCollapse (a stopper in a hand, which holds the tail on past it; a self-tacker's second bowline): a speck
	// of two rings, its ends' (a knot that comes and goes changes only the knots' layout, rebuilt then).
	auto AddKnot = [&Ropes](RopeKnots::EKnot Knot, const FVector& Origin, const FVector& Along, float RadiusCm, uint8 KnotLook, bool bCollapse) -> FVector
	{
		const double Diameter = bCollapse ? 0.01 : 2.0 * RadiusCm;
		std::vector<Vec3> KnotPts;
		RopeKnots::Place(Knot, ToVec3(Origin), ToVec3(Along), Vec3(0.0, 0.0, 1.0), Diameter, KnotPts);
		FRigLine& KL = Ropes.AddDefaulted_GetRef();
		if (bCollapse) KL.Path = { ToFVector(KnotPts.front()), ToFVector(KnotPts.back()) };
		else for (const Vec3& P : KnotPts) KL.Path.Add(ToFVector(P));
		KL.A = KL.Path[0];
		KL.B = KL.Path.Last();
		KL.RadiusCm = bCollapse ? 0.01f : RadiusCm;
		KL.Slack = 0.f;
		KL.Look = KnotLook;
		KL.bPathRings = true;
		KL.bWhipTail = Knot == RopeKnots::EKnot::FigureEight && !bCollapse;
		KL.EndBendCm = Knot == RopeKnots::EKnot::Bowline ? 0.01f : 0.f;   // a bowline runs on into its sheet
		return ToFVector(RopeKnots::Exit(Knot, ToVec3(Origin), ToVec3(Along), Vec3(0.0, 0.0, 1.0), Diameter));
	};
	// (a stopper lies on along the tail, level: the tail's end rests on the deck or the cabin top)
	auto Level = [](const FVector& V) { const FVector Flat(V.X, V.Y, 0.0); return Flat.IsNearlyZero() ? V : Flat; };

	TOptional<FVector> WorkingSheetExit;
	// Jib sheets: the working sheet (leeward) from the clew through its lead to the winch, nearly straight under load;
	// the lazy sheet over the cabin top to the windward lead, drooping.
	// Each genoa has a working sheet and a lazy sheet, including the cruising cat.
	if (Boat.GetConfig().HasJib() && Has(ModelHull, TEXT("JibLead_S")))
	{
		const bool bWeekender = Boat.GetConfig().Type == EBoatType::Catalina22 && Has(ModelHull, TEXT("SheetDrum_S"));
		const bool bHR69 = Boat.GetConfig().Type == EBoatType::HR69;
		for (const TCHAR* Tag : { TEXT("S"), TEXT("P") })
		{
			const bool bWorking = (Tag[0] == TEXT('S')) == (S.JibSide > 0);
			const TCHAR* Side = Tag;
			// (The Veyrholm 69's sheets are both the ocean blue of her primary wraps; the pieces stay by side.)
			const uint8 JibRopeRole = Side[0] == TEXT('S') ? RopeLook::JibStbd : RopeLook::JibPort;
			const uint8 Look = bHR69 ? RopeLook::Ocean : JibRopeRole;
			// (rope physics: the sheet from the clew to its lead is one piece of rope working and lazy, the part from the lead
			// to the winch another)
			const uint32 SheetPiece = 10u + JibRopeRole, LeadPiece = 20u + JibRopeRole;
			// The Weekender's socket is on the sheave surface (hardware_c22.py).
			const FVector Lead = RigPoint(ModelHull, *FString::Printf(TEXT("JibLead_%s"), Side))
				+ FVector(0., 0., bWeekender ? JibSheetR : 0.);
			const FVector Winch = RigPoint(ModelHull, *FString::Printf(TEXT("JibWinch_%s"), Side));
			// Rope realism 2: each sheet is tied to the clew with a bowline (ASA 101), the two side by side on the cringle;
			// the sheet starts where the knot's standing part leaves it.
			// (The lazy sheet's way over the cabin top, below: the knot leads where the sheet goes. A self-tacker's second set of
			// lines lies on the first: its knot a speck, not a second bowline through the first.)
			FVector LazyVia = RigPoint(ModelHull, TEXT("LazySheetVia"));
			// Rope physics: a model whose lazy sheet crosses behind the mast (the hero J/22's via is a hand's width aft of it)
			// has the rope wound once round the mast at every tack, because the clew goes round the mast's front and takes
			// its sheets with it: the rope could only be laid again, twice a tack (and lay 2.3 cm into the mast's foot until
			// it was: SailingSim.Visual.SheetClearance on the PC, Dec 3 2026). As a loose rope it crosses in front of the
			// mast, as a real one lies: far enough forward for its run to the lead to clear the mast, a hand over the deck
			// there, wherever the clew is (RopeSim::LazySheetFront, RopeLayChecks::SimLooseFront). The lay alone (AI boats,
			// -SailingNoRopeSim, Low) and the square-rigger keep the model's way.
			const FBoatConfig& JibCfg = Boat.GetConfig();
			const double MastXCm = JibCfg.MastX * CmPerMeter;
			if (bWeekender)
			{
				// Follow the genoa plan forward of the vents. Clamping this point to the overlapping
				// clew pulled the lazy sheet across the seats. Keep its centre above the cabin crown.
				const double Top = CrewFloorZ(JibCfg, LazyVia.X / CmPerMeter, 0., bModelTravelerBridge);
				LazyVia.Z = FMath::Max(LazyVia.Z, Top * CmPerMeter + JibSheetR + 1.);
			}
			else if (bRopePhysics && !JibCfg.HasSquareRig() && LazyVia.X < MastXCm)
			{
				const double LazyFront = MastXCm + Sailing::RopeSim::LazySheetFront(RopeMastRadiusCm(JibCfg), JibSheetR, MastXCm - Lead.X, Lead.Y);
				const double LazyFloor = CrewFloorZ(JibCfg, LazyFront / CmPerMeter, 0.0, bModelTravelerBridge);
				LazyVia = FVector(LazyFront, 0.0, LazyFloor > -1e8 ? LazyFloor * CmPerMeter + JibSheetR + 5.0 : LazyVia.Z);
			}
			else if (bHR69 && JibClewCm.X >= MastXCm)
			{
				// Give the hanging halyards room on the way back to
				// the car. The line crosses low over the foredeck.
				LazyVia.X = FMath::Max(LazyVia.X, MastXCm + 69.);
				LazyVia.Z = 204.;
			}
			else if (JibClewCm.X < LazyVia.X)
			{
				LazyVia = FVector(JibClewCm.X, 0.f, LazyVia.Z);
				// (A clew level with the mast put that crossing inside it: the Veyrholm 69's clew is within her 39 cm mast,
				// SailingSim.Visual.SheetClearanceClassic. Then the sheet crosses clear of the mast on the clew's side of it.)
				const double MastR = RopeMastRadiusCm(JibCfg);
				if (!JibCfg.HasSquareRig() && FMath::Abs(LazyVia.X - MastXCm) < MastR + JibSheetR)
					LazyVia.X = MastXCm + (JibClewCm.X >= MastXCm ? 1.0 : -1.0) * (MastR + JibSheetR + FMath::Max(5.0, 0.5 * MastR));
			}
			FVector ClewEnd = JibClewCm;
			if (bFineRopes)
			{
				const FVector To = bWorking ? Lead : LazyVia;
				Vec3 KX, KY, KZ;
				RopeKnots::Frame(ToVec3(To - JibClewCm), Vec3(0.0, 0.0, 1.0), KX, KY, KZ);
				const FVector Beside = ToFVector(KZ) * ((Tag[0] == TEXT('S') ? 1.0 : -1.0) * 0.8 * (bJClass ? 2.0 * JibSheetR : 0.9));
				ClewEnd = AddKnot(RopeKnots::EKnot::Bowline, JibClewCm + Beside, To - JibClewCm, JibSheetR, Look, false);
			}
			if (bWorking)
			{
				Ropes.Add({ ClewEnd, Lead, JibSheetR, FMath::Lerp(0.02f, 0.0005f, Loaded) + 0.004f * float(Controls.JibSheet) * (1.f - Loaded), Look });
				Ropes.Last().EndBendCm = 2.5f;   // round the lead block's sheave
				Ropes.Last().Loose = SheetPiece;
			}
			else
			{
				// (Over the cabin top forward of the mast only while the clew is forward of it too: an overlapping genoa's clew,
				// aft of the mast through a tack, took the sheet forward round the via and back through the mast,
				// SailingSim.Visual.SheetClearance. Then it crosses over the cabin top aft of the mast, at the via's height on the
				// centreline level with the clew, still in two pieces: LazyVia, above.)
				FVector Via = LazyVia;
				Ropes.Add({ ClewEnd, Via, JibSheetR, 0.03f, Look });
				Ropes.Last().EndBendCm = 10.f;   // over the cabin top
				Ropes.Last().Loose = SheetPiece;
				if (bWeekender)
				{
					// The return rests on the side deck outside the coachroof. One continuous
					// loose piece lets this bend slide naturally as the clew crosses over.
					const double Y = FMath::Sign(Lead.Y) * 75.;
					const double Deck = CrewFloorZ(JibCfg, .5, Y / CmPerMeter, bModelTravelerBridge);
					const FVector Shoulder(50., Y, Deck * CmPerMeter + JibSheetR + 2.);
					Ropes.Add({ Via, Shoulder, JibSheetR, .03f, Look });
					Ropes.Last().EndBendCm = 10.f;
					Ropes.Last().Loose = SheetPiece;
					Via = Shoulder;
				}
				Ropes.Add({ Via, Lead, JibSheetR, 0.05f, Look });
				Ropes.Last().EndBendCm = 2.5f;
				Ropes.Last().Loose = SheetPiece;
			}
			// Rope lay: on the player's boat a working sheet led to a winch goes on round its drum: in on the drum's tangent,
			// three turns clockwise (seen from above) up the drum and off the top to its tail (ASA 101: two or three wraps).
			// The J/22's sheet goes to a cam cleat (JibWinch is its fairlead): it runs on through the jaws into the tail.
			const float Drum = bFineRopes && bWorking ? JibWinchDrumCm(Boat.GetConfig().Type) : 0.f;
			std::vector<Vec3> Turns;
			const TCHAR* DrumName = Side[0] == TEXT('S') ? TEXT("SheetDrum_S") : TEXT("SheetDrum_P");
			const bool bPlainDrum = bFineRopes && Has(ModelHull, DrumName);
			FVector Entry = Winch;
			if (bPlainDrum)
			{
				// The plain-top and J primary sockets mark the lower drum axis. Turn from the lead's
				// tangent to the cleat's outgoing tangent, just over one rope diameter per revolution.
				const FVector Axis = RigPoint(ModelHull, DrumName);
				const FVector Rest = RigPoint(ModelHull, Side[0] == TEXT('S') ? TEXT("JibTailRest_S") : TEXT("JibTailRest_P"));
				const double R = (bJClass ? 11.0 : 2.8) + JibSheetR;
				const double Start = RopeLay::DrumEntryAngle(ToVec3(Lead), ToVec3(Axis), R);
				Entry = Axis + FVector(FMath::Cos(Start), FMath::Sin(Start), 0.0) * R;
				if (bWorking)
				{
					const double Exit = FMath::Atan2(Rest.Y - Axis.Y, Rest.X - Axis.X)
						- FMath::Acos(R / FMath::Max(R, FVector::Dist2D(Rest, Axis)));
					const double Partial = (Exit - Start) / (2.0 * UE_DOUBLE_PI);
					const double Count = (bJClass ? 3.0 : 2.0) + Partial - FMath::RoundToDouble(Partial);
					RopeLay::WinchWraps(ToVec3(Lead), ToVec3(Axis), R, Axis.Z, Axis.Z + Count * 2.12 * JibSheetR,
						Count, 18, 0.0, 0.0, Turns);
					WorkingSheetExit = ToFVector(Turns.back());
				}
			}
			else if (Drum > 0.f)
			{
				// (the socket is over the winch's base, WinchBaseDropCm; the drum's band from 3.4 to 6.6 cm up, by size)
				const double Size = Drum / 3.2, Deck = Winch.Z - WinchBaseDropCm(Boat.GetConfig().Type);
				RopeLay::WinchWraps(ToVec3(Lead), ToVec3(Winch), Drum + 0.45, Deck + 3.4 * Size, Deck + 6.6 * Size, 3.0, 16, 0.0, 0.0, Turns);
			}
			// On the 69 the slack hangs forward of the car. Keep a little
			// tension on the tail so it clears the raised plinth and switches.
			Ropes.Add({ Lead, Turns.empty() ? Entry : ToFVector(Turns[0]), JibSheetR, bWorking ? 0.f : (bHR69 ? .00015f : .02f), Look });
			Ropes.Last().EndBendCm = !bWorking ? 0.f : Turns.empty() ? 1.f : 0.01f;
			Ropes.Last().Loose = LeadPiece;
			Label(Ropes, bWorking ? TEXT("jib sheet") : TEXT("lazy jib sheet"));
			if (!Turns.empty())
			{
				// Split the coil into two lines to give the rings enough resolution around each turn.
				const int32 Mid = int32(Turns.size()) / 2;
				for (int32 Half = 0; Half < 2; ++Half)
				{
					FRigLine& W = Ropes.AddDefaulted_GetRef();
					for (int32 K = Half == 0 ? 0 : Mid; K <= (Half == 0 ? Mid : int32(Turns.size()) - 1); ++K) W.Path.Add(ToFVector(Turns[K]));
					W.A = W.Path[0];
					W.B = W.Path.Last();
					W.RadiusCm = JibSheetR;
					W.Slack = 0.f;
					W.Look = Look;
					W.EndBendCm = 0.01f;
				}
				Label(Ropes, TEXT("jib sheet turns"));
				// The two plain drums already have a live tail to the trimmer or deck below.
				if (bPlainDrum) continue;
				const FVector Top = ToFVector(Turns.back());
				const double ThetaE = FMath::Atan2(Top.Y - Winch.Y, Top.X - Winch.X);
				const FVector Off = FVector(-FMath::Sin(ThetaE), FMath::Cos(ThetaE), 0.0) * 14.0;
				// (its end high enough for the stopper in it to clear the deck: the knot is 0.93 diameters deep below its axis)
				const FVector TailEnd(Top.X + Off.X, Top.Y + Off.Y, Winch.Z - WinchBaseDropCm(Boat.GetConfig().Type) + 0.95 * 0.9);
				Ropes.Add({ Top, TailEnd, JibSheetR, 0.03f, Look });
				// (and a figure eight in its end, so it can't run out through the lead: rope realism 2)
				Ropes.Last().EndBendCm = 0.01f;
				AddKnot(RopeKnots::EKnot::FigureEight, TailEnd, Level(Top - TailEnd), JibSheetR, Look, false);
				Label(Ropes, TEXT("jib sheet tail"));
			}
		}
	}

	// Graphics G6: the lines in the crew's hands. The working jib sheet's tail runs from its self-tailer to the trimmer's
	// nearer hand; the tiller extension from the tiller's end to the helm's nearer hand (no extension in the rudder model).
	auto HandNear = [this](int32 I, const FVector& To) -> TOptional<FVector>
	{
		if (!Crew.IsValidIndex(I) || !Crew[I] || !Crew[I]->IsVisible()) return {};
		const FTransform& Root = BoatRoot->GetComponentTransform();
		const FVector L = Root.InverseTransformPosition(Crew[I]->GetBoneLocation(TEXT("hand_l"), EBoneSpaces::WorldSpace));
		const FVector R = Root.InverseTransformPosition(Crew[I]->GetBoneLocation(TEXT("hand_r"), EBoneSpaces::WorldSpace));
		return FVector::DistSquared(L, To) < FVector::DistSquared(R, To) ? L : R;
	};
	const int32 NumCrew = Crew.Num();
	if (CrewTack.Side)
	{
		for (int K = 0; K < 2; ++K)
		{
			const FVector Cam = RigPoint(ModelHull, K ? TEXT("JibTailer_P") : TEXT("JibTailer_S"));
			const bool bLoaded = (S.JibSide > 0) == (K == 0);
			Ropes.Add({ Cam, TackTail[K], .45f, bLoaded ? FMath::Lerp(.058f, .004f, CrewTack.JibEffort) : .08f, K ? RopeLook::JibPort : RopeLook::JibStbd });
			Label(Ropes, TEXT("jib sheet tail"));
		}
	}
	else if (Boat.GetConfig().HasJib() && NumCrew >= 2 && Has(ModelHull, TEXT("JibTailer_S")))
	{
		// (Always drawn, so the rig mesh keeps its vertex count: with no hand in reach, down onto where the model lays it,
		// JibTailRest (the hero's cabin top, forward and inboard of its winch), else onto the seat behind the winch.)
		const FVector Tailer = WorkingSheetExit.Get(RigPoint(ModelHull, S.JibSide > 0 ? TEXT("JibTailer_S") : TEXT("JibTailer_P")));
		// (Only into a hand that holds it: led to the nearer hand resting on a knee it ran through the thigh.)
		const TOptional<FVector> Hand = JibGripCm;
		const TCHAR* Rest = S.JibSide > 0 ? TEXT("JibTailRest_S") : TEXT("JibTailRest_P");
		const bool bInHand = Hand && FVector::Dist(*Hand, Tailer) < 160.f;
		const uint8 Look = S.JibSide > 0 ? RopeLook::JibStbd : RopeLook::JibPort;
		const bool bMadeFast = bFineRopes && !bInHand && WorkingSheetExit.IsSet() && Boat.GetConfig().Type == EBoatType::Catalina22;
		FVector Tail = bInHand ? *Hand : Has(ModelHull, Rest) ? RigPoint(ModelHull, Rest)
			: Tailer + FVector(-30.f, (S.JibSide > 0 ? -1.f : 1.f) * 12.f, -16.f);
		const double Side = S.JibSide > 0 ? 1. : -1.;
		const FVector Cleat = Tail;
		if (bMadeFast) Tail += FVector(6., -Side * 2.25, -2.3);
		// Bluebonnet's rest socket is 1 cm above the planking. The bottom bight lies a diameter
		// below the standing part, plus the rope's own radius.
		if (bJClass && !bInHand) Tail.Z += 3. * JibSheetR - 1.;
		Ropes.Add({ Tailer, Tail, JibSheetR, 0.03f, Look });
		if (bMadeFast)
		{
			// The Weekender's rest socket marks the centre of a 15 cm horn cleat, 3.9 cm above deck.
			// Follow bk_ropework.cleat_hitch: under the far and near horns, across the top and back.
			// The hitch and short fall stay on the cleat and come off together when the crew take the line.
			Ropes.Last().EndBendCm = .01f;
			FRigLine& Hitch = Ropes.AddDefaulted_GetRef();
			Hitch.A = Tail;
			Hitch.Look = Look;
			Hitch.RadiusCm = JibSheetR;
			Hitch.Slack = 0.f;
			Hitch.bPathRings = true;
			Hitch.EndBendCm = .01f;
			Hitch.Path.Add(Tail);
			auto At = [&](double X, double Y, double Z) { Hitch.Path.Add(Cleat + FVector(X, Side * Y, Z - 3.9)); };
			auto Turn = [&](double Horn, double Entry, double Height)
			{
				for (int32 K = 0; K <= 12; ++K)
				{
					const double A = K * UE_DOUBLE_PI / 12.;
					At(Horn * (2.35 + 2.25 * FMath::Sin(A)), Entry * 2.25 * FMath::Cos(A), Height + K * .025);
				}
			};
			Turn(-1., -1., .85);
			Turn(1., 1., 1.15);
			At(3.35, -2.45, 3.8);
			At(3., -2.05, 4.8);
			At(-3., 2.05, 4.8);
			At(-3.35, 2.45, 3.8);
			Turn(-1., 1., 1.85);
			At(-3.5, -2.6, 4.8);
			At(-3., -2.35, 5.7);
			At(3., 2.35, 5.7);
			At(3.5, 2.6, 4.8);
			Turn(1., 1., 2.1);
			At(3.2, -2.85, 4.);
			At(2., -3., 4.7);
			At(-1., -3., 4.45);
			At(-7., -3., 2.);
			At(-9., -3., 1.4);
			Tail = Hitch.B = Hitch.Path.Last();
		}
		if (bFineRopes)
		{
			Ropes.Last().EndBendCm = 0.01f;
			AddKnot(RopeKnots::EKnot::FigureEight, Tail, bMadeFast ? FVector::ForwardVector : Level(Tailer - Tail), JibSheetR, Look, bInHand);
			if (bJClass && !bInHand)
			{
				// Follow the camber along the 35 cm stopper, letting the free end settle on the deck.
				auto Deck = [&](const FVector& P) { return CmPerMeter * CrewSeatSurfaceZ(Boat.GetConfig(), P.X / CmPerMeter, P.Y / CmPerMeter); };
				const double Datum = Deck(Tail);
				FRigLine& Knot = Ropes.Last();
				for (FVector& P : Knot.Path)
				{
					const double Drop = FMath::SmoothStep(8., 12., FVector::Dist2D(P, Tail) / (2. * JibSheetR));
					P.Z += Deck(P) - Datum - 1.25 * JibSheetR * Drop;
				}
				Knot.B = Knot.Path.Last();
			}
		}
		Label(Ropes, TEXT("jib sheet tail"));
	}
	FVector End;
	// (A wheel boat's TillerEnd is a point on the wheel's rim: no extension there.)
	if (TillerEndCm(End) && Boat.GetConfig().WheelHardOverSeconds <= 0.0)
	{
		// In the helm's hand (only a shown helm's: Settings > Show crew; never in the cockpit view, where the helm is you and
		// hidden), else stowed (StowedExtensionCm).
		const TOptional<FVector> Hand = !bCrewShownApplied || bCockpit ? TOptional<FVector>()
			: HelmGripCm ? HelmGripCm : (NumCrew >= 1 ? HandNear(NumCrew - 1, End) : TOptional<FVector>());
		FVector Hinge, Grip;
		const bool bHeld = Hand && FVector::Dist(*Hand, End) < 140.f;
		// #618: the model's own stowed extension shows only while nobody holds the live one (it had shown as a second).
		if (ModelTillerExt && ModelTillerExt->IsVisible() == bHeld) ModelTillerExt->SetVisibility(!bHeld);
		if (bHeld)
		{
			Hinge = End + FVector(0.f, 0.f, 4.5f);
			Grip = *Hand;
			// Round 10: a dinghy's extension runs on a hand's width past the dagger grip.
			const EBoatType Type = Boat.GetConfig().Type;
			if (HelmGripCm && (Type == EBoatType::ILCA7 || Type == EBoatType::Sunfish)) Grip += (Grip - End).GetSafeNormal() * 12.f;
		}
		else StowedExtensionCm(End, Hinge, Grip);
		TillerExtensionHingeCm = Hinge;
		TillerExtensionTipCm = Grip;
		Wires.Add({ Hinge, Grip, 1.1f, 0.f, RopeLook::Plain });
		Label(Wires, TEXT("tiller extension"));
	}

	// Mainsheet: a 4:1 tackle between the boom bail and the traveler car; taut when the main is drawing. Graphics G8: its
	// tail from the car to the helm's hand.
	MainsheetCarCm = Car;
	const FVector BoomBlock = RigPoint(ModelBoom, UpperSheetBlock ? TEXT("SheetSwivel") : TEXT("Boom_Mainsheet"));
	const float MainSlack = FMath::Lerp(0.015f, 0.f, Loaded);
	const bool bWeekenderTackle = bModelCar && Has(ModelBoom, TEXT("SheetUpper0")) && Has(ModelHull, TEXT("SheetLower0"));
	const bool bCounterTackle = bJClass && Has(ModelHull, TEXT("CounterSheetAft")) && Has(ModelHull, TEXT("CounterSheetFwd"))
		&& Has(ModelBoom, TEXT("BoomSheetAft")) && Has(ModelBoom, TEXT("BoomSheetFwd"));
	if (UpperSheetBlock && LowerSheetBlock)
	{
		const HR69Rig::FTackle Tackle(BoomBlock, RigPoint(TravelerCar, TEXT("CarSwivel")));
		LowerSheetBlock->SetRelativeTransform(Tackle.Lower);
		UpperSheetBlock->SetRelativeTransform(Tackle.Upper);
		// Connect all four live falls to the static wraps at their tangent points.
		for (int32 K = 0; K < 4; ++K)
		{
			Ropes.Add({ RigPoint(UpperSheetBlock, HR69Rig::UpperFall(K)), RigPoint(LowerSheetBlock, HR69Rig::LowerFall(K)), .8f, MainSlack });
		}
	}
	else
	{
		// Round 10: the ILCA's sheet leads on from the boom's end block forward under the boom to a block over the front of the
		// cockpit and down to the ratchet block on its floor, and the tail comes up from there to the hand (it had run from the
		// transom to a hand out of reach). Elsewhere the tail comes off the traveler car.
		// The tail goes to the helm's hand only where the helm is drawn: in the cockpit view the helm is you and hidden (as the
		// tiller extension above), and the hand of the hidden figure is no rope end (a remembered Helm view carried it into
		// the Lacewing's hull: SailingSim.Visual.RigClearance after HR69Platform).
		const TOptional<FVector> MainHand = bCockpit ? TOptional<FVector>() : MainGripCm;
		FCrewCockpitWell Well;
		if (Boat.GetConfig().Type == EBoatType::ILCA7 && CrewCockpitWell(Boat.GetConfig(), Well))
		{
			const FVector Ratchet = FVector(Well.X1 - 0.12, 0.0, Well.SoleZ + 0.07) * CmPerMeter;
			const FVector SheetLocal = ModelBoom->GetSocketTransform(TEXT("Boom_Mainsheet"), RTS_Component).GetLocation();
			const double Along = FMath::Clamp((Boat.GetConfig().MainLuffX - Ratchet.X / CmPerMeter) * CmPerMeter / FMath::Max(FMath::Abs(SheetLocal.X), 1.0), 0.1, 1.0);
			const FVector MidBlock = BoatRoot->GetComponentTransform().InverseTransformPosition(ModelBoom->GetComponentTransform().TransformPosition(SheetLocal * Along));
			Ropes.Add({ BoomBlock, MidBlock, 0.4f, 0.f });
			Ropes.Last().EndBendCm = 2.f;
			Ropes.Add({ MidBlock, Ratchet, 0.4f, MainSlack });
			Ropes.Last().EndBendCm = 2.f;
			Ropes.Add({ Ratchet, MainHand ? *MainHand : Ratchet + FVector(-30.f, 8.f, -4.f), 0.4f, MainHand ? 0.01f : 0.03f });
		}
		else if (Boat.GetConfig().Type == EBoatType::Sunfish && CrewCockpitWell(Boat.GetConfig(), Well))
		{
			// Rig clearance: the Sunfish's sheet runs from the bridle up to the boom's end block, forward along the boom to a block
			// over the cockpit and down to the hand (its tail ran from the bridle along the deck under the sailor's hips).
			// Sunfish deck gear: the model's own middle block (Boom_MidBlock) and, as the class rigs it, down through the ratchet
			// block on the deck forward of the cockpit (MainsheetRatchet) to the hand; older models keep the computed block.
			const FVector SheetLocal = ModelBoom->GetSocketTransform(TEXT("Boom_Mainsheet"), RTS_Component).GetLocation();
			const double Over = Well.X1 * CmPerMeter;
			const double Along = FMath::Clamp((Boat.GetConfig().MainLuffX * CmPerMeter - Over) / FMath::Max(FMath::Abs(SheetLocal.X), 1.0), 0.1, 1.0);
			const FVector MidBlock = Has(ModelBoom, TEXT("Boom_MidBlock")) ? RigPoint(ModelBoom, TEXT("Boom_MidBlock"))
				: BoatRoot->GetComponentTransform().InverseTransformPosition(ModelBoom->GetComponentTransform().TransformPosition(SheetLocal * Along));
			Ropes.Add({ BoomBlock, MidBlock, 0.4f, 0.f });
			Ropes.Last().EndBendCm = 2.f;
			if (Has(ModelHull, TEXT("MainsheetRatchet")))
			{
				const FVector Ratchet = RigPoint(ModelHull, TEXT("MainsheetRatchet"));
				Ropes.Add({ MidBlock, Ratchet, 0.4f, MainSlack });
				Ropes.Last().EndBendCm = 2.f;
				Ropes.Add({ Ratchet, MainHand ? *MainHand : Ratchet + FVector(-30.f, 8.f, -4.f), 0.4f, MainHand ? 0.01f : 0.03f });
			}
			else
			{
				Ropes.Add({ MidBlock, MainHand ? *MainHand : MidBlock + FVector(-10.f, 0.f, -45.f), 0.4f, MainHand ? 0.01f : 0.05f });
			}
		}
		else
		{
			// (Always drawn, so the rig mesh keeps its vertex count: with no hand on it, a short tail onto the cockpit sole. Never
			// under the boat's floor there: the Lacewing has no sole, and its tail ended 9 cm inside the hull, lifted 26 cm over
			// it in a knockdown, SailingSim.Visual.SheetClearanceClassic.)
			FVector TailStart = Car + FVector(0.f, 0.f, 3.f);
			if (bCounterTackle) TailStart = RigPoint(ModelHull, TEXT("CounterSheetFwd")) + FVector(9.3f, 0.f, 0.f);
			else if (bWeekenderTackle) TailStart = Car + RigPoint(ModelHull, TEXT("MainsheetCam")) - RigPoint(ModelHull, TEXT("Traveler_C"));
			FVector Loose = TailStart + FVector(-28.f, 6.f, -9.f);
			const double LooseFloor = CrewFloorZ(Boat.GetConfig(), Loose.X / CmPerMeter, Loose.Y / CmPerMeter, bModelTravelerBridge);
			if (LooseFloor > -1e8) Loose.Z = FMath::Max(Loose.Z, LooseFloor * CmPerMeter + MainTailR + 0.5);
			Ropes.Add({ TailStart, MainHand ? *MainHand : Loose, MainTailR, MainHand ? 0.01f : 0.04f });
		}
		Label(Ropes, TEXT("mainsheet tail"));
		// Bean's J/22 feedback 1: where the lower block stands on the car (the hero's fiddle, MainsheetBlock), the tackle
		// ends at its sheave, carried with the car.
		FVector LowBlock = Car + FVector(0.f, 0.f, 3.f);
		if (Has(ModelHull, TEXT("MainsheetBlock")) && Has(ModelHull, TEXT("Traveler_C")))
		{
			LowBlock = Car + RigPoint(ModelHull, TEXT("MainsheetBlock")) - RigPoint(ModelHull, TEXT("Traveler_C"));
		}
		// Sunfish deck gear: the Sunfish's sheet is one part from the snap hook on the bridle to the boom's end block, its end
		// spliced round the hook's eye (the others a 4:1 tackle).
		const bool bSingle = Boat.GetConfig().Type == EBoatType::Sunfish;
		if (bTravelerHook) LowBlock = Car + FVector(0.f, 0.f, TravelerHookBiteCm + 0.6f);
		if (bCounterTackle)
		{
			const FVector AfterDeck = RigPoint(ModelHull, TEXT("CounterSheetAft"));
			const FVector ForwardDeck = RigPoint(ModelHull, TEXT("CounterSheetFwd"));
			const FVector AfterBoom = RigPoint(ModelBoom, TEXT("BoomSheetAft"));
			const FVector ForwardBoom = RigPoint(ModelBoom, TEXT("BoomSheetFwd"));
			// 160 mm sheaves and a 26 mm line. The boom's wraps swing in the plane of its block cheeks.
			constexpr double Radius = 9.3;
			const FVector DeckGroove(Radius, 0., 0.);
			const FVector DeckBend(0., 0., -Radius);
			const FTransform& BoomXform = ModelBoom->GetComponentTransform();
			const FTransform& BodyXform = BoatRoot->GetComponentTransform();
			const FVector BoomGroove = BodyXform.InverseTransformVectorNoScale(BoomXform.TransformVectorNoScale(DeckGroove));
			const FVector BoomBend = BodyXform.InverseTransformVectorNoScale(BoomXform.TransformVectorNoScale(-DeckBend));
			auto AddWrap = [&](const FVector& Centre, const FVector& Tangent, const FVector& Bend)
			{
				FVector A = Centre - Tangent;
				constexpr int32 Segments = 8;
				for (int32 I = 1; I <= Segments; ++I)
				{
					const double Angle = UE_PI * I / Segments;
					const FVector B = Centre - Tangent * FMath::Cos(Angle) + Bend * FMath::Sin(Angle);
					Ropes.Add({ A, B, MainPartR, 0.f });
					A = B;
				}
			};
			const FVector Becket = Has(ModelHull, TEXT("CounterSheetBecket")) ? RigPoint(ModelHull, TEXT("CounterSheetBecket")) : AfterDeck - DeckGroove;
			Ropes.Add({ Becket, AfterBoom - BoomGroove, MainPartR, MainSlack });
			AddWrap(AfterBoom, BoomGroove, BoomBend);
			Ropes.Add({ AfterBoom + BoomGroove, AfterDeck - DeckGroove, MainPartR, MainSlack });
			AddWrap(AfterDeck, DeckGroove, DeckBend);
			Ropes.Add({ AfterDeck + DeckGroove, ForwardBoom - BoomGroove, MainPartR, MainSlack });
			AddWrap(ForwardBoom, BoomGroove, BoomBend);
			Ropes.Add({ ForwardBoom + BoomGroove, ForwardDeck - DeckGroove, MainPartR, MainSlack });
			AddWrap(ForwardDeck, DeckGroove, DeckBend);
		}
		else if (bWeekenderTackle)
		{
			const FVector CarShift = Car - RigPoint(ModelHull, TEXT("Traveler_C"));
			const TCHAR* Upper[] = { TEXT("SheetUpper0"), TEXT("SheetUpper1"), TEXT("SheetUpper2"), TEXT("SheetUpper3") };
			const TCHAR* Lower[] = { TEXT("SheetLower0"), TEXT("SheetLower1"), TEXT("SheetLower2"), TEXT("SheetLower3") };
			for (int32 K = 0; K < UE_ARRAY_COUNT(Upper); ++K)
			{
				Ropes.Add({ RigPoint(ModelBoom, Upper[K]), RigPoint(ModelHull, Lower[K]) + CarShift, MainPartR, MainSlack });
			}
		}
		else
		{
			for (int32 K = 0; K < (bSingle ? 1 : 4); ++K)
			{
				const FVector Off(0.f, bSingle ? 0.f : (K - 1.5f) * (bJClass ? 1.2f * MainPartR / 0.35f : 1.2f), 0.f);
				Ropes.Add({ BoomBlock + Off, LowBlock + Off, MainPartR, MainSlack });
			}
		}
	}
	Label(Ropes, TEXT("mainsheet"));
	// Vang: a 3:1 tackle from the boom to the mast base, slack when eased off.
	// The 69 carries a rigid vang with its lower pivot on the gooseneck axis.
	if (Boat.GetConfig().Type != EBoatType::HR69 && Has(ModelBoom, TEXT("Boom_Vang")))
	{
		const FVector VangBoom = RigPoint(ModelBoom, TEXT("Boom_Vang")), VangMast = RigPoint(ModelMast, TEXT("MastBase"));
		const bool bVangFiddles = Has(ModelBoom, TEXT("VangUpper0")) && Has(ModelMast, TEXT("VangLower0"));
		const TCHAR* Upper[] = { TEXT("VangUpper0"), TEXT("VangUpper1"), TEXT("VangUpper2") };
		const TCHAR* Lower[] = { TEXT("VangLower0"), TEXT("VangLower1"), TEXT("VangLower2") };
		for (int32 K = 0; K < UE_ARRAY_COUNT(Upper); ++K)
		{
			const FVector Off(0.f, (K - 1.f) * 1.0f, 0.f);
			const FVector Head = bVangFiddles ? RigPoint(ModelBoom, Upper[K]) : VangBoom + Off;
			const FVector Heel = bVangFiddles ? RigPoint(ModelMast, Lower[K]) : VangMast + Off;
			Ropes.Add({ Head, Heel, 0.3f, 0.02f * (1.f - float(Controls.Vang)), RopeLook::Vang });
		}
		Label(Ropes, TEXT("vang"));
	}

	// Feedback #25: a poled spinnaker's gear (SpinRig, from the sails' last update): the pole from its ring on the mast to the
	// tack, the guy from the tack down to the windward twing block, aft through the windward quarter block and forward to its
	// cleat, the sheet from the clew to the leeward
	// quarter block and forward to its cleat (the hero J/22's spinnaker sheets are white with red flecks: colourway 0). Only
	// while the spinnaker is up: hoisting or dropping it changes the sections' layout, rebuilt then.
	// (SpinRig is from the last frame's sails: a spinnaker dropped since then takes its gear down now, not a frame late.)
	if (SpinRig.bValid && SpinSail && SpinSail->IsVisible() && T.NumSpinStrips > 0)
	{
		Wires.Add({ SpinRig.PoleHeel, SpinRig.Tack, 2.4f * FMath::Clamp(float(Boat.GetConfig().MastheadZ / 9.25), 0.8f, 2.4f), 0.f, RopeLook::Plain });
		Label(Wires, TEXT("spinnaker pole"));
		const float SpinSlack = FMath::Lerp(0.02f, 0.001f, Loaded);
		Ropes.Add({ SpinRig.Tack, SpinRig.GuyBlock, SpinGuyR, 0.001f, RopeLook::Mainsheet });
		Ropes.Last().EndBendCm = 2.f;   // round the twing's sheave
		Ropes.Add({ SpinRig.GuyBlock, SpinRig.GuyAft, SpinGuyR, 0.002f, RopeLook::Mainsheet });
		Ropes.Last().EndBendCm = 2.5f;  // round the windward quarter block
		Ropes.Add({ SpinRig.GuyAft, SpinRig.GuyCleat, SpinGuyR, 0.002f, RopeLook::Mainsheet });
		Label(Ropes, TEXT("spinnaker guy"));
		Ropes.Add({ SpinRig.Clew, SpinRig.SheetBlock, SpinSheetR, SpinSlack, RopeLook::Mainsheet });
		Ropes.Last().EndBendCm = 2.5f;  // round the quarter block's sheave
		Ropes.Add({ SpinRig.SheetBlock, SpinRig.SheetCleat, SpinSheetR, 0.002f, RopeLook::Mainsheet });
		Label(Ropes, TEXT("spinnaker sheet"));
	}

	// J-Class 14: her spinnaker's head hangs from a block on a wire pendant under the masthead crane's tip (sails.py: 0.25 m
	// forward of it and 0.9 m under); its halyard (12 mm wire) runs from the block up into its box on the mast's forward face
	// under the crane. Only while the spinnaker is up (its head is SpinnakerHeadCm's, the cloth's top).
	if (bJClass && SpinSail && SpinSail->IsVisible() && T.NumSpinStrips > 0 && SpinCloth.IsValid() && Has(ModelMast, TEXT("Hounds")))
	{
		const FVector Hounds = RigPoint(ModelMast, TEXT("Hounds")), SpinHead = HeadCm(SpinCloth);
		Wires.Add({ Hounds + FVector(-27.4f, 0.f, 993.6f), SpinHead, 0.6f, 0.f });
		Label(Wires, TEXT("spinnaker halyard pendant"));
		Wires.Add({ SpinHead, Hounds + FVector(-43.6f, 0.f, 952.2f), 0.6f, 0.f });
		Label(Wires, TEXT("spinnaker halyard"));
	}

	// Rope lay (bFineRopes): the player's boat's ropes' rings and where along its rope each line starts.
	TArray<std::vector<Vec3>> FineRings;
	TArray<double> FineUStartCm;
	TArray<int32> FinePrev;
	TArray<FRigLine> NoLines;
	// Rig clearance: the ropes lie over the boat, not through it. Where a sheet's curve passes inside the solid boat
	// (CrewInsideBoat: deck, cabin trunk, coachroof), its rings are lifted onto the surface: the lazy sheet draped over the
	// cabin top, a sheet led from its lead up over the roof's edge to the winch, a running mainsheet over the coaming. (The
	// vang hangs in the air between its blocks.)
	{
		const FBoatConfig& Cfg = Boat.GetConfig();
		const double HullDepth = Boat.HullDepth();
		const FVector DownD = BoatRoot->GetComponentTransform().InverseTransformVectorNoScale(FVector(0.f, 0.f, -1.f));
		// Sails and sheets: the crew's legs and trunk (boat frame, cm, with RigClearance's flesh radii), so a sheet or tail
		// lies over a sailor's thigh instead of through it (the Catalina 22's lazy sheet, the J/22's mainsheet tail).
		struct FFlesh { FVector A, B; float R; FVector Hand = FVector(1e9); };
		TArray<FFlesh, TInlineAllocator<72>> Flesh;
		{
			const FTransform& Root = BoatRoot->GetComponentTransform();
			static const FName Pelvis(TEXT("pelvis")), Spine3(TEXT("spine_03")), Spine5(TEXT("spine_05"));
			static const FName Thigh[2] = { FName(TEXT("thigh_l")), FName(TEXT("thigh_r")) }, Calf[2] = { FName(TEXT("calf_l")), FName(TEXT("calf_r")) },
				Foot[2] = { FName(TEXT("foot_l")), FName(TEXT("foot_r")) };
			static const FName UpperArm[2] = { FName(TEXT("upperarm_l")), FName(TEXT("upperarm_r")) }, LowerArm[2] = { FName(TEXT("lowerarm_l")), FName(TEXT("lowerarm_r")) },
				HandBone[2] = { FName(TEXT("hand_l")), FName(TEXT("hand_r")) }, Clavicle[2] = { FName(TEXT("clavicle_l")), FName(TEXT("clavicle_r")) };
			for (const TObjectPtr<USkeletalMeshComponent>& M : Crew)
			{
				if (!M || !M->IsVisible() || M->GetBoneIndex(Pelvis) == INDEX_NONE) continue;
				auto At = [&](const FName& Bone) { return Root.InverseTransformPosition(M->GetBoneLocation(Bone, EBoneSpaces::WorldSpace)); };
				// (SK_Sailor, the crew on Low, on AI boats and in the headless tests, has pelvis, spine, chest: with neither
				// MetaHuman name its trunk was no flesh at all, and a loose sheet lay 4 cm into a sitter's hips:
				// SailingSim.Visual.SheetClearance, Bluebonnet.)
				static const FName SailorChest(TEXT("chest"));
				const FName& Chest = M->GetBoneIndex(Spine5) != INDEX_NONE ? Spine5 : M->GetBoneIndex(Spine3) != INDEX_NONE ? Spine3 : SailorChest;
				if (M->GetBoneIndex(Chest) != INDEX_NONE) Flesh.Add({ At(Pelvis), At(Chest), 10.f });
				// The small crew rig uses spine and chest in place of the numbered spine
				// chain. The lazy genoa sheet can slide over this sailor during a tack.
				if ((bWeekenderTackle || bCounterTackle) && M->GetBoneIndex(TEXT("spine")) != INDEX_NONE)
				{
					Flesh.Add({ At(Pelvis), At(TEXT("spine")), 10.f });
					if (M->GetBoneIndex(TEXT("chest")) != INDEX_NONE)
					{
						Flesh.Add({ At(TEXT("spine")), At(TEXT("chest")), 10.f });
						if (M->GetBoneIndex(TEXT("neck")) != INDEX_NONE && M->GetBoneIndex(TEXT("head")) != INDEX_NONE)
						{
							Flesh.Add({ At(TEXT("chest")), At(TEXT("neck")), 5.f });
							Flesh.Add({ At(TEXT("neck")), At(TEXT("head")), 9.f });
						}
					}
					for (const FName& Hip : Thigh)
						if (M->GetBoneIndex(Hip) != INDEX_NONE) Flesh.Add({ At(Pelvis), At(Hip), 7.f });
				}
				// A MetaHuman's trunk bone by bone, its neck, head and collarbones (RigClearance's flesh: a leaning back
				// bows off the pelvis-to-chest chord, and a lazy sheet laid over the chord went 2.8 cm into spine_02).
				{
					static const FName Chain[][2] = {
						{ FName(TEXT("pelvis")), FName(TEXT("spine_01")) }, { FName(TEXT("spine_01")), FName(TEXT("spine_02")) },
						{ FName(TEXT("spine_02")), FName(TEXT("spine_03")) }, { FName(TEXT("spine_03")), FName(TEXT("spine_04")) },
						{ FName(TEXT("spine_04")), FName(TEXT("spine_05")) }, { FName(TEXT("spine_05")), FName(TEXT("neck_01")) },
						{ FName(TEXT("neck_01")), FName(TEXT("neck_02")) }, { FName(TEXT("neck_02")), FName(TEXT("head")) },
						{ FName(TEXT("spine_05")), FName(TEXT("clavicle_l")) }, { FName(TEXT("spine_05")), FName(TEXT("clavicle_r")) },
						// SK_Sailor's (its own names; a MetaHuman has none of them but pelvis and head)
						{ FName(TEXT("pelvis")), FName(TEXT("spine")) }, { FName(TEXT("spine")), FName(TEXT("chest")) },
						{ FName(TEXT("chest")), FName(TEXT("neck")) }, { FName(TEXT("neck")), FName(TEXT("head")) } };
					static const float ChainR[] = { 10.f, 10.f, 10.f, 10.f, 10.f, 5.f, 5.f, 9.f, 5.f, 5.f, 10.f, 10.f, 5.f, 9.f };
					for (int32 Link = 0; Link < int32(UE_ARRAY_COUNT(ChainR)); ++Link)
					{
						if (M->GetBoneIndex(Chain[Link][0]) == INDEX_NONE || M->GetBoneIndex(Chain[Link][1]) == INDEX_NONE) continue;
						Flesh.Add({ At(Chain[Link][0]), At(Chain[Link][1]), ChainR[Link] });
					}
				}
				for (int32 Sd = 0; Sd < 2; ++Sd)
				{
					if (M->GetBoneIndex(Thigh[Sd]) == INDEX_NONE || M->GetBoneIndex(Calf[Sd]) == INDEX_NONE || M->GetBoneIndex(Foot[Sd]) == INDEX_NONE) continue;
					Flesh.Add({ At(Thigh[Sd]), At(Calf[Sd]), 7.f });
					Flesh.Add({ At(Calf[Sd]), At(Foot[Sd]), 4.5f });
				}
				// The arms too (a lazy sheet lifted over a knee met the forearm resting on it), except for a line held in
				// that hand.
				for (int32 Sd = 0; Sd < 2; ++Sd)
				{
					// (SK_Sailor's are forearm_ and shoulder_.)
					static const FName Forearm[2] = { FName(TEXT("forearm_l")), FName(TEXT("forearm_r")) }, Shoulder[2] = { FName(TEXT("shoulder_l")), FName(TEXT("shoulder_r")) };
					const FName& Lower = M->GetBoneIndex(LowerArm[Sd]) != INDEX_NONE ? LowerArm[Sd] : Forearm[Sd];
					const FName& Collar = M->GetBoneIndex(Clavicle[Sd]) != INDEX_NONE ? Clavicle[Sd] : Shoulder[Sd];
					if (M->GetBoneIndex(UpperArm[Sd]) == INDEX_NONE || M->GetBoneIndex(Lower) == INDEX_NONE || M->GetBoneIndex(HandBone[Sd]) == INDEX_NONE) continue;
					const FVector Hand = At(HandBone[Sd]);
					if (M->GetBoneIndex(Collar) != INDEX_NONE) Flesh.Add({ At(Collar), At(UpperArm[Sd]), 4.5f, Hand });
					Flesh.Add({ At(UpperArm[Sd]), At(Lower), 4.5f, Hand });
					Flesh.Add({ At(Lower), Hand, 3.5f, Hand });
				}
			}
		}
		// The lifelines (build_fleet.py lifelines(), as RigClearance has them): two wires at half and full height over the
		// deck at the stanchions, a hull's half beam less 5 cm out.
		const bool bLifelines = CrewHasLifelines(Cfg);
		const double LifelineHgt = Cfg.Hulls[0].SheerZ < 0.9 ? 60.0 : 68.0;
		// The Weekender lead runs almost parallel to the upper wire. Allow a rope
		// diameter for the rounded span to clear it as the sheet rolls to leeward.
		const double LifelineMargin = bWeekenderTackle ? 2. * JibSheetR : 0.5;
		// The flesh a line could touch (within its sag, the most a drape lifts and a hand's width of its chord; not the hand
		// that holds it), and whether it reaches the lifelines at all: the checks run for every ring and span.
		using FNearFlesh = TArray<const FFlesh*, TInlineAllocator<72>>;
		auto LineContext = [&](const FRigLine& L, const FVector& Sag, FNearFlesh& NearFlesh) -> bool
		{
			auto HeldBy = [&L](const FFlesh& F) { return FVector::DistSquared(F.Hand, L.A) < 625.0 || FVector::DistSquared(F.Hand, L.B) < 625.0; };
			NearFlesh.Reset();
			// During a tack the J's loose genoa sheet swings across the foredeck.
			// Crew near the swinging bight can be metres from the original chord.
			const bool bCrossing = bCounterTackle && bRopePhysics && FCString::Strcmp(L.Name, TEXT("lazy jib sheet")) == 0;
			const double Reach = Sag.Size() + L.RadiusCm + (bCrossing ? Cfg.Hulls[0].MaxHalfBeam * CmPerMeter : 60.);
			for (const FFlesh& F : Flesh)
			{
				if (F.Hand.X < 1e8 && HeldBy(F)) continue;
				const FVector Fm = 0.5f * (F.A + F.B);
				if (FVector::Dist(FMath::ClosestPointOnSegment(Fm, L.A, L.B), Fm) < Reach + F.R + 0.5f * FVector::Dist(F.A, F.B)) NearFlesh.Add(&F);
			}
			const double Beam0 = Cfg.Hulls[0].MaxHalfBeam * CmPerMeter, CY = Cfg.Hulls[0].CenterY * CmPerMeter;
			return bLifelines && FMath::Max(FMath::Abs(L.A.Y - CY), FMath::Abs(L.B.Y - CY)) + FMath::Abs(Sag.Y) > Beam0 * 0.5;
		};
		// Is a point in the boat, a sailor's flesh or a lifeline wire?
		auto BlockedFor = [&](const FRigLine& L, const FNearFlesh& NearFlesh, bool bReachesLifelines, const FVector& C) -> bool
		{
			if (CrewInsideBoat(Cfg, HullDepth, C / CmPerMeter, bModelTravelerBridge)) return true;
			for (const FFlesh* F : NearFlesh)
			{
				if (FVector::DistSquared(FMath::ClosestPointOnSegment(C, F->A, F->B), C) < FMath::Square(F->R + L.RadiusCm)) return true;
			}
			if (bReachesLifelines)
			{
				const double Fence = (Cfg.Hulls[0].DeckHalfBeam(C.X / CmPerMeter) - 0.05) * CmPerMeter;
				// (grown by LifelineMargin for the fine lay: its spans are checked every 0.9 cm, OverALifeline)
				const double WireClear = 1.0 + L.RadiusCm + (bFineRopes ? LifelineMargin : 0.0);
				if (FMath::Abs(FMath::Abs(C.Y - Cfg.Hulls[0].CenterY * CmPerMeter) - Fence) < WireClear)
				{
					const double Deck = CrewFloorZ(Cfg, C.X / CmPerMeter, FMath::Sign(C.Y) * (Fence - 5.0) / CmPerMeter, bModelTravelerBridge) * CmPerMeter;
					for (const double Wire : { 0.5 * LifelineHgt, LifelineHgt })
					{
						if (Deck > -1e6 && FMath::Abs(C.Z - (Deck + Wire)) < WireClear) return true;
					}
				}
			}
			return false;
		};
		// Rope physics (docs/rope-sim/, RopeLoose.h): the player's boat's slack ropes are loose ropes (they hang, swing with
		// the boat, fall on the deck and are hauled in), on Medium and up; -SailingNoRopeSim keeps the lay alone. The boat's
		// shape for them is baked on a worker when the boat changes; until it is there, the lay.
		Sailing::RopeSim::FLooseRopes* LooseRopes = nullptr;
		if (bRopePhysics)
		{
			if (!RopeLooseState.IsValid()) RopeLooseState = MakeShared<FRopeLooseState>();
			FRopeLooseState& RS = *RopeLooseState;
			// The boat put down again (ResetBoat: a start, a drill, the R key, another launch spot): her ropes start again from
			// the lay, and while her sails find their side a rope the wrong side of the mast goes straight back to its lay
			// (FLooseSettings::SettleSeconds, SailingSim.Visual.RopeSim.LooseSettle).
			RS.Ropes.Set.SettleSeconds = 3.0;
			if (bRopesStartAgain)
			{
				RS.Ropes.Reset();
				RS.FeltTime = -1.0;
			}
			if (RS.BoatType != int32(Cfg.Type) || RS.HullDepth != HullDepth || RS.bBridge != bModelTravelerBridge)
			{
				RS.BoatType = int32(Cfg.Type);
				RS.HullDepth = HullDepth;
				RS.bBridge = bModelTravelerBridge;
				RS.Field.Reset();
				RS.Ropes.Reset();
				// (the automation tests bake it there and then: the same ropes every run, whatever the machine's hurry)
				if (GIsAutomationTesting)
				{
					RS.Field = BakeRopeField(Cfg, HullDepth, bModelTravelerBridge);
					RS.bBaking = false;
				}
				else
				{
					TSharedPtr<FBoatConfig, ESPMode::ThreadSafe> BakeCfg = MakeShared<FBoatConfig, ESPMode::ThreadSafe>(Cfg);
					const bool bBakeBridge = bModelTravelerBridge;
					RS.Pending = Async(EAsyncExecution::ThreadPool, [BakeCfg, HullDepth, bBakeBridge]() { return BakeRopeField(*BakeCfg, HullDepth, bBakeBridge); });
					RS.bBaking = true;
				}
			}
			if (RS.bBaking && RS.Pending.IsReady())
			{
				RS.Field = RS.Pending.Get();
				RS.bBaking = false;
			}
			if (RS.Field.IsValid() && RS.Field->Valid())
			{
				// What the boat does to a rope aboard, in her own frame and in cm: gravity less her acceleration at her centre
				// of gravity (the crew's felt gravity, FCrewBalance), her turning, and the apparent wind (0.6 of it on deck).
				const FVector GravityB = BoatRoot->GetComponentTransform().InverseTransformVectorNoScale(FVector(0.0, 0.0, -9.81));
				Vec3 Felt = (Vec3(GravityB.X, GravityB.Y, GravityB.Z) - T.AccelBody) * CmPerMeter;
				const double FeltSize = Felt.Length();
				if (!(FeltSize < 3.0 * 981.0)) Felt = FeltSize > 0.0 && FMath::IsFinite(FeltSize) ? Felt * (3.0 * 981.0 / FeltSize) : Vec3(0.0, 0.0, -981.0);
				const double SinceFelt = RS.FeltTime >= 0.0 ? S.Time - RS.FeltTime : -1.0;
				if (SinceFelt < 0.0 || SinceFelt > 0.5) RS.Felt = Felt;
				else RS.Felt = RS.Felt + (Felt - RS.Felt) * (1.0 - FMath::Exp(-SinceFelt / 0.08));
				RS.FeltTime = S.Time;
				Sailing::RopeSim::FFrame RopeFrame;
				RopeFrame.Gravity = RS.Felt;
				RopeFrame.Origin = Boat.GetCenterOfGravity() * CmPerMeter;
				RopeFrame.AngularVel = S.AngularVelocity;
				RopeFrame.AngularAccel = T.AngularAccelBody;
				RopeFrame.Wind = Vec3(-FMath::Cos(T.ApparentWindAngle), -FMath::Sin(T.ApparentWindAngle), 0.0) * (0.6 * T.ApparentWindSpeed * CmPerMeter);
				// The round things aboard: the mast (the config's, as SailingSim.Visual.SheetClearance has it: from the sheer to
				// the masthead) and the crew's flesh as the lay has it. (The wires are too thin for a rope's points to find:
				// a loose sheet can cross a shroud, as the lay can.)
				RS.Round.clear();
				{
					Sailing::RopeSim::FCapsule Mast;
					Mast.A = Vec3(Cfg.MastX, 0.0, Cfg.Hulls[0].SheerZ) * CmPerMeter;
					Mast.B = Vec3(Cfg.MastX, 0.0, Cfg.MastheadZ) * CmPerMeter;
					// (RopeMastRadiusCm: a little further off than its skin. And it is a post: a rope the other side of it from its
					// lay is laid again, SailingSim.Visual.RopeSim.LooseCaught.)
					Mast.R = RopeMastRadiusCm(Cfg);
					Mast.bPost = true;
					RS.Round.push_back(Mast);
				}
				for (const FFlesh& F : Flesh)
				{
					Sailing::RopeSim::FCapsule Limb;
					Limb.A = ToVec3(F.A);
					Limb.B = ToVec3(F.B);
					Limb.R = F.R;
					Limb.bArm = F.Hand.X < 1e8;
					Limb.Hand = ToVec3(F.Hand);
					RS.Round.push_back(Limb);
				}
				RS.Ropes.Begin(S.Time, RopeFrame, RS.Field.Get(), &RS.Round);
				LooseRopes = &RS.Ropes;
			}
		}
		else RopeLooseState.Reset();
		bRopesStartAgain = false;
		if (bFineRopes)
		{
			LayFineRopes<FNearFlesh>(Ropes, DownD, [&](const FRigLine& L, const FVector& Sag, FNearFlesh& NearFlesh) { return LineContext(L, Sag, NearFlesh); },
				[&](const FRigLine& L, const FNearFlesh& NearFlesh, bool bReaches, const FVector& C) { return BlockedFor(L, NearFlesh, bReaches, C); },
				LooseRopes, FineRings, FineUStartCm, FinePrev);
		}
		if (LooseRopes)
		{
			LooseRopes->End();
			// (-SailingDebugRopeSim: what the loose ropes are doing, once a second or so)
			static SailingArgs::FCachedFlag DebugRopeSimArg(TEXT("SailingDebugRopeSim"));
			if (DebugRopeSimArg.Get() && GFrameCounter % 60 == 0)
			{
				UE_LOG(LogTemp, Log, TEXT("Rope sim: %d pieces, %d loose (%d awake), %d points, laid again by a fail-safe %d times (solver %d, stretched %d, mast %d), jumps %d, settled after a start %d"),
					LooseRopes->NumPieces(), LooseRopes->NumLoose(), LooseRopes->NumAwake(), LooseRopes->NumLoosePoints(), LooseRopes->Relays(), LooseRopes->RelaysBy(0),
					LooseRopes->RelaysBy(1), LooseRopes->RelaysBy(2), LooseRopes->Jumps(), LooseRopes->Settles());
			}
		}
		for (FRigLine& L : (bFineRopes ? NoLines : Ropes))
		{
			const FString What = L.Name;
			if (What == TEXT("vang")) continue;
			const FVector Sag = SagOf(L, DownD);
			FNearFlesh NearFlesh;
			const bool bReachesLifelines = LineContext(L, Sag, NearFlesh);
			auto Blocked = [&](const FVector& C) -> bool { return BlockedFor(L, NearFlesh, bReachesLifelines, C); };
			const double CY = Cfg.Hulls[0].CenterY * CmPerMeter;
			// How far up a point must go to be clear. Sheets start above the deck: from the top surface under it (deck, cabin top,
			// cockpit, net) even when the sag has carried the point right through a thin net, with room for the braid's
			// underside; then on up past what that surface doesn't hold (raised fittings, a sailor, a lifeline, a saloon).
			auto Under = [&](const FVector& C) -> float
			{
				const double Floor = CrewFloorZ(Cfg, C.X / CmPerMeter, C.Y / CmPerMeter, bModelTravelerBridge) * CmPerMeter;
				float Up = FMath::Max(0.f, float(Floor - C.Z) + L.RadiusCm + 0.1f);
				if (!Blocked(C + FVector(0.f, 0.f, Up))) return Up;
				const float Limit = Up + 150.f;
				do { Up += 2.f; } while (Up < Limit && Blocked(C + FVector(0.f, 0.f, Up)));
				return Up + L.RadiusCm;
			};
			for (int32 I = 0; I <= kLineSegments; ++I) L.Side[I] = FVector2f::ZeroVector;
			for (int32 I = 1; I < kLineSegments; ++I) L.Lift[I] = Under(LinePoint(L, Sag, I));
			// A sailor in the line's way (option A, Codex's choice on Dec 16): where the line's free sag, on the floor under it, passes through a
			// crew member's limb, its rings may step sideways (level, across the line) by as little as clears it, if that is
			// shorter than lifting it over. One side for the whole line, kept from frame to frame unless it can't clear (no
			// flicking from side to side through a tack). The boat, lifelines and the lift are as before; the fittings never move.
			FVector StepDir = FVector::ZeroVector;   // the chosen side, level across the line (zero: no step this frame)
			bool bClearOfCrew = true;                // the free line meets no sailor (only then is the kept side let go)
			auto InFlesh = [&](const FVector& P) {
				for (const FFlesh* F : NearFlesh)
					if (FVector::DistSquared(FMath::ClosestPointOnSegment(P, F->A, F->B), P) < FMath::Square(F->R + L.RadiusCm)) return true;
				return false; };
			auto FloorUp = [&](const FVector& C) {
				const double Floor = CrewFloorZ(Cfg, C.X / CmPerMeter, C.Y / CmPerMeter, bModelTravelerBridge) * CmPerMeter;
				return FMath::Max(0.f, float(Floor - C.Z) + L.RadiusCm + 0.1f); };
			constexpr float StepCapCm = 60.f;
			// How far a point must step along Dir to be clear on the floor there (-1: not within the cap).
			auto StepNeed = [&](const FVector& C, const FVector& Dir, float& OutLift) -> float {
				for (float D = 1.f; D <= StepCapCm; D += 1.f)
				{
					const FVector P = C + Dir * D;
					const float Up = FloorUp(P);
					if (Blocked(P + FVector(0.f, 0.f, Up))) continue;
					OutLift = Up + L.RadiusCm;
					return D;
				}
				return -1.f; };
			{
				FVector2f Dir(float(L.B.X - L.A.X), float(L.B.Y - L.A.Y));
				if (Dir.X < 0.f || (Dir.X == 0.f && Dir.Y < 0.f)) Dir = -Dir;
				const float DirLen = Dir.Size();
				if (DirLen > 1.f && NearFlesh.Num() > 0)
				{
					const FVector Perp(-Dir.Y / DirLen, Dir.X / DirLen, 0.f);
					// The side: what each costs over the free line's points in flesh (rings and the spans between them).
					float Total[2] = { 0.f, 0.f };
					int32 Hits = 0;
					for (int32 K = 1; K < 4 * kLineSegments; ++K)
					{
						const float Tk = float(K) / (4 * kLineSegments);
						const FVector C = L.A + (L.B - L.A) * Tk + Sag * (4.f * Tk * (1.f - Tk));
						if (!InFlesh(C + FVector(0.f, 0.f, FloorUp(C)))) continue;
						++Hits;
						for (int32 Sd = 0; Sd < 2; ++Sd)
						{
							float Lift = 0.f;
							const float D = StepNeed(C, Sd == 0 ? Perp : -Perp, Lift);
							Total[Sd] += D < 0.f ? 1e4f : D;
						}
					}
					bClearOfCrew = Hits == 0;
					if (Hits > 0 && FMath::Min(Total[0], Total[1]) < 1e4f)
					{
						// The side kept is a direction in her frame (the last step's), not a sign: a line whose ends swing past
						// athwartships turns its own across-direction over.
						FVector& KeptDir = ClassicSideKept.FindOrAdd(FString(L.Name), FVector::ZeroVector);
						int32 Sd = Total[0] <= Total[1] ? 0 : 1;
						// Kept until the line is clear of the crew: a cheaper side is no reason to jump across a body, and where
						// the kept side can't clear the line is lifted instead (no step this frame; the side stays).
						if (!KeptDir.IsZero()) Sd = FVector::DotProduct(Perp, KeptDir) >= 0.0 ? 0 : 1;
						if (Total[Sd] < 1e4f)
						{
							StepDir = Sd == 0 ? Perp : -Perp;
							KeptDir = StepDir;
						}
					}
				}
			}
			if (!StepDir.IsZero())
			{
				// The rings themselves first (a ring in a limb is otherwise lifted over it by Under).
				for (int32 I = 1; I < kLineSegments; ++I)
				{
					const FVector C = LinePoint(L, Sag, I) - FVector(0.f, 0.f, L.Lift[I]);
					if (!InFlesh(C + FVector(0.f, 0.f, FloorUp(C)))) continue;
					float Lift = 0.f;
					const float D = StepNeed(C, StepDir, Lift);
					if (D < 0.f || FMath::Sqrt(FMath::Square(D) + FMath::Square(Lift)) >= L.Lift[I]) continue;
					L.Side[I] = FVector2f(float(StepDir.X * D), float(StepDir.Y * D));
					L.Lift[I] = Lift;
				}
			}
			BridgeSupports(L);
			const float SpanLength = FVector::Dist(L.A, L.B) / kLineSegments;
			// Then the drawn spans themselves: two clear rings can straddle a coaming or a cabin top's corner. Each span is
			// probed every 1.5 cm or so, plus where it crosses a lifeline's plane (a 3 cm wire can fall between probes), and
			// its deepest contact is cleared in one step (stopping at the first hit spent every pass on the slope before a
			// corner). Bridged again after each pass, in case the lift met something higher.
			// A fitting can sit inside the boat's stand-in shape (a traveller car on its bridge, a clew by the cabin side): the
			// points of an end span near it are buried by the fitting's own depth, which no lift of the free ring can clear, only
			// multiply by 1/Q (the J/22's mainsheet went 1.6 m up off its traveller). An end span clears what the fitting
			// itself doesn't need: its share of the fitting's depth is taken off each point's need.
			const float EndNeed[2] = { Under(L.A), Under(L.B) };
			for (int32 Pass = 0; Pass < 6; ++Pass)
			{
				bool bLifted = false;
				for (int32 I = 0; I < kLineSegments; ++I)
				{
					const FVector P0 = LinePoint(L, Sag, I), P1 = LinePoint(L, Sag, I + 1);
					const int32 Steps = FMath::Clamp(FMath::CeilToInt(FVector::Dist2D(P0, P1) / 1.5), 4, 80);
					double Cross = -1.0;
					if (bReachesLifelines)
					{
						// Each end against the fence where it is (the beam narrows aft).
						const double Y0 = FMath::Abs(P0.Y - CY) - (Cfg.Hulls[0].DeckHalfBeam(P0.X / CmPerMeter) - 0.05) * CmPerMeter;
						const double Y1 = FMath::Abs(P1.Y - CY) - (Cfg.Hulls[0].DeckHalfBeam(P1.X / CmPerMeter) - 0.05) * CmPerMeter;
						if (Y0 * Y1 < 0.0) Cross = FMath::Clamp(Y0 / (Y0 - Y1), 0.02, 0.98);
					}
					float Raise = 0.f, SideRaise = 0.f;
					for (int32 J = Cross > 0.0 ? 0 : 1; J < Steps; ++J)
					{
						const float Q = J == 0 ? float(Cross) : float(J) / Steps;
						// A clew or a hand can sit inside the boat's stand-in shape: clearing it right at a fixed end would
						// multiply a small correction by 1/Q. The last 6 cm at each fitting are left.
						if (FMath::Min(I + Q, kLineSegments - I - Q) * SpanLength < 6.f) continue;
						const float Shared = I == 0 ? (1.f - Q) * EndNeed[0] : I + 1 == kLineSegments ? Q * EndNeed[1] : 0.f;
						const float Need = FMath::Max(0.f, Under(FMath::Lerp(P0, P1, Q)) - Shared);
						const float Weight = I == 0 ? Q : I + 1 == kLineSegments ? 1.f - Q : 1.f;
						if (bRecordRigLines && Need / Weight > 30.f && Need / Weight > Raise)
						{
							// What is in the way at the point (the boat, a limb: its ends and radius, and whether its hand is near the line).
							const FVector Pt = FMath::Lerp(P0, P1, Q);
							FString Blocker = CrewInsideBoat(Cfg, HullDepth, Pt / CmPerMeter, bModelTravelerBridge) ? TEXT("boat") : TEXT("");
							for (const FFlesh* F : NearFlesh)
							{
								if (FVector::DistSquared(FMath::ClosestPointOnSegment(Pt, F->A, F->B), Pt) < FMath::Square(F->R + L.RadiusCm))
									Blocker += FString::Printf(TEXT(" limb r%.1f (%.0f, %.0f, %.0f)-(%.0f, %.0f, %.0f)%s"), F->R, F->A.X, F->A.Y, F->A.Z, F->B.X, F->B.Y, F->B.Z,
										F->Hand.X < 1e8 ? *FString::Printf(TEXT(" hand %.0f cm from the line's end"), FMath::Min(FVector::Dist(F->Hand, L.A), FVector::Dist(F->Hand, L.B))) : TEXT(""));
							}
							UE_LOG(LogSailing, Log, TEXT("Classic lay: %s span %d pass %d at %.2f needs %.0f cm (x%.1f), ends %.0f/%.0f cm, at (%.0f, %.0f, %.0f): %s"), L.Name, I, Pass,
								Q, Need, 1.f / Weight, EndNeed[0], EndNeed[1], Pt.X, Pt.Y, Pt.Z, Blocker.IsEmpty() ? TEXT("a lifeline") : *Blocker);
						}
						// A limb in the span's way: a step aside, if shorter (option A above).
						if (Need > 0.f && !StepDir.IsZero())
						{
							const FVector Pt = FMath::Lerp(P0, P1, Q);
							if (InFlesh(Pt + FVector(0.f, 0.f, FloorUp(Pt))))
							{
								float Lift = 0.f;
								const float D = StepNeed(Pt, StepDir, Lift);
								if (D > 0.f && D < Need)
								{
									SideRaise = FMath::Max(SideRaise, D / Weight);
									continue;
								}
							}
						}
						Raise = FMath::Max(Raise, Need / Weight);
					}
					if (SideRaise > 0.001f)
					{
						for (const int32 R : { I, I + 1 })
						{
							if (R <= 0 || R >= kLineSegments) continue;
							const FVector2f Add(float(StepDir.X * SideRaise), float(StepDir.Y * SideRaise));
							L.Side[R] = (L.Side[R] + Add).GetClampedToMaxSize(StepCapCm);
						}
						bLifted = true;
					}
					if (Raise <= 0.001f) continue;
					if (I > 0) L.Lift[I] += Raise;
					if (I + 1 < kLineSegments) L.Lift[I + 1] += Raise;
					bLifted = true;
				}
				if (!bLifted) break;
				BridgeSupports(L);
			}
			// Each step is then cut to what its spans need: the passes add a span's whole need to both its rings, pass after
			// pass, and the lifts may since have carried a ring over what it stepped round. The smallest share of the step
			// (to a twentieth) whose spans are clear of the crew and meet nothing of the boat the full step's didn't.
			for (int32 I = 1; I < kLineSegments; ++I)
			{
				if (L.Side[I].IsZero()) continue;
				const FVector2f Was = L.Side[I];
				auto SpanHits = [&](int32 Sp, int32 J, int32 Steps, bool& bBoat) {
					const FVector Pt = FMath::Lerp(LinePoint(L, Sag, Sp), LinePoint(L, Sag, Sp + 1), float(J) / Steps);
					bBoat = Blocked(Pt);
					return InFlesh(Pt); };
				// What the full step meets (the boat at a fitting, say), by probe.
				TArray<bool, TInlineAllocator<160>> WasBlocked;
				for (int32 Sp = I - 1; Sp <= I; ++Sp)
				{
					const int32 Steps = FMath::Clamp(FMath::CeilToInt(FVector::Dist(LinePoint(L, Sag, Sp), LinePoint(L, Sag, Sp + 1)) / 1.5), 4, 80);
					for (int32 J = 1; J < Steps; ++J) { bool bBoat = false; SpanHits(Sp, J, Steps, bBoat); WasBlocked.Add(bBoat); }
				}
				auto ClearAt = [&](float Share) {
					L.Side[I] = Was * Share;
					int32 Probe = 0;
					for (int32 Sp = I - 1; Sp <= I; ++Sp)
					{
						const int32 Steps = FMath::Clamp(FMath::CeilToInt(FVector::Dist(LinePoint(L, Sag, Sp), LinePoint(L, Sag, Sp + 1)) / 1.5), 4, 80);
						for (int32 J = 1; J < Steps; ++J, ++Probe)
						{
							bool bBoat = false;
							if (SpanHits(Sp, J, Steps, bBoat)) return false;
							if (bBoat && !(WasBlocked.IsValidIndex(Probe) && WasBlocked[Probe])) return false;
						}
					}
					return true; };
				float Lo = 0.f, Hi = 1.f;
				if (ClearAt(0.f)) Hi = 0.f;
				else if (!ClearAt(1.f)) Hi = 1.f;   // (no share clears it: the full step, as the passes left it)
				else
					for (int32 It = 0; It < 5; ++It) { const float Mid = 0.5f * (Lo + Hi); (ClearAt(Mid) ? Hi : Lo) = Mid; }
				L.Side[I] = Was * Hi;
			}
			// The side is let go only once the free line meets no sailor: the next one in its way is met from whichever side
			// is nearer, starting from no step (a change of side never jumps across a body).
			if (bClearOfCrew) if (FVector* Kept = ClassicSideKept.Find(FString(L.Name))) *Kept = FVector::ZeroVector;
		}
	}

	// Rig clearance: the wires the sails can't pass through (FSailCloth::KeepClear): the shrouds, the spreaders (the mast
	// model draws them: from the mast at the tip's height out to the tip) and a trapeze wire.
	SailObstacles.Reset();
	for (const FRigLine& L : Wires)
	{
		const FString What = L.Name;
		if (!What.Contains(TEXT("shroud")) && What != TEXT("trapeze wire")) continue;
		// Along its sag (a leeward shroud goes slack in a breeze and bows out): four straight pieces.
		const FVector Sag = SagOf(L, BoatRoot->GetComponentTransform().InverseTransformVectorNoScale(FVector(0.f, 0.f, -1.f)));
		auto At = [&](float T) { return L.A + (L.B - L.A) * T + Sag * (4.f * T * (1.f - T)); };
		for (int32 K = 0; K < 4; ++K) SailObstacles.Add({ At(K / 4.f), At((K + 1) / 4.f), L.RadiusCm, K == 0 ? 12.f : 0.f, K == 3 ? 12.f : 0.f });
	}
	const int32 NumWireObstacles = SailObstacles.Num();
	// pc/hobie-jib-shroud: FSailCloth keeps a jib outside the wires it meets, an overlapping genoa's way. The Hobie 16's jib
	// sheets to cars on her trampoline, well inside her shrouds (class photos): pushed outward it lay through the leeward
	// shroud. Her jib keeps clear of nothing; its own shape stays inside them.
	bJibInsideShrouds = Boat.GetConfig().Type == EBoatType::Hobie16;
	JibSailObstacles.Reset();
	if (Has(ModelMast, TEXT("SpreaderTip_S")) && Has(ModelMast, TEXT("MastBase")) && Has(ModelMast, TEXT("Hounds")))
	{
		const FVector Base = RigPoint(ModelMast, TEXT("MastBase")), Head = RigPoint(ModelMast, TEXT("Hounds"));
		for (const TCHAR* Tip : { TEXT("SpreaderTip_S"), TEXT("SpreaderTip_P") })
		{
			const FVector P = RigPoint(ModelMast, Tip);
			const FVector Root = FMath::Lerp(Base, Head, FMath::Clamp((P.Z - Base.Z) / FMath::Max(Head.Z - Base.Z, 1.0), 0.0, 1.0));
			SailObstacles.Add({ Root, P, 1.5f });
		}
	}
	if (bRecordRigLines)
	{
		// For the rig clearance test: each line as built (before the on-screen minimum width), named by what it is.
		const FVector DownRec = BoatRoot->GetComponentTransform().InverseTransformVectorNoScale(FVector(0.f, 0.f, -1.f));
		RigLineSamples.Reset();
		for (const TArray<FRigLine>* Lines : { &Wires, &Ropes })
		{
			for (int32 K = 0; K < Lines->Num(); ++K)
			{
				const FRigLine& L = (*Lines)[K];
				const bool bFine = bFineRopes && Lines == &Ropes && FineRings.IsValidIndex(K) && FineRings[K].size() >= 2;
				FRigLineSample& Rec = RigLineSamples.Add_GetRef({ L.A, L.B, SagOf(L, DownRec), L.RadiusCm, L.Name });
				if (!bFine)
				{
					for (int32 I = 0; I <= kLineSegments; ++I) Rec.Points.Add(LinePoint(L, Rec.Sag, I));
					continue;
				}
				// Laid rings: resampled evenly by length (the test reads a point by its index's share of the line).
				const std::vector<Vec3>& Laid = FineRings[K];
				Rec.A = ToFVector(Laid.front());
				Rec.B = ToFVector(Laid.back());
				const double Total = RopeLay::Length(Laid);
				constexpr int32 kRecPoints = 192;
				size_t Seg = 0;
				double SegStart = 0.0;
				for (int32 I = 0; I <= kRecPoints; ++I)
				{
					const double At = Total * I / kRecPoints;
					while (Seg + 2 < Laid.size() && SegStart + (Laid[Seg + 1] - Laid[Seg]).Length() < At) { SegStart += (Laid[Seg + 1] - Laid[Seg]).Length(); ++Seg; }
					const double SegLen = (Laid[Seg + 1] - Laid[Seg]).Length();
					const double F = SegLen > 1e-9 ? FMath::Clamp((At - SegStart) / SegLen, 0.0, 1.0) : 0.0;
					Rec.Points.Add(ToFVector(Laid[Seg] + (Laid[Seg + 1] - Laid[Seg]) * F));
				}
			}
		}
		for (int32 K = NumWireObstacles; K < SailObstacles.Num(); ++K)
		{
			FRigLineSample& Rec = RigLineSamples.Add_GetRef({ SailObstacles[K].A, SailObstacles[K].B, FVector::ZeroVector, SailObstacles[K].RadiusCm, TEXT("spreader") });
			Rec.Points = { Rec.A, Rec.B };
		}
	}

	// pc/rig-lines (docs/rig-lines): each ring of a line is drawn at least kMinLinePx (1.2 px) across at its own distance
	// from the camera (RingRadius), so every row of a far shroud lands on a pixel centre and it stays an unbroken line under
	// TSR/TAA. Boat fidelity 4 widened a whole line to 0.8 px at its middle's distance: the far end fell under it and broke
	// up, the near end drew fat. (#312 did this in the materials by world position offset; docs/gelcoat-rt moved it back
	// here: WPO cost the Mac's base pass half a millisecond at helm eye.) The braid keeps its true scale. -SailingNoMinLineWidth.
	static SailingArgs::FCachedFlag NoMinWidthArg(TEXT("SailingNoMinLineWidth"));
	FLineWidening Widen;
	const APlayerController* ViewPC = GetWorld()->GetFirstPlayerController();
	if (!NoMinWidthArg.Get() && ViewPC && ViewPC->PlayerCameraManager && GEngine && GEngine->GameViewport)
	{
		FVector2D ViewSize;
		GEngine->GameViewport->GetViewportSize(ViewSize);
		Widen.PxAngle = 2.f * FMath::Tan(FMath::DegreesToRadians(ViewPC->PlayerCameraManager->GetFOVAngle() * 0.5f)) / FMath::Max(ViewSize.X, 1.0);
		Widen.Eye = BoatRoot->GetComponentTransform().InverseTransformPosition(ViewPC->PlayerCameraManager->GetCameraLocation());
		Widen.bOn = true;
	}

	// Gravity in the boat frame (the boat heels and pitches).
	const FVector Down = BoatRoot->GetComponentTransform().InverseTransformVectorNoScale(FVector(0.f, 0.f, -1.f));
	// Three sets: the wires (mesh section 0), the ropes (1) and, on the player's boat, the knots in them (3; 2 is the coils).
	// The knots are a set of their own (rope realism 2, #649): drawn in the ropes' section, every rope's upload carried their
	// rings too, and a stopper lying on deck never moves. A knot is rigid, so it waits for its fitting to move 1.5 mm (the
	// jib's clew stirs with the cloth every frame; the live sheet still starts at the knot's exit).
	for (int32 Set = 0; Set < 3; ++Set)
	{
		const int32 Section = Set < 2 ? Set : 3;
		// Boat skins: this boat's rope colours on her rope sections; the wire section (0) keeps its own look.
		GSkinRopeColumns = Section != 0 ? SkinRopeColumns : nullptr;
		const TArray<FRigLine>& Lines = Set == 0 ? Wires : Ropes;
		// A section none of whose lines moved more than half a millimetre (ends, sag or radius) since its last upload, and none of
		// whose rings stepped its on-screen widening, is left as it is: the standing rig at rest, a sheet made fast.
		const bool bFineSection = Set >= 1 && bFineRopes && FineRings.Num() == Lines.Num();
		if (Set == 2 && !bFineSection) continue;
		// (the fine ropes' lines in this set: a knot's rings are its baked path, bPathRings)
		auto InSet = [&](int32 K) { return !bFineSection || Lines[K].bPathRings == (Set == 2); };
		TArray<FVector> Keys;
		// (the classic lay: a moving contact can lift any inner ring with both fittings still, so every ring's lift is a key)
		constexpr int32 KeysPerLine = 4 + (kLineSegments - 1 + 2) / 3;
		Keys.Reserve(Lines.Num() * (bFineSection ? kRopeRings + 2 : KeysPerLine));
		for (int32 K = 0; bFineSection && K < Lines.Num(); ++K)
		{
			if (!InSet(K)) continue;
			// Rope lay: every ring (a lift confined to a few of them, a tail over a moving knee, must still upload), its
			// widening steps and where its braid starts (trimming scrolls it).
			const std::vector<Vec3>& Laid = FineRings[K];
			int32 Steps = 0;
			for (const Vec3& P : Laid) { RingRadius(Lines[K].RadiusCm, ToFVector(P), Widen, &Steps); Keys.Add(ToFVector(P)); }
			Keys.Add(FVector(float(Steps), float(FineUStartCm[K]), 0.f));
		}
		for (const FRigLine& L : (bFineSection ? NoLines : Lines))
		{
			const FVector Sag = SagOf(L, Down);
			int32 Steps = 0;
			for (int32 I = 0; I <= kLineSegments; ++I) RingRadius(L.RadiusCm, LinePoint(L, Sag, I), Widen, &Steps);
			Keys.Append({ L.A, L.B, Sag, FVector(L.RadiusCm, float(Steps), 0.f) });
			for (int32 I = 1; I < kLineSegments; I += 3)
			{
				Keys.Emplace(L.Lift[I], L.Lift[FMath::Min(I + 1, kLineSegments)], L.Lift[FMath::Min(I + 2, kLineSegments)]);
			}
			for (int32 I = 1; I < kLineSegments; ++I)
			{
				if (!L.Side[I].IsZero()) Keys.Emplace(float(I), L.Side[I].X, L.Side[I].Y);
			}
		}
		// Its layout (each line's look and ring count): when it changes (a tack moves the working side's lines), the
		// triangles and colours, sent only at a build, are built again.
		TArray<uint32> Layout;
		Layout.Reserve(Lines.Num());
		for (int32 K = 0; K < Lines.Num(); ++K)
		{
			if (InSet(K)) Layout.Add(uint32(Lines[K].Look) | (uint32(bFineSection ? FineRings[K].size() : size_t(kLineSegments + 1)) << 8)
				| (Lines[K].bWhipTail ? 0x80000000u : 0u));
		}
		if (Set == 2 && Layout.Num() == 0) continue;   // (a boat with no knots)
		const bool bBuild = !bRigLinesBuilt || Layout != RigLineLayout[Set] || RigLines->GetNumSections() <= Section;
		TArray<FVector>& Last = RigLineKeys[Set];
		bool bMoved = bBuild || Last.Num() != Keys.Num();
		const float Still = Set == 2 ? 0.15f : 0.05f;
		for (int32 K = 0; !bMoved && K < Keys.Num(); ++K) bMoved = FVector::DistSquared(Keys[K], Last[K]) > Still * Still;
		if (!bMoved) continue;
		Last = MoveTemp(Keys);
		RigLineLayout[Set] = MoveTemp(Layout);
		FTubeStreams Out;
		// Reserved up front, and no colours after the build: the per-frame update converted every vertex's linear colour
		// to sRGB and doubled the rig lines' game-thread time (0.65 -> 1.4 ms on the PC).
		int32 NumVerts = Lines.Num() * (kLineSegments + 1) * (kLineSides + 1);
		if (bFineSection)
		{
			NumVerts = 0;
			for (int32 K = 0; K < Lines.Num(); ++K) if (InSet(K)) NumVerts += RopeRingCount(Lines[K]) * (kRopeSides + 1)
				+ (Lines[K].bWhipTail ? kWhipVerts : 0);
		}
		Out.Verts.Reserve(NumVerts); Out.Normals.Reserve(NumVerts); Out.UV0.Reserve(NumVerts); Out.Tangents.Reserve(NumVerts);
		if (bBuild) Out.Colors.Reserve(NumVerts);
		TArray<FRopeFrame> Frames;
		if (bFineSection) Frames.SetNum(Lines.Num());
		for (int32 K = 0; K < Lines.Num(); ++K)
		{
			if (!InSet(K)) continue;
			if (bFineSection)
			{
				// (lines are in rig order, a chain's lines one after another: the previous one's frame is already there; a line
				// running on from a line in the other set starts a frame of its own, the same every frame)
				FRopeFrame Frame = FinePrev.IsValidIndex(K) && FinePrev[K] != INDEX_NONE && FinePrev[K] < K ? Frames[FinePrev[K]] : FRopeFrame{};
				AppendRingTube(FineRings[K], Lines[K].RadiusCm, FineUStartCm[K], 5.f, Lines[K].Look, Widen, Out, bBuild, Lines[K].bWhipTail, &Frame);
				Frames[K] = Frame;
			}
			else
			{
				AppendTube(Lines[K], Last[KeysPerLine * K + 2], Section == 0 ? 11.f : 5.f, Widen, Out, bBuild);
			}
		}
		// (never an update of a different size: rebuilt whole, which no rig should need)
		const FProcMeshSection* Built = !bBuild ? RigLines->GetProcMeshSection(Section) : nullptr;
		if (Built && Built->ProcVertexBuffer.Num() != Out.Verts.Num())
		{
			ensureMsgf(false, TEXT("Rig line section %d changed size (%d -> %d vertices)"), Section, Built->ProcVertexBuffer.Num(), Out.Verts.Num());
			Out = FTubeStreams();
			for (int32 K = 0; K < Lines.Num(); ++K)
			{
				if (!InSet(K)) continue;
				if (bFineSection) AppendRingTube(FineRings[K], Lines[K].RadiusCm, FineUStartCm[K], 5.f, Lines[K].Look, Widen, Out, true, Lines[K].bWhipTail);
				else AppendTube(Lines[K], Last[KeysPerLine * K + 2], Section == 0 ? 11.f : 5.f, Widen, Out, true);
			}
			RigLines->CreateMeshSection_LinearColor(Section, Out.Verts, Out.Tris, Out.Normals, Out.UV0, Out.Colors, Out.Tangents, false);
			continue;
		}
		if (bBuild)
		{
			RigLines->CreateMeshSection_LinearColor(Section, Out.Verts, Out.Tris, Out.Normals, Out.UV0, Out.Colors, Out.Tangents, false);
			RigLines->SetMaterial(Section, Set == 0 ? WireMaterial.Get() : RopeMaterial.Get());
		}
		else
		{
			RigLines->UpdateMeshSection_LinearColor(Section, Out.Verts, Out.Normals, Out.UV0, Out.Colors, Out.Tangents);
		}
	}
	// Boat fidelity 4: the hero J/22's coiled tails (J22CoilData.inl), lying where bake_j22_hero.py baked their shadows into
	// the deck: built once into their own section (they never move in the boat frame). -SailingNoCoils leaves them out.
	static SailingArgs::FCachedFlag NoCoilsArg(TEXT("SailingNoCoils"));
	if (!bRigLinesBuilt && !bTrafficBoat && !bGhost && !NoCoilsArg.Get() && ModelHull && ModelHull->GetStaticMesh()
		&& ModelHull->GetStaticMesh()->GetName() == TEXT("SM_J22H_Hull"))
	{
		GSkinRopeColumns = SkinRopeColumns; // the coils are the sheets' tails
		FTubeStreams Out;
		TArray<FVector> Pts;
		for (const FJ22Coil& Coil : GJ22Coils)
		{
			Pts.Reset();
			for (int32 I = 0; I < Coil.Count; ++I)
			{
				const float* Q = GJ22CoilPoints[Coil.First + I];
				Pts.Add(FVector(Q[0], Q[1], Q[2]));
			}
			AppendPolyTube(Pts, Coil.RadiusCm, Coil.Look, Out);
		}
		RigLines->CreateMeshSection_LinearColor(2, Out.Verts, Out.Tris, Out.Normals, Out.UV0, Out.Colors, Out.Tangents, false);
		RigLines->SetMaterial(2, RopeMaterial.Get());
	}
	GSkinRopeColumns = nullptr;
	bRigLinesBuilt = true;
}

namespace DeckRunoffLocal
{
	// Deck wash and runoff (DeckRunoff.h). 0 keeps the green water's wash alone, draining level, with no runoff drops.
	int32 GDeckRunoff = 1;
	FAutoConsoleVariableRef CVarDeckRunoff(TEXT("sailing.DeckRunoff"), GDeckRunoff,
		TEXT("Deck wash and runoff (1 on, 0 off): hard slams throw a sheet over the foredeck, water aboard drains to the low rail faster with heel and pours off it and out of the transom."));
	bool On()
	{
		static SailingArgs::FCachedFlag ClassicArg(TEXT("SailingClassicDeckRunoff"));
		return GDeckRunoff != 0 && !ClassicArg.Get();
	}
}

void ASailboatPawn::UpdateDrips(float DeltaSeconds)
{
	// Rain deck (docs/rain-deck): drips. While the boat is wet (the deck's wetness: rain and spray) and slow, water gathers on
	// the boom's underside and the sheer and drops off: a few drips a second, falling under gravity, the boom's onto the
	// cockpit, the sheer's into the sea. Drawn as M_Spray quads (smooth, Grain 0) on an instanced plane, stretched along
	// their fall. Player's boat, High and Ultra. -SailingNoDrips.
	constexpr int32 kPool = 96;        // (the rain's drips keep to 48 of them; deck runoff takes the rest)
	constexpr int32 kRainDrips = 48;
	static SailingArgs::FCachedFlag NoDripsArg(TEXT("SailingNoDrips"));
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);
	const float Speed = float(Boat.GetTelemetry().SpeedThroughWater);
	const bool bOn = !NoDripsArg.Get() && USailingSettings::Get()->Quality >= ESailingQuality::High && Boat.GetConfig().Hulls.size() > 0;
	if (!bOn && !Drips) return;
	if (!Drips)
	{
		UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
		UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_Spray.M_Spray"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Plane || !Mat) return;
		Drips = NewObject<UInstancedStaticMeshComponent>(this);
		Drips->SetupAttachment(GetRootComponent());
		Drips->SetMobility(EComponentMobility::Movable);
		Drips->SetUsingAbsoluteLocation(true);
		Drips->SetUsingAbsoluteRotation(true);
		Drips->SetUsingAbsoluteScale(true);
		Drips->SetWorldTransform(FTransform::Identity);
		Drips->SetStaticMesh(Plane);
		Drips->SetMaterial(0, Mat);
		Drips->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Drips->SetCastShadow(false);
		Drips->bAffectDistanceFieldLighting = false;
		Drips->NumCustomDataFloats = 3;   // M_Spray: opacity, grain, seed
		Drips->RegisterComponent();
		TArray<FTransform> Hidden;
		Hidden.Init(FTransform(FQuat::Identity, GetActorLocation(), FVector::ZeroVector), kPool);
		Drips->AddInstances(Hidden, false, true);
	}
	// Spawn: the rate follows the wetness, and eases off under way (past 3.5 m/s the water runs aft instead of dripping).
	const float Wet = FMath::Max(DeckWetness, 0.5f * FMath::Clamp(float(GetWorld()->GetAuthGameMode<ASailingGameMode>() ? GetWorld()->GetAuthGameMode<ASailingGameMode>()->GetWeatherState().Rain : 0.0), 0.f, 1.f));
	const float Rate = bOn ? 10.f * FMath::Clamp((Wet - 0.1f) / 0.5f, 0.f, 1.f) * FMath::Clamp((3.5f - Speed) / 2.f, 0.f, 1.f) : 0.f;
	DripClock += Rate * Dt;
	const FHullShape& Hull = Boat.GetConfig().Hulls[0];
	while (DripClock >= 1.f && DripList.Num() < kRainDrips)
	{
		DripClock -= 1.f;
		FDrip D;
		D.Seed = FMath::FRand();
		D.V = FVector::ZeroVector;
		if (ModelBoom && ModelBoom->GetStaticMesh() && FMath::FRand() < 0.5f)
		{
			// Along the boom's underside, its own frame (the boom swings and lifts with the sheet).
			const FBox B = ModelBoom->GetStaticMesh()->GetBoundingBox();
			const FVector Local(FMath::Lerp(B.Min.X, B.Max.X, FMath::FRandRange(0.1f, 0.95f)), FMath::FRandRange(-0.3f, 0.3f) * B.GetExtent().Y, B.Min.Z);
			D.P = ModelBoom->GetComponentTransform().TransformPosition(Local);
			D.KillZ = float(D.P.Z - 95.f);                                       // the cockpit sole, about
		}
		else
		{
			// Off the sheer, either side, into the sea.
			const double X = FMath::Lerp(Hull.SternX, Hull.BowX, double(FMath::FRandRange(0.1f, 0.85f)));
			const double S = FMath::FRand() < 0.5f ? -1.0 : 1.0;
			const Vec3 W = DrawnBodyToWorld(Vec3(X, Hull.CenterY + S * (Hull.DeckHalfBeam(X) + 0.01), Hull.SheerHeight(X)));
			D.P = SailingFrame::ToWorld(GetWorld(), W.X, W.Y, 0.0);
			D.P.Z = WaterSurfaceZ + W.Z * CmPerMeter;
			D.KillZ = float(WaterSurfaceZ - 20.0);
		}
		DripList.Add(D);
	}
	if (DripClock >= 1.f) DripClock = 0.f;
	// Deck runoff (DeckRunoff.h): while a sheet drains, it pours off the low rail (thrown out a little, carried with her) and
	// out through the transom, at any speed: bigger drops than the rain's, many a second.
	if (bOn && DeckRunoffLocal::On() && WashLevel > 0.f)
	{
		const float Heel = float(Boat.GetTelemetry().Heel);
		const Vec3 BV = Boat.GetState().Velocity;
		const FVector BoatV(BV.X * CmPerMeter, BV.Y * CmPerMeter, 0.0);
		RunoffClock += SailingDeckRunoff::RunoffRate(WashLevel) * Dt;
		while (RunoffClock >= 1.f && DripList.Num() < kPool)
		{
			RunoffClock -= 1.f;
			FDrip D;
			D.Seed = FMath::FRand();
			D.Size = FMath::FRandRange(0.02f, 0.035f);
			if (FMath::FRand() < SailingDeckRunoff::RailShare(Heel))
			{
				const double X = FMath::Lerp(Hull.SternX, Hull.BowX, double(FMath::FRandRange(0.15f, 0.75f)));
				const double S = double(SailingDeckRunoff::LowSide(Heel));
				const Vec3 W = DrawnBodyToWorld(Vec3(X, Hull.CenterY + S * (Hull.DeckHalfBeam(X) + 0.02), Hull.SheerHeight(X)));
				const Vec3 In = DrawnBodyToWorld(Vec3(X, Hull.CenterY, Hull.SheerHeight(X)));
				const FVector Out = FVector(W.X - In.X, W.Y - In.Y, 0.0).GetSafeNormal();
				D.P = SailingFrame::ToWorld(GetWorld(), W.X, W.Y, 0.0);
				D.P.Z = WaterSurfaceZ + W.Z * CmPerMeter;
				D.V = BoatV + Out * FMath::FRandRange(30.f, 110.f) + FVector(0, 0, FMath::FRandRange(-20.f, 10.f));
			}
			else
			{
				// Out of the cockpit drains: low on the transom, across its middle, falling aft.
				const double Y = Hull.CenterY + double(FMath::FRandRange(-0.6f, 0.6f)) * Hull.DeckHalfBeam(Hull.SternX);
				const Vec3 W = DrawnBodyToWorld(Vec3(Hull.SternX - 0.02, Y, 0.45 * Hull.SheerHeight(Hull.SternX)));
				const Vec3 Fwd = DrawnBodyToWorld(Vec3(Hull.SternX + 1.0, Y, 0.45 * Hull.SheerHeight(Hull.SternX)));
				const FVector Aft = FVector(W.X - Fwd.X, W.Y - Fwd.Y, 0.0).GetSafeNormal();
				D.P = SailingFrame::ToWorld(GetWorld(), W.X, W.Y, 0.0);
				D.P.Z = WaterSurfaceZ + W.Z * CmPerMeter;
				D.V = BoatV + Aft * FMath::FRandRange(40.f, 90.f);
			}
			D.KillZ = float(WaterSurfaceZ - 20.0);
			DripList.Add(D);
		}
		if (RunoffClock >= 1.f) RunoffClock = 0.f;
	}
	else
	{
		RunoffClock = 0.f;
	}
	// Fall, and draw: each drip a 15 mm smooth quad facing the camera, stretched along its fall by the exposure.
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Cam = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : GetActorLocation();
	TArray<FTransform> Xf;
	Xf.SetNumUninitialized(kPool);
	float Data[3];
	for (int32 I = DripList.Num() - 1; I >= 0; --I)
	{
		FDrip& D = DripList[I];
		D.V.Z -= 981.f * Dt;
		D.P += D.V * Dt;
		if (D.P.Z < D.KillZ) DripList.RemoveAtSwap(I);
	}
	for (int32 I = 0; I < kPool; ++I)
	{
		if (I < DripList.Num())
		{
			const FDrip& D = DripList[I];
			const FVector N = (Cam - D.P).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			FVector Across = D.V - FVector::DotProduct(D.V, N) * N;
			const float Smear = float(Across.Size()) / CmPerMeter;              // m/s across the view
			if (Smear < 1e-3f) Across = FVector::CrossProduct(N, FVector::UpVector);
			const FVector X = Across.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
			const FQuat Q = FMatrix(X, FVector::CrossProduct(N, X), N, FVector::ZeroVector).ToQuat();
			const float Size = D.Size;   // (rain drips 0.015, M_Spray's smooth profile: about an 8 mm drop; 6 mm quads were a pixel from the cockpit)
			Xf[I] = FTransform(Q, D.P, FVector(Size + Smear / 40.f, Size, 1.f));
			Data[0] = 1.f;
			Data[1] = 0.f;
			Data[2] = D.Seed;
			Drips->SetCustomData(I, MakeArrayView(Data, 3), false);
		}
		else
		{
			Xf[I] = FTransform(FQuat::Identity, GetActorLocation(), FVector::ZeroVector);
		}
	}
	Drips->BatchUpdateInstancesTransforms(0, Xf, true, true, true);
}

void ASailboatPawn::UpdateBowWave(float DeltaSeconds)
{
	// Spray hull (docs/spray-hull): the bow wave's curl. Past 1.5 m/s a sheet of water piles against each side of the bow and
	// falls away outward and aft along the Kelvin wedge (19.5 degrees): highest a little aft of the stem, about a third of
	// the speed head (V^2 / 2g), scaled with the hull, a lip that thickens at speed. Built every frame in world space on the
	// waves' surface (the boat heels and pitches through it), as a strip per side: 20 stations along the bow by 8 across
	// (bow wave 2: 10 by 6 drew the lip in visible facets close up).
	// Not on Low; AI boats only within 120 m of the camera. M_BowWave: translucent water, its foam lip. -SailingNoBowWave.
	// Bow wave 2 (docs/bow-wave/): the sheet sits on the water as M_WaterV4 draws it, the wake grid's own waves included
	// (AWaterSurface::DrawnWakeHeightAt), so its outer edge meets the water instead of sinking under the grid's crest or
	// standing off its trough. At her side its top is the higher of the formula's crest and the grid's: the grid gets the
	// far wake right but its crest at her side is small (4 cm at 6 kn for the J/22, about 8% of the speed head, peaking
	// 2-2.7 m aft of the stem; docs/bow-wave/), so near the stem the formula leads and further aft the grid's crest carries
	// the lip. Its lip (BowLip) is where UpdateSpray peels the bow's sheets. Off (AWaterSurface::BowWave2On: sailing.BowWave2
	// 0 or -SailingClassicBowWave): the sheet as before, 10 by 6 on the bare waves.
	const bool bClassic = !AWaterSurface::BowWave2On();
	// docs/frigate-teeth/ (BowSheet.h): a hull of 20 m or more gets a crest pattern that keeps its size and
	// the wake's crest read a whole cell off her skin; a shorter hull's sheet is untouched.
	const std::vector<FHullShape>& SheetHulls = Boat.GetConfig().Hulls;
	SailingBowSheet::FLayout Sheet = SailingBowSheet::LayoutFor(bClassic, AWaterSurface::BowSheetFitOn(),
		SheetHulls.empty() ? 0.0 : SheetHulls[0].BowX - SheetHulls[0].SternX);
	// -SailingBowSheetAtShoulder: a long hull's sheet from 80% of BowX as before (compare the sheet from her stem).
	static SailingArgs::FCachedFlag AtShoulderArg(TEXT("SailingBowSheetAtShoulder"));
	if (AtShoulderArg.Get()) Sheet.bFromStem = false;
	// -SailingBowSheetHead=<0.2..2>: a long hull's crest as that share of the speed head (stills; unset: by her entry).
	static SailingArgs::FOnce HeadShareParsed;
	static float HeadShareArg = 0.f;
	if (HeadShareParsed.Take())
	{
		HeadShareArg = 0.f;
		if (FParse::Value(SailingArgs::Dev(), TEXT("SailingBowSheetHead="), HeadShareArg)) HeadShareArg = FMath::Clamp(HeadShareArg, 0.2f, 2.f);
	}
	// -SailingDebugBowSheet: a log line a second with the sheet's numbers (is it drawn, where, how tall).
	static SailingArgs::FCachedFlag DebugSheetArg(TEXT("SailingDebugBowSheet"));
	float DebugHead = 0.f, DebugExtra = 0.f, DebugGrid = 0.f;
	double DebugX0 = 0.0, DebugX1 = 0.0, DebugWidth = 0.0;
	const int32 NS = Sheet.Stations, NU = Sheet.Across;
	static SailingArgs::FCachedFlag NoBowWaveArg(TEXT("SailingNoBowWave"));
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const FBoatTelemetry& T = Boat.GetTelemetry();
	const float Speed = float(T.SpeedThroughWater);
	// (A foiler flying has no bow in the water: no bow wave, and so no sheets peeled off its lip: docs/moth-physics.)
	bool bShow = GM && !bGhost && !NoBowWaveArg.Get() && USailingSettings::Get()->Quality > ESailingQuality::Low && Speed > 1.5f
		&& !Boat.GetConfig().Hulls.empty() && !T.bFoiling;
	if (bShow && bTrafficBoat)
	{
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		bShow = PC && PC->PlayerCameraManager && FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), GetActorLocation()) < 12000.0;
	}
	if (!bShow)
	{
		if (BowWave) BowWave->SetVisibility(false);
		BowLip.Reset();
		return;
	}
	if (!BowWave)
	{
		BowWave = NewObject<UProceduralMeshComponent>(this);
		BowWave->SetupAttachment(GetRootComponent());
		BowWave->SetUsingAbsoluteLocation(true);
		BowWave->SetUsingAbsoluteRotation(true);
		BowWave->SetUsingAbsoluteScale(true);
		BowWave->SetWorldTransform(FTransform::Identity);
		BowWave->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BowWave->SetCastShadow(false);
		BowWave->bAffectDistanceFieldLighting = false;
		BowWave->RegisterComponent();
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Materials/M_BowWave.M_BowWave"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			BowWave->SetMaterial(0, UMaterialInstanceDynamic::Create(M, this));
		}
	}
	BowWave->SetVisibility(true);
	// Bow wave 3 (docs/bow-wave/): M_BowWave's crest breaks white at speed (its Breaking; 0 is the sheet as before).
	if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(BowWave->GetMaterial(0)))
	{
		MID->SetScalarParameterValue(TEXT("Breaking"), AWaterSurface::BowWave3On() ? 1.f : 0.f);
	}
	const FWaveField& Waves = GM->GetWaves();
	// Where and when she is drawn (between her steps for the player's boat, feedback #26), so the sheet stays on her stem.
	const double Time = DrawnTime;
	// The bow crash kit (docs/bow-crash/, AWaterSurface::BowCrashOn): a curl on every hull whose bow is in the water (a
	// catamaran's starboard hull had none; the Hobie's flying hull and a trimaran's dry amas get none), each jumping with
	// its hull's slam pulse from the contact strip. Off: the first hull's, as before.
	const bool bCrash = AWaterSurface::BowCrashOn();
	const Sailing::FBowCrash* Strip = bCrash && Water ? Water->BowCrashFor(this) : nullptr;
	// Bow split (docs/bow-split/, BowSplit.h; -SailingClassicBowSplit): the cleft at her stem, the lip peeling down both
	// shoulders from a hull Froude number of 0.24, the slam's crest running aft along her side, a stronger heel bias.
	const bool bSplit = bCrash && SailingBowSplit::On();
	const std::vector<FHullShape>& Hulls = Boat.GetConfig().Hulls;
	// Reference footage E1/E2 (docs/bow-crash/): the speed wall by hull Froude number and the leeward side's share by heel.
	const double HeelNow = Boat.GetTelemetry().Heel;
	const float HeelK = bCrash ? FMath::SmoothStep(5.f, 10.f, FMath::RadiansToDegrees(float(FMath::Abs(HeelNow)))) : 0.f;
	const float Wall = bCrash ? FMath::SmoothStep(0.25f, 0.65f, Speed / FMath::Sqrt(9.81f * float(FMath::Max(Boat.GetConfig().WaterlineLength, 1.0)))) : 0.f;
	TArray<int32, TInlineAllocator<4>> CurlHulls;
	for (int32 HI = 0; HI < (bCrash ? int32(Hulls.size()) : 1); ++HI)
	{
		if (bCrash && Hulls.size() > 1)
		{
			// In the water: her keel line under the sea 40% aft of the stem's top.
			const FHullShape& H = Hulls[HI];
			const double XC = 0.6 * H.BowX;
			const Vec3 Keel = DrawnBodyToWorld(Vec3(XC, H.CenterY, H.BottomZ(XC, 0.0, Boat.HullDepth())));
			if (Keel.Z > Waves.Height(Keel.X, Keel.Y, Time)) continue;
		}
		CurlHulls.Add(HI);
	}
	if (CurlHulls.Num() == 0)
	{
		BowWave->SetVisibility(false);
		BowLip.Reset();
		BowLipSide.Reset();
		return;
	}
	const float Fade = FMath::Clamp((Speed - 1.5f) / 1.5f, 0.f, 1.f);
	const float SpeedLip = FMath::Clamp((Speed - 2.f) / 2.5f, 0.f, 1.f);
	// Bow wave 4 (docs/bow-wave-4/, bow-wave plan phase 6): the peeling sheet. Past hull speed (a hull Froude number of 0.38,
	// full by 0.55) or in a slam, the curl's lip overturns: past its shoulder the sheet leaves the sea as a tongue that rises,
	// curls over outward and down and hangs clear of the water (Sailing::PeelSection), and UpdateSpray peels its sheets from
	// the tongue's tip instead of the lip at her side. Off with sailing.BowWave4 0 or -SailingClassicBowWave4 (and classic).
	const bool bPeel = !bClassic && AWaterSurface::BowWave4On();
	const double HullFroude = double(Speed) / FMath::Sqrt(9.81 * FMath::Max(Boat.GetConfig().WaterlineLength, 1.0));
	constexpr double kShoulderU = 0.3;
	// pc/ultra-spray (docs/ultra-spray): M_BowWave's close-up streaks and flecks, on Ultra (vertex colour blue; -SailingNoUltraSpray compares).
	static SailingArgs::FCachedFlag NoUltraSprayArg(TEXT("SailingNoUltraSpray"));
	const float Fine = USailingSettings::Get()->Quality == ESailingQuality::Ultra && !NoUltraSprayArg.Get() ? 1.f : 0.f;
	TArray<FVector> V;
	TArray<FVector2D> UV;
	TArray<FLinearColor> Col;
	TArray<int32> Tris;
	V.Reserve(2 * CurlHulls.Num() * NS * NU); UV.Reserve(2 * CurlHulls.Num() * NS * NU); Col.Reserve(2 * CurlHulls.Num() * NS * NU);
	const AWaterSurface* Drawn = bClassic ? nullptr : Water.Get();
	auto WakeAt = [Drawn](double X, double Y) { return Drawn ? double(Drawn->DrawnWakeHeightAt(X, Y)) : 0.0; };
	// How far off her skin the grid's crest is read (m): 15 and 30 cm, or one and two cells of a long hull's coarser grid.
	double GridNear = 0.15, GridFar = 0.3;
	SailingBowSheet::GridReads(Sheet, Drawn ? double(Drawn->DrawnWakeCellM()) : 0.0, GridNear, GridFar);
	BowLip.Reset();
	BowLipSide.Reset();
	for (const int32 HI : CurlHulls)
	{
		const FHullShape& Hull = Hulls[HI];
		const float Scale = FMath::Clamp(float(Hull.MaxHalfBeam) / 1.2f, 0.5f, 1.5f);
		// The slam pulse (0..1, decaying over a third of a second): the curl leaps when she buries her bow, and its lip thickens.
		const float Pulse = Strip ? float(Strip->SlamPulse(HI)) : 0.f;
		// docs/frigate-teeth/ (BowSheet.h): the crest's share of the speed head, 40% on every boat, more against a bluff
		// entry from her stem (the frigate). -SailingBowSheetHead=<share> for stills.
		float HeadK = SailingBowSheet::HeadShare(Sheet, Sheet.bFromStem ? SailingBowSheet::EntranceSlope(Hull, Boat.HullDepth()) : 0.0);
		if (Sheet.bFromStem && HeadShareArg > 0.f) HeadK = HeadShareArg;
		const float BaseHead = FMath::Min(HeadK * Speed * Speed / (2.f * 9.81f), 0.5f) * Scale;    // m, at the crest (bow-curl-crest: 0.25 read as a wet film at 17 kn)
		// Speed wall (reference footage E1): past hull Froude 0.25 the crest's cap rises from 0.5 m toward 1 m (x Scale).
		const float FastHead = bCrash ? FMath::Min(HeadK * Speed * Speed / (2.f * 9.81f), (0.5f + 0.5f * Wall) * Scale) : BaseHead;
		const float Head = bCrash ? FMath::Min(FastHead * (1.f + 1.5f * Pulse) + 0.25f * Pulse * Scale, 0.9f + 0.4f * Wall) : BaseHead;
		const float Lip = FMath::Max(SpeedLip, Pulse);
		double Peel = bPeel ? Sailing::BowPeelFor(HullFroude, double(Pulse)) : 0.0;
		// From where the bow meets the water (BowX is the stem's top: raked bows overhang it; the spray peels from 0.55-0.8 of it).
		// docs/frigate-teeth/ (BowSheet.h): a long hull's sheet starts where her stem meets the sea (a plumb stem's
		// waterline starts well ahead of 80% of BowX: the frigate's curl began on her shoulder).
		double X0 = 0.0, X1 = 0.0;
		SailingBowSheet::Span(Sheet, Hull, Boat.HullDepth(), X0, X1);
		// Bow split: how deep her stem is buried now (the sea over her design waterline at the sheet's first station, m), how
		// hard she splits the water, the earlier peel, and the slam's trail (read aft by station below).
		double Split = 0.0;
		Sailing::FSlamTrail* Trail = bSplit && HI < 4 ? &SlamTrails[HI] : nullptr;
		if (bSplit)
		{
			const Vec3 S0 = DrawnBodyToWorld(Vec3(X0, Hull.CenterY, 0.0)), S1 = DrawnBodyToWorld(Vec3(X0, Hull.CenterY, 1.0));
			const double StemImm = FMath::Abs(S1.Z - S0.Z) > 1e-3 ? (Waves.Height(S0.X, S0.Y, Time) - S0.Z) / (S1.Z - S0.Z) : 0.0;
			Split = Sailing::BowSplitStrength(HullFroude, StemImm, double(Pulse), double(Scale)) * double(Fade);
			Peel = FMath::Max(Peel, Sailing::BowSplitPeel(HullFroude, Split, double(Pulse)));
			if (Trail) Trail->Push(Time, double(Pulse));
		}
		const int32 LipJ = Peel > 0.3 ? NU - 2 : 1;   // the row UpdateSpray peels from: the tongue's tip once it has curled over
		DebugHead = FMath::Max(DebugHead, Head);
		DebugX0 = X0;
		DebugX1 = X1;
		for (int32 Side = 0; Side < 2; ++Side)
		{
			const double S = Side == 0 ? 1.0 : -1.0;
			// Heel (reference footage E2): the leeward curl stands 1.3x, the windward 0.6x, past about 10 deg.
			const bool bLeeSide = (S > 0.0) == (HeelNow < 0.0);
			const float SideGain = bSplit ? float(Sailing::BowSplitSideGain(bLeeSide, Sailing::BowSplitHeelK(HeelNow)))
				: FMath::Lerp(1.f, bLeeSide ? 1.3f : 0.6f, HeelK);
			const int32 Base = V.Num();
			// Every station's root first (docs/frigate-teeth/: a long hull's sheet stands out along her waterline's normal,
			// which takes the roots on either side of a station).
			TArray<double, TInlineAllocator<32>> RootY, RootZ;
			RootY.SetNumUninitialized(NS);
			RootZ.SetNumUninitialized(NS);
			for (int32 I = 0; I < NS; ++I)
			{
				const float Tt = float(I) / (NS - 1);
				const double X = FMath::Lerp(X0, X1, double(Tt));
				// The root: where this station's side meets the sea as she heels and pitches now (heeled, the lee waterline lies
				// well outboard of the upright half-beam: rooted there the sheet lay on her topsides). The side is first taken as
				// a wall at the deck's half-beam; along it the world height is linear in body z, so one step solves for the sea.
				double YHull = Hull.CenterY + S * FMath::Max(Hull.DeckHalfBeam(X), 0.02);
				auto SeaZ = [&](double Y)
				{
					const Vec3 Z0 = DrawnBodyToWorld(Vec3(X, Y, 0.0)), Z1 = DrawnBodyToWorld(Vec3(X, Y, 1.0));
					const double Sea0 = Waves.Height(Z0.X, Z0.Y, Time);
					return FMath::Abs(Z1.Z - Z0.Z) > 1e-3 ? FMath::Clamp((Sea0 - Z0.Z) / (Z1.Z - Z0.Z), -1.5, 1.5) : 0.0;
				};
				double Zb = SeaZ(YHull);
				// bowwave-stem: then in to the skin at that height. A fine, flared entry is much narrower at the water than at the
				// deck (the J/22's 0.3 m against 0.6 a side, 0.6 m aft of the stem): rooted at the deck's edge the sheet stood out on
				// open water, its crest a flat white band off the stem. The half-beam where the hull's surface (FHullShape::BottomZ)
				// reaches the sea's height, by bisection, then the sea's height there again.
				const double Deck = FMath::Max(Hull.DeckHalfBeam(X), 0.02);
				if (Zb < Hull.SheerHeight(X) && Hull.BottomZ(X, 0.0, Boat.HullDepth()) < Zb)
				{
					double Lo = 0.0, Hi = Deck;
					for (int32 K = 0; K < 16; ++K)
					{
						const double Mid = 0.5 * (Lo + Hi);
						(Hull.BottomZ(X, Mid, Boat.HullDepth()) < Zb ? Lo : Hi) = Mid;
					}
					YHull = Hull.CenterY + S * FMath::Max(Hi, 0.02);
					Zb = SeaZ(YHull);
				}
				else if (Sheet.bFromStem && Hull.BottomZ(X, 0.0, Boat.HullDepth()) >= Zb)
				{
					// From her stem: a station whose keel is clear of the sea now (her cutwater in a trough) roots on her
					// centreline. At her deck's edge it would stand metres out on open water beside a flared bow.
					YHull = Hull.CenterY + S * 0.02;
					Zb = SeaZ(YHull);
				}
				RootY[I] = YHull;
				RootZ[I] = Zb;
			}
			for (int32 I = 0; I < NS; ++I)
			{
				const float Tt = float(I) / (NS - 1);
				const double X = FMath::Lerp(X0, X1, double(Tt));
				const double Aft = X0 - X;                                         // m aft of the stem
				const float Rise = FMath::Sin(0.5f * PI * FMath::Min(Tt / 0.15f, 1.f)) * FMath::Exp(-2.6f * FMath::Max(Tt - 0.12f, 0.f));
				// Bow split: the slam's crest reaches this station Aft / speed seconds after it hit her stem.
				const float Travel = Trail ? float(Trail->TravellingAt(Time, Aft, double(Speed))) : 0.f;
				const float H = Head * Rise * SideGain + 0.35f * Scale * Travel * SideGain * Fade;
				const double YHull = RootY[I], Zb = RootZ[I];
				// Which way the sheet stands out, in her frame: abeam, or from her stem along her waterline's normal here (the
				// slope of her half beam between the stations either side: a bluff bow turns it forward).
				FVector2D OutBody(0.0, S);
				if (Sheet.bFromStem)
				{
					const int32 Ia = FMath::Max(I - 1, 0), Ib = FMath::Min(I + 1, NS - 1);
					const double Xa = FMath::Lerp(X0, X1, double(float(Ia) / (NS - 1))), Xb = FMath::Lerp(X0, X1, double(float(Ib) / (NS - 1)));
					const double Slope = FMath::Abs(Xb - Xa) > 1e-6 ? S * (RootY[Ib] - RootY[Ia]) / (Xb - Xa) : 0.0;
					OutBody = SailingBowSheet::OutwardBody(Slope, S);
				}
				const Vec3 Root = DrawnBodyToWorld(Vec3(X, YHull, Zb));
				const Vec3 Off = DrawnBodyToWorld(Vec3(X + OutBody.X, YHull + OutBody.Y, Zb));
				FVector2D Out(Off.X - Root.X, Off.Y - Root.Y);
				Out = Out.GetSafeNormal();
				// Bow wave 2: the grid's crest beside her here, read 15 and 30 cm out (the cells under her are pressed down), and
				// what the sheet adds over the drawn water to reach the higher crest. Classic: the formula over the bare waves.
				const float Grid = Drawn ? float(FMath::Max(WakeAt(Root.X + Out.X * GridNear, Root.Y + Out.Y * GridNear), WakeAt(Root.X + Out.X * GridFar, Root.Y + Out.Y * GridFar))) : 0.f;
				const float Crest = bClassic ? H : FMath::Max(H, Grid * Fade);
				const float Extra = bClassic ? H : FMath::Max(Crest - Grid, 0.f);
				const double Width = 0.12 * Scale + 0.36 * Aft;                    // out to the Kelvin wedge
				DebugExtra = FMath::Max(DebugExtra, Extra);
				DebugGrid = FMath::Max(DebugGrid, Grid);
				DebugWidth = FMath::Max(DebugWidth, Width);
				// The crest's white builds in aft of the stem (bowwave-stem, below; BowSheet.h: over a long hull's first metre).
				const float WhiteIn = SailingBowSheet::CrestIn(Sheet, Aft, Tt);
				// Across: highest at the hull, a shoulder (the lip, curling outward at speed), then down to the sea; 4 cm off
				// her skin.
				auto ProfileAt = [Lip](float U) { return FMath::Pow(1.f - U, 1.3f) + Lip * 0.35f * FMath::Sin(PI * FMath::Min(U / 0.45f, 1.f)) * (1.f - U); };
				auto ReachAt = [Lip, Width](float U) { return 0.04 + U * Width + 0.04 * Lip * FMath::Sin(PI * U); };
				for (int32 J = 0; J < NU; ++J)
				{
					const float U = float(J) / (NU - 1);
					const float Profile = ProfileAt(U);
					double Reach = ReachAt(U);
					double Rise2 = double(Extra * Profile);
					// Bow wave 4: past the shoulder, toward the overturned tongue by Peel.
					// Bow split: the cleft at her stem (water climbing the stem, a trough outboard of it), by the split's strength.
					if (Split > 0.0)
					{
						Rise2 = FMath::Max(Rise2 + double(Head * SideGain) * Split * Sailing::StemCleft(double(Tt), double(U)), 0.003);
					}
					if (Peel > 0.0 && U > kShoulderU)
					{
						double TongueReach = 0.0, TongueHeight = 0.0;
						Sailing::PeelSection(U, kShoulderU, ReachAt(float(kShoulderU)), double(Extra * ProfileAt(float(kShoulderU))), Width, TongueReach, TongueHeight);
						Reach = FMath::Lerp(Reach, TongueReach, Peel);
						Rise2 = FMath::Lerp(Rise2, TongueHeight, Peel);
					}
					const double WX = Root.X + Out.X * Reach, WY = Root.Y + Out.Y * Reach;
					const double Sea = Waves.Height(WX, WY, Time) + WakeAt(WX, WY);
					const double Top = Sea + Rise2 + 0.01;
					FVector P = SailingFrame::ToWorld(GetWorld(), WX, WY, 0.0);
					P.Z = WaterSurfaceZ + Top * CmPerMeter;
					V.Add(P);
					UV.Add(FVector2D(U, SailingBowSheet::PatternT(Sheet, Aft, Tt)));
					// Fades: in from the stem, out aft, into the sea at the outer edge (the material) and softly at the root.
					const float Ends = FMath::SmoothStep(0.f, 0.18f, Tt) * (1.f - Tt * Tt);
					// Bow wave 2: the crest is where the sheet stands highest at her side, the formula's or the grid's (classic: the
					// formula's rise alone).
					const float CrestW = bClassic ? Rise : FMath::Clamp(Crest / FMath::Max(Head, 0.02f), 0.f, 1.f);
					if (J == LipJ)
					{
						BowLip.Add(FVector4(WX, WY, Top, double(CrestW * Fade * Ends * WhiteIn)));
						BowLipSide.Add(float(S));
					}
					// bowwave-stem: M_BowWave's crest is a band across the sheet's width (in u), so over the first stations, where
					// the sheet is only 15-30 cm wide, it whitened the whole of it: a flat white blob at the stem in a chop. The crest
					// (G) builds in over the first third, where the sheet has widened (the curl tops over a little aft of the stem).
					Col.Add(FLinearColor(Lip, CrestW * WhiteIn, Fine, Fade * Ends * FMath::SmoothStep(0.f, 0.2f, U + 0.05f)));
				}
			}
			for (int32 I = 0; I + 1 < NS; ++I)
			{
				for (int32 J = 0; J + 1 < NU; ++J)
				{
					const int32 A = Base + I * NU + J, B = A + 1, C = A + NU, D = C + 1;
					if (Side == 0) Tris.Append({ A, C, D, A, D, B }); else Tris.Append({ A, D, C, A, B, D });
				}
			}
		}
	}
	if (DebugSheetArg.Get() && !bTrafficBoat)
	{
		static double NextLog = 0.0;
		const double Now = FPlatformTime::Seconds();
		if (Now >= NextLog)
		{
			NextLog = Now + 1.0;
			UE_LOG(LogTemp, Display, TEXT("Bow sheet: %d hulls, %d by %d points, long %d, from stem %d, speed %.2f m/s, head %.2f m, most added over the water %.2f m, wake beside her %.2f m, span %.2f to %.2f m of BowX %.2f, widest %.2f m, lip points %d"),
				CurlHulls.Num(), NS, NU, Sheet.bLong ? 1 : 0, Sheet.bFromStem ? 1 : 0, Speed, DebugHead, DebugExtra, DebugGrid,
				DebugX0, DebugX1, Hulls[CurlHulls[0]].BowX, DebugWidth, BowLip.Num());
		}
	}
	// Normals from the grid (facing up), tangents along the bow.
	TArray<FVector> N;
	TArray<FProcMeshTangent> Tan;
	N.SetNum(V.Num());
	Tan.SetNum(V.Num());
	for (int32 StripI = 0; StripI < 2 * CurlHulls.Num(); ++StripI)
	{
		const int32 Base = StripI * NS * NU;
		for (int32 I = 0; I < NS; ++I)
		{
			for (int32 J = 0; J < NU; ++J)
			{
				const int32 K = Base + I * NU + J;
				const FVector Dt = V[Base + FMath::Min(I + 1, NS - 1) * NU + J] - V[Base + FMath::Max(I - 1, 0) * NU + J];
				const FVector Du = V[Base + I * NU + FMath::Min(J + 1, NU - 1)] - V[Base + I * NU + FMath::Max(J - 1, 0)];
				FVector Nk = FVector::CrossProduct(Dt, Du).GetSafeNormal();
				if (Nk.Z < 0.0) Nk = -Nk;
				N[K] = Nk.IsNearlyZero() ? FVector::UpVector : Nk;
				Tan[K] = FProcMeshTangent(Dt.GetSafeNormal(), false);
			}
		}
	}
	// (Created again when sailing.BowWave2 is switched: the two sheets have different vertex counts.)
	const FProcMeshSection* Section = BowWave->GetNumSections() > 0 ? BowWave->GetProcMeshSection(0) : nullptr;
	if (!Section || Section->ProcVertexBuffer.Num() != V.Num())
	{
		BowWave->CreateMeshSection_LinearColor(0, V, Tris, N, UV, Col, Tan, false);
	}
	else
	{
		BowWave->UpdateMeshSection_LinearColor(0, V, N, UV, Col, Tan);
	}
}

void ASailboatPawn::UpdateBoatWetness(float DeltaSeconds)
{
	// docs/frigate-teeth/ (BowSheet.h): a ship's outside model has no hull part of her own (ModelHull), and this ran only
	// with one, so the frigate never had a bow curl. With the bow sheet fit on she draws it; her topsides' wetness stays
	// as it was (nothing: her materials were never looked at wet). Fit off: no curl, as before.
	if (!ModelHull)
	{
		if (AWaterSurface::BowSheetFitOn())
		{
			UpdateBowWave(DeltaSeconds);
		}
		else
		{
			if (BowWave) BowWave->SetVisibility(false);
			BowLip.Reset();
			BowLipSide.Reset();
		}
		return;
	}
	UpdateBowWave(DeltaSeconds);
	// The material parameters are shared by every boat in view; the player's boat sets them.
	if (bTrafficBoat || !BoatParameters) return;
	const ASailingGameMode* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM) return;
	const FBoatState& S = Boat.GetState();
	const FBoatTelemetry& T = Boat.GetTelemetry();
	const Vec3 O = Boat.OriginPosition();
	// The hull is wet up to the highest recent water around it and dries back down at about 3 cm a minute.
	const double WaterHere = WaterSurfaceZ + GM->GetWaves().Height(O.X, O.Y, S.Time) * CmPerMeter;
	WetLineZ = FMath::Max(WetLineZ - DeltaSeconds * 0.05, WaterHere);
	// Contact follows the current surface. The wet film remembers earlier crests.
	if (J22HullMaterial && Water)
	{
		FLinearColor Contact = Water->WaterAlbedoHere();
		Contact.A = float(WaterHere - WetLineZ);
		J22HullMaterial->SetVectorParameterValue(TEXT("WaterContact"), Contact);
	}
	const double Hs = GM->GetWaves().SignificantHeightAt(O.X, O.Y);
	const float Knots = float(T.SpeedThroughWater / 0.514444);
	// Spray hull (docs/spray-hull): the bow wave and slams throw water up the topsides, the same tests AWaterSurface::
	// UpdateSpray throws its spray by (the bow wave past 2 m/s, a slam when the water closes on the bow faster than
	// 0.45 m/s); the side stays wet above the line for half a minute or so after them.
	{
		const FHullShape& Hull = Boat.GetConfig().Hulls[0];
		const Vec3 B = Boat.BodyToWorld(Vec3(0.85 * Hull.BowX, 0.0, 0.0));
		const FVector BowNow(B.X, B.Y, B.Z);
		float Throw = 0.f;
		if (bHasLastBow && DeltaSeconds > 1e-4f)
		{
			const FVector BowV = (BowNow - LastBowM) / DeltaSeconds;
			double H, Vz, Sx, Sy;
			GM->GetWaves().Sample(B.X, B.Y, S.Time, H, Vz, Sx, Sy);
			const double Closing = Vz - BowV.Z, Speed = FVector2D(BowV.X, BowV.Y).Size();
			if (Speed > 2.0) Throw += 0.04f * float(Speed - 2.0) * DeltaSeconds;
			BuffetSlamClosing = BowNow.Z <= H + 0.15 && Speed > 1.5 ? Closing : 0.0;   // the camera's buffet (UpdateCameraBuffet)
			if (BowNow.Z <= H + 0.15 && Closing > 0.45 && Speed > 1.5)
				Throw += 0.8f * float(FMath::Min(Closing, 2.5) - 0.45) * FMath::Min(float(Speed) / 3.f, 1.5f) * DeltaSeconds;
		}
		LastBowM = BowNow;
		bHasLastBow = true;
		// The bow crash kit (docs/bow-crash/): every slam and slap along her bows and sides throws water up her topsides, and
		// the camera's buffet takes the hardest closing anywhere along her forward stations, not one point's.
		if (const Sailing::FBowCrash* Strip = AWaterSurface::BowCrashOn() && Water ? Water->BowCrashFor(this) : nullptr)
		{
			for (const Sailing::FBowCrashEvent& E : Strip->Events()) Throw += 0.012f * float(FMath::Min(E.Closing, 2.5));
			BuffetSlamClosing = T.SpeedThroughWater > 1.5 ? FMath::Max(BuffetSlamClosing, Strip->MaxBowClosing()) : 0.0;
		}
		SprayWetness = FMath::Clamp(SprayWetness + Throw - DeltaSeconds / 40.f, 0.f, 1.f);
	}
	// docs/gale-spray/ (O8): in a gale at sea (0 elsewhere) the deck stays awash longer and the spray landing on her rings it.
	const float GaleSmoke = SailingGaleSpray::On() ? SailingGaleSpray::SmokeFor(GM->GetWaves().GetParams().AirWindKnots(), GM->GetLake().bOcean) : 0.f;
	// Storm look 2 (docs/storm-look/green-water/): solid water over her sheer (the bow buried, the lee rail under) comes
	// aboard as a sheet streaming over the deck (M_BoatSurface's and the hero's Wash), soaks the deck and tops up its low
	// spots; it runs off over the side and out of the cockpit in a couple of seconds. AWaterSurface throws the sheets.
	{
		const FGreenWater Green = T.bCapsized ? FGreenWater() : GreenWaterOn(Boat, &GM->GetWaves(), S.Time);
		BuffetGreenM = Green.DepthM;
		if (Green.DepthM > 0.02)
		{
			const float In = FMath::Clamp(float(Green.DepthM) / 0.12f, 0.f, 1.f);
			WashSide = In > WashLevel ? float(Green.Side) : WashSide;
			WashLevel = FMath::Max(WashLevel, In);
			DeckWetness = 1.f;
			SprayWetness = FMath::Max(SprayWetness, In);
			PuddleLevel = FMath::Min(1.f, PuddleLevel + DeltaSeconds * 0.4f * In);
		}
		// Deck wash and runoff (DeckRunoff.h; -SailingClassicDeckRunoff): a hard slam with the stem under throws a sheet over
		// the foredeck too; the water drains faster with heel and gathers to the low rail as it goes (UpdateDrips pours it off).
		const bool bRunoff = DeckRunoffLocal::On();
		const float RunoffHeel = float(T.Heel);
		if (bRunoff && !T.bCapsized)
		{
			float Slam = 0.f;
			if (const Sailing::FBowCrash* Strip = AWaterSurface::BowCrashOn() && Water ? Water->BowCrashFor(this) : nullptr)
			{
				for (const Sailing::FBowCrashEvent& E : Strip->Events())
				{
					if (E.Kind == Sailing::EBowCrashKind::Entry && E.bFore && E.Index <= 1)
						Slam = FMath::Max(Slam, SailingDeckRunoff::SlamWash(float(E.Closing), 0.f, float(T.SpeedThroughWater)));
				}
			}
			if (Slam > WashLevel)
			{
				WashSide = 0.f;   // over the bow
				WashLevel = Slam;
				DeckWetness = FMath::Max(DeckWetness, 0.7f);
				SprayWetness = FMath::Max(SprayWetness, Slam);
			}
		}
		const float DrainS = 1.8f * SailingGaleSpray::GreenFor(GaleSmoke).Drain;
		WashLevel = FMath::Max(0.f, WashLevel - DeltaSeconds / (bRunoff ? SailingDeckRunoff::DrainSeconds(DrainS, RunoffHeel) : DrainS));
		if (bRunoff && WashLevel > 0.f) WashSide = SailingDeckRunoff::DrainSide(WashSide, RunoffHeel, DeltaSeconds);
		UKismetMaterialLibrary::SetScalarParameterValue(this, BoatParameters, TEXT("Wash"), WashLevel);
		UKismetMaterialLibrary::SetScalarParameterValue(this, BoatParameters, TEXT("WashSide"), WashSide);
	}
	// Splash band: the bow wave and the chop climb the topsides with speed and sea, and spray after them.
	const float Band = 4.f + float(Hs) * 45.f + FMath::Clamp(Knots - 3.f, 0.f, 6.f) * 2.5f + 25.f * SprayWetness;
	// Deck: rain soaks it within a minute; spray comes aboard upwind in a sea; it dries in about five minutes.
	const float Rain = float(GM->GetWeatherState().Rain);
	const float Spray = FMath::Clamp(float(Hs - 0.3) * 2.f, 0.f, 1.f) * FMath::Clamp((Knots - 3.f) / 3.f, 0.f, 1.f) * FMath::Clamp(float(FMath::Abs(T.Heel)) / 0.25f, 0.f, 1.f);
	DeckWetness = FMath::Clamp(DeckWetness + DeltaSeconds * (Rain * 0.03f + Spray * 0.01f - 0.0035f), 0.f, 1.f);
	UKismetMaterialLibrary::SetScalarParameterValue(this, BoatParameters, TEXT("WaterZ"), float(WetLineZ));
	UKismetMaterialLibrary::SetScalarParameterValue(this, BoatParameters, TEXT("WetBand"), Band);
	UKismetMaterialLibrary::SetScalarParameterValue(this, BoatParameters, TEXT("DeckWet"), DeckWetness);
	// Rain deck (docs/rain-deck): the deck's low spots fill with rain (full in about ten minutes of steady rain), drain and
	// dry in about fifteen once it stops; heel spills them. The rain itself rings the puddles and the wet deck (Rain).
	{
		const float Heel = FMath::Clamp(float(FMath::Abs(T.Heel)) / 0.3f, 0.f, 1.f);
		PuddleLevel = FMath::Clamp(PuddleLevel + DeltaSeconds * (Rain * 0.0017f - 0.0011f - 0.01f * Heel * PuddleLevel), 0.f, 1.f);
		// docs/gale-spray/: the driving spray landing on her deck rings it as rain does (never more than steady rain's full value;
		// the puddles still fill from the rain alone).
		const float DeckSpray = GaleSmoke > 0.f && Water ? SailingGaleSpray::DeckRainFor(Water->GetDeckSprayHits()) : 0.f;
		UKismetMaterialLibrary::SetScalarParameterValue(this, BoatParameters, TEXT("Rain"), FMath::Max(Rain, DeckSpray));
		UKismetMaterialLibrary::SetScalarParameterValue(this, BoatParameters, TEXT("Puddle"), PuddleLevel);
		UpdateDrips(DeltaSeconds);
	}
	UKismetMaterialLibrary::SetScalarParameterValue(this, BoatParameters, TEXT("SprayWet"), SprayWetness);
	// Boat fidelity 1: M_BoatSurface's close-up detail maps on High and Ultra (docs/boat-fidelity-1); -SailingNoBoatDetail compares.
	static SailingArgs::FCachedFlag NoBoatDetailArg(TEXT("SailingNoBoatDetail"));
	const bool bDetail = USailingSettings::Get()->Quality >= ESailingQuality::High && !NoBoatDetailArg.Get();
	UKismetMaterialLibrary::SetScalarParameterValue(this, BoatParameters, TEXT("Detail"), bDetail ? 1.f : 0.f);
}

void ASailboatPawn::UpdateCrewFigures(float DeltaSeconds)
{
	// Visual V3: each sailor's stance and place from the physics crew model (CrewPose.h). Crew C1: placed here
	// (CrewPlacement, shared with the tests) with a minimum-jerk move on each change of stance; the joints are posed by each
	// sailor's animation node on the animation threads (CrewMotion.h: the stance, the reaction to the boat's motion,
	// breathing, the feet, hands and head). This hands each node its frame.
	const FBoatState& S = Boat.GetState();
	const FBoatTelemetry& T = Boat.GetTelemetry();
	const FBoatConfig& Cfg = Boat.GetConfig();
	const int32 N = Crew.Num();
	double Rate = DeltaSeconds > 1e-4f ? (S.CrewOffset - PrevCrewOffset) / DeltaSeconds : 0.0;
	PrevCrewOffset = S.CrewOffset;
	// Round 10: a dinghy sailor's figure follows the crew model's offset through a critically damped spring (settled in about
	// 0.6 s). The auto-trim moves them in and out at up to 2.5 m/s with every roll (it holds her flat that way, and capsizes
	// on the heavy-air reach if it is slowed), which on the figure read as a body jerked to and fro across the boat.
	const bool bDinghyCrew = Cfg.Type == EBoatType::Sunfish || Cfg.Type == EBoatType::ILCA7 || Cfg.Type == EBoatType::Hobie16;
	double ShownOffset = S.CrewOffset;
	if (bDinghyCrew)
	{
		if (!bShownCrewOffset || T.bCapsized) { ShownCrewOffset = float(S.CrewOffset); ShownCrewOffsetV = 0.f; bShownCrewOffset = true; }
		CrewSpring(ShownCrewOffset, ShownCrewOffsetV, float(S.CrewOffset), 9.f, DeltaSeconds);
		ShownOffset = ShownCrewOffset;
		Rate = ShownCrewOffsetV;
	}
	const double BoomRate = DeltaSeconds > 1e-4f ? (S.BoomAngle - PrevBoomAngle) / DeltaSeconds : 0.0;
	PrevBoomAngle = S.BoomAngle;
	// Graphics G8: what the hands hold (round 8: open hands in the air read as a mannequin). The helm has the tiller
	// extension in the aft hand and the mainsheet in the other, the trimmer the working jib sheet's tail; the rest rest
	// their hands on their knees.
	HelmGripCm.Reset();
	MainGripCm.Reset();
	JibGripCm.Reset();
	FVector TillerEnd;
	const bool bTiller = TillerEndCm(TillerEnd);
	const bool bJibTail = Cfg.HasJib() && ModelHull && ModelHull->DoesSocketExist(TEXT("JibTailer_S"));
	const FVector Tailer = bJibTail ? RigPoint(ModelHull, S.JibSide > 0 ? TEXT("JibTailer_S") : TEXT("JibTailer_P")) : FVector::ZeroVector;
	static SailingArgs::FCachedFlag Prototype(TEXT("SailingTackPrototype"));
	if (Prototype.Get() && Cfg.Type == EBoatType::J22 && !bTrafficBoat && N == 3 && bTiller && bJibTail
		&& ModelHull->DoesSocketExist(TEXT("JibTailRest_P")) && ModelHull->DoesSocketExist(TEXT("JibTailRest_S")))
	{
		// As in FStationControls::SheetLoad, sum vectors before taking the magnitude.
		Vec3 JibForce;
		for (int K = 0; K < T.NumJibStrips; ++K) JibForce = JibForce + T.JibStrips[K].Force;
		CrewTack.Step(FMath::RadiansToDegrees(T.TrueWindAngle), FMath::RadiansToDegrees(S.AngularVelocity.Z), DeltaSeconds, JibForce.Length());
	}
	const FTransform& RootTM = BoatRoot->GetComponentTransform();
	auto Has = [](const UStaticMeshComponent* Part, const TCHAR* Socket) { return Part && Part->DoesSocketExist(Socket); };

	// Crew C1: the boat's motion (boat frame) for each sailor's felt gravity.
	FCrewBoatMotion Motion;
	Motion.Gravity = RootTM.InverseTransformVectorNoScale(FVector(0.0, 0.0, -9.81));
	Motion.Accel = FVector(T.AccelBody.X, T.AccelBody.Y, T.AccelBody.Z);
	Motion.Omega = FVector(S.AngularVelocity.X, S.AngularVelocity.Y, S.AngularVelocity.Z);
	Motion.Alpha = FVector(T.AngularAccelBody.X, T.AngularAccelBody.Y, T.AngularAccelBody.Z);
	const FVector CG(Boat.GetCenterOfGravity().X, Boat.GetCenterOfGravity().Y, Boat.GetCenterOfGravity().Z);
	// Ultra audit item 7: the polo's loose cloth (M_CrewFabric's flutter and lag) gets the apparent wind, the air's own
	// motion past the boat (it comes from the apparent wind angle, + from starboard), and the boat's acceleration, both in
	// the world.
	if (CrewClothMids.Num() > 0)
	{
		const FVector WindBody = -FVector(FMath::Cos(T.ApparentWindAngle), FMath::Sin(T.ApparentWindAngle), 0.0) * T.ApparentWindSpeed;
		const FVector WindWS = RootTM.TransformVectorNoScale(WindBody), AccelWS = RootTM.TransformVectorNoScale(Motion.Accel);
		for (UMaterialInstanceDynamic* Mid : CrewClothMids)
		{
			if (!Mid) continue;
			Mid->SetVectorParameterValue(TEXT("WindWS"), FLinearColor(WindWS.X, WindWS.Y, WindWS.Z, 0.f));
			Mid->SetVectorParameterValue(TEXT("AccelWS"), FLinearColor(AccelWS.X, AccelWS.Y, AccelWS.Z, 0.f));
		}
	}
	// What they look at (boat frame, cm): the jib's luff telltales, the water upwind for the next puff, ahead, and the next
	// mark or another boat close by (the player's crew; looked for once a second).
	const FVector Telltale = Has(ModelHull, TEXT("ForestayTack")) && Has(ModelMast, TEXT("Hounds"))
		? FMath::Lerp(RigPoint(ModelHull, TEXT("ForestayTack")), RigPoint(ModelMast, TEXT("Hounds")), 0.3f) + FVector(-35.f, 0.f, 0.f)
		: FVector(Cfg.MastX * CmPerMeter + 60.0, 0.0, 250.0);
	const FVector Upwind = FVector(FMath::Cos(T.TrueWindAngle), FMath::Sin(T.TrueWindAngle), 0.0) * 3500.0;
	const FVector Ahead(2500.0, 0.0, 80.0);
	if (!bTrafficBoat && S.Time >= NextGazeSearch)
	{
		NextGazeSearch = S.Time + 1.0;
		GazeBoatCm = FVector::ZeroVector;
		double Best = FMath::Square(250.0 * CmPerMeter);
		for (TActorIterator<ASailboatPawn> It(GetWorld()); It; ++It)
		{
			if (*It == this || It->bGhost) continue;
			const double D2 = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
			if (D2 < Best) { Best = D2; GazeBoatCm = RootTM.InverseTransformPosition(It->GetActorLocation() + FVector(0.0, 0.0, 150.0)); }
		}
		// Racing: the next mark before any boat (map metres are the physics frame's).
		const ATrafficManager* TM = ATrafficManager::Find(GetWorld());
		const FRaceRunner* Race = TM ? TM->GetRace() : nullptr;
		const FRaceEntry* Me = Race ? Race->FindEntry(FTrafficSim::PlayerId) : nullptr;
		if (Me && Me->bStarted && Me->NextMark < int32(Race->Course.Marks.size()))
		{
			const FRaceMark& M = Race->Course.Marks[Me->NextMark];
			const Vec3 O = Boat.OriginPosition();
			GazeBoatCm = RootTM.InverseTransformPosition(RootTM.GetLocation() + FVector(M.X - O.X, M.Y - O.Y, 0.0) * CmPerMeter);
		}
	}
	auto Hash = [](uint32 X) { X ^= X >> 16; X *= 0x7feb352dU; X ^= X >> 15; X *= 0x846ca68bU; X ^= X >> 16; return float(X & 0xffffff) / float(0x1000000); };

	for (int32 I = 0; I < N && I < CrewFigures.Num(); ++I)
	{
		FCrewPlaceInput Place;
		Place.Config = &Cfg;
		Place.Index = I;
		Place.CrewOffset = ShownOffset;
		Place.CrewOffsetZ = S.CrewOffsetZ;
		Place.CrewOffsetX = S.CrewOffsetX;
		Place.WindwardSide = S.WindwardSide;
		Place.OffsetRate = Rate;
		Place.bRighting = T.bCapsized && Controls.bRighting;
		Place.BoomAngle = S.BoomAngle;
		Place.BoomRate = BoomRate;
		Place.TrueWindAngle = T.TrueWindAngle;
		Place.TurnRate = S.AngularVelocity.Z;
		// docs/crew-tack/: each sailor's crossing on a tack or gybe, scripted against the boom.
		Place.Crossing = I < CrewFigures.Num() ? &CrewFigures[I].Crossing : nullptr;
		Place.TrueWindSpeed = T.TrueWindSpeed;
		// Only while the assist trims: with it waiting or off, the crew's reflex steps the trimmer for the hike alone and
		// the player's sheet does the work (#641).
		Place.bTackCalled = TrimAssist.IsHoldingForTack() && (bTrafficBoat || bGhost || ShowroomStage != EShowroomStage::None || IsTrimAssistActive());
		Place.Dt = DeltaSeconds;
		Place.WalkMap = CanWalk() ? &WalkMap : nullptr;   // a ship's watch stand on her decks' floor (docs/ship-rig/)
		FCrewPlacement Pl;
		if (CrewTack.Side) CrewTack.Place(Cfg, I, Pl);
		else CrewPlacement(Place, Pl);
		const FCrewPoseParams& P = Pl.Params;
		const bool bHelm = Pl.bHelm;
		FCrewFigure& F = CrewFigures[I];
		const FCrewRig* Rig = MetaCrewRigs.IsValidIndex(F.Rig) ? &MetaCrewRigs[F.Rig] : nullptr;
		// The sailor's pelvis is 93 cm above the feet; a MetaHuman's is where its skeleton has it, turned with the figure.
		const FVector Location = Rig ? Pl.Pelvis * CmPerMeter - (FQuat(FRotator(0.f, Pl.Yaw, Pl.Roll)) * Rig->Frame.Inverse()).RotateVector(Rig->Pelvis)
			: Pl.Pelvis * CmPerMeter - FVector(0.f, 0.f, 93.f);
		if (!F.bStarted)
		{
			F.Location = F.FromLocation = Location;
			F.Yaw = F.FromYaw = Pl.Yaw;
			F.Roll = F.FromRoll = Pl.Roll;
			F.Stance = P.Stance;
			F.TransitionS = 1.f;
			F.bStarted = true;
		}
		else
		{
			// Crew C1: a change of stance moves by minimum jerk over its own time (not a fixed 7/s blend); between changes
			// the figure follows its place (the crew model's own motion is smooth).
			if (P.Stance != F.Stance)
			{
				F.TransitionSeconds = CrewTack.Side ? .64f : CrewTransitionSeconds(F.Stance, P.Stance);
				F.FromLocation = F.Location;
				F.FromYaw = F.Yaw;
				F.FromRoll = F.Roll;
				F.TransitionS = 0.f;
				F.Stance = P.Stance;
				++F.Transition;
			}
			F.TransitionS = FMath::Min(1.f, F.TransitionS + DeltaSeconds / FMath::Max(F.TransitionSeconds, 0.05f));
			const float W = CrewTack.Side ? 1.f : CrewMinJerk(F.TransitionS);
			F.Location = FMath::Lerp(F.FromLocation, Location, W);
			F.Yaw = F.FromYaw + FMath::FindDeltaAngleDegrees(F.FromYaw, Pl.Yaw) * W;
			F.Roll = FMath::Lerp(F.FromRoll, Pl.Roll, W);
		}
		const FQuat Facing(FRotator(0.f, F.Yaw, 0.f) + FRotator(0.f, 0.f, F.Roll));
		const FQuat CompRot = Rig ? Facing * Rig->Frame.Inverse() : Facing;
		Crew[I]->SetRelativeLocationAndRotation(F.Location, CompRot);

		// The hands: targets in the boat frame from the shoulders as last posed, then into the figure's own frame.
		FCrewHands Hands;
		float Tension[2] = { 0.f, 0.f };
		const FTransform CompTM(CompRot, F.Location);
		const FVector Shoulder[2] = {
			RootTM.InverseTransformPosition(Crew[I]->GetBoneLocation(TEXT("upperarm_l"), EBoneSpaces::WorldSpace)),
			RootTM.InverseTransformPosition(Crew[I]->GetBoneLocation(TEXT("upperarm_r"), EBoneSpaces::WorldSpace)) };
		constexpr double Reach = 60.0; // shoulder to palm, cm
		// (From: where the held line comes from, so it runs across the palm; zero for none.)
		auto Hold = [&](int32 Hand, const FVector& At, TOptional<FVector>& Grip, const FVector& From)
		{
			if (FVector::Dist(At, Shoulder[Hand]) > Reach * 1.05) return false;
			Hands.Mode[Hand] = FCrewHands::EMode::Reach;
			Hands.Target[Hand] = CompTM.InverseTransformPosition(At);
			Hands.Grip[Hand] = 0.85f;
			if (!From.IsZero()) Hands.Along[Hand] = CompTM.InverseTransformVectorNoScale((At - From).GetSafeNormal());
			Grip = At;
			return true;
		};
		// Crew C1: how hard each line pulls (the arms take it): the helm force at the tiller, the sails' load on the sheets.
		const float HelmLoad = float(FMath::Clamp(FMath::Abs(T.HelmForce) / 120.0, 0.0, 1.0));
		const float SheetLoad = float(FMath::Clamp(FMath::Sqrt(FMath::Square(T.DriveForce) + FMath::Square(T.HeelingForce)) / 2500.0, 0.0, 1.0));
		const bool bSeated = P.Stance == ECrewStance::Helm || P.Stance == ECrewStance::DinghyHike || P.Stance == ECrewStance::Cockpit
			|| P.Stance == ECrewStance::RailHike;
		// (Crossing on a tack, the helm keeps the extension and the mainsheet: docs/crew-tack/.)
		if (!CrewTack.Side && (bSeated || (Pl.bScripted && bHelm)) && !bTrafficBoat)
		{
			const int32 Aft = Shoulder[0].X < Shoulder[1].X ? 0 : 1;
			const FVector Toward = FRotator(0.f, F.Yaw, 0.f).Vector();
			if (bHelm && WheelPivot && WheelRimRadiusCm > 0.f)
			{
				// J-Class 14: both hands on a wheel part's rim (Bluebonnet's) on the helm's side, each at the rim's point nearest
				// its shoulder (the rim is a circle about the shaft, so that point is on it however far the wheel has turned:
				// the rim runs through the hands): the inboard hand on the upper quarter, 15 to 60 deg off the top, the
				// outboard one lower, 60 to 110. Out of reach, a hand stays on the knee.
				const FVector Hub = WheelPivot->GetRelativeLocation();
				const FVector Up = FVector::VectorPlaneProject(FVector::UpVector, WheelAxis).GetSafeNormal();
				const FVector Across = (FVector::RightVector - WheelAxis * FVector::DotProduct(FVector::RightVector, WheelAxis)
					- Up * FVector::DotProduct(FVector::RightVector, Up)).GetSafeNormal();
				const double RimSide = (Shoulder[0].Y + Shoulder[1].Y) < 0.0 ? -1.0 : 1.0;
				TOptional<FVector> Lower;
				for (int32 Hand = 0; Hand < 2; ++Hand)
				{
					const bool bInboard = FMath::Abs(Shoulder[Hand].Y) < FMath::Abs(Shoulder[1 - Hand].Y);
					const FVector Rel = Shoulder[Hand] - Hub;
					const double Off = FMath::Atan2(RimSide * FVector::DotProduct(Rel, Across), FVector::DotProduct(Rel, Up));
					const double A = bInboard ? FMath::Clamp(Off, FMath::DegreesToRadians(15.0), FMath::DegreesToRadians(60.0))
						: FMath::Clamp(Off, FMath::DegreesToRadians(60.0), FMath::DegreesToRadians(110.0));
					const FVector At = Hub + WheelRimRadiusCm * (FMath::Cos(A) * Up + RimSide * FMath::Sin(A) * Across);
					if (Hold(Hand, At, bInboard ? HelmGripCm : Lower, FVector::ZeroVector)) Tension[Hand] = 0.5f * HelmLoad;
				}
			}
			else if (bHelm && bTiller && Cfg.WheelHardOverSeconds > 0.0)
			{
				// The maxi: the aft hand on the wheel's rim (TillerEnd), where it can reach it.
				if (Hold(Aft, TillerEnd, HelmGripCm, FVector::ZeroVector)) Tension[Aft] = HelmLoad;
			}
			else if (bHelm && bTiller && P.Stance == ECrewStance::DinghyHike)
			{
				// Round 10: a dinghy sailor holds the extension across the body, the aft hand in front of the chest (the dagger
				// grip), and the mainsheet coming up from its ratchet block in the forward hand just ahead of it (the ILCA's
				// hands had been held out to the sides: the hip-height grip and the keelboat's traveler car were out of reach).
				const FVector Chest = 0.5 * (Shoulder[0] + Shoulder[1]);
				// (A hand's width apart along the boat: together they read as folded arms.)
				if (Hold(Aft, Chest + Toward * 28.0 + FVector(-16.0, 0.0, -36.0), HelmGripCm, TillerEnd)) Tension[Aft] = HelmLoad;
				if (Hold(1 - Aft, Chest + Toward * 32.0 + FVector(18.0, 0.0, -24.0), MainGripCm, FVector::ZeroVector)) Tension[1 - Aft] = 0.6f * SheetLoad;
			}
			else if (bHelm && bTiller)
			{
				// docs/crew-tack/ (PR 3): after a tack the aft hand is the other one. The helm swaps behind the back once seated:
				// the old hand keeps the extension for 0.7 s, then the hand that held the mainsheet takes it.
				int32 ExtHand = Aft;
				if (F.ExtHand >= 0 && F.ExtHand != Aft)
				{
					if (F.SwapAt < 0.0) F.SwapAt = S.Time + 0.7;
					if (S.Time < F.SwapAt) ExtHand = F.ExtHand;
					else F.SwapAt = -1.0;
				}
				else
				{
					F.SwapAt = -1.0;
				}
				F.ExtHand = ExtHand;
				// The extension (about 90 cm) from the tiller's end up to the aft hand, held low beside the hip.
				const FVector ToShoulder = Shoulder[ExtHand] + FVector(0.f, 0.f, -32.f) - TillerEnd;
				const double Len = FMath::Min(90.0, ToShoulder.Size() - 25.0);
				if (Len > 20.0 && Hold(ExtHand, TillerEnd + ToShoulder.GetSafeNormal() * Len, HelmGripCm, TillerEnd)) Tension[ExtHand] = HelmLoad;
				// The mainsheet's tail from its block on the car, held out in front at lap height.
				if (!MainsheetCarCm.IsZero())
				{
					const int32 Fwd = 1 - ExtHand;
					// Hold the Weekender's sheet a hand above the knee. A buried grip makes the
					// final free ring climb vertically as the line tries to clear the thigh.
					const bool bCam = Cfg.Type == EBoatType::Catalina22 && Has(ModelHull, TEXT("MainsheetCam"));
					const FVector At = Shoulder[Fwd] + (MainsheetCarCm - Shoulder[Fwd]).GetSafeNormal() * 8.0 + Toward * (bCam ? 40.0 : 30.0) + FVector(0.f, 0.f, bCam ? -18.f : -36.f);
					if (Hold(Fwd, At, MainGripCm, MainsheetCarCm)) Tension[Fwd] = 0.6f * SheetLoad;
				}
			}
			else if (bHelm && Cfg.Type == EBoatType::HR69)
			{
				TOptional<FVector> Rim;
				for (int32 Hand = 0; Hand < 2; ++Hand)
				{
					const FVector At(-564, FMath::Sign(Pl.Pelvis.Y) * 88 + (Hand ? 32 : -32), 278);
					if (Hold(Hand, At, Rim, FVector::ZeroVector)) Tension[Hand] = HelmLoad;
				}
			}
			else if (bHelm && Cfg.Type == EBoatType::Catalina30)
			{
				// docs/cockpit-eye/: both hands on her wheel's rim on their side (build_fleet.py: the hub 0.95 m over the sole at
				// x -3.45, the rim 0.42 m across and 12 cm aft of it), the inboard hand 50 deg off the top, the outboard 110.
				TOptional<FVector> Rim;
				const double Hub = CrewFloorZ(Cfg, -3.45, 0.0) + 0.95;
				const double WheelSide = FMath::Sign(Shoulder[0].Y + Shoulder[1].Y);
				for (int32 Hand = 0; Hand < 2; ++Hand)
				{
					const bool bInboard = FMath::Abs(Shoulder[Hand].Y) < FMath::Abs(Shoulder[1 - Hand].Y);
					const double A = FMath::DegreesToRadians(bInboard ? 50.0 : 110.0);
					const FVector At = FVector(-3.57, WheelSide * 0.42 * FMath::Sin(A), Hub + 0.42 * FMath::Cos(A)) * CmPerMeter;
					if (Hold(Hand, At, Rim, FVector::ZeroVector)) Tension[Hand] = 0.5f * HelmLoad;
				}
			}
			else if (!bHelm && bJibTail && I == N - 2)
			{
				// The trimmer: the working sheet's tail a forearm's length off its self-tailer.
				const int32 Near = FVector::DistSquared(Shoulder[0], Tailer) < FVector::DistSquared(Shoulder[1], Tailer) ? 0 : 1;
				const FVector ToShoulder = Shoulder[Near] - Tailer;
				if (Hold(Near, Tailer + ToShoulder.GetSafeNormal() * FMath::Clamp(ToShoulder.Size() - 40.0, 25.0, 55.0), JibGripCm, Tailer)) Tension[Near] = 0.4f * SheetLoad;
			}
			for (int32 Hand = 0; Hand < 2; ++Hand)
			{
				// (A dinghy sailor's free hand stays out for balance; on the Hobie, whose twin tillers have no socket to hold, both
				// hands were free and, leaning back, the stance's arms pointed overhead at the sail: docs/crew-light-air/.)
				if (Hands.Mode[Hand] == FCrewHands::EMode::Free && (P.Stance != ECrewStance::DinghyHike || Cfg.bMultihull)) Hands.Mode[Hand] = FCrewHands::EMode::Knee;
			}
		}

		// Crew C1: the frame for this sailor's animation node.
		UCrewAnimInstance* Anim = Cast<UCrewAnimInstance>(Crew[I]->GetAnimInstance());
		if (!Anim) continue;
		FCrewMotionInput In;
		In.Params = P;
		In.Transition = F.Transition;
		In.TransitionSeconds = F.TransitionSeconds;
		In.Duck = Pl.Duck;
		In.ToBoat = CompTM;
		In.Motion = Motion;
		In.SeatFromCG = Pl.Pelvis - CG;
		In.Hands = Hands;
		In.Tension[0] = Tension[0];
		In.Tension[1] = Tension[1];
		In.Time = float(S.Time);
		In.Seed = uint32(I) * 977u + (bTrafficBoat ? GetUniqueID() : 0u);
		In.bReact = !FParse::Param(SailingArgs::Dev(), TEXT("SailingCrewStill"));
		In.bClips = !FParse::Param(SailingArgs::Dev(), TEXT("SailingNoCrewClips"));
		In.bTravelerBridge = bModelTravelerBridge;
		// The handholds and braces: the model's sockets (J22H_sockets.json names) where it has them, else from the geometry.
		CrewDerivedAttachPoints(Cfg, Pl.Pelvis.X, In.Attach);
		for (int32 Sd = 0; Sd < 2; ++Sd)
		{
			const TCHAR* Sx = Sd == 0 ? TEXT("_S") : TEXT("_P");
			auto Socket = [&](const TCHAR* Name, FVector& Out) { const FString Full = FString(Name) + Sx; if (Has(ModelHull, *Full)) Out = RigPoint(ModelHull, FName(*Full)); };
			Socket(TEXT("HandholdCabin"), In.Attach.HandholdCabin[Sd]);
			Socket(TEXT("HandholdCoaming"), In.Attach.HandholdCoaming[Sd]);
			Socket(TEXT("Seat"), In.Attach.Seat[Sd]);
			Socket(TEXT("FootBrace"), In.Attach.FootBrace[Sd]);
			Socket(TEXT("SideDeck"), In.Attach.SideDeck[Sd]);
		}
		// docs/crew-tack/: crossing, a hand on the coaming (the old side's, then the new side's) and the feet stepping.
		if (Pl.bScripted && Pl.HoldSide >= 0 && In.Attach.bValid)
		{
			const FVector At = Pl.bHoldCabin ? In.Attach.HandholdCabin[Pl.HoldSide] : In.Attach.HandholdCoaming[Pl.HoldSide];
			const int32 H = Pl.HoldHand;
			if (FVector::Dist(At, Shoulder[H]) < Reach * 1.05)
			{
				In.Hands.Mode[H] = FCrewHands::EMode::Reach;
				In.Hands.Target[H] = CompTM.InverseTransformPosition(At);
				In.Hands.Grip[H] = 0.85f;
				In.Hands.Along[H] = CompTM.InverseTransformVectorNoScale(FVector::ForwardVector);
			}
		}
		In.FootAnchor[0] = Pl.FootAnchor[0] * CmPerMeter;
		In.FootAnchor[1] = Pl.FootAnchor[1] * CmPerMeter;
		In.FootWeight = Pl.FootWeight;
		for (int K = 0; K < 2; ++K) In.ShoePitch[K] = Pl.ShoePitch[K];
		// Glances of a couple of seconds: the helm and trimmer mostly at the telltales, the bow ahead and upwind.
		const float Slot = FMath::FloorToFloat((float(S.Time) + 1.7f * I) / 2.4f);
		const float R = Hash(In.Seed * 131u + uint32(int32(Slot)));
		const bool bOther = !GazeBoatCm.IsZero();
		if (P.Stance == ECrewStance::Crossing) In.Gaze = Ahead;
		else if (bHelm || I == N - 2) In.Gaze = R < 0.5f ? Telltale : R < 0.72f ? Upwind : R < 0.9f || !bOther ? Ahead : GazeBoatCm;
		else In.Gaze = R < 0.4f ? Ahead : R < 0.75f || !bOther ? Upwind : GazeBoatCm;
		if (CrewTack.Side)
		{
			In.bClips = false;
			if (I > 0)
			{
				FJ22Tack::FWork Work;
				if (bHelm)
				{
					Work = CrewTack.Steer(Pl, TillerEnd + FVector(0,0,4.5), MainsheetCarCm);
					HelmGripCm = Work.Stick;
					MainGripCm = Work.Main;
				}
				else
				{
					const FVector Cam[] = { RigPoint(ModelHull,TEXT("JibTailer_S")), RigPoint(ModelHull,TEXT("JibTailer_P")) };
					const FVector Rest[] = { RigPoint(ModelHull,TEXT("JibTailRest_S")), RigPoint(ModelHull,TEXT("JibTailRest_P")) };
					Work = CrewTack.Trim(Pl, Cam, Rest);
					for (int K = 0; K < 2; ++K) TackTail[K] = Work.Tail[K];
				}
				Work.Apply(In);
			}
		}
		Anim->SetMotionInput(In);
		// Fixed-step demo review, one frame per simulation tick delivered to the viewport.
		static SailingArgs::FCachedFlag TackMovie(TEXT("SailingTackMovie"));
		if (TackMovie.Get() && bHelm && !bTrafficBoat && S.Time >= 8.0 && S.Time < 19.0)
		{
			UE_LOG(LogSailing, Verbose, TEXT("Tack load %.3f phase %.3f effort %.3f"), S.Time, CrewTack.Time, CrewTack.JibEffort);
			const FString Name = FString::Printf(TEXT("Bench/Tack/%05d.png"), FMath::RoundToInt(S.Time * 1000.0));
			FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / Name), false, false);
		}
		// Stills of a tack: -SailingShotCrew=<name> saves Saved/Bench/<name>.png once the helm is crouched under the boom.
		static SailingArgs::FOnce CrewShotTaken;
		FString CrewShot;
		// (docs/crew-tack/: or at a sim time, -SailingShotAtSim=<s>, for a strip of stills through a demo tack.)
		double ShotAt = -1.0;
		FParse::Value(SailingArgs::Dev(), TEXT("SailingShotAtSim="), ShotAt);
		const bool bShotNow = ShotAt >= 0.0 ? S.Time >= ShotAt : Pl.Duck > 0.8f && F.TransitionS > 0.9f;
		if (!CrewShotTaken.Taken() && bHelm && !bTrafficBoat && bShotNow && FParse::Value(SailingArgs::Dev(), TEXT("SailingShotCrew="), CrewShot))
		{
			CrewShotTaken.Take();
			FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Bench/%s.png"), *CrewShot)), false, false);
		}
		static double LastDebug = 0.0;
		if (FParse::Param(SailingArgs::Dev(), TEXT("SailingDebugCrew")) && S.Time - LastDebug > 1.0 && !bTrafficBoat)
		{
			if (I == N - 1) LastDebug = S.Time;
			const FCrewMotionReport& Rep = Anim->GetReport();
			FCrewCockpitWell DebugWell;
			const bool bDebugWell = CrewCockpitWell(Cfg, DebugWell);
			UE_LOG(LogTemp, Log, TEXT("Crew %d pelvis %s m over floor %.2f (well %.2f..%.2f)"), I, *Pl.Pelvis.ToString(), CrewFloorZ(Cfg, Pl.Pelvis.X, Pl.Pelvis.Y),
				bDebugWell ? DebugWell.X0 : 0.0, bDebugWell ? DebugWell.X1 : 0.0);
			UE_LOG(LogTemp, Log, TEXT("Crew %d stance %d duck %.2f: modes %d %d, felt %s, tip %.2f%s, head %.1f deg, clip %s %.2f; accel %s omega %s alpha %s"), I, int32(P.Stance), Pl.Duck,
				int32(Hands.Mode[0]), int32(Hands.Mode[1]), *Rep.Felt.ToString(), Rep.TipRatio, Rep.bBracing ? TEXT(" bracing") : TEXT(""), Rep.HeadTiltDeg,
				Rep.Clip >= 0 ? CrewClips::Info(Rep.Clip).Label : TEXT("-"), Rep.ClipWeight,
				*Motion.Accel.ToString(), *Motion.Omega.ToString(), *Motion.Alpha.ToString());
		}
	}
}

bool ASailboatPawn::IsModelTillerExtShown() const
{
	return ModelTillerExt && ModelTillerExt->IsVisible();
}

bool ASailboatPawn::BakesStowedExtension() const
{
	// The hero J/22 (j22_steering.py: TillerExtUJ, TillerExtTip) and the Sunfish (build_fleet.py: pc/sunfish-hero) model the
	// extension folded back along the tiller; the ILCA, Catalina 22 and Corsair don't (Boats & models 9).
	// #618: both have it as a part of their own (ModelTillerExt: SM_J22H_TillerExt, SM_Sunfish_TillerExt), hidden while the
	// live one is held. The rudder's TillerExtTip socket covers a model that bakes the extension into its rudder mesh.
	return ModelTillerExt || (ModelRudder && ModelRudder->DoesSocketExist(TEXT("TillerExtTip"))) || Boat.GetConfig().Type == EBoatType::Sunfish;
}

void ASailboatPawn::StowedExtensionCm(const FVector& End, FVector& OutHinge, FVector& OutTip) const
{
	// (TillerEndCm, which gave End, needs ModelRudder.)
	if (BakesStowedExtension())
	{
		// The model's own extension shows: the live one a point just inside the tiller's end.
		OutHinge = End - FVector(0.f, 0.f, 1.f);
		OutTip = End - FVector(0.3f, 0.f, 1.f);
		return;
	}
	// Back along the tiller from its end toward the rudder head, lying on it (the tiller's end is its top).
	const FVector Stock = ModelRudder->DoesSocketExist(TEXT("RudderStock")) ? RigPoint(ModelRudder, TEXT("RudderStock"))
		: BoatRoot->GetComponentTransform().InverseTransformPosition(ModelRudder->GetComponentLocation()) + FVector(0.f, 0.f, End.Z);
	const FVector Along = (Stock - End).GetSafeNormal();
	OutHinge = End + FVector(0.f, 0.f, 2.f);
	OutTip = End + Along * FMath::Min(85.f, float(FVector::Dist(Stock, End)) - 8.f) + FVector(0.f, 0.f, 2.f);
}

bool ASailboatPawn::TillerEndCm(FVector& Out) const
{
	// Graphics G8: the end of the tiller, where the extension is hinged: a socket on the J/22's rudder; the fleet's tillered
	// boats build theirs from the config (Tools/blender/build_fleet.py: TillerLength forward of the stock, 16 cm over the
	// transom's sheer).
	if (!ModelRudder) return false;
	if (ModelRudder->DoesSocketExist(TEXT("TillerEnd")))
	{
		Out = RigPoint(ModelRudder, TEXT("TillerEnd"));
		return true;
	}
	// The moth's tiller ends in the universal joint of her long extension (docs/moth-13: TillerJoint on the rudder part).
	// Without it her helm had no tiller to hold, and the arms stayed in the stance's own pose, one raised.
	if (ModelRudder->DoesSocketExist(TEXT("TillerJoint")))
	{
		Out = RigPoint(ModelRudder, TEXT("TillerJoint"));
		return true;
	}
	const FBoatConfig& Cfg = Boat.GetConfig();
	switch (Cfg.Type)
	{
	case EBoatType::Sunfish: case EBoatType::ILCA7: case EBoatType::Catalina22: case EBoatType::Corsair880: break;
	default: return false;
	}
	const FHullShape& Hull = Cfg.Hulls[0];
	const FVector Local(float(Cfg.TillerLength), 0.f, float(Hull.SheerHeight(Hull.SternX) + 0.16));
	Out = BoatRoot->GetComponentTransform().InverseTransformPosition(ModelRudder->GetComponentTransform().TransformPosition(Local * CmPerMeter));
	return true;
}

void ASailboatPawn::UpdateWipers(float DeltaSeconds)
{
	if (!HasWipers()) return;
	if (WiperDemoTime >= 0.)
	{
		auto At = [&](double Time) { return WiperDemoTime <= Time && WiperDemoTime + DeltaSeconds > Time; };
		if (At(.8) || At(4.4)) OnButton(FInputActionValue(true), TEXT("Wipers"));
		if (At(2.8)) OnButton(FInputActionValue(true), TEXT("WiperSpeed"));
		WiperDemoTime += DeltaSeconds;
	}
	if (!Wipers.bPowered && Wipers.Phase == 0. && !Wipers.bRecovering) return;
	const auto* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const double Before = Wipers.Phase;
	const bool bDirty = Wipers.Step(DeltaSeconds, GM ? float(GM->GetWeatherState().Rain) : 0.f);
	if (Wipers.Phase != Before)
		for (int32 I = 0; I < WiperParts.Num(); ++I)
			WiperParts[I]->SetRelativeTransform(Wipers.Pose(I));

	if (!bDirty || !Windscreen || GUsingNullRHI) return;
	// One shared strip for the mirrored sweeps. The render thread owns each
	// upload until it completes, even if the player switches boats mid-pass.
	constexpr int32 Width = HR69Wipers::Samples;
	if (!WipeHistory)
	{
		WipeHistory = UTexture2D::CreateTransient(Width, 1, PF_B8G8R8A8);
		WipeHistory->SRGB = false;
		WipeHistory->NeverStream = true;
		WipeHistory->Filter = TF_Bilinear;
		WipeHistory->AddressX = WipeHistory->AddressY = TA_Clamp;
		WipeHistory->UpdateResource();
		Windscreen->SetTextureParameterValue(TEXT("WipeHistory"), WipeHistory);
	}
	FColor* Pixels = new FColor[Width];
	for (int32 I = 0; I < Width; ++I)
	{
		const uint8 Value = uint8(FMath::RoundToInt(Wipers.Clear[I] * 255.f));
		Pixels[I] = FColor(Value, Value, Value);
	}
	WipeHistory->UpdateTextureRegions(0, 1, new FUpdateTextureRegion2D(0, 0, 0, 0, Width, 1),
		Width * sizeof(FColor), sizeof(FColor), reinterpret_cast<uint8*>(Pixels),
		[](uint8* Data, const FUpdateTextureRegion2D* Region) { delete[] reinterpret_cast<FColor*>(Data); delete Region; });
}

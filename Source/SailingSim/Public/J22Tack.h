#pragma once

#include "CrewMotion.h"

// Opt-in three-person J/22 choreography. One clock per boat, never advanced by the animation workers.
struct SAILINGSIM_API FJ22Tack
{
	int Side = 0; // old windward side until the whole crew is settled
	float Time = -2.f;
	bool bCommitted = false;
	float JibEffort = 0.f; // smoothed aerodynamic load, 0..1
	void Step(float WindDeg, float TurnDeg, float Dt, float JibForceN = 0.f);
	void Place(const Sailing::FBoatConfig& Boat, int Role, FCrewPlacement& Out) const;

	// All points are cm in the boat frame. Same contacts drive the rig geometry and hand IK.
	struct SAILINGSIM_API FWork
	{
		FVector Palm[2], Axis[2];
		float Tension[2] = {};
		float Curl[2] = { .9f, .9f };
		FVector Look;
		float Lean = 0.f, Twist = 0.f;
		void Apply(FCrewMotionInput& In) const;
		FVector Main, Stick, Tail[2]; // [0] starboard, [1] port
	};
	FWork Trim(const FCrewPlacement& Pose, const FVector Cam[2], const FVector Rest[2]) const;
	FWork Steer(const FCrewPlacement& Pose, FVector Pivot, FVector Block) const;
};

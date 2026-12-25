#pragma once

#include "CoreMinimal.h"

// Pane coordinates in cm. The moving meshes are built in Tools/blender/glazing.py
// with +X normal to the glass, +Y across and +Z up from the sill.
namespace HR69Wipers
{
	inline constexpr double PivotY = 35., PivotZ = 91.5, Arm = 48., Reach = 31., BladeHalf = 34.4;
	inline constexpr int32 Samples = 256;
	inline constexpr const TCHAR* Link = TEXT("/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_WiperLink.SM_Veyrholm_WiperLink");
	inline constexpr const TCHAR* Blade = TEXT("/Game/Boats/Veyrholm69/Deck/SM_Veyrholm_WiperBlade.SM_Veyrholm_WiperBlade");

	// Camera water is a separate screen effect. Shield it under the hardtop
	// and give the exposed aft helms partial shelter in the lee of the screen.
	// Smooth transitions also work when the photo camera crosses the roof.
	inline float LensExposure(const FVector& Eye)
	{
		const double Aft = FMath::SmoothStep(485., 612., -Eye.X);
		const double Outside = FMath::Max(
			FMath::Max(FMath::SmoothStep(680., 728., -Eye.X), FMath::SmoothStep(-237., -201., Eye.X)),
			FMath::Max(FMath::SmoothStep(133., 159., FMath::Abs(Eye.Y)), FMath::SmoothStep(339., 362., Eye.Z)));
		return float(FMath::Lerp(.25 * Aft, 1., Outside));
	}

	enum class ESpeed : uint8 { Slow, Fast, Intermittent };

	struct FDrive
	{
		bool bPowered = false;
		ESpeed Speed = ESpeed::Slow;
		double Phase = 0.; // 0 parked, .5 inboard, 1 parked again
		double Dwell = 0.;
		// Both pantographs travel the same arc. Store time since contact by
		// lateral position. The glass shader clips each column at the blade tips.
		float Clear[Samples] = {};
		bool bRecovering = false;

		void Toggle()
		{
			bPowered = !bPowered;
			Dwell = 0.;
		}

		void Cycle()
		{
			Speed = Speed == ESpeed::Slow ? ESpeed::Fast : Speed == ESpeed::Fast ? ESpeed::Intermittent : ESpeed::Slow;
			Dwell = 0.;
		}

		const TCHAR* Label() const
		{
			return Speed == ESpeed::Slow ? TEXT("Slow") : Speed == ESpeed::Fast ? TEXT("Fast") : TEXT("Intermittent");
		}

		// A crank slows smoothly at both ends. The identical arms rotate about
		// separate pivots. The lower crossbar and blade always stay upright.
		static double Angle(double T) { return FMath::Asin(Reach / Arm) * FMath::Cos(2. * UE_DOUBLE_PI * T); }
		static double Offset(double T) { return Arm * FMath::Sin(Angle(T)); }

		FTransform Pose(int32 Index) const
		{
			const int32 Side = Index < 3 ? -1 : 1;
			const int32 Part = Index % 3;
			const FQuat Rake(FVector::RightVector, -FMath::Atan2(33., 91.484));
			const FQuat Swing(FVector::ForwardVector, Side * Angle(Phase));
			FVector P(0, Side * PivotY, PivotZ);
			if (Part == 2) P += Swing.RotateVector(FVector(0, 0, -Arm));
			else P.Y += (Part == 0 ? -1.7 : 1.7);
			return FTransform(Part == 2 ? Rake : Rake * Swing, FVector(-202., 0., 256.5) + Rake.RotateVector(P));
		}

		// Return true while the texture needs uploading, including the frame it
		// finishes filling back in. Idle, unwiped boats do no work.
		bool Step(double Dt, float Rain)
		{
			if (Dt <= 0. || (!bPowered && Phase == 0. && !bRecovering)) return false;
			const double Period = Speed == ESpeed::Fast ? 1. : 2.;
			const double Fill = .16 + .40 * FMath::Clamp(Rain, 0.f, 1.f);
			const bool bDirty = bRecovering || Phase > 0. || (bPowered && Dwell < Dt);
			if (bRecovering)
				for (float& Value : Clear) Value = FMath::Max(0.f, Value - float(Dt * Fill));
			// Split at reversals, including when a long frame straddles the park
			// switch. Invert the crank for the exact last crossing of each strip.
			while (Dt > 0. && (bPowered || Phase > 0.))
			{
				if (Dwell > 0.)
				{
					const double Pause = FMath::Min(Dt, Dwell);
					Dwell -= Pause;
					Dt -= Pause;
					if (Dt <= 0.) break;
				}
				const double End = Phase < .5 ? .5 : 1.;
				const double Next = (End - Phase) * Period <= Dt + 1.e-9 ? End : Phase + Dt / Period;
				const double A = Offset(Phase), B = Offset(Next);
				for (int32 I = 0; I < Samples; ++I)
				{
					const double X = ((I + .5) * 2. / Samples - 1.) * Reach;
					if (X < FMath::Min(A, B) || X > FMath::Max(A, B)) continue;
					const double Inbound = FMath::Acos(FMath::Asin(X / Arm) / Angle(0.)) / (2. * UE_DOUBLE_PI);
					const double Hit = End == .5 ? Inbound : 1. - Inbound;
					Clear[I] = float(FMath::Clamp(1. - Fill * (Dt - Period * (Hit - Phase)), 0., 1.));
				}
				Dt = Next == End ? FMath::Max(0., Dt - (Next - Phase) * Period) : 0.;
				Phase = Next;
				if (Phase == 1.)
				{
					Phase = 0.;
					if (bPowered && Speed == ESpeed::Intermittent) Dwell = 3.;
				}
			}
			bRecovering = false;
			for (float Value : Clear) if (Value > 0.f) { bRecovering = true; break; }
			return bDirty;
		}
	};
}

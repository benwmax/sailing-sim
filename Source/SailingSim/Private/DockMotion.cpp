#include "DockMotion.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "SailingGameMode.h"
#include "WaterTouch.h"

FKitGeometry& FDockMotion::Add(FIntPoint Key, FVector2D A, FVector2D B, int32 Parent)
{
	Units.Add(FUnit{Key, A, B, Parent, Key.X >= 0 && Key.Y == 0});
	Bindings.AddDefaulted();
	return Geometry.Add(Key);
}

int32 FDockMotion::Nearest(FVector2D P, bool bRowsOnly) const
{
	double Best = TNumericLimits<double>::Max();
	int32 Id = INDEX_NONE;
	for (int32 I = 0; I < Units.Num(); ++I)
	{
		const FUnit& U = Units[I];
		if (bRowsOnly && U.Parent != INDEX_NONE) continue;
		const double D = FVector2D::DistSquared(P, FMath::ClosestPointOnSegment2D(P, U.A, U.B));
		if (D < Best) { Best = D; Id = I; }
	}
	return Id;
}

FKitGeometry& FDockMotion::RowAt(FVector2D P)
{
	return Geometry.FindChecked(Units[Nearest(P, true)].Key);
}

void FDockMotion::Bind(UInstancedStaticMeshComponent* Mesh, const TArray<FTransform>& Rest, bool bFloat, bool bRowsOnly)
{
	for (int32 I = 0; I < Rest.Num(); ++I)
	{
		const int32 Id = Nearest(FVector2D(Rest[I].GetLocation()) * 0.01, bRowsOnly);
		if (Id != INDEX_NONE) Bindings[Id].Add({Mesh, I, Rest[I], bFloat});
	}
}

// Combine attenuated local waves with two longer, spatially coherent harbour modes.
// The velocity term lags the crest. Absolute render time also works for seeks and pause.
double FDockMotion::Lift(double T, FVector2D P, double Wind, double H, double Vz)
{
	const double Drive = FMath::Clamp((Wind - 0.25) / 7.5, 0., 1.);
	const double Long = 3.6 * FMath::Sin(1.86*T - 0.22*P.X - 0.31*P.Y)
		+ 1.7 * FMath::Sin(2.63*T + 0.41*P.X - 0.17*P.Y);
	return FMath::Clamp(Drive * Long + FMath::Clamp(53.*H - 3.*Vz, -4., 4.), -8., 8.);
}

FTransform FDockMotion::Pose(const FUnit& Unit, double StartCm, double EndCm)
{
	const FVector2D D = Unit.B - Unit.A;
	const double Length = D.Size();
	if (Length < 0.01) return FTransform(FVector(0.,0.,StartCm));
	const FVector Axis(-D.Y / Length, D.X / Length, 0.);
	const double Slope = FMath::Clamp((StartCm - EndCm) / (100. * Length), -0.026, 0.026);
	const FQuat Rotation(Axis, FMath::Asin(Slope));
	const FVector Pivot(Unit.A * 100., 45.);
	return FTransform(Rotation, Pivot - Rotation.RotateVector(Pivot) + FVector(0.,0.,StartCm));
}

void FDockMotion::Tick(const ASailingGameMode& Mode, FVector2D View)
{
	Contacts.clear();
	const double Time = Mode.GetRenderTime();
	auto Height = [&](FVector2D P)
	{
		const double Fade = 1. - FMath::SmoothStep(36., 70., FVector2D::Distance(View, P));
		if (Fade <= 0.) return 0.;
		double H, Vz, Sx, Sy;
		Mode.GetWaves().Sample(P.X, P.Y, Time, H, Vz, Sx, Sy);
		const auto Air = Mode.GetWind().VelocityAt(Sailing::Vec3(P.X, P.Y, 10.), Time);
		return Fade * Lift(Time, P, Air.LengthXY(), H, Vz);
	};

	// Rows are inserted before their fingers. Every shared row endpoint samples the same field.
	for (int32 I = 0; I < Units.Num(); ++I)
	{
		FUnit& U = Units[I];
		const bool Active = FVector2D::Distance(View, FMath::ClosestPointOnSegment2D(View, U.A, U.B)) < 76.;
		if (!Active && !U.bActive) continue;
		U.bActive = Active;
		const double Start = U.Parent != INDEX_NONE
			? Units[U.Parent].Pose.TransformPosition(FVector(U.A * 100., 45.)).Z - 45.
			: (U.bPinned ? 0. : Height(U.A));
		const double End = Active ? Height(U.B) : 0.;
		U.Pose = Active ? Pose(U, Start, End) : FTransform::Identity;
		if (U.Mesh) U.Mesh->SetRelativeTransform(U.Pose);
		for (const FBinding& Part : Bindings[I])
		{
			Part.Mesh->UpdateInstanceTransform(Part.Index, Part.Rest * U.Pose, false, false, false);
			if (!Part.bFloat) continue;
			const FVector2D P = FVector2D(Part.Rest.GetLocation()) * 0.01;
			if (FVector2D::DistSquared(P, View) > 18.*18.) continue;
			// Emit a short train at the immersed corners as the float presses into the water.
			const FVector Size = Part.Rest.GetScale3D();
			const FVector2D Axis = (U.B - U.A).GetSafeNormal();
			const double Contact = FVector2D::DotProduct(P - U.A, Axis) + 0.48 * Size.X;
			const double Fraction = FMath::Clamp(Contact / FMath::Max(0.01, (U.B-U.A).Size()), 0., 1.);
			const double DeckLift = FMath::Lerp(Start, End, Fraction);
			for (int32 Side : {-1, 1})
			{
				const FVector2D Corner = P + FVector2D(Part.Rest.TransformVectorNoScale(
					FVector(Size.X * 0.48, Size.Y * Side * 0.5, 0.)));
				const double Fade = 1. - FMath::SmoothStep(7., 14., FVector2D::Distance(View, Corner));
				if (Fade <= 0.) continue;
				const double Phase = (1.86*Time - 0.22*Corner.X - 0.31*Corner.Y - UE_DOUBLE_PI * 0.5) / (2.*UE_DOUBLE_PI);
				const double Age = Phase - FMath::FloorToDouble(Phase);
				// Alternate corners on successive downstrokes. Avoid two nearly coincident trains.
				const int32 Stroke = FMath::FloorToInt(Phase);
				if (Age > 0.56 || ((Stroke + Part.Index) & 1) != int32(Side > 0)) continue;
				const double Relative = FMath::Abs(Height(Corner) - DeckLift);
				const double Force = FMath::Clamp((FMath::Abs(DeckLift) + Relative) / 4.5, 0., 1.);
				Sailing::FWaterRing Ring;
				Ring.North = Corner.X;
				Ring.East = Corner.Y;
				Ring.RadiusM = float(0.09 + 1.7 * Age);
				Ring.WidthM = float(0.055 + 0.115 * Age);
				Ring.Alpha = float(Fade * Force * FMath::SmoothStep(0., 0.09, Age) * (1. - FMath::SmoothStep(0.19, 0.56, Age)));
				Ring.Key = (uint64(1) << 62) | (uint64(Part.Index) << 1) | uint64(Side > 0);
				if (Ring.Alpha > 0.005f) Contacts.push_back(Ring);
			}
		}
	}
}

// Reserve capacity for the boat rings first. The shader reads at most four entries
// in a 4 m cell. Admit the whole crest or none of it, even where it crosses a cell border.
void FDockMotion::AppendContacts(std::vector<Sailing::FWaterRing>& Rings) const
{
	if (Contacts.empty()) return;
	using Table = Sailing::FTouchRingTable;
	TMap<FIntPoint, int32> Counts;
	auto Cells = [](const Sailing::FWaterRing& R, auto Visit)
	{
		const double Reach = R.RadiusM + R.WidthM * Table::ReachWidths;
		const int32 X0 = FMath::FloorToInt((R.North - Reach) / Table::CellM);
		const int32 X1 = FMath::FloorToInt((R.North + Reach) / Table::CellM);
		const int32 Y0 = FMath::FloorToInt((R.East - Reach) / Table::CellM);
		const int32 Y1 = FMath::FloorToInt((R.East + Reach) / Table::CellM);
		for (int32 X = X0; X <= X1; ++X)
			for (int32 Y = Y0; Y <= Y1; ++Y) Visit(FIntPoint(X,Y));
	};
	auto Reserve = [&](FIntPoint Cell) { ++Counts.FindOrAdd(Cell); };
	for (const auto& R : Rings) Cells(R, Reserve);
	for (const auto& R : Contacts)
	{
		if (Rings.size() >= Table::MaxRings) break;
		bool bFits = true;
		Cells(R, [&](FIntPoint Cell) { bFits &= Counts.FindRef(Cell) < Table::PerCell; });
		if (!bFits) continue;
		Cells(R, Reserve);
		Rings.push_back(R);
	}
}

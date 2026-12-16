#include "SailboatPawn.h"
#include "SailingGameMode.h"
#include "SailSession.h"
#include "Chart.h"
#include "VoyageForecast.h"
#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "GameFramework/PlayerController.h"

namespace
{
	FVoyageForecast MakeForecast(const ASailingGameMode& Mode, Sailing::EBoatType Type, const FVoyage& Plan, bool Worker)
	{
		FVoyageForecast Model;
		const auto& Lake = Mode.GetLake();
		Model.Anchor = Lake.Anchor;
		Model.Configure(Type,Plan);
		Model.Weather = [Weather = Mode.VoyageWeather()](double Ahead)
		{
			const auto W = Weather(Ahead);
			return FVoyage::FConditions{W.Wind.SpeedKnots,W.Wind.FromDegrees,W.Rain};
		};
		if (Lake.IsTidal())
		{
			// The short HUD prediction borrows the live model. Only the background
			// routing job needs a snapshot that can outlive the scene.
			const double Now = Mode.GetUnixTime();
			auto Snapshot = Worker ? std::make_shared<const Sailing::FTideModel>(Lake.Tides) : nullptr;
			const auto* Data = Worker ? Snapshot.get() : &Lake.Tides;
			Model.Current = [Snapshot,Data,Now](FVector2D P,double Ahead)
			{
				const auto V = Data->CurrentAt(P.X,P.Y,Now+Ahead);
				return FVector2D(V.X,V.Y);
			};
			Model.Tide = [Snapshot,Data,Now](FVector2D P,double Ahead)
			{
				return Data->HeightAt(P.X,P.Y,Now+Ahead);
			};
		}
		return Model;
	}
}

void ASailboatPawn::ReleaseVoyagePilot()
{
	if (!bVoyagePilot) return;
	bVoyagePilot = false;
	Controls.Tiller = 0.;
	StatusMessage = TEXT("Pilot off • take the helm");
	StatusUntil = Boat.GetState().Time + 4.;
}

void ASailboatPawn::SteerVoyage()
{
	const auto* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const auto& T = Boat.GetTelemetry();
	if (!GM || !Voyage.Marks.IsValidIndex(Voyage.Next) || !bShowGps || IsAtAnchor() || IsTiedUp()
		|| IsAtGuestPier() || T.bAground || T.bCapsized || T.bCollision || T.bVesselContact || T.DepthUnderKeel<.6
		|| bDemo || bShipHelmsman || Stations.IsActive() || FMath::Abs(Controls.Throttle)>.01)
	{
		ReleaseVoyagePilot();
		return;
	}
	const FVector2D Here = GetMapPosition();
	const FVector2D Target = Voyage.Marks[Voyage.Next].Value;
	const double Track = SailingNav::BearingDeg(Here,Target);
	const auto Flow = GM->GetCurrentAt(Here.X,Here.Y);
	double Course = Track;
	if (FVector2D(Flow.X,Flow.Y).Size()>.05 && !SailingNav::CourseThroughWater(Track,
		T.SpeedThroughWater,{Flow.X,Flow.Y},Course))
	{
		ReleaseVoyagePilot();
		return;
	}
	const double Error = FMath::FindDeltaAngleDegrees(GetHeadingGridDeg(),Course);
	PassagePilot.TargetTWADeg = FMath::UnwindDegrees(FMath::RadiansToDegrees(T.TrueWindAngle)-Error);
	PassagePilot.Wind = &GetWind();
	Controls.Tiller = PassagePilot.Update(Boat);
}

bool ASailboatPawn::CanPlanVoyage() const
{
	const auto* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const auto* Session = USailSessionSubsystem::Get(this);
	return GM && !GM->GetScene() && !VoyageWorld.IsEmpty() && !GM->GetLake().LaunchSpots.IsEmpty()
		&& (!Session || !Session->bHasActive || Session->Active.Mode == ESailMode::Free);
}

void ASailboatPawn::SaveVoyage()
{
	if (Voyage.Marks.IsEmpty() || VoyageFile.IsEmpty()) return;
	Voyage.Position = GetMapPosition();
	Voyage.Heading = GetHeadingGridDeg();
	NextVoyageSave = Boat.GetState().Time + 30.;
	if (!Voyage.Save(VoyageFile, VoyageWorld)) VoyageNotice = TEXT("Checkpoint write failed");
}

FString ASailboatPawn::VoyageChoice() const
{
	const auto* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM || !GM->GetLake().LaunchSpots.IsValidIndex(Destination)) return {};
	return GM->GetLake().LaunchSpots[Destination].Name;
}

FString ASailboatPawn::VoyageEta() const
{
	const auto* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	if (!GM || !Voyage.Marks.IsValidIndex(Voyage.Next)) return {};
	const double Nm = Voyage.RemainingNm(GM->GetLake().Anchor, GetMapPosition());
	const double Local = GM->GetUnixTime() + GM->GetUtcOffsetHours() * 3600.;
	// The chart and sailing HUD can both ask every frame. Refresh once per simulated minute.
	const double Now = GM->GetUnixTime();
	if (ForecastAt < 0. || Now < ForecastAt || Now-ForecastAt >= 60.)
	{
		ForecastAt = Now;
		const auto Model = MakeForecast(*GM,Boat.GetConfig().Type,Voyage,false);
		const auto Progress = Model.Predict(Voyage,GetMapPosition(),Voyage.Marks.Num());
		ForecastDuration = Progress.Seconds/3600.;
		VoyageFlow.Reset();
		if (Progress.bWaiting) VoyageFlow = TEXT("Waiting for wind or current");
		else if (Model.Current)
			VoyageFlow = FString::Printf(TEXT("Current correction  %+.1f°"),Progress.Correction);
		if (Model.Tide && Progress.Seconds >= 0.)
			VoyageFlow += FString::Printf(TEXT("\nArrival tide  %+.2f m"),Model.Tide(Voyage.Marks.Last().Value,Progress.Seconds));
	}
	const FString Time = ForecastDuration < 0. ? FString(TEXT(">7 days"))
		: Voyage.Arrival(ForecastDuration*Voyage.Knots, Local-(Now-ForecastAt));
	return FString::Printf(TEXT("%.1f nm  ·  ETA %s"), Nm, *Time);
}

FString ASailboatPawn::VoyageSummary() const
{
	FString Result;
	const auto Type = Boat.GetConfig().Type;
	FVoyageForecast Performance;
	Performance.Configure(Type,Voyage);
	const FString SpeedLine = FString::Printf(TEXT("%s  ·  %.1f kn reach"),
		Voyage.bBoatSpeed && !Performance.Polar.IsEmpty() ? UTF8_TO_TCHAR(Sailing::BoatDisplayName(Type)) : TEXT("Manual"),
		Performance.Reach*Performance.Scale);
	if (Voyage.Marks.IsEmpty()) Result = SpeedLine;
	else if (Voyage.Next == Voyage.Marks.Num()) Result = TEXT("Voyage complete");
	else
	{
		Result = FString::Printf(TEXT("Leg %d/%d   %s\n%s"), Voyage.Next+1, Voyage.Marks.Num(),
			*Voyage.Marks[Voyage.Next].Key, *VoyageEta());
		for (int I = 0; I < Voyage.Groups.Num(); ++I)
		{
			const int End = (I+1 < Voyage.Groups.Num() ? Voyage.Groups[I+1] : Voyage.Marks.Num()) - 1;
			if (End >= Voyage.Next) Result += TEXT("\n•  ") + Voyage.Marks[End].Key;
		}
	}
	if (!Voyage.Marks.IsEmpty())
	{
		Result += TEXT("\n") + SpeedLine;
		if (Voyage.Marks.IsValidIndex(Voyage.Next) && !VoyageFlow.IsEmpty()) Result += TEXT("\n") + VoyageFlow;
	}
	if (bRouting) Result = TEXT("Checking water depth and hazards…\n") + Result;
	else if (bConfirmClear) Result += TEXT("\nClear again to erase saved voyage");
	else if (!VoyageNotice.IsEmpty()) Result = VoyageNotice + TEXT("\n") + Result;
	if (bVoyagePilot) Result = TEXT("Pilot on • steer to take over\n") + Result;
	return Result;
}

void ASailboatPawn::VoyageCommand(FName Command)
{
	if (Command == TEXT("Pilot") && bVoyagePilot)
	{
		ReleaseVoyagePilot();
		VoyageNotice = TEXT("Pilot off");
		return;
	}
	if (!CanPlanVoyage() || bRouting) return;
	ForecastAt = -1.;
	auto* GM = GetWorld()->GetAuthGameMode<ASailingGameMode>();
	const auto& Lake = GM->GetLake();
	const auto& Spots = Lake.LaunchSpots;
	const auto Here = GetMapPosition();
	const bool Confirmed = bConfirmClear;
	bConfirmClear = false;
	VoyageNotice.Reset();
	if (Command == TEXT("Pilot"))
	{
		if (!Voyage.Marks.IsValidIndex(Voyage.Next) || !bShowGps || IsAtAnchor() || IsAtGuestPier() || IsTiedUp()
			|| FMath::Abs(Controls.Throttle)>.01 || Boat.GetConfig().HasSquareRig())
		{ VoyageNotice = TEXT("Pilot needs a GPS route, free sails and neutral"); return; }
		PassagePilot = Sailing::FAutopilot();
		bVoyagePilot = true;
		AddLogEvent(TEXT("Voyage pilot engaged"));
		VoyageNotice = TEXT("Helm only • watch for traffic and shoals");
		return;
	}
	if (Command == TEXT("Clear") || Command == TEXT("Undo")) ReleaseVoyagePilot();
	if (Command == TEXT("Prev") || Command == TEXT("Next"))
	{
		Destination = (Destination + Spots.Num() + (Command == TEXT("Next") ? 1 : -1)) % Spots.Num();
		ChartCenter = {Spots[Destination].X, Spots[Destination].Y};
		return;
	}
	if (Command == TEXT("Fit") && !Voyage.Marks.IsEmpty())
	{
		FBox2D Box(ForceInit);
		Box += Here;
		Box += Voyage.Origin;
		for (const auto& Mark : Voyage.Marks) Box += Mark.Value;
		int32 W = 1920, H = 1080;
		if (const auto* PC = GetWorld()->GetFirstPlayerController()) PC->GetViewportSize(W, H);
		const double Scale = FMath::Clamp(H / 1080., .7, 2.);
		// Leave room for tabs, prompts and the planner on the right.
		const double Span = FMath::Max(1., W / Scale);
		ChartMetersPerPixel = FMath::Clamp(FMath::Max(Box.GetSize().Y / (.58*Span),
			Box.GetSize().X / FMath::Max(1., .60*H/Scale)), .5, 900.);
		ChartCenter = Box.GetCenter() + FVector2D(0., .12*Span*ChartMetersPerPixel);
		return;
	}
	if (Command == TEXT("Focus"))
	{
		if (Voyage.Marks.IsValidIndex(Voyage.Next)) ChartCenter = Voyage.Marks[Voyage.Next].Value;
		return;
	}
	if (Command == TEXT("Clear"))
	{
		if (!Confirmed) { bConfirmClear = true; return; }
		if (!IFileManager::Get().Delete(*VoyageFile, false)) { VoyageNotice = TEXT("Could not clear checkpoint"); return; }
		Voyage = FVoyage();
		VoyageNotice = TEXT("Voyage cleared");
		return;
	}
	if (Command == TEXT("Resume"))
	{
		if (!Voyage.Marks.IsEmpty()) { VoyageNotice = TEXT("Voyage already loaded"); return; }
		FVoyage Saved;
		if (!IFileManager::Get().FileExists(*VoyageFile) || !Saved.Load(VoyageFile, VoyageWorld))
		{ VoyageNotice = TEXT("No usable checkpoint here"); return; }
		const auto P = Saved.Position;
		GM->LoadVoyageArea(P);
		if (Lake.Terrain.DepthAt(P.X, P.Y) <= Boat.GetConfig().Draft)
		{ VoyageNotice = TEXT("Saved position too shallow for this boat"); return; }
		Voyage = MoveTemp(Saved);
		TGuardValue<bool> Restore(bRestoringVoyage, true);
		ResetBoat();
		ChartCenter = P;
		VoyageNotice = TEXT("Resumed at saved position");
		return;
	}
	if (Command == TEXT("BoatSpeed")) Voyage.bBoatSpeed = true;
	else if (Command == TEXT("Faster") || Command == TEXT("Slower"))
	{
		if (Voyage.bBoatSpeed)
		{
			FVoyageForecast Performance;
			Performance.Configure(Boat.GetConfig().Type,Voyage);
			Voyage.Knots = FMath::RoundToInt(Performance.Reach);
		}
		Voyage.bBoatSpeed = false;
		Voyage.Knots = FMath::Clamp(Voyage.Knots + (Command == TEXT("Faster") ? 1 : -1), 1, 30);
	}
	else if (Command == TEXT("Undo"))
	{
		if (!Voyage.Undo()) { VoyageNotice = TEXT("No unstarted stop to undo"); return; }
		if (Voyage.Marks.IsEmpty()) IFileManager::Get().Delete(*VoyageFile, false);
	}
	else if (Command == TEXT("Port") || Command == TEXT("Mark") || Command == TEXT("Check") || Command == TEXT("Depart"))
	{
		if (Voyage.Marks.IsEmpty() && IFileManager::Get().FileExists(*VoyageFile))
		{ VoyageNotice = TEXT("Resume or clear the saved voyage first"); return; }
		const bool Depart = Command == TEXT("Depart");
		const bool Check = Depart || Command == TEXT("Check");
		if (Check && !Voyage.Marks.IsValidIndex(Voyage.Next)) { VoyageNotice = TEXT("No remaining legs"); return; }
		const bool Port = Command == TEXT("Port");
		const auto& Spot = Spots[Destination];
		const FVector2D To = Port ? FVector2D(Spot.X, Spot.Y) : ChartCenter;
		if (!Check && !Port && !GM->GetChart().Bounds.IsInsideOrOn(To))
		{ VoyageNotice = TEXT("Outside the chart"); return; }
		const FString Name = Port ? Spot.Name : FString::Printf(TEXT("Waypoint %d"), Voyage.Groups.Num()+1);
		const int Count = Voyage.Marks.Num();
		FVoyage Candidate = Voyage;
		if (!Check && !Candidate.Append(Lake, Here, Name, To, Port))
		{ VoyageNotice = TEXT("Choose a point 60 m away • 64 marks max"); return; }
		const auto From = Count > Voyage.Next ? Voyage.Marks.Last().Value : Here;
		const double ReefEast = VoyageWorld == TEXT("MiamiBimini") ? Lake.Anchor.ToMap({25.727,-79.298}).East-6000. : 1.e20;
		FChartData Chart;
		Chart.Coast = GM->GetChart().Coast;
		Chart.Docks = GM->GetChart().Docks;
		Chart.Hazards = GM->GetChart().Hazards;
		bRouting = true;
		Async(EAsyncExecution::ThreadPool, [Weak = TWeakObjectPtr<ASailboatPawn>(this), Candidate = MoveTemp(Candidate),
			Chart = MoveTemp(Chart), Depth = GM->GetStreamer().VoyageDepth(), Draft = Boat.GetConfig().Draft, ReefEast, From, Count, Here, Check, Depart,
			Local = GM->GetUnixTime()+GM->GetUtcOffsetHours()*3600.,
			Model = MakeForecast(*GM,Boat.GetConfig().Type,Voyage,true)]() mutable
		{
			if (Depart)
			{
				const auto Best = Model.BestDeparture(Candidate,Here,Chart,Depth,Draft,ReefEast);
				auto Clock = [Local](double Seconds)
				{
					const auto Date = FDateTime::FromUnixTimestamp(int64(Local+Seconds));
					return Date.ToString(TEXT("%m/%d %H:%M"));
				};
				const FString Notice = Best.WaitHours<0 ? FString(TEXT("No clear hourly departure in 24 h"))
					: FString::Printf(TEXT("Leave %s • arrive %s"),*Clock(Best.WaitHours*3600.),*Clock(Best.ArrivalSeconds));
				AsyncTask(ENamedThreads::GameThread,[Weak,Notice]()
				{
					if (auto* Pawn = Weak.Get(); Pawn && Pawn->HasActorBegunPlay())
					{
						Pawn->bRouting = false;
						Pawn->VoyageNotice = Notice;
					}
				});
				return;
			}
			if (Check)
			{
				const int32 Blocked = Model.FirstBlockedLeg(Candidate,Here,Chart,Depth,Draft,ReefEast);
				AsyncTask(ENamedThreads::GameThread,[Weak,Blocked]()
				{
					if (auto* Pawn = Weak.Get(); Pawn && Pawn->HasActorBegunPlay())
					{
						Pawn->bRouting = false;
						Pawn->VoyageNotice = Blocked == INDEX_NONE ? TEXT("Remaining legs pass the clearance check")
							: FString::Printf(TEXT("Check failed at leg %d • review route"),Blocked+1);
					}
				});
				return;
			}
			const double Start = Model.Predict(Candidate,Here,Count).Seconds;
			const bool Found = Candidate.RouteLast(From,Chart,Depth,Draft,ReefEast,&Model,Start);
			if (Found) Model.SailTurns(Candidate,From,Chart,Depth,Draft,ReefEast,Start);
			AsyncTask(ENamedThreads::GameThread, [Weak, Candidate = MoveTemp(Candidate), Found, Count]() mutable
			{
				auto* Pawn = Weak.Get();
				if (!Pawn || !Pawn->HasActorBegunPlay()) return;
				Pawn->bRouting = false;
				if (!Found)
				{
					Pawn->VoyageNotice = TEXT("No clear route within 7 days. Try a closer point.");
					return;
				}
				Candidate.Next = Pawn->Voyage.Next;
				Pawn->Voyage = MoveTemp(Candidate);
				Pawn->ForecastAt = -1.;
				Pawn->VoyageNotice = FString::Printf(TEXT("Added %d legs • %.2f m depth required"),
					Pawn->Voyage.Marks.Num()-Count, Pawn->Boat.GetConfig().Draft+.6);
				Pawn->SaveVoyage();
			});
		});
		return;
	}
	else return;
	SaveVoyage();
}

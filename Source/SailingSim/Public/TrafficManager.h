#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Race.h"
#include "RulesCoach.h"
#include "Traffic.h"
#include "PortableRandom.h"
#include "TrafficManager.generated.h"

class ASailboatPawn;
class APowerVesselActor;
class UStaticMeshComponent;
class USailingWorldSynth;

/**
 * The other vessels on the water and the races. Spawns the traffic around the player (Settings: Traffic off, light or
 * busy): AI sailboats drawn by ASailboatPawn in traffic mode, runabouts, and on the coast shrimp trawlers, a towboat
 * with barges and ships in the Houston Ship Channel. Steps the simulation (Sailing::FTrafficSim) on the game clock,
 * gives the player's boat the other hulls to bump into, sounds the vessels' whistle signals, coaches the player on
 * the rules (Sailing::FRulesCoach), and runs fleet races (Sailing::FRaceRunner) with a committee boat and marks.
 */
class ASailingGameMode;

UCLASS()
class SAILINGSIM_API ATrafficManager : public AActor
{
	GENERATED_BODY()

public:
	/** Graphics G4: the fleet for the traffic setting has been placed (the loading screen waits for it). */
	bool IsPopulated() const { return PopulatedLevel >= 0; }
	ATrafficManager();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** 0 off, 1 light, 2 busy. Replaces the traffic (races are kept). */
	void Populate(int32 Level);
	/** A race against Boats AI boats of the player's class, starting in SecondsToStart (300 for the full sequence). */
	void StartRace(int32 Boats, double SecondsToStart);
	void EndRace();
	bool IsRacing() const { return bRace; }

	const Sailing::FTrafficSim& GetSim() const { return Sim; }
	const Sailing::FRaceRunner* GetRace() const { return bRace ? &Race : nullptr; }
	const Sailing::FRulesCoach& GetCoach() const { return Coach; }
	/** What the player has heard or seen lately (signals, give-way actions, race signals), newest last. */
	const TArray<TPair<double, FString>>& GetMessages() const { return Messages; }
	/** The player's place in the race now, by progress around the course (1 = leading), or 0. */
	int32 GetRacePosition() const;

	static ATrafficManager* Find(const UWorld* World);
	/** Wide World Rendering PR 3: a horizon ship (AFarLightsActor) closing inside 8 km joins the traffic as a ship on her
	 *  lane, when traffic is on. False when it is off (the impostor then just stops being drawn). */
	bool HandOffShip(double X, double Y, double HeadingRad, std::vector<std::pair<double, double>> Route, const FString& Name);

private:
	void UpdateHarbour(const struct FLakeData& Lake, FVector2D Player, int32 Level);
	FString ActiveHarbour;
	TArray<int32> HarbourIds;
	double NextHarbourCheck = -1.;
	int32 AddSailboat(Sailing::EBoatType Type, double X, double Y, double Heading, std::vector<std::pair<double, double>> Route, const FString& Name);
	int32 AddPower(Sailing::ETrafficKind Kind, double X, double Y, double Heading, std::vector<std::pair<double, double>> Route, const FString& Name);
	void RemoveVessel(int32 Id);
	void ClearTraffic(bool bKeepRace);
	void UpdateHorns(double Now);
	void Message(const FString& Text);
	FVector2D PlayerPosition() const;
	Sailing::FVesselSnapshot PlayerSnapshot() const;

	Sailing::FTrafficSim Sim;
	/** Ship wakes (docs/ship-wake/): the power vessels whose wakes reach her, to the game mode's waves; LastWakeHeading
	 *  (by vessel id) gives each one's turn rate (a turning boat's V is not a Kelvin V: it fades). */
	void UpdateWakeSources(ASailingGameMode* GM, double PlayerX, double PlayerY);
	TMap<int32, double> LastWakeHeading;
	double LastWakeTime = -1.0;
	FString LastWakeLog;   // the carried sources' ids, logged when they change (docs/ship-wake/)
	Sailing::FRaceRunner Race;
	Sailing::FRulesCoach Coach;
	bool bRace = false;
	bool bRaceLogged = false;
	int32 CommitteeId = -1;
	Sailing::FPortableRandom Rng{ 2026 };   // online readiness (rule 5): the same traffic from the same seed on every machine

	UPROPERTY(Transient) TMap<int32, TObjectPtr<ASailboatPawn>> SailActors;
	UPROPERTY(Transient) TMap<int32, TObjectPtr<APowerVesselActor>> PowerActors;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> MarkMeshes;
	TSet<int32> RaceBoats;

	TArray<TPair<double, FString>> Messages;
	size_t EventsSeen = 0;
	double LastEventTime = -1.0;
	int32 SignalsSeen = 0;

	/** Whistle blasts queued: start, end (game seconds), pitch (Hz), loudness (0..1), and where they sound from (map m;
	 *  a vessel's blasts follow her). */
	struct FBlast { double Start, End; float Hz, Level; double X = 0.0, Y = 0.0; float UpM = 3.f; int32 Vessel = -1; };
	TArray<FBlast> Blasts;
	/** Slice sound pass: the whistle sounds from the vessel blowing it, a placed voice the loudest blast moves to. */
	UPROPERTY(Transient) TObjectPtr<USceneComponent> HornAt;
	UPROPERTY(Transient) TObjectPtr<USailingWorldSynth> HornVoice;
	double CoachTime = 0.0;
	int32 PopulatedLevel = -1;
	/** Perf 1: the game's clock (unix seconds) for the tidal current, read once a frame on the game thread. */
	double UnixNow = 0.0;
	/** docs/frame-pacing/: each AI sailboat's step named in a CPU trace ("Sailing_TrafficBoat #3 Name J22 SailboatPawn_5"), by
	 *  vessel id, made while tracing; StepTraceNames holds them in FTrafficSim::Step's order (its sailboats as listed in
	 *  GetVessels), refreshed on the game thread before each step and only read by the workers. */
	TMap<int32, FString> StepTraceLabels;
	TArray<const TCHAR*> StepTraceNames;
	void RefreshStepTraceNames();
};

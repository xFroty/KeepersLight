#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "KeeperBot.generated.h"

class AKeeperCharacter;
class AKeeperGameState;

/**
 * Plays whole runs the way a sensible player would, to check the game can be won
 * and is not a walkover. It walks, aims and holds the keys like a person, and
 * reacts a moment late. Started with -KeeperBot, never in shipping.
 *
 *   -game -KeeperBot -nullrhi -benchmark -fps=30 -unattended
 *
 * Add -KeeperBotIdle to see that doing nothing loses.
 */
UCLASS()
class UKeeperBot : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

private:
	/** What to walk to next, or null to wait by the generator. */
	AActor* Choose(AKeeperCharacter& Player, const AKeeperGameState& State) const;
	void Walk(AKeeperCharacter& Player, const FVector& Goal, float DeltaSeconds);
	/** Turns the torch on whatever is creeping up. Returns how near it is, or the largest float. */
	float Defend(AKeeperCharacter& Player, const AKeeperGameState& State);
	void Report(const AKeeperCharacter& Player, const AKeeperGameState& State) const;

	TWeakObjectPtr<AActor> Target;
	TWeakObjectPtr<AActor> Chasing;
	float ChasingFor = 0.f;
	/** Things it could not walk to. Each one is worth a look: a player may fare no better. */
	TSet<TWeakObjectPtr<const AActor>> GivenUp;
	FVector LastSpot = FVector::ZeroVector;
	float ThinkIn = 0.f;
	float StuckFor = 0.f;
	/** Which way round obstacles it is currently going. */
	float Side = 1.f;
	float AimingFor = 0.f;
	float ReportIn = 0.f;
	float MinHealth = 100.f;
	float WorstDarkness = 0.f;
	float DoneFor = 0.f;
	int32 LastDay = 0;
	bool bWasNight = false;
	bool bHolding = false;
	bool bDrivingOff = false;
	float DrivingFor = 0.f;
};

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "KeeperStalkerCheck.generated.h"

class AKeeperCharacter;
class AKeeperCreature;
class AKeeperGameState;
class AKeeperStalker;

/**
 * Puts the one that does not burn through its rules and takes its picture. Started
 * with -KeeperStalkerCheck -KeeperNoMenu, never in shipping. Logs STALKER PASS and
 * STALKER FAIL lines, ends with STALKER DONE failures=N and saves Saved/Stalker.
 */
UCLASS()
class UKeeperStalkerCheck : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

private:
	struct FStep
	{
		/** Seconds before it runs, or the most to wait for Until. */
		float Delay;
		TFunction<void()> Run;
		TFunction<bool()> Until;
	};

	void BuildSteps();
	void Add(float Delay, TFunction<void()> Run, TFunction<bool()> Until = nullptr);
	void Check(bool bPassed, const FString& What);
	void Shot(const FString& Name, bool bInterface = false);

	AKeeperCharacter* Player() const;
	AKeeperGameState* State() const;
	AKeeperStalker* Stalker() const;
	/** The ground under a point. */
	FVector Ground(float X, float Y) const;
	void LookAt(const FVector& Target);

	TArray<FStep> Steps;
	int32 Next = 0;
	int32 Failures = 0;
	float Waited = 0.f;
	FVector Was = FVector::ZeroVector;
	float HealthBefore = 0.f;
	float Since = 0.f;
};

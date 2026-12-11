#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "KeeperWreckTest.generated.h"

class AKeeperCharacter;
class AKeeperWreck;

/**
 * Photographs the wreck by day and night, then walks the keeper out to the chest and
 * back on its own feet, steps off the sand once, and last leaves it out there for the water. Started with
 * -KeeperWreck, never in shipping; add -KeeperNoMenu -KeeperDay=900. Pictures land
 * in Saved/Wreck and the log ends with WRECK DONE failures=N.
 */
UCLASS()
class UKeeperWreckTest : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

private:
	struct FStep
	{
		float Delay;
		TFunction<void()> Run;
		/** When set, the step runs as soon as this holds, or after Delay at the latest. */
		TFunction<bool()> Until;
		/** Runs every frame while the step waits. */
		TFunction<void()> Drive;
	};

	void Plan();
	void Add(float Delay, TFunction<void()> Run, TFunction<bool()> Until = nullptr, TFunction<void()> Drive = nullptr);
	/** Hangs the keeper's eyes at a point, looking at another, and takes the picture after a while. */
	void Picture(const TCHAR* Name, const FVector& Eye, const FVector& Target, float Settle = 2.5f);
	void Shot(const TCHAR* Name);
	/** Walks to a spot on the keeper's own feet, then says whether it got there. */
	void WalkTo(const FVector& Spot, const TCHAR* What);
	void SetFeet(bool bOnTheGround);
	void LookAt(const FVector& Target);
	void Check(bool bPassed, const FString& What);

	AKeeperCharacter* Player() const;
	AKeeperWreck* Wreck() const;

	TArray<FStep> Steps;
	int32 Next = 0;
	float Waited = 0.f;
	int32 Failures = 0;
	float HealthBefore = 100.f;
	int32 FlaresBefore = 0;
	int32 FuelBefore = 0;
};

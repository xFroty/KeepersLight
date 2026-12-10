#pragma once

#include "CoreMinimal.h"
#include "Creature/KeeperCreature.h"
#include "Subsystems/WorldSubsystem.h"
#include "KeeperSmokeTest.generated.h"

/**
 * Plays a short scripted run in the real game and reports what worked.
 * Started with -KeeperSmoke (a winning run) or -KeeperSmokeLose, never in shipping.
 */
UCLASS()
class UKeeperSmokeTest : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

private:
	struct FStep
	{
		float Delay;
		TFunction<void()> Run;
		/** When set, the step runs as soon as this holds, or after Delay at the latest. */
		TFunction<bool()> Until;
	};

	void BuildSteps();
	void Add(float Delay, TFunction<void()> Run, TFunction<bool()> Until = nullptr);
	void Check(bool bPassed, const FString& What);
	void Shot(const FString& Name);
	/** Presses or releases a key the way the keyboard would, through the input bindings. */
	void Key(const struct FKey& Pressed, bool bDown);
	void Finish();
	void FillTank();

	class AKeeperCharacter* Player() const;
	class AKeeperGameState* State() const;
	void Stand(const FVector& Location);
	void LookAt(const FVector& Target);

	TArray<FStep> Steps;
	int32 Next = 0;
	float Waited = 0.f;
	int32 Failures = 0;
	float HealthBefore = 0.f;
	FVector WalkFrom = FVector::ZeroVector;
	/** The kind of thing the E key was pressed on. */
	int32 Held = 0;
	/** The one the beam is being tried on. */
	TWeakObjectPtr<AKeeperCreature> Prey;
	TWeakObjectPtr<class AKeeperKeg> Keg;
};

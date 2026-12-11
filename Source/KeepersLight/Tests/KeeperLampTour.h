#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "KeeperLampTour.generated.h"

class AKeeperCharacter;
class AKeeperCreature;
class AKeeperGameState;
class AKeeperLampWheel;
class AKeeperVessel;

/**
 * Works the great lamp through a scripted night, with vessels of both kinds, and
 * takes a picture of each moment into Saved/LampTour. Started with -KeeperLampTour
 * (with -KeeperNoMenu), never in shipping.
 */
UCLASS()
class UKeeperLampTour : public UTickableWorldSubsystem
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
	};

	void BuildSteps();
	void Add(float Delay, TFunction<void()> Run);
	void Check(bool bPassed, const FString& What);
	void Shot(const FString& Name);
	void Key(const struct FKey& Pressed, bool bDown);
	/** Sends a vessel and turns the lamp a little to one side of it, so it shows unlit. */
	void SendVessel(bool bReal);
	void AimAtVessel(float Aside = 0.f);
	/** Puts the keeper before the tower door, and turns them to it once their feet are down. */
	void StandAtDoor();
	void FaceDoor();
	void Face(const FVector& Target);

	AKeeperCharacter* Player() const;
	AKeeperGameState* State() const;
	AKeeperLampWheel* Wheel() const;

	TArray<FStep> Steps;
	int32 Next = 0;
	float Waited = 0.f;
	int32 Failures = 0;
	int32 FlaresBefore = 0;
	float Before = 0.f;
	TWeakObjectPtr<AKeeperVessel> Vessel;
	TWeakObjectPtr<AKeeperCreature> Prey;
};

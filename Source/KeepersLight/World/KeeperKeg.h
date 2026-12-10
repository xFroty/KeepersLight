#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/KeeperInteractable.h"
#include "KeeperKeg.generated.h"

class UKeeperFlame;
class UKeeperLightSource;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * A red drum of lamp spirit. A flare sets it off, taking everything around it,
 * the keeper too if they stand close, and leaving the ground burning for a
 * while. Another is rolled out each morning.
 */
UCLASS()
class AKeeperKeg : public AActor, public IKeeperInteractable
{
	GENERATED_BODY()

public:
	AKeeperKeg();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	virtual FString GetPrompt(const AKeeperCharacter& Player) const override;
	virtual void Interact(AKeeperCharacter& Player) override {}

	bool IsFull() const { return bFull; }

	/** Goes up after Delay seconds, if it has not already. */
	void Light(float Delay = 0.f);

private:
	void Explode();
	void Restore();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Drum;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UKeeperFlame> Pool;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Glare;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UKeeperLightSource> Zone;

	bool bFull = true;
	/** Counts down to the blast once lit; below zero when not. */
	float Fuse = -1.f;
	/** Seconds the ground has left to burn, and since the blast. */
	float Burning = 0.f;
	float Since = 0.f;
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/KeeperInteractable.h"
#include "KeeperLamp.generated.h"

class UAudioComponent;
class UKeeperFlame;
class UKeeperLightSource;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * A barrel stove fed with wood. While it burns it keeps a circle the drowned
 * will not enter, burns any that do, and warms the keeper. A flare shot into it
 * sends it up all at once.
 */
UCLASS()
class AKeeperLamp : public AActor, public IKeeperInteractable
{
	GENERATED_BODY()

public:
	AKeeperLamp();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	virtual FString GetPrompt(const AKeeperCharacter& Player) const override;
	virtual void Interact(AKeeperCharacter& Player) override;

	bool IsBurning() const { return BurnSeconds > 0.f; }

	/** A flare has landed in it: a burst of fire, and it is alight whether it was or not. */
	void Flare();

private:
	void Refresh();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UKeeperFlame> Fire;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Flame;

	/** Glow from the air holes, which fills the barrel's own shadow. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Embers;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UKeeperLightSource> Zone;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Crackle;

	float BurnSeconds = 0.f;
	/** 1 as a flare sets it off, fading to 0. */
	float Burst = 0.f;
};

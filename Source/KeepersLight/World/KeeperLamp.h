#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/KeeperInteractable.h"
#include "KeeperLamp.generated.h"

class UAudioComponent;
class UKeeperLightSource;
class UPointLightComponent;
class UStaticMeshComponent;

/** A barrel stove fed with wood. It makes a small safe circle while it burns. */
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

private:
	void Refresh();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Fire;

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
};

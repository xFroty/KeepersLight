#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/KeeperInteractable.h"
#include "KeeperChest.generated.h"

class UBoxComponent;
class UPointLightComponent;
class UStaticMeshComponent;

/** The sea chest in the wreck: flares or fuel and one more upgrade, once a night. */
UCLASS()
class AKeeperChest : public AActor, public IKeeperInteractable
{
	GENERATED_BODY()

public:
	AKeeperChest();

	virtual void Tick(float DeltaSeconds) override;

	virtual FString GetPrompt(const AKeeperCharacter& Player) const override;
	virtual float GetHoldSeconds(const AKeeperCharacter& Player) const override;
	virtual void Interact(AKeeperCharacter& Player) override;

	bool IsStocked() const { return bStocked; }
	/** The sea has filled it again. */
	void Restock() { bStocked = true; }

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Lid;

	/** What the keeper aims at, lid and all. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Target;

	/** A faint gleam off the brass, to find it by in the dark. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Gleam;

	/** How far the lid has swung, 0 shut to 1 open. */
	float Open = 0.f;
	bool bStocked = true;
};

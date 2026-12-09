#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/KeeperInteractable.h"
#include "KeeperRadio.generated.h"

class AKeeperGameState;
class AKeeperGenerator;
class UBoxComponent;
class UPointLightComponent;

/**
 * The harbour's set in the shed. With the generator seen to, the keeper can rest
 * beside it until dusk instead of waiting out the afternoon.
 */
UCLASS()
class AKeeperRadio : public AActor, public IKeeperInteractable
{
	GENERATED_BODY()

public:
	AKeeperRadio();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	virtual FString GetPrompt(const AKeeperCharacter& Player) const override;
	virtual float GetHoldSeconds(const AKeeperCharacter& Player) const override;
	virtual void Interact(AKeeperCharacter& Player) override;

	/** Day, the generator going, and enough afternoon left to be worth skipping. */
	bool CanRest() const;

private:
	/** The set itself is part of the scenery; this is what the keeper aims at. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Target;

	/** The dial glows while the harbour is listening. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Dial;

	TWeakObjectPtr<AKeeperGenerator> Generator;
};

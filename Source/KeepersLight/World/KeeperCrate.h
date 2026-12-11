#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/KeeperInteractable.h"
#include "KeeperCrate.generated.h"

class UBoxComponent;
class UPointLightComponent;

/** Stores from a boat that was shown the way in. It washes up on that side and waits to be fetched. */
UCLASS()
class AKeeperCrate : public AActor, public IKeeperInteractable
{
	GENERATED_BODY()

public:
	AKeeperCrate();

	virtual void Tick(float DeltaSeconds) override;

	virtual FString GetPrompt(const AKeeperCharacter& Player) const override;
	virtual void Interact(AKeeperCharacter& Player) override;

	/** Floats one in to the shore on this bearing. */
	static AKeeperCrate* Wash(UWorld* World, float Bearing);

	/** Where it comes to rest. */
	FVector GetRest() const { return Rest; }

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Target;

	/** A slow glimmer, so it can be found in the dark. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Glimmer;

	FVector Afloat = FVector::ZeroVector;
	FVector Rest = FVector::ZeroVector;
	float Age = 0.f;
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Player/KeeperCharacter.h"
#include "World/KeeperInteractable.h"
#include "KeeperPickup.generated.h"

class UStaticMeshComponent;

/** A bit of wood, fuel or scrap. Once taken it returns the next morning. */
UCLASS()
class AKeeperPickup : public AActor, public IKeeperInteractable
{
	GENERATED_BODY()

public:
	AKeeperPickup();

	virtual void BeginPlay() override;
	virtual void OnConstruction(const FTransform& Transform) override;

	virtual FString GetPrompt(const AKeeperCharacter& Player) const override;
	virtual void Interact(AKeeperCharacter& Player) override;

	bool IsAvailable() const { return !IsHidden(); }

	UPROPERTY(EditAnywhere, Category = "Pickup")
	EKeeperResource Resource = EKeeperResource::Wood;

	UPROPERTY(EditAnywhere, Category = "Pickup", meta = (ClampMin = 1))
	int32 Amount = 1;

private:
	void SetAvailable(bool bAvailable);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Mesh;
};

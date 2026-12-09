#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/KeeperInteractable.h"
#include "KeeperFuseBox.generated.h"

class AKeeperGenerator;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/** The breaker on the tower wall. When the storm trips it the keeper has to walk over and throw it back. */
UCLASS()
class AKeeperFuseBox : public AActor, public IKeeperInteractable
{
	GENERATED_BODY()

public:
	AKeeperFuseBox();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	virtual FString GetPrompt(const AKeeperCharacter& Player) const override;
	virtual float GetHoldSeconds(const AKeeperCharacter& Player) const override;
	virtual void Interact(AKeeperCharacter& Player) override;

private:
	bool IsTripped() const;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Box;

	/** A small warning lamp so it can be found in the dark. It keeps nothing away. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Warning;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Lamps;

	TWeakObjectPtr<AKeeperGenerator> Generator;
};

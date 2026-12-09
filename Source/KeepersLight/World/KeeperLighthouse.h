#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KeeperLighthouse.generated.h"

class AKeeperGenerator;
class UPointLightComponent;
class USpotLightComponent;
class UStaticMeshComponent;

/** The tower. Its beam sweeps the sea while the generator runs. */
UCLASS()
class AKeeperLighthouse : public AActor
{
	GENERATED_BODY()

public:
	AKeeperLighthouse();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Tower;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Roof;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Lantern;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> Beam;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Glow;

	TWeakObjectPtr<AKeeperGenerator> Generator;
};

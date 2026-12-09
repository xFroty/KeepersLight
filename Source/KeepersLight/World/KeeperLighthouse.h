#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KeeperLighthouse.generated.h"

class AKeeperGenerator;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class USpotLightComponent;
class UStaticMeshComponent;

/** The tower. Its two beams sweep the sea while the generator runs. */
UCLASS()
class AKeeperLighthouse : public AActor
{
	GENERATED_BODY()

public:
	AKeeperLighthouse();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void SetPowered(bool bPowered);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Tower;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Lens;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Lantern;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> Beam;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> BackBeam;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Glow;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LensMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> WindowMaterial;

	TWeakObjectPtr<AKeeperGenerator> Generator;
};

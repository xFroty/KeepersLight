#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/KeeperInteractable.h"
#include "KeeperGenerator.generated.h"

class UKeeperLightSource;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Starts broken. Repaired with scrap and fed with fuel, it powers the floodlights
 * around the lighthouse and the beam, but only burns fuel at night.
 */
UCLASS()
class AKeeperGenerator : public AActor, public IKeeperInteractable
{
	GENERATED_BODY()

public:
	AKeeperGenerator();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	virtual FString GetPrompt(const AKeeperCharacter& Player) const override;
	virtual void Interact(AKeeperCharacter& Player) override;

	bool IsRepaired() const { return bRepaired; }
	bool IsRunning() const;
	float GetFuel() const { return Fuel; }

	static constexpr int32 RepairScrap = 3;

private:
	void Refresh();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Motor;

	UPROPERTY(VisibleAnywhere)
	TArray<TObjectPtr<UStaticMeshComponent>> LampFaces;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> LampMaterials;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Floodlight;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UKeeperLightSource> Zone;

	bool bRepaired = false;
	float Fuel = 0.f;
};

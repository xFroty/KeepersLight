#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/KeeperInteractable.h"
#include "KeeperGenerator.generated.h"

class UAudioComponent;
class UKeeperLightSource;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Starts broken. Repaired with scrap and fed with fuel, it powers the floodlights
 * around the lighthouse and the great lamp, but only burns fuel at night. The
 * storm can stall it or trip the breaker between it and the lamps.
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
	virtual float GetHoldSeconds(const AKeeperCharacter& Player) const override;
	virtual void Interact(AKeeperCharacter& Player) override;

	bool IsRepaired() const { return bRepaired; }
	bool IsStalled() const { return bStalled; }
	bool IsTripped() const { return bTripped; }
	/** The engine is turning. */
	bool IsRunning() const { return bRepaired && !bStalled && Fuel > 0.f; }
	/** The lamps are getting power. */
	bool IsPowering() const { return IsRunning() && !bTripped; }
	float GetFuel() const { return Fuel; }

	void Stall();
	/** One blow from something outside: fuel spills, and enough of them stop it. */
	void Batter();
	void TripBreaker();
	void ResetBreaker();

	static constexpr int32 RepairScrap = 3;

private:
	void Refresh();
	bool IsFull() const;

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

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Engine;

	bool bRepaired = false;
	bool bStalled = false;
	bool bTripped = false;
	float Fuel = 0.f;
	int32 Dents = 0;
};

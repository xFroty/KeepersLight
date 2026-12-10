#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/KeeperInteractable.h"
#include "KeeperBench.generated.h"

class UBoxComponent;
class UStaticMeshComponent;

/** The workbench in the shed, where scrap and fuel are packed into flares. */
UCLASS()
class AKeeperBench : public AActor, public IKeeperInteractable
{
	GENERATED_BODY()

public:
	AKeeperBench();

	virtual void BeginPlay() override;

	virtual FString GetPrompt(const AKeeperCharacter& Player) const override;
	virtual float GetHoldSeconds(const AKeeperCharacter& Player) const override;
	virtual void Interact(AKeeperCharacter& Player) override;

	static bool CanPack(const AKeeperCharacter& Player);

	static constexpr int32 ScrapPerPack = 1;
	static constexpr int32 FuelPerPack = 1;
	static constexpr int32 FlaresPerPack = 3;

private:
	/** The bench top, which belongs to the shed's mesh: this is only what the keeper aims at. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Target;

	UPROPERTY(VisibleAnywhere)
	TArray<TObjectPtr<UStaticMeshComponent>> Shells;

	UPROPERTY(VisibleAnywhere)
	TArray<TObjectPtr<UStaticMeshComponent>> Caps;
};

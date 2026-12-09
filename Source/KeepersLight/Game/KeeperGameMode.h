#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Rules/KeeperClock.h"
#include "KeeperGameMode.generated.h"

class AKeeperCreature;

/** Sets up the run and sends creatures out of the sea each night. */
UCLASS()
class AKeeperGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AKeeperGameMode();

	virtual void StartPlay() override;

	const TArray<TObjectPtr<AKeeperCreature>>& GetCreatures() const { return Creatures; }

	/** Distance from the island's centre at which creatures come ashore. */
	UPROPERTY(EditAnywhere, Category = "Night")
	float ShoreRadius = 3600.f;

private:
	void HandlePhase(EKeeperPhase Phase);
	void SpawnCreatures(int32 Count);
	void RemoveCreatures();

	UPROPERTY()
	TArray<TObjectPtr<AKeeperCreature>> Creatures;
};

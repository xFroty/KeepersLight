#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Rules/KeeperClock.h"
#include "Rules/KeeperNight.h"
#include "KeeperGameMode.generated.h"

class AKeeperCreature;
class AKeeperGenerator;
class AKeeperShip;

/** Runs the story of a night: what comes out of the sea, what the storm breaks and what the radio says. */
UCLASS()
class AKeeperGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AKeeperGameMode();

	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	const TArray<TObjectPtr<AKeeperCreature>>& GetCreatures() const { return Creatures; }

	AKeeperShip* GetShip() const { return Ship; }

	/** One of them has been destroyed. */
	void NoteDeath(AKeeperCreature& Creature);

	int32 GetBurned() const { return Burned; }

	/** One more comes ashore: out of sight on the shore, or at At when a test wants it somewhere. */
	AKeeperCreature* SpawnCreature(const FVector* At = nullptr);

	/** Does one piece of storm damage now. */
	void Strike(EKeeperStormEvent Event);

	/** Tests turn the scripted storm damage off so it does not get in their way. */
	bool bStormDamage = true;

	/** Distance from the island's centre at which creatures come ashore. */
	UPROPERTY(EditAnywhere, Category = "Night")
	float ShoreRadius = 3600.f;

private:
	void HandlePhase(EKeeperPhase Phase);
	/** Puts the Marigold on the horizon, due abreast of the island at dawn. */
	void SendShip();

	UPROPERTY()
	TArray<TObjectPtr<AKeeperCreature>> Creatures;

	UPROPERTY()
	TObjectPtr<AKeeperShip> Ship;

	TWeakObjectPtr<AKeeperGenerator> Generator;
	TArray<FKeeperStormBeat> Beats;
	int32 NextBeat = 0;
	int32 ToSpawn = 0;
	float SpawnIn = 0.f;
	int32 Burned = 0;
};

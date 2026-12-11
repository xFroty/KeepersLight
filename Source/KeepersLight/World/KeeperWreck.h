#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KeeperWreck.generated.h"

class AKeeperCharacter;
class AKeeperChest;
class AKeeperCreature;
class AKeeperGameMode;
class AKeeperGameState;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/**
 * The wreck of the Constance, on a reef off the island, and the tide that opens the way to her.
 *
 * In the middle of every night the water draws off and a bar of sand stands up out
 * of it, from the shore to the reef. A keeper still out there when it comes back is
 * hurt and thrown up on the beach. Spawned by the game mode; it runs itself from the clock.
 */
UCLASS()
class AKeeperWreck : public AActor
{
	GENERATED_BODY()

public:
	AKeeperWreck();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** 0 with the tide in, 1 with the sand fully out. */
	float GetEbb() const { return Ebb; }
	AKeeperChest* GetChest() const { return Chest; }

	/** Tests set this to photograph the low tide by day; below 0 the clock decides. */
	float HeldEbb = -1.f;

private:
	/** Puts the sea, the sand and the foam where this much ebb has them. */
	void Pour();
	/** Announces the tide, warns of its turn and wakes what sleeps round the wreck. */
	void Watch(AKeeperGameState& State, AKeeperGameMode& Mode, AKeeperCharacter& Keeper);
	/** The water takes the sand back, with whatever is still on it. */
	void Flood(AKeeperGameState& State, AKeeperGameMode& Mode, AKeeperCharacter& Keeper);
	/** Throws the keeper back up the beach: hurt but never killed by the turning tide, unharmed for trying it while it is in. */
	void Wash(AKeeperGameState& State, AKeeperCharacter& Keeper, bool bCaughtByTide = true);
	/** A few of them come up round the wreck. */
	void Rouse(AKeeperGameState& State, AKeeperGameMode& Mode);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Bar;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Reef;

	/** The island's sea, which this lowers and raises. */
	UPROPERTY(Transient)
	TObjectPtr<AActor> Sea;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> SandLook;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ReefLook;

	UPROPERTY(Transient)
	TObjectPtr<AKeeperChest> Chest;

	/** Those that rose round her tonight. */
	TArray<TWeakObjectPtr<AKeeperCreature>> Risen;

	float Ebb = 0.f;
	/** The night the flags below belong to. */
	int32 Night = 0;
	bool bAnnounced = false;
	bool bWarned = false;
	bool bUrged = false;
	bool bRoused = false;
};

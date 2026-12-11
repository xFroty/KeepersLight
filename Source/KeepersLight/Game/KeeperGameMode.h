#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Rules/KeeperClock.h"
#include "Rules/KeeperNight.h"
#include "KeeperGameMode.generated.h"

class AKeeperCreature;
class AKeeperGenerator;
class AKeeperShip;
class AKeeperStalker;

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

	/** The one that does not burn. It is always there, mostly under the sea. */
	AKeeperStalker* GetStalker() const { return Stalker; }

	/** The great one, while it is ashore. */
	AKeeperCreature* GetCaptain() const;
	/** Where the last party came ashore, while that is still news. */
	bool GetLanding(FVector& Where) const;

	/** One of them has been destroyed. */
	void NoteDeath(AKeeperCreature& Creature);
	void NoteKeg() { ++KegsBlown; }
	int32 GetKegsBlown() const { return KegsBlown; }

	int32 GetBurned() const { return Burned; }

	/** One more comes ashore: at At, which is a point a man's height above the ground. */
	AKeeperCreature* SpawnCreature(EKeeperBreed Breed, const FVector& At);
	/** A few more rise round a spot. */
	void CallUp(EKeeperBreed Breed, int32 Count, const FVector& Round);
	/** Sends one back into the sea before its time, unburned. */
	void Withdraw(AKeeperCreature& Creature);

	/** Does one piece of storm damage now. */
	void Strike(EKeeperStormEvent Event);

	/** Sends a party up the shore on this bearing, and says so. */
	void LandAt(const FKeeperWave& Wave, float Yaw);

	/** Tests turn these off so they do not get in their way. */
	bool bStormDamage = true;
	bool bWaves = true;
	bool bDares = true;
	bool bStalker = true;
	/** Vessels calling from the water; see AKeeperVesselWatch. */
	bool bVessels = true;
	/** The low tide and the wreck it uncovers. */
	bool bWreck = true;

	/** Distance from the island's centre at which creatures come ashore. */
	UPROPERTY(EditAnywhere, Category = "Night")
	float ShoreRadius = 3600.f;

private:
	struct FArrival
	{
		EKeeperBreed Breed;
		float Yaw;
		float In;
	};

	void HandlePhase(EKeeperPhase Phase);
	/** Sends a party up one part of the shore, away from the keeper. */
	void Land(const FKeeperWave& Wave);
	/** Puts the Marigold on the horizon, due abreast of the island at dawn. */
	void SendShip();

	UPROPERTY()
	TArray<TObjectPtr<AKeeperCreature>> Creatures;

	UPROPERTY()
	TObjectPtr<AKeeperShip> Ship;

	UPROPERTY()
	TObjectPtr<AKeeperStalker> Stalker;

	TWeakObjectPtr<AKeeperGenerator> Generator;
	TArray<FKeeperStormBeat> Beats;
	int32 NextBeat = 0;
	TArray<FKeeperWave> Tide;
	int32 NextWave = 0;
	TArray<FArrival> Arrivals;
	FVector Landing = FVector::ZeroVector;
	float LandingNews = 0.f;
	int32 KegsBlown = 0;
	int32 Burned = 0;
};

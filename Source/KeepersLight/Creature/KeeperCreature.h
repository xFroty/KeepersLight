#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Rules/KeeperCreatureRules.h"
#include "KeeperCreature.generated.h"

class UStaticMeshComponent;

/**
 * What comes out of the sea at night. It walks straight at the keeper in the
 * dark, circles when the keeper stands in light and flees when lit itself.
 */
UCLASS()
class AKeeperCreature : public ACharacter
{
	GENERATED_BODY()

public:
	AKeeperCreature();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	EKeeperCreatureMood GetMood() const { return Mood; }

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Body;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Head;

	EKeeperCreatureMood Mood = EKeeperCreatureMood::Hunt;
	float AttackCooldown = 0.f;
	/** Which way round the light this one circles. */
	float CircleSide = 1.f;
};

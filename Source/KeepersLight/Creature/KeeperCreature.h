#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Rules/KeeperCreatureRules.h"
#include "KeeperCreature.generated.h"

class UAnimSequence;
class UKeeperLightSubsystem;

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
	/** The closest direction to Goal that is neither blocked nor, when asked, lit. */
	FVector Steer(const FVector& Goal, const AActor* Prey, const UKeeperLightSubsystem& Lights, bool bAvoidLight);

	/** Picks the clip that fits what it is doing. */
	void Animate();

	UPROPERTY()
	TObjectPtr<UAnimSequence> IdleClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> WalkClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> AttackClip;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> Playing;

	EKeeperCreatureMood Mood = EKeeperCreatureMood::Hunt;
	float AttackCooldown = 0.f;
	/** Time left in the swing, and until the claws land. */
	float SwingTime = 0.f;
	float StrikeIn = 0.f;
	/** Which way round obstacles and light this one goes first. */
	float CircleSide = 1.f;
};

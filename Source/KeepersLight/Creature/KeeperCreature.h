#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Rules/KeeperCreatureRules.h"
#include "KeeperCreature.generated.h"

class UAnimSequence;
class UKeeperLightSubsystem;

/**
 * What comes out of the sea at night. It walks straight at the keeper in the
 * dark, circles when the keeper stands in light and flees when lit itself, and
 * for a few seconds after.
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

	/** Later nights bring faster ones. */
	void SetNight(int32 Night);

	/** Back into the sea and gone: dawn, or the run is over. */
	void Retreat();

private:
	/** The closest direction to Goal that is neither blocked nor, when asked, lit. */
	FVector Steer(const FVector& Goal, const AActor* Prey, const UKeeperLightSubsystem& Lights, bool bAvoidLight);

	/** Picks the clip that fits what it is doing. */
	void Animate();
	/** Groans now and then so it can be heard before it is seen. */
	void Voice(float DeltaSeconds);

	UPROPERTY()
	TObjectPtr<UAnimSequence> IdleClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> WalkClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> AttackClip;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> Playing;

	EKeeperCreatureMood Mood = EKeeperCreatureMood::Hunt;
	float HuntSpeed = 300.f;
	float FrightSeconds = 4.f;
	/** Time left backing off after light touched it. */
	float Fright = 0.f;
	float AttackCooldown = 0.f;
	/** Time left in the swing, and until the claws land. */
	float SwingTime = 0.f;
	float StrikeIn = 0.f;
	/** Which way round obstacles and light this one goes first. */
	float CircleSide = 1.f;
	/** Time left climbing out of the surf. */
	float Rising = 0.f;
	float NextGroan = 2.f;
	float HissCooldown = 0.f;
	bool bRetreating = false;
};

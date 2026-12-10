#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Rules/KeeperCreatureRules.h"
#include "Rules/KeeperNight.h"
#include "KeeperCreature.generated.h"

class AKeeperCharacter;
class AKeeperGenerator;
class UAnimSequence;
class UAudioComponent;
class UKeeperLightSubsystem;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * What comes out of the sea at night, in four sizes.
 *
 * The common ones walk straight at the keeper in the dark, circle when the keeper
 * stands in light and flee when lit themselves. Kept waiting too long, one will
 * shriek and rush in through the light. The big ones do not mind light at all:
 * they make for the power. Enough heat from the beam, a flare or burning fuel
 * takes any of them apart.
 */
UCLASS()
class AKeeperCreature : public ACharacter
{
	GENERATED_BODY()

public:
	AKeeperCreature();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Settles what it is and how hard the night has made it. Call right after spawning. */
	void Become(EKeeperBreed Kind, int32 Night);

	EKeeperBreed GetBreed() const { return Breed; }
	EKeeperCreatureMood GetMood() const { return Mood; }
	/** Rushing the keeper, light or no light. */
	bool IsCharging() const { return Daring > 0.f; }

	/** Back into the sea and gone: dawn, or the run is over. */
	void Retreat();

	/** Heat from the beam, a flare or fire. bHolds pins it where it stands. Returns false when it cannot be hurt. */
	bool Burn(float Damage, bool bHolds);

	bool IsDead() const { return bDead; }
	float GetVitality() const { return Vitality; }
	float GetVitalityShare() const { return FMath::Clamp(Vitality / MaxVitality, 0.f, 1.f); }

	/** The axis and girth of the body, which beams and flares are tested against. */
	void GetBody(FVector& Low, FVector& High, float& Radius) const;

	/** Tests turn the rushes off so they do not get in their way. */
	bool bDares = true;

private:
	/** The common ones: hunt in the dark, circle the light, now and then dare it. */
	void Prowl(float DeltaSeconds, AKeeperCharacter& Player, const UKeeperLightSubsystem& Lights);
	/** The big ones: make for the power, and for the keeper if they get in the way. */
	void Besiege(float DeltaSeconds, AKeeperCharacter& Player, const UKeeperLightSubsystem& Lights);

	void Dare();
	/** The rush is over: back out of the light to work up to another. */
	void Slink();
	/** Starts a swing; the claws land a moment later. */
	void Swing();
	/** The closest direction to Goal that is neither blocked nor, when asked, lit. */
	FVector Steer(const FVector& Goal, const AActor* Prey, const UKeeperLightSubsystem& Lights, bool bAvoidLight);
	/** How near it has to be to strike. */
	float Reach() const;
	bool IsBig() const;

	/** Picks the clip that fits what it is doing. */
	void Animate();
	/** Groans now and then so it can be heard before it is seen. */
	void Voice(float DeltaSeconds);
	/** The ground shakes under the big ones. */
	void Tread(float DeltaSeconds);
	/** The glow, the flames and the hiss of something being burned. */
	void Smoulder(float DeltaSeconds);
	void Die();

	/** Flames that lick up it while it burns. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Flames;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Glow;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> HideMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Hide;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Eyes;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Flame;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Sizzle;

	UPROPERTY()
	TObjectPtr<UAnimSequence> IdleClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> WalkClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> AttackClip;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> Playing;

	TWeakObjectPtr<AKeeperGenerator> Generator;
	TWeakObjectPtr<AActor> Breaker;
	EKeeperBreed Breed = EKeeperBreed::Drowned;
	EKeeperCreatureMood Mood = EKeeperCreatureMood::Hunt;
	float HuntSpeed = 300.f;
	float FrightSeconds = 4.f;
	float Blow = 22.f;
	float Size = 1.f;
	int32 Night = 1;
	/** Time left backing off after light touched it. */
	float Fright = 0.f;
	/** How long it has been kept waiting at the edge of the light, and how long it will put up with. */
	float Nerve = 0.f;
	float Patience = 10.f;
	/** Time left in a rush, the shriek before it included. */
	float Daring = 0.f;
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
	/** Until the Captain next calls more up out of the sea. */
	float NextCall = 14.f;
	/** Ground covered since the last footfall. */
	float Stride = 0.f;
	float Vitality = 100.f;
	float MaxVitality = 100.f;
	/** Time left alight from heat that has just touched it, and held fast by it. */
	float Seared = 0.f;
	float Held = 0.f;
	/** How long it has been coming apart. */
	float Dying = 0.f;
	bool bRetreating = false;
	bool bDead = false;
};

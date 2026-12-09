#include "Creature/KeeperCreature.h"

#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Game/KeeperGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/KeeperCharacter.h"
#include "UObject/ConstructorHelpers.h"
#include "World/KeeperLightSource.h"

namespace
{
	constexpr float HuntSpeed = 330.f;
	constexpr float StalkSpeed = 220.f;
	constexpr float FleeSpeed = 520.f;
	constexpr float AttackRange = 150.f;
	constexpr float AttackDamage = 22.f;
	constexpr float AttackInterval = 1.4f;
	/** Matches the swing in the attack animation: the keeper can still step back. */
	constexpr float WindUp = 0.5f;
	constexpr float SwingLength = 1.f;
	/** Ground speed at which the walk clip plays at its own pace. */
	constexpr float WalkClipSpeed = 170.f;
	/** How far ahead it looks for the edge of a light. */
	constexpr float LightProbe = 130.f;
	constexpr float ObstacleProbe = 150.f;
	constexpr float SeaDepth = -60.f;
	constexpr float ShoreRadius = 3600.f;
}

AKeeperCreature::AKeeperCreature()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(40.f, 100.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bRunPhysicsWithNoController = true;
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.f, 360.f, 0.f);
	bUseControllerRotationYaw = false;

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Figure(TEXT("/Game/KeepersLight/Art/Creature/SK_Drowned.SK_Drowned"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Idle(TEXT("/Game/KeepersLight/Art/Creature/A_Drowned_Idle.A_Drowned_Idle"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Walk(TEXT("/Game/KeepersLight/Art/Creature/A_Drowned_Walk.A_Drowned_Walk"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Attack(TEXT("/Game/KeepersLight/Art/Creature/A_Drowned_Attack.A_Drowned_Attack"));
	IdleClip = Idle.Object;
	WalkClip = Walk.Object;
	AttackClip = Attack.Object;

	// The model stands on its origin and is a little taller than a man.
	GetMesh()->SetSkeletalMeshAsset(Figure.Object);
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -102.f));
	GetMesh()->SetRelativeScale3D(FVector(1.08f));
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AKeeperCreature::BeginPlay()
{
	Super::BeginPlay();
	CircleSide = FMath::RandBool() ? 1.f : -1.f;
}

void AKeeperCreature::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AttackCooldown = FMath::Max(0.f, AttackCooldown - DeltaSeconds);
	SwingTime = FMath::Max(0.f, SwingTime - DeltaSeconds);
	Animate();

	AKeeperCharacter* Player = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (!Player || !State || !State->IsPlaying())
	{
		return;
	}

	const UKeeperLightSubsystem* Lights = GetWorld()->GetSubsystem<UKeeperLightSubsystem>();
	const FVector Here = GetActorLocation();
	// Fleeing can carry it off the shore; it wades back in rather than falling forever.
	if (Here.Z < SeaDepth)
	{
		SetActorLocation(Here.GetSafeNormal2D() * ShoreRadius + FVector(0.f, 0.f, 220.f));
		GetCharacterMovement()->StopMovementImmediately();
		return;
	}
	const FVector ToPlayer = Player->GetActorLocation() - Here;
	const FVector Direction = ToPlayer.GetSafeNormal2D();

	Mood = KeeperCreatureRules::Decide(Lights->IsLit(Here), Lights->IsLit(Player->GetActorLocation()),
		ToPlayer.Size2D(), AttackRange);

	FVector Wish = FVector::ZeroVector;
	float Speed = HuntSpeed;
	switch (Mood)
	{
	case EKeeperCreatureMood::Flee:
	{
		// Straight out of whichever light caught it.
		const UKeeperLightSource* Source = Lights->FindCovering(Here);
		const FVector Out = Source ? (Here - Source->GetComponentLocation()).GetSafeNormal2D() : -Direction;
		Wish = Steer(Out, Player, *Lights, false);
		Speed = FleeSpeed;
		break;
	}

	case EKeeperCreatureMood::Stalk:
		// Heading for the keeper while refusing lit ground walks it round the edge.
		Wish = Steer(Direction, Player, *Lights, true);
		Speed = StalkSpeed;
		break;

	case EKeeperCreatureMood::Hunt:
		Wish = Steer(Direction, Player, *Lights, true);
		break;

	case EKeeperCreatureMood::Attack:
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Direction.Rotation(), DeltaSeconds, 8.f));
		if (AttackCooldown <= 0.f)
		{
			AttackCooldown = AttackInterval;
			SwingTime = SwingLength;
			StrikeIn = WindUp;
			Playing = nullptr;
		}
		break;
	}

	if (StrikeIn > 0.f)
	{
		StrikeIn -= DeltaSeconds;
		if (StrikeIn <= 0.f && Mood != EKeeperCreatureMood::Flee && ToPlayer.Size2D() <= AttackRange + 40.f)
		{
			Player->Hurt(AttackDamage);
		}
	}

	GetCharacterMovement()->MaxWalkSpeed = Speed;
	if (!Wish.IsNearlyZero())
	{
		AddMovementInput(Wish, 1.f);
	}
}

void AKeeperCreature::Animate()
{
	const float Speed = GetVelocity().Size2D();
	UAnimSequence* Wanted = SwingTime > 0.f ? AttackClip : Speed > 20.f ? WalkClip : IdleClip;
	if (Wanted != Playing)
	{
		Playing = Wanted;
		GetMesh()->PlayAnimation(Wanted, Wanted != AttackClip);
	}
	GetMesh()->SetPlayRate(Playing == WalkClip ? FMath::Clamp(Speed / WalkClipSpeed, 0.7f, 2.6f) : 1.f);
}

FVector AKeeperCreature::Steer(const FVector& Goal, const AActor* Prey, const UKeeperLightSubsystem& Lights, bool bAvoidLight)
{
	const FVector Here = GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(KeeperSteer), false, this);
	Params.AddIgnoredActor(Prey);
	// Shorter than the body so the sweep does not catch the ground.
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(42.f, 60.f);

	for (const float Turn : { 0.f, 35.f, 70.f, 105.f, -35.f, -70.f, -105.f, 140.f, -140.f })
	{
		const FVector Candidate = Goal.RotateAngleAxis(Turn * CircleSide, FVector::UpVector);
		if (bAvoidLight && Lights.IsLit(Here + Candidate * LightProbe))
		{
			continue;
		}
		FHitResult Hit;
		// Ground rising ahead is something to walk up, not something to go round.
		if (GetWorld()->SweepSingleByChannel(Hit, Here, Here + Candidate * ObstacleProbe, FQuat::Identity, ECC_Pawn, Shape, Params)
			&& Hit.ImpactNormal.Z < GetCharacterMovement()->GetWalkableFloorZ())
		{
			continue;
		}
		// Having had to turn the other way, keep to that side so it does not dither.
		if (Turn < 0.f)
		{
			CircleSide = -CircleSide;
		}
		return Candidate;
	}
	return FVector::ZeroVector;
}

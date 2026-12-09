#include "Creature/KeeperCreature.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Game/KeeperGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/KeeperCharacter.h"
#include "World/KeeperLightSource.h"
#include "World/KeeperProp.h"

namespace
{
	constexpr float HuntSpeed = 330.f;
	constexpr float StalkSpeed = 220.f;
	constexpr float FleeSpeed = 520.f;
	constexpr float AttackRange = 150.f;
	constexpr float AttackDamage = 22.f;
	constexpr float AttackInterval = 1.4f;
	/** How far ahead it looks for the edge of a light. */
	constexpr float LightProbe = 130.f;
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

	Body = KeeperProp::Add(this, TEXT("Body"), KeeperProp::EShape::Sphere, FVector(0.f, 0.f, -15.f), FVector(70.f, 80.f, 170.f));
	Head = KeeperProp::Add(this, TEXT("Head"), KeeperProp::EShape::Sphere, FVector(20.f, 0.f, 75.f), FVector(50.f));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Head->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AKeeperCreature::BeginPlay()
{
	Super::BeginPlay();
	KeeperProp::Tint(Body, FLinearColor(0.008f, 0.016f, 0.014f));
	KeeperProp::Tint(Head, FLinearColor(0.012f, 0.022f, 0.02f));
	CircleSide = FMath::RandBool() ? 1.f : -1.f;
}

void AKeeperCreature::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AttackCooldown = FMath::Max(0.f, AttackCooldown - DeltaSeconds);

	AKeeperCharacter* Player = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (!Player || !State || !State->IsPlaying())
	{
		return;
	}

	const UKeeperLightSubsystem* Lights = GetWorld()->GetSubsystem<UKeeperLightSubsystem>();
	const FVector Here = GetActorLocation();
	const FVector ToPlayer = Player->GetActorLocation() - Here;
	const FVector Direction = ToPlayer.GetSafeNormal2D();

	Mood = KeeperCreatureRules::Decide(Lights->IsLit(Here), Lights->IsLit(Player->GetActorLocation()),
		ToPlayer.Size2D(), AttackRange);

	FVector Wish = FVector::ZeroVector;
	float Speed = HuntSpeed;
	switch (Mood)
	{
	case EKeeperCreatureMood::Flee:
		Wish = -Direction;
		Speed = FleeSpeed;
		break;

	case EKeeperCreatureMood::Stalk:
	{
		Speed = StalkSpeed;
		// Close in until the light starts, then walk around its edge.
		const FVector Around = FVector::CrossProduct(FVector::UpVector, Direction) * CircleSide;
		for (const FVector& Candidate : { Direction, Around, (Around - Direction).GetSafeNormal() })
		{
			if (!Lights->IsLit(Here + Candidate * LightProbe))
			{
				Wish = Candidate;
				break;
			}
		}
		break;
	}

	case EKeeperCreatureMood::Hunt:
		Wish = Direction;
		break;

	case EKeeperCreatureMood::Attack:
		if (AttackCooldown <= 0.f)
		{
			AttackCooldown = AttackInterval;
			Player->Hurt(AttackDamage);
		}
		break;
	}

	GetCharacterMovement()->MaxWalkSpeed = Speed;
	if (!Wish.IsNearlyZero())
	{
		AddMovementInput(Wish, 1.f);
	}
}

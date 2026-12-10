#include "Creature/KeeperCreature.h"

#include "KeeperMetrics.h"
#include "Animation/AnimSequence.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Game/KeeperGameMode.h"
#include "Game/KeeperGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/KeeperCharacter.h"
#include "Player/KeeperSettings.h"
#include "Rules/KeeperNight.h"
#include "UObject/ConstructorHelpers.h"
#include "World/KeeperArt.h"
#include "World/KeeperAudio.h"
#include "World/KeeperLightSource.h"

namespace
{
	/** Close enough to rush, and by how much faster. */
	constexpr float LungeRange = 420.f;
	constexpr float LungeBoost = 1.4f;
	constexpr float RiseSeconds = 2.5f;
	constexpr float RiseDepth = 190.f;
	constexpr float RetreatSeconds = 9.f;
	constexpr float MeshHeight = -102.f;
	constexpr float StalkSpeed = 220.f;
	constexpr float FleeSpeed = 520.f;
	constexpr float AttackRange = 150.f;
	constexpr float AttackInterval = 1.4f;
	/** Matches the swing in the attack animation: the keeper can still step back. */
	constexpr float WindUp = 0.5f;
	constexpr float SwingLength = 1.f;
	/** Ground speed at which the walk clip plays at its own pace. */
	constexpr float WalkClipSpeed = 170.f;
	/** How far ahead it looks for the edge of a light. */
	constexpr float LightProbe = 130.f;
	constexpr float ObstacleProbe = 150.f;
	constexpr float ShoreRadius = 3600.f;
	/** How long heat holds it after it stops. */
	constexpr float SearSeconds = 0.18f;
	constexpr float DissolveSeconds = 1.3f;
	constexpr float EyeGlow = 18.f;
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
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, MeshHeight));
	GetMesh()->SetRelativeScale3D(FVector(1.08f));
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Skin(TEXT("/Game/KeepersLight/Art/Materials/M_Hide.M_Hide"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Fire(TEXT("/Game/KeepersLight/Art/Materials/M_Blaze.M_Blaze"));
	HideMaterial = Skin.Object;

	Flames = KeeperArt::AddEffect(this, TEXT("Flames"), KeeperArt::Mesh(TEXT("SM_Flames")), FVector(0.f, 0.f, -45.f));
	Flames->SetMaterial(0, Fire.Object);
	Flames->SetVisibility(false);

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(RootComponent);
	Glow->IntensityUnits = ELightUnits::Candelas;
	Glow->Intensity = 0.f;
	Glow->AttenuationRadius = 450.f;
	Glow->LightColor = FColor(255, 128, 40);
	Glow->CastShadows = false;
	Glow->SetVisibility(false);
}

void AKeeperCreature::BeginPlay()
{
	Super::BeginPlay();
	CircleSide = FMath::RandBool() ? 1.f : -1.f;
	Rising = RiseSeconds;

	// Each one gets its own skin and eyes, so it can glow and fall apart by itself.
	const int32 Skin = GetMesh()->GetMaterialIndex(TEXT("DrownedSkin"));
	if (Skin != INDEX_NONE && HideMaterial)
	{
		Hide = GetMesh()->CreateDynamicMaterialInstance(Skin, HideMaterial);
	}
	const int32 Stare = GetMesh()->GetMaterialIndex(TEXT("DrownedEyes"));
	if (Stare != INDEX_NONE)
	{
		Eyes = GetMesh()->CreateAndSetMaterialInstanceDynamic(Stare);
	}
	Flame = Flames->CreateAndSetMaterialInstanceDynamic(0);
	if (Flame)
	{
		Flame->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.2f, 0.015f));
		Flame->SetScalarParameterValue(TEXT("Intensity"), 0.35f);
	}
	Sizzle = KeeperAudio::Loop(RootComponent, TEXT("burn_loop"), 3000.f);

	KeeperAudio::PlayAt(this, TEXT("creature_idle_3"), GetActorLocation(), 1.f, 0.8f, 7000.f);
}

void AKeeperCreature::SetNight(int32 Night)
{
	const FKeeperDifficulty& Chosen = KeeperNightRules::Difficulty(FKeeperSettings::Get().Difficulty);
	HuntSpeed = KeeperNightRules::HuntSpeed(Night) * Chosen.Speed;
	FrightSeconds = KeeperNightRules::FrightSeconds(Night) + Chosen.Fright;
}

void AKeeperCreature::GetBody(FVector& Low, FVector& High, float& Radius) const
{
	Radius = GetCapsuleComponent()->GetScaledCapsuleRadius();
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - Radius;
	Low = GetActorLocation() - FVector(0.f, 0.f, Half);
	High = GetActorLocation() + FVector(0.f, 0.f, Half);
}

bool AKeeperCreature::Burn(float Damage, bool bHolds)
{
	// Still under the surf, nothing can reach it.
	if (bDead || bRetreating || Rising > RiseSeconds * 0.6f)
	{
		return false;
	}
	Vitality -= Damage;
	Seared = SearSeconds;
	Held = bHolds ? SearSeconds : Held;
	Fright = FrightSeconds;
	if (Vitality <= 0.f)
	{
		Die();
	}
	return true;
}

void AKeeperCreature::Die()
{
	bDead = true;
	StrikeIn = 0.f;
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetPlayRate(0.35f);
	KeeperAudio::PlayAt(this, TEXT("creature_die"), GetActorLocation(), 1.f, FMath::FRandRange(0.9f, 1.12f), 4500.f);
	SetLifeSpan(DissolveSeconds + 0.1f);
	if (AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>())
	{
		Mode->NoteDeath(*this);
	}
}

void AKeeperCreature::Smoulder(float DeltaSeconds)
{
	Seared = FMath::Max(0.f, Seared - DeltaSeconds);
	Held = FMath::Max(0.f, Held - DeltaSeconds);
	Dying = bDead ? FMath::Min(DissolveSeconds, Dying + DeltaSeconds) : 0.f;
	const float Gone = Dying / DissolveSeconds;
	const float Hurt = 1.f - FMath::Clamp(Vitality / MaxVitality, 0.f, 1.f);
	const float Heat = bDead ? 1.f : FMath::Max(Hurt, Seared > 0.f ? 0.45f : 0.f);
	if (Hide)
	{
		Hide->SetScalarParameterValue(TEXT("Heat"), Heat);
		Hide->SetScalarParameterValue(TEXT("Dissolve"), Gone);
	}
	if (Eyes && bDead)
	{
		Eyes->SetScalarParameterValue(TEXT("Glow"), EyeGlow * (1.f - Gone));
	}

	const bool bAlight = bDead || Seared > 0.f;
	const float Size = bDead ? FMath::Sin(PI * FMath::Min(1.f, Gone * 0.85f + 0.15f)) * 2.2f : 0.7f + Hurt * 0.8f;
	Flames->SetVisibility(bAlight);
	Glow->SetVisibility(bAlight);
	if (bAlight)
	{
		Flames->SetRelativeScale3D(FVector(Size * 1.5f, Size * 1.5f, Size * 1.7f));
		const float Flicker = 0.8f + 0.2f * FMath::PerlinNoise1D(GetWorld()->GetTimeSeconds() * 17.f);
		Glow->SetIntensity((bDead ? 60.f * (1.f - Gone) : 14.f + 20.f * Hurt) * Flicker);
	}
	KeeperAudio::Drive(Sizzle, !bDead && Seared > 0.f ? 0.9f : 0.f, DeltaSeconds, 14.f);

	// It writhes under the heat.
	if (Rising <= 0.f)
	{
		const float Writhe = !bDead && Held > 0.f ? 1.f : 0.f;
		const float Time = GetWorld()->GetTimeSeconds() * 19.f + GetUniqueID() % 31;
		GetMesh()->SetRelativeLocationAndRotation(
			FVector(FMath::PerlinNoise1D(Time) * 7.f * Writhe, FMath::PerlinNoise1D(Time + 5.f) * 7.f * Writhe, MeshHeight),
			FRotator(FMath::PerlinNoise1D(Time + 11.f) * 9.f * Writhe, FMath::PerlinNoise1D(Time + 17.f) * 14.f * Writhe,
				FMath::PerlinNoise1D(Time + 23.f) * 9.f * Writhe));
	}
}

void AKeeperCreature::Retreat()
{
	if (!bRetreating && !bDead)
	{
		bRetreating = true;
		StrikeIn = 0.f;
		SetLifeSpan(RetreatSeconds);
		KeeperAudio::PlayAt(this, TEXT("creature_flee"), GetActorLocation(), 0.9f, 0.85f, 5000.f);
	}
}

void AKeeperCreature::Voice(float DeltaSeconds)
{
	HissCooldown -= DeltaSeconds;
	NextGroan -= DeltaSeconds;
	if (NextGroan <= 0.f)
	{
		NextGroan = FMath::FRandRange(4.f, 9.f);
		const FString Name = FString::Printf(TEXT("creature_idle_%d"), FMath::RandRange(1, 3));
		KeeperAudio::PlayAt(this, *Name, GetActorLocation(), 0.9f, FMath::FRandRange(0.88f, 1.1f), 3200.f);
	}
}

void AKeeperCreature::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AttackCooldown = FMath::Max(0.f, AttackCooldown - DeltaSeconds);
	SwingTime = FMath::Max(0.f, SwingTime - DeltaSeconds);
	Smoulder(DeltaSeconds);
	if (bDead)
	{
		return;
	}
	Animate();
	Voice(DeltaSeconds);

	if (Rising > 0.f)
	{
		// It comes up out of the surf before it can do anything.
		Rising = FMath::Max(0.f, Rising - DeltaSeconds);
		GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, MeshHeight - RiseDepth * Rising / RiseSeconds));
		return;
	}

	if (bRetreating)
	{
		GetCharacterMovement()->MaxWalkSpeed = FleeSpeed;
		AddMovementInput(GetActorLocation().GetSafeNormal2D(), 1.f);
		if (GetActorLocation().Z < KeeperMetrics::SeaDepth)
		{
			Destroy();
		}
		return;
	}

	AKeeperCharacter* Player = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (!Player || !State || !State->IsPlaying())
	{
		return;
	}

	const UKeeperLightSubsystem* Lights = GetWorld()->GetSubsystem<UKeeperLightSubsystem>();
	const FVector Here = GetActorLocation();
	// Fleeing can carry it off the shore; it wades back in rather than falling forever.
	if (Here.Z < KeeperMetrics::SeaDepth)
	{
		SetActorLocation(Here.GetSafeNormal2D() * ShoreRadius + FVector(0.f, 0.f, 220.f));
		GetCharacterMovement()->StopMovementImmediately();
		return;
	}
	const FVector ToPlayer = Player->GetActorLocation() - Here;
	const FVector Direction = ToPlayer.GetSafeNormal2D();

	const EKeeperCreatureMood Before = Mood;
	const bool bLit = Lights->IsLit(Here);
	Fright = bLit ? FrightSeconds : FMath::Max(0.f, Fright - DeltaSeconds);
	Mood = KeeperCreatureRules::Decide(Fright > 0.f, Player->IsSheltered(),
		ToPlayer.Size2D(), AttackRange);

	if (Mood == EKeeperCreatureMood::Flee && Before != EKeeperCreatureMood::Flee && HissCooldown <= 0.f)
	{
		HissCooldown = 2.5f;
		KeeperAudio::PlayAt(this, TEXT("creature_flee"), Here, 1.f, FMath::FRandRange(0.95f, 1.1f), 3500.f);
	}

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
		// It bolts out of the beam, then only edges away while the memory lasts.
		Speed = bLit ? FleeSpeed : StalkSpeed;
		break;
	}

	case EKeeperCreatureMood::Stalk:
		// Heading for the keeper while refusing lit ground walks it round the edge.
		Wish = Steer(Direction, Player, *Lights, true);
		Speed = StalkSpeed;
		break;

	case EKeeperCreatureMood::Hunt:
		Wish = Steer(Direction, Player, *Lights, true);
		if (ToPlayer.Size2D() < LungeRange)
		{
			Speed *= LungeBoost;
		}
		break;

	case EKeeperCreatureMood::Attack:
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Direction.Rotation(), DeltaSeconds, 8.f));
		if (AttackCooldown <= 0.f)
		{
			AttackCooldown = AttackInterval;
			SwingTime = SwingLength;
			StrikeIn = WindUp;
			Playing = nullptr;
			KeeperAudio::PlayAt(this, TEXT("creature_attack"), Here, 1.f, FMath::FRandRange(0.95f, 1.08f), 2500.f);
		}
		break;
	}

	// Heat holds it where it stands: no step and no swing until it passes.
	if (Held > 0.f)
	{
		StrikeIn = 0.f;
		SwingTime = 0.f;
		GetCharacterMovement()->MaxWalkSpeed = 0.f;
		GetCharacterMovement()->StopMovementImmediately();
		return;
	}

	if (StrikeIn > 0.f)
	{
		StrikeIn -= DeltaSeconds;
		if (StrikeIn <= 0.f && Mood != EKeeperCreatureMood::Flee && ToPlayer.Size2D() <= AttackRange + 40.f)
		{
			Player->Hurt(KeeperNightRules::Difficulty(FKeeperSettings::Get().Difficulty).Blow, Here);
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

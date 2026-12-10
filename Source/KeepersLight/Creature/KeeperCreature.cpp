#include "Creature/KeeperCreature.h"

#include "KeeperMetrics.h"
#include "Animation/AnimSequence.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "Game/KeeperGameMode.h"
#include "Game/KeeperGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/KeeperCharacter.h"
#include "Player/KeeperSettings.h"
#include "UObject/ConstructorHelpers.h"
#include "World/KeeperArt.h"
#include "World/KeeperAudio.h"
#include "World/KeeperFuseBox.h"
#include "World/KeeperGenerator.h"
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
	/** How near it has to be, waiting, before it starts to work itself up: far enough to count from the floodlights' edge. */
	constexpr float DareRange = 1400.f;
	/** The shriek that gives warning, then the rush itself. */
	constexpr float ShriekSeconds = 0.8f;
	constexpr float RushSeconds = 3.8f;
	constexpr float RushBoost = 1.3f;
	/** A big one turns on a keeper who comes this near. */
	constexpr float BruteNotice = 450.f;
	constexpr float CaptainNotice = 650.f;
	constexpr float CallEvery = 18.f;
	/** How long heat holds it after it stops. */
	constexpr float SearSeconds = 0.18f;
	constexpr float DissolveSeconds = 1.3f;
	constexpr float EyeGlow = 18.f;

	/** What tells the kinds apart at a glance and by ear. */
	struct FLook
	{
		FLinearColor Skin;
		FLinearColor Eyes;
		float EyeGlow;
		float Pitch;
	};

	const FLook& LookOf(EKeeperBreed Breed)
	{
		static const FLook Looks[] = {
			{ FLinearColor(1.f, 1.f, 1.f), FLinearColor(0.35f, 1.f, 0.75f), EyeGlow, 1.f },
			{ FLinearColor(1.5f, 1.35f, 0.8f), FLinearColor(1.f, 0.75f, 0.05f), EyeGlow * 1.4f, 1.6f },
			{ FLinearColor(1.9f, 0.75f, 0.6f), FLinearColor(1.f, 0.04f, 0.02f), EyeGlow * 1.8f, 0.66f },
			{ FLinearColor(0.8f, 1.4f, 1.9f), FLinearColor(0.7f, 0.95f, 1.f), EyeGlow * 3.f, 0.5f },
		};
		return Looks[static_cast<int32>(Breed)];
	}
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

	for (TActorIterator<AKeeperGenerator> It(GetWorld()); It; ++It)
	{
		Generator = *It;
		break;
	}
	for (TActorIterator<AKeeperFuseBox> It(GetWorld()); It; ++It)
	{
		Breaker = *It;
		break;
	}
}

void AKeeperCreature::Become(EKeeperBreed Kind, int32 InNight)
{
	Breed = Kind;
	Night = InNight;
	const FKeeperBreed& Is = KeeperNightRules::Breed(Kind);
	const FKeeperDifficulty& Chosen = KeeperNightRules::Difficulty(FKeeperSettings::Get().Difficulty);
	HuntSpeed = KeeperNightRules::HuntSpeed(Night) * Chosen.Speed * Is.Speed;
	FrightSeconds = (KeeperNightRules::FrightSeconds(Night) + Chosen.Fright) * Is.Fear;
	Patience = KeeperNightRules::PatienceSeconds(Night) / Chosen.Crowd * FMath::FRandRange(0.85f, 1.35f);
	Blow = Chosen.Blow * Is.Blow;
	Vitality = Is.Vitality;
	MaxVitality = Is.Vitality;
	Size = Is.Size;
	SetActorScale3D(FVector(Size));
	Glow->SetAttenuationRadius(450.f * FMath::Max(1.f, Size));

	const FLook& Look = LookOf(Breed);
	if (Hide)
	{
		Hide->SetVectorParameterValue(TEXT("Tint"), Look.Skin);
	}
	if (Eyes)
	{
		Eyes->SetVectorParameterValue(TEXT("Color"), Look.Eyes);
		Eyes->SetScalarParameterValue(TEXT("Glow"), Look.EyeGlow);
	}
	// The big ones announce themselves from far out.
	KeeperAudio::PlayAt(this, IsBig() ? TEXT("roar") : TEXT("creature_idle_3"), GetActorLocation(),
		1.f, 0.8f * Look.Pitch + (IsBig() ? 0.4f : 0.f), IsBig() ? 14000.f : 7000.f);
}

bool AKeeperCreature::IsBig() const
{
	return KeeperNightRules::Breed(Breed).Fear <= 0.f;
}

float AKeeperCreature::Reach() const
{
	return 90.f + 60.f * Size;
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
	Daring = 0.f;
	GetCharacterMovement()->DisableMovement();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetPlayRate(0.35f);
	KeeperAudio::PlayAt(this, TEXT("creature_die"), GetActorLocation(), 1.f,
		LookOf(Breed).Pitch * FMath::FRandRange(0.92f, 1.1f), IsBig() ? 9000.f : 4500.f);
	SetLifeSpan(DissolveSeconds * FMath::Max(1.f, Size) + 0.1f);
	if (AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>())
	{
		Mode->NoteDeath(*this);
	}
}

void AKeeperCreature::Smoulder(float DeltaSeconds)
{
	Seared = FMath::Max(0.f, Seared - DeltaSeconds);
	Held = FMath::Max(0.f, Held - DeltaSeconds);
	const float Falling = DissolveSeconds * FMath::Max(1.f, Size);
	Dying = bDead ? FMath::Min(Falling, Dying + DeltaSeconds) : 0.f;
	const float Gone = Dying / Falling;
	const float Hurt = 1.f - GetVitalityShare();
	const float Heat = bDead ? 1.f : FMath::Max(Hurt, Seared > 0.f ? 0.45f : 0.f);
	if (Hide)
	{
		Hide->SetScalarParameterValue(TEXT("Heat"), Heat);
		Hide->SetScalarParameterValue(TEXT("Dissolve"), Gone);
	}
	if (Eyes && bDead)
	{
		Eyes->SetScalarParameterValue(TEXT("Glow"), LookOf(Breed).EyeGlow * (1.f - Gone));
	}

	const bool bAlight = bDead || Seared > 0.f;
	const float Height = bDead ? FMath::Sin(PI * FMath::Min(1.f, Gone * 0.85f + 0.15f)) * 2.2f : 0.7f + Hurt * 0.8f;
	Flames->SetVisibility(bAlight);
	Glow->SetVisibility(bAlight);
	if (bAlight)
	{
		Flames->SetRelativeScale3D(FVector(Height * 1.5f, Height * 1.5f, Height * 1.7f));
		const float Flicker = 0.8f + 0.2f * FMath::PerlinNoise1D(GetWorld()->GetTimeSeconds() * 17.f);
		Glow->SetIntensity((bDead ? 60.f * (1.f - Gone) : 14.f + 20.f * Hurt) * Size * Flicker);
	}
	KeeperAudio::Drive(Sizzle, !bDead && Seared > 0.f ? 0.9f : 0.f, DeltaSeconds, 14.f);

	// It writhes under the heat; the big ones only flinch.
	if (Rising <= 0.f)
	{
		const float Writhe = !bDead && Held > 0.f ? (IsBig() ? 0.3f : 1.f) : 0.f;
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
		Daring = 0.f;
		SetLifeSpan(RetreatSeconds);
		KeeperAudio::PlayAt(this, TEXT("creature_flee"), GetActorLocation(), 0.9f, 0.85f * LookOf(Breed).Pitch, 5000.f);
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
		KeeperAudio::PlayAt(this, *Name, GetActorLocation(), 0.9f,
			LookOf(Breed).Pitch * FMath::FRandRange(0.9f, 1.1f), 3200.f * FMath::Max(1.f, Size));
	}
}

void AKeeperCreature::Tread(float DeltaSeconds)
{
	if (!IsBig())
	{
		return;
	}
	Stride += GetVelocity().Size2D() * DeltaSeconds;
	if (Stride < 105.f * Size)
	{
		return;
	}
	Stride = 0.f;
	KeeperAudio::PlayAt(this, TEXT("stomp"), GetActorLocation(), 1.f, FMath::FRandRange(0.9f, 1.05f), 5000.f);
	if (AKeeperCharacter* Player = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Player->AddTrauma(FMath::GetMappedRangeValueClamped(FVector2D(300.f, 1300.f), FVector2D(0.32f, 0.f),
			static_cast<float>(FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()))));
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
	Tread(DeltaSeconds);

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

	// Fleeing can carry it off the shore; it wades back in rather than falling forever.
	if (GetActorLocation().Z < KeeperMetrics::SeaDepth)
	{
		SetActorLocation(GetActorLocation().GetSafeNormal2D() * ShoreRadius + FVector(0.f, 0.f, 120.f + 100.f * Size));
		GetCharacterMovement()->StopMovementImmediately();
		return;
	}

	const UKeeperLightSubsystem& Lights = *GetWorld()->GetSubsystem<UKeeperLightSubsystem>();
	if (IsBig())
	{
		Besiege(DeltaSeconds, *Player, Lights);
	}
	else
	{
		Prowl(DeltaSeconds, *Player, Lights);
	}
}

void AKeeperCreature::Dare()
{
	Daring = ShriekSeconds + RushSeconds;
	Nerve = 0.f;
	Fright = 0.f;
	Playing = nullptr;
	SwingTime = ShriekSeconds;
	KeeperAudio::PlayAt(this, TEXT("screech"), GetActorLocation(), 1.f,
		LookOf(Breed).Pitch * FMath::FRandRange(0.92f, 1.08f), 4500.f);
	if (Eyes)
	{
		Eyes->SetScalarParameterValue(TEXT("Glow"), LookOf(Breed).EyeGlow * 4.f);
	}
}

void AKeeperCreature::Slink()
{
	Daring = 0.f;
	Nerve = 0.f;
	Fright = FrightSeconds;
	if (Eyes)
	{
		Eyes->SetScalarParameterValue(TEXT("Glow"), LookOf(Breed).EyeGlow);
	}
}

void AKeeperCreature::Swing()
{
	AttackCooldown = IsBig() ? AttackInterval * 1.4f : AttackInterval;
	SwingTime = SwingLength;
	StrikeIn = WindUp;
	Playing = nullptr;
	KeeperAudio::PlayAt(this, TEXT("creature_attack"), GetActorLocation(), 1.f,
		LookOf(Breed).Pitch * FMath::FRandRange(0.95f, 1.08f), 2500.f * FMath::Max(1.f, Size));
}

void AKeeperCreature::Prowl(float DeltaSeconds, AKeeperCharacter& Player, const UKeeperLightSubsystem& Lights)
{
	const FVector Here = GetActorLocation();
	const FVector ToPlayer = Player.GetActorLocation() - Here;
	const FVector Direction = ToPlayer.GetSafeNormal2D();
	const float Distance = ToPlayer.Size2D();

	const EKeeperCreatureMood Before = Mood;
	const bool bLit = Lights.IsLit(Here);
	if (Daring > 0.f)
	{
		// Nothing turns it aside now but heat.
		Daring -= DeltaSeconds;
		Mood = Distance <= Reach() ? EKeeperCreatureMood::Attack : EKeeperCreatureMood::Hunt;
		if (Daring <= 0.f)
		{
			Slink();
		}
	}
	else
	{
		Fright = bLit ? FrightSeconds : FMath::Max(0.f, Fright - DeltaSeconds);
		Mood = KeeperCreatureRules::Decide(Fright > 0.f, Player.IsSheltered(), Distance, Reach());

		const bool bKeptOut = Player.IsSheltered() && Distance < DareRange;
		Nerve = bKeptOut ? Nerve + DeltaSeconds : FMath::Max(0.f, Nerve - DeltaSeconds * 2.f);
		if (bDares && Nerve > Patience)
		{
			Dare();
			return;
		}
	}

	if (Mood == EKeeperCreatureMood::Flee && Before != EKeeperCreatureMood::Flee && HissCooldown <= 0.f)
	{
		HissCooldown = 2.5f;
		KeeperAudio::PlayAt(this, TEXT("creature_flee"), Here, 1.f,
			LookOf(Breed).Pitch * FMath::FRandRange(0.95f, 1.1f), 3500.f);
	}

	// While it shrieks it stands and faces the keeper: the moment to burn it.
	const bool bShrieking = Daring > RushSeconds;
	FVector Wish = FVector::ZeroVector;
	float Speed = HuntSpeed;
	switch (Mood)
	{
	case EKeeperCreatureMood::Flee:
	{
		// Straight out of whichever light caught it.
		const UKeeperLightSource* Source = Lights.FindCovering(Here);
		const FVector Out = Source ? (Here - Source->GetComponentLocation()).GetSafeNormal2D() : -Direction;
		Wish = Steer(Out, &Player, Lights, false);
		// It bolts out of the beam, then only edges away while the memory lasts.
		Speed = bLit ? FleeSpeed : StalkSpeed;
		break;
	}

	case EKeeperCreatureMood::Stalk:
		// Heading for the keeper while refusing lit ground walks it round the edge.
		Wish = Steer(Direction, &Player, Lights, true);
		Speed = StalkSpeed;
		break;

	case EKeeperCreatureMood::Hunt:
		Wish = Steer(Direction, &Player, Lights, Daring <= 0.f);
		Speed *= Daring > 0.f ? RushBoost : Distance < LungeRange ? LungeBoost : 1.f;
		break;

	case EKeeperCreatureMood::Attack:
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Direction.Rotation(), DeltaSeconds, 8.f));
		if (AttackCooldown <= 0.f && !bShrieking)
		{
			Swing();
		}
		break;
	}

	if (bShrieking)
	{
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Direction.Rotation(), DeltaSeconds, 10.f));
		Wish = FVector::ZeroVector;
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
		if (StrikeIn <= 0.f && Mood != EKeeperCreatureMood::Flee && Distance <= Reach() + 40.f)
		{
			Player.Hurt(Blow, Here);
			if (Daring > 0.f)
			{
				Slink();
			}
		}
	}

	GetCharacterMovement()->MaxWalkSpeed = Speed;
	if (!Wish.IsNearlyZero())
	{
		AddMovementInput(Wish, 1.f);
	}
}

void AKeeperCreature::Besiege(float DeltaSeconds, AKeeperCharacter& Player, const UKeeperLightSubsystem& Lights)
{
	const FVector Here = GetActorLocation();
	const bool bCaptain = Breed == EKeeperBreed::Captain;
	AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>();

	// The Captain calls more of the small ones up round itself.
	if (bCaptain && Mode && (NextCall -= DeltaSeconds) <= 0.f)
	{
		NextCall = CallEvery;
		KeeperAudio::PlayAt(this, TEXT("roar"), Here, 1.f, 0.9f, 14000.f);
		Mode->CallUp(EKeeperBreed::Skitter, 2, Here);
	}

	// The brute is after the engine and the Captain after the breaker; either turns on a keeper in the way.
	const AActor* Power = bCaptain ? Breaker.Get() : static_cast<AActor*>(Generator.Get());
	const bool bPowerUp = Generator.IsValid() && (bCaptain ? Generator->IsPowering() : Generator->IsRunning());
	const bool bAfterKeeper = !Power || !bPowerUp
		|| FVector::Dist2D(Player.GetActorLocation(), Here) < (bCaptain ? CaptainNotice : BruteNotice);
	const AActor* Mark = bAfterKeeper ? static_cast<const AActor*>(&Player) : Power;

	const FVector To = Mark->GetActorLocation() - Here;
	const FVector Direction = To.GetSafeNormal2D();
	const float Distance = To.Size2D();
	// Things cannot be stood on, so it may strike them from a little further off.
	const float Range = Reach() + (bAfterKeeper ? 0.f : 80.f);

	FVector Wish = FVector::ZeroVector;
	if (Distance <= Range)
	{
		Mood = EKeeperCreatureMood::Attack;
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), Direction.Rotation(), DeltaSeconds, 5.f));
		if (AttackCooldown <= 0.f)
		{
			Swing();
		}
	}
	else
	{
		Mood = EKeeperCreatureMood::Hunt;
		Wish = Steer(Direction, Mark, Lights, false);
	}

	if (StrikeIn > 0.f)
	{
		StrikeIn -= DeltaSeconds;
		if (StrikeIn <= 0.f && Distance <= Range + 40.f)
		{
			if (bAfterKeeper)
			{
				Player.Hurt(Blow, Here);
			}
			else if (Mode)
			{
				Mode->Strike(bCaptain ? EKeeperStormEvent::BreakerTrips : EKeeperStormEvent::GeneratorBattered);
			}
		}
	}

	// Too big to be held: heat only slows it.
	GetCharacterMovement()->MaxWalkSpeed = HuntSpeed * (Held > 0.f ? 0.45f : 1.f);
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
	// Longer legs take longer strides.
	GetMesh()->SetPlayRate(Playing == WalkClip ? FMath::Clamp(Speed / (WalkClipSpeed * Size), 0.6f, 2.8f)
		: Playing == AttackClip && IsBig() ? 0.75f : 1.f);
}

FVector AKeeperCreature::Steer(const FVector& Goal, const AActor* Prey, const UKeeperLightSubsystem& Lights, bool bAvoidLight)
{
	const FVector Here = GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(KeeperSteer), false, this);
	Params.AddIgnoredActor(Prey);
	// Shorter than the body so the sweep does not catch the ground.
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(42.f * Size, 60.f * Size);
	const float Ahead = ObstacleProbe * FMath::Max(1.f, Size * 0.9f);

	for (const float Turn : { 0.f, 35.f, 70.f, 105.f, -35.f, -70.f, -105.f, 140.f, -140.f })
	{
		const FVector Candidate = Goal.RotateAngleAxis(Turn * CircleSide, FVector::UpVector);
		if (bAvoidLight && Lights.IsLit(Here + Candidate * LightProbe))
		{
			continue;
		}
		FHitResult Hit;
		// Ground rising ahead is something to walk up, not something to go round.
		if (GetWorld()->SweepSingleByChannel(Hit, Here, Here + Candidate * Ahead, FQuat::Identity, ECC_Pawn, Shape, Params)
			&& Hit.ImpactNormal.Z < GetCharacterMovement()->GetWalkableFloorZ()
			// They walk through each other's reach; only the world turns them.
			&& !Cast<AKeeperCreature>(Hit.GetActor()))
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

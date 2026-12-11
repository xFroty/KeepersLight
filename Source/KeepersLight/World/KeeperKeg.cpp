#include "World/KeeperKeg.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Creature/KeeperCreature.h"
#include "EngineUtils.h"
#include "Game/KeeperGameMode.h"
#include "Game/KeeperGameState.h"
#include "Kismet/GameplayStatics.h"
#include "Player/KeeperCharacter.h"
#include "Rules/KeeperCombat.h"
#include "World/KeeperArt.h"
#include "World/KeeperAudio.h"
#include "World/KeeperFx.h"
#include "World/KeeperLightSource.h"

namespace
{
	/** How long the ground burns after, and the circle that keeps them off while it does. */
	constexpr float GroundSeconds = 7.f;
	constexpr float GroundRadius = 400.f;
	constexpr float GroundCandelas = 90.f;
	/** One keg sets off the next after a beat. */
	constexpr float ChainDelay = 0.22f;
}

AKeeperKeg::AKeeperKeg()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Drum = KeeperArt::Add(this, TEXT("Drum"), KeeperArt::Scan(TEXT("Barrel_01")));

	Pool = CreateDefaultSubobject<UKeeperFlame>(TEXT("Pool"));
	Pool->SetupAttachment(RootComponent);
	Pool->Shape(190.f, 145.f, 36);

	Glare = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glare"));
	Glare->SetupAttachment(RootComponent);
	Glare->SetRelativeLocation(FVector(0.f, 0.f, 130.f));
	Glare->IntensityUnits = ELightUnits::Candelas;
	Glare->Intensity = 0.f;
	Glare->AttenuationRadius = GroundRadius * 1.7f;
	Glare->LightColor = FColor(255, 130, 44);
	Glare->CastShadows = false;
	Glare->SetVisibility(false);

	Zone = CreateDefaultSubobject<UKeeperLightSource>(TEXT("Zone"));
	Zone->SetupAttachment(RootComponent);
	Zone->Radius = GroundRadius;
}

void AKeeperKeg::BeginPlay()
{
	Super::BeginPlay();
	if (AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>())
	{
		State->OnPhaseChanged.AddWeakLambda(this, [this](EKeeperPhase Phase)
		{
			if (Phase == EKeeperPhase::Day)
			{
				Restore();
			}
		});
	}
}

FString AKeeperKeg::GetPrompt(const AKeeperCharacter& Player) const
{
	return bFull ? FString(TEXT("Lamp spirit. A flare will set it off.")) : FString();
}

void AKeeperKeg::Light(float Delay)
{
	if (bFull && Fuse < 0.f)
	{
		Fuse = Delay;
	}
}

void AKeeperKeg::Explode()
{
	bFull = false;
	Fuse = -1.f;
	Burning = GroundSeconds;
	Since = 0.f;
	Drum->SetVisibility(false);
	Drum->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	const FVector Here = GetActorLocation();
	AKeeperBlast::Spawn(GetWorld(), Here);
	KeeperAudio::PlayAt(this, TEXT("explosion"), Here, 1.f, FMath::FRandRange(0.92f, 1.08f), 9000.f);

	if (AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>())
	{
		Mode->NoteKeg();
		const TArray<TObjectPtr<AKeeperCreature>> Ashore = Mode->GetCreatures();
		for (AKeeperCreature* Creature : Ashore)
		{
			const float Distance = IsValid(Creature) ? FVector::Dist2D(Creature->GetActorLocation(), Here) : MAX_flt;
			if (Distance < KeeperCombatRules::KegRadius)
			{
				// Full force close in, half at the rim.
				const float Force = FMath::GetMappedRangeValueClamped(
					FVector2D(KeeperCombatRules::KegRadius * 0.5f, KeeperCombatRules::KegRadius), FVector2D(1.f, 0.5f), Distance);
				Creature->Burn(KeeperCombatRules::KegDamage * Force, false);
			}
		}
	}
	if (AKeeperCharacter* Keeper = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		const float Distance = FVector::Dist2D(Keeper->GetActorLocation(), Here);
		Keeper->AddTrauma(FMath::GetMappedRangeValueClamped(FVector2D(300.f, 2500.f), FVector2D(0.9f, 0.f), Distance));
		if (Distance < KeeperCombatRules::KegHurtRadius)
		{
			Keeper->Hurt(KeeperCombatRules::KegHurt * (1.f - 0.7f * Distance / KeeperCombatRules::KegHurtRadius), Here);
		}
	}
	for (TActorIterator<AKeeperKeg> It(GetWorld()); It; ++It)
	{
		if (*It != this && FVector::Dist2D(It->GetActorLocation(), Here) < KeeperCombatRules::KegRadius)
		{
			It->Light(ChainDelay);
		}
	}
}

void AKeeperKeg::Restore()
{
	bFull = true;
	Fuse = -1.f;
	Burning = 0.f;
	Drum->SetVisibility(true);
	Drum->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Pool->SetStrength(0.f);
	Glare->SetVisibility(false);
	Zone->bLit = false;
}

void AKeeperKeg::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (Fuse >= 0.f)
	{
		Fuse -= DeltaSeconds;
		if (Fuse < 0.f)
		{
			Explode();
		}
	}
	if (Burning <= 0.f)
	{
		return;
	}
	Burning -= DeltaSeconds;
	Since += DeltaSeconds;
	const bool bAlight = Burning > 0.f;
	Glare->SetVisibility(bAlight);
	Zone->bLit = bAlight;
	if (!bAlight)
	{
		Pool->SetStrength(0.f);
		return;
	}

	// The blast itself is its own actor; what stays here is the pool of burning spirit.
	const float Fade = FMath::Min(1.f, Burning / 2.f);
	const float Flicker = 0.88f + 0.08f * FMath::Sin(Since * UE_TWO_PI * 0.9f) + 0.1f * FMath::PerlinNoise1D(Since * 4.f);
	Pool->SetStrength(Fade * FMath::Min(1.f, 0.35f + Since));
	Glare->SetIntensity(GroundCandelas * Fade * Flicker);

	if (const AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>())
	{
		const TArray<TObjectPtr<AKeeperCreature>> Ashore = Mode->GetCreatures();
		for (AKeeperCreature* Creature : Ashore)
		{
			if (IsValid(Creature) && FVector::Dist2D(Creature->GetActorLocation(), GetActorLocation()) < GroundRadius * 0.7f)
			{
				Creature->Burn(KeeperCombatRules::FireDamage * DeltaSeconds, false);
			}
		}
	}
}

#include "World/KeeperKeg.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Creature/KeeperCreature.h"
#include "EngineUtils.h"
#include "Game/KeeperGameMode.h"
#include "Game/KeeperGameState.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/KeeperCharacter.h"
#include "Rules/KeeperCombat.h"
#include "UObject/ConstructorHelpers.h"
#include "World/KeeperArt.h"
#include "World/KeeperAudio.h"
#include "World/KeeperLightSource.h"

namespace
{
	/** How long the ground burns after, and the circle that keeps them off while it does. */
	constexpr float GroundSeconds = 7.f;
	constexpr float GroundRadius = 400.f;
	constexpr float BlastSeconds = 0.7f;
	constexpr float BlastCandelas = 1400.f;
	constexpr float GroundCandelas = 90.f;
	/** One keg sets off the next after a beat. */
	constexpr float ChainDelay = 0.22f;
}

AKeeperKeg::AKeeperKeg()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Drum = KeeperArt::Add(this, TEXT("Drum"), KeeperArt::Scan(TEXT("Barrel_01")));

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Fire(TEXT("/Game/KeepersLight/Art/Materials/M_Blaze.M_Blaze"));
	Flames = KeeperArt::AddEffect(this, TEXT("Flames"), KeeperArt::Mesh(TEXT("SM_Flames")));
	Flames->SetMaterial(0, Fire.Object);
	Flames->SetVisibility(false);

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
	if (UMaterialInstanceDynamic* Flame = Flames->CreateAndSetMaterialInstanceDynamic(0))
	{
		Flame->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.22f, 0.02f));
		Flame->SetScalarParameterValue(TEXT("Intensity"), 1.1f);
	}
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
	Flames->SetVisibility(false);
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
	Flames->SetVisibility(bAlight);
	Glare->SetVisibility(bAlight);
	Zone->bLit = bAlight;
	if (!bAlight)
	{
		return;
	}

	// A fireball that settles into a pool of burning spirit.
	const float Blast = FMath::Max(0.f, 1.f - Since / BlastSeconds);
	const float Fade = FMath::Min(1.f, Burning / 2.f);
	const float Flicker = 0.85f + 0.15f * FMath::PerlinNoise1D(Since * 11.f);
	const float Wide = FMath::Lerp(3.2f * Fade, 8.f, Blast);
	Flames->SetRelativeScale3D(FVector(Wide, Wide, FMath::Lerp(1.4f * Fade, 7.f, Blast) * Flicker));
	Glare->SetIntensity((GroundCandelas * Fade + BlastCandelas * Blast * Blast) * Flicker);
	Glare->SetAttenuationRadius(GroundRadius * 1.7f + 1800.f * Blast);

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

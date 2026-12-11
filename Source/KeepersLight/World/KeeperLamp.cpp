#include "World/KeeperLamp.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Creature/KeeperCreature.h"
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
	constexpr float SecondsPerLog = 40.f;
	constexpr float MaxSeconds = 120.f;
	constexpr float FlameCandelas = 80.f;
	constexpr float FireCircle = 560.f;
	constexpr float SecondsPerFlare = 30.f;
}

AKeeperLamp::AKeeperLamp()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	KeeperArt::Add(this, TEXT("Stove"), KeeperArt::Scan(TEXT("barrel_stove")));
	Fire = CreateDefaultSubobject<UKeeperFlame>(TEXT("Fire"));
	Fire->SetupAttachment(RootComponent);
	Fire->SetRelativeLocation(FVector(0.f, 0.f, 74.f));
	Fire->Shape(21.f, 115.f, 18);

	Flame = CreateDefaultSubobject<UPointLightComponent>(TEXT("Flame"));
	Flame->SetupAttachment(RootComponent);
	Flame->SetRelativeLocation(FVector(0.f, 0.f, 175.f));
	// A soft source keeps the barrel from stamping a hard disc under itself.
	Flame->SourceRadius = 24.f;
	Flame->IntensityUnits = ELightUnits::Candelas;
	Flame->Intensity = FlameCandelas;
	// Lights as far as it keeps them off, and not much further.
	Flame->AttenuationRadius = FireCircle * 1.55f;
	Flame->LightColor = FColor(255, 142, 52);

	Embers = CreateDefaultSubobject<UPointLightComponent>(TEXT("Embers"));
	Embers->SetupAttachment(RootComponent);
	Embers->SetRelativeLocation(FVector(0.f, 0.f, 24.f));
	Embers->IntensityUnits = ELightUnits::Candelas;
	Embers->Intensity = 7.f;
	Embers->AttenuationRadius = 190.f;
	Embers->LightColor = FColor(255, 96, 24);
	Embers->CastShadows = false;

	Zone = CreateDefaultSubobject<UKeeperLightSource>(TEXT("Zone"));
	Zone->SetupAttachment(RootComponent);
	Zone->Radius = FireCircle;
}

void AKeeperLamp::BeginPlay()
{
	Super::BeginPlay();
	Crackle = KeeperAudio::Loop(RootComponent, TEXT("fire_loop"), 1800.f);
	Refresh();
}

void AKeeperLamp::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (State && State->IsPlaying() && State->IsNight() && IsBurning())
	{
		// Wind and rain strip a fire faster every night.
		const float Hunger = 1.f + 0.18f * (State->GetClock().DayNumber - 1);
		const AKeeperCharacter* Keeper = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
		const float Tinder = Keeper && Keeper->Has(EKeeperUpgrade::DryTinder) ? KeeperUpgradeRules::TinderBurn : 1.f;
		BurnSeconds = FMath::Max(0.f, BurnSeconds - DeltaSeconds * Hunger / Tinder);

		if (const AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>())
		{
			const TArray<TObjectPtr<AKeeperCreature>> Ashore = Mode->GetCreatures();
			for (AKeeperCreature* Creature : Ashore)
			{
				if (IsValid(Creature) && Zone->Covers(Creature->GetActorLocation()))
				{
					Creature->Burn(KeeperCombatRules::FireDamage * DeltaSeconds, false);
				}
			}
		}
	}
	Burst = FMath::Max(0.f, Burst - DeltaSeconds * 0.9f);

	if (IsBurning())
	{
		const float Time = GetWorld()->GetTimeSeconds() + GetUniqueID() % 97;
		// The light breathes with the flame over it, and gutters a little besides.
		Flame->SetIntensity(FlameCandelas * (0.88f + 0.09f * FMath::Sin(Time * UE_TWO_PI * 2.1f)
			+ 0.1f * FMath::PerlinNoise1D(Time * 4.5f)) * (1.f + 5.f * Burst));
		Flame->SetAttenuationRadius(FireCircle * 1.55f * (1.f + 0.7f * Burst));
		// A dying fire shrinks, so it can be read from across the island.
		const float Size = FMath::Lerp(0.55f, 1.15f, FMath::Min(1.f, BurnSeconds / 60.f));
		Fire->SetStrength(FMath::Square(Size * (1.f + 1.4f * Burst)));
	}
	KeeperAudio::Drive(Crackle, IsBurning() ? 0.8f : 0.f, DeltaSeconds);
	Refresh();
}

void AKeeperLamp::Flare()
{
	BurnSeconds = FMath::Min(MaxSeconds, BurnSeconds + SecondsPerFlare);
	Burst = 1.f;
	KeeperAudio::PlayAt(this, TEXT("explosion"), GetActorLocation(), 0.7f, 1.35f, 5000.f);
	AKeeperBlast::Spawn(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 70.f), 0.4f, false);
	if (const AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>())
	{
		const TArray<TObjectPtr<AKeeperCreature>> Ashore = Mode->GetCreatures();
		for (AKeeperCreature* Creature : Ashore)
		{
			if (IsValid(Creature) && FVector::Dist2D(Creature->GetActorLocation(), GetActorLocation()) < KeeperCombatRules::FireBurstRadius)
			{
				Creature->Burn(KeeperCombatRules::FireBurstDamage, false);
			}
		}
	}
	Refresh();
}

void AKeeperLamp::Refresh()
{
	Zone->bLit = IsBurning();
	Flame->SetVisibility(IsBurning());
	Embers->SetVisibility(IsBurning());
	if (!IsBurning())
	{
		Fire->SetStrength(0.f);
	}
}

FString AKeeperLamp::GetPrompt(const AKeeperCharacter& Player) const
{
	if (Player.GetResource(EKeeperResource::Wood) == 0)
	{
		return IsBurning() ? FString::Printf(TEXT("Fire: %d s left"), FMath::CeilToInt(BurnSeconds))
			: FString(TEXT("A cold barrel: find wood"));
	}
	if (BurnSeconds > MaxSeconds - 1.f)
	{
		return FString::Printf(TEXT("The fire is stoked high  (%d s)"), FMath::CeilToInt(BurnSeconds));
	}
	return IsBurning() ? FString::Printf(TEXT("[E] Feed the fire  (%d s left)"), FMath::CeilToInt(BurnSeconds))
		: FString(TEXT("[E] Light the fire"));
}

void AKeeperLamp::Interact(AKeeperCharacter& Player)
{
	if (BurnSeconds <= MaxSeconds - 1.f && Player.SpendResource(EKeeperResource::Wood, 1))
	{
		KeeperAudio::PlayAt(this, IsBurning() ? TEXT("take") : TEXT("ignite"), GetActorLocation());
		BurnSeconds = FMath::Min(MaxSeconds, BurnSeconds + SecondsPerLog);
	}
	Refresh();
}

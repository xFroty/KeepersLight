#include "World/KeeperLamp.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Game/KeeperGameState.h"
#include "Player/KeeperCharacter.h"
#include "World/KeeperArt.h"
#include "World/KeeperAudio.h"
#include "World/KeeperLightSource.h"

namespace
{
	constexpr float SecondsPerLog = 40.f;
	constexpr float MaxSeconds = 120.f;
	constexpr float FlameCandelas = 70.f;
}

AKeeperLamp::AKeeperLamp()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	KeeperArt::Add(this, TEXT("Stove"), KeeperArt::Scan(TEXT("barrel_stove")));
	Fire = KeeperArt::AddEffect(this, TEXT("Fire"), KeeperArt::Mesh(TEXT("SM_Flames")), FVector(0.f, 0.f, 76.f));

	Flame = CreateDefaultSubobject<UPointLightComponent>(TEXT("Flame"));
	Flame->SetupAttachment(RootComponent);
	Flame->SetRelativeLocation(FVector(0.f, 0.f, 175.f));
	// A soft source keeps the barrel from stamping a hard disc under itself.
	Flame->SourceRadius = 24.f;
	Flame->IntensityUnits = ELightUnits::Candelas;
	Flame->Intensity = FlameCandelas;
	Flame->AttenuationRadius = 1200.f;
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
	Zone->Radius = 480.f;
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
		BurnSeconds = FMath::Max(0.f, BurnSeconds - DeltaSeconds * Hunger);
	}

	if (IsBurning())
	{
		const float Time = GetWorld()->GetTimeSeconds() + GetUniqueID() % 97;
		Flame->SetIntensity(FlameCandelas * (0.9f + 0.1f * FMath::PerlinNoise1D(Time * 6.f)));
		// A dying fire shrinks, so it can be read from across the island.
		const float Size = FMath::Lerp(0.55f, 1.15f, FMath::Min(1.f, BurnSeconds / 60.f));
		Fire->SetRelativeScale3D(FVector(Size, Size, Size * (1.f + 0.08f * FMath::PerlinNoise1D(Time * 9.f))));
	}
	KeeperAudio::Drive(Crackle, IsBurning() ? 0.8f : 0.f, DeltaSeconds);
	Refresh();
}

void AKeeperLamp::Refresh()
{
	Zone->bLit = IsBurning();
	Flame->SetVisibility(IsBurning());
	Embers->SetVisibility(IsBurning());
	Fire->SetVisibility(IsBurning());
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

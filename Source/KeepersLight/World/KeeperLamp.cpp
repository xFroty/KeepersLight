#include "World/KeeperLamp.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Game/KeeperGameState.h"
#include "Player/KeeperCharacter.h"
#include "World/KeeperLightSource.h"
#include "World/KeeperProp.h"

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

	KeeperProp::Add(this, TEXT("Post"), KeeperProp::EShape::Cylinder, FVector(0.f, 0.f, 45.f), FVector(16.f, 16.f, 90.f));
	Basket = KeeperProp::Add(this, TEXT("Basket"), KeeperProp::EShape::Cylinder, FVector(0.f, 0.f, 105.f), FVector(55.f, 55.f, 30.f));

	Flame = CreateDefaultSubobject<UPointLightComponent>(TEXT("Flame"));
	Flame->SetupAttachment(RootComponent);
	Flame->SetRelativeLocation(FVector(0.f, 0.f, 160.f));
	Flame->IntensityUnits = ELightUnits::Candelas;
	Flame->Intensity = FlameCandelas;
	Flame->AttenuationRadius = 1200.f;
	Flame->LightColor = FColor(255, 142, 52);

	Zone = CreateDefaultSubobject<UKeeperLightSource>(TEXT("Zone"));
	Zone->SetupAttachment(RootComponent);
	Zone->Radius = 480.f;
}

void AKeeperLamp::BeginPlay()
{
	Super::BeginPlay();
	KeeperProp::Tint(Basket, FLinearColor(0.05f, 0.035f, 0.025f));
	Refresh();
}

void AKeeperLamp::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (State && State->IsPlaying() && State->IsNight() && IsBurning())
	{
		BurnSeconds = FMath::Max(0.f, BurnSeconds - DeltaSeconds);
	}

	if (IsBurning())
	{
		const float Time = GetWorld()->GetTimeSeconds() + GetUniqueID() % 97;
		Flame->SetIntensity(FlameCandelas * (0.9f + 0.1f * FMath::PerlinNoise1D(Time * 6.f)));
	}
	Refresh();
}

void AKeeperLamp::Refresh()
{
	Zone->bLit = IsBurning();
	Flame->SetVisibility(IsBurning());
}

FString AKeeperLamp::GetPrompt(const AKeeperCharacter& Player) const
{
	if (!IsBurning())
	{
		return FString::Printf(TEXT("[E] Light fire (%d wood)"), Player.GetResource(EKeeperResource::Wood));
	}
	return FString::Printf(TEXT("[E] Add wood    %d s left"), FMath::CeilToInt(BurnSeconds));
}

void AKeeperLamp::Interact(AKeeperCharacter& Player)
{
	if (BurnSeconds < MaxSeconds && Player.SpendResource(EKeeperResource::Wood, 1))
	{
		BurnSeconds = FMath::Min(MaxSeconds, BurnSeconds + SecondsPerLog);
	}
	Refresh();
}

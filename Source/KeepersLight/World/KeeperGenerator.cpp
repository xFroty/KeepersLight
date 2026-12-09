#include "World/KeeperGenerator.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Game/KeeperGameState.h"
#include "Player/KeeperCharacter.h"
#include "World/KeeperLightSource.h"
#include "World/KeeperProp.h"

namespace
{
	constexpr float FuelPerCan = 35.f;
	constexpr float FuelCapacity = 100.f;
	constexpr float FuelPerSecond = 0.9f;
}

AKeeperGenerator::AKeeperGenerator()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Body = KeeperProp::Add(this, TEXT("Body"), KeeperProp::EShape::Cube, FVector(0.f, 0.f, 55.f), FVector(160.f, 90.f, 110.f));
	KeeperProp::Add(this, TEXT("Pole"), KeeperProp::EShape::Cylinder, FVector(0.f, 90.f, 190.f), FVector(14.f, 14.f, 380.f));

	Floodlight = CreateDefaultSubobject<UPointLightComponent>(TEXT("Floodlight"));
	Floodlight->SetupAttachment(RootComponent);
	Floodlight->SetRelativeLocation(FVector(0.f, 90.f, 400.f));
	Floodlight->IntensityUnits = ELightUnits::Candelas;
	Floodlight->Intensity = 260.f;
	Floodlight->AttenuationRadius = 2200.f;
	Floodlight->LightColor = FColor(255, 224, 180);

	Zone = CreateDefaultSubobject<UKeeperLightSource>(TEXT("Zone"));
	Zone->SetupAttachment(RootComponent);
	Zone->Radius = 900.f;
}

void AKeeperGenerator::BeginPlay()
{
	Super::BeginPlay();
	KeeperProp::Tint(Body, FLinearColor(0.12f, 0.16f, 0.08f));
	Refresh();
}

bool AKeeperGenerator::IsRunning() const
{
	return bRepaired && Fuel > 0.f;
}

void AKeeperGenerator::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (State && State->IsPlaying() && State->IsNight() && IsRunning())
	{
		Fuel = FMath::Max(0.f, Fuel - FuelPerSecond * DeltaSeconds);
	}
	Refresh();
}

void AKeeperGenerator::Refresh()
{
	Zone->bLit = IsRunning();
	Floodlight->SetVisibility(IsRunning());
}

FString AKeeperGenerator::GetPrompt(const AKeeperCharacter& Player) const
{
	if (!bRepaired)
	{
		return FString::Printf(TEXT("[E] Repair generator (%d/%d scrap)"),
			Player.GetResource(EKeeperResource::Scrap), RepairScrap);
	}
	return FString::Printf(TEXT("[E] Add fuel    tank %d%%"), FMath::CeilToInt(Fuel));
}

void AKeeperGenerator::Interact(AKeeperCharacter& Player)
{
	if (!bRepaired)
	{
		bRepaired = Player.SpendResource(EKeeperResource::Scrap, RepairScrap);
	}
	else if (Fuel < FuelCapacity && Player.SpendResource(EKeeperResource::Fuel, 1))
	{
		Fuel = FMath::Min(FuelCapacity, Fuel + FuelPerCan);
	}
	Refresh();
}

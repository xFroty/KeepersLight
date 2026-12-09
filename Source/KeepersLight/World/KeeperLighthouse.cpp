#include "World/KeeperLighthouse.h"

#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "World/KeeperGenerator.h"
#include "World/KeeperProp.h"

namespace
{
	constexpr float TowerHeight = 1800.f;
	constexpr float BeamDegreesPerSecond = 28.f;
}

AKeeperLighthouse::AKeeperLighthouse()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Tower = KeeperProp::Add(this, TEXT("Tower"), KeeperProp::EShape::Cylinder,
		FVector(0.f, 0.f, TowerHeight * 0.5f), FVector(520.f, 520.f, TowerHeight));
	KeeperProp::Add(this, TEXT("Gallery"), KeeperProp::EShape::Cylinder,
		FVector(0.f, 0.f, TowerHeight + 20.f), FVector(680.f, 680.f, 40.f));
	Roof = KeeperProp::Add(this, TEXT("Roof"), KeeperProp::EShape::Cone,
		FVector(0.f, 0.f, TowerHeight + 400.f), FVector(480.f, 480.f, 200.f));

	Lantern = CreateDefaultSubobject<USceneComponent>(TEXT("Lantern"));
	Lantern->SetupAttachment(RootComponent);
	Lantern->SetRelativeLocation(FVector(0.f, 0.f, TowerHeight + 170.f));

	Beam = CreateDefaultSubobject<USpotLightComponent>(TEXT("Beam"));
	Beam->SetupAttachment(Lantern);
	Beam->SetRelativeRotation(FRotator(-9.f, 0.f, 0.f));
	Beam->IntensityUnits = ELightUnits::Candelas;
	Beam->Intensity = 60000.f;
	Beam->AttenuationRadius = 30000.f;
	Beam->InnerConeAngle = 3.f;
	Beam->OuterConeAngle = 7.f;
	Beam->LightColor = FColor(255, 240, 205);
	Beam->VolumetricScatteringIntensity = 4.f;

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Lantern);
	Glow->IntensityUnits = ELightUnits::Candelas;
	Glow->Intensity = 150.f;
	Glow->AttenuationRadius = 900.f;
	Glow->LightColor = FColor(255, 232, 190);
}

void AKeeperLighthouse::BeginPlay()
{
	Super::BeginPlay();
	KeeperProp::Tint(Tower, FLinearColor(0.55f, 0.52f, 0.47f));
	KeeperProp::Tint(Roof, FLinearColor(0.2f, 0.02f, 0.015f));

	for (TActorIterator<AKeeperGenerator> It(GetWorld()); It; ++It)
	{
		Generator = *It;
		break;
	}
}

void AKeeperLighthouse::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const bool bPowered = Generator.IsValid() && Generator->IsRunning();
	Beam->SetVisibility(bPowered);
	Glow->SetVisibility(bPowered);
	if (bPowered)
	{
		Lantern->AddRelativeRotation(FRotator(0.f, BeamDegreesPerSecond * DeltaSeconds, 0.f));
	}
}

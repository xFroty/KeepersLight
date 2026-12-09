#include "World/KeeperGenerator.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Game/KeeperGameState.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/KeeperCharacter.h"
#include "UObject/ConstructorHelpers.h"
#include "World/KeeperArt.h"
#include "World/KeeperLightSource.h"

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

	// The scan is of a small portable set; this one has to look like it can feed a lighthouse.
	Motor = CreateDefaultSubobject<USceneComponent>(TEXT("Motor"));
	Motor->SetupAttachment(RootComponent);
	Motor->SetRelativeScale3D(FVector(1.7f));
	KeeperArt::Add(this, TEXT("Body"), KeeperArt::Scan(TEXT("portable_generator")), FVector::ZeroVector, Motor);
	for (const TCHAR* Part : { TEXT("portable_generator_dial"), TEXT("portable_generator_switch"), TEXT("portable_generator_toggle") })
	{
		KeeperArt::AddEffect(this, Part, KeeperArt::Scan(TEXT("portable_generator"), Part), FVector::ZeroVector, Motor);
	}

	KeeperArt::Add(this, TEXT("Mast"), KeeperArt::Mesh(TEXT("SM_Mast")), FVector(0.f, 90.f, 0.f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> LensMaterial(TEXT("/Game/KeepersLight/Art/Materials/M_Lens.M_Lens"));
	for (const float Side : { -40.f, 40.f })
	{
		UStaticMeshComponent* Face = KeeperArt::AddEffect(this, Side < 0.f ? TEXT("LampLeft") : TEXT("LampRight"),
			Sphere.Object, FVector(15.f, 90.f + Side, 395.f));
		Face->SetRelativeScale3D(FVector(0.05f, 0.2f, 0.14f));
		Face->SetMaterial(0, LensMaterial.Object);
		LampFaces.Add(Face);
	}

	Floodlight = CreateDefaultSubobject<UPointLightComponent>(TEXT("Floodlight"));
	Floodlight->SetupAttachment(RootComponent);
	Floodlight->SetRelativeLocation(FVector(35.f, 90.f, 375.f));
	Floodlight->IntensityUnits = ELightUnits::Candelas;
	Floodlight->Intensity = 130.f;
	Floodlight->AttenuationRadius = 2200.f;
	Floodlight->LightColor = FColor(255, 224, 180);

	Zone = CreateDefaultSubobject<UKeeperLightSource>(TEXT("Zone"));
	Zone->SetupAttachment(RootComponent);
	Zone->Radius = 900.f;
}

void AKeeperGenerator::BeginPlay()
{
	Super::BeginPlay();
	for (UStaticMeshComponent* Face : LampFaces)
	{
		LampMaterials.Add(Face->CreateAndSetMaterialInstanceDynamic(0));
	}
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

	// It shudders while it runs.
	const float Shake = IsRunning() ? FMath::Sin(GetWorld()->GetTimeSeconds() * 71.f) * 0.4f : 0.f;
	Motor->SetRelativeLocation(FVector(Shake * 0.5f, 0.f, FMath::Abs(Shake)));
	Refresh();
}

void AKeeperGenerator::Refresh()
{
	Zone->bLit = IsRunning();
	Floodlight->SetVisibility(IsRunning());
	for (UMaterialInstanceDynamic* Material : LampMaterials)
	{
		Material->SetScalarParameterValue(TEXT("Glow"), IsRunning() ? 25.f : 0.f);
	}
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

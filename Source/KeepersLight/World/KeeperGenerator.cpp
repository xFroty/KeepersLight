#include "World/KeeperGenerator.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Game/KeeperGameState.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/KeeperCharacter.h"
#include "UObject/ConstructorHelpers.h"
#include "World/KeeperArt.h"
#include "World/KeeperAudio.h"
#include "World/KeeperLightSource.h"

namespace
{
	constexpr float FuelPerCan = 35.f;
	constexpr float FuelCapacity = 100.f;
	constexpr float FuelPerSecond = 0.75f;
	/** What one blow spills, and how many stop the engine. */
	constexpr float SpiltPerBlow = 8.f;
	constexpr int32 BlowsToStall = 3;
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
	// Lights as far as it keeps them off, and not much further.
	Floodlight->AttenuationRadius = 1600.f;
	Floodlight->LightColor = FColor(255, 224, 180);

	Zone = CreateDefaultSubobject<UKeeperLightSource>(TEXT("Zone"));
	Zone->SetupAttachment(RootComponent);
	Zone->Radius = 1100.f;
}

void AKeeperGenerator::BeginPlay()
{
	Super::BeginPlay();
	Engine = KeeperAudio::Loop(RootComponent, TEXT("gen_loop"), 3500.f);
	for (UStaticMeshComponent* Face : LampFaces)
	{
		LampMaterials.Add(Face->CreateAndSetMaterialInstanceDynamic(0));
	}
	Refresh();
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
	KeeperAudio::Drive(Engine, IsRunning() ? 0.9f : 0.f, DeltaSeconds, 6.f);
	Refresh();
}

void AKeeperGenerator::Refresh()
{
	Zone->bLit = IsPowering();
	Floodlight->SetVisibility(IsPowering());
	for (UMaterialInstanceDynamic* Material : LampMaterials)
	{
		Material->SetScalarParameterValue(TEXT("Glow"), IsPowering() ? 25.f : 0.f);
	}
}

void AKeeperGenerator::Stall()
{
	bStalled = true;
	KeeperAudio::PlayAt(this, TEXT("repair"), GetActorLocation(), 1.f, 0.55f, 4000.f);
	Refresh();
}

void AKeeperGenerator::Batter()
{
	KeeperAudio::PlayAt(this, TEXT("repair"), GetActorLocation(), 1.f, 0.7f, 5000.f);
	Fuel = FMath::Max(0.f, Fuel - SpiltPerBlow);
	if (++Dents >= BlowsToStall)
	{
		Dents = 0;
		Stall();
	}
	Refresh();
}

void AKeeperGenerator::TripBreaker()
{
	bTripped = true;
	KeeperAudio::PlayAt(this, TEXT("click"), GetActorLocation(), 1.f, 0.6f, 4000.f);
	Refresh();
}

void AKeeperGenerator::ResetBreaker()
{
	bTripped = false;
	Refresh();
}

FString AKeeperGenerator::GetPrompt(const AKeeperCharacter& Player) const
{
	if (!bRepaired)
	{
		const int32 Scrap = Player.GetResource(EKeeperResource::Scrap);
		return Scrap >= RepairScrap
			? TEXT("Hold [E] to repair the generator")
			: FString::Printf(TEXT("Broken generator: needs %d scrap (you have %d)"), RepairScrap, Scrap);
	}
	if (bStalled)
	{
		return TEXT("Hold [E] to crank the generator");
	}
	if (IsFull())
	{
		return TEXT("The generator tank is full");
	}
	if (Player.GetResource(EKeeperResource::Fuel) == 0)
	{
		return FString::Printf(TEXT("Generator tank %d%%: find fuel"), FMath::CeilToInt(Fuel));
	}
	return FString::Printf(TEXT("[E] Pour in fuel  (tank %d%%)"), FMath::CeilToInt(Fuel));
}

bool AKeeperGenerator::IsFull() const
{
	// A tank that reads 100% takes no more, so a can is not poured away for a few drops.
	return FMath::CeilToInt(Fuel) >= FMath::RoundToInt(FuelCapacity);
}

float AKeeperGenerator::GetHoldSeconds(const AKeeperCharacter& Player) const
{
	if (!bRepaired)
	{
		return Player.GetResource(EKeeperResource::Scrap) >= RepairScrap ? 3.f : 0.f;
	}
	return bStalled ? 2.5f : 0.f;
}

void AKeeperGenerator::Interact(AKeeperCharacter& Player)
{
	if (!bRepaired)
	{
		bRepaired = Player.SpendResource(EKeeperResource::Scrap, RepairScrap);
		if (bRepaired)
		{
			KeeperAudio::PlayAt(this, TEXT("repair"), GetActorLocation());
		}
	}
	else if (bStalled)
	{
		bStalled = false;
		KeeperAudio::PlayAt(this, TEXT("repair"), GetActorLocation(), 1.f, 1.2f);
	}
	else if (!IsFull() && Player.SpendResource(EKeeperResource::Fuel, 1))
	{
		Fuel = FMath::Min(FuelCapacity, Fuel + FuelPerCan);
		KeeperAudio::PlayAt(this, TEXT("pour"), GetActorLocation());
	}
	Refresh();
}

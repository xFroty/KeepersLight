#include "World/KeeperBench.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/KeeperCharacter.h"
#include "UObject/ConstructorHelpers.h"
#include "World/KeeperArt.h"
#include "World/KeeperAudio.h"

namespace
{
	constexpr float PackSeconds = 1.5f;

	/** Where the loose shells stand on the bench top, in centimetres. */
	const FVector2D ShellSpots[] = { { -12.f, 8.f }, { -19.f, 4.f }, { -16.f, -5.f }, { -26.f, 11.f }, { -30.f, 0.f } };
}

AKeeperBench::AKeeperBench()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Target = CreateDefaultSubobject<UBoxComponent>(TEXT("Target"));
	Target->SetupAttachment(RootComponent);
	Target->SetRelativeLocation(FVector(0.f, 0.f, 10.f));
	Target->SetBoxExtent(FVector(74.f, 30.f, 14.f));
	Target->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Target->SetCollisionResponseToAllChannels(ECR_Ignore);
	Target->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	// A handful of loaded shells says what the bench is for.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Plain(TEXT("/Engine/BasicShapes/BasicShapeMaterial"));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(ShellSpots); ++Index)
	{
		const FVector At(ShellSpots[Index].X, ShellSpots[Index].Y, 0.f);
		UStaticMeshComponent* Shell = KeeperArt::AddEffect(this, *FString::Printf(TEXT("Shell%d"), Index), Cylinder.Object,
			At + FVector(0.f, 0.f, 6.f));
		Shell->SetRelativeScale3D(FVector(0.038f, 0.038f, 0.09f));
		Shell->SetMaterial(0, Plain.Object);
		Shells.Add(Shell);

		UStaticMeshComponent* Cap = KeeperArt::AddEffect(this, *FString::Printf(TEXT("Cap%d"), Index), Cylinder.Object,
			At + FVector(0.f, 0.f, 1.5f));
		Cap->SetRelativeScale3D(FVector(0.043f, 0.043f, 0.03f));
		Cap->SetMaterial(0, Plain.Object);
		Caps.Add(Cap);
	}

	// The same slow glimmer as the things lying about to be taken.
	UPointLightComponent* Glimmer = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glimmer"));
	Glimmer->SetupAttachment(RootComponent);
	Glimmer->SetRelativeLocation(FVector(-20.f, 14.f, 45.f));
	Glimmer->IntensityUnits = ELightUnits::Candelas;
	Glimmer->Intensity = 0.8f;
	Glimmer->AttenuationRadius = 150.f;
	Glimmer->LightColor = FColor(255, 214, 150);
	Glimmer->CastShadows = false;
}

void AKeeperBench::BeginPlay()
{
	Super::BeginPlay();

	auto Paint = [](UStaticMeshComponent* Part, const FLinearColor& Color)
	{
		if (UMaterialInstanceDynamic* Material = Part->CreateAndSetMaterialInstanceDynamic(0))
		{
			Material->SetVectorParameterValue(TEXT("Color"), Color);
		}
	};
	for (UStaticMeshComponent* Shell : Shells)
	{
		Paint(Shell, FLinearColor(0.22f, 0.012f, 0.008f));
	}
	for (UStaticMeshComponent* Cap : Caps)
	{
		Paint(Cap, FLinearColor(0.25f, 0.15f, 0.035f));
	}
}

bool AKeeperBench::CanPack(const AKeeperCharacter& Player)
{
	return Player.GetFlares() < Player.GetFlareCapacity()
		&& Player.GetResource(EKeeperResource::Scrap) >= ScrapPerPack
		&& Player.GetResource(EKeeperResource::Fuel) >= FuelPerPack;
}

FString AKeeperBench::GetPrompt(const AKeeperCharacter& Player) const
{
	if (Player.GetFlares() >= Player.GetFlareCapacity())
	{
		return TEXT("Workbench. You cannot carry more flares.");
	}
	return CanPack(Player) ? FString::Printf(TEXT("Hold [E] to pack flares  (%d scrap, %d fuel)"), ScrapPerPack, FuelPerPack)
		: FString::Printf(TEXT("Workbench. Flares need %d scrap and %d fuel."), ScrapPerPack, FuelPerPack);
}

float AKeeperBench::GetHoldSeconds(const AKeeperCharacter& Player) const
{
	return CanPack(Player) ? PackSeconds : 0.f;
}

void AKeeperBench::Interact(AKeeperCharacter& Player)
{
	if (!CanPack(Player))
	{
		return;
	}
	Player.SpendResource(EKeeperResource::Scrap, ScrapPerPack);
	Player.SpendResource(EKeeperResource::Fuel, FuelPerPack);
	Player.AddFlares(FlaresPerPack);
	KeeperAudio::Play(this, TEXT("craft"), 0.9f);
}

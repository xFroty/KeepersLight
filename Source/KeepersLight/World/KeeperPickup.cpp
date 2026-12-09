#include "World/KeeperPickup.h"

#include "Components/StaticMeshComponent.h"
#include "Game/KeeperGameState.h"
#include "World/KeeperProp.h"

namespace
{
	const TCHAR* ResourceName(EKeeperResource Resource)
	{
		switch (Resource)
		{
		case EKeeperResource::Wood: return TEXT("wood");
		case EKeeperResource::Fuel: return TEXT("fuel");
		default: return TEXT("scrap");
		}
	}
}

AKeeperPickup::AKeeperPickup()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Mesh = KeeperProp::Add(this, TEXT("Mesh"), KeeperProp::EShape::Cube, FVector(0.f, 0.f, 20.f), FVector(40.f));

	// Can be looked at, never blocks the way.
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	Mesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
}

void AKeeperPickup::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// Shape tells the resources apart even in the dark.
	switch (Resource)
	{
	case EKeeperResource::Wood: Mesh->SetRelativeScale3D(FVector(1.1f, 0.3f, 0.25f)); break;
	case EKeeperResource::Fuel: Mesh->SetRelativeScale3D(FVector(0.3f, 0.45f, 0.6f)); break;
	default: Mesh->SetRelativeScale3D(FVector(0.55f, 0.55f, 0.18f)); break;
	}
}

void AKeeperPickup::BeginPlay()
{
	Super::BeginPlay();

	switch (Resource)
	{
	case EKeeperResource::Wood: KeeperProp::Tint(Mesh, FLinearColor(0.22f, 0.1f, 0.03f)); break;
	case EKeeperResource::Fuel: KeeperProp::Tint(Mesh, FLinearColor(0.5f, 0.02f, 0.01f)); break;
	default: KeeperProp::Tint(Mesh, FLinearColor(0.25f, 0.3f, 0.35f)); break;
	}

	if (AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>())
	{
		State->OnPhaseChanged.AddWeakLambda(this, [this](EKeeperPhase Phase)
		{
			if (Phase == EKeeperPhase::Day)
			{
				SetAvailable(true);
			}
		});
	}
}

FString AKeeperPickup::GetPrompt(const AKeeperCharacter& Player) const
{
	return FString::Printf(TEXT("[E] Take %s"), ResourceName(Resource));
}

void AKeeperPickup::Interact(AKeeperCharacter& Player)
{
	if (IsAvailable())
	{
		Player.AddResource(Resource, Amount);
		SetAvailable(false);
	}
}

void AKeeperPickup::SetAvailable(bool bAvailable)
{
	SetActorHiddenInGame(!bAvailable);
	SetActorEnableCollision(bAvailable);
}

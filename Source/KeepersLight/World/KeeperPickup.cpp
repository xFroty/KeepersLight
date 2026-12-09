#include "World/KeeperPickup.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Game/KeeperGameState.h"
#include "World/KeeperArt.h"
#include "World/KeeperAudio.h"

namespace
{
	constexpr int32 MaxPieces = 6;
	constexpr float GlimmerCandelas = 0.5f;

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
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Glimmer = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glimmer"));
	Glimmer->SetupAttachment(RootComponent);
	Glimmer->SetRelativeLocation(FVector(0.f, 0.f, 55.f));
	Glimmer->IntensityUnits = ELightUnits::Candelas;
	Glimmer->Intensity = GlimmerCandelas;
	Glimmer->AttenuationRadius = 120.f;
	Glimmer->LightColor = FColor(255, 214, 150);
	Glimmer->CastShadows = false;

	// Can be looked at, never blocks the way.
	Target = CreateDefaultSubobject<UBoxComponent>(TEXT("Target"));
	Target->SetupAttachment(RootComponent);
	Target->SetRelativeLocation(FVector(0.f, 0.f, 24.f));
	Target->SetBoxExtent(FVector(38.f, 38.f, 26.f));
	Target->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Target->SetCollisionResponseToAllChannels(ECR_Ignore);
	Target->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	for (int32 Index = 0; Index < MaxPieces; ++Index)
	{
		UStaticMeshComponent* Piece = KeeperArt::Add(this, *FString::Printf(TEXT("Piece%d"), Index), nullptr);
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Piece->SetMobility(EComponentMobility::Movable);
		Pieces.Add(Piece);
	}

	for (const TCHAR* Part : { TEXT("dry_branches_medium_01_a"), TEXT("dry_branches_medium_01_b"), TEXT("dry_branches_medium_01_c") })
	{
		WoodMeshes.Add(KeeperArt::Scan(TEXT("dry_branches_medium_01"), Part));
	}
	FuelMeshes.Add(KeeperArt::Scan(TEXT("metal_jerrycan")));
	for (const TCHAR* Part : { TEXT("metal_toolbox"), TEXT("metal_toolbox_handle"), TEXT("metal_toolbox_handle_latch_l"),
		TEXT("metal_toolbox_handle_latch_r"), TEXT("metal_toolbox_lid"), TEXT("metal_toolbox_tray") })
	{
		ScrapMeshes.Add(KeeperArt::Scan(TEXT("metal_toolbox"), Part));
	}
}

void AKeeperPickup::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	const TArray<TObjectPtr<UStaticMesh>>& Meshes = Resource == EKeeperResource::Wood ? WoodMeshes
		: Resource == EKeeperResource::Fuel ? FuelMeshes : ScrapMeshes;
	const float Scale = Resource == EKeeperResource::Wood ? 1.f : Resource == EKeeperResource::Fuel ? 1.2f : 1.35f;

	for (int32 Index = 0; Index < Pieces.Num(); ++Index)
	{
		UStaticMesh* Mesh = Meshes.IsValidIndex(Index) ? Meshes[Index].Get() : nullptr;
		Pieces[Index]->SetStaticMesh(Mesh);
		if (!Mesh)
		{
			continue;
		}

		FVector Offset = FVector::ZeroVector;
		float Yaw = 0.f;
		if (Resource == EKeeperResource::Wood)
		{
			// The branches are scanned side by side; cross them into one pile.
			const FBox Box = Mesh->GetBoundingBox();
			Yaw = (Index - 1) * 48.f;
			Offset = -FRotator(0.f, Yaw, 0.f).RotateVector(FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z)) * Scale
				+ FVector(0.f, 0.f, Index * 5.f);
		}
		// The parts of the other two are already in place around their shared origin.
		Pieces[Index]->SetRelativeTransform(FTransform(FRotator(0.f, Yaw, 0.f), Offset, FVector(Scale)));
	}
}

void AKeeperPickup::BeginPlay()
{
	Super::BeginPlay();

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

void AKeeperPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Each one a little out of step with its neighbours.
	const float Wave = FMath::Sin(GetWorld()->GetTimeSeconds() * 2.2f + GetActorLocation().X * 0.01f);
	Glimmer->SetIntensity(GlimmerCandelas * FMath::Square(0.5f + 0.5f * Wave));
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
		KeeperAudio::Play(this, TEXT("take"), 0.8f, FMath::FRandRange(0.92f, 1.08f));
		SetAvailable(false);
	}
}

void AKeeperPickup::SetAvailable(bool bAvailable)
{
	SetActorHiddenInGame(!bAvailable);
	SetActorEnableCollision(bAvailable);
}

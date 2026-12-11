#include "World/KeeperChest.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Game/KeeperGameState.h"
#include "KeepersLight.h"
#include "Player/KeeperCharacter.h"
#include "UObject/ConstructorHelpers.h"
#include "World/KeeperArt.h"
#include "World/KeeperAudio.h"

namespace
{
	constexpr float ForceSeconds = 2.5f;
	constexpr int32 ChestFlares = 3;
	constexpr int32 ChestFuel = 2;
	/** Flares are given only when at least this many of them can be carried. */
	constexpr int32 FlareRoom = 2;
	constexpr float LidSwing = 108.f;
	constexpr float GleamCandelas = 1.1f;

	UStaticMesh* ChestMesh(const TCHAR* Path)
	{
		const ConstructorHelpers::FObjectFinder<UStaticMesh> Found(Path);
		return Found.Object;
	}
}

AKeeperChest::AKeeperChest()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	KeeperArt::Add(this, TEXT("Chest"), ChestMesh(TEXT("/Game/KeepersLight/Art/Wreck/SM_WreckChest.SM_WreckChest")));
	// The hinge runs along the top of the back.
	Lid = KeeperArt::Add(this, TEXT("Lid"), ChestMesh(TEXT("/Game/KeepersLight/Art/Wreck/SM_WreckChestLid.SM_WreckChestLid")),
		FVector(-29.f, 0.f, 46.f));
	Lid->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Lid->SetMobility(EComponentMobility::Movable);

	Target = CreateDefaultSubobject<UBoxComponent>(TEXT("Target"));
	Target->SetupAttachment(RootComponent);
	Target->SetRelativeLocation(FVector(0.f, 0.f, 36.f));
	Target->SetBoxExtent(FVector(34.f, 58.f, 36.f));
	Target->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Target->SetCollisionResponseToAllChannels(ECR_Ignore);
	Target->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	Gleam = CreateDefaultSubobject<UPointLightComponent>(TEXT("Gleam"));
	Gleam->SetupAttachment(RootComponent);
	Gleam->SetRelativeLocation(FVector(70.f, 0.f, 75.f));
	Gleam->IntensityUnits = ELightUnits::Candelas;
	Gleam->Intensity = GleamCandelas;
	Gleam->AttenuationRadius = 220.f;
	Gleam->LightColor = FColor(255, 206, 130);
	Gleam->CastShadows = false;
}

void AKeeperChest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	Open = FMath::FInterpConstantTo(Open, bStocked ? 0.f : 1.f, DeltaSeconds, 1.8f);
	Lid->SetRelativeRotation(FRotator(LidSwing * FMath::InterpEaseOut(0.f, 1.f, Open, 2.f), 0.f, 0.f));

	const float Wave = FMath::Sin(GetWorld()->GetTimeSeconds() * 2.2f);
	Gleam->SetIntensity(bStocked ? GleamCandelas * (0.35f + 0.65f * FMath::Square(0.5f + 0.5f * Wave)) : 0.f);
}

FString AKeeperChest::GetPrompt(const AKeeperCharacter& Player) const
{
	return bStocked ? TEXT("Hold [E] to force the sea chest") : TEXT("The sea chest is empty");
}

float AKeeperChest::GetHoldSeconds(const AKeeperCharacter& Player) const
{
	return bStocked ? ForceSeconds : 0.f;
}

void AKeeperChest::Interact(AKeeperCharacter& Player)
{
	if (!bStocked)
	{
		return;
	}
	bStocked = false;

	// Whichever the keeper is shorter of.
	const bool bFlares = Player.GetFlareCapacity() - Player.GetFlares() >= FlareRoom;
	if (bFlares)
	{
		Player.AddFlares(ChestFlares);
	}
	else
	{
		Player.AddResource(EKeeperResource::Fuel, ChestFuel);
	}
	Player.OfferUpgrade();

	if (AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>())
	{
		const TCHAR* Found = bFlares ? TEXT("dry flares") : TEXT("two cans of fuel");
		State->Say(FString(), Player.GetOffer().Num() > 0
			? FString::Printf(TEXT("In the chest: %s, and something worth keeping. Press 1, 2 or 3."), Found)
			: FString::Printf(TEXT("In the chest: %s."), Found), 7.f);
	}
	KeeperAudio::PlayAt(this, TEXT("repair"), GetActorLocation(), 1.f, 0.65f);
	KeeperAudio::Play(this, TEXT("take"), 0.9f, 0.8f);
	UE_LOG(LogKeepersLight, Log, TEXT("The sea chest is opened: %s"), bFlares ? TEXT("flares") : TEXT("fuel"));
}

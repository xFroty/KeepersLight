#include "World/KeeperCrate.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Game/KeeperGameState.h"
#include "Player/KeeperCharacter.h"
#include "Rules/KeeperVessels.h"
#include "World/KeeperArt.h"
#include "World/KeeperAudio.h"

namespace
{
	constexpr float WashSeconds = 7.f;
	/** From the middle of the island: where it is first seen afloat, and where it fetches up. */
	constexpr float AfloatRadius = 4500.f;
	constexpr float BeachRadius = 3550.f;
	constexpr float CrateGlimmer = 6.f;
}

AKeeperCrate::AKeeperCrate()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	for (const TCHAR* Part : { TEXT("wooden_crate_01"), TEXT("wooden_crate_01_lid"), TEXT("wooden_crate_01_latch") })
	{
		UStaticMeshComponent* Piece = KeeperArt::Add(this, Part, KeeperArt::Scan(TEXT("wooden_crate_01"), Part));
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	Target = CreateDefaultSubobject<UBoxComponent>(TEXT("Target"));
	Target->SetupAttachment(RootComponent);
	Target->SetRelativeLocation(FVector(0.f, 0.f, 30.f));
	Target->SetBoxExtent(FVector(55.f, 45.f, 35.f));
	Target->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Target->SetCollisionResponseToAllChannels(ECR_Ignore);
	Target->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	Glimmer = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glimmer"));
	Glimmer->SetupAttachment(RootComponent);
	Glimmer->SetRelativeLocation(FVector(0.f, 0.f, 110.f));
	Glimmer->IntensityUnits = ELightUnits::Candelas;
	Glimmer->Intensity = CrateGlimmer;
	Glimmer->AttenuationRadius = 320.f;
	Glimmer->LightColor = FColor(255, 214, 150);
	Glimmer->CastShadows = false;
}

AKeeperCrate* AKeeperCrate::Wash(UWorld* World, float Bearing)
{
	// Up a clear bit of beach: not on top of one of the big rocks.
	FVector Rest = FRotator(0.f, Bearing, 0.f).Vector() * BeachRadius;
	for (const float Off : { 0.f, 5.f, -5.f, 10.f, -10.f, 16.f, -16.f })
	{
		const FVector Try = FRotator(0.f, Bearing + Off, 0.f).Vector() * BeachRadius;
		FHitResult Hit;
		if (World->LineTraceSingleByObjectType(Hit, Try + FVector(0.f, 0.f, 2000.f), Try - FVector(0.f, 0.f, 500.f),
			FCollisionObjectQueryParams(ECC_WorldStatic)))
		{
			Rest = Hit.Location;
			if (Hit.Location.Z < 150.f && Hit.ImpactNormal.Z > 0.85f)
			{
				break;
			}
		}
	}
	const FVector Afloat = FRotator(0.f, Bearing, 0.f).Vector() * AfloatRadius + FVector(0.f, 0.f, 20.f);
	AKeeperCrate* Crate = World->SpawnActor<AKeeperCrate>(Afloat, FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f));
	if (Crate)
	{
		Crate->Afloat = Afloat;
		Crate->Rest = Rest;
	}
	return Crate;
}

void AKeeperCrate::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Time = GetWorld()->GetTimeSeconds();
	if (Age < WashSeconds)
	{
		Age += DeltaSeconds;
		const float Share = FMath::SmoothStep(0.f, 1.f, Age / WashSeconds);
		const float Bob = (1.f - Share) * FMath::Sin(Time * 2.4f) * 18.f;
		SetActorLocation(FMath::Lerp(Afloat, Rest, Share) + FVector(0.f, 0.f, Bob));
	}
	Glimmer->SetIntensity(CrateGlimmer * (0.35f + 0.65f * FMath::Square(0.5f + 0.5f * FMath::Sin(Time * 2.2f))));
}

FString AKeeperCrate::GetPrompt(const AKeeperCharacter& Player) const
{
	return TEXT("[E] Open the crate");
}

void AKeeperCrate::Interact(AKeeperCharacter& Player)
{
	Player.AddFlares(KeeperVesselRules::CrateFlares);
	Player.AddResource(EKeeperResource::Fuel, KeeperVesselRules::CrateFuel);
	KeeperAudio::Play(this, TEXT("take"), 0.9f, 0.8f);
	if (AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>())
	{
		State->Say(FString(), FString::Printf(TEXT("%d flares and a can of fuel."), KeeperVesselRules::CrateFlares), 4.f);
	}
	Destroy();
}

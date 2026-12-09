#include "World/KeeperShip.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "World/KeeperArt.h"
#include "World/KeeperAudio.h"

AKeeperShip::AKeeperShip()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Hull = KeeperArt::Add(this, TEXT("Hull"), KeeperArt::Mesh(TEXT("SM_Steamer")));
	Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Deck lamps, so she is more than a shadow with bright dots on it.
	for (const float Along : { -1400.f, 0.f, 1500.f })
	{
		UPointLightComponent* Lamp = CreateDefaultSubobject<UPointLightComponent>(*FString::Printf(TEXT("Lamp%d"), Lamps.Num()));
		Lamp->SetupAttachment(Hull);
		Lamp->SetRelativeLocation(FVector(Along, 0.f, 900.f));
		Lamp->IntensityUnits = ELightUnits::Candelas;
		Lamp->Intensity = 220.f;
		Lamp->AttenuationRadius = 2400.f;
		Lamp->LightColor = FColor(255, 205, 140);
		Lamp->CastShadows = false;
		Lamps.Add(Lamp);
	}
}

void AKeeperShip::Sail(const FVector& InVelocity)
{
	Velocity = InVelocity;
	Course = GetActorLocation();
	SetActorRotation(Velocity.Rotation());
}

void AKeeperShip::Founder()
{
	if (!bFoundering)
	{
		bFoundering = true;
		KeeperAudio::PlayAt(this, TEXT("foghorn"), GetActorLocation(), 1.f, 0.7f, 80000.f);
	}
}

void AKeeperShip::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const float Time = GetWorld()->GetTimeSeconds();
	float Speed = 1.f;
	if (bFoundering)
	{
		Sinking += DeltaSeconds;
		Speed = FMath::Max(0.f, 1.f - Sinking / 4.f);
		// The lamps drown one by one.
		for (int32 Index = 0; Index < Lamps.Num(); ++Index)
		{
			Lamps[Index]->SetVisibility(Sinking < 6.f + 3.f * Index);
		}
	}
	Course += Velocity * Speed * DeltaSeconds;

	const float Heel = FMath::Min(1.f, Sinking / 9.f);
	const FRotator Facing = Velocity.Rotation();
	SetActorLocationAndRotation(
		Course + FVector(0.f, 0.f, FMath::Sin(Time * 0.7f) * 25.f - Heel * 520.f - FMath::Max(0.f, Sinking - 9.f) * 45.f),
		FRotator(FMath::Sin(Time * 0.5f) * 1.4f - Heel * 14.f, Facing.Yaw, FMath::Sin(Time * 0.43f) * 2.2f + Heel * 34.f));

	if (!bFoundering && (HornIn -= DeltaSeconds) <= 0.f)
	{
		HornIn = 34.f;
		KeeperAudio::PlayAt(this, TEXT("foghorn"), GetActorLocation(), 0.8f, 1.3f, 80000.f);
	}
}

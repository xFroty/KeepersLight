#include "World/KeeperFuseBox.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "World/KeeperArt.h"
#include "World/KeeperAudio.h"
#include "World/KeeperGenerator.h"

AKeeperFuseBox::AKeeperFuseBox()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Box = KeeperArt::Add(this, TEXT("Box"), KeeperArt::Mesh(TEXT("SM_FuseBox")));

	Warning = CreateDefaultSubobject<UPointLightComponent>(TEXT("Warning"));
	Warning->SetupAttachment(RootComponent);
	Warning->SetRelativeLocation(FVector(40.f, 0.f, 25.f));
	Warning->IntensityUnits = ELightUnits::Candelas;
	Warning->Intensity = 3.f;
	Warning->AttenuationRadius = 350.f;
	Warning->CastShadows = false;
}

void AKeeperFuseBox::BeginPlay()
{
	Super::BeginPlay();

	const int32 Slot = Box->GetMaterialIndex(TEXT("FuseLamp"));
	if (Slot != INDEX_NONE)
	{
		Lamps = Box->CreateAndSetMaterialInstanceDynamic(Slot);
	}
	for (TActorIterator<AKeeperGenerator> It(GetWorld()); It; ++It)
	{
		Generator = *It;
		break;
	}
}

bool AKeeperFuseBox::IsTripped() const
{
	return Generator.IsValid() && Generator->IsTripped();
}

void AKeeperFuseBox::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const bool bTripped = IsTripped();
	const bool bPowered = Generator.IsValid() && Generator->IsPowering();
	// Blinks red when tripped, glows a steady green while current flows.
	const bool bBlink = FMath::Fmod(GetWorld()->GetTimeSeconds(), 0.8f) < 0.45f;
	const FLinearColor Color = bTripped ? FLinearColor(1.f, 0.05f, 0.02f) : FLinearColor(0.1f, 1.f, 0.25f);
	const bool bOn = bTripped ? bBlink : bPowered;

	Warning->SetVisibility(bOn);
	Warning->SetLightColor(Color);
	if (Lamps)
	{
		Lamps->SetVectorParameterValue(TEXT("Color"), Color);
		Lamps->SetScalarParameterValue(TEXT("Glow"), bOn ? 12.f : 0.f);
	}
}

FString AKeeperFuseBox::GetPrompt(const AKeeperCharacter& Player) const
{
	return IsTripped() ? TEXT("Hold [E] to reset the breaker") : TEXT("Breaker: closed");
}

float AKeeperFuseBox::GetHoldSeconds(const AKeeperCharacter& Player) const
{
	return IsTripped() ? 2.f : 0.f;
}

void AKeeperFuseBox::Interact(AKeeperCharacter& Player)
{
	if (IsTripped())
	{
		Generator->ResetBreaker();
		KeeperAudio::PlayAt(this, TEXT("click"), GetActorLocation(), 1.f, 0.8f);
	}
}

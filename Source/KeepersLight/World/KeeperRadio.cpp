#include "World/KeeperRadio.h"

#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "EngineUtils.h"
#include "Game/KeeperGameState.h"
#include "GameFramework/PlayerController.h"
#include "Player/KeeperCharacter.h"
#include "Player/KeeperHUD.h"
#include "World/KeeperAudio.h"
#include "World/KeeperGenerator.h"

namespace
{
	/** Resting wakes the keeper this long before dark. */
	constexpr float WakeBefore = 15.f;
}

AKeeperRadio::AKeeperRadio()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Target = CreateDefaultSubobject<UBoxComponent>(TEXT("Target"));
	Target->SetupAttachment(RootComponent);
	Target->SetBoxExtent(FVector(34.f, 34.f, 26.f));
	Target->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Target->SetCollisionResponseToAllChannels(ECR_Ignore);
	Target->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	Dial = CreateDefaultSubobject<UPointLightComponent>(TEXT("Dial"));
	Dial->SetupAttachment(RootComponent);
	Dial->SetRelativeLocation(FVector(0.f, 40.f, 20.f));
	Dial->IntensityUnits = ELightUnits::Candelas;
	Dial->Intensity = 0.35f;
	Dial->AttenuationRadius = 130.f;
	Dial->LightColor = FColor(255, 170, 80);
	Dial->CastShadows = false;
}

void AKeeperRadio::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<AKeeperGenerator> It(GetWorld()); It; ++It)
	{
		Generator = *It;
		break;
	}
}

bool AKeeperRadio::CanRest() const
{
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	return State && State->IsPlaying() && !State->IsNight() && State->GetClock().PhaseRemaining() > WakeBefore + 5.f
		&& Generator.IsValid() && Generator->IsPowering();
}

void AKeeperRadio::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Dial->SetVisibility(CanRest());
}

FString AKeeperRadio::GetPrompt(const AKeeperCharacter& Player) const
{
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (CanRest())
	{
		return TEXT("Hold [E] to rest until dusk");
	}
	if (!State || State->IsNight())
	{
		return TEXT("Radio: nothing but static");
	}
	if (Generator.IsValid() && !Generator->IsRunning())
	{
		return TEXT("Radio: see to the generator before you rest");
	}
	if (Generator.IsValid() && Generator->IsTripped())
	{
		return TEXT("Radio: reset the breaker before you rest");
	}
	return TEXT("Radio: it is nearly dusk");
}

float AKeeperRadio::GetHoldSeconds(const AKeeperCharacter& Player) const
{
	return CanRest() ? 1.5f : 0.f;
}

void AKeeperRadio::Interact(AKeeperCharacter& Player)
{
	if (!CanRest())
	{
		return;
	}
	AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	State->HurryDusk(WakeBefore);
	Player.Rest();
	State->Say(TEXT("HARBOUR"), TEXT("Wake up, Skerry. Sun's nearly down."), 6.f);
	KeeperAudio::PlayAt(this, TEXT("click"), GetActorLocation(), 1.f, 0.7f);
	if (const APlayerController* Controller = Cast<APlayerController>(Player.GetController()))
	{
		if (AKeeperHUD* HUD = Cast<AKeeperHUD>(Controller->GetHUD()))
		{
			HUD->FadeFromBlack();
		}
	}
}

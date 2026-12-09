#include "Game/KeeperGameMode.h"

#include "Creature/KeeperCreature.h"
#include "Game/KeeperGameState.h"
#include "KeepersLight.h"
#include "Kismet/GameplayStatics.h"
#include "Player/KeeperCharacter.h"
#include "Player/KeeperHUD.h"

AKeeperGameMode::AKeeperGameMode()
{
	DefaultPawnClass = AKeeperCharacter::StaticClass();
	GameStateClass = AKeeperGameState::StaticClass();
	HUDClass = AKeeperHUD::StaticClass();
}

void AKeeperGameMode::StartPlay()
{
	if (AKeeperGameState* State = GetGameState<AKeeperGameState>())
	{
		State->OnPhaseChanged.AddUObject(this, &AKeeperGameMode::HandlePhase);
	}
	Super::StartPlay();
}

void AKeeperGameMode::HandlePhase(EKeeperPhase Phase)
{
	RemoveCreatures();

	const AKeeperGameState* State = GetGameState<AKeeperGameState>();
	if (State->IsPlaying() && Phase == EKeeperPhase::Night)
	{
		// One more with every night.
		SpawnCreatures(State->GetClock().DayNumber);
	}
}

void AKeeperGameMode::SpawnCreatures(int32 Count)
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	// Start on the far side of the island from the player.
	const float AwayFromPlayer = Player ? (-Player->GetActorLocation()).Rotation().Yaw : 0.f;

	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Yaw = AwayFromPlayer + (Index - (Count - 1) * 0.5f) * 70.f + FMath::FRandRange(-20.f, 20.f);
		const FVector Location = FRotator(0.f, Yaw, 0.f).Vector() * ShoreRadius + FVector(0.f, 0.f, 220.f);

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		if (AKeeperCreature* Creature = GetWorld()->SpawnActor<AKeeperCreature>(Location, FRotator::ZeroRotator, Params))
		{
			Creatures.Add(Creature);
		}
	}
	UE_LOG(LogKeepersLight, Log, TEXT("%d creature(s) came ashore"), Creatures.Num());
}

void AKeeperGameMode::RemoveCreatures()
{
	for (AKeeperCreature* Creature : Creatures)
	{
		if (IsValid(Creature))
		{
			Creature->Destroy();
		}
	}
	Creatures.Reset();
}

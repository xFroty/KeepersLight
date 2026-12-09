#include "Game/KeeperGameState.h"

#include "KeepersLight.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

AKeeperGameState::AKeeperGameState()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AKeeperGameState::BeginPlay()
{
	Super::BeginPlay();

	// -KeeperDay=30 -KeeperNight=20 shorten the phases for testing.
	FParse::Value(FCommandLine::Get(), TEXT("KeeperDay="), Clock.DayLength);
	FParse::Value(FCommandLine::Get(), TEXT("KeeperNight="), Clock.NightLength);
}

void AKeeperGameState::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AdvanceClock(DeltaSeconds);
}

void AKeeperGameState::Lose()
{
	if (IsPlaying())
	{
		Outcome = EKeeperOutcome::Lost;
		UE_LOG(LogKeepersLight, Log, TEXT("Run lost on day %d"), Clock.DayNumber);
	}
}

void AKeeperGameState::SkipPhase()
{
	AdvanceClock(Clock.PhaseRemaining() + KINDA_SMALL_NUMBER);
}

void AKeeperGameState::AdvanceClock(float Seconds)
{
	if (!IsPlaying() || !Clock.Advance(Seconds))
	{
		return;
	}

	if (Clock.bSurvived)
	{
		Outcome = EKeeperOutcome::Won;
		UE_LOG(LogKeepersLight, Log, TEXT("Run won"));
	}
	else
	{
		UE_LOG(LogKeepersLight, Log, TEXT("%s %d begins"),
			IsNight() ? TEXT("Night") : TEXT("Day"), Clock.DayNumber);
	}
	OnPhaseChanged.Broadcast(Clock.Phase);
}

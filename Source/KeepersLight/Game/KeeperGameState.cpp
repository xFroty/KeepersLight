#include "Game/KeeperGameState.h"

#include "KeepersLight.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Player/KeeperSettings.h"
#include "Rules/KeeperNight.h"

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

void AKeeperGameState::StartRun()
{
	if (!bStarted)
	{
		bStarted = true;
		UE_LOG(LogKeepersLight, Log, TEXT("Run started"));
		OnPhaseChanged.Broadcast(Clock.Phase);
	}
}

void AKeeperGameState::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	SpeechLeft -= DeltaSeconds;
	AdvanceClock(DeltaSeconds);
}

void AKeeperGameState::Lose(EKeeperLoss Reason)
{
	if (IsPlaying())
	{
		Outcome = EKeeperOutcome::Lost;
		Loss = Reason;
		UE_LOG(LogKeepersLight, Log, TEXT("Run lost on day %d: %s"), Clock.DayNumber,
			Reason == EKeeperLoss::Wreck ? TEXT("the ship struck") : TEXT("the keeper was taken"));
	}
}

void AKeeperGameState::AddDarkness(float Seconds)
{
	Darkness += Seconds;
	if (Darkness > GetDarkAllowance())
	{
		Lose(EKeeperLoss::Wreck);
	}
}

float AKeeperGameState::GetDarkAllowance() const
{
	return KeeperNightRules::Difficulty(FKeeperSettings::Get().Difficulty).DarkAllowance;
}

void AKeeperGameState::Say(const FString& InSpeaker, const FString& Text, float Seconds)
{
	Speaker = InSpeaker;
	Speech = Text;
	SpeechLeft = Seconds;
}

void AKeeperGameState::HurryDusk(float Remaining)
{
	if (IsPlaying() && !IsNight())
	{
		Clock.HurryTo(Remaining);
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

	Darkness = 0.f;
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

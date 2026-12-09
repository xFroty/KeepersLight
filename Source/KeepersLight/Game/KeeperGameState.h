#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "Rules/KeeperClock.h"
#include "KeeperGameState.generated.h"

enum class EKeeperOutcome : uint8
{
	Playing,
	Won,
	Lost
};

DECLARE_MULTICAST_DELEGATE_OneParam(FKeeperPhaseChanged, EKeeperPhase);

/** Owns the clock of the current run and how the run ended. */
UCLASS()
class AKeeperGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	AKeeperGameState();

	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;

	const FKeeperClock& GetClock() const { return Clock; }
	EKeeperOutcome GetOutcome() const { return Outcome; }
	bool IsPlaying() const { return Outcome == EKeeperOutcome::Playing; }
	bool IsNight() const { return Clock.Phase == EKeeperPhase::Night; }

	/** Ends the run as a loss. */
	void Lose();

	/** Jumps to the end of the current phase. Used by tests and debugging. */
	void SkipPhase();

	/** Fired when day turns to night or back. */
	FKeeperPhaseChanged OnPhaseChanged;

private:
	void AdvanceClock(float Seconds);

	FKeeperClock Clock;
	EKeeperOutcome Outcome = EKeeperOutcome::Playing;
};

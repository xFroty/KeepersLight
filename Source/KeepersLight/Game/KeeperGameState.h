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

enum class EKeeperLoss : uint8
{
	None,
	/** Something from the sea got the keeper. */
	Taken,
	/** The lamp was dark too long and the ship struck. */
	Wreck
};

DECLARE_MULTICAST_DELEGATE_OneParam(FKeeperPhaseChanged, EKeeperPhase);

/** Owns the clock of the current run, what is being said over the radio and how the run ended. */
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
	EKeeperLoss GetLoss() const { return Loss; }
	bool HasStarted() const { return bStarted; }
	bool IsPlaying() const { return bStarted && Outcome == EKeeperOutcome::Playing; }
	bool IsNight() const { return Clock.Phase == EKeeperPhase::Night; }

	/** Leaves the title screen: the clock starts to run. */
	void StartRun();

	/** Ends the run as a loss. */
	void Lose(EKeeperLoss Reason);

	/** Counts time the great lamp spends dark tonight; too much of it loses the ship. */
	void AddDarkness(float Seconds);
	float GetDarkness() const { return Darkness; }
	/** How much of it there may be, which the difficulty decides. */
	float GetDarkAllowance() const;

	/** Shows a line of speech or a warning for a few seconds. */
	void Say(const FString& Speaker, const FString& Text, float Seconds = 7.f);
	const FString& GetSpeaker() const { return Speaker; }
	const FString& GetSpeech() const { return Speech; }
	/** Seconds the current line has left; zero or less when there is none. */
	float GetSpeechLeft() const { return SpeechLeft; }

	/** Leaves only this much of the day. Does nothing at night. */
	void HurryDusk(float Remaining);

	/** Jumps to the end of the current phase. Used by tests and debugging. */
	void SkipPhase();

	/** Tests give themselves a night long enough to get everything done in. */
	void SetNightLength(float Seconds) { Clock.NightLength = Seconds; }

	/** Fired when day turns to night or back. */
	FKeeperPhaseChanged OnPhaseChanged;

private:
	void AdvanceClock(float Seconds);

	FKeeperClock Clock;
	EKeeperOutcome Outcome = EKeeperOutcome::Playing;
	EKeeperLoss Loss = EKeeperLoss::None;
	bool bStarted = false;
	float Darkness = 0.f;
	FString Speaker;
	FString Speech;
	float SpeechLeft = 0.f;
};

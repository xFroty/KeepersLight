#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "KeeperStalker.generated.h"

class AKeeperCharacter;
class AKeeperGameState;
class UAnimSequence;
class UAudioComponent;
class UMaterialInstanceDynamic;

/**
 * The one that does not burn. Light of any kind stops it where it stands, and
 * nothing else touches it; in the dark it walks at the keeper and does not stop.
 *
 * There is only ever one. It is not one of the drowned: no weapon looks for it.
 * It runs itself from the game state, and the game mode only makes it.
 */
UCLASS()
class AKeeperStalker : public ACharacter
{
	GENERATED_BODY()

public:
	AKeeperStalker();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** On the island: coming up out of the sea, walking or striking. */
	bool IsAbroad() const { return Where == EWhere::Rising || Where == EWhere::Walking || Where == EWhere::Striking; }
	/** Held fast by a light. */
	bool IsFrozen() const { return bFrozen; }
	/** How hard the keeper's heart should beat for it, 0 to 1, standing at From. */
	float GetDread(const FVector& From) const;
	/** Blows it has landed this run. */
	int32 GetBlows() const { return Blows; }
	/** Seconds until it comes again after a blow; negative when it is not waiting to. */
	float GetReturnIn() const { return ReturnIn; }

	/** Stands it here at once, mid-step, and counts it as tonight's visit. For tests and pictures. */
	void StandAt(const FVector& Ground, float Yaw);

private:
	enum class EWhere : uint8
	{
		/** Under the sea: hidden and silent. */
		Away,
		Rising,
		Walking,
		Striking,
		/** Its blow has landed and it is about to be gone. */
		Vanishing,
		/** Dawn: walking back into the sea. */
		Leaving,
		/** Given up on this way in: going under, to come up somewhere else. */
		Sinking
	};

	/** Waits under the sea for its hour. */
	void Await(float DeltaSeconds, AKeeperGameState& State, const AKeeperCharacter& Keeper);
	/** Picks a dark piece of shore, preferably behind the keeper, and starts to rise there. */
	void Emerge(const AKeeperCharacter& Keeper);
	/** Puts it on the island, solid and visible. */
	void ComeUp(const FVector& Ground, float Yaw);
	/** Gone: hidden, silent and out of the way. */
	void Withdraw();
	void Leave();
	void Depart(float DeltaSeconds);

	/** Whether any light is on it, and whether the keeper's torch is one of them. */
	bool IsCaught(bool& bByTorch) const;
	/** Goes under where it stands; it will come out of the sea again. */
	void Sink();
	void Submerge(float DeltaSeconds);
	/** A statue while a light is on it: no step, no swing, no sound. */
	void SetFrozen(bool bHeld);
	void Rise(float DeltaSeconds);
	void Stalk(float DeltaSeconds, AKeeperCharacter& Keeper);
	void Swing();
	void Strike(float DeltaSeconds, AKeeperCharacter& Keeper);
	/** Whether the keeper is near enough to be hit, with nothing solid between. */
	bool Reaches(const AKeeperCharacter& Keeper, float Range) const;
	/**
	 * Gets unstuck: tries the other way round, and out of sight simply slips past.
	 * Returns false when it has got nowhere for so long that it goes under instead.
	 */
	bool Unstick(float DeltaSeconds, const AKeeperCharacter& Keeper, float Speed);
	/** The nearest clear direction to Goal. */
	FVector Steer(const FVector& Goal, const AActor* Prey);
	void Animate(UAnimSequence* Clip, float Rate);
	/** The creak and drip of it moving, and its footfalls. */
	void Sound(float DeltaSeconds);
	void Quiet();

	UPROPERTY()
	TObjectPtr<UMaterialInterface> SkinMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Eyes;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Drag;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Footfall;

	UPROPERTY()
	TObjectPtr<UAnimSequence> IdleClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> WalkClip;

	UPROPERTY()
	TObjectPtr<UAnimSequence> AttackClip;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> Playing;

	EWhere Where = EWhere::Away;
	bool bFrozen = false;
	/** Time left held after the light has left it. */
	float Thaw = 0.f;
	/** The night it is keeping count of, and whether it has come ashore on it. */
	int32 Night = 0;
	bool bCame = false;
	float ReturnIn = -1.f;
	float Rising = 0.f;
	float StrikeIn = 0.f;
	float VanishIn = 0.f;
	float LeftFor = 0.f;
	/** Ground covered since the last footfall. */
	float Stride = 0.f;
	/** Which way round obstacles it goes first, where it was a moment ago and how often it has got nowhere. */
	float Side = 1.f;
	FVector Last = FVector::ZeroVector;
	float Checked = 0.f;
	int32 Stuck = 0;
	/** The patch of ground it is on, and how long it has not got off it. */
	FVector Patch = FVector::ZeroVector;
	float OnPatch = 0.f;
	/** How long a light other than the torch has held it, and how far into going under it is. */
	float Held = 0.f;
	float Sunk = 0.f;
	int32 Blows = 0;
};

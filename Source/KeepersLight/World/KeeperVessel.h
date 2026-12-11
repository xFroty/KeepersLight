#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rules/KeeperVessels.h"
#include "KeeperVessel.generated.h"

class UKeeperFlame;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Something calling for help off the island: a boat showing three lamps. In the
 * dark the real and the false look alike. Under the great lamp a real boat stays
 * and someone aboard waves a lantern; a false one's hull is gone, and its lamps
 * hang over empty water with the drowned standing motionless beneath them.
 */
UCLASS()
class AKeeperVessel : public AActor
{
	GENERATED_BODY()

public:
	AKeeperVessel();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Settles what it is. Call right after spawning it out on the water, at its bearing from the island. */
	void Call(bool bInReal, const FString& InName);
	/** The keeper has shown it the way in. Only a vessel that has been seen can be answered. */
	void Guide();

	bool IsReal() const { return bReal; }
	/** Still waiting for an answer. */
	bool IsWaiting() const { return !bAnswered; }
	bool IsIdentified() const { return bIdentified; }
	/** 0 to 1: how long the light has rested on it, and how near the beam is to destroying it. */
	float GetSeen() const { return Seen; }
	float GetScorched() const { return Scorched; }
	float GetTimeLeft() const { return Left; }
	/** Which way it lies from the island. */
	float GetBearing() const { return Bearing; }
	const FString& GetCallName() const { return CallName; }
	/** What the lamp is aimed at. */
	FVector GetMiddle() const;

	/** How big a mark it makes for the lamp. */
	static constexpr float Girth = 380.f;

private:
	void Identify();
	void Answer(EKeeperAnswer InGiven);
	/** While it waits: the light on it, the time running out and the horn. */
	void Wait(float DeltaSeconds);
	/** What it does once answered, until it is gone. */
	void Depart(float DeltaSeconds);
	/** Sway, lamps and the waving arm. */
	void Animate(float DeltaSeconds);
	void Hail(const TCHAR* Words, float Seconds = 7.f) const;
	void Harbour(const FString& Words, float Seconds = 7.f) const;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Body;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Hull;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Sailor;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Arm;

	/** Masthead, bow and stern, and last the lantern in the sailor's hand. */
	UPROPERTY(VisibleAnywhere)
	TArray<TObjectPtr<UPointLightComponent>> Lamps;

	/** Comes up while the great lamp rests on this patch of water. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Caught;

	/** The drowned that stand where a deck would be. */
	UPROPERTY(VisibleAnywhere)
	TArray<TObjectPtr<USkeletalMeshComponent>> Dead;

	UPROPERTY(VisibleAnywhere)
	TArray<TObjectPtr<UKeeperFlame>> Flames;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Hides;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> HideMaterial;

	UPROPERTY()
	TObjectPtr<UStaticMesh> Quad;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> GlowMaterial;

	UPROPERTY()
	TObjectPtr<class UAnimSequence> StandClip;

	TArray<TWeakObjectPtr<UStaticMeshComponent>> Glows;
	FKeeperAnswerResult Result;
	FString CallName;
	EKeeperAnswer Given = EKeeperAnswer::Ignored;
	float Bearing = 0.f;
	float Distance = 8000.f;
	float Seen = 0.f;
	float Scorched = 0.f;
	float Left = KeeperVesselRules::WaitSeconds;
	/** Seconds since it was answered. */
	float Since = 0.f;
	float HornIn = 9.f;
	float Sunk = 0.f;
	float Sway = 0.f;
	/** Seconds a false hull has been going. */
	float Fading = 0.f;
	bool bReal = true;
	bool bIdentified = false;
	bool bAnswered = false;
	/** The crate is over the side, or the party is ashore. */
	bool bDelivered = false;
};

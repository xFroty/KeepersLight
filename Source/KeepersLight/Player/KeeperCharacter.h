#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Rules/KeeperUpgrades.h"
#include "KeeperCharacter.generated.h"

class AKeeperLampWheel;
class UAudioComponent;
class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class UKeeperLightSource;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class USpotLightComponent;
class UStaticMeshComponent;
struct FInputActionValue;

UENUM(BlueprintType)
enum class EKeeperResource : uint8
{
	Wood,
	Fuel,
	Scrap
};

/** The keeper: first-person movement, a hand torch, an inventory, health and breath. */
UCLASS()
class AKeeperCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AKeeperCharacter();

	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
	/** The view shakes; where the keeper is aiming does not. */
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;

	int32 GetResource(EKeeperResource Type) const { return Resources[static_cast<int32>(Type)]; }
	void AddResource(EKeeperResource Type, int32 Amount);
	/** Takes the amount only when there is enough of it. */
	bool SpendResource(EKeeperResource Type, int32 Amount);

	float GetHealth() const { return Health; }
	float GetBattery() const { return Battery; }
	float GetStamina() const { return Stamina; }
	bool IsWinded() const { return bWinded; }
	/** 1 right after a blow, fading to 0. */
	float GetHurtFlash() const { return HurtFlash; }
	void Hurt(float Damage, const FVector& From);
	/** Where the last blow came from. */
	FVector GetHurtFrom() const { return HurtFrom; }
	/** Jolts the view; 1 is as hard as it gets. */
	void AddTrauma(float Amount);

	bool IsFlashlightOn() const;
	/** Standing in light that keeps them off: a lamp, a fire or a flare, not the torch in hand. */
	bool IsSheltered() const;
	void SetFlashlight(bool bOn);

	/** Fires the pistol, if it is loaded. */
	void FireFlare();
	int32 GetFlares() const { return Flares; }
	int32 GetFlareCapacity() const { return FlareCapacity; }
	void AddFlares(int32 Count);
	int32 GetFlaresFired() const { return FlaresFired; }

	/** Lays out a choice of upgrades; it waits until one is taken. */
	void OfferUpgrade();
	/** What is on offer now, empty when nothing is. */
	const TArray<EKeeperUpgrade>& GetOffer() const { return Offered; }
	/** Takes the offered upgrade at this place, counting from 0. */
	void ChooseUpgrade(int32 Index);
	bool Has(EKeeperUpgrade Upgrade) const { return (Upgrades & (1u << static_cast<int32>(Upgrade))) != 0; }

	/** The held beam: narrow, fierce and hungry. It burns what it is on. */
	void StartFocus();
	void StopFocus();
	bool IsFocusing() const { return bWantsFocus && IsFlashlightOn(); }
	/** 1 while the beam is burning something, fading to 0. */
	float GetBurnFeedback() const { return BurnFeedback; }
	/** 1 as something the keeper burned comes apart, fading to 0. */
	float GetKillFlash() const { return KillFlash; }
	void NoteKill() { KillFlash = 1.f; }

	/** The interactable the player is looking at, if any. */
	AActor* GetFocused() const { return Focused.Get(); }
	/** Uses what is in focus at once, however long it normally takes. */
	void UseFocused();
	/** How far along a held action is, 0 when nothing is being held. */
	float GetHoldProgress() const;

	/** A few hours with eyes shut: health, breath and the torch come back. */
	void Rest();

	/** The run and use keys going down and up. Public so a bot can press them too. */
	void StartSprint() { bWantsSprint = true; }
	void StopSprint() { bWantsSprint = false; }
	void PressUse();
	void ReleaseUse();

	/** Takes the wheel of the great lamp, or lets go with nullptr. The body stays where it stands. */
	void SetLamp(AKeeperLampWheel* Wheel);
	bool IsAtLamp() const { return Lamp.IsValid(); }
	/** The great lamp, in the keeper's hand, is burning something. */
	void NoteBurn() { BurnFeedback = 1.f; }

private:
	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void ToggleFlashlight();
	/** The G key at the great lamp: show a vessel the way in. */
	void Guide();
	/** The R key after a run ends. Not called Restart: APawn has a virtual by that name that sets up walking. */
	void PlayAgain();
	void Pause();

	void UpdateFocus();
	void UpdateHold(float DeltaSeconds);
	void UpdateBreath(float DeltaSeconds);
	void UpdateHealth(float DeltaSeconds);
	/** How near something unlit has crept, 0 to 1. */
	float Dread() const;
	void UpdateBattery(float DeltaSeconds);
	/** Shapes the beam and burns whatever it is held on. */
	void UpdateBeam(float DeltaSeconds);
	/** The kick and flash of the pistol. */
	void UpdatePistol(float DeltaSeconds);
	/** Footsteps, head bob, the sway of the torch hand and the wider view while running. */
	void UpdateBody(float DeltaSeconds);
	void ReturnFromSea();
	/** The fall of a keeper who has been taken. */
	void Collapse(float DeltaSeconds);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camera;

	/** Carries the torch and the hand that holds it. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Carry;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Torch;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Hand;

	/** The flare pistol, in the other hand. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Pistol;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Muzzle;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> Flashlight;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UKeeperLightSource> FlashlightZone;

	/** A little of the torch's own light falling back on the glove. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Spill;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Glass;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Heartbeat;

	UPROPERTY()
	TObjectPtr<UInputMappingContext> Mapping;

	UPROPERTY()
	TArray<TObjectPtr<UInputAction>> Actions;

	/** The great lamp while it is in hand, and whether the torch was on when it was taken. */
	TWeakObjectPtr<AKeeperLampWheel> Lamp;
	bool bTorchWasOn = false;
	TWeakObjectPtr<AActor> Focused;
	TWeakObjectPtr<AActor> Holding;
	float HeldFor = 0.f;
	/** A job broken off lately, how far it had got and when. */
	TWeakObjectPtr<AActor> BrokenOff;
	float BrokenOffHeld = 0.f;
	float BrokenOffAt = 0.f;
	FVector StartLocation = FVector::ZeroVector;
	int32 Resources[3] = { 0, 0, 0 };
	int32 Flares = 3;
	int32 FlareCapacity = 6;
	int32 FlaresFired = 0;
	/** One bit for each upgrade taken, how many choices are still owed and what is laid out. */
	uint32 Upgrades = 0;
	int32 Owed = 0;
	TArray<EKeeperUpgrade> Offered;
	FRandomStream Luck;
	/** Time until the pistol can fire again, and how far it is still kicked back. */
	float Reload = 0.f;
	float Kick = 0.f;
	float Health = 100.f;
	float Battery = 100.f;
	float Stamina = 100.f;
	float RestDelay = 0.f;
	float HurtFlash = 0.f;
	FVector HurtFrom = FVector::ZeroVector;
	float Trauma = 0.f;
	/** 0 for the plain torch, 1 for the full beam. */
	float Focus = 0.f;
	float BurnFeedback = 0.f;
	float KillFlash = 0.f;
	float Fallen = 0.f;
	float StepPhase = 0.f;
	float BobAmount = 0.f;
	FRotator LastView = FRotator::ZeroRotator;
	FRotator Sway = FRotator::ZeroRotator;
	bool bWantsSprint = false;
	bool bWantsFocus = false;
	/** The beam lit a torch that was off, so letting go puts it out again. */
	bool bLitForFocus = false;
	bool bWinded = false;
};

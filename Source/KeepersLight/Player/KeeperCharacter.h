#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "KeeperCharacter.generated.h"

class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class UKeeperLightSource;
class USpotLightComponent;
struct FInputActionValue;

UENUM(BlueprintType)
enum class EKeeperResource : uint8
{
	Wood,
	Fuel,
	Scrap
};

/** The keeper: first-person movement, a flashlight, an inventory and health. */
UCLASS()
class AKeeperCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AKeeperCharacter();

	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;
	virtual void SetupPlayerInputComponent(UInputComponent* Input) override;

	int32 GetResource(EKeeperResource Type) const { return Resources[static_cast<int32>(Type)]; }
	void AddResource(EKeeperResource Type, int32 Amount);
	/** Takes the amount only when there is enough of it. */
	bool SpendResource(EKeeperResource Type, int32 Amount);

	float GetHealth() const { return Health; }
	float GetBattery() const { return Battery; }
	void Hurt(float Damage);

	bool IsFlashlightOn() const;
	void SetFlashlight(bool bOn);

	/** The interactable the player is looking at, if any. */
	AActor* GetFocused() const { return Focused.Get(); }
	void UseFocused();

private:
	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void StartSprint();
	void StopSprint();
	void ToggleFlashlight();
	void Restart();
	void Quit();

	void UpdateFocus();
	void UpdateBattery(float DeltaSeconds);
	void ReturnFromSea();

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> Flashlight;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UKeeperLightSource> FlashlightZone;

	UPROPERTY()
	TObjectPtr<UInputMappingContext> Mapping;

	UPROPERTY()
	TArray<TObjectPtr<UInputAction>> Actions;

	TWeakObjectPtr<AActor> Focused;
	FVector StartLocation = FVector::ZeroVector;
	int32 Resources[3] = { 0, 0, 0 };
	float Health = 100.f;
	float Battery = 100.f;
};

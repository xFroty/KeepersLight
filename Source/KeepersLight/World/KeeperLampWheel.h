#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rules/KeeperVessels.h"
#include "World/KeeperInteractable.h"
#include "KeeperLampWheel.generated.h"

class AKeeperGenerator;
class AKeeperLighthouse;
class UBoxComponent;
class UKeeperLightSource;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
struct FMinimalViewInfo;

/**
 * The wheel of the great lamp, at the tower door. Taking it, the keeper looks out
 * from the gallery and aims the lamp by hand while the body stays below. Drawn
 * into a beam the lamp burns what it falls on, and runs hot.
 */
UCLASS()
class AKeeperLampWheel : public AActor, public IKeeperInteractable
{
	GENERATED_BODY()

public:
	AKeeperLampWheel();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	virtual FString GetPrompt(const AKeeperCharacter& Player) const override;
	virtual void Interact(AKeeperCharacter& Player) override;

	/** Lets go of the lamp, if it is held. */
	void Leave();
	bool IsHeld() const { return Keeper.IsValid(); }
	/** The mouse, while the keeper has the lamp: X turns right, Y tips up. */
	void Turn(const FVector2D& Axis);
	void SetBurning(bool bBurn) { bWantsBurn = bBurn; }
	/** Shows the way in to a vessel that has been seen and is in the light. */
	void Guide();
	/** The view from the gallery. */
	void GetView(FMinimalViewInfo& View) const;
	/** Where the keeper at the wheel is looking. */
	FRotator GetAim() const { return Aim; }

	/** Whether the held lamp is on something this big at this spot. */
	bool Shines(const FVector& At, float Radius) const;
	/** Drawn into a beam, and burning. */
	bool IsBurningBeam() const;
	const FKeeperLampHeat& GetHeat() const { return Heat; }

	/** Turns the lamp to look at a spot. Tests aim this way. */
	void AimAt(const FVector& Target);

private:
	bool IsPowered() const;
	/** In hand, powered and not burnt out. */
	bool IsLampOn() const;
	FVector Eye() const;
	/** Where the keeper's line of sight meets rock or water. */
	void FindSpot();
	/** Burns whatever of the drowned the beam is on. */
	void Scorch(float DeltaSeconds);
	/** The pool of light where the lamp comes to rest. */
	void ShowPool();

	/** What the keeper aims at: the tower door. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Target;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> PoolLight;

	/** The pool also keeps them off, as any light does. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UKeeperLightSource> PoolZone;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> PoolGlow;

	UPROPERTY()
	TObjectPtr<UStaticMesh> Quad;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> GlowMaterial;

	TWeakObjectPtr<AKeeperCharacter> Keeper;
	TWeakObjectPtr<AKeeperGenerator> Generator;
	TWeakObjectPtr<AKeeperLighthouse> Lighthouse;
	FKeeperLampHeat Heat;
	/** Where the keeper at the wheel looks. */
	FRotator Aim = FRotator::ZeroRotator;
	FVector Spot = FVector::ZeroVector;
	FVector SpotNormal = FVector::UpVector;
	/** 0 for the wide lamp, 1 for the burning beam. */
	float Narrow = 0.f;
	bool bWantsBurn = false;
};

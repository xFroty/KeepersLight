#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KeeperLighthouse.generated.h"

class AKeeperGenerator;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class USpotLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** The tower. Its two beams sweep the sea while the generator runs, and its light passes over the island. */
UCLASS()
class AKeeperLighthouse : public AActor
{
	GENERATED_BODY()

public:
	AKeeperLighthouse();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Where the great lamp burns. */
	FVector GetLamp() const;
	/** A hand on the wheel: the lamp stops turning and lies on a spot, 0 wide to 1 drawn into a beam. */
	void Hold(const FVector& Target, float Narrow);
	/** Left to turn by itself again. */
	void LetGo();
	/** Run too hot, the lamp is out until it cools. The rest of the tower stays lit. */
	void SetBurntOut(bool bOut) { bBurntOut = bOut; }

private:
	void SetPowered(bool bPowered);
	/** Aims the lit air along the lamps and flares the lens when one of them looks at the camera. */
	void Shine();
	/** Lays the front lamp and its lit air at this dip, with this cone. */
	void Shape(float Pitch, float Candelas, float Inner, float Outer, float Radius, float Widening);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Tower;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Lens;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Lantern;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> Beam;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> BackBeam;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Glow;

	/** A narrower lamp tipped down at the island: its pool of light and long shadows wheel round. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> Sweep;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Porch;

	/** The two cones of lit air; see M_Beam. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Shaft;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> BackShaft;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> BeamMaterial;

	UPROPERTY()
	TObjectPtr<UStaticMesh> Quad;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> GlowMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Halo;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ShaftLooks;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LensMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> WindowMaterial;

	TWeakObjectPtr<AKeeperGenerator> Generator;
	/** How bright the lit air is while the lamp is held. */
	float HeldGlare = 0.f;
	bool bHeld = false;
	bool bBurntOut = false;
};

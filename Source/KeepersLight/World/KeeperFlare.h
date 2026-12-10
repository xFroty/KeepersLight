#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KeeperFlare.generated.h"

class AKeeperCreature;
class UAudioComponent;
class UKeeperLightSource;
class UPointLightComponent;
class UProjectileMovementComponent;
class USphereComponent;
class UStaticMeshComponent;

/**
 * A flare out of the keeper's pistol. What it strikes burns; where it comes to
 * rest it holds a circle of red light until it gutters out.
 */
UCLASS()
class AKeeperFlare : public AActor
{
	GENERATED_BODY()

public:
	AKeeperFlare();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Sends it off along Direction. */
	void Launch(const FVector& Direction);

	static constexpr float Speed = 4200.f;
	static constexpr float GravityScale = 0.7f;

private:
	/** What the flight from From to To has gone through. */
	void Strike(const FVector& From, const FVector& To);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> Body;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UProjectileMovementComponent> Flight;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Flames;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> Glare;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UKeeperLightSource> Zone;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Hiss;

	TSet<TWeakObjectPtr<AKeeperCreature>> Struck;
	FVector Last = FVector::ZeroVector;
	float Age = 0.f;
};

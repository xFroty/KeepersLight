#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KeeperShip.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

/** The Marigold. She comes past on the last night and needs the lamp to clear the rocks. */
UCLASS()
class AKeeperShip : public AActor
{
	GENERATED_BODY()

public:
	AKeeperShip();

	virtual void Tick(float DeltaSeconds) override;

	/** Steams on from where she stands. */
	void Sail(const FVector& InVelocity);
	/** Strikes, heels over and goes down. */
	void Founder();

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Hull;

	UPROPERTY(VisibleAnywhere)
	TArray<TObjectPtr<UPointLightComponent>> Lamps;

	FVector Velocity = FVector::ZeroVector;
	FVector Course = FVector::ZeroVector;
	float HornIn = 6.f;
	/** Seconds since she struck; zero while she is afloat. */
	float Sinking = 0.f;
	bool bFoundering = false;
};

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KeeperSky.generated.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UPostProcessComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;

/** Sun, moon, sky and fog, driven by the clock of the run. */
UCLASS()
class AKeeperSky : public AActor
{
	GENERATED_BODY()

public:
	AKeeperSky();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	/** DayAmount is 0 at night and 1 in full daylight. */
	void Apply(float DayAmount, float SunProgress);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDirectionalLightComponent> Sun;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDirectionalLightComponent> Moon;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USkyAtmosphereComponent> Atmosphere;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USkyLightComponent> SkyLight;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UExponentialHeightFogComponent> Fog;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPostProcessComponent> Exposure;

	UPROPERTY(EditAnywhere, Category = "Sky")
	float ExposureValue = 1.2f;

	UPROPERTY(EditAnywhere, Category = "Sky")
	float SunLux = 6.f;

	UPROPERTY(EditAnywhere, Category = "Sky")
	float MoonLux = 0.12f;
};

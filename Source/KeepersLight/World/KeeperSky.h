#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KeeperSky.generated.h"

class UAudioComponent;
class USoundBase;
class UDirectionalLightComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UExponentialHeightFogComponent;
class UMaterialParameterCollection;
class UPostProcessComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UStaticMeshComponent;
class UVolumetricCloudComponent;
struct FKeeperClock;

/**
 * Sun, moon, sky and weather, driven by the clock of the run. Every night brings
 * rain and lightning, and each one is worse than the last.
 */
UCLASS()
class AKeeperSky : public AActor
{
	GENERATED_BODY()

public:
	AKeeperSky();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Applies the brightness the player chose; also used while the game is paused. */
	void RefreshBrightness();

private:
	/** DayAmount is 0 at night and 1 in full daylight; Flash is lightning, 0 to 1. */
	void Apply(float DayAmount, float SunProgress, float Flash);
	void UpdateWeather(const FKeeperClock& Clock, float DayAmount, float DeltaSeconds);
	float UpdateLightning(const FKeeperClock& Clock, float DayAmount, float DeltaSeconds);
	/** Wind, surf, rain and the night itself. */
	void UpdateSound(const FKeeperClock& Clock, float DayAmount, float DeltaSeconds);

	/** Every sound the game has, held so none is loaded in the middle of a night. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<USoundBase>> Sounds;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDirectionalLightComponent> Sun;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDirectionalLightComponent> Moon;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USkyAtmosphereComponent> Atmosphere;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UVolumetricCloudComponent> Clouds;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USkyLightComponent> SkyLight;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UExponentialHeightFogComponent> Fog;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPostProcessComponent> Look;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Rain;

	/** The sky behind the clouds: atmosphere by day, stars and moon by night. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Dome;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> DomeMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DomeLook;

	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> Weather;

	UPROPERTY(EditAnywhere, Category = "Sky")
	float ExposureValue = 0.8f;

	/** Extra stops in full daylight, so the day reads as day and the night feels darker for it. */
	UPROPERTY(EditAnywhere, Category = "Look")
	float DayLift = 0.9f;

	/** How much of DayLift is in force. */
	float Lifted = 0.f;

	UPROPERTY(EditAnywhere, Category = "Sky")
	float SunLux = 8.5f;

	UPROPERTY(EditAnywhere, Category = "Sky")
	float MoonLux = 2.1f;

	UPROPERTY(EditAnywhere, Category = "Sky")
	float LightningLux = 5.f;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> WindSound;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> SeaSound;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> RainSound;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> NightSound;

	/** Time until the thunder of the last strike arrives; negative when none is due. */
	float ThunderIn = -1.f;
	int32 ThunderKind = 1;

	/** Seconds since the run was won, for the sunrise over the ending. */
	float SinceWon = 0.f;

	/** How hard it is blowing, 0 to 1; the clouds hide the stars as it rises. */
	float Gale = 0.f;

	/** How wet the island is; it soaks up quickly and dries slowly. */
	float Wetness = 0.f;
	float NextStrike = 6.f;
	/** Seconds since the last strike began. */
	float StrikeAge = 100.f;
};

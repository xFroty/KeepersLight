#include "World/KeeperSky.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Game/KeeperGameState.h"

namespace
{
	/** Share of a phase spent fading from or into the other one. */
	constexpr float Twilight = 0.12f;
}

AKeeperSky::AKeeperSky()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(RootComponent);
	Sun->Mobility = EComponentMobility::Movable;
	Sun->bAtmosphereSunLight = true;
	Sun->LightColor = FColor(235, 238, 245);

	Moon = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Moon"));
	Moon->SetupAttachment(RootComponent);
	Moon->Mobility = EComponentMobility::Movable;
	Moon->bAtmosphereSunLight = false;
	Moon->LightColor = FColor(120, 150, 220);
	Moon->SetRelativeRotation(FRotator(-35.f, 140.f, 0.f));

	Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
	Atmosphere->SetupAttachment(RootComponent);

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(RootComponent);
	SkyLight->Mobility = EComponentMobility::Movable;
	SkyLight->bRealTimeCapture = true;

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(RootComponent);
	Fog->FogDensity = 0.03f;
	Fog->FogHeightFalloff = 0.12f;
	Fog->bEnableVolumetricFog = true;
	Fog->VolumetricFogDistance = 12000.f;

	Exposure = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Exposure"));
	Exposure->SetupAttachment(RootComponent);
	Exposure->bUnbound = true;
}

void AKeeperSky::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// A fixed exposure keeps the night dark instead of letting the eye adapt to it.
	FPostProcessSettings& Settings = Exposure->Settings;
	Settings.bOverride_AutoExposureMinBrightness = true;
	Settings.bOverride_AutoExposureMaxBrightness = true;
	Settings.AutoExposureMinBrightness = ExposureValue;
	Settings.AutoExposureMaxBrightness = ExposureValue;
	Settings.bOverride_MotionBlurAmount = true;
	Settings.MotionBlurAmount = 0.1f;

	Apply(1.f, 0.5f);
}

void AKeeperSky::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (!State)
	{
		return;
	}

	const FKeeperClock& Clock = State->GetClock();
	const float Alpha = Clock.PhaseAlpha();
	float DayAmount = 0.f;
	if (Clock.bSurvived)
	{
		DayAmount = 1.f;
	}
	else if (Clock.Phase == EKeeperPhase::Day)
	{
		// The very first morning starts bright.
		const float Dawn = Clock.DayNumber == 1 ? 1.f : FMath::Clamp(Alpha / Twilight, 0.f, 1.f);
		const float Dusk = FMath::Clamp((1.f - Alpha) / Twilight, 0.f, 1.f);
		DayAmount = FMath::Min(Dawn, Dusk);
	}

	Apply(DayAmount, Clock.Phase == EKeeperPhase::Day ? Alpha : 1.f);
}

void AKeeperSky::Apply(float DayAmount, float SunProgress)
{
	// The sun crosses from east to west and sinks below the sea at dusk.
	const float Height = FMath::Lerp(-8.f, 32.f, DayAmount);
	Sun->SetRelativeRotation(FRotator(-Height, FMath::Lerp(-70.f, 70.f, SunProgress), 0.f));
	Sun->SetIntensity(SunLux * DayAmount);
	Moon->SetIntensity(MoonLux * (1.f - DayAmount));

	Fog->SetFogInscatteringColor(FMath::Lerp(
		FLinearColor(0.004f, 0.007f, 0.015f), FLinearColor(0.16f, 0.19f, 0.23f), DayAmount));
}

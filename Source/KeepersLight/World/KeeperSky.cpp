#include "World/KeeperSky.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/StaticMesh.h"
#include "Game/KeeperGameState.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/KeeperSettings.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "UObject/ConstructorHelpers.h"
#include "World/KeeperArt.h"
#include "World/KeeperAudio.h"

namespace
{
	/** Share of a phase spent fading from or into the other one. */
	constexpr float Twilight = 0.12f;
	constexpr float SoakSeconds = 15.f;
	constexpr float DrySeconds = 120.f;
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
	Moon->bAtmosphereSunLight = true;
	Moon->AtmosphereSunLightIndex = 1;
	Moon->ForwardShadingPriority = -1;
	Moon->LightColor = FColor(120, 150, 220);
	Moon->SetRelativeRotation(FRotator(-35.f, 140.f, 0.f));

	Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere"));
	Atmosphere->SetupAttachment(RootComponent);

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> CloudMaterial(
		TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"));
	Clouds = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Clouds"));
	Clouds->SetupAttachment(RootComponent);
	Clouds->Material = CloudMaterial.Object;
	Clouds->LayerBottomAltitude = 2.5f;
	Clouds->LayerHeight = 7.f;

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

	Look = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Look"));
	Look->SetupAttachment(RootComponent);
	Look->bUnbound = true;

	Rain = KeeperArt::AddEffect(this, TEXT("Rain"), KeeperArt::Mesh(TEXT("SM_Rain")));
	Rain->SetMobility(EComponentMobility::Movable);
	Rain->SetUsingAbsoluteLocation(true);
	Rain->SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Ball(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Heavens(TEXT("/Game/KeepersLight/Art/Effects/M_Sky.M_Sky"));
	DomeMaterial = Heavens.Object;
	Dome = KeeperArt::AddEffect(this, TEXT("Dome"), Ball.Object);
	Dome->SetMaterial(0, DomeMaterial);
	// Twenty kilometres round: beyond the clouds' floor and far beyond the sea.
	Dome->SetRelativeScale3D(FVector(40000.f));
	Dome->bAffectDistanceFieldLighting = false;
	Dome->bVisibleInRayTracing = false;
	Dome->bReceivesDecals = false;

	static ConstructorHelpers::FObjectFinder<UMaterialParameterCollection> WeatherValues(
		TEXT("/Game/KeepersLight/Art/Materials/MPC_Weather.MPC_Weather"));
	Weather = WeatherValues.Object;
}

void AKeeperSky::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// A fixed exposure keeps the night dark instead of letting the eye adapt to it.
	FPostProcessSettings& Settings = Look->Settings;
	Settings.bOverride_AutoExposureMinBrightness = true;
	Settings.bOverride_AutoExposureMaxBrightness = true;
	Settings.AutoExposureMinBrightness = ExposureValue;
	Settings.AutoExposureMaxBrightness = ExposureValue;
	Settings.bOverride_MotionBlurAmount = true;
	Settings.MotionBlurAmount = 0.1f;
	Settings.bOverride_VignetteIntensity = true;
	Settings.VignetteIntensity = 0.48f;
	Settings.bOverride_BloomIntensity = true;
	Settings.BloomIntensity = 1.05f;
	// Lifts the shadows and holds back the flames, each in its own part of the picture.
	Settings.bOverride_LocalExposureShadowContrastScale = true;
	Settings.bOverride_LocalExposureHighlightContrastScale = true;
	Settings.bOverride_LocalExposureDetailStrength = true;
	Settings.LocalExposureDetailStrength = 1.15f;
	Settings.bOverride_SceneFringeIntensity = true;
	Settings.SceneFringeIntensity = 0.3f;
	Settings.bOverride_ColorGainShadows = true;
	Settings.bOverride_ColorGainHighlights = true;
	Settings.bOverride_FilmGrainIntensity = true;
	Settings.FilmGrainIntensity = 0.18f;
	Settings.bOverride_ColorContrast = true;
	Settings.ColorContrast = FVector4(1.06f, 1.06f, 1.06f, 1.f);
	Settings.bOverride_ColorSaturation = true;

	Apply(1.f, 0.5f, 0.f);
}

void AKeeperSky::BeginPlay()
{
	Super::BeginPlay();
	DomeLook = Dome->CreateDynamicMaterialInstance(0, DomeMaterial);
	Sounds.Append(KeeperAudio::LoadAll());
	WindSound = KeeperAudio::Loop(RootComponent, TEXT("amb_wind"));
	SeaSound = KeeperAudio::Loop(RootComponent, TEXT("amb_sea"));
	RefreshBrightness();
	RainSound = KeeperAudio::Loop(RootComponent, TEXT("amb_rain"));
	NightSound = KeeperAudio::Loop(RootComponent, TEXT("amb_night"));
}

void AKeeperSky::RefreshBrightness()
{
	Look->Settings.bOverride_AutoExposureBias = true;
	Look->Settings.AutoExposureBias = FKeeperSettings::Get().Brightness + DayLift * Lifted;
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
	if (!State->HasStarted())
	{
		// Behind the title: a low evening sun.
		UpdateWeather(Clock, 1.f, DeltaSeconds);
		UpdateSound(Clock, 0.65f, DeltaSeconds);
		Apply(0.37f, 0.93f, 0.f);
		return;
	}
	if (Clock.bSurvived)
	{
		// The sun comes up out of the sea while the ending plays.
		SinceWon += DeltaSeconds;
		DayAmount = FMath::Clamp(SinceWon / 10.f, 0.f, 1.f) * 0.48f;
		UpdateWeather(Clock, 1.f, DeltaSeconds);
		UpdateSound(Clock, DayAmount, DeltaSeconds);
		Apply(DayAmount, 0.05f, 0.f);
		return;
	}
	else if (Clock.Phase == EKeeperPhase::Day)
	{
		// The very first morning starts bright.
		const float Dawn = Clock.DayNumber == 1 ? 1.f : FMath::Clamp(Alpha / Twilight, 0.f, 1.f);
		const float Dusk = FMath::Clamp((1.f - Alpha) / Twilight, 0.f, 1.f);
		DayAmount = FMath::Min(Dawn, Dusk);
	}

	const float Flash = UpdateLightning(Clock, DayAmount, DeltaSeconds);
	UpdateWeather(Clock, DayAmount, DeltaSeconds);
	UpdateSound(Clock, DayAmount, DeltaSeconds);
	Apply(DayAmount, Clock.Phase == EKeeperPhase::Day ? Alpha : 1.f, Flash);
}

void AKeeperSky::UpdateSound(const FKeeperClock& Clock, float DayAmount, float DeltaSeconds)
{
	const float Night = 1.f - DayAmount;
	const float Worse = FMath::Clamp(Clock.DayNumber - 1, 0, 2) * 0.5f;

	// The surf is louder the nearer the keeper stands to the shore.
	float Shore = 0.5f;
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		Shore = FMath::GetMappedRangeValueClamped(FVector2D(800.f, 3200.f), FVector2D(0.35f, 0.85f),
			Camera->GetCameraLocation().Size2D());
	}
	KeeperAudio::Drive(WindSound, 0.25f + Night * (0.35f + 0.4f * Worse), DeltaSeconds, 0.7f);
	KeeperAudio::Drive(SeaSound, Shore, DeltaSeconds, 1.5f);
	KeeperAudio::Drive(RainSound, Night * (0.45f + 0.45f * Worse), DeltaSeconds, 0.7f);
	KeeperAudio::Drive(NightSound, Night * 0.55f, DeltaSeconds, 0.5f);

	if (ThunderIn >= 0.f && (ThunderIn -= DeltaSeconds) < 0.f)
	{
		const FString Name = FString::Printf(TEXT("thunder_%d"), ThunderKind);
		KeeperAudio::Play(this, *Name, 0.9f, FMath::FRandRange(0.92f, 1.05f));
	}
}

void AKeeperSky::UpdateWeather(const FKeeperClock& Clock, float DayAmount, float DeltaSeconds)
{
	const float Night = 1.f - DayAmount;
	const int32 Worse = FMath::Clamp(Clock.DayNumber - 1, 0, 2);
	const float RainAmount = Night * (0.55f + 0.22f * Worse);
	const float Storm = Night * 0.5f * Worse;
	Gale = Storm;

	Wetness = FMath::Clamp(Wetness + DeltaSeconds * (RainAmount > 0.15f ? 1.f / SoakSeconds : -1.f / DrySeconds), 0.f, 1.f);

	UKismetMaterialLibrary::SetScalarParameterValue(this, Weather, TEXT("Rain"), RainAmount);
	UKismetMaterialLibrary::SetScalarParameterValue(this, Weather, TEXT("Storm"), Storm);
	UKismetMaterialLibrary::SetScalarParameterValue(this, Weather, TEXT("Wetness"), Wetness);

	// The rain is a box of streaks that travels with the keeper's eyes.
	Rain->SetVisibility(RainAmount > 0.02f);
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		Rain->SetWorldLocation(Camera->GetCameraLocation() + FVector(0.f, 0.f, 200.f));
	}
}

float AKeeperSky::UpdateLightning(const FKeeperClock& Clock, float DayAmount, float DeltaSeconds)
{
	StrikeAge += DeltaSeconds;
	if (DayAmount < 0.3f)
	{
		NextStrike -= DeltaSeconds;
		if (NextStrike <= 0.f)
		{
			const float Often = FMath::Clamp(Clock.DayNumber - 1, 0, 2) * 6.f;
			NextStrike = FMath::FRandRange(20.f - Often, 36.f - Often * 1.5f);
			StrikeAge = 0.f;
			// Far strikes are heard later and duller.
			ThunderKind = FMath::RandRange(1, 3);
			ThunderIn = 0.2f + 0.9f * (ThunderKind - 1) + FMath::FRandRange(0.f, 0.5f);
		}
	}

	// Two quick pulses, then a short afterglow.
	if (StrikeAge < 0.08f) { return 1.f; }
	if (StrikeAge < 0.14f) { return 0.1f; }
	if (StrikeAge < 0.22f) { return 0.75f; }
	return StrikeAge < 1.f ? 0.4f * FMath::Exp(-(StrikeAge - 0.22f) * 9.f) : 0.f;
}

void AKeeperSky::Apply(float DayAmount, float SunProgress, float Flash)
{
	// The sun crosses from east to west and sinks below the sea at dusk.
	const float Height = FMath::Lerp(-8.f, 27.f, DayAmount);
	Sun->SetRelativeRotation(FRotator(-Height, FMath::Lerp(-70.f, 70.f, SunProgress), 0.f));
	Sun->SetIntensity(SunLux * DayAmount);

	// Lightning borrows the moon: a hard white light for a fraction of a second.
	Moon->SetIntensity(MoonLux * (1.f - DayAmount) + LightningLux * Flash);
	Moon->SetLightColor(FMath::Lerp(FLinearColor(0.27f, 0.42f, 0.78f), FLinearColor(0.75f, 0.82f, 1.f), Flash));

	// By night the sky gives next to no fill of its own, so it is turned up to model the dark.
	SkyLight->SetIntensity(FMath::Lerp(2.6f, 1.f, DayAmount));
	if (DomeLook)
	{
		DomeLook->SetScalarParameterValue(TEXT("Night"), 1.f - DayAmount);
		DomeLook->SetScalarParameterValue(TEXT("Storm"), Gale);
		const FVector Up = -Moon->GetForwardVector();
		DomeLook->SetVectorParameterValue(TEXT("MoonDirection"), FLinearColor(Up.X, Up.Y, Up.Z));
	}

	const FLinearColor Mist = FMath::Lerp(
		FLinearColor(0.006f, 0.012f, 0.026f), FLinearColor(0.19f, 0.21f, 0.24f), DayAmount);
	Fog->SetFogInscatteringColor(Mist + FLinearColor(0.12f, 0.14f, 0.2f) * Flash);

	const float Saturation = FMath::Lerp(0.88f, 1.06f, DayAmount);
	Look->Settings.ColorSaturation = FVector4(Saturation, Saturation, Saturation, 1.f);

	// Cold shadows against warm light at night; a little gold over everything by day.
	const FVector4 Cold(0.86, 0.97, 1.18, 1.0);
	const FVector4 Even(1.0, 1.0, 1.0, 1.0);
	Look->Settings.ColorGainShadows = FMath::Lerp(Cold, Even, static_cast<double>(DayAmount));
	Look->Settings.ColorGainHighlights = FMath::Lerp(FVector4(1.08, 1.0, 0.9, 1.0), FVector4(1.07, 1.01, 0.93, 1.0),
		static_cast<double>(DayAmount));
	Look->Settings.LocalExposureShadowContrastScale = FMath::Lerp(0.72f, 0.85f, DayAmount);
	Look->Settings.LocalExposureHighlightContrastScale = 0.82f;

	// Dusk, dawn and the title screen keep the darker exposure.
	Lifted = FMath::GetMappedRangeValueClamped(FVector2D(0.4f, 1.f), FVector2D(0.f, 1.f), DayAmount);
	RefreshBrightness();
}

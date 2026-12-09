#include "World/KeeperLighthouse.h"

#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Game/KeeperGameState.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "World/KeeperArt.h"
#include "World/KeeperGenerator.h"

namespace
{
	/** Middle of the lens in the tower model. */
	constexpr float LanternHeight = 1820.f;
	constexpr float BeamDegreesPerSecond = 28.f;
}

AKeeperLighthouse::AKeeperLighthouse()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Tower = KeeperArt::Add(this, TEXT("Tower"), KeeperArt::Mesh(TEXT("SM_Lighthouse")));
	Lens = KeeperArt::AddEffect(this, TEXT("Lens"), KeeperArt::Mesh(TEXT("SM_Lens")));

	Lantern = CreateDefaultSubobject<USceneComponent>(TEXT("Lantern"));
	Lantern->SetupAttachment(RootComponent);
	Lantern->SetRelativeLocation(FVector(0.f, 0.f, LanternHeight));

	const auto MakeBeam = [this](const TCHAR* Name, float Yaw)
	{
		USpotLightComponent* Light = CreateDefaultSubobject<USpotLightComponent>(Name);
		Light->SetupAttachment(Lantern);
		Light->SetRelativeRotation(FRotator(-9.f, Yaw, 0.f));
		Light->IntensityUnits = ELightUnits::Candelas;
		Light->Intensity = 60000.f;
		Light->AttenuationRadius = 30000.f;
		Light->InnerConeAngle = 3.f;
		Light->OuterConeAngle = 7.f;
		Light->LightColor = FColor(255, 240, 205);
		Light->VolumetricScatteringIntensity = 4.f;
		// The iron bars around the lens would chop the beam up.
		Light->CastShadows = false;
		return Light;
	};
	Beam = MakeBeam(TEXT("Beam"), 0.f);
	BackBeam = MakeBeam(TEXT("BackBeam"), 180.f);

	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Lantern);
	Glow->IntensityUnits = ELightUnits::Candelas;
	Glow->Intensity = 60.f;
	Glow->AttenuationRadius = 900.f;
	Glow->LightColor = FColor(255, 232, 190);
}

void AKeeperLighthouse::BeginPlay()
{
	Super::BeginPlay();

	LensMaterial = Lens->CreateAndSetMaterialInstanceDynamic(0);
	const int32 Windows = Tower->GetMaterialIndex(TEXT("Glass"));
	if (Windows != INDEX_NONE)
	{
		WindowMaterial = Tower->CreateAndSetMaterialInstanceDynamic(Windows);
	}

	for (TActorIterator<AKeeperGenerator> It(GetWorld()); It; ++It)
	{
		Generator = *It;
		break;
	}
	SetPowered(false);
}

void AKeeperLighthouse::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// On the title screen the lamp is already turning.
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	const bool bTitle = State && !State->HasStarted();
	const bool bPowered = bTitle || (Generator.IsValid() && Generator->IsPowering());
	SetPowered(bPowered);
	if (bPowered)
	{
		Lantern->AddRelativeRotation(FRotator(0.f, BeamDegreesPerSecond * DeltaSeconds, 0.f));
	}
}

void AKeeperLighthouse::SetPowered(bool bPowered)
{
	Beam->SetVisibility(bPowered);
	BackBeam->SetVisibility(bPowered);
	Glow->SetVisibility(bPowered);
	if (LensMaterial)
	{
		LensMaterial->SetScalarParameterValue(TEXT("Glow"), bPowered ? 30.f : 0.f);
	}
	if (WindowMaterial)
	{
		WindowMaterial->SetScalarParameterValue(TEXT("Glow"), bPowered ? 2.5f : 0.f);
	}
}

#include "World/KeeperLighthouse.h"

#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Game/KeeperGameState.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "World/KeeperArt.h"
#include "World/KeeperFx.h"
#include "World/KeeperGenerator.h"

namespace
{
	/** Middle of the lens in the tower model. */
	constexpr float LanternHeight = 1820.f;
	constexpr float BeamDegreesPerSecond = 28.f;
	/** The beams dip a little, to touch the sea far out. */
	constexpr float BeamPitch = -4.5f;
	/** The cone of lit air: radius at the lamp, how fast it widens and how far it is drawn. */
	constexpr float ShaftRadius = 65.f;
	constexpr float ShaftSpread = 0.058f;
	constexpr float ShaftLength = 22000.f;
}

AKeeperLighthouse::AKeeperLighthouse()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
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
		Light->SetRelativeRotation(FRotator(BeamPitch, Yaw, 0.f));
		Light->IntensityUnits = ELightUnits::Candelas;
		Light->Intensity = 60000.f;
		Light->AttenuationRadius = 30000.f;
		Light->InnerConeAngle = 3.f;
		Light->OuterConeAngle = 7.f;
		Light->LightColor = FColor(255, 240, 205);
		// The shafts draw the lit air; the fog only adds a breath of it.
		Light->VolumetricScatteringIntensity = 0.35f;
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

	Sweep = CreateDefaultSubobject<USpotLightComponent>(TEXT("Sweep"));
	Sweep->SetupAttachment(Lantern);
	// Out past the gallery rail, so the tower does not shade its own lamp.
	Sweep->SetRelativeLocation(FVector(300.f, 0.f, 0.f));
	Sweep->SetRelativeRotation(FRotator(-27.f, 0.f, 0.f));
	Sweep->IntensityUnits = ELightUnits::Candelas;
	Sweep->Intensity = 5200.f;
	Sweep->AttenuationRadius = 8000.f;
	Sweep->InnerConeAngle = 6.f;
	Sweep->OuterConeAngle = 15.f;
	Sweep->LightColor = FColor(226, 236, 255);
	Sweep->VolumetricScatteringIntensity = 0.4f;

	Porch = CreateDefaultSubobject<UPointLightComponent>(TEXT("Porch"));
	Porch->SetupAttachment(RootComponent);
	Porch->SetRelativeLocation(FVector(-350.f, 0.f, 395.f));
	Porch->IntensityUnits = ELightUnits::Candelas;
	Porch->Intensity = 22.f;
	Porch->AttenuationRadius = 750.f;
	Porch->SourceRadius = 8.f;
	Porch->LightColor = FColor(255, 178, 96);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Air(TEXT("/Game/KeepersLight/Art/Effects/M_Beam.M_Beam"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Flare(TEXT("/Game/KeepersLight/Art/Effects/M_Glow.M_Glow"));
	BeamMaterial = Air.Object;
	GlowMaterial = Flare.Object;
	Quad = Plane.Object;

	const auto MakeShaft = [this](const TCHAR* Name, float Yaw)
	{
		// A plain box round the cone; the material finds the cone inside it.
		const FRotator Aim(BeamPitch, Yaw, 0.f);
		UStaticMeshComponent* Box = KeeperArt::AddEffect(this, Name, Cube.Object,
			Aim.Vector() * ShaftLength * 0.5f, Lantern);
		Box->SetRelativeRotation(Aim);
		const float Wide = 2.f * (ShaftRadius + ShaftSpread * ShaftLength);
		Box->SetRelativeScale3D(FVector(ShaftLength, Wide, Wide) / 100.f);
		Box->bAffectDistanceFieldLighting = false;
		Box->bVisibleInRayTracing = false;
		return Box;
	};
	Shaft = MakeShaft(TEXT("Shaft"), 0.f);
	BackShaft = MakeShaft(TEXT("BackShaft"), 180.f);
}

void AKeeperLighthouse::BeginPlay()
{
	Super::BeginPlay();

	for (UStaticMeshComponent* Box : { Shaft.Get(), BackShaft.Get() })
	{
		UMaterialInstanceDynamic* Look = Box->CreateDynamicMaterialInstance(0, BeamMaterial);
		if (Look)
		{
			Look->SetScalarParameterValue(TEXT("Radius"), ShaftRadius);
			Look->SetScalarParameterValue(TEXT("Spread"), ShaftSpread);
			Look->SetScalarParameterValue(TEXT("Length"), ShaftLength);
		}
		ShaftLooks.Add(Look);
	}
	Halo = KeeperFx::Sprite(this, Lantern, Quad, GlowMaterial);
	KeeperFx::Colour(*Halo, FLinearColor(1.f, 0.86f, 0.6f));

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
		Shine();
	}
}

void AKeeperLighthouse::Shine()
{
	const FVector Lamp = Lantern->GetComponentLocation();
	const auto Aim = [&Lamp](UStaticMeshComponent& Box, const USpotLightComponent& Light)
	{
		const FVector Way = Light.GetForwardVector();
		Box.SetCustomPrimitiveDataVector4(4, FVector4(Lamp.X, Lamp.Y, Lamp.Z, 1.f));
		Box.SetCustomPrimitiveDataVector4(8, FVector4(Way.X, Way.Y, Way.Z, 0.f));
		Box.SetCustomPrimitiveDataFloat(2, 0.55f);
	};
	Aim(*Shaft, *Beam);
	Aim(*BackShaft, *BackBeam);

	const KeeperFx::FView View = KeeperFx::Look(this);
	if (!Halo || !View.bValid)
	{
		return;
	}
	// How squarely one of the two lamps looks at the camera, as seen from above.
	const FVector Watcher = (View.At - Lamp).GetSafeNormal2D();
	const float Facing = FMath::Abs(FVector::DotProduct(Watcher, Beam->GetForwardVector().GetSafeNormal2D()));
	const float Blaze = FMath::Pow(Facing, 40.f);
	const float Side = 520.f + 2600.f * Blaze;
	KeeperFx::Face(*Halo, View, Lamp, Side, Side);
	KeeperFx::Paint(*Halo, 0.15f + 0.85f * Blaze, 1.f, 0.9f + 5.5f * Blaze);
}

void AKeeperLighthouse::SetPowered(bool bPowered)
{
	Beam->SetVisibility(bPowered);
	BackBeam->SetVisibility(bPowered);
	Glow->SetVisibility(bPowered);
	Sweep->SetVisibility(bPowered);
	Porch->SetVisibility(bPowered);
	Shaft->SetVisibility(bPowered);
	BackShaft->SetVisibility(bPowered);
	if (Halo && !bPowered)
	{
		Halo->SetVisibility(false);
	}
	if (LensMaterial)
	{
		LensMaterial->SetScalarParameterValue(TEXT("Glow"), bPowered ? 30.f : 0.f);
	}
	if (WindowMaterial)
	{
		WindowMaterial->SetScalarParameterValue(TEXT("Glow"), bPowered ? 2.5f : 0.f);
	}
}

#include "World/KeeperLampWheel.h"

#include "Camera/CameraTypes.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Creature/KeeperCreature.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Game/KeeperGameMode.h"
#include "Game/KeeperGameState.h"
#include "KeepersLight.h"
#include "Player/KeeperCharacter.h"
#include "Player/KeeperSettings.h"
#include "Rules/KeeperCombat.h"
#include "UObject/ConstructorHelpers.h"
#include "World/KeeperAudio.h"
#include "World/KeeperFx.h"
#include "World/KeeperGenerator.h"
#include "World/KeeperLighthouse.h"
#include "World/KeeperLightSource.h"
#include "World/KeeperVessel.h"

namespace
{
	/** The door of the tower, from the tower's own middle. */
	const FVector Door(-287.f, 0.f, 190.f);
	/** The keeper's eyes at the lamp: out past the gallery rail and above the beam. */
	constexpr float GalleryReach = 330.f;
	constexpr float GalleryRise = 135.f;
	/** The lamp cannot be tipped far enough to see its own foot. */
	constexpr float LowestAim = -48.f;
	constexpr float HighestAim = 3.f;
	/** The view from the gallery, as shares of the field of view chosen: looking, and burning. */
	constexpr float LookingView = 0.72f;
	constexpr float BurningView = 0.52f;
	constexpr float SeaLevel = 40.f;
	/** As the mouse turns the keeper, and slower at the longer lens. */
	constexpr float TurnScale = 2.5f;
	/** Half angles of the pool the lamp throws. */
	constexpr float WidePool = 4.5f;
	constexpr float TightPool = 2.2f;
}

AKeeperLampWheel::AKeeperLampWheel()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Target = CreateDefaultSubobject<UBoxComponent>(TEXT("Target"));
	Target->SetupAttachment(RootComponent);
	Target->SetBoxExtent(FVector(20.f, 62.f, 90.f));
	Target->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Target->SetCollisionObjectType(ECC_WorldDynamic);
	Target->SetCollisionResponseToAllChannels(ECR_Ignore);
	Target->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

	PoolLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("PoolLight"));
	PoolLight->SetupAttachment(RootComponent);
	PoolLight->SetUsingAbsoluteLocation(true);
	PoolLight->IntensityUnits = ELightUnits::Candelas;
	PoolLight->Intensity = 0.f;
	PoolLight->LightColor = FColor(255, 236, 196);
	PoolLight->CastShadows = false;
	PoolLight->SetVisibility(false);

	PoolZone = CreateDefaultSubobject<UKeeperLightSource>(TEXT("PoolZone"));
	PoolZone->SetupAttachment(RootComponent);
	PoolZone->SetUsingAbsoluteLocation(true);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glowing(TEXT("/Game/KeepersLight/Art/Effects/M_Glow.M_Glow"));
	Quad = Plane.Object;
	GlowMaterial = Glowing.Object;
}

void AKeeperLampWheel::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<AKeeperGenerator> It(GetWorld()); It; ++It)
	{
		Generator = *It;
		break;
	}
	for (TActorIterator<AKeeperLighthouse> It(GetWorld()); It; ++It)
	{
		Lighthouse = *It;
		SetActorLocation(It->GetActorLocation() + Door);
		break;
	}
	PoolGlow = KeeperFx::Sprite(this, RootComponent, Quad, GlowMaterial);
	KeeperFx::Colour(*PoolGlow, FLinearColor(1.f, 0.86f, 0.58f));
}

bool AKeeperLampWheel::IsPowered() const
{
	return Lighthouse.IsValid() && Generator.IsValid() && Generator->IsPowering();
}

bool AKeeperLampWheel::IsLampOn() const
{
	return IsHeld() && IsPowered() && !Heat.bBurntOut;
}

bool AKeeperLampWheel::IsBurningBeam() const
{
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	return bWantsBurn && IsLampOn() && State && State->IsPlaying();
}

FString AKeeperLampWheel::GetPrompt(const AKeeperCharacter& Player) const
{
	return IsPowered() ? FString(TEXT("[E] Take the lamp")) : FString(TEXT("The great lamp has no power"));
}

void AKeeperLampWheel::Interact(AKeeperCharacter& Player)
{
	if (IsHeld() || !IsPowered())
	{
		return;
	}
	Keeper = &Player;
	bWantsBurn = false;
	Narrow = 0.f;
	// The keeper faced the door; the lamp starts by looking the other way, out over the island.
	Aim = FRotator(-18.f, FRotator::NormalizeAxis(Player.GetControlRotation().Yaw + 180.f), 0.f);
	FindSpot();
	Player.SetLamp(this);
	KeeperAudio::Play(this, TEXT("click"), 0.9f, 0.55f);
	UE_LOG(LogKeepersLight, Log, TEXT("The keeper takes the lamp"));
}

void AKeeperLampWheel::Leave()
{
	AKeeperCharacter* Held = Keeper.Get();
	if (!Held)
	{
		return;
	}
	Keeper.Reset();
	bWantsBurn = false;
	Narrow = 0.f;
	Held->SetLamp(nullptr);
	if (Lighthouse.IsValid())
	{
		Lighthouse->LetGo();
	}
	ShowPool();
	KeeperAudio::Play(this, TEXT("click"), 0.8f, 0.45f);
}

void AKeeperLampWheel::Turn(const FVector2D& Axis)
{
	const float Scale = TurnScale * FMath::Lerp(0.75f, 0.5f, Narrow);
	Aim.Yaw = FRotator::NormalizeAxis(Aim.Yaw + Axis.X * Scale);
	Aim.Pitch = FMath::Clamp(Aim.Pitch + Axis.Y * Scale, LowestAim, HighestAim);
}

void AKeeperLampWheel::AimAt(const FVector& At)
{
	if (!Lighthouse.IsValid())
	{
		return;
	}
	// The eye swings round with the lamp, so settle the yaw first and then look from there.
	const FVector Lamp = Lighthouse->GetLamp();
	Aim.Yaw = (At - Lamp).Rotation().Yaw;
	const FRotator Look = (At - Eye()).Rotation();
	Aim.Yaw = Look.Yaw;
	Aim.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch), LowestAim, HighestAim);
	FindSpot();
}

FVector AKeeperLampWheel::Eye() const
{
	const FVector Lamp = Lighthouse.IsValid() ? Lighthouse->GetLamp() : GetActorLocation();
	return Lamp + FRotator(0.f, Aim.Yaw, 0.f).Vector() * GalleryReach + FVector(0.f, 0.f, GalleryRise);
}

void AKeeperLampWheel::GetView(FMinimalViewInfo& View) const
{
	View.Location = Eye();
	View.Rotation = Aim;
	View.FOV = FKeeperSettings::Get().FieldOfView * FMath::Lerp(LookingView, BurningView, Narrow);
	// The hands are down at the door.
	View.bUseFirstPersonParameters = false;
}

void AKeeperLampWheel::FindSpot()
{
	const FVector From = Eye();
	const FVector Way = Aim.Vector();
	float Reach = 14000.f;
	if (Way.Z < -0.01f)
	{
		Reach = FMath::Min(Reach, static_cast<float>((SeaLevel - From.Z) / Way.Z));
	}
	SpotNormal = FVector::UpVector;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(KeeperLampSpot), false, this);
	Params.AddIgnoredActor(Lighthouse.Get());
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByObjectType(Hit, From, From + Way * Reach, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		Reach = Hit.Distance;
		SpotNormal = Hit.ImpactNormal;
	}
	Spot = From + Way * Reach;
}

bool AKeeperLampWheel::Shines(const FVector& At, float Radius) const
{
	if (!IsLampOn())
	{
		return false;
	}
	const FVector From = Eye();
	const FVector Way = Aim.Vector();
	const float Along = FVector::DotProduct(At - From, Way);
	if (Along <= 0.f)
	{
		return false;
	}
	const float Off = (At - From - Way * Along).Size();
	return Off <= Radius + Along * FMath::Tan(FMath::DegreesToRadians(FMath::Lerp(3.f, 1.5f, Narrow)));
}

void AKeeperLampWheel::Guide()
{
	if (!IsLampOn())
	{
		return;
	}
	for (TActorIterator<AKeeperVessel> It(GetWorld()); It; ++It)
	{
		if (It->IsWaiting() && It->IsIdentified() && Shines(It->GetMiddle(), AKeeperVessel::Girth))
		{
			It->Guide();
			return;
		}
	}
}

void AKeeperLampWheel::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (!State || !Lighthouse.IsValid())
	{
		return;
	}
	if (IsHeld())
	{
		if (!State->IsPlaying())
		{
			Leave();
		}
		else if (!IsPowered())
		{
			State->Say(FString(), TEXT("The lamp has lost its power."), 4.f);
			Leave();
		}
	}

	const bool bBurning = IsBurningBeam();
	if (Heat.Advance(DeltaSeconds, bBurning))
	{
		State->Say(FString(), TEXT("The lamp has burnt out. It must cool."), 4.f);
		KeeperAudio::Play(this, TEXT("ignite"), 1.f, 0.5f);
		UE_LOG(LogKeepersLight, Log, TEXT("The lamp burns out"));
	}
	Lighthouse->SetBurntOut(Heat.bBurntOut);
	// A burnt-out lamp is as dark to the ship as any other. Without power the game mode counts it already.
	if (Heat.bBurntOut && State->IsPlaying() && State->IsNight() && IsPowered())
	{
		State->AddDarkness(DeltaSeconds);
	}

	Narrow = FMath::FInterpTo(Narrow, bBurning ? 1.f : 0.f, DeltaSeconds, 9.f);
	if (IsHeld())
	{
		FindSpot();
		Lighthouse->Hold(Spot, Narrow);
		if (IsBurningBeam())
		{
			Scorch(DeltaSeconds);
		}
	}
	ShowPool();
}

void AKeeperLampWheel::Scorch(float DeltaSeconds)
{
	const AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>();
	if (!Mode)
	{
		return;
	}
	const FVector Lamp = Lighthouse->GetLamp();
	const FVector Way = (Spot - Lamp).GetSafeNormal();
	const float Range = FVector::Dist(Lamp, Spot) + 400.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(KeeperLampBurn), false, this);
	Params.AddIgnoredActor(Lighthouse.Get());
	// A copy: one that burns up leaves the list.
	const TArray<TObjectPtr<AKeeperCreature>> Ashore = Mode->GetCreatures();
	for (AKeeperCreature* Creature : Ashore)
	{
		if (!IsValid(Creature))
		{
			continue;
		}
		FVector Low;
		FVector High;
		float Radius = 0.f;
		Creature->GetBody(Low, High, Radius);
		if (KeeperCombatRules::BeamHits(Lamp, Way, Low, High, Radius, Range, KeeperVesselRules::LampSpread)
			&& !GetWorld()->LineTraceTestByObjectType(Lamp, Creature->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic), Params)
			&& Creature->Burn(KeeperVesselRules::LampDamage * DeltaSeconds, true))
		{
			Keeper->NoteBurn();
		}
	}
}

void AKeeperLampWheel::ShowPool()
{
	const float Distance = Lighthouse.IsValid() ? FVector::Dist(Lighthouse->GetLamp(), Spot) : 0.f;
	const bool bOn = IsLampOn() && Distance < 13000.f;
	PoolLight->SetVisibility(bOn);
	PoolZone->bLit = bOn;
	if (!bOn)
	{
		if (PoolGlow)
		{
			PoolGlow->SetVisibility(false);
		}
		return;
	}

	const float Wide = FMath::Max(120.f, Distance * FMath::Tan(FMath::DegreesToRadians(FMath::Lerp(WidePool, TightPool, Narrow))));
	const bool bSea = Spot.Z < SeaLevel + 30.f;
	const FVector Over = Spot + SpotNormal * (bSea ? 60.f : 25.f);
	PoolLight->SetWorldLocation(Spot + SpotNormal * 170.f);
	PoolLight->SetAttenuationRadius(FMath::Clamp(Wide * 2.5f, 500.f, 1400.f));
	PoolLight->SetIntensity(FMath::Lerp(40.f, 190.f, Narrow));
	PoolZone->SetWorldLocation(Spot);
	PoolZone->Radius = FMath::Clamp(Wide, 220.f, 420.f);
	if (PoolGlow)
	{
		// The glow is a tight middle in a faint skirt, so the card is far wider than the pool.
		const float Side = Wide * 5.f / 100.f;
		PoolGlow->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(SpotNormal).ToQuat(), Over, FVector(Side, Side, 1.f)));
		PoolGlow->SetVisibility(true);
		KeeperFx::Paint(*PoolGlow, 0.f, 1.f, FMath::Lerp(0.12f, 0.5f, Narrow));
	}
}

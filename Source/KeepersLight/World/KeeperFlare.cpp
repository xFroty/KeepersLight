#include "World/KeeperFlare.h"

#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Creature/KeeperCreature.h"
#include "EngineUtils.h"
#include "Game/KeeperGameMode.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Rules/KeeperCombat.h"
#include "UObject/ConstructorHelpers.h"
#include "World/KeeperArt.h"
#include "World/KeeperAudio.h"
#include "World/KeeperKeg.h"
#include "World/KeeperLamp.h"
#include "World/KeeperLightSource.h"

namespace
{
	constexpr float BurnTime = 14.f;
	/** The last seconds, when it sputters. */
	constexpr float Guttering = 2.5f;
	constexpr float GlareCandelas = 55.f;
	constexpr float CircleRadius = 500.f;
}

AKeeperFlare::AKeeperFlare()
{
	PrimaryActorTick.bCanEverTick = true;

	Body = CreateDefaultSubobject<USphereComponent>(TEXT("Body"));
	Body->InitSphereRadius(7.f);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionObjectType(ECC_WorldDynamic);
	Body->SetCollisionResponseToAllChannels(ECR_Block);
	// Flesh is tested by hand, so a flare is not stopped or bounced by it.
	Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	RootComponent = Body;

	Flight = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Flight"));
	Flight->InitialSpeed = 0.f;
	Flight->MaxSpeed = Speed * 1.3f;
	Flight->ProjectileGravityScale = GravityScale;
	Flight->bShouldBounce = true;
	Flight->Bounciness = 0.2f;
	Flight->Friction = 0.7f;
	Flight->BounceVelocityStopSimulatingThreshold = 90.f;

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Fire(TEXT("/Game/KeepersLight/Art/Materials/M_Blaze.M_Blaze"));
	Flames = KeeperArt::AddEffect(this, TEXT("Flames"), KeeperArt::Mesh(TEXT("SM_Flames")), FVector(0.f, 0.f, -6.f));
	Flames->SetMaterial(0, Fire.Object);
	Flames->SetRelativeScale3D(FVector(0.5f));
	Flames->SetUsingAbsoluteRotation(true);

	Glare = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glare"));
	Glare->SetupAttachment(RootComponent);
	Glare->SetRelativeLocation(FVector(0.f, 0.f, 30.f));
	Glare->IntensityUnits = ELightUnits::Candelas;
	Glare->Intensity = GlareCandelas;
	// Lights as far as it keeps them off, and not much further.
	Glare->AttenuationRadius = CircleRadius * 1.7f;
	Glare->LightColor = FColor(255, 46, 24);
	Glare->CastShadows = false;
	Glare->VolumetricScatteringIntensity = 3.f;

	Zone = CreateDefaultSubobject<UKeeperLightSource>(TEXT("Zone"));
	Zone->SetupAttachment(RootComponent);
	Zone->Radius = CircleRadius;
	Zone->bLit = true;
}

void AKeeperFlare::BeginPlay()
{
	Super::BeginPlay();
	Last = GetActorLocation();
	if (UMaterialInstanceDynamic* Flame = Flames->CreateAndSetMaterialInstanceDynamic(0))
	{
		Flame->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.f, 0.06f, 0.02f));
		Flame->SetScalarParameterValue(TEXT("Intensity"), 2.5f);
	}
	Hiss = KeeperAudio::Loop(RootComponent, TEXT("flare_loop"), 3500.f);
}

void AKeeperFlare::Launch(const FVector& Direction)
{
	Flight->Velocity = Direction.GetSafeNormal() * Speed;
}

void AKeeperFlare::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;

	const FVector Here = GetActorLocation();
	Strike(Last, Here);
	Last = Here;

	const float Left = FMath::Clamp((BurnTime - Age) / Guttering, 0.f, 1.f);
	const float Noise = FMath::PerlinNoise1D(Age * 23.f + GetUniqueID() % 53);
	const float Sputter = Left < 1.f && Noise < 0.f ? 0.3f : 1.f;
	Glare->SetIntensity(GlareCandelas * (0.85f + 0.15f * Noise) * FMath::Sqrt(Left) * Sputter);
	Flames->SetRelativeScale3D(FVector(0.5f * (0.4f + 0.6f * Left)));
	Zone->bLit = Left > 0.25f;
	KeeperAudio::Drive(Hiss, 0.8f * Left, DeltaSeconds, 8.f);

	if (Age >= BurnTime || Here.Z < -200.f)
	{
		Destroy();
	}
}

void AKeeperFlare::Strike(const FVector& From, const FVector& To)
{
	const AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>();
	if (!Mode)
	{
		return;
	}
	const bool bFlying = Flight->Velocity.Size() > 600.f;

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
		if (bFlying && !Struck.Contains(Creature) && KeeperCombatRules::Passes(From, To, Low, High, Radius + 12.f))
		{
			Struck.Add(Creature);
			if (Creature->Burn(KeeperCombatRules::FlareDamage, true))
			{
				// It sticks, and drops at the feet of whatever is left.
				Flight->Velocity *= 0.06f;
			}
		}
		else if (!bFlying && FVector::DistSquared2D(To, Creature->GetActorLocation()) < FMath::Square(Radius + 100.f))
		{
			Creature->Burn(KeeperCombatRules::FlareGroundDamage * GetWorld()->GetDeltaSeconds(), false);
		}
	}

	for (TActorIterator<AKeeperKeg> It(GetWorld()); It; ++It)
	{
		const FVector Foot = It->GetActorLocation();
		if (bFlying && It->IsFull() && KeeperCombatRules::Passes(From, To, Foot, Foot + FVector(0.f, 0.f, 100.f), 50.f))
		{
			It->Light();
			Destroy();
			return;
		}
	}
	for (TActorIterator<AKeeperLamp> It(GetWorld()); It; ++It)
	{
		const FVector Foot = It->GetActorLocation();
		if (bFlying && KeeperCombatRules::Passes(From, To, Foot, Foot + FVector(0.f, 0.f, 110.f), 55.f))
		{
			It->Flare();
			Destroy();
			return;
		}
	}
}

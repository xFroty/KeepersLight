#include "World/KeeperVessel.h"

#include "Animation/AnimSequence.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Game/KeeperGameMode.h"
#include "Game/KeeperGameState.h"
#include "KeepersLight.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/KeeperCharacter.h"
#include "Player/KeeperSettings.h"
#include "UObject/ConstructorHelpers.h"
#include "World/KeeperAudio.h"
#include "World/KeeperCrate.h"
#include "World/KeeperFx.h"
#include "World/KeeperLampWheel.h"

namespace
{
	/** Masthead, bow and stern, then the sailor's lantern from the shoulder. */
	const FVector MastLamp(60.f, 0.f, 745.f);
	const FVector BowLamp(500.f, 0.f, 235.f);
	const FVector SternLamp(-480.f, 0.f, 235.f);
	const FVector LanternReach(0.f, 0.f, 82.f);
	constexpr int32 HandLantern = 3;
	const FVector SailorStands(190.f, 20.f, 92.f);
	const FVector Shoulder(0.f, 24.f, 138.f);
	/** Where the dead stand, and where the flames take hold. */
	const FVector Places[] = { FVector(-270.f, 30.f, -30.f), FVector(20.f, -60.f, -30.f), FVector(300.f, 40.f, -30.f) };

	constexpr float LampCandelas = 45.f;
	constexpr float CaughtCandelas = 320.f;
	/** Off the beach, where a false one's lamps go out. */
	constexpr float ShoreLine = 4300.f;
	/** How long the way in takes, shown it or drifting. */
	constexpr float GuidedSeconds = 7.f;
	constexpr float DriftSeconds = 9.f;
	/** How long a false hull takes to go, once the light has found it out. */
	constexpr float FadeSeconds = 0.8f;
	constexpr float HeardFrom = 40000.f;
}

AKeeperVessel::AKeeperVessel()
{
	PrimaryActorTick.bCanEverTick = true;
	// The lamps turn to the camera after it has moved.
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Body = CreateDefaultSubobject<USceneComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Boat(TEXT("/Game/KeepersLight/Art/Vessels/SM_Boat.SM_Boat"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Man(TEXT("/Game/KeepersLight/Art/Vessels/SM_Sailor.SM_Sailor"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Limb(TEXT("/Game/KeepersLight/Art/Vessels/SM_SailorArm.SM_SailorArm"));
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Figure(TEXT("/Game/KeepersLight/Art/Creature/SK_Drowned.SK_Drowned"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Idle(TEXT("/Game/KeepersLight/Art/Creature/A_Drowned_Idle.A_Drowned_Idle"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Skin(TEXT("/Game/KeepersLight/Art/Materials/M_Hide.M_Hide"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glowing(TEXT("/Game/KeepersLight/Art/Effects/M_Glow.M_Glow"));
	StandClip = Idle.Object;
	HideMaterial = Skin.Object;
	Quad = Plane.Object;
	GlowMaterial = Glowing.Object;

	const auto Piece = [this](const TCHAR* Name, UStaticMesh* Mesh, USceneComponent* Parent, const FVector& At)
	{
		UStaticMeshComponent* Component = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Component->SetStaticMesh(Mesh);
		Component->SetupAttachment(Parent);
		Component->SetRelativeLocation(At);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component->SetVisibility(false);
		return Component;
	};
	Hull = Piece(TEXT("Hull"), Boat.Object, Body, FVector::ZeroVector);
	// A boat to look at from the first call, true or not: only the light tells them apart.
	Hull->SetVisibility(true);
	Sailor = Piece(TEXT("Sailor"), Man.Object, Body, SailorStands);
	// The vessel lies broadside, with the island off its starboard side.
	Sailor->SetRelativeRotation(FRotator(0.f, 90.f, 0.f));
	Arm = Piece(TEXT("Arm"), Limb.Object, Sailor, Shoulder);

	const auto Lamp = [this](const TCHAR* Name, USceneComponent* Parent, const FVector& At)
	{
		UPointLightComponent* Light = CreateDefaultSubobject<UPointLightComponent>(Name);
		Light->SetupAttachment(Parent);
		Light->SetRelativeLocation(At);
		Light->IntensityUnits = ELightUnits::Candelas;
		Light->Intensity = LampCandelas;
		Light->AttenuationRadius = 750.f;
		Light->LightColor = FColor(255, 188, 106);
		Light->CastShadows = false;
		Lamps.Add(Light);
	};
	Lamp(TEXT("MastLamp"), Body, MastLamp);
	Lamp(TEXT("BowLamp"), Body, BowLamp);
	Lamp(TEXT("SternLamp"), Body, SternLamp);
	Lamp(TEXT("HandLamp"), Arm, LanternReach);
	Lamps[HandLantern]->SetVisibility(false);

	Caught = CreateDefaultSubobject<UPointLightComponent>(TEXT("Caught"));
	Caught->SetupAttachment(RootComponent);
	Caught->SetRelativeLocation(FVector(0.f, 480.f, 380.f));
	Caught->IntensityUnits = ELightUnits::Candelas;
	Caught->Intensity = 0.f;
	Caught->AttenuationRadius = 1500.f;
	Caught->LightColor = FColor(255, 238, 205);
	Caught->CastShadows = false;

	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Places); ++Index)
	{
		USkeletalMeshComponent* Drowned = CreateDefaultSubobject<USkeletalMeshComponent>(*FString::Printf(TEXT("Dead%d"), Index));
		Drowned->SetupAttachment(RootComponent);
		Drowned->SetSkeletalMeshAsset(Figure.Object);
		Drowned->SetRelativeLocationAndRotation(Places[Index], FRotator(0.f, 90.f + (Index - 1) * 9.f, 0.f));
		Drowned->SetRelativeScale3D(FVector(1.35f));
		Drowned->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Drowned->SetVisibility(false);
		Dead.Add(Drowned);

		UKeeperFlame* Flame = CreateDefaultSubobject<UKeeperFlame>(*FString::Printf(TEXT("Flame%d"), Index));
		Flame->SetupAttachment(RootComponent);
		Flame->SetRelativeLocation(Places[Index] + FVector(0.f, 0.f, 90.f));
		Flame->Shape(60.f, 200.f, 12);
		Flames.Add(Flame);
	}
}

void AKeeperVessel::BeginPlay()
{
	Super::BeginPlay();
	Sway = FMath::FRandRange(0.f, 20.f);
	for (const UPointLightComponent* Lamp : Lamps)
	{
		UStaticMeshComponent* Glow = KeeperFx::Sprite(this, RootComponent, Quad, GlowMaterial);
		KeeperFx::Colour(*Glow, FLinearColor(1.f, 0.62f, 0.26f));
		Glows.Add(Glow);
	}
	for (USkeletalMeshComponent* Drowned : Dead)
	{
		const int32 Skin = Drowned->GetMaterialIndex(TEXT("DrownedSkin"));
		if (Skin != INDEX_NONE && HideMaterial)
		{
			UMaterialInstanceDynamic* Look = Drowned->CreateDynamicMaterialInstance(Skin, HideMaterial);
			// Pale as the belly of a fish, to be made out so far off.
			Look->SetVectorParameterValue(TEXT("Tint"), FLinearColor(3.2f, 4.f, 3.8f));
			Hides.Add(Look);
		}
		const int32 Stare = Drowned->GetMaterialIndex(TEXT("DrownedEyes"));
		if (Stare != INDEX_NONE)
		{
			Drowned->CreateAndSetMaterialInstanceDynamic(Stare)->SetScalarParameterValue(TEXT("Glow"), 70.f);
		}
		// Not so much as a breath.
		Drowned->PlayAnimation(StandClip, false);
		Drowned->SetPosition(FMath::FRandRange(0.f, 1.f), false);
		Drowned->SetPlayRate(0.f);
	}
}

void AKeeperVessel::Call(bool bInReal, const FString& InName)
{
	bReal = bInReal;
	CallName = InName;
	const FVector Here = GetActorLocation();
	Bearing = Here.Rotation().Yaw;
	Distance = Here.Size2D();
	SetActorRotation(FRotator(0.f, Bearing + 90.f, 0.f));
	KeeperAudio::PlayAt(this, TEXT("foghorn"), Here, 0.9f, 1.55f, HeardFrom);
	UE_LOG(LogKeepersLight, Log, TEXT("A %s vessel calls from the %s, %.0f out"), bReal ? TEXT("real") : TEXT("false"),
		KeeperVesselRules::Compass(Bearing), Distance);
}

FVector AKeeperVessel::GetMiddle() const
{
	return GetActorLocation() + FVector(0.f, 0.f, 250.f);
}

void AKeeperVessel::Hail(const TCHAR* Words, float Seconds) const
{
	if (AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>())
	{
		State->Say(CallName.ToUpper(), Words, Seconds);
	}
}

void AKeeperVessel::Harbour(const FString& Words, float Seconds) const
{
	if (AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>())
	{
		State->Say(TEXT("HARBOUR"), Words, Seconds);
	}
}

void AKeeperVessel::Identify()
{
	bIdentified = true;
	Seen = 1.f;
	if (bReal)
	{
		Sailor->SetVisibility(true);
		Arm->SetVisibility(true);
		Lamps[HandLantern]->SetVisibility(true);
		KeeperAudio::PlayAt(this, TEXT("foghorn"), GetActorLocation(), 0.8f, 2.1f, HeardFrom);
	}
	else
	{
		for (USkeletalMeshComponent* Drowned : Dead)
		{
			Drowned->SetVisibility(true);
		}
		KeeperAudio::PlayAt(this, TEXT("creature_idle_2"), GetActorLocation(), 1.f, 0.55f, HeardFrom);
	}
}

void AKeeperVessel::Guide()
{
	if (!bAnswered && bIdentified)
	{
		Answer(EKeeperAnswer::Guided);
	}
}

void AKeeperVessel::Answer(EKeeperAnswer InGiven)
{
	AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	bAnswered = true;
	Given = InGiven;
	Since = 0.f;
	Scorched = 0.f;
	Result = KeeperVesselRules::Answer(bReal, Given, State->GetClock().DayNumber, FKeeperSettings::Get().Difficulty);
	Caught->SetIntensity(0.f);

	if (Result.Flares > 0)
	{
		if (AKeeperCharacter* Keeper = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			Keeper->AddFlares(Result.Flares);
		}
	}
	if (Result.Darkness > 0.f)
	{
		// It costs dear, but never sinks the ship by itself.
		State->AddDarkness(FMath::Clamp(State->GetDarkAllowance() - State->GetDarkness() - 4.f, 0.f, Result.Darkness));
	}

	if (Given == EKeeperAnswer::Guided)
	{
		if (bReal)
		{
			Hail(TEXT("We see the rocks now! God bless you, Skerry. There's a crate going over the side for you."), 8.f);
		}
		else
		{
			Hail(TEXT("...thank you... Keeper... we're coming in..."), 6.f);
		}
	}
	else if (Given == EKeeperAnswer::Burned)
	{
		if (bReal)
		{
			Hail(TEXT("No! Skerry, we're a boat! We're a BOAT!"), 5.f);
		}
		else
		{
			Harbour(TEXT("Whatever that was, it burned. There was a flare still dry in what it left."), 7.f);
			AKeeperBlast::Spawn(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 120.f), 1.5f, false);
		}
		KeeperAudio::PlayAt(this, TEXT("explosion"), GetActorLocation(), 1.f, bReal ? 0.8f : 1.2f, HeardFrom);
	}
	else if (bReal)
	{
		Harbour(FString::Printf(TEXT("We've lost the %s. Her stores went down with her."), *CallName), 7.f);
	}
	UE_LOG(LogKeepersLight, Log, TEXT("The %s vessel is %s"), bReal ? TEXT("real") : TEXT("false"),
		Given == EKeeperAnswer::Guided ? TEXT("guided in") : Given == EKeeperAnswer::Burned ? TEXT("burned") : TEXT("left to itself"));
}

void AKeeperVessel::Wait(float DeltaSeconds)
{
	const AKeeperLampWheel* Wheel = nullptr;
	for (TActorIterator<AKeeperLampWheel> It(GetWorld()); It; ++It)
	{
		Wheel = *It;
		break;
	}
	const bool bOn = Wheel && Wheel->Shines(GetMiddle(), Girth);
	const bool bBurn = bOn && Wheel->IsBurningBeam();
	Caught->SetIntensity(FMath::FInterpTo(Caught->Intensity, bOn ? CaughtCandelas : 0.f, DeltaSeconds, 8.f));

	if (!bIdentified)
	{
		Seen = FMath::Clamp(Seen + DeltaSeconds * (bOn ? 1.f / KeeperVesselRules::IdentifySeconds : -0.25f), 0.f, 1.f);
		if (Seen >= 1.f)
		{
			Identify();
		}
	}
	else
	{
		Scorched = FMath::Clamp(Scorched + DeltaSeconds * (bBurn ? 1.f / KeeperVesselRules::ScuttleSeconds : -1.f / 6.f), 0.f, 1.f);
		if (Scorched >= 1.f)
		{
			Answer(EKeeperAnswer::Burned);
			return;
		}
	}

	// It does not give up while the beam is on it.
	if (!bBurn && (Left = FMath::Max(0.f, Left - DeltaSeconds)) <= 0.f)
	{
		Answer(EKeeperAnswer::Ignored);
		return;
	}
	if ((HornIn -= DeltaSeconds) <= 0.f)
	{
		HornIn = 14.f;
		KeeperAudio::PlayAt(this, TEXT("foghorn"), GetActorLocation(), 0.7f, 1.55f, HeardFrom);
	}
}

void AKeeperVessel::Depart(float DeltaSeconds)
{
	const float Before = Since;
	Since += DeltaSeconds;
	const auto Out = [this](float From, float Apart)
	{
		// The lamps drown one by one.
		for (int32 Index = 0; Index < Lamps.Num(); ++Index)
		{
			if (Since > From + Apart * Index)
			{
				Lamps[Index]->SetVisibility(false);
			}
		}
	};
	const auto ComeIn = [this](float Share, float To)
	{
		const FVector Way = FRotator(0.f, Bearing, 0.f).Vector();
		SetActorLocation(Way * FMath::Lerp(Distance, To, Share) + FVector(0.f, 0.f, GetActorLocation().Z));
	};

	if (bReal)
	{
		if (Given == EKeeperAnswer::Guided)
		{
			ComeIn(FMath::SmoothStep(0.f, 1.f, Since / 14.f), Distance - 1500.f);
			if (!bDelivered && Since > 5.f)
			{
				bDelivered = true;
				AKeeperCrate::Wash(GetWorld(), Bearing);
			}
			Out(11.f, 0.8f);
		}
		else if (Given == EKeeperAnswer::Burned)
		{
			for (UKeeperFlame* Flame : Flames)
			{
				Flame->SetStrength(Since < 7.f ? 1.4f : 0.f);
			}
			Sunk += DeltaSeconds * (12.f + Since * 8.f);
			Sailor->SetVisibility(false);
			Arm->SetVisibility(false);
			Lamps[HandLantern]->SetVisibility(false);
			Out(3.f, 1.f);
			if (Before <= 5.f && Since > 5.f)
			{
				Harbour(TEXT("Those were people, Keeper. God forgive you. You've less dark to spare tonight."), 8.f);
			}
		}
		else
		{
			Sunk += DeltaSeconds * 60.f;
			Out(1.5f, 1.2f);
		}
	}
	else if (Given == EKeeperAnswer::Burned)
	{
		const float Gone = FMath::Clamp(Since / 1.8f, 0.f, 1.f);
		for (UMaterialInstanceDynamic* Look : Hides)
		{
			Look->SetScalarParameterValue(TEXT("Heat"), 1.f);
			Look->SetScalarParameterValue(TEXT("Dissolve"), Gone);
		}
		for (UKeeperFlame* Flame : Flames)
		{
			Flame->SetStrength(Since < 1.8f ? 1.f : 0.f);
		}
		if (Since > 1.8f)
		{
			for (USkeletalMeshComponent* Drowned : Dead)
			{
				Drowned->SetVisibility(false);
			}
		}
		// With nothing under them, the lamps drop into the sea.
		Sunk += DeltaSeconds * Since * 700.f;
		Out(1.f, 0.35f);
	}
	else
	{
		const float Taking = Given == EKeeperAnswer::Guided ? GuidedSeconds : DriftSeconds;
		ComeIn(FMath::Clamp(Since / Taking, 0.f, 1.f), ShoreLine);
		const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
		// Dawn sends them back with the rest.
		if (!bDelivered && Since >= Taking && State->IsNight())
		{
			bDelivered = true;
			if (AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>())
			{
				Mode->LandAt(Result.Party, Bearing);
			}
			const TCHAR* Quarter = KeeperVesselRules::Compass(Bearing);
			Harbour(Given == EKeeperAnswer::Guided
				? FString::Printf(TEXT("That was no boat! They're coming ashore from the %s."), Quarter)
				: FString::Printf(TEXT("Those lamps have drifted in on the %s shore. They weren't sailors."), Quarter), 7.f);
		}
		if (Since > Taking)
		{
			Hull->SetVisibility(false);
			Out(Taking, 0.2f);
			for (USkeletalMeshComponent* Drowned : Dead)
			{
				Drowned->SetVisibility(false);
			}
		}
	}

	const float Gone = !bReal ? (Given == EKeeperAnswer::Burned ? 4.f : DriftSeconds + 1.5f)
		: Given == EKeeperAnswer::Guided ? 15.f : Given == EKeeperAnswer::Burned ? 10.f : 7.f;
	if (Since > Gone)
	{
		Destroy();
	}
}

void AKeeperVessel::Animate(float DeltaSeconds)
{
	const float Time = GetWorld()->GetTimeSeconds() + Sway;
	const bool bBurnedBoat = bReal && bAnswered && Given == EKeeperAnswer::Burned;
	const float Heel = bBurnedBoat ? FMath::Min(1.f, Since / 6.f) : 0.f;
	Body->SetRelativeLocationAndRotation(FVector(0.f, 0.f, FMath::Sin(Time * 0.9f) * 16.f - Sunk),
		FRotator(FMath::Sin(Time * 0.7f) * 2.f - 12.f * Heel, 0.f, FMath::Sin(Time * 0.57f) * 3.5f + 28.f * Heel));
	// A false one's hull stutters in the light and is gone.
	if (!bReal && bIdentified && Fading < FadeSeconds)
	{
		Fading += DeltaSeconds;
		Hull->SetVisibility(Fading < FadeSeconds && FMath::Sin(Fading * 38.f) > Fading / FadeSeconds * 2.f - 1.f);
	}
	// A wide, slow wave of the whole arm: the thing to look for.
	Arm->SetRelativeRotation(FRotator(0.f, 0.f, 22.f + FMath::Sin(Time * 5.2f) * 58.f));

	const KeeperFx::FView View = KeeperFx::Look(this);
	for (int32 Index = 0; Index < Glows.Num(); ++Index)
	{
		UStaticMeshComponent* Glow = Glows[Index].Get();
		if (!Glow || !View.bValid || !Lamps[Index]->IsVisible())
		{
			if (Glow)
			{
				Glow->SetVisibility(false);
			}
			continue;
		}
		const float Flicker = 0.85f + 0.15f * FMath::PerlinNoise1D(Time * 6.f + Index * 7.3f);
		const float Side = Index == HandLantern ? 170.f : 240.f;
		KeeperFx::Face(*Glow, View, Lamps[Index]->GetComponentLocation(), Side, Side);
		KeeperFx::Paint(*Glow, 0.f, 1.f, (Index == HandLantern ? 9.f : 6.f) * Flicker);
	}
}

void AKeeperVessel::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (State && State->IsPlaying())
	{
		if (bAnswered)
		{
			Depart(DeltaSeconds);
		}
		else
		{
			Wait(DeltaSeconds);
		}
	}
	Animate(DeltaSeconds);
}

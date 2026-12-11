#include "Player/KeeperCharacter.h"

#include "KeeperMetrics.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Creature/KeeperCreature.h"
#include "Creature/KeeperStalker.h"
#include "Game/KeeperGameMode.h"
#include "Game/KeeperGameState.h"
#include "KeepersLight.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/KeeperHUD.h"
#include "Player/KeeperSettings.h"
#include "Rules/KeeperCombat.h"
#include "World/KeeperArt.h"
#include "World/KeeperAudio.h"
#include "World/KeeperFlare.h"
#include "World/KeeperGenerator.h"
#include "World/KeeperInteractable.h"
#include "World/KeeperLamp.h"
#include "World/KeeperLampWheel.h"
#include "World/KeeperLightSource.h"

namespace
{
	constexpr float WalkSpeed = 380.f;
	constexpr float SprintSpeed = 620.f;
	constexpr float InteractReach = 320.f;
	/** How long a half-done repair waits to be picked up again. */
	constexpr float ResumeSeconds = 10.f;
	/** The plain torch, from full. The held beam eats it several times as fast. */
	constexpr float BatterySeconds = 240.f;
	constexpr float DayRechargeSeconds = 25.f;
	/** Battery gained per second beside the running generator. */
	constexpr float ChargeAtGenerator = 2.f;
	/** What a rested cell claws back anywhere, so a flat torch is never the end. */
	constexpr float ChargeResting = 0.7f;
	constexpr float SprintSeconds = 6.f;
	constexpr float RecoverSeconds = 8.f;
	/** Breath needed before a winded keeper can run again. */
	constexpr float SecondWind = 30.f;
	constexpr float DayHealing = 6.f;
	constexpr float LitHealing = 3.f;
	constexpr float FireHealing = 8.f;
	constexpr float StrideLength = 150.f;
	/** Where the torch hand rests in view, and how it is cocked so the sleeve shows. */
	const FVector CarryRest(54.f, 17.f, -18.f);
	const FRotator CarryTilt(10.f, -6.f, 0.f);
	constexpr float CarryScale = 0.8f;
	constexpr float GlassGlow = 14.f;
	/** The torch as carried, and drawn tight into a beam. */
	constexpr float TorchCandelas = 260.f;
	constexpr float BeamCandelas = 1500.f;
	constexpr float TorchInner = 11.f;
	constexpr float TorchOuter = 25.f;
	constexpr float BeamInner = 3.f;
	constexpr float BeamOuter = 10.f;
	constexpr float TorchZoneRadius = 1100.f;
	constexpr float TorchZoneAngle = 22.f;
	constexpr float BeamZoneAngle = 9.f;
	/** Where the pistol rests in view, low on the left. */
	const FVector PistolRest(52.f, -18.f, -15.f);
	const FRotator PistolTilt(3.f, 7.f, 4.f);
	constexpr float ReloadSeconds = 0.9f;
	constexpr float MuzzleCandelas = 90.f;
}

AKeeperCharacter::AKeeperCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(34.f, 90.f);
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->JumpZVelocity = 380.f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.f, 0.f, KeeperMetrics::EyeHeight));
	Camera->bUsePawnControlRotation = true;
	// The hand is drawn with its own lens and never pokes into walls.
	Camera->bEnableFirstPersonFieldOfView = true;
	Camera->FirstPersonFieldOfView = 80.f;
	Camera->bEnableFirstPersonScale = true;
	Camera->FirstPersonScale = 0.5f;

	Carry = CreateDefaultSubobject<USceneComponent>(TEXT("Carry"));
	Carry->SetupAttachment(Camera);
	Carry->SetRelativeLocationAndRotation(CarryRest, CarryTilt);
	Carry->SetRelativeScale3D(FVector(CarryScale));

	// The models point their lens along their side axis; turn them to look ahead.
	const FRotator Ahead(0.f, -90.f, 0.f);
	Torch = KeeperArt::AddEffect(this, TEXT("Torch"), KeeperArt::Mesh(TEXT("SM_Torch")), FVector::ZeroVector, Carry);
	Torch->SetRelativeRotation(Ahead);
	Hand = KeeperArt::AddEffect(this, TEXT("Hand"), KeeperArt::Mesh(TEXT("SM_Hand")), FVector::ZeroVector, Carry);
	Hand->SetRelativeRotation(Ahead);
	for (UStaticMeshComponent* Piece : { Torch.Get(), Hand.Get() })
	{
		Piece->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
		Piece->bOnlyOwnerSee = true;
	}

	Pistol = KeeperArt::AddEffect(this, TEXT("Pistol"), KeeperArt::Mesh(TEXT("SM_FlareGun")), PistolRest, Camera);
	Pistol->SetRelativeRotation(PistolTilt);
	Pistol->SetRelativeScale3D(FVector(CarryScale));
	Pistol->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	Pistol->bOnlyOwnerSee = true;

	Muzzle = CreateDefaultSubobject<UPointLightComponent>(TEXT("Muzzle"));
	Muzzle->SetupAttachment(Camera);
	Muzzle->SetRelativeLocation(FVector(75.f, -17.f, -8.f));
	Muzzle->IntensityUnits = ELightUnits::Candelas;
	Muzzle->Intensity = 0.f;
	Muzzle->AttenuationRadius = 900.f;
	Muzzle->LightColor = FColor(255, 90, 40);
	Muzzle->CastShadows = false;
	Muzzle->SetVisibility(false);

	// Just enough to tell hands from the night behind them. They are drawn at half
	// their distance, so it sits close in.
	UPointLightComponent* Fill = CreateDefaultSubobject<UPointLightComponent>(TEXT("Fill"));
	Fill->SetupAttachment(Camera);
	Fill->SetRelativeLocation(FVector(6.f, 0.f, 6.f));
	Fill->IntensityUnits = ELightUnits::Candelas;
	Fill->Intensity = 0.035f;
	Fill->AttenuationRadius = 55.f;
	Fill->LightColor = FColor(170, 190, 220);
	Fill->CastShadows = false;

	Spill = CreateDefaultSubobject<UPointLightComponent>(TEXT("Spill"));
	Spill->SetupAttachment(Carry);
	Spill->SetRelativeLocation(FVector(18.f, -8.f, 22.f));
	Spill->IntensityUnits = ELightUnits::Candelas;
	Spill->Intensity = 0.05f;
	Spill->AttenuationRadius = 60.f;
	Spill->LightColor = FColor(255, 236, 205);
	Spill->CastShadows = false;
	Spill->SetVisibility(false);

	Flashlight = CreateDefaultSubobject<USpotLightComponent>(TEXT("Flashlight"));
	Flashlight->SetupAttachment(Camera);
	Flashlight->SetRelativeLocation(FVector(34.f, 16.f, -14.f));
	Flashlight->IntensityUnits = ELightUnits::Candelas;
	Flashlight->Intensity = TorchCandelas;
	Flashlight->AttenuationRadius = 2600.f;
	Flashlight->InnerConeAngle = TorchInner;
	Flashlight->OuterConeAngle = TorchOuter;
	Flashlight->LightColor = FColor(255, 240, 214);
	Flashlight->VolumetricScatteringIntensity = 2.f;
	Flashlight->SetVisibility(false);

	FlashlightZone = CreateDefaultSubobject<UKeeperLightSource>(TEXT("FlashlightZone"));
	FlashlightZone->SetupAttachment(Camera);
	FlashlightZone->Radius = TorchZoneRadius;
	FlashlightZone->HalfAngle = TorchZoneAngle;
}

void AKeeperCharacter::BeginPlay()
{
	Super::BeginPlay();
	StartLocation = GetActorLocation();
	Heartbeat = KeeperAudio::Loop(RootComponent, TEXT("heartbeat_loop"));
	for (const FName Slot : Torch->GetMaterialSlotNames())
	{
		if (Slot.ToString().Contains(TEXT("glass")))
		{
			Glass = Torch->CreateAndSetMaterialInstanceDynamic(Torch->GetMaterialIndex(Slot));
		}
	}
	FKeeperSettings::Get().ApplyVolume(GetWorld());
	Luck.GenerateNewSeed();
}

void AKeeperCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
	Super::SetupPlayerInputComponent(Input);

	// Input assets are built here so the controls live in text and can be reviewed.
	Mapping = NewObject<UInputMappingContext>(this);
	Actions.Reset();
	auto MakeAction = [this](EInputActionValueType Type)
	{
		UInputAction* Action = NewObject<UInputAction>(this);
		Action->ValueType = Type;
		Actions.Add(Action);
		return Action;
	};

	UInputAction* MoveAction = MakeAction(EInputActionValueType::Axis2D);
	auto MapMove = [this, MoveAction](FKey Key, bool bForwardAxis, bool bNegate)
	{
		FEnhancedActionKeyMapping& Entry = Mapping->MapKey(MoveAction, Key);
		if (bForwardAxis)
		{
			Entry.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Mapping));
		}
		if (bNegate)
		{
			Entry.Modifiers.Add(NewObject<UInputModifierNegate>(Mapping));
		}
	};
	MapMove(EKeys::W, true, false);
	MapMove(EKeys::S, true, true);
	MapMove(EKeys::D, false, false);
	MapMove(EKeys::A, false, true);

	UInputAction* LookAction = MakeAction(EInputActionValueType::Axis2D);
	Mapping->MapKey(LookAction, EKeys::Mouse2D);

	auto MakeButton = [this, &MakeAction](std::initializer_list<FKey> Keys)
	{
		UInputAction* Action = MakeAction(EInputActionValueType::Boolean);
		for (const FKey& Key : Keys)
		{
			Mapping->MapKey(Action, Key);
		}
		return Action;
	};
	UInputAction* JumpAction = MakeButton({ EKeys::SpaceBar });
	UInputAction* SprintAction = MakeButton({ EKeys::LeftShift });
	UInputAction* UseAction = MakeButton({ EKeys::E });
	UInputAction* FlashlightAction = MakeButton({ EKeys::F });
	UInputAction* FocusAction = MakeButton({ EKeys::RightMouseButton });
	UInputAction* FireAction = MakeButton({ EKeys::LeftMouseButton });
	UInputAction* GuideAction = MakeButton({ EKeys::G });
	UInputAction* RestartAction = MakeButton({ EKeys::R });
	UInputAction* PauseAction = MakeButton({ EKeys::Escape, EKeys::P });
	const FKey OfferKeys[] = { EKeys::One, EKeys::Two, EKeys::Three };
	UInputAction* ChooseActions[KeeperUpgradeRules::Choices];
	for (int32 Index = 0; Index < KeeperUpgradeRules::Choices; ++Index)
	{
		ChooseActions[Index] = MakeButton({ OfferKeys[Index] });
	}

	if (const APlayerController* PlayerController = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem =
			ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(Mapping, 0);
		}
	}

	UEnhancedInputComponent* Enhanced = CastChecked<UEnhancedInputComponent>(Input);
	Enhanced->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AKeeperCharacter::Move);
	Enhanced->BindAction(LookAction, ETriggerEvent::Triggered, this, &AKeeperCharacter::Look);
	Enhanced->BindAction(JumpAction, ETriggerEvent::Started, static_cast<ACharacter*>(this), &ACharacter::Jump);
	Enhanced->BindAction(JumpAction, ETriggerEvent::Completed, static_cast<ACharacter*>(this), &ACharacter::StopJumping);
	Enhanced->BindAction(SprintAction, ETriggerEvent::Started, this, &AKeeperCharacter::StartSprint);
	Enhanced->BindAction(SprintAction, ETriggerEvent::Completed, this, &AKeeperCharacter::StopSprint);
	Enhanced->BindAction(UseAction, ETriggerEvent::Started, this, &AKeeperCharacter::PressUse);
	Enhanced->BindAction(UseAction, ETriggerEvent::Completed, this, &AKeeperCharacter::ReleaseUse);
	Enhanced->BindAction(FlashlightAction, ETriggerEvent::Started, this, &AKeeperCharacter::ToggleFlashlight);
	Enhanced->BindAction(FocusAction, ETriggerEvent::Started, this, &AKeeperCharacter::StartFocus);
	Enhanced->BindAction(FocusAction, ETriggerEvent::Completed, this, &AKeeperCharacter::StopFocus);
	Enhanced->BindAction(FireAction, ETriggerEvent::Started, this, &AKeeperCharacter::FireFlare);
	Enhanced->BindAction(GuideAction, ETriggerEvent::Started, this, &AKeeperCharacter::Guide);
	Enhanced->BindAction(RestartAction, ETriggerEvent::Started, this, &AKeeperCharacter::PlayAgain);
	Enhanced->BindAction(PauseAction, ETriggerEvent::Started, this, &AKeeperCharacter::Pause);
	for (int32 Index = 0; Index < KeeperUpgradeRules::Choices; ++Index)
	{
		Enhanced->BindAction(ChooseActions[Index], ETriggerEvent::Started, this, &AKeeperCharacter::ChooseUpgrade, Index);
	}
}

void AKeeperCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UpdateFocus();
	UpdateHold(DeltaSeconds);
	UpdateBreath(DeltaSeconds);
	UpdateHealth(DeltaSeconds);
	UpdateBattery(DeltaSeconds);
	UpdateBeam(DeltaSeconds);
	UpdatePistol(DeltaSeconds);
	Trauma = FMath::Max(0.f, Trauma - DeltaSeconds * 1.5f);
	KillFlash = FMath::Max(0.f, KillFlash - DeltaSeconds * 2.5f);
	if (Health > 0.f)
	{
		UpdateBody(DeltaSeconds);
	}
	else
	{
		Collapse(DeltaSeconds);
	}
	ReturnFromSea();
}

void AKeeperCharacter::Collapse(float DeltaSeconds)
{
	if (Fallen == 0.f)
	{
		SetFlashlight(false);
		Carry->SetVisibility(false, true);
		Pistol->SetVisibility(false);
		Camera->bUsePawnControlRotation = false;
		Camera->SetRelativeRotation(FRotator(GetControlRotation().Pitch, 0.f, 0.f));
	}
	// The knees give and the world tips over.
	Fallen = FMath::Min(1.f, Fallen + DeltaSeconds / 1.3f);
	const float Drop = Fallen * Fallen;
	Camera->SetRelativeLocation(FVector(0.f, 0.f, FMath::Lerp(KeeperMetrics::EyeHeight, -62.f, Drop)));
	Camera->SetRelativeRotation(FMath::RInterpTo(Camera->GetRelativeRotation(),
		FRotator(8.f, 0.f, 42.f), DeltaSeconds, 2.5f));
}

void AKeeperCharacter::AddResource(EKeeperResource Type, int32 Amount)
{
	Resources[static_cast<int32>(Type)] += Amount;
}

bool AKeeperCharacter::SpendResource(EKeeperResource Type, int32 Amount)
{
	int32& Stored = Resources[static_cast<int32>(Type)];
	if (Stored < Amount)
	{
		return false;
	}
	Stored -= Amount;
	return true;
}

void AKeeperCharacter::Hurt(float Damage, const FVector& From)
{
	AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (!State || !State->IsPlaying())
	{
		return;
	}
	// A blow throws the keeper off the wheel.
	if (Lamp.IsValid())
	{
		Lamp->Leave();
	}
	if (Has(EKeeperUpgrade::Oilskin))
	{
		Damage *= KeeperUpgradeRules::OilskinDamage;
	}
	Health = FMath::Max(0.f, Health - Damage);
	HurtFlash = 1.f;
	HurtFrom = From;
	AddTrauma(0.35f + Damage / 90.f);
	ReleaseUse();
	KeeperAudio::Play(this, TEXT("hurt"), 0.9f, FMath::FRandRange(0.94f, 1.06f));
	if (Health <= 0.f)
	{
		State->Lose(EKeeperLoss::Taken);
		GetCharacterMovement()->DisableMovement();
	}
}

bool AKeeperCharacter::IsFlashlightOn() const
{
	return FlashlightZone->bLit;
}

void AKeeperCharacter::SetFlashlight(bool bOn)
{
	const bool bCanLight = bOn && Battery > 0.f;
	FlashlightZone->bLit = bCanLight;
	Flashlight->SetVisibility(bCanLight);
	Spill->SetVisibility(bCanLight);
	if (Glass)
	{
		Glass->SetScalarParameterValue(TEXT("Glow"), bCanLight ? GlassGlow : 0.f);
	}
}

void AKeeperCharacter::SetLamp(AKeeperLampWheel* Wheel)
{
	if (Wheel)
	{
		StopFocus();
		ReleaseUse();
		bTorchWasOn = IsFlashlightOn();
		SetFlashlight(false);
		bWantsSprint = false;
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->DisableMovement();
		Lamp = Wheel;
	}
	else
	{
		Lamp = nullptr;
		SetFlashlight(bTorchWasOn);
		const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
		if (State && State->IsPlaying() && Health > 0.f)
		{
			GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		}
	}
	// One at a time: the torch's spill is hung from the hand and must stay as it is.
	for (UStaticMeshComponent* Held : { Torch.Get(), Hand.Get(), Pistol.Get() })
	{
		Held->SetVisibility(!Wheel);
	}
}

void AKeeperCharacter::Guide()
{
	if (Lamp.IsValid())
	{
		Lamp->Guide();
	}
}

void AKeeperCharacter::ToggleFlashlight()
{
	if (Lamp.IsValid())
	{
		return;
	}
	KeeperAudio::Play(this, TEXT("click"), 0.6f);
	bLitForFocus = false;
	SetFlashlight(!IsFlashlightOn());
}

void AKeeperCharacter::StartFocus()
{
	if (Health <= 0.f)
	{
		return;
	}
	if (Lamp.IsValid())
	{
		Lamp->SetBurning(true);
		return;
	}
	bWantsFocus = true;
	bLitForFocus = !IsFlashlightOn();
	KeeperAudio::Play(this, TEXT("click"), 0.6f, 1.35f);
	SetFlashlight(true);
}

void AKeeperCharacter::StopFocus()
{
	if (Lamp.IsValid())
	{
		Lamp->SetBurning(false);
		return;
	}
	bWantsFocus = false;
	if (bLitForFocus)
	{
		bLitForFocus = false;
		SetFlashlight(false);
	}
}

void AKeeperCharacter::UpdateBeam(float DeltaSeconds)
{
	const bool bBeam = IsFocusing();
	Focus = FMath::FInterpTo(Focus, bBeam ? 1.f : 0.f, DeltaSeconds, 14.f);
	const float Lens = Has(EKeeperUpgrade::WiderLens) ? KeeperUpgradeRules::LensWiden : 1.f;
	Flashlight->SetInnerConeAngle(FMath::Lerp(TorchInner, BeamInner, Focus) * Lens);
	Flashlight->SetOuterConeAngle(FMath::Lerp(TorchOuter, BeamOuter, Focus) * Lens);
	// The narrow beam only keeps off what it is actually on.
	FlashlightZone->HalfAngle = (bBeam ? BeamZoneAngle : TorchZoneAngle) * Lens;
	FlashlightZone->Radius = bBeam ? KeeperCombatRules::BeamRange : TorchZoneRadius;
	BurnFeedback = FMath::Max(0.f, BurnFeedback - DeltaSeconds * 6.f);

	const AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>();
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (!bBeam || !Mode || !State || !State->IsPlaying())
	{
		return;
	}
	const FVector Eye = Camera->GetComponentLocation();
	const FVector Aim = GetControlRotation().Vector();
	const float Cone = KeeperCombatRules::BeamSpread * Lens;
	const float Damage = KeeperCombatRules::BeamDamage * (Has(EKeeperUpgrade::HotFilament) ? KeeperUpgradeRules::FilamentDamage : 1.f);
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
		// Walls, rocks and the tower stop it.
		if (KeeperCombatRules::BeamHits(Eye, Aim, Low, High, Radius, KeeperCombatRules::BeamRange, Cone)
			&& !GetWorld()->LineTraceTestByObjectType(Eye, Creature->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic))
			&& Creature->Burn(Damage * DeltaSeconds, true))
		{
			BurnFeedback = 1.f;
		}
	}
}

bool AKeeperCharacter::IsSheltered() const
{
	return GetWorld()->GetSubsystem<UKeeperLightSubsystem>()->IsLit(GetActorLocation(), this);
}

void AKeeperCharacter::AddFlares(int32 Count)
{
	Flares = FMath::Min(FlareCapacity, Flares + Count);
}

void AKeeperCharacter::FireFlare()
{
	AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (Health <= 0.f || Reload > 0.f || !State || !State->IsPlaying() || Lamp.IsValid())
	{
		return;
	}
	if (Flares <= 0)
	{
		Reload = 0.4f;
		KeeperAudio::Play(this, TEXT("dry_fire"), 0.8f);
		State->Say(FString(), TEXT("No flares left."), 3.f);
		return;
	}

	const FVector Eye = Camera->GetComponentLocation();
	const FRotationMatrix View(GetControlRotation());
	const FVector Ahead = View.GetUnitAxis(EAxis::X);
	const FVector Right = View.GetUnitAxis(EAxis::Y);
	const FVector Up = View.GetUnitAxis(EAxis::Z);
	// Aim at what the crosshair is on, allowing for the drop on the way there.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(KeeperFire), false, this);
	FHitResult Hit;
	FVector Target = Eye + Ahead * 3000.f;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Eye, Target, ECC_Visibility, Params))
	{
		Target = Hit.ImpactPoint;
	}
	FVector From = Eye + Ahead * 55.f - Right * 14.f - Up * 12.f;
	// Against a wall the muzzle would be on the far side of it.
	if (GetWorld()->LineTraceTestByObjectType(Eye, From, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		From = Eye;
	}
	const float Flight = FVector::Dist(From, Target) / AKeeperFlare::Speed;
	Target.Z += 0.5f * FMath::Abs(GetWorld()->GetGravityZ()) * AKeeperFlare::GravityScale * Flight * Flight;

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (AKeeperFlare* Flare = GetWorld()->SpawnActor<AKeeperFlare>(From, (Target - From).Rotation(), Spawn))
	{
		Flare->Launch(Target - From);
		--Flares;
		++FlaresFired;
		Reload = ReloadSeconds;
		Kick = 1.f;
		AddTrauma(0.25f);
		KeeperAudio::Play(this, TEXT("flare_shot"), 0.9f, FMath::FRandRange(0.95f, 1.05f));
	}
}

void AKeeperCharacter::UpdatePistol(float DeltaSeconds)
{
	Reload = FMath::Max(0.f, Reload - DeltaSeconds);
	Kick = FMath::FInterpTo(Kick, 0.f, DeltaSeconds, 7.f);
	Muzzle->SetVisibility(Kick > 0.4f);
	Muzzle->SetIntensity(MuzzleCandelas * Kick);
	// Thrown up by the shot, and dipped out of the way while it is reloaded.
	const float Broken = Reload > 0.f ? FMath::Sin(PI * Reload / ReloadSeconds) : 0.f;
	const float Breathe = FMath::Sin(GetWorld()->GetTimeSeconds() * 1.7f + 1.f) * 0.3f;
	const float Dip = -FMath::Abs(FMath::Sin(StepPhase * PI)) * 1.6f * BobAmount;
	Pistol->SetRelativeLocation(PistolRest + FVector(-7.f * Kick, 0.f, Dip + Breathe - 6.f * Broken));
	Pistol->SetRelativeRotation(PistolTilt + FRotator(24.f * Kick - 11.f * Broken, 0.f, -14.f * Broken) + Sway);
}

void AKeeperCharacter::OfferUpgrade()
{
	++Owed;
	if (Offered.IsEmpty())
	{
		Offered = KeeperUpgradeRules::Offer(Upgrades, Luck);
	}
}

void AKeeperCharacter::ChooseUpgrade(int32 Index)
{
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (!Offered.IsValidIndex(Index) || !State || !State->IsPlaying())
	{
		return;
	}
	const EKeeperUpgrade Taken = Offered[Index];
	Upgrades |= 1u << static_cast<int32>(Taken);
	if (Taken == EKeeperUpgrade::FlareSatchel)
	{
		FlareCapacity += KeeperUpgradeRules::SatchelFlares;
		AddFlares(KeeperUpgradeRules::SatchelFlares);
	}
	Offered.Reset();
	if (--Owed > 0)
	{
		Offered = KeeperUpgradeRules::Offer(Upgrades, Luck);
	}
	KeeperAudio::Play(this, TEXT("upgrade"), 0.8f);
	UE_LOG(LogKeepersLight, Log, TEXT("Upgrade taken: %s"), KeeperUpgradeRules::Name(Taken));
}

void AKeeperCharacter::AddTrauma(float Amount)
{
	Trauma = FMath::Min(1.f, Trauma + Amount);
}

void AKeeperCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	if (const AKeeperLampWheel* Wheel = Lamp.Get())
	{
		Wheel->GetView(OutResult);
	}
	const float Shake = Trauma * Trauma;
	if (Shake > 0.f)
	{
		const float Time = GetWorld()->GetTimeSeconds();
		OutResult.Rotation.Pitch += FMath::PerlinNoise1D(Time * 31.f) * 4.f * Shake;
		OutResult.Rotation.Yaw += FMath::PerlinNoise1D(Time * 27.f + 3.f) * 4.f * Shake;
		OutResult.Rotation.Roll += FMath::PerlinNoise1D(Time * 23.f + 9.f) * 5.f * Shake;
	}
}

void AKeeperCharacter::UpdateBattery(float DeltaSeconds)
{
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (IsFlashlightOn())
	{
		const float Cells = Has(EKeeperUpgrade::SpareCells) ? KeeperUpgradeRules::CellsDrain : 1.f;
		const float Drain = (IsFocusing() ? KeeperCombatRules::BeamDrain : 1.f) * Cells;
		Battery = FMath::Max(0.f, Battery - Drain * DeltaSeconds * 100.f / BatterySeconds);
		// The beam stutters when the cell is nearly flat.
		const bool bStutter = Battery < 10.f && FMath::PerlinNoise1D(GetWorld()->GetTimeSeconds() * 14.f) > 0.25f;
		Flashlight->SetIntensity((bStutter ? 0.25f : 1.f) * FMath::Lerp(TorchCandelas, BeamCandelas, Focus));
		if (Battery <= 0.f)
		{
			SetFlashlight(false);
		}
		return;
	}

	if (State && !State->IsNight())
	{
		Battery = FMath::Min(100.f, Battery + DeltaSeconds * 100.f / DayRechargeSeconds);
		return;
	}
	const bool bAtGenerator = GetWorld()->GetSubsystem<UKeeperLightSubsystem>()->IsLitBy(GetActorLocation(),
		AKeeperGenerator::StaticClass());
	Battery = FMath::Min(100.f, Battery + DeltaSeconds * (bAtGenerator ? ChargeAtGenerator : ChargeResting));
}

void AKeeperCharacter::UpdateBreath(float DeltaSeconds)
{
	const bool bLegs = Has(EKeeperUpgrade::SeaLegs);
	const bool bRunning = bWantsSprint && !bWinded && GetVelocity().Size2D() > 50.f;
	if (bRunning)
	{
		Stamina = FMath::Max(0.f, Stamina - DeltaSeconds * 100.f / (SprintSeconds * (bLegs ? KeeperUpgradeRules::LegsBreath : 1.f)));
		RestDelay = 0.8f;
		bWinded = Stamina <= 0.f;
	}
	else if ((RestDelay -= DeltaSeconds) <= 0.f)
	{
		Stamina = FMath::Min(100.f, Stamina + DeltaSeconds * 100.f / RecoverSeconds);
		bWinded = bWinded && Stamina < SecondWind;
	}
	GetCharacterMovement()->MaxWalkSpeed = bWantsSprint && !bWinded
		? SprintSpeed * (bLegs ? KeeperUpgradeRules::LegsSpeed : 1.f) : WalkSpeed;
}

void AKeeperCharacter::UpdateHealth(float DeltaSeconds)
{
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (Health > 0.f && State)
	{
		if (!State->IsNight())
		{
			Health = FMath::Min(100.f, Health + DayHealing * DeltaSeconds);
		}
		else if (IsSheltered())
		{
			// A fire warms as well as guards.
			const bool bByFire = GetWorld()->GetSubsystem<UKeeperLightSubsystem>()->IsLitBy(GetActorLocation(), AKeeperLamp::StaticClass());
			Health = FMath::Min(100.f, Health + (bByFire ? FireHealing : LitHealing) * DeltaSeconds);
		}
	}
	HurtFlash = FMath::Max(0.f, HurtFlash - DeltaSeconds * 1.6f);

	const bool bFaint = State && State->IsPlaying() && Health < 50.f;
	const float Faint = bFaint ? FMath::GetMappedRangeValueClamped(FVector2D(50.f, 15.f), FVector2D(0.35f, 1.f), Health) : 0.f;
	KeeperAudio::Drive(Heartbeat, FMath::Max(Faint, Dread()), DeltaSeconds);
}

float AKeeperCharacter::Dread() const
{
	const AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>();
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (!Mode || !State || !State->IsPlaying())
	{
		return 0.f;
	}
	// The one that does not burn is felt even from inside a light.
	const float Hunted = Mode->GetStalker() ? Mode->GetStalker()->GetDread(GetActorLocation()) : 0.f;
	if (IsSheltered())
	{
		return Hunted;
	}
	float Nearest = TNumericLimits<float>::Max();
	for (const AKeeperCreature* Creature : Mode->GetCreatures())
	{
		if (IsValid(Creature))
		{
			Nearest = FMath::Min(Nearest, static_cast<float>(FVector::Dist2D(Creature->GetActorLocation(), GetActorLocation())));
		}
	}
	return FMath::Max(Hunted, FMath::GetMappedRangeValueClamped(FVector2D(900.f, 250.f), FVector2D(0.f, 0.8f), Nearest));
}

void AKeeperCharacter::UpdateBody(float DeltaSeconds)
{
	const float Speed = GetVelocity().Size2D();
	const bool bWalking = Speed > 40.f && GetCharacterMovement()->IsMovingOnGround();
	if (bWalking)
	{
		const float Before = StepPhase;
		StepPhase += Speed * DeltaSeconds / StrideLength;
		if (FMath::FloorToInt(StepPhase) != FMath::FloorToInt(Before))
		{
			const FString Name = FString::Printf(TEXT("step_%d"), FMath::RandRange(1, 5));
			KeeperAudio::Play(this, *Name, Speed > WalkSpeed + 50.f ? 0.5f : 0.3f, FMath::FRandRange(0.9f, 1.1f));
		}
	}
	BobAmount = FMath::FInterpTo(BobAmount, bWalking ? FMath::Min(1.6f, Speed / WalkSpeed) : 0.f, DeltaSeconds, 8.f);

	const float Swing = FMath::Sin(StepPhase * PI);
	const float Dip = -FMath::Abs(Swing);
	const float Shudder = HurtFlash * HurtFlash;
	const float Time = GetWorld()->GetTimeSeconds();
	Camera->SetRelativeLocation(FVector(0.f,
		Swing * 1.6f * BobAmount + FMath::PerlinNoise1D(Time * 23.f) * 5.f * Shudder,
		KeeperMetrics::EyeHeight + (Dip + 0.5f) * 3.5f * BobAmount + FMath::PerlinNoise1D(Time * 29.f + 7.f) * 5.f * Shudder));

	// The hand lags a little behind the head and swings with each step.
	const FRotator View = GetControlRotation();
	const FRotator Turn = (View - LastView).GetNormalized();
	LastView = View;
	const FRotator Wanted(FMath::Clamp(-Turn.Pitch * 1.5f, -6.f, 6.f), FMath::Clamp(-Turn.Yaw * 1.5f, -7.f, 7.f), 0.f);
	Sway = FMath::RInterpTo(Sway, Wanted, DeltaSeconds, 7.f);
	const float Breathe = FMath::Sin(Time * 1.7f) * 0.35f;
	Carry->SetRelativeLocation(CarryRest + FVector(0.f, Swing * 1.4f * BobAmount, Dip * 1.8f * BobAmount + Breathe));
	Carry->SetRelativeRotation(CarryTilt + Sway);

	const bool bSprinting = Speed > WalkSpeed + 50.f;
	const float Fov = FKeeperSettings::Get().FieldOfView + (bSprinting ? 7.f : 0.f);
	Camera->SetFieldOfView(FMath::FInterpTo(Camera->FieldOfView, Fov, DeltaSeconds, 6.f));
}

void AKeeperCharacter::UpdateFocus()
{
	if (Lamp.IsValid())
	{
		Focused = nullptr;
		return;
	}
	const FVector Start = Camera->GetComponentLocation();
	const FVector Direction = GetControlRotation().Vector();

	FCollisionQueryParams Params(SCENE_QUERY_STAT(KeeperFocus), false, this);
	FHitResult Hit;
	const bool bHit = GetWorld()->SweepSingleByChannel(Hit, Start, Start + Direction * InteractReach,
		FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(22.f), Params);

	AActor* Actor = bHit ? Hit.GetActor() : nullptr;
	Focused = (Actor && Actor->Implements<UKeeperInteractable>()) ? Actor : nullptr;
}

void AKeeperCharacter::UseFocused()
{
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (!State || !State->IsPlaying())
	{
		return;
	}
	if (IKeeperInteractable* Target = Cast<IKeeperInteractable>(Focused.Get()))
	{
		Target->Interact(*this);
	}
}

void AKeeperCharacter::PressUse()
{
	if (Lamp.IsValid())
	{
		Lamp->Leave();
		return;
	}
	const IKeeperInteractable* Target = Cast<IKeeperInteractable>(Focused.Get());
	if (!Target)
	{
		return;
	}
	if (Target->GetHoldSeconds(*this) > 0.f)
	{
		Holding = Focused;
		// Having had to turn and fight does not undo the work.
		const bool bResume = BrokenOff == Focused && GetWorld()->GetTimeSeconds() - BrokenOffAt < ResumeSeconds;
		HeldFor = bResume ? BrokenOffHeld : 0.f;
	}
	else
	{
		UseFocused();
	}
}

void AKeeperCharacter::ReleaseUse()
{
	if (Holding.IsValid())
	{
		BrokenOff = Holding;
		BrokenOffHeld = HeldFor;
		BrokenOffAt = GetWorld()->GetTimeSeconds();
	}
	Holding = nullptr;
	HeldFor = 0.f;
}

float AKeeperCharacter::GetHoldProgress() const
{
	const IKeeperInteractable* Target = Cast<IKeeperInteractable>(Holding.Get());
	const float Needed = Target ? Target->GetHoldSeconds(*this) : 0.f;
	return Needed > 0.f ? FMath::Min(1.f, HeldFor / Needed) : 0.f;
}

void AKeeperCharacter::UpdateHold(float DeltaSeconds)
{
	if (!Holding.IsValid())
	{
		return;
	}
	if (Holding != Focused)
	{
		ReleaseUse();
		return;
	}
	// Tool noise while the hands are busy.
	if (HeldFor == 0.f || FMath::FloorToInt(HeldFor / 0.8f) != FMath::FloorToInt((HeldFor + DeltaSeconds) / 0.8f))
	{
		KeeperAudio::Play(this, TEXT("click"), 0.5f, FMath::FRandRange(0.5f, 0.8f));
	}
	HeldFor += DeltaSeconds;
	if (GetHoldProgress() >= 1.f)
	{
		ReleaseUse();
		BrokenOff = nullptr;
		UseFocused();
	}
}

void AKeeperCharacter::Move(const FInputActionValue& Value)
{
	if (Lamp.IsValid())
	{
		return;
	}
	const FVector2D Axis = Value.Get<FVector2D>();
	const FRotator Yaw(0.f, GetControlRotation().Yaw, 0.f);
	AddMovementInput(Yaw.Vector(), Axis.Y);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), Axis.X);
}

void AKeeperCharacter::Look(const FInputActionValue& Value)
{
	const FKeeperSettings& Settings = FKeeperSettings::Get();
	const FVector2D Axis = Value.Get<FVector2D>() * 0.45f * Settings.Sensitivity;
	if (Lamp.IsValid())
	{
		Lamp->Turn(FVector2D(Axis.X, Settings.bInvertY ? -Axis.Y : Axis.Y));
		return;
	}
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(Settings.bInvertY ? Axis.Y : -Axis.Y);
}

void AKeeperCharacter::Rest()
{
	Health = 100.f;
	Battery = 100.f;
	Stamina = 100.f;
	bWinded = false;
}

void AKeeperCharacter::PlayAgain()
{
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (State && State->HasStarted() && !State->IsPlaying())
	{
		UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)), true, TEXT("NoMenu"));
	}
}

void AKeeperCharacter::Pause()
{
	if (const APlayerController* PlayerController = Cast<APlayerController>(GetController()))
	{
		if (AKeeperHUD* Hud = Cast<AKeeperHUD>(PlayerController->GetHUD()))
		{
			Hud->OpenPauseMenu();
		}
	}
}

void AKeeperCharacter::ReturnFromSea()
{
	// The sea has no floor; anyone who gets past the shore is put back.
	if (GetActorLocation().Z < KeeperMetrics::SeaDepth)
	{
		TeleportTo(StartLocation, GetActorRotation());
		GetCharacterMovement()->StopMovementImmediately();
	}
}

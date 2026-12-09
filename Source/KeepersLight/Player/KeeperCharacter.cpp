#include "Player/KeeperCharacter.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SpotLightComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Game/KeeperGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "KeepersLight.h"
#include "World/KeeperInteractable.h"
#include "World/KeeperLightSource.h"

namespace
{
	constexpr float WalkSpeed = 450.f;
	constexpr float SprintSpeed = 700.f;
	constexpr float InteractReach = 320.f;
	constexpr float BatterySeconds = 60.f;
	constexpr float DayRechargeSeconds = 30.f;
	constexpr float HealthRegenPerSecond = 4.f;
	constexpr float SeaDepth = -60.f;
}

AKeeperCharacter::AKeeperCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(34.f, 90.f);
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	GetCharacterMovement()->JumpZVelocity = 380.f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.f, 0.f, 68.f));
	Camera->bUsePawnControlRotation = true;

	Flashlight = CreateDefaultSubobject<USpotLightComponent>(TEXT("Flashlight"));
	Flashlight->SetupAttachment(Camera);
	Flashlight->SetRelativeLocation(FVector(10.f, 14.f, -12.f));
	Flashlight->IntensityUnits = ELightUnits::Candelas;
	Flashlight->Intensity = 220.f;
	Flashlight->AttenuationRadius = 2500.f;
	Flashlight->InnerConeAngle = 12.f;
	Flashlight->OuterConeAngle = 24.f;
	Flashlight->LightColor = FColor(255, 244, 224);
	Flashlight->SetVisibility(false);

	FlashlightZone = CreateDefaultSubobject<UKeeperLightSource>(TEXT("FlashlightZone"));
	FlashlightZone->SetupAttachment(Camera);
	FlashlightZone->Radius = 1100.f;
	FlashlightZone->HalfAngle = 22.f;
}

void AKeeperCharacter::BeginPlay()
{
	Super::BeginPlay();
	StartLocation = GetActorLocation();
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

	auto MakeButton = [this, &MakeAction](FKey Key)
	{
		UInputAction* Action = MakeAction(EInputActionValueType::Boolean);
		Mapping->MapKey(Action, Key);
		return Action;
	};
	UInputAction* JumpAction = MakeButton(EKeys::SpaceBar);
	UInputAction* SprintAction = MakeButton(EKeys::LeftShift);
	UInputAction* InteractAction = MakeButton(EKeys::E);
	UInputAction* FlashlightAction = MakeButton(EKeys::F);
	UInputAction* RestartAction = MakeButton(EKeys::R);
	UInputAction* QuitAction = MakeButton(EKeys::Escape);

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
	Enhanced->BindAction(InteractAction, ETriggerEvent::Started, this, &AKeeperCharacter::UseFocused);
	Enhanced->BindAction(FlashlightAction, ETriggerEvent::Started, this, &AKeeperCharacter::ToggleFlashlight);
	Enhanced->BindAction(RestartAction, ETriggerEvent::Started, this, &AKeeperCharacter::Restart);
	Enhanced->BindAction(QuitAction, ETriggerEvent::Started, this, &AKeeperCharacter::Quit);
}

void AKeeperCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UpdateFocus();
	UpdateBattery(DeltaSeconds);
	ReturnFromSea();

	const UKeeperLightSubsystem* Lights = GetWorld()->GetSubsystem<UKeeperLightSubsystem>();
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (Health > 0.f && State && (!State->IsNight() || Lights->IsLit(GetActorLocation())))
	{
		Health = FMath::Min(100.f, Health + HealthRegenPerSecond * DeltaSeconds);
	}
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

void AKeeperCharacter::Hurt(float Damage)
{
	AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (!State || !State->IsPlaying())
	{
		return;
	}
	Health = FMath::Max(0.f, Health - Damage);
	if (Health <= 0.f)
	{
		State->Lose();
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
}

void AKeeperCharacter::ToggleFlashlight()
{
	SetFlashlight(!IsFlashlightOn());
}

void AKeeperCharacter::UpdateBattery(float DeltaSeconds)
{
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (IsFlashlightOn())
	{
		Battery = FMath::Max(0.f, Battery - DeltaSeconds * 100.f / BatterySeconds);
		if (Battery <= 0.f)
		{
			SetFlashlight(false);
		}
	}
	else if (State && !State->IsNight())
	{
		Battery = FMath::Min(100.f, Battery + DeltaSeconds * 100.f / DayRechargeSeconds);
	}
}

void AKeeperCharacter::UpdateFocus()
{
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

void AKeeperCharacter::Move(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	const FRotator Yaw(0.f, GetControlRotation().Yaw, 0.f);
	AddMovementInput(Yaw.Vector(), Axis.Y);
	AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), Axis.X);
}

void AKeeperCharacter::Look(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	AddControllerYawInput(Axis.X * 0.5f);
	AddControllerPitchInput(-Axis.Y * 0.5f);
}

void AKeeperCharacter::StartSprint()
{
	GetCharacterMovement()->MaxWalkSpeed = SprintSpeed;
}

void AKeeperCharacter::StopSprint()
{
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
}

void AKeeperCharacter::Restart()
{
	const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (State && !State->IsPlaying())
	{
		UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
	}
}

void AKeeperCharacter::Quit()
{
	UE_LOG(LogKeepersLight, Log, TEXT("Quit requested from the keyboard"));
	UKismetSystemLibrary::QuitGame(this, Cast<APlayerController>(GetController()), EQuitPreference::Quit, false);
}

void AKeeperCharacter::ReturnFromSea()
{
	// The sea has no floor; anyone who gets past the shore is put back.
	if (GetActorLocation().Z < SeaDepth)
	{
		TeleportTo(StartLocation, GetActorRotation());
		GetCharacterMovement()->StopMovementImmediately();
	}
}

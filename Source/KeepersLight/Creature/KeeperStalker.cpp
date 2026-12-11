#include "Creature/KeeperStalker.h"

#include "Animation/AnimSequence.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Creature/KeeperCreature.h"
#include "Engine/SkeletalMesh.h"
#include "Game/KeeperGameMode.h"
#include "Game/KeeperGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "KeeperMetrics.h"
#include "KeepersLight.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/KeeperCharacter.h"
#include "Player/KeeperSettings.h"
#include "Rules/KeeperNight.h"
#include "Rules/KeeperStalkerRules.h"
#include "UObject/ConstructorHelpers.h"
#include "World/KeeperAudio.h"
#include "World/KeeperLightSource.h"

// The build is a unity build, so every name in here says whose it is.
namespace
{
	constexpr float StalkerRadius = 44.f;
	constexpr float StalkerHalfHeight = 130.f;
	constexpr float StalkerMeshHeight = -132.f;
	/** A third taller than the drowned, and gaunt with it. */
	const FVector StalkerShape(1.2f, 1.2f, 1.42f);
	const FLinearColor StalkerStare(0.82f, 0.9f, 1.f);
	constexpr float StalkerStareGlow = 30.f;
	constexpr float StalkerRiseSeconds = 3.5f;
	constexpr float StalkerRiseDepth = 270.f;
	constexpr float StalkerShore = 3600.f;
	/** How near it has to be to start a blow, and how much further the blow still lands. */
	constexpr float StalkerReach = 175.f;
	constexpr float StalkerFollow = 55.f;
	/** The keeper can still step back, or turn the light on it. */
	constexpr float StalkerWindUp = 0.55f;
	constexpr float StalkerLinger = 0.3f;
	/** Held this long after the light leaves, so the edge of a swaying beam does not make it stutter. */
	constexpr float StalkerThaw = 0.12f;
	constexpr float StalkerStride = 135.f;
	/** Ground speed at which the walk clip plays at its own pace on legs this long. */
	constexpr float StalkerClipSpeed = 222.f;
	constexpr float StalkerLeaveSpeed = 260.f;
	constexpr float StalkerLeaveSeconds = 20.f;
	constexpr float StalkerSinkSeconds = 2.f;
	/** Walking, but not this far from one spot in this long, it is stuck whatever the reason. */
	constexpr float StalkerPatchSize = 250.f;
	constexpr float StalkerPatchSeconds = 10.f;
	const FVector StalkerParked(0.f, 0.f, 6000.f);

	const TCHAR* StalkerWarning(int32 Night)
	{
		switch (Night)
		{
		case 1: return TEXT("There's one that doesn't burn, Keeper. Keep your light on it.");
		case 2: return TEXT("It's out of the water again, the one that won't burn. Don't give it the dark.");
		default: return TEXT("...it's back, Keeper... it only moves when you can't see it...");
		}
	}
}

AKeeperStalker::AKeeperStalker()
{
	PrimaryActorTick.bCanEverTick = true;

	GetCapsuleComponent()->InitCapsuleSize(StalkerRadius, StalkerHalfHeight);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bRunPhysicsWithNoController = true;
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.f, 240.f, 0.f);
	bUseControllerRotationYaw = false;

	static ConstructorHelpers::FObjectFinder<USkeletalMesh> Figure(TEXT("/Game/KeepersLight/Art/Creature/SK_Drowned.SK_Drowned"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Idle(TEXT("/Game/KeepersLight/Art/Creature/A_Drowned_Idle.A_Drowned_Idle"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Walk(TEXT("/Game/KeepersLight/Art/Creature/A_Drowned_Walk.A_Drowned_Walk"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> Attack(TEXT("/Game/KeepersLight/Art/Creature/A_Drowned_Attack.A_Drowned_Attack"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Skin(TEXT("/Game/KeepersLight/Art/Materials/M_Soaked.M_Soaked"));
	IdleClip = Idle.Object;
	WalkClip = Walk.Object;
	AttackClip = Attack.Object;
	SkinMaterial = Skin.Object;

	GetMesh()->SetSkeletalMeshAsset(Figure.Object);
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, StalkerMeshHeight));
	GetMesh()->SetRelativeScale3D(StalkerShape);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AKeeperStalker::BeginPlay()
{
	Super::BeginPlay();
	Side = FMath::RandBool() ? 1.f : -1.f;

	const int32 Skin = GetMesh()->GetMaterialIndex(TEXT("DrownedSkin"));
	if (Skin != INDEX_NONE && SkinMaterial)
	{
		GetMesh()->SetMaterial(Skin, SkinMaterial);
	}
	const int32 Stare = GetMesh()->GetMaterialIndex(TEXT("DrownedEyes"));
	if (Stare != INDEX_NONE)
	{
		Eyes = GetMesh()->CreateAndSetMaterialInstanceDynamic(Stare);
		Eyes->SetVectorParameterValue(TEXT("Color"), StalkerStare);
		Eyes->SetScalarParameterValue(TEXT("Glow"), StalkerStareGlow);
	}
	Drag = KeeperAudio::Loop(RootComponent, TEXT("stalker_loop"), 3200.f);
	// Not a loop: kept as a component so that a light can cut a footfall short.
	Footfall = KeeperAudio::Loop(RootComponent, TEXT("stalker_step"), 3800.f);
	Withdraw();
}

float AKeeperStalker::GetDread(const FVector& From) const
{
	if (!IsAbroad())
	{
		return 0.f;
	}
	const float Near = FMath::GetMappedRangeValueClamped(FVector2D(1800.f, 350.f), FVector2D(0.f, 1.f),
		static_cast<float>(FVector::Dist2D(From, GetActorLocation())));
	// Held, it can be borne.
	return bFrozen ? Near * 0.5f : Near;
}

void AKeeperStalker::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>();
	AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	AKeeperCharacter* Keeper = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!Mode || !State || !Keeper)
	{
		return;
	}
	if (!Mode->bStalker)
	{
		if (Where != EWhere::Away)
		{
			Withdraw();
		}
		return;
	}
	if (Where == EWhere::Vanishing)
	{
		if ((VanishIn -= DeltaSeconds) <= 0.f)
		{
			KeeperAudio::PlayAt(this, TEXT("stalker_step"), GetActorLocation(), 1.f, 0.6f, 5000.f);
			Withdraw();
		}
		return;
	}

	// Dawn, or the run is won: back where it came from.
	if (State->GetOutcome() == EKeeperOutcome::Won || (State->IsPlaying() && !State->IsNight()))
	{
		Night = 0;
		ReturnIn = -1.f;
		if (Where == EWhere::Leaving)
		{
			Depart(DeltaSeconds);
		}
		else if (Where != EWhere::Away)
		{
			Leave();
		}
		return;
	}
	if (!State->IsPlaying())
	{
		// The keeper is down. It stands where it is and makes no sound.
		if (Where != EWhere::Away)
		{
			Quiet();
			if (!bFrozen)
			{
				Animate(IdleClip, 0.6f);
			}
		}
		return;
	}

	const int32 Tonight = State->GetClock().DayNumber;
	if (Night != Tonight)
	{
		Withdraw();
		Night = Tonight;
		bCame = false;
		ReturnIn = -1.f;
	}
	if (Where == EWhere::Away)
	{
		Await(DeltaSeconds, *State, *Keeper);
		return;
	}

	// Coming up or going under it moves nowhere, so no light needs to stop it, and none leaves it half out.
	if (Where == EWhere::Rising)
	{
		Rise(DeltaSeconds);
		return;
	}
	if (Where == EWhere::Sinking)
	{
		Submerge(DeltaSeconds);
		return;
	}

	bool bByTorch = false;
	Thaw = IsCaught(bByTorch) ? StalkerThaw : FMath::Max(0.f, Thaw - DeltaSeconds);
	SetFrozen(Thaw > 0.f);
	// A fire or a lamp left standing would hold it at the edge of its light all night.
	Held = bFrozen && !bByTorch ? Held + DeltaSeconds : 0.f;
	if (Held > KeeperStalkerRules::Patience)
	{
		Sink();
		return;
	}
	if (bFrozen)
	{
		return;
	}
	if (GetActorLocation().Z < KeeperMetrics::SeaDepth)
	{
		SetActorLocation(GetActorLocation().GetSafeNormal2D() * StalkerShore + FVector(0.f, 0.f, 260.f));
		GetCharacterMovement()->StopMovementImmediately();
		return;
	}
	switch (Where)
	{
	case EWhere::Walking:
		Stalk(DeltaSeconds, *Keeper);
		break;
	case EWhere::Striking:
		Strike(DeltaSeconds, *Keeper);
		break;
	default:
		break;
	}
}

void AKeeperStalker::Await(float DeltaSeconds, AKeeperGameState& State, const AKeeperCharacter& Keeper)
{
	if (!bCame)
	{
		const float Alpha = State.GetClock().PhaseAlpha();
		const float Due = KeeperStalkerRules::ArrivesAt(Night);
		// It waits a little for whoever is talking, so the warning is not lost under another.
		if (Alpha >= Due && (State.GetSpeechLeft() <= 0.f || Alpha >= Due + 0.05f))
		{
			bCame = true;
			State.Say(TEXT("HARBOUR"), StalkerWarning(Night), 9.f);
			Emerge(Keeper);
		}
	}
	else if (ReturnIn >= 0.f && (ReturnIn -= DeltaSeconds) <= 0.f)
	{
		ReturnIn = -1.f;
		Emerge(Keeper);
	}
}

void AKeeperStalker::Emerge(const AKeeperCharacter& Keeper)
{
	const UKeeperLightSubsystem& Lights = *GetWorld()->GetSubsystem<UKeeperLightSubsystem>();
	const FVector Look = Keeper.GetControlRotation().Vector().GetSafeNormal2D();
	FVector Best = -Look * 3000.f + FVector(0.f, 0.f, 120.f);
	float BestScore = -MAX_flt;
	for (int32 Try = 0; Try < 24; ++Try)
	{
		const FVector Out = FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector();
		// Walk in from the water to the first ground there is.
		for (float Radius = StalkerShore; Radius > 2200.f; Radius -= 150.f)
		{
			const FVector At = Out * Radius;
			FHitResult Hit;
			if (!GetWorld()->LineTraceSingleByObjectType(Hit, FVector(At.X, At.Y, 2000.f),
				FVector(At.X, At.Y, KeeperMetrics::SeaDepth), FCollisionObjectQueryParams(ECC_WorldStatic)))
			{
				continue;
			}
			const FVector Away = Hit.Location - Keeper.GetActorLocation();
			const float Distance = static_cast<float>(Away.Size2D());
			// Well off but not right across the island, behind the keeper and unlit; never up on a rock.
			const float Score = FMath::Min(1.f, Distance / 2500.f) * 2.f - FMath::Max(0.f, Distance - 3800.f) / 1200.f
				+ (1.f - static_cast<float>(Look.Dot(Away.GetSafeNormal2D()))) * 0.5f + FMath::FRandRange(0.f, 0.4f)
				- (Lights.IsLit(Hit.Location + FVector(0.f, 0.f, StalkerHalfHeight), &Keeper) ? 10.f : 0.f)
				- (Hit.Location.Z > 300.f ? 10.f : 0.f);
			if (Score > BestScore)
			{
				BestScore = Score;
				Best = Hit.Location;
			}
			break;
		}
	}

	ComeUp(Best, (Keeper.GetActorLocation() - Best).Rotation().Yaw);
	Where = EWhere::Rising;
	Rising = StalkerRiseSeconds;
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, StalkerMeshHeight - StalkerRiseDepth));
	Animate(IdleClip, 0.6f);
	UE_LOG(LogKeepersLight, Log, TEXT("The one that does not burn comes out of the sea on night %d, %.0f cm from the keeper"),
		Night, FVector::Dist2D(Best, Keeper.GetActorLocation()));
}

void AKeeperStalker::ComeUp(const FVector& Ground, float Yaw)
{
	SetFrozen(false);
	Thaw = 0.f;
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	const FVector At = Ground + FVector(0.f, 0.f, StalkerHalfHeight + 3.f);
	const FRotator Facing(0.f, Yaw, 0.f);
	// Shoves clear of whatever stands there, if it can.
	if (!TeleportTo(At, Facing))
	{
		SetActorLocationAndRotation(At, Facing, false, nullptr, ETeleportType::TeleportPhysics);
	}
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, StalkerMeshHeight));
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Playing = nullptr;
	Stride = StalkerStride;
	Last = GetActorLocation();
	Checked = 0.f;
	Stuck = 0;
	Patch = Last;
	OnPatch = 0.f;
	Held = 0.f;
}

void AKeeperStalker::StandAt(const FVector& Ground, float Yaw)
{
	if (const AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>())
	{
		Night = State->GetClock().DayNumber;
	}
	bCame = true;
	ReturnIn = -1.f;
	ComeUp(Ground, Yaw);
	Where = EWhere::Walking;
	Animate(WalkClip, 1.f);
	GetMesh()->SetPosition(WalkClip ? WalkClip->GetPlayLength() * 0.3f : 0.f);
}

void AKeeperStalker::Withdraw()
{
	SetFrozen(false);
	Where = EWhere::Away;
	Thaw = 0.f;
	StrikeIn = 0.f;
	Quiet();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	SetActorEnableCollision(false);
	SetActorHiddenInGame(true);
	SetActorLocation(StalkerParked, false, nullptr, ETeleportType::TeleportPhysics);
}

void AKeeperStalker::Leave()
{
	// Not yet out of the water, or already going under: it is simply gone.
	if (Where == EWhere::Rising || Where == EWhere::Sinking)
	{
		Withdraw();
		return;
	}
	SetFrozen(false);
	Quiet();
	Where = EWhere::Leaving;
	LeftFor = 0.f;
	StrikeIn = 0.f;
}

void AKeeperStalker::Depart(float DeltaSeconds)
{
	LeftFor += DeltaSeconds;
	if (GetActorLocation().Z < KeeperMetrics::SeaDepth || LeftFor > StalkerLeaveSeconds)
	{
		Withdraw();
		return;
	}
	GetCharacterMovement()->MaxWalkSpeed = StalkerLeaveSpeed;
	AddMovementInput(Steer(GetActorLocation().GetSafeNormal2D(), nullptr), 1.f);
	Animate(WalkClip, StalkerLeaveSpeed / StalkerClipSpeed);
}

bool AKeeperStalker::IsCaught(bool& bByTorch) const
{
	const UKeeperLightSubsystem& Lights = *GetWorld()->GetSubsystem<UKeeperLightSubsystem>();
	const APawn* Keeper = UGameplayStatics::GetPlayerPawn(this, 0);
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(KeeperStalkerLit), false, this);
	bool bCaught = false;
	bByTorch = false;
	// Head, chest and knees: a beam anywhere on it will do.
	for (const float Share : { 0.7f, 0.15f, -0.55f })
	{
		const FVector Point = GetActorLocation() + FVector(0.f, 0.f, Half * Share);
		// Lamps, fires and flares reach all round, as they do for the drowned.
		bCaught |= Lights.IsLit(Point, Keeper);
		// The torch has to see it, not just point at it through a wall.
		if (Keeper && Lights.IsLitBy(Point, Keeper->GetClass())
			&& !GetWorld()->LineTraceTestByObjectType(Keeper->GetActorLocation() + FVector(0.f, 0.f, KeeperMetrics::EyeHeight),
				Point, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			bByTorch = true;
			return true;
		}
	}
	return bCaught;
}

void AKeeperStalker::Sink()
{
	Where = EWhere::Sinking;
	Sunk = 0.f;
	Held = 0.f;
	StrikeIn = 0.f;
	Quiet();
	// Held, it goes down as the statue it is; stuck, it first stops walking.
	if (!bFrozen)
	{
		ConsumeMovementInputVector();
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->DisableMovement();
		Animate(IdleClip, 0.6f);
	}
	KeeperAudio::PlayAt(this, TEXT("stalker_step"), GetActorLocation(), 1.f, 0.6f, 5000.f);
	UE_LOG(LogKeepersLight, Log, TEXT("The one that does not burn goes back under"));
}

void AKeeperStalker::Submerge(float DeltaSeconds)
{
	Sunk += DeltaSeconds;
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f,
		StalkerMeshHeight - StalkerRiseDepth * FMath::Min(1.f, Sunk / StalkerSinkSeconds)));
	if (Sunk >= StalkerSinkSeconds)
	{
		Withdraw();
		ReturnIn = FMath::FRandRange(KeeperStalkerRules::AwaySoonest, KeeperStalkerRules::AwayLatest);
	}
}

void AKeeperStalker::SetFrozen(bool bHeld)
{
	if (bHeld == bFrozen)
	{
		return;
	}
	bFrozen = bHeld;
	GetMesh()->bPauseAnims = bHeld;
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (bHeld)
	{
		ConsumeMovementInputVector();
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
		if (Footfall)
		{
			Footfall->Stop();
		}
	}
	else
	{
		Movement->SetMovementMode(MOVE_Walking);
		Last = GetActorLocation();
		Checked = 0.f;
	}
	if (Drag)
	{
		Drag->SetPaused(bHeld);
	}
}

void AKeeperStalker::Rise(float DeltaSeconds)
{
	Rising = FMath::Max(0.f, Rising - DeltaSeconds);
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, StalkerMeshHeight - StalkerRiseDepth * Rising / StalkerRiseSeconds));
	Animate(IdleClip, 0.6f);
	if (Rising <= 0.f)
	{
		Where = EWhere::Walking;
	}
}

bool AKeeperStalker::Reaches(const AKeeperCharacter& Keeper, float Range) const
{
	const FVector To = Keeper.GetActorLocation() - GetActorLocation();
	return To.Size2D() <= Range && FMath::Abs(To.Z) < 220.f
		&& !GetWorld()->LineTraceTestByObjectType(GetActorLocation(), Keeper.GetActorLocation(),
			FCollisionObjectQueryParams(ECC_WorldStatic));
}

void AKeeperStalker::Stalk(float DeltaSeconds, AKeeperCharacter& Keeper)
{
	if (Reaches(Keeper, StalkerReach))
	{
		Swing();
		return;
	}
	const float Speed = KeeperStalkerRules::Speed(Night)
		* KeeperNightRules::Difficulty(FKeeperSettings::Get().Difficulty).Speed;
	GetCharacterMovement()->MaxWalkSpeed = Speed;
	if (!Unstick(DeltaSeconds, Keeper, Speed))
	{
		return;
	}
	AddMovementInput(Steer((Keeper.GetActorLocation() - GetActorLocation()).GetSafeNormal2D(), &Keeper), 1.f);
	Animate(WalkClip, Speed / StalkerClipSpeed);
	Sound(DeltaSeconds);
}

bool AKeeperStalker::Unstick(float DeltaSeconds, const AKeeperCharacter& Keeper, float Speed)
{
	if (FVector::Dist2D(GetActorLocation(), Patch) > StalkerPatchSize)
	{
		Patch = GetActorLocation();
		OnPatch = 0.f;
	}
	else if ((OnPatch += DeltaSeconds) > StalkerPatchSeconds)
	{
		Sink();
		return false;
	}

	constexpr float Every = 1.5f;
	if ((Checked += DeltaSeconds) < Every)
	{
		return true;
	}
	Checked = 0.f;
	const bool bNowhere = FVector::Dist2D(GetActorLocation(), Last) < Speed * Every * 0.35f;
	Last = GetActorLocation();
	if (!bNowhere)
	{
		Stuck = 0;
		return true;
	}
	Side = -Side;
	const FVector Eyes3D = Keeper.GetActorLocation() + FVector(0.f, 0.f, KeeperMetrics::EyeHeight);
	const bool bSeen = Keeper.GetControlRotation().Vector().Dot((GetActorLocation() - Eyes3D).GetSafeNormal()) > 0.4f
		&& !GetWorld()->LineTraceTestByObjectType(Eyes3D, GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic));
	if (++Stuck >= 4 && !bSeen)
	{
		const FVector Closer = (Keeper.GetActorLocation() - GetActorLocation()).GetSafeNormal2D() * 320.f;
		TeleportTo(GetActorLocation() + Closer + FVector(0.f, 0.f, 60.f), GetActorRotation());
		Stuck = 0;
	}
	return true;
}

FVector AKeeperStalker::Steer(const FVector& Goal, const AActor* Prey)
{
	const FVector Here = GetActorLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(KeeperStalkerSteer), false, this);
	Params.AddIgnoredActor(Prey);
	// Shorter than the body so the sweep does not catch the ground.
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(StalkerRadius + 2.f, 75.f);
	for (const float Turn : { 0.f, 35.f, 70.f, 105.f, -35.f, -70.f, -105.f, 140.f, -140.f })
	{
		const FVector Candidate = Goal.RotateAngleAxis(Turn * Side, FVector::UpVector);
		FHitResult Hit;
		if (GetWorld()->SweepSingleByChannel(Hit, Here, Here + Candidate * 160.f, FQuat::Identity, ECC_Pawn, Shape, Params)
			&& Hit.ImpactNormal.Z < GetCharacterMovement()->GetWalkableFloorZ()
			&& !Cast<AKeeperCreature>(Hit.GetActor()))
		{
			continue;
		}
		if (Turn < 0.f)
		{
			Side = -Side;
		}
		return Candidate;
	}
	// Hemmed in: it leans on whatever it is rather than stop.
	return Goal;
}

void AKeeperStalker::Swing()
{
	Where = EWhere::Striking;
	StrikeIn = StalkerWindUp;
	GetCharacterMovement()->StopMovementImmediately();
	Playing = nullptr;
	Animate(AttackClip, 0.9f);
	if (Drag)
	{
		Drag->Stop();
	}
	KeeperAudio::PlayAt(this, TEXT("creature_attack"), GetActorLocation(), 1.f, 0.5f, 2800.f);
}

void AKeeperStalker::Strike(float DeltaSeconds, AKeeperCharacter& Keeper)
{
	const FRotator Facing(0.f, (Keeper.GetActorLocation() - GetActorLocation()).Rotation().Yaw, 0.f);
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), Facing, DeltaSeconds, 8.f));
	if ((StrikeIn -= DeltaSeconds) > 0.f)
	{
		return;
	}
	if (!Reaches(Keeper, StalkerReach + StalkerFollow))
	{
		Where = EWhere::Walking;
		Playing = nullptr;
		return;
	}
	Where = EWhere::Vanishing;
	VanishIn = StalkerLinger;
	++Blows;
	ReturnIn = KeeperStalkerRules::Returns(Night)
		? FMath::FRandRange(KeeperStalkerRules::ReturnSoonest, KeeperStalkerRules::ReturnLatest) : -1.f;
	Keeper.Hurt(KeeperStalkerRules::Blow(FKeeperSettings::Get().Difficulty), GetActorLocation());
	UE_LOG(LogKeepersLight, Log, TEXT("The one that does not burn reaches the keeper (%d); again in %.0f s"), Blows, ReturnIn);
}

void AKeeperStalker::Animate(UAnimSequence* Clip, float Rate)
{
	if (Clip != Playing)
	{
		Playing = Clip;
		GetMesh()->PlayAnimation(Clip, Clip != AttackClip);
	}
	GetMesh()->SetPlayRate(Rate);
}

void AKeeperStalker::Sound(float DeltaSeconds)
{
	if (Drag && !Drag->IsPlaying())
	{
		Drag->SetVolumeMultiplier(1.f);
		Drag->Play();
	}
	Stride += GetVelocity().Size2D() * DeltaSeconds;
	if (Footfall && Stride >= StalkerStride)
	{
		Stride = 0.f;
		Footfall->SetVolumeMultiplier(1.f);
		Footfall->SetPitchMultiplier(FMath::FRandRange(0.9f, 1.08f));
		Footfall->Play();
	}
}

void AKeeperStalker::Quiet()
{
	for (UAudioComponent* Noise : { Drag.Get(), Footfall.Get() })
	{
		if (Noise)
		{
			Noise->SetPaused(false);
			Noise->Stop();
		}
	}
}

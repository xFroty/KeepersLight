#include "Tests/KeeperBot.h"

#include "Creature/KeeperCreature.h"
#include "EngineUtils.h"
#include "Game/KeeperGameMode.h"
#include "Game/KeeperGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "KeeperMetrics.h"
#include "KeepersLight.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Player/KeeperCharacter.h"
#include "World/KeeperFuseBox.h"
#include "World/KeeperGenerator.h"
#include "World/KeeperInteractable.h"
#include "World/KeeperLamp.h"
#include "World/KeeperLightSource.h"
#include "World/KeeperPickup.h"

namespace
{
	/** How long it takes to notice something has changed. */
	constexpr float Reaction = 0.8f;
	/** Closer than this, whatever it was doing waits until the thing is driven off. */
	constexpr float TooClose = 380.f;
	/** How far it has to be before it is worth turning back to the job. */
	constexpr float DrivenOff = 850.f;
	constexpr float ArmsReach = 170.f;

	template <typename T>
	T* First(const UWorld* World)
	{
		TActorIterator<T> It(World);
		return It ? *It : nullptr;
	}

	/** The buildings and the floodlight mast in the way, which a person simply walks round. */
	FVector Detour(const FVector& Here, const FVector& Goal)
	{
		struct FBuilding
		{
			FVector Centre;
			float Radius;
		};
		static const FBuilding Buildings[] = { { { 250.f, -830.f, 0.f }, 380.f }, { { 900.f, 0.f, 0.f }, 420.f },
			{ { 250.f, -430.f, 0.f }, 80.f } };
		// The shed only opens to the front: from in there, anything behind it is reached round its right end.
		if (Goal.Y < -860.f && Here.X > -60.f && Here.X < 560.f && Here.Y > -870.f && Here.Y < -450.f)
		{
			return FVector(760.f, -560.f, 0.f);
		}
		for (const FBuilding& Building : Buildings)
		{
			const FVector Nearest = FMath::ClosestPointOnSegment(Building.Centre, FVector(Here.X, Here.Y, 0.f), FVector(Goal.X, Goal.Y, 0.f));
			if (FVector::Dist2D(Nearest, Building.Centre) < Building.Radius && FVector::Dist2D(Goal, Building.Centre) > Building.Radius
				&& FVector::Dist2D(Nearest, Goal) > 1.f && FVector::Dist2D(Nearest, Here) > 1.f)
			{
				const FVector Out = (Nearest - Building.Centre).GetSafeNormal2D();
				return Building.Centre + (Out.IsNearlyZero() ? FVector::ForwardVector : Out) * (Building.Radius + 180.f);
			}
		}
		return Goal;
	}

	/** The point on a thing that the keeper looks at to use it. */
	FVector AimPoint(const AActor& Actor)
	{
		const float Height = Actor.IsA<AKeeperPickup>() ? 20.f : Actor.IsA<AKeeperFuseBox>() ? 0.f : 55.f;
		return Actor.GetActorLocation() + FVector(0.f, 0.f, Height);
	}

	/**
	 * Where to stand to use it. The breaker is on a wall, so it is approached from the front;
	 * the generator has its mast in front of it, so it is approached from whichever side is nearer.
	 */
	FVector StandPoint(const AActor& Actor, const FVector& From)
	{
		if (Actor.IsA<AKeeperFuseBox>())
		{
			return Actor.GetActorLocation() + Actor.GetActorForwardVector() * 150.f;
		}
		if (Actor.IsA<AKeeperGenerator>())
		{
			return Actor.GetActorLocation() + FVector(From.X < Actor.GetActorLocation().X ? -140.f : 140.f, 0.f, 0.f);
		}
		return Actor.GetActorLocation();
	}
}

bool UKeeperBot::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("KeeperBot"));
#endif
}

TStatId UKeeperBot::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UKeeperBot, STATGROUP_Tickables);
}

AActor* UKeeperBot::Choose(AKeeperCharacter& Player, const AKeeperGameState& State) const
{
	AKeeperGenerator* Generator = First<AKeeperGenerator>(GetWorld());
	const int32 Wood = Player.GetResource(EKeeperResource::Wood);
	const int32 Fuel = Player.GetResource(EKeeperResource::Fuel);
	const int32 Scrap = Player.GetResource(EKeeperResource::Scrap);
	const float TimeLeft = State.GetClock().PhaseRemaining();

	// Things the generator needs come first, day or night.
	if (!Generator->IsRepaired() && Scrap >= AKeeperGenerator::RepairScrap)
	{
		return Generator;
	}
	if (State.IsNight())
	{
		if (Generator->IsRepaired() && Generator->IsStalled())
		{
			return Generator;
		}
		if (Generator->IsRepaired() && Generator->GetFuel() < 35.f && Fuel > 0)
		{
			return Generator;
		}
		if (Generator->IsTripped())
		{
			return First<AKeeperFuseBox>(GetWorld());
		}
		return nullptr;
	}

	if (Generator->IsRepaired() && Generator->GetFuel() < 85.f && Fuel > 0)
	{
		return Generator;
	}
	// Towards evening, light the fire by the shore.
	if (TimeLeft < 45.f && Wood > 1)
	{
		for (TActorIterator<AKeeperLamp> It(GetWorld()); It; ++It)
		{
			if (!It->IsBurning())
			{
				return *It;
			}
		}
	}
	if (TimeLeft < 15.f)
	{
		return nullptr;
	}

	AActor* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (TActorIterator<AKeeperPickup> It(GetWorld()); It; ++It)
	{
		if (!It->IsAvailable() || GivenUp.Contains(*It))
		{
			continue;
		}
		const EKeeperResource Type = It->Resource;
		const bool bWanted = Type == EKeeperResource::Scrap ? !Generator->IsRepaired()
			: Type == EKeeperResource::Fuel ? Fuel < 5 : Wood < 8;
		const float Score = FVector::Dist2D(It->GetActorLocation(), Player.GetActorLocation()) + (bWanted ? 0.f : 100000.f);
		if (Score < BestScore && bWanted)
		{
			BestScore = Score;
			Best = *It;
		}
	}
	return Best;
}

void UKeeperBot::Walk(AKeeperCharacter& Player, const FVector& Goal, float DeltaSeconds)
{
	const FVector Here = Player.GetActorLocation();
	const FVector Via = Detour(Here, Goal);
	const FVector To = (Via - Here).GetSafeNormal2D();

	// Go round walls and rocks the way someone with eyes would.
	FCollisionQueryParams Params(NAME_None, false, &Player);
	Params.AddIgnoredActor(Target.Get());
	FVector Wish = To;
	for (const float Turn : { 0.f, 30.f, 60.f, 90.f, -30.f, -60.f, -90.f, 130.f, -130.f })
	{
		const FVector Candidate = To.RotateAngleAxis(Turn * Side, FVector::UpVector);
		FHitResult Hit;
		if (GetWorld()->SweepSingleByChannel(Hit, Here, Here + Candidate * FMath::Min(150.f, FVector::Dist2D(Via, Here)),
				FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(36.f, 55.f), Params)
			&& Hit.ImpactNormal.Z < Player.GetCharacterMovement()->GetWalkableFloorZ())
		{
			continue;
		}
		Side = Turn < 0.f ? -Side : Side;
		Wish = Candidate;
		break;
	}

	// And if it still stops getting anywhere, hop and try the other way.
	StuckFor = FVector::Dist2D(Here, LastSpot) < 100.f * DeltaSeconds ? StuckFor + DeltaSeconds : 0.f;
	LastSpot = Here;
	if (StuckFor > 0.6f)
	{
		StuckFor = 0.f;
		Side = -Side;
		Player.Jump();
	}
	Player.AddMovementInput(Wish, 1.f);
}

float UKeeperBot::Defend(AKeeperCharacter& Player, const AKeeperGameState& State)
{
	const bool bSafe = GetWorld()->GetSubsystem<UKeeperLightSubsystem>()->FindCovering(Player.GetActorLocation()) != nullptr;
	const AKeeperCreature* Nearest = nullptr;
	float Distance = bDrivingOff ? DrivenOff : 650.f;
	for (const AKeeperCreature* Creature : GetWorld()->GetAuthGameMode<AKeeperGameMode>()->GetCreatures())
	{
		if (IsValid(Creature))
		{
			const float Here = FVector::Dist2D(Creature->GetActorLocation(), Player.GetActorLocation());
			if (Here < Distance)
			{
				Distance = Here;
				Nearest = Creature;
			}
		}
	}
	if (!State.IsNight() || !Nearest || bSafe || Player.GetBattery() <= 0.f)
	{
		if (Player.IsFlashlightOn())
		{
			Player.SetFlashlight(false);
		}
		bDrivingOff = false;
		return TNumericLimits<float>::Max();
	}
	// Once it has come close, keep the beam on it until it has given some ground.
	bDrivingOff = bDrivingOff || Distance < TooClose;
	DrivingFor = bDrivingOff ? DrivingFor + GetWorld()->GetDeltaSeconds() : 0.f;
	if (DrivingFor > 2.f && Distance > TooClose)
	{
		bDrivingOff = false;
	}
	Distance = bDrivingOff ? 0.f : Distance;
	const FVector Eyes = Player.GetActorLocation() + FVector(0.f, 0.f, KeeperMetrics::EyeHeight);
	Player.GetController()->SetControlRotation((Nearest->GetActorLocation() - Eyes).Rotation());
	Player.SetFlashlight(true);
	return Distance;
}

void UKeeperBot::Report(const AKeeperCharacter& Player, const AKeeperGameState& State) const
{
	const AKeeperGenerator* Generator = First<AKeeperGenerator>(GetWorld());
	UE_LOG(LogKeepersLight, Display,
		TEXT("BOT %s %d left=%.0f health=%.0f battery=%.0f wood=%d fuel=%d scrap=%d tank=%.0f powering=%d dark=%.0f at=%.0f,%.0f"),
		State.IsNight() ? TEXT("night") : TEXT("day"), State.GetClock().DayNumber, State.GetClock().PhaseRemaining(),
		Player.GetHealth(), Player.GetBattery(), Player.GetResource(EKeeperResource::Wood),
		Player.GetResource(EKeeperResource::Fuel), Player.GetResource(EKeeperResource::Scrap), Generator->GetFuel(),
		Generator->IsPowering() ? 1 : 0, State.GetDarkness(), Player.GetActorLocation().X, Player.GetActorLocation().Y);
}

void UKeeperBot::Tick(float DeltaSeconds)
{
	AKeeperCharacter* Player = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	if (!Player || !State || !Player->GetController() || !First<AKeeperGenerator>(GetWorld()))
	{
		return;
	}
	if (!State->HasStarted())
	{
		State->StartRun();
		return;
	}

	if (State->GetOutcome() != EKeeperOutcome::Playing)
	{
		if (DoneFor == 0.f)
		{
			UE_LOG(LogKeepersLight, Display, TEXT("BOT DONE outcome=%s day=%d minhealth=%.0f worstdark=%.0f"),
				State->GetOutcome() == EKeeperOutcome::Won ? TEXT("won")
				: State->GetLoss() == EKeeperLoss::Wreck ? TEXT("wreck") : TEXT("taken"),
				State->GetClock().DayNumber, MinHealth, WorstDarkness);
		}
		DoneFor += DeltaSeconds;
		if (DoneFor > 2.f)
		{
			FPlatformMisc::RequestExit(false);
		}
		return;
	}

	MinHealth = FMath::Min(MinHealth, Player->GetHealth());
	WorstDarkness = FMath::Max(WorstDarkness, State->GetDarkness());
	if (LastDay != State->GetClock().DayNumber || bWasNight != State->IsNight())
	{
		LastDay = State->GetClock().DayNumber;
		bWasNight = State->IsNight();
		Report(*Player, *State);
		ThinkIn = Reaction;
		Target = nullptr;
	}
	if ((ReportIn -= DeltaSeconds) <= 0.f)
	{
		ReportIn = 20.f;
		Report(*Player, *State);
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("KeeperBotIdle")))
	{
		return;
	}

	// A person walks on with the torch over their shoulder, and only stops what
	// they are doing when the thing gets close.
	const float Threat = Defend(*Player, *State);
	const bool bAimElsewhere = Threat < TNumericLimits<float>::Max();
	if (bHolding && Threat < TooClose)
	{
		Player->ReleaseUse();
		bHolding = false;
	}

	ThinkIn -= DeltaSeconds;
	if (ThinkIn <= 0.f && !bHolding)
	{
		ThinkIn = Reaction;
		AActor* Chosen = Choose(*Player, *State);
		if (Chosen != Target.Get())
		{
			Target = Chosen;
			AimingFor = 0.f;
		}
	}

	AActor* Goal = Target.Get();
	ChasingFor = Goal == Chasing.Get() ? ChasingFor + DeltaSeconds : 0.f;
	Chasing = Goal;
	if (Goal && ChasingFor > 25.f)
	{
		UE_LOG(LogKeepersLight, Display, TEXT("BOT cannot get to %s at %s, stuck at %s"), *Goal->GetName(),
			*Goal->GetActorLocation().ToCompactString(), *Player->GetActorLocation().ToCompactString());
		GivenUp.Add(Goal);
		Target = nullptr;
		return;
	}
	if (!Goal)
	{
		// Wait in the floodlight.
		const FVector Post = First<AKeeperGenerator>(GetWorld())->GetActorLocation() + FVector(-260.f, 160.f, 0.f);
		Player->StopSprint();
		if (FVector::Dist2D(Post, Player->GetActorLocation()) > 120.f)
		{
			Walk(*Player, Post, DeltaSeconds);
		}
		return;
	}

	const FVector Stand = StandPoint(*Goal, Player->GetActorLocation());
	const float Distance = FVector::Dist2D(Stand, Player->GetActorLocation());
	const bool bArrived = Distance <= (Goal->IsA<AKeeperFuseBox>() || Goal->IsA<AKeeperGenerator>() ? 70.f : ArmsReach);
	if (!bAimElsewhere || (bArrived && Threat >= TooClose))
	{
		const FVector Eyes = Player->GetActorLocation() + FVector(0.f, 0.f, KeeperMetrics::EyeHeight);
		Player->GetController()->SetControlRotation((AimPoint(*Goal) - Eyes).Rotation());
	}

	if (!bArrived)
	{
		AimingFor = 0.f;
		if (Player->GetStamina() > 40.f && Distance > 700.f)
		{
			Player->StartSprint();
		}
		else if (Player->GetStamina() < 10.f)
		{
			Player->StopSprint();
		}
		Walk(*Player, Stand, DeltaSeconds);
		return;
	}

	Player->StopSprint();
	if (Threat < TooClose)
	{
		AimingFor = 0.f;
		return;
	}
	AimingFor = Player->GetFocused() == Goal ? 0.f : AimingFor + DeltaSeconds;
	if (bHolding)
	{
		if (Player->GetHoldProgress() <= 0.f)
		{
			bHolding = false;
			Target = nullptr;
			ThinkIn = 0.3f;
		}
		return;
	}
	if (Player->GetFocused() == Goal)
	{
		const IKeeperInteractable* Thing = Cast<IKeeperInteractable>(Goal);
		const bool bHold = Thing && Thing->GetHoldSeconds(*Player) > 0.f;
		Player->PressUse();
		bHolding = bHold;
		if (!bHold)
		{
			Target = nullptr;
			ThinkIn = 0.35f;
		}
		return;
	}
	if (AimingFor > 3.f)
	{
		const FVector Eyes = Player->GetPawnViewLocation();
		FHitResult Hit;
		FCollisionQueryParams Params(NAME_None, false, Player);
		GetWorld()->SweepSingleByChannel(Hit, Eyes, Eyes + Player->GetControlRotation().Vector() * 320.f, FQuat::Identity,
			ECC_Visibility, FCollisionShape::MakeSphere(22.f), Params);
		UE_LOG(LogKeepersLight, Display, TEXT("BOT could not aim at %s %s from %s: saw %s at %s, using it anyway"), *Goal->GetName(),
			*Goal->GetActorLocation().ToCompactString(), *Eyes.ToCompactString(), *GetNameSafe(Hit.GetActor()),
			*Hit.ImpactPoint.ToCompactString());
		if (IKeeperInteractable* Thing = Cast<IKeeperInteractable>(Goal))
		{
			Thing->Interact(*Player);
		}
		Target = nullptr;
		ThinkIn = 0.35f;
	}
}

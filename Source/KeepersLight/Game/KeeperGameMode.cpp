#include "Game/KeeperGameMode.h"

#include "Creature/KeeperCreature.h"
#include "EngineUtils.h"
#include "Game/KeeperGameState.h"
#include "KeepersLight.h"
#include "Kismet/GameplayStatics.h"
#include "Player/KeeperCharacter.h"
#include "Player/KeeperHUD.h"
#include "World/KeeperAudio.h"
#include "World/KeeperGenerator.h"
#include "World/KeeperShip.h"

namespace
{
	/** The night is quiet for a moment before the first one wades in. */
	constexpr float FirstArrival = 5.f;
	constexpr float BetweenArrivals = 16.f;

	/** Her course north of the island: where she is abreast of it, and how fast she steams. */
	const FVector Abreast(2600.f, 12500.f, 40.f);
	constexpr float ShipSpeed = 170.f;

	const TCHAR* Harbour = TEXT("HARBOUR");

	const TCHAR* MorningCall(int32 Day)
	{
		switch (Day)
		{
		case 1: return TEXT("Skerry Light, your generator took water in the last blow. Get it running before dark. The Marigold passes in three nights.");
		case 2: return TEXT("The glass is falling fast, Keeper. Tonight will be worse than the last.");
		default: return TEXT("The Marigold sailed at noon with forty-one aboard. Whatever is out there, keep that lamp burning.");
		}
	}

	const TCHAR* DuskCall(int32 Night)
	{
		switch (Night)
		{
		case 1: return TEXT("Light's going. If you see anything on the rocks... stay in the light.");
		case 2: return TEXT("...hear me?... don't let your fires die... they don't like fire...");
		default: return TEXT("Skerry Light, this is Marigold. We are looking for your lamp.");
		}
	}
}

AKeeperGameMode::AKeeperGameMode()
{
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = AKeeperCharacter::StaticClass();
	GameStateClass = AKeeperGameState::StaticClass();
	HUDClass = AKeeperHUD::StaticClass();
}

void AKeeperGameMode::StartPlay()
{
	if (AKeeperGameState* State = GetGameState<AKeeperGameState>())
	{
		State->OnPhaseChanged.AddUObject(this, &AKeeperGameMode::HandlePhase);
	}
	Super::StartPlay();

	for (TActorIterator<AKeeperGenerator> It(GetWorld()); It; ++It)
	{
		Generator = *It;
		break;
	}
}

void AKeeperGameMode::HandlePhase(EKeeperPhase Phase)
{
	AKeeperGameState* State = GetGameState<AKeeperGameState>();
	const int32 Day = State->GetClock().DayNumber;
	Beats.Reset();
	NextBeat = 0;
	ToSpawn = 0;

	if (State->GetOutcome() == EKeeperOutcome::Playing && Phase == EKeeperPhase::Night)
	{
		Beats = KeeperNightRules::Storm(Day);
		ToSpawn = KeeperNightRules::Creatures(Day);
		SpawnIn = FirstArrival;
		State->Say(Day == 3 ? TEXT("MARIGOLD") : Harbour, DuskCall(Day), 8.f);
		KeeperAudio::Play(this, TEXT("foghorn"), 0.7f);
		if (Day >= State->GetClock().NightsToSurvive)
		{
			SendShip();
		}
		return;
	}

	// Daylight, or the run is over: whatever is ashore goes back to the sea.
	for (AKeeperCreature* Creature : Creatures)
	{
		if (IsValid(Creature))
		{
			Creature->Retreat();
		}
	}
	Creatures.Reset();

	if (State->GetOutcome() == EKeeperOutcome::Won)
	{
		State->Say(TEXT("MARIGOLD"), TEXT("We see you, Skerry Light. We are past the rocks. God bless you, Keeper."), 20.f);
		KeeperAudio::Play(this, TEXT("dawn"), 0.9f);
		KeeperAudio::Play(this, TEXT("foghorn"), 0.8f, 1.25f);
	}
	else if (State->IsPlaying())
	{
		State->Say(Harbour, MorningCall(Day), 10.f);
		if (Day > 1)
		{
			KeeperAudio::Play(this, TEXT("dawn"), 0.8f);
		}
	}
}

void AKeeperGameMode::NoteDeath(AKeeperCreature& Creature)
{
	Creatures.Remove(&Creature);
	++Burned;
	if (AKeeperCharacter* Keeper = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
	{
		Keeper->NoteKill();
	}
	UE_LOG(LogKeepersLight, Log, TEXT("One of the drowned burned (%d)"), Burned);
}

void AKeeperGameMode::SendShip()
{
	if (!Ship)
	{
		const float Night = GetGameState<AKeeperGameState>()->GetClock().NightLength;
		const FVector Velocity(ShipSpeed, 0.f, 0.f);
		Ship = GetWorld()->SpawnActor<AKeeperShip>(Abreast - Velocity * Night, FRotator::ZeroRotator);
		if (Ship)
		{
			Ship->Sail(Velocity);
		}
	}
}

void AKeeperGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	AKeeperGameState* State = GetGameState<AKeeperGameState>();
	if (State && State->GetLoss() == EKeeperLoss::Wreck)
	{
		// She may not have come into sight yet: the story still ends with her.
		if (!Ship)
		{
			SendShip();
		}
		if (Ship)
		{
			Ship->Founder();
		}
	}
	if (!State || !State->IsPlaying() || !State->IsNight())
	{
		return;
	}

	if (ToSpawn > 0 && (SpawnIn -= DeltaSeconds) <= 0.f)
	{
		SpawnCreature();
		--ToSpawn;
		SpawnIn = BetweenArrivals;
	}

	while (bStormDamage && Beats.IsValidIndex(NextBeat) && State->GetClock().PhaseAlpha() >= Beats[NextBeat].At)
	{
		Strike(Beats[NextBeat++].Event);
	}

	if (Generator.IsValid() && !Generator->IsPowering())
	{
		State->AddDarkness(DeltaSeconds);
	}
}

void AKeeperGameMode::Strike(EKeeperStormEvent Event)
{
	AKeeperGameState* State = GetGameState<AKeeperGameState>();
	if (!Generator.IsValid() || !Generator->IsRunning())
	{
		return;
	}

	KeeperAudio::Play(this, TEXT("thunder_1"), 1.f);
	if (Event == EKeeperStormEvent::BreakerTrips)
	{
		Generator->TripBreaker();
		State->Say(FString(), TEXT("Lightning! The breaker on the tower wall has tripped."), 6.f);
	}
	else
	{
		Generator->Stall();
		State->Say(FString(), TEXT("The generator is choking on seawater. Crank it!"), 6.f);
	}
	UE_LOG(LogKeepersLight, Log, TEXT("Storm damage: %s"),
		Event == EKeeperStormEvent::BreakerTrips ? TEXT("breaker tripped") : TEXT("generator stalled"));
}

AKeeperCreature* AKeeperGameMode::SpawnCreature(const FVector* At)
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	const AKeeperGameState* State = GetGameState<AKeeperGameState>();
	// They come ashore somewhere out of sight, off to one side or behind.
	const float PlayerYaw = Player ? Player->GetActorLocation().Rotation().Yaw : 0.f;
	const float Side = FMath::RandBool() ? 1.f : -1.f;
	const float Yaw = PlayerYaw + Side * FMath::FRandRange(95.f, 170.f);
	const FVector Location = At ? *At : FRotator(0.f, Yaw, 0.f).Vector() * ShoreRadius + FVector(0.f, 0.f, 220.f);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	AKeeperCreature* Creature = GetWorld()->SpawnActor<AKeeperCreature>(Location, FRotator(0.f, Yaw + 180.f, 0.f), Params);
	if (Creature)
	{
		Creature->SetNight(State->GetClock().DayNumber);
		Creatures.Add(Creature);
		UE_LOG(LogKeepersLight, Log, TEXT("Creature %d came ashore"), Creatures.Num());
	}
	return Creature;
}

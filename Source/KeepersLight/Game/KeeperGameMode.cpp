#include "Game/KeeperGameMode.h"

#include "Creature/KeeperCreature.h"
#include "Creature/KeeperStalker.h"
#include "EngineUtils.h"
#include "Game/KeeperGameState.h"
#include "KeepersLight.h"
#include "Kismet/GameplayStatics.h"
#include "Player/KeeperCharacter.h"
#include "Player/KeeperHUD.h"
#include "World/KeeperAudio.h"
#include "World/KeeperGenerator.h"
#include "World/KeeperLampWheel.h"
#include "World/KeeperShip.h"
#include "World/KeeperVesselWatch.h"
#include "World/KeeperWreck.h"
#include "Player/KeeperSettings.h"
#include "Rules/KeeperTide.h"

namespace
{
	/** A party straggles up the shore this far apart, in seconds and in degrees. */
	constexpr float Straggle = 0.7f;
	constexpr float Spread = 13.f;
	/** The most that are ashore at once. */
	constexpr int32 Crowded = 14;
	/** How long the keeper is shown where a party landed. */
	constexpr float NewsSeconds = 9.f;

	/** The compass point a shore yaw faces: north is +Y and east is -X. */
	const TCHAR* Quarter(float Yaw)
	{
		static const TCHAR* Names[] = { TEXT("west"), TEXT("north-west"), TEXT("north"), TEXT("north-east"),
			TEXT("east"), TEXT("south-east"), TEXT("south"), TEXT("south-west") };
		return Names[FMath::RoundToInt(FRotator::ClampAxis(Yaw) / 45.f) % 8];
	}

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

	// It times its own comings and goings from the game state.
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Stalker = GetWorld()->SpawnActor<AKeeperStalker>(FVector(0.f, 0.f, 6000.f), FRotator::ZeroRotator, Params);

	for (TActorIterator<AKeeperGenerator> It(GetWorld()); It; ++It)
	{
		Generator = *It;
		break;
	}
	GetWorld()->SpawnActor<AKeeperLampWheel>();
	GetWorld()->SpawnActor<AKeeperVesselWatch>();
	// It runs the low tide by itself, from the clock.
	GetWorld()->SpawnActor<AKeeperWreck>(FVector::ZeroVector, FRotator(0.f, KeeperTideRules::Bearing, 0.f));
}

void AKeeperGameMode::HandlePhase(EKeeperPhase Phase)
{
	AKeeperGameState* State = GetGameState<AKeeperGameState>();
	const int32 Day = State->GetClock().DayNumber;
	Beats.Reset();
	NextBeat = 0;
	Tide.Reset();
	NextWave = 0;
	Arrivals.Reset();
	LandingNews = 0.f;

	if (State->GetOutcome() == EKeeperOutcome::Playing && Phase == EKeeperPhase::Night)
	{
		Beats = KeeperNightRules::Storm(Day);
		Tide = KeeperNightRules::Waves(Day, FKeeperSettings::Get().Difficulty);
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
			if (AKeeperCharacter* Keeper = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)))
			{
				Keeper->OfferUpgrade();
			}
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
	if (Creature.GetBreed() == EKeeperBreed::Captain)
	{
		GetGameState<AKeeperGameState>()->Say(TEXT("MARIGOLD"), TEXT("We heard that from here, Keeper. God, what was it?"), 8.f);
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

	LandingNews = FMath::Max(0.f, LandingNews - DeltaSeconds);
	if (bWaves && Tide.IsValidIndex(NextWave) && State->GetClock().PhaseAlpha() >= Tide[NextWave].At)
	{
		Land(Tide[NextWave++]);
	}
	for (int32 Index = 0; Index < Arrivals.Num(); ++Index)
	{
		FArrival& Next = Arrivals[Index];
		if ((Next.In -= DeltaSeconds) <= 0.f && Creatures.Num() < Crowded)
		{
			SpawnCreature(Next.Breed, FRotator(0.f, Next.Yaw, 0.f).Vector() * ShoreRadius + FVector(0.f, 0.f, 220.f));
			Arrivals.RemoveAt(Index--);
		}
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

	if (Event == EKeeperStormEvent::GeneratorBattered)
	{
		Generator->Batter();
		State->Say(FString(), Generator->IsStalled() ? TEXT("The generator is knocked out. Crank it!")
			: TEXT("Something is beating on the generator!"), 4.f);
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

void AKeeperGameMode::Land(const FKeeperWave& Wave)
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	// They come ashore out of sight, off to one side or behind.
	const float PlayerYaw = Player ? Player->GetActorLocation().Rotation().Yaw : 0.f;
	LandAt(Wave, PlayerYaw + (FMath::RandBool() ? 1.f : -1.f) * FMath::FRandRange(70.f, 170.f));
}

void AKeeperGameMode::LandAt(const FKeeperWave& Wave, float Yaw)
{
	AKeeperGameState* State = GetGameState<AKeeperGameState>();
	Landing = FRotator(0.f, Yaw, 0.f).Vector() * (ShoreRadius - 300.f) + FVector(0.f, 0.f, 150.f);
	LandingNews = NewsSeconds;

	TArray<EKeeperBreed> Party;
	if (Wave.bCaptain)
	{
		Party.Add(EKeeperBreed::Captain);
	}
	for (int32 Index = 0; Index < Wave.Brutes; ++Index)
	{
		Party.Add(EKeeperBreed::Brute);
	}
	for (int32 Index = 0; Index < Wave.Drowned; ++Index)
	{
		Party.Add(EKeeperBreed::Drowned);
	}
	for (int32 Index = 0; Index < Wave.Skitters; ++Index)
	{
		Party.Add(EKeeperBreed::Skitter);
	}
	for (int32 Index = 0; Index < Party.Num(); ++Index)
	{
		Arrivals.Add({ Party[Index], Yaw + FMath::FRandRange(-Spread, Spread), Index * Straggle });
	}

	const TCHAR* From = Quarter(Yaw);
	const FString News = Wave.bCaptain ? FString::Printf(TEXT("Something vast is coming ashore from the %s. It is making for the breaker!"), From)
		: Wave.Brutes > 0 ? FString::Printf(TEXT("Something big from the %s. It is making for the generator!"), From)
		: Wave.Drowned == 0 || Wave.Skitters > Wave.Drowned ? FString::Printf(TEXT("A pack of small ones from the %s!"), From)
		: FString::Printf(TEXT("They are coming ashore from the %s."), From);
	State->Say(FString(), News, 6.f);
	KeeperAudio::Play(this, TEXT("wave_call"), Wave.bCaptain ? 1.f : 0.75f, Wave.bCaptain ? 0.75f : 1.f);
	UE_LOG(LogKeepersLight, Log, TEXT("A party of %d lands from the %s"), Party.Num(), From);
}

AKeeperCreature* AKeeperGameMode::SpawnCreature(EKeeperBreed Breed, const FVector& At)
{
	const AKeeperGameState* State = GetGameState<AKeeperGameState>();
	// A bigger body stands with its middle higher.
	const FVector Location = At + FVector(0.f, 0.f, 100.f * (KeeperNightRules::Breed(Breed).Size - 1.f));
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	AKeeperCreature* Creature = GetWorld()->SpawnActor<AKeeperCreature>(Location, (-At).GetSafeNormal2D().Rotation(), Params);
	if (Creature)
	{
		Creature->Become(Breed, State->GetClock().DayNumber);
		Creature->bDares = bDares;
		Creatures.Add(Creature);
		UE_LOG(LogKeepersLight, Log, TEXT("Creature of kind %d came ashore, %d there now"), static_cast<int32>(Breed), Creatures.Num());
	}
	return Creature;
}

void AKeeperGameMode::CallUp(EKeeperBreed Breed, int32 Count, const FVector& Round)
{
	for (int32 Index = 0; Index < Count && Creatures.Num() < Crowded; ++Index)
	{
		const FVector Off = FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector() * 260.f;
		SpawnCreature(Breed, FVector(Round.X + Off.X, Round.Y + Off.Y, Round.Z));
	}
}

void AKeeperGameMode::Withdraw(AKeeperCreature& Creature)
{
	Creatures.Remove(&Creature);
	Creature.Retreat();
}

AKeeperCreature* AKeeperGameMode::GetCaptain() const
{
	for (AKeeperCreature* Creature : Creatures)
	{
		if (IsValid(Creature) && Creature->GetBreed() == EKeeperBreed::Captain)
		{
			return Creature;
		}
	}
	return nullptr;
}

bool AKeeperGameMode::GetLanding(FVector& Where) const
{
	Where = Landing;
	return LandingNews > 0.f;
}

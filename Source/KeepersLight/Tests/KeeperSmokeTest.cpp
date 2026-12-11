#include "Tests/KeeperSmokeTest.h"

#include "Creature/KeeperCreature.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Game/KeeperGameMode.h"
#include "Game/KeeperGameState.h"
#include "InputKeyEventArgs.h"
#include "Misc/App.h"
#include "KeepersLight.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Player/KeeperCharacter.h"
#include "Player/KeeperHUD.h"
#include "UnrealClient.h"
#include "World/KeeperBench.h"
#include "World/KeeperFuseBox.h"
#include "World/KeeperGenerator.h"
#include "World/KeeperKeg.h"
#include "World/KeeperLamp.h"
#include "World/KeeperLighthouse.h"
#include "World/KeeperPickup.h"
#include "World/KeeperRadio.h"

namespace
{
	bool IsLoseRun()
	{
		return FParse::Param(FCommandLine::Get(), TEXT("KeeperSmokeLose"));
	}

	template <typename T>
	TArray<T*> FindAll(UWorld* World)
	{
		TArray<T*> Found;
		for (TActorIterator<T> It(World); It; ++It)
		{
			Found.Add(*It);
		}
		return Found;
	}

	const FVector DarkSpot(-2600.f, -1200.f, 200.f);
}

bool UKeeperSmokeTest::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld()
		&& (FParse::Param(FCommandLine::Get(), TEXT("KeeperSmoke")) || IsLoseRun());
#endif
}

TStatId UKeeperSmokeTest::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UKeeperSmokeTest, STATGROUP_Tickables);
}

void UKeeperSmokeTest::Tick(float DeltaSeconds)
{
	if (!Player() || !State())
	{
		return;
	}
	if (Steps.IsEmpty())
	{
		// A stray mouse or key press must not steer the scripted run.
		Player()->DisableInput(Cast<APlayerController>(Player()->GetController()));
		BuildSteps();
	}
	if (!Steps.IsValidIndex(Next))
	{
		return;
	}

	// Counted in real frames so the steps go on while the game is paused.
	Waited += FApp::GetDeltaTime();
	if (Waited >= Steps[Next].Delay || (Steps[Next].Until && Steps[Next].Until()))
	{
		Waited = 0.f;
		Steps[Next++].Run();
	}
}

void UKeeperSmokeTest::BuildSteps()
{
	if (IsLoseRun())
	{
		Add(2.f, [this]
		{
			GetWorld()->GetAuthGameMode<AKeeperGameMode>()->bVessels = false;
			GetWorld()->GetAuthGameMode<AKeeperGameMode>()->bWreck = false;
			State()->SkipPhase();
			Stand(DarkSpot);
		});
		Add(70.f, [this]
		{
			Check(State()->GetOutcome() == EKeeperOutcome::Lost, TEXT("Standing in the dark ends the run"));
			Check(State()->GetLoss() == EKeeperLoss::Taken, TEXT("Something from the sea took the keeper"));
		}, [this] { return State()->GetOutcome() != EKeeperOutcome::Playing; });
		Add(5.f, [this] { Shot(TEXT("lost")); });
		Add(2.f, [this] { Finish(); });
		return;
	}

	// Long enough for shaders and lighting to settle before the first picture.
	Add(1.f, [this] { LookAt(FVector(900.f, 0.f, 800.f)); });
	Add(11.f, [this]
	{
		Check(FindAll<AKeeperLighthouse>(GetWorld()).Num() == 1, TEXT("The map has the lighthouse"));
		Check(!FindAll<AKeeperPickup>(GetWorld()).IsEmpty(), TEXT("The map has resources"));
		Check(FindAll<AKeeperGenerator>(GetWorld()).Num() == 1, TEXT("The map has one generator"));
		Check(!FindAll<AKeeperLamp>(GetWorld()).IsEmpty(), TEXT("The map has fire barrels"));
		Check(FindAll<AKeeperFuseBox>(GetWorld()).Num() == 1, TEXT("The map has the breaker box"));
		Check(FindAll<AKeeperKeg>(GetWorld()).Num() == 6, TEXT("The map has the kegs"));
		GetWorld()->GetAuthGameMode<AKeeperGameMode>()->bStormDamage = false;
		GetWorld()->GetAuthGameMode<AKeeperGameMode>()->bDares = false;
		// The stalker, the vessels and the tide each have a check of their own.
		GetWorld()->GetAuthGameMode<AKeeperGameMode>()->bStalker = false;
		GetWorld()->GetAuthGameMode<AKeeperGameMode>()->bVessels = false;
		GetWorld()->GetAuthGameMode<AKeeperGameMode>()->bWreck = false;
		Shot(TEXT("day"));
	});

	// Walk with the movement key. Everything below teleports, so without this a
	// keeper who cannot move at all would still pass.
	Add(0.1f, [this]
	{
		Player()->EnableInput(Cast<APlayerController>(Player()->GetController()));
		WalkFrom = Player()->GetActorLocation();
		Key(EKeys::W, true);
	});
	Add(1.5f, [this]
	{
		Key(EKeys::W, false);
		Check(Player()->GetCharacterMovement()->IsMovingOnGround(), TEXT("The keeper stands on the ground"));
		Check(FVector::Dist2D(Player()->GetActorLocation(), WalkFrom) > 300.f, TEXT("W walks the keeper"));
		Key(EKeys::F, true);
	});
	Add(0.2f, [this]
	{
		Key(EKeys::F, false);
		Check(Player()->IsFlashlightOn(), TEXT("F lights the torch"));
	});
	Add(0.2f, [this] { Key(EKeys::F, true); });
	Add(0.2f, [this]
	{
		Key(EKeys::F, false);
		Check(!Player()->IsFlashlightOn(), TEXT("F puts it out again"));
		Key(EKeys::Escape, true);
	});
	Add(0.3f, [this]
	{
		Key(EKeys::Escape, false);
		Check(UGameplayStatics::IsGamePaused(this), TEXT("Esc pauses"));
		Cast<AKeeperHUD>(Cast<APlayerController>(Player()->GetController())->GetHUD())->Resume();
		Check(!UGameplayStatics::IsGamePaused(this), TEXT("Resume carries on"));
	});

	// Look at one pickup and use it the way the player would.
	Add(1.f, [this]
	{
		const AKeeperPickup* Pickup = FindAll<AKeeperPickup>(GetWorld())[0];
		const FVector Target = Pickup->GetActorLocation() + FVector(0.f, 0.f, 20.f);
		Stand(Pickup->GetActorLocation() + FVector(-150.f, 0.f, 95.f));
		LookAt(Target);
	});
	Add(0.5f, [this]
	{
		const AKeeperPickup* Pickup = Cast<AKeeperPickup>(Player()->GetFocused());
		Check(Pickup != nullptr, TEXT("Looking at a resource focuses it"));
		Held = Pickup ? static_cast<int32>(Pickup->Resource) : 0;
		Key(EKeys::E, true);
	});
	Add(0.3f, [this]
	{
		Key(EKeys::E, false);
		Check(Player()->GetResource(static_cast<EKeeperResource>(Held)) == 1, TEXT("E takes it into the inventory"));
	});

	Add(0.5f, [this]
	{
		for (AKeeperPickup* Pickup : FindAll<AKeeperPickup>(GetWorld()))
		{
			Pickup->Interact(*Player());
		}
		const AKeeperGenerator* Generator = FindAll<AKeeperGenerator>(GetWorld())[0];
		Stand(Generator->GetActorLocation() + FVector(-160.f, 100.f, 100.f));
	});
	Add(0.7f, [this] { LookAt(FindAll<AKeeperGenerator>(GetWorld())[0]->GetActorLocation() + FVector(0.f, 0.f, 55.f)); });
	Add(0.3f, [this] { Key(EKeys::E, true); });
	Add(3.6f, [this]
	{
		Key(EKeys::E, false);
		Player()->DisableInput(Cast<APlayerController>(Player()->GetController()));
		AKeeperGenerator* Generator = FindAll<AKeeperGenerator>(GetWorld())[0];
		Check(Generator->IsRepaired(), TEXT("Holding E repairs the generator"));
		Generator->Interact(*Player());
		Generator->Interact(*Player());
		Check(Generator->IsRunning(), TEXT("Fuel starts the generator"));
		AKeeperLamp* Lamp = FindAll<AKeeperLamp>(GetWorld())[0];
		Lamp->Interact(*Player());
		Lamp->Interact(*Player());
		Check(Lamp->IsBurning(), TEXT("Wood lights a fire basket"));
	});

	// Scrap and fuel become flares at the workbench.
	Add(0.5f, [this]
	{
		Stand(FindAll<AKeeperBench>(GetWorld())[0]->GetActorLocation() + FVector(10.f, 150.f, 40.f));
	});
	Add(0.7f, [this] { LookAt(FindAll<AKeeperBench>(GetWorld())[0]->GetActorLocation() + FVector(-18.f, 0.f, 8.f)); });
	Add(0.5f, [this]
	{
		Check(Cast<AKeeperBench>(Player()->GetFocused()) != nullptr, TEXT("Looking at the workbench focuses it"));
		Shot(TEXT("bench"));
		Held = Player()->GetResource(EKeeperResource::Scrap);
		Player()->PressUse();
	});
	Add(1.9f, [this]
	{
		Player()->ReleaseUse();
		Check(Player()->GetFlares() == Player()->GetFlareCapacity(), TEXT("Holding E packs flares"));
		Check(Player()->GetResource(EKeeperResource::Scrap) == Held - AKeeperBench::ScrapPerPack, TEXT("And spends the scrap"));
	});

	// The radio in the shed passes the afternoon, aimed at from where one would stand.
	Add(0.5f, [this]
	{
		const AActor* Radio = FindAll<AKeeperRadio>(GetWorld())[0];
		Stand(Radio->GetActorLocation() + FVector(0.f, 150.f, 70.f));
	});
	Add(0.7f, [this] { LookAt(FindAll<AKeeperRadio>(GetWorld())[0]->GetActorLocation()); });
	Add(0.3f, [this]
	{
		Check(Cast<AKeeperRadio>(Player()->GetFocused()) != nullptr, TEXT("Looking at the radio focuses it"));
		Player()->UseFocused();
		Check(State()->GetClock().PhaseRemaining() <= 16.f, TEXT("Resting brings the dusk"));
		Shot(TEXT("radio"));
	});

	Add(0.5f, [this]
	{
		State()->SkipPhase();
		Check(State()->IsNight(), TEXT("Night falls"));
		Stand(DarkSpot);
		HealthBefore = Player()->GetHealth();
	});
	Add(9.f, [this]
	{
		Check(GetWorld()->GetAuthGameMode<AKeeperGameMode>()->GetCreatures().Num() == 1, TEXT("One creature opens night 1"));
		// The rest of the night's parties would only get in the way from here.
		GetWorld()->GetAuthGameMode<AKeeperGameMode>()->bWaves = false;
		// And everything below takes longer than a night.
		State()->SetNightLength(900.f);
		HealthBefore = Player()->GetHealth();
	}, [this] { return !GetWorld()->GetAuthGameMode<AKeeperGameMode>()->GetCreatures().IsEmpty(); });
	Add(60.f, [this]
	{
		Check(Player()->GetHealth() < HealthBefore, TEXT("The creature reaches and hurts a keeper in the dark"));
		// Back to the floodlights.
		Stand(FVector(-150.f, -250.f, 200.f));
		LookAt(FVector(900.f, 0.f, 700.f));
		HealthBefore = Player()->GetHealth();
	}, [this] { return Player()->GetHealth() < HealthBefore; });
	Add(6.f, [this]
	{
		Check(Player()->GetHealth() >= HealthBefore, TEXT("Light keeps the creature away"));
		Shot(TEXT("night"));
	});

	Add(1.f, [this]
	{
		const auto& Creatures = GetWorld()->GetAuthGameMode<AKeeperGameMode>()->GetCreatures();
		if (!Creatures.IsEmpty())
		{
			// Put it just ahead of a keeper in the dark and shine at it.
			Stand(DarkSpot);
			Creatures[0]->SetActorLocation(DarkSpot + FVector(500.f, 0.f, 10.f));
			LookAt(Creatures[0]->GetActorLocation());
			Player()->SetFlashlight(true);
		}
	});
	Add(0.25f, [this]
	{
		const auto& Creatures = GetWorld()->GetAuthGameMode<AKeeperGameMode>()->GetCreatures();
		Check(!Creatures.IsEmpty() && Creatures[0]->GetMood() == EKeeperCreatureMood::Flee,
			TEXT("The flashlight drives it off"));
		Shot(TEXT("flashlight"));
	});

	// Held on it, the beam does more than drive it off.
	Add(0.5f, [this]
	{
		Player()->SetFlashlight(false);
		const auto& Creatures = GetWorld()->GetAuthGameMode<AKeeperGameMode>()->GetCreatures();
		if (!Creatures.IsEmpty())
		{
			Prey = Creatures[0];
			Stand(DarkSpot);
			Prey->SetActorLocation(DarkSpot + FVector(450.f, 0.f, 10.f));
			LookAt(Prey->GetActorLocation());
		}
		Player()->EnableInput(Cast<APlayerController>(Player()->GetController()));
		Key(EKeys::RightMouseButton, true);
	});
	Add(0.8f, [this]
	{
		Check(Prey.IsValid() && Prey->GetVitality() < 80.f, TEXT("The right mouse button burns it"));
		if (Prey.IsValid())
		{
			LookAt(Prey->GetActorLocation());
		}
		Shot(TEXT("beam"));
	});
	Add(4.f, [this]
	{
		Check(GetWorld()->GetAuthGameMode<AKeeperGameMode>()->GetCreatures().IsEmpty(), TEXT("Held long enough, the beam burns it up"));
		Shot(TEXT("burned"));
	}, [this] { return !Prey.IsValid() || Prey->IsDead(); });
	Add(0.2f, [this] { Key(EKeys::RightMouseButton, false); });
	Add(0.3f, [this]
	{
		Check(!Player()->IsFlashlightOn(), TEXT("Letting go puts out a torch the beam lit"));
		Player()->DisableInput(Cast<APlayerController>(Player()->GetController()));
	});

	// One shot of the pistol does for another.
	Add(0.5f, [this]
	{
		Stand(DarkSpot);
		const FVector At = DarkSpot + FVector(750.f, 0.f, 10.f);
		Prey = GetWorld()->GetAuthGameMode<AKeeperGameMode>()->SpawnCreature(EKeeperBreed::Drowned, At);
	});
	Add(2.2f, [this]
	{
		Held = Player()->GetFlares();
		if (Prey.IsValid())
		{
			LookAt(Prey->GetActorLocation());
		}
		Player()->EnableInput(Cast<APlayerController>(Player()->GetController()));
		Key(EKeys::LeftMouseButton, true);
	});
	Add(0.1f, [this] { Key(EKeys::LeftMouseButton, false); Shot(TEXT("shot")); });
	Add(0.9f, [this]
	{
		Check(Player()->GetFlares() == Held - 1, TEXT("The left mouse button spends a flare"));
		Check(!Prey.IsValid() || Prey->IsDead(), TEXT("A flare destroys one of them"));
		Player()->DisableInput(Cast<APlayerController>(Player()->GetController()));
		Shot(TEXT("flare"));
	});

	// Shot into a cold barrel it lights the lot, and whatever stands by.
	Add(0.5f, [this]
	{
		AKeeperLamp* Cold = FindAll<AKeeperLamp>(GetWorld())[1];
		Stand(Cold->GetActorLocation() + FVector(-700.f, 0.f, 120.f));
		const FVector At = Cold->GetActorLocation() + FVector(260.f, 0.f, 120.f);
		Prey = GetWorld()->GetAuthGameMode<AKeeperGameMode>()->SpawnCreature(EKeeperBreed::Drowned, At);
	});
	Add(2.2f, [this]
	{
		AKeeperLamp* Cold = FindAll<AKeeperLamp>(GetWorld())[1];
		Check(!Cold->IsBurning(), TEXT("The second barrel starts cold"));
		LookAt(Cold->GetActorLocation() + FVector(0.f, 0.f, 60.f));
		Player()->FireFlare();
	});
	Add(0.5f, [this] { Shot(TEXT("burst")); });
	Add(0.5f, [this]
	{
		Check(FindAll<AKeeperLamp>(GetWorld())[1]->IsBurning(), TEXT("A flare lights the barrel"));
		Check(!Prey.IsValid() || Prey->IsDead(), TEXT("The burst takes the one beside it"));
	});

	// A keg takes everything round it.
	Add(0.5f, [this]
	{
		// The westernmost one, away from the lamps.
		TArray<AKeeperKeg*> Kegs = FindAll<AKeeperKeg>(GetWorld());
		Kegs.Sort([](const AKeeperKeg& A, const AKeeperKeg& B) { return A.GetActorLocation().X < B.GetActorLocation().X; });
		Keg = Kegs[0];
		Stand(Keg->GetActorLocation() + FVector(-900.f, 0.f, 130.f));
		const FVector At = Keg->GetActorLocation() + FVector(250.f, 150.f, 130.f);
		Prey = GetWorld()->GetAuthGameMode<AKeeperGameMode>()->SpawnCreature(EKeeperBreed::Drowned, At);
		Player()->AddFlares(3);
	});
	Add(2.2f, [this]
	{
		LookAt(Keg->GetActorLocation() + FVector(0.f, 0.f, 55.f));
		HealthBefore = Player()->GetHealth();
		Player()->FireFlare();
	});
	Add(0.45f, [this] { Shot(TEXT("keg")); });
	Add(0.8f, [this]
	{
		Check(!Keg->IsFull(), TEXT("A flare sets the keg off"));
		Check(GetWorld()->GetAuthGameMode<AKeeperGameMode>()->GetKegsBlown() == 1 && Player()->GetFlaresFired() == 3,
			TEXT("Kegs and flares are counted for the end"));
		Check(!Prey.IsValid() || Prey->IsDead(), TEXT("The blast takes the one beside it"));
		Check(Player()->GetHealth() >= HealthBefore, TEXT("Nine metres off is far enough"));
		Shot(TEXT("keg_fire"));
	});

	// Kept waiting by a light, one of them will rush it.
	Add(0.5f, [this]
	{
		Stand(FVector(-150.f, -250.f, 200.f));
		const FVector At(-1250.f, -450.f, 200.f);
		Prey = GetWorld()->GetAuthGameMode<AKeeperGameMode>()->SpawnCreature(EKeeperBreed::Drowned, At);
		Prey->bDares = true;
		HealthBefore = Player()->GetHealth();
	});
	Add(30.f, [this]
	{
		Check(Prey.IsValid() && Prey->IsCharging(), TEXT("Kept out too long, it rushes the light"));
		if (Prey.IsValid())
		{
			LookAt(Prey->GetActorLocation());
		}
	}, [this] { return Prey.IsValid() && Prey->IsCharging(); });
	Add(0.5f, [this]
	{
		if (Prey.IsValid())
		{
			LookAt(Prey->GetActorLocation());
		}
		Shot(TEXT("rush"));
	});
	Add(8.f, [this]
	{
		Check(Player()->GetHealth() < HealthBefore, TEXT("The rush reaches a keeper who does nothing"));
		if (Prey.IsValid())
		{
			Prey->Burn(1000.f, false);
		}
	}, [this] { return Player()->GetHealth() < HealthBefore; });

	// A brute pays the light no mind and goes for the engine.
	Add(1.5f, [this]
	{
		AKeeperGenerator* Generator = FindAll<AKeeperGenerator>(GetWorld())[0];
		Player()->Rest();
		Player()->AddResource(EKeeperResource::Fuel, 1);
		Generator->Interact(*Player());
		Stand(DarkSpot);
		const FVector At = Generator->GetActorLocation() + FVector(-700.f, 60.f, 120.f);
		Prey = GetWorld()->GetAuthGameMode<AKeeperGameMode>()->SpawnCreature(EKeeperBreed::Brute, At);
		Held = FMath::CeilToInt(Generator->GetFuel());
	});
	Add(5.f, [this]
	{
		Stand(Prey->GetActorLocation() + FVector(-520.f, -80.f, 20.f));
		LookAt(Prey->GetActorLocation());
		Player()->SetFlashlight(true);
	});
	Add(0.6f, [this]
	{
		LookAt(Prey->GetActorLocation());
		Shot(TEXT("brute"));
	});
	Add(0.2f, [this]
	{
		Player()->SetFlashlight(false);
		Stand(DarkSpot);
	});
	Add(20.f, [this]
	{
		const AKeeperGenerator* Generator = FindAll<AKeeperGenerator>(GetWorld())[0];
		Check(Generator->IsStalled(), TEXT("A brute batters the generator to a stop"));
		Check(Generator->GetFuel() < Held - 15.f, TEXT("And spills its fuel"));
	}, [this] { return FindAll<AKeeperGenerator>(GetWorld())[0]->IsStalled(); });
	Add(0.3f, [this]
	{
		Check(Prey.IsValid() && Prey->Burn(100.f, true) && !Prey->IsDead(), TEXT("It takes more than a drowned to burn"));
		Prey->Burn(1000.f, false);
		AKeeperGenerator* Generator = FindAll<AKeeperGenerator>(GetWorld())[0];
		Generator->Interact(*Player());
	});

	// The Captain goes for the breaker.
	Add(1.5f, [this]
	{
		FillTank();
		FillTank();
		Check(FindAll<AKeeperGenerator>(GetWorld())[0]->IsPowering(), TEXT("The lamps are up again"));
		const FVector At(150.f, 450.f, 200.f);
		Prey = GetWorld()->GetAuthGameMode<AKeeperGameMode>()->SpawnCreature(EKeeperBreed::Captain, At);
		Stand(DarkSpot);
	});
	Add(4.f, [this]
	{
		Stand(Prey->GetActorLocation() + FVector(-900.f, 200.f, -60.f));
		LookAt(Prey->GetActorLocation());
		Check(GetWorld()->GetAuthGameMode<AKeeperGameMode>()->GetCaptain() == Prey.Get(), TEXT("The Captain is ashore"));
		Player()->SetFlashlight(true);
	});
	Add(0.6f, [this]
	{
		LookAt(Prey->GetActorLocation());
		Shot(TEXT("captain"));
	});
	Add(0.2f, [this]
	{
		Player()->SetFlashlight(false);
		Stand(DarkSpot);
	});
	Add(25.f, [this]
	{
		Check(FindAll<AKeeperGenerator>(GetWorld())[0]->IsTripped(), TEXT("The Captain trips the breaker"));
		for (int32 Index = GetWorld()->GetAuthGameMode<AKeeperGameMode>()->GetCreatures().Num() - 1; Index >= 0; --Index)
		{
			GetWorld()->GetAuthGameMode<AKeeperGameMode>()->GetCreatures()[Index]->Burn(5000.f, false);
		}
		FindAll<AKeeperFuseBox>(GetWorld())[0]->Interact(*Player());
		Player()->Rest();
	}, [this] { return FindAll<AKeeperGenerator>(GetWorld())[0]->IsTripped(); });

	// The storm takes the power away and the keeper brings it back.
	Add(1.f, [this]
	{
		Player()->SetFlashlight(false);
		Stand(FVector(-150.f, -250.f, 200.f));
		FillTank();
		GetWorld()->GetAuthGameMode<AKeeperGameMode>()->Strike(EKeeperStormEvent::BreakerTrips);
		Check(!FindAll<AKeeperGenerator>(GetWorld())[0]->IsPowering(), TEXT("A tripped breaker puts the lamps out"));
	});
	Add(1.5f, [this]
	{
		Check(State()->GetDarkness() > 0.5f, TEXT("A dark lamp is counted against the ship"));
		AKeeperGenerator* Generator = FindAll<AKeeperGenerator>(GetWorld())[0];
		FindAll<AKeeperFuseBox>(GetWorld())[0]->Interact(*Player());
		Check(Generator->IsPowering(), TEXT("Resetting the breaker brings the lamps back"));
		GetWorld()->GetAuthGameMode<AKeeperGameMode>()->Strike(EKeeperStormEvent::GeneratorStalls);
		Check(!Generator->IsRunning(), TEXT("The storm can stall the generator"));
		Generator->Interact(*Player());
		Check(Generator->IsRunning(), TEXT("Cranking starts it again"));
	});

	// The breaker box can be seen and aimed at by someone standing on the ground.
	Add(1.f, [this]
	{
		const AActor* Box = FindAll<AKeeperFuseBox>(GetWorld())[0];
		const FVector Front = Box->GetActorLocation() + Box->GetActorForwardVector() * 170.f;
		Stand(FVector(Front.X, Front.Y, Box->GetActorLocation().Z - 50.f));
	});
	Add(0.7f, [this] { LookAt(FindAll<AKeeperFuseBox>(GetWorld())[0]->GetActorLocation()); });
	Add(0.5f, [this]
	{
		Check(Cast<AKeeperFuseBox>(Player()->GetFocused()) != nullptr, TEXT("Looking at the breaker box focuses it"));
		Shot(TEXT("breaker"));
	});

	// Morning: something has washed up, and 2 takes the second of the three.
	Add(1.f, [this]
	{
		Stand(FVector(-150.f, -250.f, 200.f));
		LookAt(FVector(900.f, 0.f, 500.f));
		State()->SkipPhase();
		Check(Player()->GetOffer().Num() == KeeperUpgradeRules::Choices, TEXT("The second morning offers three upgrades"));
		Player()->EnableInput(Cast<APlayerController>(Player()->GetController()));
	});
	Add(0.6f, [this]
	{
		Shot(TEXT("offer"));
		Held = Player()->GetOffer().IsValidIndex(1) ? static_cast<int32>(Player()->GetOffer()[1]) : 0;
	});
	Add(0.3f, [this] { Key(EKeys::Two, true); });
	Add(0.3f, [this]
	{
		Key(EKeys::Two, false);
		Check(Player()->Has(static_cast<EKeeperUpgrade>(Held)) && Player()->GetOffer().IsEmpty(), TEXT("2 takes the second one"));
		Player()->DisableInput(Cast<APlayerController>(Player()->GetController()));
	});

	Add(1.f, [this]
	{
		Stand(FVector(-150.f, -250.f, 200.f));
		for (int32 Index = 0; Index < 10 && State()->IsPlaying(); ++Index)
		{
			State()->SkipPhase();
		}
		Check(State()->GetOutcome() == EKeeperOutcome::Won, TEXT("Surviving the third night wins"));
		Check(GetWorld()->GetAuthGameMode<AKeeperGameMode>()->GetCreatures().IsEmpty(), TEXT("Dawn removes creatures"));
	});
	Add(3.f, [this] { Shot(TEXT("won")); });
	Add(2.f, [this] { Finish(); });
}

void UKeeperSmokeTest::FillTank()
{
	Player()->AddResource(EKeeperResource::Fuel, 3);
	for (int32 Can = 0; Can < 3; ++Can)
	{
		FindAll<AKeeperGenerator>(GetWorld())[0]->Interact(*Player());
	}
}

void UKeeperSmokeTest::Key(const FKey& Pressed, bool bDown)
{
	Cast<APlayerController>(Player()->GetController())->InputKey(
		FInputKeyEventArgs::CreateSimulated(Pressed, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
}

void UKeeperSmokeTest::Add(float Delay, TFunction<void()> Run, TFunction<bool()> Until)
{
	Steps.Add({ Delay, MoveTemp(Run), MoveTemp(Until) });
}

void UKeeperSmokeTest::Check(bool bPassed, const FString& What)
{
	Failures += bPassed ? 0 : 1;
	UE_LOG(LogKeepersLight, Display, TEXT("SMOKE %s %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"), *What);
}

void UKeeperSmokeTest::Shot(const FString& Name)
{
	FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Smoke") / (Name + TEXT(".png")), true, false);
	UE_LOG(LogKeepersLight, Display, TEXT("SMOKE shot %s"), *Name);
}

void UKeeperSmokeTest::Finish()
{
	UE_LOG(LogKeepersLight, Display, TEXT("SMOKE DONE failures=%d"), Failures);
	FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
}

AKeeperCharacter* UKeeperSmokeTest::Player() const
{
	return Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
}

AKeeperGameState* UKeeperSmokeTest::State() const
{
	return GetWorld()->GetGameState<AKeeperGameState>();
}

void UKeeperSmokeTest::Stand(const FVector& Location)
{
	Player()->SetActorLocation(Location);
}

void UKeeperSmokeTest::LookAt(const FVector& Target)
{
	if (AController* Controller = Player()->GetController())
	{
		const FVector Eyes = Player()->GetActorLocation() + FVector(0.f, 0.f, 68.f);
		Controller->SetControlRotation((Target - Eyes).Rotation());
	}
}

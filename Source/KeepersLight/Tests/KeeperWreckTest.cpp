#include "Tests/KeeperWreckTest.h"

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
#include "Misc/Paths.h"
#include "Player/KeeperCharacter.h"
#include "Rules/KeeperTide.h"
#include "UnrealClient.h"
#include "World/KeeperChest.h"
#include "World/KeeperGenerator.h"
#include "World/KeeperWreck.h"

bool UKeeperWreckTest::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("KeeperWreck"));
#endif
}

TStatId UKeeperWreckTest::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UKeeperWreckTest, STATGROUP_Tickables);
}

AKeeperCharacter* UKeeperWreckTest::Player() const
{
	return Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
}

AKeeperWreck* UKeeperWreckTest::Wreck() const
{
	TActorIterator<AKeeperWreck> It(GetWorld());
	return It ? *It : nullptr;
}

void UKeeperWreckTest::Tick(float DeltaSeconds)
{
	if (!Player() || !Player()->GetController() || !Wreck() || !GetWorld()->GetGameState<AKeeperGameState>())
	{
		return;
	}
	if (Steps.IsEmpty())
	{
		Player()->DisableInput(Cast<APlayerController>(Player()->GetController()));
		Plan();
	}
	if (!Steps.IsValidIndex(Next))
	{
		return;
	}
	Waited += DeltaSeconds;
	if (Steps[Next].Drive)
	{
		Steps[Next].Drive();
	}
	if (Waited >= Steps[Next].Delay || (Steps[Next].Until && Steps[Next].Until()))
	{
		Waited = 0.f;
		Steps[Next++].Run();
	}
}

void UKeeperWreckTest::Plan()
{
	using namespace KeeperTideRules;
	const float Coast = CoastRadius(FMath::DegreesToRadians(Bearing));
	const float Eyes = SandTop + 165.f;
	const FVector Beach = Place(Coast - 720.f, 0.f, 195.f);
	const FVector Hull = Place(ReefAt + 40.f, 0.f, SandTop + 110.f);
	const FVector Chest = Place(ReefAt - 5.f, -25.f, SandTop + 35.f);
	AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>();

	Add(10.f, [this] { SetFeet(false); });
	// By day, with the tide in and then held out.
	Picture(TEXT("01_day_high_shore"), Place(Coast - 800.f, 250.f, 285.f), Hull);
	Picture(TEXT("02_day_high_wreck"), Place(ReefAt - 1500.f, -700.f, 420.f), Hull);
	Add(0.1f, [this] { Wreck()->HeldEbb = 1.f; });
	Picture(TEXT("03_day_low_shore"), Place(Coast - 800.f, 120.f, 300.f), Place(ReefAt, 0.f, 60.f));
	Picture(TEXT("04_day_low_front"), Place(ReefAt - 900.f, 0.f, Eyes), Hull);
	Picture(TEXT("05_day_low_chest"), Place(ReefAt - 230.f, 40.f, Eyes), Chest);
	Picture(TEXT("06_day_low_aerial"), Place(ReefAt - 2300.f, -1500.f, 1400.f), Place(ReefAt - 700.f, 0.f, 0.f));
	Picture(TEXT("07_day_low_behind"), Place(ReefAt + 1300.f, 900.f, 420.f), Hull);

	// Night, with the clock deciding. The water comes back first, with nobody on the sand,
	// and the lamp is fed so that the ship does not strike while the keeper is out.
	Add(0.1f, [this, Beach]
	{
		Wreck()->HeldEbb = 0.f;
		Player()->SetActorLocation(Beach);
		for (TActorIterator<AKeeperGenerator> Generator(GetWorld()); Generator; ++Generator)
		{
			Player()->AddResource(EKeeperResource::Scrap, AKeeperGenerator::RepairScrap);
			Generator->Interact(*Player());
			for (int32 Can = 0; Can < 4; ++Can)
			{
				Player()->AddResource(EKeeperResource::Fuel, 1);
				Generator->Interact(*Player());
			}
			Check(Generator->IsRunning(), TEXT("The generator is running"));
		}
	});
	Add(0.5f, [this, State, Mode]
	{
		Wreck()->HeldEbb = -1.f;
		Mode->bWaves = false;
		Mode->bStormDamage = false;
		Mode->bDares = false;
		// Neither may hurt the keeper while the tide is being checked.
		Mode->bStalker = false;
		Mode->bVessels = false;
		State->SetNightLength(140.f);
		State->SkipPhase();
		Check(Wreck()->GetEbb() <= 0.f, TEXT("Night falls with the tide in"));
	});
	// However the keeper gets aboard with the water in, the sea will not have it.
	Add(0.2f, [this]
	{
		SetFeet(true);
		HealthBefore = Player()->GetHealth();
		Player()->SetActorLocation(Place(ReefAt - 720.f, 0.f, SandTop + 150.f));
	});
	Add(2.5f, [this, Coast]
	{
		Check(Player()->GetActorLocation().Size2D() < Coast - 500.f && Player()->GetHealth() >= HealthBefore,
			TEXT("With the tide in the sea puts the keeper back, unhurt"));
	});
	Add(70.f, [this, State]
	{
		Check(Wreck()->GetEbb() >= 1.f, TEXT("The tide draws out in the middle of the night"));
		Check(State->GetClock().PhaseAlpha() >= OutAt, TEXT("And not before its time"));
	}, [this] { return Wreck()->GetEbb() >= 1.f; });
	Picture(TEXT("08_night_shore"), Place(Coast - 780.f, 0.f, 265.f), Place(ReefAt, 0.f, 60.f), 1.5f);

	// Out and back on foot.
	Add(0.1f, [this, Beach]
	{
		SetFeet(true);
		Player()->SetActorLocation(Beach);
		Player()->SetFlashlight(true);
		LookAt(Place(ReefAt, 0.f, 60.f));
	});
	Add(1.f, [this] { Shot(TEXT("09_night_torch")); });
	WalkTo(Place(ReefAt - 1250.f, 0.f, 0.f), TEXT("The keeper walks out along the sandbar"));
	Add(0.2f, [this] { Shot(TEXT("10_night_bar")); });
	WalkTo(Place(ReefAt - 720.f, 0.f, 0.f), TEXT("And up onto the reef"));
	Add(1.6f, [this, Mode]
	{
		Check(Mode->GetCreatures().Num() >= 2, TEXT("Something rises round the wreck"));
		Shot(TEXT("11_night_rising"));
	});
	Add(0.3f, [this, Mode]
	{
		// Cleared away so that the walk is what is tested.
		const auto Standing = Mode->GetCreatures();
		for (const auto& Creature : Standing)
		{
			Creature->Burn(5000.f, false);
		}
	});
	WalkTo(Place(ReefAt - 165.f, -25.f, 0.f), TEXT("The keeper walks into the broken hull"));
	Add(0.8f, [this, Chest] { LookAt(Chest); });
	Add(0.5f, [this]
	{
		Check(Player()->GetFocused() == Wreck()->GetChest(), TEXT("Looking at the sea chest focuses it"));
		Shot(TEXT("12_night_chest"));
		FlaresBefore = Player()->GetFlares();
		FuelBefore = Player()->GetResource(EKeeperResource::Fuel);
		Player()->PressUse();
	});
	Add(3.1f, [this]
	{
		Player()->ReleaseUse();
		Check(!Wreck()->GetChest()->IsStocked(), TEXT("Holding E forces the chest"));
		Check(Player()->GetFlares() > FlaresBefore || Player()->GetResource(EKeeperResource::Fuel) > FuelBefore,
			TEXT("It gives flares or fuel"));
		Check(Player()->GetOffer().Num() > 0, TEXT("And one more upgrade to choose"));
	});
	Add(1.f, [this] { Shot(TEXT("13_night_chest_open")); });
	// A step of its own: the picture is taken at the end of the frame, with the choices still up.
	Add(0.5f, [this] { Player()->ChooseUpgrade(0); });
	WalkTo(Place(ReefAt - 800.f, 0.f, 0.f), TEXT("The keeper walks back out of the wreck"));
	WalkTo(Place(Coast - 700.f, 0.f, 0.f), TEXT("And all the way back to the island"));

	// Out again, and off the side of the sand into the sea.
	WalkTo(Place(Coast + 700.f, 0.f, 0.f), TEXT("Out once more"));
	Add(0.1f, [this] { HealthBefore = Player()->GetHealth(); });
	const FVector Overboard = Place(Coast + 700.f, 900.f, 0.f);
	Add(10.f, [this, Coast]
	{
		Check(Player()->GetActorLocation().Size2D() < Coast - 500.f && Player()->GetHealth() < HealthBefore,
			TEXT("Stepping into the sea out there washes the keeper ashore, hurt"));
	}, [this, Coast] { return Player()->GetActorLocation().Size2D() < Coast - 500.f; }, [this, Overboard]
	{
		Player()->AddMovementInput((Overboard - Player()->GetActorLocation()).GetSafeNormal2D(), 1.f);
	});

	// Out a last time, and stay too long.
	WalkTo(Place(Coast + 700.f, 0.f, 0.f), TEXT("And out again"));
	Add(80.f, [this]
	{
		HealthBefore = Player()->GetHealth();
		Shot(TEXT("14_night_warned"));
	}, [this, State]
	{
		return State->GetClock().PhaseElapsed > State->GetClock().NightLength * BackAt - 5.f;
	});
	Add(20.f, [this, Coast]
	{
		Check(Player()->GetActorLocation().Size2D() < Coast - 500.f, TEXT("The water throws a keeper caught out back ashore"));
		Check(Player()->GetHealth() < HealthBefore && Player()->GetHealth() > 0.f, TEXT("Hurt, but alive"));
	}, [this] { return Wreck()->GetEbb() <= 0.f; });
	Add(2.f, [this]
	{
		Check(Player()->GetCharacterMovement()->IsMovingOnGround(), TEXT("And standing on the beach"));
		Shot(TEXT("15_night_washed"));
	});
	Picture(TEXT("16_night_high"), Place(Coast - 780.f, 0.f, 265.f), Place(ReefAt, 0.f, 60.f), 1.5f);
	Add(2.f, [this]
	{
		UE_LOG(LogKeepersLight, Display, TEXT("WRECK DONE failures=%d"), Failures);
		FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
	});
}

void UKeeperWreckTest::Add(float Delay, TFunction<void()> Run, TFunction<bool()> Until, TFunction<void()> Drive)
{
	Steps.Add({ Delay, MoveTemp(Run), MoveTemp(Until), MoveTemp(Drive) });
}

void UKeeperWreckTest::Picture(const TCHAR* Name, const FVector& Eye, const FVector& Target, float Wait)
{
	Add(0.3f, [this, Eye, Target]
	{
		SetFeet(false);
		Player()->SetActorLocation(Eye - FVector(0.f, 0.f, KeeperMetrics::EyeHeight));
		LookAt(Target);
	});
	Add(Wait, [this, Name] { Shot(Name); });
}

void UKeeperWreckTest::Shot(const TCHAR* Name)
{
	FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Wreck") / FString(Name) + TEXT(".png"), true, false);
	UE_LOG(LogKeepersLight, Display, TEXT("WRECK shot %s"), Name);
}

void UKeeperWreckTest::WalkTo(const FVector& Spot, const TCHAR* What)
{
	const auto There = [this, Spot] { return FVector::Dist2D(Player()->GetActorLocation(), Spot) < 60.f; };
	Add(25.f, [this, There, What]
	{
		const FVector At = Player()->GetActorLocation();
		Check(There() && Player()->GetCharacterMovement()->IsMovingOnGround(), What);
		UE_LOG(LogKeepersLight, Display, TEXT("WRECK at %s ebb=%.2f"), *At.ToCompactString(), Wreck()->GetEbb());
	}, There, [this, Spot]
	{
		const FVector Way = (Spot - Player()->GetActorLocation()).GetSafeNormal2D();
		Player()->GetController()->SetControlRotation(FRotator(-14.f, Way.Rotation().Yaw, 0.f));
		Player()->AddMovementInput(Way, 1.f);
	});
}

void UKeeperWreckTest::SetFeet(bool bOnTheGround)
{
	Player()->SetActorEnableCollision(bOnTheGround);
	if (bOnTheGround)
	{
		Player()->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	}
	else
	{
		Player()->GetCharacterMovement()->StopMovementImmediately();
		Player()->GetCharacterMovement()->DisableMovement();
		Player()->SetFlashlight(false);
	}
}

void UKeeperWreckTest::LookAt(const FVector& Target)
{
	const FVector From = Player()->GetActorLocation() + FVector(0.f, 0.f, KeeperMetrics::EyeHeight);
	Player()->GetController()->SetControlRotation((Target - From).Rotation());
}

void UKeeperWreckTest::Check(bool bPassed, const FString& What)
{
	Failures += bPassed ? 0 : 1;
	UE_LOG(LogKeepersLight, Display, TEXT("WRECK %s %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"), *What);
}

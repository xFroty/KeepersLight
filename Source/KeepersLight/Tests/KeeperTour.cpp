#include "Tests/KeeperTour.h"

#include "Components/CapsuleComponent.h"
#include "Creature/KeeperCreature.h"
#include "DynamicRHI.h"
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
#include "Player/KeeperHUD.h"
#include "UI/SKeeperMenu.h"
#include "UnrealClient.h"
#include "World/KeeperFlare.h"
#include "World/KeeperGenerator.h"
#include "World/KeeperKeg.h"
#include "World/KeeperLamp.h"
#include "World/KeeperShip.h"

namespace
{
	/** Long enough for lighting and temporal effects to settle after a jump. */
	constexpr float Settle = 2.5f;
}

bool UKeeperTour::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("KeeperTour"));
#endif
}

TStatId UKeeperTour::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UKeeperTour, STATGROUP_Tickables);
}

void UKeeperTour::Tick(float DeltaSeconds)
{
	AKeeperCharacter* Player = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	if (!Player || !Player->GetController())
	{
		return;
	}
	if (Stops.IsEmpty())
	{
		Player->DisableInput(Cast<APlayerController>(Player->GetController()));
		Player->GetCharacterMovement()->DisableMovement();
		Player->SetActorEnableCollision(false);
		if (FParse::Param(FCommandLine::Get(), TEXT("KeeperTourReel")))
		{
			PlanReel();
		}
		else if (FParse::Param(FCommandLine::Get(), TEXT("KeeperTourFilm")))
		{
			PlanFilm();
		}
		else if (FParse::Param(FCommandLine::Get(), TEXT("KeeperTourFire")))
		{
			PlanFire();
		}
		else
		{
			Plan();
		}
		MoveTo(Stops[0]);
	}

	for (const TWeakObjectPtr<AKeeperCreature>& Creature : Alight)
	{
		if (Creature.IsValid() && !Creature->IsDead())
		{
			Creature->Burn(0.f, false);
		}
	}

	Waited += DeltaSeconds;
	if (!Stops.IsValidIndex(Next))
	{
		if (Waited > 2.f)
		{
			UE_LOG(LogKeepersLight, Display, TEXT("TOUR DONE"));
			FPlatformMisc::RequestExit(false);
		}
		return;
	}

	if (!bArrived && Waited >= 0.f)
	{
		bArrived = true;
		MoveTo(Stops[Next]);
		if (Stops[Next].Prepare)
		{
			Stops[Next].Prepare();
		}
	}
	if (bArrived && Waited >= Settle + Stops[Next].Linger - 0.5f)
	{
		GpuMs += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
		++GpuFrames;
		// -KeeperProfileGpu writes where the time of one frame went into the log, once at every stop.
		if (GpuFrames == 3 && FParse::Param(FCommandLine::Get(), TEXT("KeeperProfileGpu")))
		{
			UE_LOG(LogKeepersLight, Display, TEXT("PROFILE %s"), *Stops[Next].Name);
			GEngine->Exec(GetWorld(), TEXT("ProfileGPU"));
		}
	}
	if (bArrived && Waited >= Settle + Stops[Next].Linger)
	{
		const bool bFilm = Stops[Next].Frames > 0;
		if (bFilm && Stops[Next].bMoves)
		{
			// Eased at both ends, so a shot starts and stops without a jolt.
			const float Along = FMath::SmoothStep(0.f, 1.f, static_cast<float>(Filmed) / FMath::Max(1, Stops[Next].Frames - 1));
			Place(FMath::Lerp(Stops[Next].Eye, Stops[Next].EyeEnd, Along), FMath::Lerp(Stops[Next].Target, Stops[Next].TargetEnd, Along));
		}
		const FString File = FPaths::ProjectSavedDir() / TEXT("Tour")
			/ (bFilm ? FString::Printf(TEXT("%s_%03d.png"), *Stops[Next].Name, Filmed) : Stops[Next].Name + TEXT(".png"));
		FScreenshotRequest::RequestScreenshot(File, Stops[Next].bInterface, false);
		if (bFilm && ++Filmed < Stops[Next].Frames)
		{
			return;
		}
		Filmed = 0;
		UE_LOG(LogKeepersLight, Display, TEXT("TOUR %s fps=%.0f gpu=%.1fms"), *Stops[Next].Name,
			1.f / FMath::Max(DeltaSeconds, 0.001f), GpuMs / FMath::Max(1, GpuFrames));
		GpuMs = 0.f;
		GpuFrames = 0;
		++Next;
		bArrived = false;
		// Give the screenshot a moment before the camera leaves.
		Waited = -0.3f;
	}
}

void UKeeperTour::MoveTo(const FStop& Stop)
{
	Place(Stop.Eye, Stop.Target);
}

void UKeeperTour::Place(const FVector& Eye, const FVector& Target)
{
	AKeeperCharacter* Player = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	Player->SetActorLocation(Eye - FVector(0.f, 0.f, KeeperMetrics::EyeHeight));
	Player->GetController()->SetControlRotation((Target - Eye).Rotation());
}

void UKeeperTour::Plan()
{
	const auto Add = [this](const TCHAR* Name, const FVector& Eye, const FVector& Target,
		TFunction<void()> Prepare = nullptr, bool bInterface = false)
	{
		Stops.Add({ Name, Eye, Target, MoveTemp(Prepare), bInterface });
	};

	// With -KeeperTourTitle the tour starts on the title screen and begins the run from it.
	const bool bTitle = FParse::Param(FCommandLine::Get(), TEXT("KeeperTourTitle"));
	if (bTitle)
	{
		// The same view without the menu, which Tools/make_branding.py cuts the splash from.
		Add(TEXT("00_poster"), FVector(-700, 0, 265), FVector(900, 0, 700));
		Add(TEXT("00_title"), FVector(-700, 0, 265), FVector(900, 0, 700), nullptr, true);
	}
	Add(TEXT("01_start"), FVector(-700, 0, 265), FVector(900, 0, 700), [this, bTitle]
	{
		if (bTitle)
		{
			Cast<AKeeperHUD>(GetWorld()->GetFirstPlayerController()->GetHUD())->Begin();
		}
	}, true);
	// The menu pages, which nothing else ever opens.
	for (const TPair<const TCHAR*, EKeeperMenuPage>& Page : { TPair<const TCHAR*, EKeeperMenuPage>(TEXT("01b_howto"), EKeeperMenuPage::HowToPlay),
		TPair<const TCHAR*, EKeeperMenuPage>(TEXT("01c_settings"), EKeeperMenuPage::Settings),
		TPair<const TCHAR*, EKeeperMenuPage>(TEXT("01d_pause"), EKeeperMenuPage::Pause),
		TPair<const TCHAR*, EKeeperMenuPage>(TEXT("01e_credits"), EKeeperMenuPage::Credits) })
	{
		Add(Page.Key, FVector(-700, 0, 265), FVector(900, 0, 700), [this, Which = Page.Value]
		{
			Cast<AKeeperHUD>(GetWorld()->GetFirstPlayerController()->GetHUD())->ShowPage(Which);
		}, true);
	}
	Add(TEXT("02_aerial"), FVector(-6800, -4800, 3600), FVector(0, 0, 0), [this]
	{
		Cast<AKeeperHUD>(GetWorld()->GetFirstPlayerController()->GetHUD())->Resume();
	});
	Add(TEXT("03_shore"), FVector(-2500, -2200, 270), FVector(-3600, -3000, 40));
	Add(TEXT("04_yard"), FVector(-420, -80, 280), FVector(250, -700, 120));
	Add(TEXT("04b_shed"), FVector(560, -360, 270), FVector(130, -790, 150));
	Add(TEXT("05_pier"), FVector(-2600, -600, 330), FVector(-3900, 100, 60));
	Add(TEXT("06_pickup"), FVector(-1260, 220, 235), FVector(-1100, 300, 110));
	Add(TEXT("07_tower"), FVector(150, 520, 270), FVector(900, 0, 1300));
	Add(TEXT("08_sea"), FVector(2900, 1900, 420), FVector(9000, 4000, 0));

	Add(TEXT("09_night_dark"), FVector(-700, 0, 265), FVector(900, 0, 700), [this]
	{
		GetWorld()->GetAuthGameMode<AKeeperGameMode>()->bStormDamage = false;
		GetWorld()->GetAuthGameMode<AKeeperGameMode>()->bStalker = false;
		GetWorld()->GetAuthGameMode<AKeeperGameMode>()->bVessels = false;
		GetWorld()->GetGameState<AKeeperGameState>()->SkipPhase();
	}, true);
	Add(TEXT("10_night_lit"), FVector(-700, 0, 265), FVector(900, 0, 700), [this]
	{
		AKeeperCharacter* Player = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
		Player->AddResource(EKeeperResource::Scrap, 3);
		Player->AddResource(EKeeperResource::Fuel, 3);
		Player->AddResource(EKeeperResource::Wood, 9);
		for (TActorIterator<AKeeperGenerator> It(GetWorld()); It; ++It)
		{
			It->Interact(*Player);
			It->Interact(*Player);
			It->Interact(*Player);
		}
		for (TActorIterator<AKeeperLamp> It(GetWorld()); It; ++It)
		{
			It->Interact(*Player);
			It->Interact(*Player);
		}
	});
	Add(TEXT("11_night_fire"), FVector(-1130, 720, 260), FVector(-900, 900, 170));

	// A keg going up, caught at a few moments. A negative linger shoots before the usual settling time.
	for (TActorIterator<AKeeperKeg> It(GetWorld()); It; ++It)
	{
		const FVector Keg = It->GetActorLocation();
		const FVector Eye = Keg + (-Keg).GetSafeNormal2D() * 1150.f + FVector(0.f, 0.f, 175.f);
		const FVector Target = Keg + FVector(0.f, 0.f, 220.f);
		TWeakObjectPtr<AKeeperKeg> Which = *It;
		const auto Shot = [this, &Add, &Eye, &Target](const TCHAR* Name, float After, TFunction<void()> Prepare)
		{
			Add(Name, Eye, Target, MoveTemp(Prepare), false);
			Stops.Last().Linger = After - Settle;
		};
		Shot(TEXT("11b_keg"), Settle, nullptr);
		Shot(TEXT("11c_blast_flash"), 0.12f, [Which] { if (Which.IsValid()) { Which->Light(); } });
		Shot(TEXT("11d_blast_ball"), 0.2f, nullptr);
		Shot(TEXT("11e_blast_rise"), 0.55f, nullptr);
		Shot(TEXT("11f_blast_pool"), 2.2f, nullptr);
		break;
	}
	Add(TEXT("12_night_creature"), FVector(-2600, -1200, 265), FVector(-2270, -1200, 220), [this]
	{
		// Creatures arrive one by one; the earlier stops gave the first one time.
		AKeeperCharacter* Player = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
		Player->SetFlashlight(true);
		for (AKeeperCreature* Creature : GetWorld()->GetAuthGameMode<AKeeperGameMode>()->GetCreatures())
		{
			// Held still for its portrait.
			Creature->SetActorTickEnabled(false);
			Creature->GetCharacterMovement()->DisableMovement();
			Creature->SetActorLocationAndRotation(FVector(-2270, -1200, 205), FRotator(0.f, 180.f, 0.f));
		}
	});
	// The lamp from below, sweeping.
	Add(TEXT("12b_night_beam"), FVector(-1500, 900, 250), FVector(900, 0, 1500), [this]
	{
		Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0))->SetFlashlight(false);
	});
	Add(TEXT("13_night_aerial"), FVector(-5200, -3800, 2600), FVector(200, 0, 300), [this]
	{
		Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0))->SetFlashlight(false);
	});
	Add(TEXT("14_night_shore"), FVector(-2500, -2200, 270), FVector(-3600, -3000, 40), [this]
	{
		Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0))->SetFlashlight(true);
	}, true);
	Add(TEXT("15_fusebox"), FVector(300, -520, 260), FVector(694, -165, 250), [this]
	{
		GetWorld()->GetAuthGameMode<AKeeperGameMode>()->Strike(EKeeperStormEvent::BreakerTrips);
	}, true);
	// The last night: the Marigold is out there. Then the ending.
	Add(TEXT("16_ship"), FVector(900, 380, 2150), FVector(2600, 12500, 600), [this]
	{
		AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
		while (State->IsPlaying() && !(State->IsNight() && State->GetClock().DayNumber == 3))
		{
			State->SkipPhase();
		}
		if (AKeeperShip* Ship = GetWorld()->GetAuthGameMode<AKeeperGameMode>()->GetShip())
		{
			Ship->SetActorLocation(FVector(2600, 12500, 40));
			Ship->Sail(FVector(170, 0, 0));
		}
	}, true);
	// Under the shed roof in a storm: the rain has to stay outside.
	Add(TEXT("16b_night_shed"), FVector(420, -730, 262), FVector(150, -380, 215), [this]
	{
		Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0))->SetFlashlight(true);
	});
	Add(TEXT("17_won"), FVector(-700, 0, 265), FVector(900, 0, 700), [this]
	{
		GetWorld()->GetGameState<AKeeperGameState>()->SkipPhase();
	}, true);
	Stops.Last().Linger = 11.f;
}

AKeeperCreature* UKeeperTour::Pose(EKeeperBreed Breed, const FVector& Ground, float Yaw)
{
	AKeeperCreature* Creature = GetWorld()->GetAuthGameMode<AKeeperGameMode>()->SpawnCreature(Breed,
		Ground + FVector(0.f, 0.f, 110.f));
	if (Creature)
	{
		Creature->bDares = false;
		Creature->GetCharacterMovement()->DisableMovement();
		const float Half = Creature->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		Creature->SetActorLocationAndRotation(Ground + FVector(0.f, 0.f, Half + 2.f), FRotator(0.f, Yaw, 0.f));
	}
	return Creature;
}

void UKeeperTour::ClearShore()
{
	Alight.Reset();
	for (TActorIterator<AKeeperCreature> It(GetWorld()); It; ++It)
	{
		It->Destroy();
	}
}

void UKeeperTour::PlanFilm()
{
	// The same corners as the fire tour, each held still while it is filmed.
	const auto Add = [this](const TCHAR* Name, const FVector& Eye, const FVector& Target, float After, int32 Frames,
		TFunction<void()> Prepare)
	{
		Stops.Add({ Name, Eye, Target, MoveTemp(Prepare), false, After - Settle, Frames });
	};
	const auto Ground = [this](float X, float Y)
	{
		FHitResult Hit;
		const bool bHit = GetWorld()->LineTraceSingleByObjectType(Hit, FVector(X, Y, 2000.f), FVector(X, Y, -500.f),
			FCollisionObjectQueryParams(ECC_WorldStatic));
		return FVector(X, Y, bHit ? Hit.Location.Z : 100.f);
	};
	const auto Up = [](float Z) { return FVector(0.f, 0.f, Z); };

	FVector Barrel(-900.f, 900.f, 100.f);
	float Nearest = MAX_flt;
	for (TActorIterator<AKeeperLamp> It(GetWorld()); It; ++It)
	{
		const float Distance = FVector::Dist2D(It->GetActorLocation(), FVector(-900.f, 900.f, 0.f));
		if (Distance < Nearest)
		{
			Nearest = Distance;
			Barrel = It->GetActorLocation();
		}
	}
	Add(TEXT("barrel"), Barrel + FVector(-0.79f, -0.62f, 0.f) * 270.f + Up(155.f), Barrel + Up(145.f), 4.f, 90, [this]
	{
		AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>();
		Mode->bStormDamage = false;
		Mode->bWaves = false;
		Mode->bStalker = false;
		Mode->bVessels = false;
		GetWorld()->GetGameState<AKeeperGameState>()->SkipPhase();
		AKeeperCharacter* Player = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
		Player->AddResource(EKeeperResource::Wood, 18);
		for (TActorIterator<AKeeperLamp> It(GetWorld()); It; ++It)
		{
			It->Interact(*Player);
			It->Interact(*Player);
			It->Interact(*Player);
		}
		ClearShore();
	});

	const FVector Stage = Ground(-2270.f, -1200.f);
	Add(TEXT("drowned"), Stage + FVector(-330.f, 0.f, 150.f), Stage + Up(110.f), 4.f, 60, [this, Stage]
	{
		ClearShore();
		if (AKeeperCreature* Model = Pose(EKeeperBreed::Drowned, Stage, 180.f))
		{
			Model->Burn(Model->GetVitality() * 0.5f, false);
			Alight.Add(Model);
		}
	});

	for (TActorIterator<AKeeperKeg> It(GetWorld()); It; ++It)
	{
		const FVector Keg = It->GetActorLocation();
		TWeakObjectPtr<AKeeperKeg> Which = *It;
		Add(TEXT("pool"), Keg + (-Keg).GetSafeNormal2D() * 620.f + Up(200.f), Keg + Up(120.f), 4.f, 60, [this, Which]
		{
			ClearShore();
			if (Which.IsValid())
			{
				Which->Light();
			}
		});
		break;
	}

	const FVector Spot = Ground(-1750.f, -1000.f);
	Add(TEXT("flare"), Spot + FVector(-260.f, 0.f, 120.f), Spot + Up(50.f), 3.f, 45, [this, Spot]
	{
		GetWorld()->SpawnActor<AKeeperFlare>(Spot + FVector(0.f, 0.f, 25.f), FRotator::ZeroRotator);
	});
}

void UKeeperTour::PlanReel()
{
	// Each shot is held for Wait seconds after it is set up, then filmed while the camera moves.
	const auto Shot = [this](const TCHAR* Name, const FVector& Eye, const FVector& Target, const FVector& EyeEnd,
		const FVector& TargetEnd, float Seconds, float Wait, TFunction<void()> Prepare)
	{
		FStop Stop{ Name, Eye, Target, MoveTemp(Prepare), false, Wait - Settle, FMath::RoundToInt(Seconds * 30.f) };
		Stop.EyeEnd = EyeEnd;
		Stop.TargetEnd = TargetEnd;
		Stop.bMoves = true;
		Stops.Add(MoveTemp(Stop));
	};
	const auto Ground = [this](float X, float Y)
	{
		FHitResult Hit;
		const bool bHit = GetWorld()->LineTraceSingleByObjectType(Hit, FVector(X, Y, 2000.f), FVector(X, Y, -500.f),
			FCollisionObjectQueryParams(ECC_WorldStatic));
		return FVector(X, Y, bHit ? Hit.Location.Z : 100.f);
	};
	const auto Up = [](float Z) { return FVector(0.f, 0.f, Z); };

	FVector Barrel(-900.f, 900.f, 100.f);
	float Nearest = MAX_flt;
	for (TActorIterator<AKeeperLamp> It(GetWorld()); It; ++It)
	{
		const float Distance = FVector::Dist2D(It->GetActorLocation(), FVector(-900.f, 900.f, 0.f));
		if (Distance < Nearest)
		{
			Nearest = Distance;
			Barrel = It->GetActorLocation();
		}
	}
	const FVector Off = FVector(-0.79f, -0.62f, 0.f);

	// The island at night with the tower lit and the barrels burning, from high up.
	Shot(TEXT("r01_aerial"), FVector(-5200.f, -3800.f, 2600.f), FVector(200.f, 0.f, 300.f),
		FVector(-3600.f, -2700.f, 1750.f), FVector(300.f, 0.f, 650.f), 4.5f, 6.f, [this]
	{
		AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>();
		Mode->bStormDamage = false;
		Mode->bWaves = false;
		Mode->bStalker = false;
		Mode->bVessels = false;
		GetWorld()->GetGameState<AKeeperGameState>()->SkipPhase();
		AKeeperCharacter* Player = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
		Player->AddResource(EKeeperResource::Scrap, 3);
		Player->AddResource(EKeeperResource::Fuel, 3);
		Player->AddResource(EKeeperResource::Wood, 18);
		for (TActorIterator<AKeeperGenerator> It(GetWorld()); It; ++It)
		{
			It->Interact(*Player);
			It->Interact(*Player);
			It->Interact(*Player);
		}
		for (TActorIterator<AKeeperLamp> It(GetWorld()); It; ++It)
		{
			It->Interact(*Player);
			It->Interact(*Player);
			It->Interact(*Player);
		}
		ClearShore();
		// No hands, torch or markers in the picture: the camera is not the keeper's eyes here.
		Player->SetActorHiddenInGame(true);
		if (AHUD* Hud = GetWorld()->GetFirstPlayerController()->GetHUD())
		{
			Hud->bShowHUD = false;
		}
	});
	// The lamp's beam from the foot of the tower.
	Shot(TEXT("r02_beam"), FVector(-1500.f, 900.f, 250.f), FVector(900.f, 0.f, 1500.f),
		FVector(-1150.f, 520.f, 250.f), FVector(900.f, 0.f, 1750.f), 3.5f, 0.3f, nullptr);
	Shot(TEXT("r03_barrel"), Barrel + Off * 300.f + Up(165.f), Barrel + Up(150.f),
		Barrel + Off * 200.f + Up(150.f), Barrel + Up(175.f), 3.5f, 0.3f, nullptr);

	// Something that does not fear the light, walking out of the dark, burning.
	const FVector Stage = Ground(-2270.f, -1200.f);
	const FVector Watch = Stage + FVector(-420.f, 150.f, 170.f);
	Shot(TEXT("r04_brute"), Watch, Stage + FVector(100.f, 0.f, 130.f),
		Watch + FVector(-400.f, 60.f, 0.f), Stage + FVector(-120.f, 0.f, 140.f), 4.f, 0.5f, [this, Ground]
	{
		ClearShore();
		if (AKeeperCreature* Brute = Pose(EKeeperBreed::Brute, Ground(-1950.f, -1200.f), 180.f))
		{
			Brute->Burn(Brute->GetVitality() * 0.4f, false);
			Alight.Add(Brute);
			Brute->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		}
	});

	// A keg going up: a moment of waiting, then the blast and the fire that stays.
	for (TActorIterator<AKeeperKeg> It(GetWorld()); It; ++It)
	{
		const FVector Keg = It->GetActorLocation();
		const FVector Back = (-Keg).GetSafeNormal2D();
		TWeakObjectPtr<AKeeperKeg> Which = *It;
		Shot(TEXT("r05_keg"), Keg + Back * 1150.f + Up(175.f), Keg + Up(220.f),
			Keg + Back * 1050.f + Up(185.f), Keg + Up(230.f), 1.2f, 0.4f, [this] { ClearShore(); });
		Shot(TEXT("r06_blast"), Keg + Back * 1050.f + Up(185.f), Keg + Up(230.f),
			Keg + Back * 800.f + Up(260.f), Keg + Up(340.f), 5.f, 0.12f, [Which]
		{
			if (Which.IsValid())
			{
				Which->Light();
			}
		});
		break;
	}

	// A flare going off on the shore.
	const FVector Spot = Ground(-1750.f, -1000.f);
	Shot(TEXT("r07_flare"), Spot + FVector(-260.f, 0.f, 120.f), Spot + Up(50.f),
		Spot + FVector(-190.f, 70.f, 140.f), Spot + Up(120.f), 3.2f, 0.4f, [this, Spot]
	{
		GetWorld()->SpawnActor<AKeeperFlare>(Spot + FVector(0.f, 0.f, 25.f), FRotator::ZeroRotator);
	});
}

void UKeeperTour::PlanFire()
{
	// A negative linger shoots before the usual settling time, so After is simply seconds from arriving.
	const auto Add = [this](const FString& Name, const FVector& Eye, const FVector& Target, float After,
		TFunction<void()> Prepare = nullptr)
	{
		Stops.Add({ Name, Eye, Target, MoveTemp(Prepare), false, After - Settle });
	};
	const auto Ground = [this](float X, float Y)
	{
		FHitResult Hit;
		const bool bHit = GetWorld()->LineTraceSingleByObjectType(Hit, FVector(X, Y, 2000.f), FVector(X, Y, -500.f),
			FCollisionObjectQueryParams(ECC_WorldStatic));
		return FVector(X, Y, bHit ? Hit.Location.Z : 100.f);
	};
	const auto Up = [](float Z) { return FVector(0.f, 0.f, Z); };

	FVector Barrel(-900.f, 900.f, 100.f);
	float Nearest = MAX_flt;
	for (TActorIterator<AKeeperLamp> It(GetWorld()); It; ++It)
	{
		const float Distance = FVector::Dist2D(It->GetActorLocation(), FVector(-900.f, 900.f, 0.f));
		if (Distance < Nearest)
		{
			Nearest = Distance;
			Barrel = It->GetActorLocation();
		}
	}
	const FVector Off = FVector(-0.79f, -0.62f, 0.f);

	Add(TEXT("f00_barrel_lit"), Barrel + Off * 290.f + Up(165.f), Barrel + Up(130.f), 3.f, [this]
	{
		AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>();
		Mode->bStormDamage = false;
		Mode->bWaves = false;
		Mode->bStalker = false;
		Mode->bVessels = false;
		GetWorld()->GetGameState<AKeeperGameState>()->SkipPhase();
		AKeeperCharacter* Player = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
		Player->AddResource(EKeeperResource::Wood, 18);
		for (TActorIterator<AKeeperLamp> It(GetWorld()); It; ++It)
		{
			It->Interact(*Player);
			It->Interact(*Player);
			It->Interact(*Player);
		}
		ClearShore();
	});
	for (const TCHAR* Name : { TEXT("f01_barrel_a"), TEXT("f02_barrel_b"), TEXT("f03_barrel_c") })
	{
		Add(Name, Barrel + Off * 290.f + Up(165.f), Barrel + Up(130.f), 0.12f);
	}
	Add(TEXT("f04_barrel_side"), Barrel + FVector(0.6f, -0.8f, 0.f) * 230.f + Up(135.f), Barrel + Up(140.f), 2.f);
	Add(TEXT("f05_barrel_far"), Barrel + Off * 1000.f + Up(190.f), Barrel + Up(260.f), 2.5f);

	// The shore the drowned stand on for their pictures.
	const FVector Stage = Ground(-2270.f, -1200.f);
	const FVector Front = Stage + FVector(-330.f, 0.f, 150.f);
	const TSharedRef<TWeakObjectPtr<AKeeperCreature>> Model = MakeShared<TWeakObjectPtr<AKeeperCreature>>();
	Add(TEXT("c00_drowned_cold"), Front, Stage + Up(100.f), 3.6f, [this, Stage, Model]
	{
		ClearShore();
		*Model = Pose(EKeeperBreed::Drowned, Stage, 180.f);
	});
	Add(TEXT("c01_drowned_a"), Front, Stage + Up(100.f), 1.6f, [this, Model]
	{
		if (Model->IsValid())
		{
			(*Model)->Burn((*Model)->GetVitality() * 0.5f, false);
			Alight.Add(*Model);
		}
	});
	Add(TEXT("c02_drowned_b"), Front, Stage + Up(100.f), 0.12f);
	Add(TEXT("c03_drowned_c"), Front, Stage + Up(100.f), 0.12f);
	Add(TEXT("c04_drowned_side"), Stage + FVector(-60.f, -300.f, 150.f), Stage + Up(105.f), 1.5f);
	Add(TEXT("c05_drowned_far"), Stage + FVector(-850.f, 120.f, 180.f), Stage + Up(110.f), 1.5f);

	const FVector Row = Stage + FVector(-760.f, 0.f, 190.f);
	Add(TEXT("c06_breeds_cold"), Row, Stage + Up(140.f), 3.6f, [this, Ground]
	{
		ClearShore();
		const EKeeperBreed Kinds[] = { EKeeperBreed::Skitter, EKeeperBreed::Drowned, EKeeperBreed::Brute, EKeeperBreed::Captain };
		const float Across[] = { -330.f, -160.f, 60.f, 350.f };
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Pose(Kinds[Index], Ground(-2270.f, -1200.f + Across[Index]), 180.f);
		}
	});
	Add(TEXT("c07_breeds_alight"), Row, Stage + Up(140.f), 1.6f, [this]
	{
		for (TActorIterator<AKeeperCreature> It(GetWorld()); It; ++It)
		{
			It->Burn(It->GetVitality() * 0.45f, false);
			Alight.Add(*It);
		}
	});

	// One that does not fear light, walking straight at the camera as it burns.
	const FVector Watch = Stage + FVector(-420.f, 150.f, 170.f);
	Add(TEXT("c08_walk_cold"), Watch, Stage + FVector(100.f, 0.f, 130.f), 3.6f, [this, Ground]
	{
		ClearShore();
		Pose(EKeeperBreed::Brute, Ground(-2000.f, -1200.f), 180.f);
	});
	Add(TEXT("c09_walk_a"), Watch, Stage + FVector(100.f, 0.f, 130.f), 1.1f, [this]
	{
		for (TActorIterator<AKeeperCreature> It(GetWorld()); It; ++It)
		{
			It->Burn(It->GetVitality() * 0.4f, false);
			Alight.Add(*It);
			It->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		}
	});
	Add(TEXT("c10_walk_b"), Watch, Stage + FVector(100.f, 0.f, 130.f), 0.15f);
	Add(TEXT("c11_walk_c"), Watch, Stage + FVector(100.f, 0.f, 130.f), 0.15f);

	Add(TEXT("c12_dying_cold"), Front, Stage + Up(100.f), 3.6f, [this, Stage, Model]
	{
		ClearShore();
		*Model = Pose(EKeeperBreed::Drowned, Stage, 180.f);
	});
	Add(TEXT("c13_dying_a"), Front, Stage + Up(100.f), 0.25f, [Model]
	{
		if (Model->IsValid())
		{
			(*Model)->Burn(100000.f, false);
		}
	});
	Add(TEXT("c14_dying_b"), Front, Stage + Up(100.f), 0.15f);
	Add(TEXT("c15_dying_c"), Front, Stage + Up(100.f), 0.15f);

	for (TActorIterator<AKeeperKeg> It(GetWorld()); It; ++It)
	{
		const FVector Keg = It->GetActorLocation();
		const FVector Back = (-Keg).GetSafeNormal2D();
		const FVector Eye = Keg + Back * 1150.f + Up(175.f);
		const FVector Close = Keg + Back * 620.f + Up(200.f);
		TWeakObjectPtr<AKeeperKeg> Which = *It;
		Add(TEXT("p00_keg"), Eye, Keg + Up(220.f), 2.f, [this] { ClearShore(); });
		Add(TEXT("p01_blast"), Eye, Keg + Up(220.f), 0.25f, [Which] { if (Which.IsValid()) { Which->Light(); } });
		Add(TEXT("p02_rise"), Eye, Keg + Up(220.f), 0.4f);
		Add(TEXT("p03_pool_a"), Close, Keg + Up(110.f), 0.9f);
		Add(TEXT("p04_pool_b"), Close, Keg + Up(110.f), 0.12f);
		Add(TEXT("p05_pool_c"), Close, Keg + Up(110.f), 0.12f);
		Add(TEXT("p06_column"), Eye, Keg + Up(300.f), 1.6f);
		break;
	}

	const FVector Spot = Ground(-1750.f, -1000.f);
	Add(TEXT("l01_flare_a"), Spot + FVector(-260.f, 0.f, 120.f), Spot + Up(50.f), 2.2f, [this, Spot]
	{
		GetWorld()->SpawnActor<AKeeperFlare>(Spot + FVector(0.f, 0.f, 25.f), FRotator::ZeroRotator);
	});
	Add(TEXT("l02_flare_b"), Spot + FVector(-260.f, 0.f, 120.f), Spot + Up(50.f), 0.12f);
}

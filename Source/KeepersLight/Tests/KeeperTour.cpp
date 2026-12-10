#include "Tests/KeeperTour.h"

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
#include "Player/KeeperHUD.h"
#include "UI/SKeeperMenu.h"
#include "UnrealClient.h"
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
		Plan();
		MoveTo(Stops[0]);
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
	if (bArrived && Waited >= Settle + Stops[Next].Linger)
	{
		const FString File = FPaths::ProjectSavedDir() / TEXT("Tour") / (Stops[Next].Name + TEXT(".png"));
		FScreenshotRequest::RequestScreenshot(File, Stops[Next].bInterface, false);
		UE_LOG(LogKeepersLight, Display, TEXT("TOUR %s fps=%.0f"), *Stops[Next].Name, 1.f / FMath::Max(DeltaSeconds, 0.001f));
		++Next;
		bArrived = false;
		// Give the screenshot a moment before the camera leaves.
		Waited = -0.3f;
	}
}

void UKeeperTour::MoveTo(const FStop& Stop)
{
	AKeeperCharacter* Player = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	Player->SetActorLocation(Stop.Eye - FVector(0.f, 0.f, KeeperMetrics::EyeHeight));
	Player->GetController()->SetControlRotation((Stop.Target - Stop.Eye).Rotation());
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

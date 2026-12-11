#include "Tests/KeeperStalkerCheck.h"

#include "Creature/KeeperCreature.h"
#include "Creature/KeeperStalker.h"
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
#include "Rules/KeeperStalkerRules.h"
#include "UnrealClient.h"
#include "World/KeeperGenerator.h"
#include "World/KeeperLamp.h"

namespace
{
	/** Open ground on the west shore, out of reach of every lamp. */
	const FVector StalkerCheckDark(-2600.f, -1200.f, 200.f);
}

bool UKeeperStalkerCheck::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("KeeperStalkerCheck"));
#endif
}

TStatId UKeeperStalkerCheck::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UKeeperStalkerCheck, STATGROUP_Tickables);
}

void UKeeperStalkerCheck::Tick(float DeltaSeconds)
{
	if (!Player() || !Player()->GetController() || !State() || !State()->HasStarted() || !Stalker())
	{
		return;
	}
	if (Steps.IsEmpty())
	{
		Player()->DisableInput(Cast<APlayerController>(Player()->GetController()));
		BuildSteps();
	}
	if (!Steps.IsValidIndex(Next))
	{
		return;
	}
	Waited += DeltaSeconds;
	if (Waited >= Steps[Next].Delay || (Steps[Next].Until && Steps[Next].Until()))
	{
		Since = Waited;
		Waited = 0.f;
		Steps[Next++].Run();
	}
}

void UKeeperStalkerCheck::BuildSteps()
{
	// Shaders and lighting settle first.
	Add(8.f, [this]
	{
		AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>();
		Mode->bWaves = false;
		Mode->bStormDamage = false;
		State()->SetNightLength(900.f);
		State()->SkipPhase();
		Player()->SetActorLocation(StalkerCheckDark);
		Player()->GetController()->SetControlRotation(FRotator::ZeroRotator);
	});
	Add(3.f, [this]
	{
		Check(!Stalker()->IsAbroad(), TEXT("It is not there at the start of the first night"));
		Stalker()->StandAt(Ground(-1700.f, -1200.f), 180.f);
		Was = Stalker()->GetActorLocation();
	});
	Add(2.f, [this]
	{
		const float Walked = FVector::Dist2D(Was, Stalker()->GetActorLocation());
		Check(Walked > 250.f && Walked < 450.f, FString::Printf(TEXT("In the dark it walks at the keeper (%.0f cm in 2 s)"), Walked));
		LookAt(Stalker()->GetActorLocation());
		Player()->SetFlashlight(true);
	});
	Add(0.3f, [this] { Was = Stalker()->GetActorLocation(); });
	Add(2.f, [this]
	{
		Check(Stalker()->IsFrozen() && FVector::Dist(Was, Stalker()->GetActorLocation()) < 2.f,
			TEXT("The torch holds it stock still"));
		LookAt(Stalker()->GetActorLocation() + FVector(0.f, 0.f, 20.f));
	});
	Add(1.5f, [this] { Shot(TEXT("1_torch")); });

	// Near, and beside one of the drowned to tell them apart.
	Add(0.5f, [this]
	{
		Stalker()->StandAt(Ground(-2220.f, -1260.f), 180.f);
		AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>();
		const FVector Beside = Ground(-2220.f, -1100.f);
		if (AKeeperCreature* Drowned = Mode->SpawnCreature(EKeeperBreed::Drowned, Beside + FVector(0.f, 0.f, 110.f)))
		{
			Drowned->SetActorTickEnabled(false);
			Drowned->GetCharacterMovement()->DisableMovement();
			Drowned->SetActorLocationAndRotation(Beside + FVector(0.f, 0.f, 102.f), FRotator(0.f, 180.f, 0.f));
		}
		LookAt(FVector(-2220.f, -1190.f, Beside.Z + 140.f));
	});
	Add(2.5f, [this] { Shot(TEXT("2_beside_drowned")); });
	Add(0.5f, [this]
	{
		for (TActorIterator<AKeeperCreature> It(GetWorld()); It; ++It)
		{
			It->Destroy();
		}
		Player()->SetFlashlight(false);
		Stalker()->StandAt(Ground(-2000.f, -1200.f), 180.f);
		LookAt(Stalker()->GetActorLocation());
	});
	Add(0.4f, [this] { Shot(TEXT("3_dark")); });

	// A barrel fire does as well as the torch.
	Add(0.5f, [this]
	{
		TActorIterator<AKeeperLamp> Lamp(GetWorld());
		Player()->AddResource(EKeeperResource::Wood, 3);
		Lamp->Interact(*Player());
		Lamp->Interact(*Player());
		const FVector Barrel = Lamp->GetActorLocation();
		const FVector Beside = Barrel + (-Barrel).GetSafeNormal2D() * 280.f;
		Stalker()->StandAt(Ground(Beside.X, Beside.Y), (-Barrel).Rotation().Yaw);
		const FVector Off = Barrel + (-Barrel).GetSafeNormal2D() * 900.f;
		Player()->SetActorLocation(Ground(Off.X, Off.Y) + FVector(0.f, 0.f, 100.f));
		LookAt(Stalker()->GetActorLocation());
	});
	Add(0.5f, [this] { Was = Stalker()->GetActorLocation(); });
	Add(2.f, [this]
	{
		Check(Stalker()->IsFrozen() && FVector::Dist(Was, Stalker()->GetActorLocation()) < 2.f, TEXT("A barrel fire holds it too"));
		LookAt(Stalker()->GetActorLocation());
		Shot(TEXT("4_fire"));
	});
	// But a fire left burning does not keep it for ever.
	Add(12.f, [this]
	{
		const float In = Stalker()->GetReturnIn();
		Check(Stalker()->IsHidden() && In > 0.f,
			FString::Printf(TEXT("Held by a fire it goes back under (after %.0f s, back in %.0f s)"), Since, In));
	}, [this] { return Stalker()->IsHidden(); });

	// Left in the dark behind the keeper's back, it arrives.
	Add(0.5f, [this]
	{
		Player()->Rest();
		Player()->SetActorLocation(StalkerCheckDark);
		Player()->GetController()->SetControlRotation(FRotator(0.f, 180.f, 0.f));
		Stalker()->StandAt(Ground(-2050.f, -1200.f), 180.f);
		HealthBefore = Player()->GetHealth();
	});
	Add(8.f, [this]
	{
		const float Taken = HealthBefore - Player()->GetHealth();
		Check(FMath::IsNearlyEqual(Taken, KeeperStalkerRules::Blow(1), 1.f), FString::Printf(TEXT("Its blow takes %.0f health"), Taken));
	}, [this] { return Player()->GetHealth() < HealthBefore - 1.f; });
	Add(1.f, [this]
	{
		Check(!Stalker()->IsAbroad() && Stalker()->IsHidden(), TEXT("Then it is gone"));
		Check(Stalker()->GetReturnIn() < 0.f, TEXT("On the first night it does not come back"));
		// The lamp is fed, so that the ship does not strike while the stalker takes its time.
		for (TActorIterator<AKeeperGenerator> Generator(GetWorld()); Generator; ++Generator)
		{
			Player()->AddResource(EKeeperResource::Scrap, AKeeperGenerator::RepairScrap);
			Generator->Interact(*Player());
			for (int32 Can = 0; Can < 4; ++Can)
			{
				Player()->AddResource(EKeeperResource::Fuel, 1);
				Generator->Interact(*Player());
			}
		}
		// On to the second night, at its proper length.
		State()->SkipPhase();
		State()->SetNightLength(140.f);
		State()->SkipPhase();
		Player()->Rest();
		Player()->SetActorLocation(StalkerCheckDark);
	});
	Add(25.f, [this]
	{
		Check(Stalker()->IsAbroad(), FString::Printf(TEXT("On the second night it comes ashore early (after %.0f s)"), Since));
		Check(State()->GetSpeech().Contains(TEXT("burn")), TEXT("And the radio says so"));
		Shot(TEXT("5_radio"), true);
	}, [this] { return Stalker()->IsAbroad(); });
	Add(1.f, [this]
	{
		Stalker()->StandAt(Ground(-2430.f, -1200.f), 180.f);
		HealthBefore = Player()->GetHealth();
	});
	Add(6.f, [] {}, [this] { return Player()->GetHealth() < HealthBefore - 1.f; });
	Add(1.f, [this]
	{
		const float In = Stalker()->GetReturnIn();
		Check(!Stalker()->IsAbroad() && In > KeeperStalkerRules::ReturnSoonest - 2.f && In <= KeeperStalkerRules::ReturnLatest,
			FString::Printf(TEXT("It means to come again, in %.0f s"), In));
	});
	Add(45.f, [this]
	{
		Check(Stalker()->IsAbroad(), FString::Printf(TEXT("It comes out of the sea again (%.0f s later)"), Since + 1.f));
	}, [this] { return Stalker()->IsAbroad(); });
	Add(5.f, [this]
	{
		State()->SkipPhase();
	});
	Add(1.f, [this]
	{
		Check(!Stalker()->IsAbroad(), TEXT("At dawn it leaves"));
		UE_LOG(LogKeepersLight, Display, TEXT("STALKER DONE failures=%d"), Failures);
		FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
	});
}

void UKeeperStalkerCheck::Add(float Delay, TFunction<void()> Run, TFunction<bool()> Until)
{
	Steps.Add({ Delay, MoveTemp(Run), MoveTemp(Until) });
}

void UKeeperStalkerCheck::Check(bool bPassed, const FString& What)
{
	Failures += bPassed ? 0 : 1;
	UE_LOG(LogKeepersLight, Display, TEXT("STALKER %s %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"), *What);
}

void UKeeperStalkerCheck::Shot(const FString& Name, bool bInterface)
{
	FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Stalker") / (Name + TEXT(".png")), bInterface, false);
	UE_LOG(LogKeepersLight, Display, TEXT("STALKER shot %s"), *FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()));
}

AKeeperCharacter* UKeeperStalkerCheck::Player() const
{
	return Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
}

AKeeperGameState* UKeeperStalkerCheck::State() const
{
	return GetWorld()->GetGameState<AKeeperGameState>();
}

AKeeperStalker* UKeeperStalkerCheck::Stalker() const
{
	const AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>();
	return Mode ? Mode->GetStalker() : nullptr;
}

FVector UKeeperStalkerCheck::Ground(float X, float Y) const
{
	FHitResult Hit;
	const bool bHit = GetWorld()->LineTraceSingleByObjectType(Hit, FVector(X, Y, 2000.f), FVector(X, Y, -500.f),
		FCollisionObjectQueryParams(ECC_WorldStatic));
	return FVector(X, Y, bHit ? Hit.Location.Z : 100.f);
}

void UKeeperStalkerCheck::LookAt(const FVector& Target)
{
	const FVector Eyes = Player()->GetActorLocation() + FVector(0.f, 0.f, KeeperMetrics::EyeHeight);
	Player()->GetController()->SetControlRotation((Target - Eyes).Rotation());
}

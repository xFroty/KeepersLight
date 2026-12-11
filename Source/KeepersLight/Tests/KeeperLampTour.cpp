#include "Tests/KeeperLampTour.h"

#include "Components/CapsuleComponent.h"
#include "Creature/KeeperCreature.h"
#include "EngineUtils.h"
#include "Game/KeeperGameMode.h"
#include "Game/KeeperGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "KeepersLight.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Player/KeeperCharacter.h"
#include "UnrealClient.h"
#include "World/KeeperCrate.h"
#include "World/KeeperGenerator.h"
#include "World/KeeperLampWheel.h"
#include "World/KeeperLighthouse.h"
#include "World/KeeperVessel.h"
#include "World/KeeperVesselWatch.h"

namespace
{
	template <typename T>
	T* FirstInWorld(UWorld* World)
	{
		for (TActorIterator<T> It(World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}
}

bool UKeeperLampTour::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && FParse::Param(FCommandLine::Get(), TEXT("KeeperLampTour"));
#endif
}

TStatId UKeeperLampTour::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UKeeperLampTour, STATGROUP_Tickables);
}

void UKeeperLampTour::Tick(float DeltaSeconds)
{
	if (!Player() || !State() || !Player()->GetController() || !Wheel())
	{
		return;
	}
	if (Steps.IsEmpty())
	{
		BuildSteps();
	}
	if (!Steps.IsValidIndex(Next))
	{
		return;
	}
	Waited += DeltaSeconds;
	if (Waited >= Steps[Next].Delay)
	{
		Waited = 0.f;
		Steps[Next++].Run();
	}
}

AKeeperCharacter* UKeeperLampTour::Player() const
{
	return Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
}

AKeeperGameState* UKeeperLampTour::State() const
{
	return GetWorld()->GetGameState<AKeeperGameState>();
}

AKeeperLampWheel* UKeeperLampTour::Wheel() const
{
	return FirstInWorld<AKeeperLampWheel>(GetWorld());
}

void UKeeperLampTour::Add(float Delay, TFunction<void()> Run)
{
	Steps.Add({ Delay, MoveTemp(Run) });
}

void UKeeperLampTour::Check(bool bPassed, const FString& What)
{
	Failures += bPassed ? 0 : 1;
	UE_LOG(LogKeepersLight, Display, TEXT("LAMPTOUR %s %s"), bPassed ? TEXT("PASS") : TEXT("FAIL"), *What);
}

void UKeeperLampTour::Shot(const FString& Name)
{
	FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("LampTour") / (Name + TEXT(".png")), true, false);
}

void UKeeperLampTour::Key(const FKey& Pressed, bool bDown)
{
	Cast<APlayerController>(Player()->GetController())->InputKey(
		FInputKeyEventArgs::CreateSimulated(Pressed, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
}

void UKeeperLampTour::Face(const FVector& Target)
{
	const FVector Eyes = Player()->GetActorLocation() + FVector(0.f, 0.f, 68.f);
	Player()->GetController()->SetControlRotation((Target - Eyes).Rotation());
}

void UKeeperLampTour::StandAtDoor()
{
	const FVector Door = Wheel()->GetActorLocation();
	Player()->SetActorLocation(FVector(Door.X - 150.f, Door.Y, Door.Z - 60.f));
}

void UKeeperLampTour::FaceDoor()
{
	Face(Wheel()->GetActorLocation());
}

void UKeeperLampTour::SendVessel(bool bReal)
{
	AKeeperVesselWatch* Watch = FirstInWorld<AKeeperVesselWatch>(GetWorld());
	Vessel = Watch ? Watch->Launch(bReal) : nullptr;
	Check(Vessel.IsValid(), TEXT("A vessel can be sent"));
	AimAtVessel(1400.f);
}

void UKeeperLampTour::AimAtVessel(float Aside)
{
	if (Vessel.IsValid())
	{
		const FVector Middle = Vessel->GetMiddle();
		const FVector Across = FVector(-Middle.Y, Middle.X, 0.f).GetSafeNormal();
		Wheel()->AimAt(Middle + Across * Aside);
	}
}

void UKeeperLampTour::BuildSteps()
{
	Add(1.f, [this]
	{
		AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>();
		Mode->bStormDamage = false;
		Mode->bWaves = false;
		Mode->bDares = false;
		Mode->bVessels = false;
		State()->SetNightLength(900.f);
		StandAtDoor();
	});
	Add(1.f, [this] { FaceDoor(); });
	Add(0.3f, [this]
	{
		Check(Player()->GetFocused() == Wheel(), TEXT("The tower door is the lamp's wheel"));
		Check(!Wheel()->GetPrompt(*Player()).Contains(TEXT("[E]")), TEXT("No lamp to take without power"));
		AKeeperGenerator* Generator = FirstInWorld<AKeeperGenerator>(GetWorld());
		Player()->AddResource(EKeeperResource::Scrap, AKeeperGenerator::RepairScrap);
		Generator->Interact(*Player());
		Player()->AddResource(EKeeperResource::Fuel, 3);
		for (int32 Can = 0; Can < 3; ++Can)
		{
			Generator->Interact(*Player());
		}
		State()->SkipPhase();
	});
	// Long enough for shaders and exposure to settle.
	Add(10.f, [this] { StandAtDoor(); });
	Add(0.8f, [this] { FaceDoor(); });
	Add(0.5f, [this]
	{
		Check(Wheel()->GetPrompt(*Player()).Contains(TEXT("Take the lamp")), TEXT("With power the door offers the lamp"));
		Shot(TEXT("01_door"));
	});
	Add(0.5f, [this] { Key(EKeys::E, true); });
	Add(0.2f, [this]
	{
		Key(EKeys::E, false);
		Check(Wheel()->IsHeld(), TEXT("E takes the lamp"));
		Check(Player()->GetCharacterMovement()->MovementMode == MOVE_None, TEXT("The body stays put"));
		Before = Wheel()->GetAim().Yaw;
	});
	Add(0.1f, [this]
	{
		Cast<APlayerController>(Player()->GetController())->InputKey(
			FInputKeyEventArgs::CreateSimulated(EKeys::MouseX, IE_Axis, 20.f, 1));
	});
	Add(0.3f, [this]
	{
		Check(!FMath::IsNearlyEqual(Before, static_cast<float>(Wheel()->GetAim().Yaw), 1.f), TEXT("The mouse turns the lamp"));
	});
	Add(1.5f, [this] { Shot(TEXT("02_gallery")); });

	// A true boat: unlit, being looked at, seen, shown in.
	Add(0.5f, [this] { SendVessel(true); });
	Add(2.f, [this]
	{
		Check(Vessel.IsValid() && !Vessel->IsIdentified(), TEXT("A vessel out of the light is not known"));
		Shot(TEXT("03_true_unlit"));
	});
	Add(0.5f, [this] { AimAtVessel(); });
	Add(1.2f, [this] { Shot(TEXT("04_looking")); });
	Add(1.5f, [this]
	{
		Check(Vessel.IsValid() && Vessel->IsIdentified(), TEXT("Two seconds of light show what it is"));
		Shot(TEXT("05_true_seen"));
	});
	Add(0.5f, [this] { Key(EKeys::G, true); });
	Add(0.2f, [this]
	{
		Key(EKeys::G, false);
		Check(Vessel.IsValid() && !Vessel->IsWaiting(), TEXT("G shows her the way in"));
	});
	Add(9.f, [this]
	{
		Check(FirstInWorld<AKeeperCrate>(GetWorld()) != nullptr, TEXT("A boat shown in sends a crate"));
	});

	// A false one: seen, then burned.
	Add(0.5f, [this] { SendVessel(false); });
	Add(2.f, [this] { Shot(TEXT("06_false_unlit")); });
	Add(0.5f, [this] { AimAtVessel(); });
	Add(2.6f, [this]
	{
		Check(Vessel.IsValid() && Vessel->IsIdentified(), TEXT("The false one shows too"));
		Shot(TEXT("07_false_seen"));
	});
	Add(0.5f, [this]
	{
		FlaresBefore = Player()->GetFlares();
		Key(EKeys::RightMouseButton, true);
	});
	Add(1.5f, [this] { Shot(TEXT("08_beam_on_her")); });
	Add(1.9f, [this]
	{
		Check(Vessel.IsValid() && !Vessel->IsWaiting(), TEXT("Held on it, the beam destroys it"));
		Check(Player()->GetFlares() == FlaresBefore + 1, TEXT("Burning a false one leaves a flare"));
		Shot(TEXT("09_false_comes_apart"));
	});
	Add(0.3f, [this] { Key(EKeys::RightMouseButton, false); });

	// One of the drowned on the beach, under the lamp.
	Add(10.f, [this]
	{
		const FVector Spot(-1500.f, 700.f, 260.f);
		Prey = GetWorld()->GetAuthGameMode<AKeeperGameMode>()->SpawnCreature(EKeeperBreed::Drowned, Spot);
		if (Prey.IsValid())
		{
			Prey->bDares = false;
		}
		Wheel()->AimAt(Spot);
	});
	Add(1.f, [this]
	{
		if (Prey.IsValid())
		{
			Prey->GetCharacterMovement()->DisableMovement();
			Wheel()->AimAt(Prey->GetActorLocation() - FVector(0.f, 0.f, 70.f));
		}
	});
	Add(0.8f, [this]
	{
		Shot(TEXT("10_pool_wide"));
		Before = Prey.IsValid() ? Prey->GetVitality() : 0.f;
	});
	Add(0.5f, [this] { Key(EKeys::RightMouseButton, true); });
	Add(0.7f, [this]
	{
		Check(Prey.IsValid() && Prey->GetVitality() < Before, TEXT("The beam burns the drowned"));
		Shot(TEXT("11_beam_burns"));
	});
	Add(2.f, [this]
	{
		Check(!Prey.IsValid() || Prey->IsDead(), TEXT("And takes it apart"));
		Before = State()->GetDarkness();
	});
	// Still held: about eight seconds of burning in all.
	Add(7.f, [this]
	{
		Check(Wheel()->GetHeat().bBurntOut, TEXT("Held too long, the lamp burns out"));
		Check(State()->GetDarkness() > Before, TEXT("That dark counts against the ship"));
		Shot(TEXT("12_burnt_out"));
	});
	Add(0.3f, [this] { Key(EKeys::RightMouseButton, false); });
	Add(7.f, [this] { Check(!Wheel()->GetHeat().bBurntOut, TEXT("It cools and lights again")); });

	// A blow at the door.
	Add(0.5f, [this]
	{
		Player()->Hurt(5.f, Player()->GetActorLocation() + FVector(-100.f, 0.f, 0.f));
		Check(!Wheel()->IsHeld(), TEXT("A blow throws the keeper off the wheel"));
		Check(Player()->GetCharacterMovement()->MovementMode == MOVE_Walking, TEXT("And they can walk again"));
		StandAtDoor();
	});
	Add(0.8f, [this] { FaceDoor(); });
	Add(0.3f, [this] { Key(EKeys::E, true); });
	Add(0.2f, [this]
	{
		Key(EKeys::E, false);
		Check(Wheel()->IsHeld(), TEXT("The lamp can be taken again"));
	});
	Add(0.5f, [this] { Key(EKeys::E, true); });
	Add(0.2f, [this]
	{
		Key(EKeys::E, false);
		Check(!Wheel()->IsHeld(), TEXT("E leaves the lamp"));
	});

	// The crate the first boat sent.
	Add(0.5f, [this]
	{
		if (const AKeeperCrate* Crate = FirstInWorld<AKeeperCrate>(GetWorld()))
		{
			const FVector At = Crate->GetActorLocation();
			Player()->SetActorLocation(At - At.GetSafeNormal2D() * 170.f + FVector(0.f, 0.f, 110.f));
			Player()->SetFlashlight(true);
		}
	});
	Add(1.f, [this]
	{
		if (const AKeeperCrate* Crate = FirstInWorld<AKeeperCrate>(GetWorld()))
		{
			Face(Crate->GetActorLocation() + FVector(0.f, 0.f, 25.f));
		}
	});
	Add(0.5f, [this]
	{
		Check(Cast<AKeeperCrate>(Player()->GetFocused()) != nullptr, TEXT("The crate can be reached"));
		FlaresBefore = Player()->GetFlares();
		Shot(TEXT("13_crate"));
	});
	Add(0.5f, [this] { Key(EKeys::E, true); });
	Add(0.3f, [this]
	{
		Key(EKeys::E, false);
		Check(Player()->GetFlares() > FlaresBefore, TEXT("It holds flares"));
		Player()->SetFlashlight(false);
		StandAtDoor();
	});

	// The worst answer: burning a real boat.
	Add(0.8f, [this] { FaceDoor(); });
	Add(0.3f, [this] { Key(EKeys::E, true); });
	Add(0.2f, [this]
	{
		Key(EKeys::E, false);
		SendVessel(true);
	});
	Add(0.5f, [this] { AimAtVessel(); });
	Add(2.6f, [this]
	{
		Before = State()->GetDarkness();
		Key(EKeys::RightMouseButton, true);
	});
	Add(3.4f, [this]
	{
		Key(EKeys::RightMouseButton, false);
		Check(Vessel.IsValid() && !Vessel->IsWaiting(), TEXT("A real boat can be burned too"));
		Check(State()->GetDarkness() > Before + 1.f, TEXT("And it costs darkness"));
		Check(State()->IsPlaying(), TEXT("But does not end the run by itself"));
	});
	Add(2.5f, [this] { Shot(TEXT("14_boat_burning")); });
	Add(1.f, [this]
	{
		UE_LOG(LogKeepersLight, Display, TEXT("LAMPTOUR DONE failures=%d"), Failures);
		FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
	});
}

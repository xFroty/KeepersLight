#include "World/KeeperWreck.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Creature/KeeperCreature.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Game/KeeperGameMode.h"
#include "Game/KeeperGameState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "KeepersLight.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Player/KeeperCharacter.h"
#include "Player/KeeperHUD.h"
#include "Rules/KeeperTide.h"
#include "UObject/ConstructorHelpers.h"
#include "World/KeeperArt.h"
#include "World/KeeperAudio.h"
#include "World/KeeperChest.h"

namespace
{
	/** The sand bears weight once it is this far up, and the water is over it below this. */
	constexpr float FirmEbb = 0.35f;
	constexpr float SwampedEbb = 0.55f;
	/** A body this low out there is in the sea. Well above KeeperMetrics::SeaDepth, which would send it home unharmed. */
	constexpr float OverboardZ = 20.f;
	/** How near the chest the keeper comes before the sea gives something up. */
	constexpr float RouseRange = 900.f;
	/** The hull's own floor, from the middle of the reef, and the chest from there. */
	const FVector HullSpot(KeeperTideRules::ReefAt + 40.f, 0.f, KeeperTideRules::SandTop - 2.f);
	const FVector ChestSpot(-45.f, -25.f, 0.f);

	UStaticMesh* WreckMesh(const TCHAR* Name)
	{
		const ConstructorHelpers::FObjectFinder<UStaticMesh> Found(
			*FString::Printf(TEXT("/Game/KeepersLight/Art/Wreck/%s.%s"), Name, Name));
		return Found.Object;
	}

	/** Boulders round the edge of the reef: from its middle, how tall, which way and how deep set. */
	struct FReefRock
	{
		const TCHAR* Asset;
		const TCHAR* Part;
		float Along;
		float Aside;
		float Height;
		float Yaw;
		float Sink;
	};
	const FReefRock ReefRocks[] = {
		{ TEXT("rock_moss_set_01"), TEXT("rock_moss_set_01_rock04"), 430.f, -830.f, 190.f, 30.f, 0.3f },
		{ TEXT("rock_moss_set_01"), TEXT("rock_moss_set_01_rock02"), 480.f, 790.f, 150.f, 210.f, 0.3f },
		{ TEXT("rock_moss_set_01"), TEXT("rock_moss_set_01_rock06"), 610.f, 90.f, 210.f, 100.f, 0.3f },
		{ TEXT("rock_moss_set_01"), TEXT("rock_moss_set_01_rock03"), -330.f, -1010.f, 160.f, 0.f, 0.3f },
		{ TEXT("rock_moss_set_01"), TEXT("rock_moss_set_01_rock05"), -260.f, 1040.f, 140.f, 80.f, 0.3f },
		{ TEXT("boulder_01"), nullptr, -620.f, -660.f, 80.f, 15.f, 0.25f },
		{ TEXT("boulder_01"), nullptr, -680.f, 640.f, 65.f, 130.f, 0.25f },
	};
}

AKeeperWreck::AKeeperWreck()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	// The reef and the sand are modelled in this actor's own frame, from the island's middle.
	Reef = KeeperArt::Add(this, TEXT("Reef"), WreckMesh(TEXT("SM_WreckReef")));
	Bar = KeeperArt::Add(this, TEXT("Bar"), WreckMesh(TEXT("SM_WreckBar")));
	Bar->SetMobility(EComponentMobility::Movable);

	KeeperArt::Add(this, TEXT("Hull"), WreckMesh(TEXT("SM_WreckHull")), HullSpot);
	KeeperArt::Add(this, TEXT("Rigging"), WreckMesh(TEXT("SM_WreckRigging")), HullSpot)
		->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	for (int32 Index = 0; Index < UE_ARRAY_COUNT(ReefRocks); ++Index)
	{
		const FReefRock& Rock = ReefRocks[Index];
		UStaticMesh* Mesh = KeeperArt::Scan(Rock.Asset, Rock.Part);
		if (!Mesh)
		{
			continue;
		}
		const FBox Box = Mesh->GetBoundingBox();
		const float Scale = Rock.Height / FMath::Max(1.f, static_cast<float>(Box.GetSize().Z));
		const FRotator Turn(0.f, Rock.Yaw, 0.f);
		const FVector Middle = Turn.RotateVector(FVector(Box.GetCenter().X, Box.GetCenter().Y, 0.f)) * Scale;
		const FVector At(KeeperTideRules::ReefAt + Rock.Along - Middle.X, Rock.Aside - Middle.Y,
			KeeperTideRules::SandTop - 20.f - Box.Min.Z * Scale - Rock.Height * Rock.Sink);
		UStaticMeshComponent* Stone = KeeperArt::Add(this, *FString::Printf(TEXT("Rock%d"), Index), Mesh, At);
		Stone->SetRelativeRotation(Turn);
		Stone->SetRelativeScale3D(FVector(Scale));
	}
}

void AKeeperWreck::BeginPlay()
{
	Super::BeginPlay();

	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		const UStaticMesh* Mesh = It->GetStaticMeshComponent()->GetStaticMesh();
		if (Mesh && Mesh->GetFName() == TEXT("SM_Sea"))
		{
			It->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
			Sea = *It;
			break;
		}
	}
	SandLook = Bar->CreateAndSetMaterialInstanceDynamic(0);
	ReefLook = Reef->CreateAndSetMaterialInstanceDynamic(0);

	const FVector Local = HullSpot + ChestSpot;
	// Its front faces the shore, which is the way anyone comes.
	Chest = GetWorld()->SpawnActor<AKeeperChest>(GetActorTransform().TransformPosition(Local),
		FRotator(0.f, GetActorRotation().Yaw + 180.f, 0.f));
	Pour();
}

void AKeeperWreck::Pour()
{
	const float Out = FMath::SmoothStep(0.f, 1.f, Ebb);
	const float Water = FMath::Lerp(KeeperTideRules::SeaIn, KeeperTideRules::SeaOut, Out);
	if (Sea)
	{
		const FVector At = Sea->GetActorLocation();
		Sea->SetActorLocation(FVector(At.X, At.Y, Water));
	}
	Bar->SetRelativeLocation(FVector(0.f, 0.f, -KeeperTideRules::SandSink * (1.f - Out)));
	Bar->SetVisibility(Ebb > 0.f);
	Bar->SetCollisionEnabled(Ebb > FirmEbb ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	for (UMaterialInstanceDynamic* Ground : { SandLook.Get(), ReefLook.Get() })
	{
		if (Ground)
		{
			Ground->SetScalarParameterValue(TEXT("SeaZ"), Water);
		}
	}
}

void AKeeperWreck::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (HeldEbb >= 0.f)
	{
		Ebb = HeldEbb;
		Pour();
		return;
	}

	AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>();
	AKeeperCharacter* Keeper = Cast<AKeeperCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	// Behind the title and after the end, the water stays where it is.
	if (!State || !Mode || !Keeper || !State->IsPlaying())
	{
		return;
	}

	const FKeeperClock& Clock = State->GetClock();
	if (State->IsNight() && Night != Clock.DayNumber)
	{
		Night = Clock.DayNumber;
		bAnnounced = bWarned = bUrged = bRoused = false;
		Risen.Reset();
		if (Chest)
		{
			Chest->Restock();
		}
	}

	const bool bOut = Mode->bWreck && State->IsNight()
		&& Clock.PhaseElapsed >= Clock.NightLength * KeeperTideRules::OutAt
		&& Clock.PhaseElapsed < Clock.NightLength * KeeperTideRules::BackAt;
	const float Before = Ebb;
	Ebb = FMath::Clamp(Ebb + (bOut ? DeltaSeconds / KeeperTideRules::EbbSeconds : -DeltaSeconds / KeeperTideRules::FloodSeconds),
		0.f, 1.f);
	if (Ebb != Before)
	{
		Pour();
	}
	// With the water in there is no going aboard, off the end of the pier or by any other way.
	const UCharacterMovementComponent* Legs = Keeper->GetCharacterMovement();
	if (Ebb <= FirmEbb && Legs->IsMovingOnGround() && Legs->CurrentFloor.HitResult.GetActor() == this)
	{
		Wash(*State, *Keeper, false);
	}
	// Off the side of the sand is no short cut home.
	const FVector Body = Keeper->GetActorLocation();
	if (State->IsNight() && Ebb > FirmEbb && Body.Z < OverboardZ && KeeperTideRules::IsOut(Body))
	{
		Wash(*State, *Keeper);
	}
	if (bOut)
	{
		Watch(*State, *Mode, *Keeper);
	}
	else if (Before >= SwampedEbb && Ebb < SwampedEbb)
	{
		Flood(*State, *Mode, *Keeper);
	}
}

void AKeeperWreck::Watch(AKeeperGameState& State, AKeeperGameMode& Mode, AKeeperCharacter& Keeper)
{
	const FKeeperClock& Clock = State.GetClock();
	const float Left = Clock.NightLength * KeeperTideRules::BackAt - Clock.PhaseElapsed;
	if (!bAnnounced)
	{
		bAnnounced = true;
		const TCHAR* News = Clock.DayNumber <= 1
			? TEXT("Skerry, your tide is on the ebb. The Constance lies off your east shore, her sea chest still aboard. Be back before the water.")
			: Clock.DayNumber == 2 ? TEXT("The tide is drawing off again. You can walk out to the Constance. Do not linger.")
			: TEXT("Last low water, Skerry. If there is anything in the Constance you want, go now, and run back.");
		State.Say(TEXT("HARBOUR"), News, 9.f);
		KeeperAudio::Play(this, TEXT("foghorn"), 0.45f, 1.45f);
		UE_LOG(LogKeepersLight, Log, TEXT("The tide draws out"));
	}

	const bool bExposed = KeeperTideRules::IsOut(Keeper.GetActorLocation());
	if (!bWarned && Left <= KeeperTideRules::WarnSeconds)
	{
		bWarned = true;
		State.Say(TEXT("HARBOUR"), bExposed ? TEXT("Tide's turning, Skerry! Get off that sand, now!")
			: TEXT("Tide's turning. Nobody should be out on the sand now."), 6.f);
		KeeperAudio::Play(this, TEXT("foghorn"), 0.9f, 1.45f);
	}
	else if (bWarned && bExposed && !bUrged && Left <= KeeperTideRules::LastSeconds)
	{
		bUrged = true;
		State.Say(FString(), TEXT("The water is coming back. RUN!"), KeeperTideRules::LastSeconds);
		KeeperAudio::Play(this, TEXT("foghorn"), 1.f, 1.8f);
	}
	else if (bWarned && bExposed && State.GetSpeechLeft() <= 0.f)
	{
		// Other news must not leave a keeper out there thinking there is time.
		State.Say(FString(), TEXT("The water is coming back!"), 3.f);
	}

	if (!bRoused && Chest && Ebb > 0.9f
		&& FVector::Dist2D(Keeper.GetActorLocation(), Chest->GetActorLocation()) < RouseRange)
	{
		Rouse(State, Mode);
	}
}

void AKeeperWreck::Rouse(AKeeperGameState& State, AKeeperGameMode& Mode)
{
	bRoused = true;
	const int32 Day = State.GetClock().DayNumber;
	const int32 Before = Mode.GetCreatures().Num();
	// To either side of the way in, on the reef, so the way back is not shut at once.
	const float Along = KeeperTideRules::ReefAt - 430.f;
	const float Height = KeeperTideRules::SandTop + 110.f;
	Mode.CallUp(EKeeperBreed::Drowned, Day >= 3 ? 3 : 2, KeeperTideRules::Place(Along, 400.f, Height));
	if (Day >= 2)
	{
		Mode.CallUp(EKeeperBreed::Skitter, 2, KeeperTideRules::Place(Along, -400.f, Height));
	}
	for (int32 Index = Before; Index < Mode.GetCreatures().Num(); ++Index)
	{
		Risen.Add(Mode.GetCreatures()[Index]);
	}
	State.Say(FString(), TEXT("Something is rising out of the shallows round the wreck."), 5.f);
	UE_LOG(LogKeepersLight, Log, TEXT("%d rise round the wreck"), Risen.Num());
}

void AKeeperWreck::Flood(AKeeperGameState& State, AKeeperGameMode& Mode, AKeeperCharacter& Keeper)
{
	for (const TWeakObjectPtr<AKeeperCreature>& Creature : Risen)
	{
		if (Creature.IsValid() && !Creature->IsDead())
		{
			Mode.Withdraw(*Creature);
		}
	}
	Risen.Reset();

	if (KeeperTideRules::IsOut(Keeper.GetActorLocation()))
	{
		Wash(State, Keeper);
	}
}

void AKeeperWreck::Wash(AKeeperGameState& State, AKeeperCharacter& Keeper, bool bCaughtByTide)
{
	const FVector Caught = Keeper.GetActorLocation();
	// Thrown up where the sandbar leaves the turf.
	FVector Beach = KeeperTideRules::Place(
		KeeperTideRules::CoastRadius(FMath::DegreesToRadians(KeeperTideRules::Bearing)) - 720.f, 0.f, 0.f);
	FHitResult Hit;
	const bool bHit = GetWorld()->LineTraceSingleByObjectType(Hit, Beach + FVector(0.f, 0.f, 1000.f),
		Beach - FVector(0.f, 0.f, 1000.f), FCollisionObjectQueryParams(ECC_WorldStatic));
	Beach.Z = (bHit ? Hit.ImpactPoint.Z : 100.f) + Keeper.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.f;
	const FRotator Inland(0.f, KeeperTideRules::Bearing + 180.f, 0.f);
	Keeper.TeleportTo(Beach, Inland);
	Keeper.GetCharacterMovement()->StopMovementImmediately();
	if (APlayerController* Controller = Cast<APlayerController>(Keeper.GetController()))
	{
		Controller->SetControlRotation(Inland);
		if (AKeeperHUD* HUD = Cast<AKeeperHUD>(Controller->GetHUD()))
		{
			HUD->FadeFromBlack();
		}
	}
	// Daylight can only find a keeper out here if the night was cut short; no harm then.
	if (!bCaughtByTide)
	{
		State.Say(FString(), TEXT("The sea runs too hard out here. Wait for low water."), 5.f);
	}
	else if (State.IsNight())
	{
		State.Say(FString(), TEXT("The sea takes your legs and throws you back up the beach."), 5.f);
		Keeper.Hurt(FMath::Clamp(Keeper.GetHealth() - KeeperTideRules::WashSpares, 0.f, KeeperTideRules::WashDamage), Caught);
	}
	Keeper.AddTrauma(1.f);
	KeeperAudio::Play(this, TEXT("thunder_3"), 0.8f, 0.5f);
	UE_LOG(LogKeepersLight, Log, TEXT("%s"), bCaughtByTide ? TEXT("The tide caught the keeper and washed them ashore")
		: TEXT("The keeper tried to board the wreck with the tide in and was put back ashore"));
}

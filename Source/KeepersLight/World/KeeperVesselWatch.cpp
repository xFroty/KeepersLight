#include "World/KeeperVesselWatch.h"

#include "EngineUtils.h"
#include "Game/KeeperGameMode.h"
#include "Game/KeeperGameState.h"
#include "Rules/KeeperTide.h"
#include "World/KeeperLighthouse.h"
#include "World/KeeperVessel.h"

namespace
{
	constexpr float WaterLevel = 40.f;

	const TCHAR* VesselNames[] = { TEXT("Kittiwake"), TEXT("Anna Rose"), TEXT("Silver Gull"), TEXT("Mary Kate"),
		TEXT("Shearwater"), TEXT("Girl Jean"), TEXT("Petrel") };

	const TCHAR* Rule = TEXT("Mind, Keeper: not all that calls out there is a boat. Hold the lamp on her. "
		"A true one has a living soul waving a lantern; on a false one the drowned stand stock still.");
}

AKeeperVesselWatch::AKeeperVesselWatch()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AKeeperVesselWatch::BeginPlay()
{
	Super::BeginPlay();
	Luck.GenerateNewSeed();
	Plan = KeeperVesselRules::Plan(Luck);
	Names = Luck.RandRange(0, UE_ARRAY_COUNT(VesselNames) - 1);
	LastBearing = Luck.FRandRange(0.f, 360.f);
}

void AKeeperVesselWatch::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	const AKeeperGameMode* Mode = GetWorld()->GetAuthGameMode<AKeeperGameMode>();
	if (!State || !Mode || !State->IsPlaying())
	{
		return;
	}
	if (!State->IsNight())
	{
		if (Night != 0)
		{
			// Daylight: whatever was never answered has gone.
			Night = 0;
			bRuleToSay = false;
			for (TActorIterator<AKeeperVessel> It(GetWorld()); It; ++It)
			{
				if (It->IsWaiting())
				{
					It->Destroy();
				}
			}
		}
		return;
	}
	if (Night != State->GetClock().DayNumber)
	{
		Night = State->GetClock().DayNumber;
		Sent = 0;
	}

	const TArray<FKeeperCall>& Calls = Plan[FMath::Clamp(Night - 1, 0, Plan.Num() - 1)];
	const float Alpha = State->GetClock().PhaseAlpha();
	// It waits a little for whoever is talking, so neither line is lost under the other.
	if (Mode->bVessels && Calls.IsValidIndex(Sent) && Alpha >= Calls[Sent].At
		&& (State->GetSpeechLeft() <= 0.f || Alpha >= Calls[Sent].At + 0.06f))
	{
		Launch(Calls[Sent++].bReal);
	}
	// The rule waits for the call itself to have been heard.
	if (bRuleToSay && State->GetSpeechLeft() <= 0.f && Lesson.IsValid() && Lesson->IsWaiting())
	{
		bRuleToSay = false;
		State->Say(TEXT("HARBOUR"), Rule, 12.f);
	}
	if (Lesson.IsValid() && !Lesson->IsWaiting())
	{
		Lesson.Reset();
	}
}

bool AKeeperVesselWatch::IsClear(float Bearing, float Distance) const
{
	// Never lined up with the wreck: from the lamp the two would read as one hull.
	if (FMath::Abs(FRotator::NormalizeAxis(Bearing - KeeperTideRules::Bearing)) < 18.f)
	{
		return false;
	}
	const FVector Way = FRotator(0.f, Bearing, 0.f).Vector();
	const FVector At = Way * Distance;
	const FCollisionObjectQueryParams Rocks(ECC_WorldStatic);
	// No skerry standing where it would lie.
	for (const FVector& Off : { FVector::ZeroVector, Way * 650.f, Way * -650.f,
		FVector(-Way.Y, Way.X, 0.f) * 650.f, FVector(Way.Y, -Way.X, 0.f) * 650.f })
	{
		const FVector Point = At + Off;
		if (GetWorld()->LineTraceTestByObjectType(FVector(Point.X, Point.Y, 3000.f), FVector(Point.X, Point.Y, WaterLevel), Rocks))
		{
			return false;
		}
	}
	// And none between it and the lamp.
	for (TActorIterator<AKeeperLighthouse> It(GetWorld()); It; ++It)
	{
		const FVector Lamp = It->GetLamp();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(KeeperVesselSight), false, *It);
		return !GetWorld()->LineTraceTestByObjectType(Lamp, FVector(At.X, At.Y, WaterLevel + 150.f), Rocks, Params);
	}
	return true;
}

AKeeperVessel* AKeeperVesselWatch::Launch(bool bReal, TOptional<float> Bearing, float Distance)
{
	float Yaw = Bearing.Get(0.f);
	float Out = Distance > 0.f ? Distance : Luck.FRandRange(KeeperVesselRules::NearDistance, KeeperVesselRules::FarDistance);
	if (!Bearing.IsSet())
	{
		for (int32 Try = 0; Try < 30; ++Try)
		{
			// Well away from the last one, so the lamp has to be swung round to find it.
			Yaw = FRotator::NormalizeAxis(LastBearing + Luck.FRandRange(60.f, 300.f));
			Out = Luck.FRandRange(KeeperVesselRules::NearDistance, KeeperVesselRules::FarDistance);
			if (IsClear(Yaw, Out))
			{
				break;
			}
		}
	}
	LastBearing = Yaw;

	const FVector At = FRotator(0.f, Yaw, 0.f).Vector() * Out + FVector(0.f, 0.f, WaterLevel);
	AKeeperVessel* Vessel = GetWorld()->SpawnActor<AKeeperVessel>(At, FRotator::ZeroRotator);
	if (!Vessel)
	{
		return nullptr;
	}
	const FString Name = VesselNames[Names++ % UE_ARRAY_COUNT(VesselNames)];
	Vessel->Call(bReal, Name);

	AKeeperGameState* State = GetWorld()->GetGameState<AKeeperGameState>();
	State->Say(Name.ToUpper(), FString::Printf(TEXT("Skerry Light, this is the %s, off your %s and taking water. Show us the way in!"),
		*Name, KeeperVesselRules::Compass(Yaw)), 7.f);
	if (!bTaught && State->GetClock().DayNumber == 1)
	{
		bTaught = true;
		bRuleToSay = true;
		Lesson = Vessel;
	}
	return Vessel;
}

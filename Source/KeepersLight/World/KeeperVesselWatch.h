#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rules/KeeperVessels.h"
#include "KeeperVesselWatch.generated.h"

class AKeeperVessel;

/** Sends the calls from the water as the nights pass, and says on the first how to tell them apart. */
UCLASS()
class AKeeperVesselWatch : public AActor
{
	GENERATED_BODY()

public:
	AKeeperVesselWatch();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Puts one out on the water now. Somewhere clear is found unless a bearing is given. */
	AKeeperVessel* Launch(bool bReal, TOptional<float> Bearing = TOptional<float>(), float Distance = 0.f);
	/** The first call of the first night is waiting: the HUD says how to tell. */
	bool IsTeaching() const { return Lesson.IsValid(); }

private:
	/** Open water at this bearing, in sight of the lamp. */
	bool IsClear(float Bearing, float Distance) const;

	TArray<TArray<FKeeperCall>> Plan;
	FRandomStream Luck;
	TWeakObjectPtr<AKeeperVessel> Lesson;
	/** The night the calls are being sent for, 0 by day, and how many have gone. */
	int32 Night = 0;
	int32 Sent = 0;
	int32 Names = 0;
	float LastBearing = 0.f;
	bool bTaught = false;
	bool bRuleToSay = false;
};

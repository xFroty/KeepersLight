#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "KeeperTour.generated.h"

/**
 * Walks a camera round the island by day and night and saves pictures to
 * Saved/Tour, so the look can be checked without playing. Started with
 * -KeeperTour, never in shipping. Add -KeeperDay=900 so dusk does not interrupt.
 */
UCLASS()
class UKeeperTour : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

private:
	struct FStop
	{
		FString Name;
		FVector Eye;
		FVector Target;
		/** Runs when the camera arrives, before the picture. */
		TFunction<void()> Prepare;
		/** Whether the HUD and menus are in the picture. */
		bool bInterface = false;
		/** Extra seconds to wait before this picture. */
		float Linger = 0.f;
	};

	void Plan();
	void MoveTo(const FStop& Stop);

	TArray<FStop> Stops;
	int32 Next = 0;
	/** Time at the current stop; negative while the first one settles. */
	float Waited = -12.f;
	bool bArrived = false;
};

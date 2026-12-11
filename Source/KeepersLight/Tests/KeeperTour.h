#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "KeeperTour.generated.h"

class AKeeperCreature;
enum class EKeeperBreed : uint8;

/**
 * Walks a camera round the island by day and night and saves pictures to
 * Saved/Tour, so the look can be checked without playing. Started with
 * -KeeperTour, never in shipping. Add -KeeperDay=900 so dusk does not interrupt.
 * -KeeperTourFire visits only the fires instead: barrels, burning drowned of
 * every size, a blast, the burning pool and a flare, each at several moments.
 * -KeeperTourFilm films them instead, a picture every frame, to judge how they
 * move; run it with -benchmark -fps=30 so a frame is a thirtieth of a second.
 * -KeeperTourReel films a short night reel the same way, with the camera moving
 * through each shot, for a clip to show the game.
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
		/** More than none: this many pictures, one each frame. */
		int32 Frames = 0;
		/** Where the camera is by the last picture, when it moves while it is filmed. */
		FVector EyeEnd = FVector::ZeroVector;
		FVector TargetEnd = FVector::ZeroVector;
		bool bMoves = false;
	};

	void Plan();
	void PlanFire();
	void PlanFilm();
	void PlanReel();
	void MoveTo(const FStop& Stop);
	void Place(const FVector& Eye, const FVector& Target);
	/** A drowned stood still on the ground for its picture. */
	AKeeperCreature* Pose(EKeeperBreed Breed, const FVector& Ground, float Yaw);
	void ClearShore();

	TArray<FStop> Stops;
	/** Kept alight, without being harmed, for as long as they are in the list. */
	TArray<TWeakObjectPtr<AKeeperCreature>> Alight;
	/** GPU time over the frames just before a picture. */
	float GpuMs = 0.f;
	int32 GpuFrames = 0;
	int32 Next = 0;
	int32 Filmed = 0;
	/** Time at the current stop; negative while the first one settles. */
	float Waited = -12.f;
	bool bArrived = false;
};

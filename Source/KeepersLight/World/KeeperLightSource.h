#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "Subsystems/WorldSubsystem.h"
#include "KeeperLightSource.generated.h"

/**
 * The gameplay side of a light: the area the creature will not enter.
 * The visible light is a separate component on the same actor.
 */
UCLASS(ClassGroup = (KeepersLight), meta = (BlueprintSpawnableComponent))
class UKeeperLightSource : public USceneComponent
{
	GENERATED_BODY()

public:
	virtual void OnRegister() override;
	virtual void OnUnregister() override;

	bool Covers(const FVector& Point) const;

	UPROPERTY(EditAnywhere, Category = "Light")
	float Radius = 450.f;

	/** 180 is an all-round light, less is a cone along the component's forward axis. */
	UPROPERTY(EditAnywhere, Category = "Light")
	float HalfAngle = 180.f;

	UPROPERTY(EditAnywhere, Category = "Light")
	bool bLit = false;
};

/** Keeps track of every light source so anything can ask whether a spot is lit. */
UCLASS()
class UKeeperLightSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void Add(UKeeperLightSource* Source) { Sources.AddUnique(Source); }
	void Remove(UKeeperLightSource* Source) { Sources.Remove(Source); }

	bool IsLit(const FVector& Point, const AActor* Without = nullptr) const { return FindCovering(Point, Without) != nullptr; }

	/** One of the lights reaching this spot, or null in the dark. Lights carried by Without do not count. */
	const UKeeperLightSource* FindCovering(const FVector& Point, const AActor* Without = nullptr) const;

	/** Whether a light belonging to this kind of actor reaches the spot, whatever else does. */
	bool IsLitBy(const FVector& Point, const UClass* OwnerClass) const;

private:
	UPROPERTY()
	TArray<TObjectPtr<UKeeperLightSource>> Sources;
};

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "KeeperFx.generated.h"

class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * The game's own small effects system. Sparks, glows and the explosion's ball
 * are flat sprites that turn to the camera. Fire and smoke are volumes: a plain
 * box whose shader marches through flame or smoke computed on the spot.
 * Everything is driven through custom primitive data, see Tools/build_effects.py.
 */
namespace KeeperFx
{
	/** Where the camera is and which way its right and up point. */
	struct FView
	{
		FVector At = FVector::ZeroVector;
		FVector Right = FVector::RightVector;
		FVector Up = FVector::UpVector;
		bool bValid = false;
	};
	FView Look(const UObject* Context);

	/** A new sprite or volume on the owner. It draws nothing until it is placed. */
	UStaticMeshComponent* Sprite(AActor* Owner, USceneComponent* Parent, UStaticMesh* Quad, UMaterialInterface* Material);

	/** Faces the camera, turned by Roll radians. A negative width mirrors the picture. */
	void Face(UStaticMeshComponent& Sprite, const FView& View, const FVector& At, float Width, float Height, float Roll = 0.f);

	/** Lies along its direction of travel with its head forward, as a spark does. */
	void Streak(UStaticMeshComponent& Sprite, const FView& View, const FVector& At, const FVector& Along, float Length, float Width);

	/** Fire standing on a round patch of ground. The mesh is a cube. */
	void Blaze(UStaticMeshComponent& Box, const FVector& Ground, float Radius, float Height);
	/** One billow of smoke, flattened by Squash. The mesh is a cube. */
	void Billow(UStaticMeshComponent& Box, const FVector& Mid, float Radius, float Squash = 1.f);
	/** The column of smoke over a fire that stays put, leaning with the wind. The mesh is a cube. */
	void Column(UStaticMeshComponent& Box, const FVector& Foot, float Width, float Tall);

	void Paint(UStaticMeshComponent& Sprite, float Frame, float Fade, float Brightness = 1.f, float Phase = 0.f);
	void Colour(UStaticMeshComponent& Sprite, const FLinearColor& Value);
	/** The second colour: the glow of a fire under smoke. */
	void Under(UStaticMeshComponent& Sprite, const FLinearColor& Value);
}

/**
 * A fire that keeps burning on one spot: flame, embers rising off it, smoke and
 * a soft glow in the wet air. The owner shapes it once and then sets its strength.
 */
UCLASS()
class UKeeperFlame : public USceneComponent
{
	GENERATED_BODY()

public:
	UKeeperFlame();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/**
	 * Spread is the radius of the burning ground, Height how tall the flames stand.
	 * With puffs it leaves a trail of smoke behind as it moves, as a flare does;
	 * with none a column of smoke stands over it.
	 */
	void Shape(float InSpread, float InHeight, int32 InEmbers, int32 InPuffs = 0);

	/** Burns in this colour instead of fire's own, and spits sparks as a flare does. */
	void Dye(const FLinearColor& Colour);

	/** Zero puts it out; one is its usual size. */
	void SetStrength(float InStrength) { Strength = InStrength; }

private:
	struct FMote
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		FVector At;
		FVector Velocity;
		float Age = 0.f;
		float Life = 0.f;
		float Size = 1.f;
		float Seed = 0.f;
	};

	void Build();
	void Show(bool bShow);
	void Kindle(FMote& Ember);
	void Breathe(FMote& Puff);

	UPROPERTY()
	TObjectPtr<UStaticMesh> Quad;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Block;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> FlameMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SparkMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SmokeMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> PlumeMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> GlowMaterial;

	TWeakObjectPtr<UStaticMeshComponent> Fire;
	TWeakObjectPtr<UStaticMeshComponent> Plume;
	TArray<FMote> Embers;
	TArray<FMote> Puffs;
	TWeakObjectPtr<UStaticMeshComponent> Halo;

	float Spread = 20.f;
	float Height = 140.f;
	int32 EmberCount = 12;
	int32 PuffCount = 0;
	FLinearColor Dyed = FLinearColor::Black;
	bool bDyed = false;
	float Strength = 0.f;
	float Seed = 0.f;
	bool bBuilt = false;
	bool bShown = false;
};

/**
 * Fire wrapped round a body that moves: it clings to the head, trunk and every
 * limb of a skeleton and rises off them, with embers and smoke left behind.
 * It takes its size from the body it is on.
 */
UCLASS()
class UKeeperBodyFire : public USceneComponent
{
	GENERATED_BODY()

public:
	UKeeperBodyFire();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** The body it burns on. */
	void Wrap(USkeletalMeshComponent* InBody);

	/** Zero puts it out; one is a body well alight, two one going up. */
	void SetStrength(float InStrength) { Strength = InStrength; }

private:
	/** Head, trunk and limbs, each a rod with some thickness. */
	static constexpr int32 Limbs = 12;

	struct FRod
	{
		FVector From;
		FVector To;
		float Radius = 0.f;
	};
	struct FMote
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		FVector At = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		float Age = 0.f;
		float Life = 0.f;
		float Size = 1.f;
		float Seed = 0.f;
		/** False while it waits for its first turn. */
		bool bBorn = false;
	};

	void Build();
	void Show(bool bShow);
	/** Where the limbs are this frame. */
	void Measure(FRod (&Rods)[Limbs], float Scale) const;
	void Kindle(FMote& Ember, const FRod (&Rods)[Limbs], float Scale);
	void Breathe(FMote& Puff, const FRod (&Rods)[Limbs], float Scale);

	UPROPERTY()
	TObjectPtr<UStaticMesh> Quad;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Block;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> FlameMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SparkMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SmokeMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> GlowMaterial;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Look;
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> Body;

	TWeakObjectPtr<UStaticMeshComponent> Volume;
	TArray<FMote> Embers;
	TArray<FMote> Puffs;
	TWeakObjectPtr<UStaticMeshComponent> Halo;

	FVector Last = FVector::ZeroVector;
	FVector Moving = FVector::ZeroVector;
	float Strength = 0.f;
	/** Strength as seen: it catches fast and dies down a little slower. */
	float Burning = 0.f;
	float Seed = 0.f;
	bool bBuilt = false;
	bool bShown = false;
};

/** An explosion: flash, fireball, sparks, flying staves, dust, smoke and a scorch mark. */
UCLASS()
class AKeeperBlast : public AActor
{
	GENERATED_BODY()

public:
	AKeeperBlast();

	virtual void Tick(float DeltaSeconds) override;

	/** Scale 1 is a keg going up. Without wreckage there are no staves and no scorch. */
	static AKeeperBlast* Spawn(UWorld* World, const FVector& Ground, float Scale = 1.f, bool bWreckage = true);

private:
	enum class EKind : uint8
	{
		Fireball,
		Dust,
		Smoke,
		Spark,
		Ember,
		Shard,
		ShardFire,
		Halo
	};
	struct FBit
	{
		EKind Kind = EKind::Spark;
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		FVector At;
		FVector Velocity;
		FRotator Turn;
		FRotator Spin;
		float Age = 0.f;
		float Life = 1.f;
		float From = 1.f;
		float To = 1.f;
		float Roll = 0.f;
		int32 Follows = INDEX_NONE;
		bool bResting = false;
	};

	void Burst(float InScale, bool bWreckage);
	FBit& Add(EKind Kind, UMaterialInterface* Material, const FVector& At, float Delay, float Life);
	void Move(FBit& Bit, const KeeperFx::FView& View, float DeltaSeconds);

	UPROPERTY()
	TObjectPtr<UStaticMesh> Quad;
	UPROPERTY()
	TObjectPtr<UStaticMesh> Block;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> BurstMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> FireMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SparkMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SmokeMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> GlowMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> ScorchMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> WoodMaterial;
	UPROPERTY()
	TObjectPtr<UPointLightComponent> Flash;
	UPROPERTY()
	TObjectPtr<UDecalComponent> Scorch;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> ScorchLook;

	TArray<FBit> Bits;
	float Age = 0.f;
	float Scale = 1.f;
	float Floor = 0.f;
	FLinearColor Murk = FLinearColor(0.012f, 0.012f, 0.016f);
};

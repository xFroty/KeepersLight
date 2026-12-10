#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "KeeperFx.generated.h"

class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * The game's own small particle system: flat sprites that turn to the camera,
 * showing flipbooks simulated in Blender (Tools/blender/build_vfx.py).
 * Each sprite is driven through custom primitive data, see Tools/build_effects.py.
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

	/** A new sprite on the owner. It draws nothing until it is placed. */
	UStaticMeshComponent* Sprite(AActor* Owner, USceneComponent* Parent, UStaticMesh* Quad, UMaterialInterface* Material);

	/** Faces the camera, turned by Roll radians. A negative width mirrors the picture. */
	void Face(UStaticMeshComponent& Sprite, const FView& View, const FVector& At, float Width, float Height, float Roll = 0.f);

	/** Stands upright and swings round to the camera, as a flame does. */
	void Stand(UStaticMeshComponent& Sprite, const FView& View, const FVector& At, float Width, float Height);

	/** Lies along its direction of travel with its head forward, as a spark does. */
	void Streak(UStaticMeshComponent& Sprite, const FView& View, const FVector& At, const FVector& Along, float Length, float Width);

	void Paint(UStaticMeshComponent& Sprite, float Frame, float Fade, float Brightness = 1.f, float Phase = 0.f);
	void Colour(UStaticMeshComponent& Sprite, const FLinearColor& Value);
	/** The second colour: the glow of a fire under smoke. */
	void Under(UStaticMeshComponent& Sprite, const FLinearColor& Value);
}

/**
 * A fire that keeps burning: tongues of flame, embers rising off them, smoke and
 * a soft glow in the wet air. The owner shapes it once and then sets its strength.
 */
UCLASS()
class UKeeperFlame : public USceneComponent
{
	GENERATED_BODY()

public:
	UKeeperFlame();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Spread is the radius of the burning ground, Height how tall the flames stand. */
	void Shape(float InSpread, float InHeight, int32 InTongues, int32 InEmbers, int32 InSmoke);

	/** Burns in this colour instead of fire's own, and spits sparks as a flare does. */
	void Dye(const FLinearColor& Colour);

	/** Zero puts it out; one is its usual size. */
	void SetStrength(float InStrength) { Strength = InStrength; }

private:
	struct FTongue
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		FVector Offset;
		float Size = 1.f;
		float Phase = 0.f;
	};
	struct FMote
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		FVector At;
		FVector Velocity;
		float Age = 0.f;
		float Life = 0.f;
		float Size = 1.f;
		float Roll = 0.f;
	};

	void Build();
	void Show(bool bShow);
	void Kindle(FMote& Ember);
	void Billow(FMote& Puff);

	UPROPERTY()
	TObjectPtr<UStaticMesh> Quad;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> FireMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SparkMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> SmokeMaterial;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> GlowMaterial;

	TArray<FTongue> Tongues;
	TArray<FMote> Embers;
	TArray<FMote> Puffs;
	TWeakObjectPtr<UStaticMeshComponent> Halo;

	float Spread = 20.f;
	float Height = 140.f;
	int32 TongueCount = 3;
	int32 EmberCount = 12;
	int32 SmokeCount = 3;
	FLinearColor Dyed = FLinearColor::Black;
	bool bDyed = false;
	float Strength = 0.f;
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

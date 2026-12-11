#include "World/KeeperFx.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/KeeperGameState.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** The wind the rain falls on, in centimetres a second. */
	const FVector Wind(60.f, 22.f, 0.f);

	/** What unlit smoke looks like under the sky at this hour. */
	FLinearColor SmokeShade(const UWorld* World)
	{
		const AKeeperGameState* State = World ? World->GetGameState<AKeeperGameState>() : nullptr;
		return State && State->IsNight() ? FLinearColor(0.011f, 0.012f, 0.017f) : FLinearColor(0.09f, 0.085f, 0.08f);
	}

	FVector Around(float Radius)
	{
		const float Angle = FMath::FRandRange(0.f, UE_TWO_PI);
		const float Out = Radius * FMath::Sqrt(FMath::FRand());
		return FVector(FMath::Cos(Angle) * Out, FMath::Sin(Angle) * Out, 0.f);
	}

	void Place(UStaticMeshComponent& Sprite, const FVector& At, const FVector& Right, const FVector& Down,
		float Width, float Height)
	{
		// The engine's plane is a metre square, lying flat: X runs along the picture, Y down it.
		Sprite.SetWorldTransform(FTransform(FRotationMatrix::MakeFromXY(Right, Down).ToQuat(), At,
			FVector(Width / 100.f, Height / 100.f, 1.f)));
		Sprite.SetVisibility(true);
	}

	/** Puts a cube round the space a volume's shader is to march through. */
	void Enclose(UStaticMeshComponent& Box, const FVector& Low, const FVector& High)
	{
		// The engine's cube is a metre each way.
		Box.SetWorldTransform(FTransform(FQuat::Identity, (Low + High) * 0.5f, (High - Low) / 100.f));
		Box.SetVisibility(true);
	}

	void Tell(UStaticMeshComponent& Box, const FVector4& Shape, const FVector& Base)
	{
		Box.SetCustomPrimitiveDataVector4(12, Shape);
		Box.SetCustomPrimitiveDataVector4(16, FVector4(Base.X, Base.Y, Base.Z, 0.f));
	}

	void Reveal(const TWeakObjectPtr<UStaticMeshComponent>& Mesh, bool bShow)
	{
		if (Mesh.IsValid())
		{
			Mesh->SetVisibility(bShow);
		}
	}
}

KeeperFx::FView KeeperFx::Look(const UObject* Context)
{
	FView View;
	if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(Context, 0))
	{
		const FRotationMatrix Axes(Camera->GetCameraRotation());
		View.At = Camera->GetCameraLocation();
		View.Right = Axes.GetUnitAxis(EAxis::Y);
		View.Up = Axes.GetUnitAxis(EAxis::Z);
		View.bValid = true;
	}
	return View;
}

UStaticMeshComponent* KeeperFx::Sprite(AActor* Owner, USceneComponent* Parent, UStaticMesh* Quad, UMaterialInterface* Material)
{
	UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(Owner);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetStaticMesh(Quad);
	Component->SetMaterial(0, Material);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetGenerateOverlapEvents(false);
	Component->SetCanEverAffectNavigation(false);
	Component->SetCastShadow(false);
	Component->bReceivesDecals = false;
	Component->bAffectDistanceFieldLighting = false;
	Component->bVisibleInRayTracing = false;
	Component->SetUsingAbsoluteLocation(true);
	Component->SetUsingAbsoluteRotation(true);
	Component->SetUsingAbsoluteScale(true);
	Component->SetupAttachment(Parent ? Parent : Owner->GetRootComponent());
	Component->SetVisibility(false);
	Component->RegisterComponent();
	return Component;
}

void KeeperFx::Face(UStaticMeshComponent& Sprite, const FView& View, const FVector& At, float Width, float Height, float Roll)
{
	float Sine = 0.f;
	float Cosine = 1.f;
	FMath::SinCos(&Sine, &Cosine, Roll);
	const FVector Right = View.Right * Cosine + View.Up * Sine;
	const FVector Up = View.Up * Cosine - View.Right * Sine;
	Place(Sprite, At, Right, -Up, Width, Height);
}

void KeeperFx::Streak(UStaticMeshComponent& Sprite, const FView& View, const FVector& At, const FVector& Along,
	float Length, float Width)
{
	const FVector Forward = Along.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	FVector Side = FVector::CrossProduct(Forward, (View.At - At).GetSafeNormal()).GetSafeNormal();
	if (Side.IsNearlyZero())
	{
		Side = View.Right;
	}
	Place(Sprite, At, Side, -Forward, Width, Length);
}

void KeeperFx::Blaze(UStaticMeshComponent& Box, const FVector& Ground, float Radius, float Height)
{
	// The same room the shader of M_Flame keeps its flames inside.
	const float Wide = FMath::Clamp((Radius - 35.f) / 90.f, 0.f, 1.f);
	const float Wall = Radius * 1.25f + Height * 0.45f;
	Enclose(Box, Ground + FVector(-Wall, -Wall, -8.f), Ground + FVector(Wall, Wall, Height * (1.85f + 0.5f * Wide)));
	Tell(Box, FVector4(Radius, Height, 0.f, 0.f), Ground);
}

void KeeperFx::Billow(UStaticMeshComponent& Box, const FVector& Mid, float Radius, float Squash)
{
	const FVector Half(Radius, Radius, Radius * Squash);
	Enclose(Box, Mid - Half, Mid + Half);
	Tell(Box, FVector4(Radius, Squash, 0.f, 0.f), Mid);
}

void KeeperFx::Column(UStaticMeshComponent& Box, const FVector& Foot, float Width, float Tall)
{
	// How far the wind carries it for every step it climbs.
	const FVector2D Lean(Wind.X / 150.f, Wind.Y / 150.f);
	const float Top = (Width + 0.2f * Tall) * 1.35f;
	const FVector Low(FMath::Min(0.f, Lean.X * Tall) - Top, FMath::Min(0.f, Lean.Y * Tall) - Top, 0.f);
	const FVector High(FMath::Max(0.f, Lean.X * Tall) + Top, FMath::Max(0.f, Lean.Y * Tall) + Top, Tall);
	Enclose(Box, Foot + Low, Foot + High);
	Tell(Box, FVector4(Width, Tall, Lean.X, Lean.Y), Foot);
}

void KeeperFx::Paint(UStaticMeshComponent& Sprite, float Frame, float Fade, float Brightness, float Phase)
{
	Sprite.SetCustomPrimitiveDataVector4(0, FVector4(Frame, Fade, Brightness, Phase));
}

void KeeperFx::Colour(UStaticMeshComponent& Sprite, const FLinearColor& Value)
{
	Sprite.SetCustomPrimitiveDataVector4(4, FVector4(Value.R, Value.G, Value.B, 1.f));
}

void KeeperFx::Under(UStaticMeshComponent& Sprite, const FLinearColor& Value)
{
	Sprite.SetCustomPrimitiveDataVector4(8, FVector4(Value.R, Value.G, Value.B, 1.f));
}

UKeeperFlame::UKeeperFlame()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Burning(TEXT("/Game/KeepersLight/Art/Effects/M_Flame.M_Flame"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Flying(TEXT("/Game/KeepersLight/Art/Effects/M_Spark.M_Spark"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Smoking(TEXT("/Game/KeepersLight/Art/Effects/M_Smoke.M_Smoke"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Rising(TEXT("/Game/KeepersLight/Art/Effects/M_Plume.M_Plume"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glowing(TEXT("/Game/KeepersLight/Art/Effects/M_Glow.M_Glow"));
	Quad = Plane.Object;
	Block = Cube.Object;
	FlameMaterial = Burning.Object;
	SparkMaterial = Flying.Object;
	SmokeMaterial = Smoking.Object;
	PlumeMaterial = Rising.Object;
	GlowMaterial = Glowing.Object;
}

void UKeeperFlame::Shape(float InSpread, float InHeight, int32 InEmbers, int32 InPuffs)
{
	Spread = InSpread;
	Height = InHeight;
	EmberCount = InEmbers;
	PuffCount = InPuffs;
}

void UKeeperFlame::Dye(const FLinearColor& Colour)
{
	Dyed = Colour;
	bDyed = true;
}

void UKeeperFlame::Build()
{
	bBuilt = true;
	AActor* Owner = GetOwner();
	Seed = FMath::FRand();
	Fire = KeeperFx::Sprite(Owner, this, Block, FlameMaterial);
	if (bDyed)
	{
		KeeperFx::Colour(*Fire, Dyed);
	}
	for (int32 Index = 0; Index < EmberCount; ++Index)
	{
		FMote& Ember = Embers.AddDefaulted_GetRef();
		Ember.Mesh = KeeperFx::Sprite(Owner, this, Quad, SparkMaterial);
		KeeperFx::Colour(*Ember.Mesh, bDyed ? Dyed * 0.6f + FLinearColor(0.4f, 0.3f, 0.2f) : FLinearColor(1.f, 0.42f, 0.08f));
		Kindle(Ember);
		Ember.Age = FMath::FRandRange(0.f, Ember.Life);
	}
	for (int32 Index = 0; Index < PuffCount; ++Index)
	{
		FMote& Puff = Puffs.AddDefaulted_GetRef();
		Puff.Mesh = KeeperFx::Sprite(Owner, this, Block, SmokeMaterial);
		Breathe(Puff);
		Puff.Age = Puff.Life * Index / PuffCount;
		Puff.At += Puff.Velocity * Puff.Age;
	}
	if (PuffCount == 0)
	{
		Plume = KeeperFx::Sprite(Owner, this, Block, PlumeMaterial);
	}
	Halo = KeeperFx::Sprite(Owner, this, Quad, GlowMaterial);
	KeeperFx::Colour(*Halo, bDyed ? Dyed : FLinearColor(1.f, 0.36f, 0.07f));
}

void UKeeperFlame::Kindle(FMote& Ember)
{
	Ember.Age = 0.f;
	Ember.Size = FMath::FRandRange(1.6f, 3.4f);
	if (bDyed)
	{
		// A flare spits: fast, in every direction, and falling.
		Ember.At = GetComponentLocation() + FVector(0.f, 0.f, 6.f);
		Ember.Velocity = (FMath::VRand() + FVector(0.f, 0.f, 0.9f)) * FMath::FRandRange(80.f, 260.f);
		Ember.Life = FMath::FRandRange(0.2f, 0.65f);
		return;
	}
	Ember.At = GetComponentLocation() + Around(Spread + Height * 0.12f)
		+ FVector(0.f, 0.f, Height * FMath::FRandRange(0.1f, 0.55f));
	Ember.Velocity = FVector(FMath::FRandRange(-30.f, 30.f), FMath::FRandRange(-30.f, 30.f),
		Height * FMath::FRandRange(0.35f, 0.8f)) + Wind * 0.4f;
	Ember.Life = FMath::FRandRange(1.f, 2.6f);
}

void UKeeperFlame::Breathe(FMote& Puff)
{
	Puff.Age = 0.f;
	Puff.At = GetComponentLocation() + Around(Spread * 0.7f) + FVector(0.f, 0.f, Height * 0.85f);
	Puff.Velocity = FVector(0.f, 0.f, FMath::FRandRange(40.f, 75.f)) + Wind;
	Puff.Life = FMath::FRandRange(3.5f, 5.5f);
	Puff.Size = FMath::FRandRange(0.8f, 1.25f);
	Puff.Seed = FMath::FRand();
}

void UKeeperFlame::Show(bool bShow)
{
	bShown = bShow;
	Reveal(Fire, bShow);
	Reveal(Plume, bShow);
	for (const FMote& Ember : Embers) { Reveal(Ember.Mesh, bShow); }
	for (const FMote& Puff : Puffs) { Reveal(Puff.Mesh, bShow); }
	Reveal(Halo, bShow);
}

void UKeeperFlame::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const bool bAlight = Strength > 0.01f && GetOwner() && !GetOwner()->IsHidden();
	if (!bAlight)
	{
		if (bShown)
		{
			Show(false);
		}
		return;
	}
	if (!bBuilt)
	{
		Build();
	}
	bShown = true;
	const KeeperFx::FView View = KeeperFx::Look(this);
	if (!View.bValid)
	{
		return;
	}

	const FVector Base = GetComponentLocation();
	const float Grown = FMath::Sqrt(Strength);
	const float Fade = FMath::Min(1.f, Strength * 3.f);
	const float Time = GetWorld()->GetTimeSeconds();
	// A flare has no patch of ground burning, only its own head.
	const float Radius = FMath::Max(Spread, Height * 0.16f) * Grown;
	const float Tall = Height * Grown * (1.f + 0.07f * FMath::PerlinNoise1D(Time * 1.4f + Seed * 40.f));
	if (Fire.IsValid())
	{
		KeeperFx::Blaze(*Fire, Base, Radius, Tall);
		KeeperFx::Paint(*Fire, bDyed ? 1.f : 0.f, Fade, bDyed ? 1.7f : 1.05f, Seed);
	}

	for (FMote& Ember : Embers)
	{
		if (!Ember.Mesh.IsValid())
		{
			continue;
		}
		Ember.Age += DeltaTime;
		if (Ember.Age >= Ember.Life)
		{
			Kindle(Ember);
		}
		Ember.Velocity.Z -= (bDyed ? 600.f : 0.f) * DeltaTime;
		const FVector Swirl(FMath::PerlinNoise1D(Time * 1.1f + Ember.Size * 31.f),
			FMath::PerlinNoise1D(Time * 1.1f + Ember.Size * 57.f), 0.f);
		const FVector Step = Ember.Velocity + (bDyed ? FVector::ZeroVector : Swirl * 55.f);
		Ember.At += Step * DeltaTime;
		const float Left = 1.f - Ember.Age / Ember.Life;
		KeeperFx::Streak(*Ember.Mesh, View, Ember.At, Step, FMath::Max(Ember.Size, Step.Size() * 0.045f), Ember.Size);
		KeeperFx::Paint(*Ember.Mesh, 0.f, Left * Fade, bDyed ? 14.f : 7.f);
	}

	const FLinearColor Shade = SmokeShade(GetWorld());
	const FLinearColor Lit = (bDyed ? Dyed * 0.09f : FLinearColor(0.09f, 0.028f, 0.004f));
	for (FMote& Puff : Puffs)
	{
		if (!Puff.Mesh.IsValid())
		{
			continue;
		}
		Puff.Age += DeltaTime;
		if (Puff.Age >= Puff.Life)
		{
			Breathe(Puff);
		}
		Puff.At += Puff.Velocity * DeltaTime;
		const float Along = Puff.Age / Puff.Life;
		KeeperFx::Billow(*Puff.Mesh, Puff.At, Height * FMath::Lerp(0.3f, 1.1f, Along) * Puff.Size * Grown);
		KeeperFx::Paint(*Puff.Mesh, Puff.Age, 0.5f * Fade * FMath::Min(1.f, Along * 4.f) * (1.f - Along), 1.f, Puff.Seed);
		KeeperFx::Colour(*Puff.Mesh, Shade);
		KeeperFx::Under(*Puff.Mesh, Lit * (1.f - Along));
	}

	if (Plume.IsValid())
	{
		KeeperFx::Column(*Plume, Base + FVector(0.f, 0.f, Tall * 0.7f), Spread * Grown * 0.7f + Tall * 0.16f, Tall * 3.8f);
		KeeperFx::Paint(*Plume, 0.f, 0.75f * Fade, 1.f, Seed);
		KeeperFx::Colour(*Plume, Shade);
		KeeperFx::Under(*Plume, Lit);
	}

	if (Halo.IsValid())
	{
		const float Side = Height * 3.6f * Grown + Spread * 2.f;
		KeeperFx::Face(*Halo, View, Base + FVector(0.f, 0.f, Height * 0.4f), Side, Side);
		KeeperFx::Paint(*Halo, 0.f, Fade,
			(bDyed ? 0.5f : 0.085f) * (0.9f + 0.1f * FMath::PerlinNoise1D(Time * (bDyed ? 7.f : 3.f))));
	}
}

UKeeperBodyFire::UKeeperBodyFire()
{
	PrimaryComponentTick.bCanEverTick = true;
	// After the animation has put the bones where they are going to be drawn.
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Wrapping(TEXT("/Game/KeepersLight/Art/Effects/M_Blaze.M_Blaze"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Flying(TEXT("/Game/KeepersLight/Art/Effects/M_Spark.M_Spark"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Smoking(TEXT("/Game/KeepersLight/Art/Effects/M_Smoke.M_Smoke"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glowing(TEXT("/Game/KeepersLight/Art/Effects/M_Glow.M_Glow"));
	Quad = Plane.Object;
	Block = Cube.Object;
	FlameMaterial = Wrapping.Object;
	SparkMaterial = Flying.Object;
	SmokeMaterial = Smoking.Object;
	GlowMaterial = Glowing.Object;
}

void UKeeperBodyFire::Wrap(USkeletalMeshComponent* InBody)
{
	Body = InBody;
	if (Body)
	{
		AddTickPrerequisiteComponent(Body);
	}
}

void UKeeperBodyFire::Measure(FRod (&Rods)[Limbs], float Scale) const
{
	struct FLimb
	{
		const TCHAR* From;
		const TCHAR* To;
		/** Thickness, and how far past the second joint it reaches, as a share of its length. */
		float Radius;
		float Past;
	};
	// The bones of Tools/blender/build_creature.py.
	static const FLimb Skeleton[Limbs] = {
		{ TEXT("pelvis"), TEXT("chest"), 14.f, 0.f },
		{ TEXT("chest"), TEXT("neck"), 15.f, 0.f },
		{ TEXT("neck"), TEXT("head"), 10.f, 0.9f },
		{ TEXT("upperarm_l"), TEXT("upperarm_r"), 8.f, 0.f },
		{ TEXT("upperarm_l"), TEXT("forearm_l"), 6.5f, 0.f },
		{ TEXT("forearm_l"), TEXT("hand_l"), 4.5f, 0.35f },
		{ TEXT("upperarm_r"), TEXT("forearm_r"), 6.5f, 0.f },
		{ TEXT("forearm_r"), TEXT("hand_r"), 4.5f, 0.35f },
		{ TEXT("thigh_l"), TEXT("shin_l"), 8.5f, 0.f },
		{ TEXT("shin_l"), TEXT("foot_l"), 5.5f, 0.f },
		{ TEXT("thigh_r"), TEXT("shin_r"), 8.5f, 0.f },
		{ TEXT("shin_r"), TEXT("foot_r"), 5.5f, 0.f },
	};
	for (int32 Index = 0; Index < Limbs; ++Index)
	{
		const FLimb& Limb = Skeleton[Index];
		const FVector From = Body->GetSocketLocation(Limb.From);
		const FVector To = Body->GetSocketLocation(Limb.To);
		Rods[Index] = { From, To + (To - From) * Limb.Past, Limb.Radius * Scale };
	}
}

void UKeeperBodyFire::Build()
{
	bBuilt = true;
	AActor* Owner = GetOwner();
	Seed = FMath::FRand();
	Look = UMaterialInstanceDynamic::Create(FlameMaterial, this);
	Volume = KeeperFx::Sprite(Owner, this, Block, Look);
	for (int32 Index = 0; Index < 22; ++Index)
	{
		FMote& Ember = Embers.AddDefaulted_GetRef();
		Ember.Mesh = KeeperFx::Sprite(Owner, this, Quad, SparkMaterial);
		KeeperFx::Colour(*Ember.Mesh, FLinearColor(1.f, 0.42f, 0.08f));
		// Not born until its turn, so they do not all leave at once.
		Ember.Life = FMath::FRandRange(0.f, 0.9f);
	}
	for (int32 Index = 0; Index < 6; ++Index)
	{
		FMote& Puff = Puffs.AddDefaulted_GetRef();
		Puff.Mesh = KeeperFx::Sprite(Owner, this, Block, SmokeMaterial);
		Puff.Life = 0.4f * Index;
	}
	Halo = KeeperFx::Sprite(Owner, this, Quad, GlowMaterial);
	KeeperFx::Colour(*Halo, FLinearColor(1.f, 0.36f, 0.07f));
}

void UKeeperBodyFire::Kindle(FMote& Ember, const FRod (&Rods)[Limbs], float Scale)
{
	const FRod& Rod = Rods[FMath::RandRange(0, Limbs - 1)];
	Ember.bBorn = true;
	Ember.Age = 0.f;
	Ember.Life = FMath::FRandRange(0.45f, 1.3f);
	Ember.Size = FMath::FRandRange(1.2f, 2.6f) * FMath::Sqrt(Scale);
	Ember.At = FMath::Lerp(Rod.From, Rod.To, FMath::FRand()) + FMath::VRand() * Rod.Radius;
	Ember.Velocity = FVector(FMath::FRandRange(-45.f, 45.f), FMath::FRandRange(-45.f, 45.f),
		FMath::FRandRange(40.f, 120.f)) + Wind * 0.4f + Moving * 0.4f;
}

void UKeeperBodyFire::Breathe(FMote& Puff, const FRod (&Rods)[Limbs], float Scale)
{
	// Off the head and shoulders, where the flames end.
	const FRod& Rod = Rods[FMath::RandRange(1, 3)];
	Puff.bBorn = true;
	Puff.Age = 0.f;
	Puff.Life = FMath::FRandRange(2.f, 2.8f);
	Puff.Size = FMath::FRandRange(0.85f, 1.2f) * Scale;
	Puff.Seed = FMath::FRand();
	Puff.At = FMath::Lerp(Rod.From, Rod.To, FMath::FRand()) + FVector(0.f, 0.f, 55.f * Scale);
	Puff.Velocity = FVector(0.f, 0.f, FMath::FRandRange(70.f, 120.f)) + Wind * 0.7f;
}

void UKeeperBodyFire::Show(bool bShow)
{
	bShown = bShow;
	Reveal(Volume, bShow);
	for (const FMote& Ember : Embers) { Reveal(Ember.Mesh, bShow && Ember.bBorn); }
	for (const FMote& Puff : Puffs) { Reveal(Puff.Mesh, bShow && Puff.bBorn); }
	Reveal(Halo, bShow);
}

void UKeeperBodyFire::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	Burning = FMath::FInterpTo(Burning, Strength, DeltaTime, Strength > Burning ? 12.f : 6.f);
	if (Burning <= 0.03f || !Body || !GetOwner() || GetOwner()->IsHidden())
	{
		if (bShown)
		{
			Show(false);
		}
		return;
	}
	const float Scale = Body->GetComponentScale().Z;
	if (!bBuilt)
	{
		Build();
	}
	// The flames trail behind a body on the move.
	const FVector Here = Body->GetComponentLocation();
	const FVector Step = bShown && DeltaTime > UE_SMALL_NUMBER ? (Here - Last) / DeltaTime : FVector::ZeroVector;
	Moving = FMath::VInterpTo(Moving, Step.GetClampedToMaxSize2D(600.f), DeltaTime, 5.f);
	Last = Here;
	bShown = true;
	const KeeperFx::FView View = KeeperFx::Look(this);
	if (!View.bValid || !Volume.IsValid() || !Look)
	{
		return;
	}

	FRod Rods[Limbs];
	Measure(Rods, Scale);
	static const FName Starts[Limbs] = { "A0", "A1", "A2", "A3", "A4", "A5", "A6", "A7", "A8", "A9", "A10", "A11" };
	static const FName Ends[Limbs] = { "B0", "B1", "B2", "B3", "B4", "B5", "B6", "B7", "B8", "B9", "B10", "B11" };
	FBox Round(ForceInit);
	for (int32 Index = 0; Index < Limbs; ++Index)
	{
		const FRod& Rod = Rods[Index];
		Round += Rod.From;
		Round += Rod.To;
		Look->SetVectorParameterValue(Starts[Index], FLinearColor(Rod.From.X, Rod.From.Y, Rod.From.Z, Rod.Radius));
		Look->SetVectorParameterValue(Ends[Index], FLinearColor(Rod.To.X, Rod.To.Y, Rod.To.Z, 0.f));
	}

	// Room round the limbs for the flames the shader of M_Blaze grows off them: to the sides, and above.
	const FVector2D Drift(FMath::Clamp(Moving.X / 220.f, -1.2f, 1.2f), FMath::Clamp(Moving.Y / 220.f, -1.2f, 1.2f));
	const float Side = 38.f * Scale;
	const float Above = Scale * (20.f + 8.f * (0.65f + 0.35f * Burning) * 3.4f * (0.6f + 0.4f * Burning) * 1.5f);
	FVector Low = Round.Min - FVector(Side, Side, 22.f * Scale);
	FVector High = Round.Max + FVector(Side, Side, Above);
	// Behind it, where the trailing flames go.
	const FVector2D Trail = Drift * Above * 0.7f;
	Low.X -= FMath::Max(0.f, Trail.X);
	Low.Y -= FMath::Max(0.f, Trail.Y);
	High.X -= FMath::Min(0.f, Trail.X);
	High.Y -= FMath::Min(0.f, Trail.Y);
	const FVector Mid = (Low + High) * 0.5f;
	const FVector Half = (High - Low) * 0.5f;
	const float Fade = FMath::Min(1.f, Burning * 2.5f);
	Look->SetVectorParameterValue(TEXT("Box"), FLinearColor(Mid.X, Mid.Y, Mid.Z, Scale));
	Look->SetVectorParameterValue(TEXT("HalfBox"), FLinearColor(Half.X, Half.Y, Half.Z, Burning));
	Look->SetVectorParameterValue(TEXT("Drift"), FLinearColor(Drift.X, Drift.Y, 0.f, 0.f));
	Look->SetScalarParameterValue(TEXT("Fade"), Fade);
	Look->SetScalarParameterValue(TEXT("Phase"), Seed);
	Enclose(*Volume, Low, High);

	const float Time = GetWorld()->GetTimeSeconds();
	for (FMote& Ember : Embers)
	{
		if (!Ember.Mesh.IsValid())
		{
			continue;
		}
		Ember.Age += DeltaTime;
		if (Ember.Age >= Ember.Life)
		{
			Kindle(Ember, Rods, Scale);
		}
		if (!Ember.bBorn)
		{
			continue;
		}
		const FVector Swirl(FMath::PerlinNoise1D(Time * 1.1f + Ember.Size * 31.f),
			FMath::PerlinNoise1D(Time * 1.1f + Ember.Size * 57.f), 0.f);
		const FVector Way = Ember.Velocity + Swirl * 55.f;
		Ember.At += Way * DeltaTime;
		KeeperFx::Streak(*Ember.Mesh, View, Ember.At, Way, FMath::Max(Ember.Size, Way.Size() * 0.04f), Ember.Size);
		KeeperFx::Paint(*Ember.Mesh, 0.f, (1.f - Ember.Age / Ember.Life) * Fade, 7.f);
	}

	const FLinearColor Shade = SmokeShade(GetWorld());
	for (FMote& Puff : Puffs)
	{
		if (!Puff.Mesh.IsValid())
		{
			continue;
		}
		Puff.Age += DeltaTime;
		if (Puff.Age >= Puff.Life)
		{
			Breathe(Puff, Rods, Scale);
		}
		if (!Puff.bBorn)
		{
			continue;
		}
		Puff.At += Puff.Velocity * DeltaTime;
		const float Along = Puff.Age / Puff.Life;
		KeeperFx::Billow(*Puff.Mesh, Puff.At, FMath::Lerp(22.f, 85.f, Along) * Puff.Size);
		KeeperFx::Paint(*Puff.Mesh, Puff.Age, 0.55f * Fade * FMath::Min(1.f, Along * 3.f) * (1.f - Along), 1.f, Puff.Seed);
		KeeperFx::Colour(*Puff.Mesh, Shade);
		KeeperFx::Under(*Puff.Mesh, FLinearColor(0.07f, 0.022f, 0.003f) * FMath::Square(1.f - Along));
	}

	if (Halo.IsValid())
	{
		const float Wide = 360.f * Scale * (0.7f + 0.3f * Burning);
		KeeperFx::Face(*Halo, View, Rods[1].From, Wide, Wide);
		KeeperFx::Paint(*Halo, 0.f, Fade, 0.06f * (0.9f + 0.1f * FMath::PerlinNoise1D(Time * 3.f)));
	}
}

AKeeperBlast::AKeeperBlast()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Fireball(TEXT("/Game/KeepersLight/Art/Effects/M_Burst.M_Burst"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Burning(TEXT("/Game/KeepersLight/Art/Effects/M_Flame.M_Flame"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Flying(TEXT("/Game/KeepersLight/Art/Effects/M_Spark.M_Spark"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Smoking(TEXT("/Game/KeepersLight/Art/Effects/M_Smoke.M_Smoke"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glowing(TEXT("/Game/KeepersLight/Art/Effects/M_Glow.M_Glow"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Burnt(TEXT("/Game/KeepersLight/Art/Effects/M_Scorch.M_Scorch"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Wood(TEXT("/Game/KeepersLight/Art/Materials/MI_Wood.MI_Wood"));
	Quad = Plane.Object;
	Block = Cube.Object;
	BurstMaterial = Fireball.Object;
	FireMaterial = Burning.Object;
	SparkMaterial = Flying.Object;
	SmokeMaterial = Smoking.Object;
	GlowMaterial = Glowing.Object;
	ScorchMaterial = Burnt.Object;
	WoodMaterial = Wood.Object;

	Flash = CreateDefaultSubobject<UPointLightComponent>(TEXT("Flash"));
	Flash->SetupAttachment(RootComponent);
	Flash->SetRelativeLocation(FVector(0.f, 0.f, 190.f));
	Flash->IntensityUnits = ELightUnits::Candelas;
	Flash->Intensity = 0.f;
	Flash->SourceRadius = 90.f;
	Flash->VolumetricScatteringIntensity = 0.7f;
}

AKeeperBlast* AKeeperBlast::Spawn(UWorld* World, const FVector& Ground, float Scale, bool bWreckage)
{
	AKeeperBlast* Blast = World ? World->SpawnActor<AKeeperBlast>(Ground, FRotator::ZeroRotator) : nullptr;
	if (Blast)
	{
		Blast->Burst(Scale, bWreckage);
	}
	return Blast;
}

AKeeperBlast::FBit& AKeeperBlast::Add(EKind Kind, UMaterialInterface* Material, const FVector& At, float Delay, float Life)
{
	FBit& Bit = Bits.AddDefaulted_GetRef();
	Bit.Kind = Kind;
	Bit.At = At;
	Bit.Age = -Delay;
	Bit.Life = Life;
	const bool bSolid = Kind == EKind::Shard || Kind == EKind::ShardFire || Kind == EKind::Dust || Kind == EKind::Smoke;
	Bit.Mesh = KeeperFx::Sprite(this, RootComponent, bSolid ? Block : Quad, Material);
	return Bit;
}

void AKeeperBlast::Burst(float InScale, bool bWreckage)
{
	Scale = InScale;
	const FVector Here = GetActorLocation();
	Floor = Here.Z;
	FHitResult Ground;
	FCollisionQueryParams Query;
	Query.AddIgnoredActor(this);
	if (GetWorld()->LineTraceSingleByObjectType(Ground, Here + FVector(0.f, 0.f, 60.f), Here - FVector(0.f, 0.f, 500.f),
		FCollisionObjectQueryParams(ECC_WorldStatic), Query))
	{
		Floor = Ground.Location.Z;
	}
	Murk = SmokeShade(GetWorld());
	const float Big = Scale;
	const float Fast = FMath::Sqrt(Scale);

	// The ball of fire, and a few smaller ones tumbling out of its sides.
	{
		FBit& Main = Add(EKind::Fireball, BurstMaterial, Here + FVector(0.f, 0.f, 215.f * Big), 0.f, 2.7f);
		Main.From = 640.f * Big;
		Main.To = 900.f * Big;
	}
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FBit& Side = Add(EKind::Fireball, BurstMaterial,
			Here + Around(190.f * Big) + FVector(0.f, 0.f, FMath::FRandRange(80.f, 300.f) * Big),
			FMath::FRandRange(0.02f, 0.16f), FMath::FRandRange(1.5f, 2.2f));
		Side.From = FMath::FRandRange(260.f, 380.f) * Big;
		Side.To = Side.From * 1.5f;
		Side.Roll = FMath::FRandRange(-1.f, 1.f);
		Side.Velocity = (Side.At - Here).GetSafeNormal() * 190.f * Fast;
	}
	{
		FBit& Halo = Add(EKind::Halo, GlowMaterial, Here + FVector(0.f, 0.f, 170.f * Big), 0.f, 0.5f);
		Halo.From = 1100.f * Big;
		Halo.To = 2100.f * Big;
		KeeperFx::Colour(*Halo.Mesh, FLinearColor(1.f, 0.55f, 0.2f));
	}

	// Dust thrown out along the ground.
	const int32 Dust = FMath::RoundToInt(18 * FMath::Min(1.f, Scale + 0.2f));
	for (int32 Index = 0; Index < Dust; ++Index)
	{
		const float Angle = UE_TWO_PI * Index / Dust + FMath::FRandRange(-0.15f, 0.15f);
		const FVector Out(FMath::Cos(Angle), FMath::Sin(Angle), 0.f);
		FBit& Puff = Add(EKind::Dust, SmokeMaterial, FVector(Here.X, Here.Y, Floor + 35.f) + Out * 60.f * Big,
			0.f, FMath::FRandRange(1.4f, 2.5f));
		Puff.Velocity = Out * FMath::FRandRange(800.f, 1500.f) * Fast + FVector(0.f, 0.f, FMath::FRandRange(10.f, 90.f));
		Puff.From = 90.f * Big;
		Puff.To = FMath::FRandRange(300.f, 440.f) * Big;
		Puff.Roll = FMath::FRandRange(0.f, UE_TWO_PI);
	}

	// The column that stands over it afterwards.
	const int32 Column = FMath::RoundToInt(14 * Scale);
	for (int32 Index = 0; Index < Column; ++Index)
	{
		FBit& Puff = Add(EKind::Smoke, SmokeMaterial,
			Here + Around(140.f * Big) + FVector(0.f, 0.f, FMath::FRandRange(80.f, 320.f) * Big),
			FMath::FRandRange(0.3f, 1.9f), FMath::FRandRange(4.f, 7.5f));
		Puff.Velocity = FVector(FMath::FRandRange(-50.f, 50.f), FMath::FRandRange(-50.f, 50.f),
			FMath::FRandRange(130.f, 330.f) * Fast) + Wind;
		Puff.From = FMath::FRandRange(180.f, 260.f) * Big;
		Puff.To = FMath::FRandRange(480.f, 700.f) * Big;
		Puff.Roll = FMath::FRandRange(0.f, UE_TWO_PI);
	}

	// Sparks, flung hard and falling.
	const int32 Sparks = FMath::RoundToInt(110 * Scale);
	for (int32 Index = 0; Index < Sparks; ++Index)
	{
		FBit& Spark = Add(EKind::Spark, SparkMaterial, Here + FVector(0.f, 0.f, 90.f * Big), 0.f,
			FMath::FRandRange(0.45f, 1.9f));
		FVector Way = FMath::VRand();
		Way.Z = FMath::Abs(Way.Z) * 0.9f + 0.1f;
		Spark.Velocity = Way.GetSafeNormal() * FMath::FRandRange(500.f, 2600.f) * Fast;
		Spark.From = FMath::FRandRange(2.2f, 5.f);
		KeeperFx::Colour(*Spark.Mesh, FLinearColor(1.f, FMath::FRandRange(0.35f, 0.65f), 0.09f));
	}
	const int32 Motes = FMath::RoundToInt(60 * Scale);
	for (int32 Index = 0; Index < Motes; ++Index)
	{
		FBit& Ember = Add(EKind::Ember, SparkMaterial,
			Here + Around(260.f * Big) + FVector(0.f, 0.f, FMath::FRandRange(60.f, 420.f) * Big),
			FMath::FRandRange(0.1f, 0.9f), FMath::FRandRange(1.6f, 5.f));
		Ember.Velocity = FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-90.f, 90.f),
			FMath::FRandRange(40.f, 190.f)) + Wind;
		Ember.From = FMath::FRandRange(2.f, 4.5f);
		KeeperFx::Colour(*Ember.Mesh, FLinearColor(1.f, 0.36f, 0.05f));
	}

	if (bWreckage)
	{
		// Staves of the drum, tumbling; some of them still alight.
		for (int32 Index = 0; Index < 16; ++Index)
		{
			const int32 Slot = Bits.Num();
			FBit& Stave = Add(EKind::Shard, WoodMaterial, Here + Around(30.f) + FVector(0.f, 0.f, 60.f), 0.f, 38.f);
			const FVector Out = Around(1.f).GetSafeNormal();
			Stave.Velocity = Out * FMath::FRandRange(250.f, 1000.f) + FVector(0.f, 0.f, FMath::FRandRange(380.f, 1150.f));
			Stave.Turn = FRotator(FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(-180.f, 180.f));
			Stave.Spin = FRotator(FMath::FRandRange(-620.f, 620.f), FMath::FRandRange(-420.f, 420.f), FMath::FRandRange(-620.f, 620.f));
			Stave.From = FMath::FRandRange(22.f, 55.f);
			Stave.Mesh->SetCastShadow(true);
			if (Index < 5)
			{
				// A copy: adding the flame may move the stave out from under a reference.
				const FVector Foot = Stave.At;
				FBit& Flame = Add(EKind::ShardFire, FireMaterial, Foot, 0.f, FMath::FRandRange(3.f, 6.f));
				Flame.Follows = Slot;
				Flame.From = FMath::FRandRange(45.f, 80.f);
				Flame.Roll = FMath::FRand();
			}
		}

		ScorchLook = UMaterialInstanceDynamic::Create(ScorchMaterial, this);
		Scorch = NewObject<UDecalComponent>(this);
		Scorch->SetupAttachment(RootComponent);
		Scorch->SetUsingAbsoluteLocation(true);
		Scorch->SetUsingAbsoluteRotation(true);
		Scorch->DecalSize = FVector(110.f, 430.f * Big, 430.f * Big);
		Scorch->SetDecalMaterial(ScorchLook);
		Scorch->SetWorldLocationAndRotation(FVector(Here.X, Here.Y, Floor),
			FRotator(-90.f, FMath::FRandRange(0.f, 360.f), 0.f));
		Scorch->RegisterComponent();
	}

	Flash->SetAttenuationRadius(3200.f * Fast);
	SetLifeSpan(bWreckage ? 40.f : 9.f);
}

void AKeeperBlast::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;

	const float Peak = 4800.f * Scale;
	const float Light = Peak * FMath::Exp(-Age * 8.f) + Peak * 0.1f * FMath::Exp(-Age * 1.3f);
	Flash->SetVisibility(Age < 3.5f);
	Flash->SetIntensity(Light * (1.f + 0.25f * FMath::PerlinNoise1D(Age * 23.f)) * FMath::Clamp((3.5f - Age) / 1.f, 0.f, 1.f));
	Flash->SetLightColor(FMath::Lerp(FLinearColor(1.f, 0.72f, 0.42f), FLinearColor(1.f, 0.3f, 0.06f),
		FMath::Min(1.f, Age * 2.f)));

	if (ScorchLook)
	{
		ScorchLook->SetScalarParameterValue(TEXT("Ember"), FMath::Max(0.f, 1.f - Age / 9.f));
		ScorchLook->SetScalarParameterValue(TEXT("Fade"), FMath::Clamp((40.f - Age) / 8.f, 0.f, 1.f));
	}

	const KeeperFx::FView View = KeeperFx::Look(this);
	if (!View.bValid)
	{
		return;
	}
	for (FBit& Bit : Bits)
	{
		Move(Bit, View, DeltaSeconds);
	}
}

void AKeeperBlast::Move(FBit& Bit, const KeeperFx::FView& View, float DeltaSeconds)
{
	UStaticMeshComponent* Mesh = Bit.Mesh.Get();
	if (!Mesh)
	{
		return;
	}
	Bit.Age += DeltaSeconds;
	if (Bit.Age < 0.f)
	{
		return;
	}
	if (Bit.Age >= Bit.Life)
	{
		Mesh->DestroyComponent();
		return;
	}
	const float Along = Bit.Age / Bit.Life;

	switch (Bit.Kind)
	{
	case EKind::Fireball:
	{
		Bit.Velocity *= FMath::Exp(-2.f * DeltaSeconds);
		Bit.At += Bit.Velocity * DeltaSeconds;
		const float Side = FMath::Lerp(Bit.From, Bit.To, FMath::Sqrt(Along));
		KeeperFx::Face(*Mesh, View, Bit.At, Side, Side, Bit.Roll);
		KeeperFx::Paint(*Mesh, 63.f * FMath::Pow(Along, 0.82f), FMath::Min(1.f, (1.f - Along) * 2.2f),
			FMath::Lerp(2.4f, 1.1f, FMath::Min(1.f, Bit.Age * 2.f)));
		KeeperFx::Colour(*Mesh, Murk * 2.f);
		KeeperFx::Under(*Mesh, FLinearColor(0.12f, 0.03f, 0.004f) * (1.f - Along));
		break;
	}
	case EKind::Dust:
	{
		Bit.Velocity *= FMath::Exp(-3.6f * DeltaSeconds);
		Bit.At += (Bit.Velocity + Wind * 0.4f) * DeltaSeconds;
		const float Side = FMath::Lerp(Bit.From, Bit.To, 1.f - FMath::Square(1.f - Along));
		KeeperFx::Billow(*Mesh, Bit.At + FVector(0.f, 0.f, Side * 0.18f), Side * 0.5f, 0.72f);
		KeeperFx::Paint(*Mesh, Bit.Age, 0.75f * FMath::Square(1.f - Along), 1.f, Bit.Roll / UE_TWO_PI);
		KeeperFx::Colour(*Mesh, Murk * 2.4f);
		KeeperFx::Under(*Mesh, FLinearColor(0.5f, 0.14f, 0.02f) * FMath::Exp(-Bit.Age * 5.f));
		break;
	}
	case EKind::Smoke:
	{
		Bit.Velocity.Z *= FMath::Exp(-0.45f * DeltaSeconds);
		Bit.At += Bit.Velocity * DeltaSeconds;
		const float Side = FMath::Lerp(Bit.From, Bit.To, FMath::Sqrt(Along));
		KeeperFx::Billow(*Mesh, Bit.At, Side * 0.5f);
		KeeperFx::Paint(*Mesh, Bit.Age, 0.85f * FMath::Min(1.f, Bit.Age * 1.6f) * (1.f - Along), 1.f, Bit.Roll / UE_TWO_PI);
		KeeperFx::Colour(*Mesh, Murk * 1.3f);
		KeeperFx::Under(*Mesh, FLinearColor(0.2f, 0.05f, 0.006f) * FMath::Exp(-Age * 1.1f));
		break;
	}
	case EKind::Spark:
	{
		Bit.Velocity *= FMath::Exp(-1.1f * DeltaSeconds);
		Bit.Velocity.Z -= 980.f * DeltaSeconds;
		Bit.At += Bit.Velocity * DeltaSeconds;
		if (Bit.At.Z < Floor + 2.f && Bit.Velocity.Z < 0.f)
		{
			Bit.At.Z = Floor + 2.f;
			Bit.Velocity *= FVector(0.6f, 0.6f, -0.35f);
		}
		KeeperFx::Streak(*Mesh, View, Bit.At, Bit.Velocity,
			FMath::Clamp(static_cast<float>(Bit.Velocity.Size()) * 0.035f, Bit.From, 95.f), Bit.From);
		KeeperFx::Paint(*Mesh, 0.f, 1.f - Along * Along, 16.f);
		break;
	}
	case EKind::Ember:
	{
		const float Phase = Age * 1.7f + Bit.From * 41.f;
		const FVector Drift = Bit.Velocity
			+ FVector(FMath::PerlinNoise1D(Phase), FMath::PerlinNoise1D(Phase + 19.f), FMath::PerlinNoise1D(Phase + 37.f)) * 160.f;
		Bit.At += Drift * DeltaSeconds;
		Bit.At.Z = FMath::Max(Bit.At.Z, Floor + 2.f);
		KeeperFx::Streak(*Mesh, View, Bit.At, Drift, FMath::Max(Bit.From, static_cast<float>(Drift.Size()) * 0.03f), Bit.From);
		KeeperFx::Paint(*Mesh, 0.f, (1.f - Along) * (0.7f + 0.3f * FMath::Sin(Phase * 9.f)), 9.f);
		break;
	}
	case EKind::Shard:
	{
		if (!Bit.bResting)
		{
			Bit.Velocity.Z -= 980.f * DeltaSeconds;
			Bit.At += Bit.Velocity * DeltaSeconds;
			Bit.Turn += Bit.Spin * DeltaSeconds;
			if (Bit.At.Z < Floor + 4.f && Bit.Velocity.Z < 0.f)
			{
				Bit.At.Z = Floor + 4.f;
				Bit.Velocity *= FVector(0.45f, 0.45f, -0.3f);
				Bit.Spin *= 0.4f;
				if (Bit.Velocity.Size() < 90.f)
				{
					Bit.bResting = true;
					Bit.Turn = FRotator(0.f, Bit.Turn.Yaw, 90.f);
				}
			}
		}
		// They sink away at the very end instead of blinking out.
		const float Left = FMath::Min(1.f, (Bit.Life - Bit.Age) / 4.f);
		Mesh->SetWorldTransform(FTransform(Bit.Turn.Quaternion(), Bit.At - FVector(0.f, 0.f, 8.f * (1.f - Left)),
			FVector(0.035f, 0.11f, Bit.From / 100.f) * Left));
		Mesh->SetVisibility(true);
		break;
	}
	case EKind::ShardFire:
	{
		const FVector Foot = Bits.IsValidIndex(Bit.Follows) ? Bits[Bit.Follows].At : Bit.At;
		const float Side = Bit.From * (1.f - Along * 0.7f);
		KeeperFx::Blaze(*Mesh, Foot, Side * 0.16f, Side * 0.8f);
		KeeperFx::Paint(*Mesh, 0.f, FMath::Min(1.f, (1.f - Along) * 3.f), 1.1f, Bit.Roll);
		break;
	}
	case EKind::Halo:
	{
		const float Side = FMath::Lerp(Bit.From, Bit.To, Along);
		KeeperFx::Face(*Mesh, View, Bit.At, Side, Side);
		KeeperFx::Paint(*Mesh, 0.f, FMath::Square(1.f - Along), 1.4f);
		break;
	}
	}
}

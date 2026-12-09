#include "World/KeeperProp.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

UStaticMeshComponent* KeeperProp::Add(AActor* Owner, FName Name, EShape Shape, const FVector& Offset, const FVector& Size)
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone.Cone"));

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Surface(TEXT("/Game/KeepersLight/Materials/M_Surface.M_Surface"));

	UStaticMesh* Meshes[] = { Cube.Object, Cylinder.Object, Sphere.Object, Cone.Object };

	UStaticMeshComponent* Mesh = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
	Mesh->SetStaticMesh(Meshes[static_cast<int32>(Shape)]);
	Mesh->SetMaterial(0, Surface.Object);
	Mesh->SetupAttachment(Owner->GetRootComponent());
	Mesh->SetRelativeLocation(Offset);
	// Every basic shape is one metre across.
	Mesh->SetRelativeScale3D(Size / 100.f);
	return Mesh;
}

void KeeperProp::Tint(UStaticMeshComponent* Mesh, const FLinearColor& Color)
{
	if (UMaterialInstanceDynamic* Material = Mesh->CreateAndSetMaterialInstanceDynamic(0))
	{
		Material->SetVectorParameterValue(TEXT("Color"), Color);
	}
}

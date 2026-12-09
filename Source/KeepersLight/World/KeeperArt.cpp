#include "World/KeeperArt.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	UStaticMesh* Load(const FString& Path)
	{
		const ConstructorHelpers::FObjectFinder<UStaticMesh> Found(*Path);
		return Found.Object;
	}
}

UStaticMesh* KeeperArt::Mesh(const TCHAR* Name)
{
	return Load(FString::Printf(TEXT("/Game/KeepersLight/Art/Meshes/%s.%s"), Name, Name));
}

UStaticMesh* KeeperArt::Scan(const TCHAR* Asset, const TCHAR* Part)
{
	const TCHAR* File = Part ? Part : Asset;
	return Load(FString::Printf(TEXT("/Game/KeepersLight/Art/Scans/%s/%s/StaticMeshes/%s.%s"), Asset, Asset, File, File));
}

UStaticMeshComponent* KeeperArt::Add(AActor* Owner, FName Name, UStaticMesh* Mesh,
	const FVector& Offset, USceneComponent* Parent)
{
	UStaticMeshComponent* Component = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
	Component->SetStaticMesh(Mesh);
	Component->SetupAttachment(Parent ? Parent : Owner->GetRootComponent());
	Component->SetRelativeLocation(Offset);
	return Component;
}

UStaticMeshComponent* KeeperArt::AddEffect(AActor* Owner, FName Name, UStaticMesh* Mesh,
	const FVector& Offset, USceneComponent* Parent)
{
	UStaticMeshComponent* Component = Add(Owner, Name, Mesh, Offset, Parent);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Component->SetCastShadow(false);
	return Component;
}
